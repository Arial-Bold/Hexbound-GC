/* game_net.c - see game_net.h */
#include "game_net.h"
#include "game.h"
#include "netws.h"
#include "net/net.h"
#include "net/storage.h"
#include "net/thr.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef GEKKO
#include <network.h>
#include <ogc/lwp_watchdog.h>
static double now_ms(void) { return ticks_to_microsecs(gettime()) / 1000.0; }
#define U_SOCKET(a, b, c) net_socket(a, b, c)
#define U_BIND net_bind
#define U_CLOSE net_close
#define U_SENDTO net_sendto
#define U_RECVFROM net_recvfrom
#define U_SETSOCKOPT net_setsockopt
static void u_nonblock(int fd) { u32 one = 1; net_ioctl(fd, FIONBIO, &one); }
#else
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <unistd.h>
static double now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000.0 + t.tv_nsec / 1e6; }
#define U_SOCKET(a, b, c) socket(a, b, c)
#define U_BIND bind
#define U_CLOSE close
#define U_SENDTO sendto
#define U_RECVFROM recvfrom
#define U_SETSOCKOPT setsockopt
static void u_nonblock(int fd) { fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK); }
#endif

#define PORT 47800
#define LAN_PORT 47801
static double wall_ms(void) { return (double)time(NULL) * 1000.0; }

/* ------------------------------------------------------------ a growing string */
typedef struct { char *p; size_t n, cap; } Str;
static void s_put(Str *s, const char *t, size_t n) { if (s->n + n + 1 > s->cap) { s->cap = (s->n + n + 1) * 2; s->p = realloc(s->p, s->cap); } memcpy(s->p + s->n, t, n); s->n += n; s->p[s->n] = 0; }
static void s_cat(Str *s, const char *t) { s_put(s, t, strlen(t)); }
static void s_fmt(Str *s, const char *fmt, ...) { char b[512]; va_list a; va_start(a, fmt); int n = vsnprintf(b, sizeof b, fmt, a); va_end(a); s_put(s, b, (size_t)(n < (int)sizeof b ? n : (int)sizeof b - 1)); }
static void s_jstr(Str *s, const char *t) {   /* a JSON string */
	s_cat(s, "\"");
	for (; *t; t++) { unsigned char c = (unsigned char)*t; if (c == '"' || c == '\\') { char b[3] = { '\\', (char)c, 0 }; s_cat(s, b); } else if (c < 0x20) s_fmt(s, "\\u%04x", c); else s_put(s, (const char *)&c, 1); }
	s_cat(s, "\"");
}

/* ================================================================ the relay (hosting) */
#define RG_MAX 80
typedef struct { char key[24]; char *json; size_t len; double rev, updated; char code[12], phase[12]; int n; char *seats; size_t seats_len; } RGame;
static RGame rg[RG_MAX]; static int nrg;
typedef struct { char key[24]; char holder[64]; double until; } Lease;
static Lease leases[32]; static int nleases;
#define RC_MAX 16
#define LOOP_ID (-1)
typedef struct { bool used; int id; char subs[24][24]; int nsubs; bool list; } RClient;
static RClient rcl[RC_MAX];
static bool hosting; static double save_at;
typedef struct LoopMsg { struct LoopMsg *next; char *text; size_t len; } LoopMsg;
static LoopMsg *loop_head, *loop_tail;
static int lan_fd = -1;

static bool key_ok(const char *k) {
	if (strncmp(k, "games/", 6)) return false;
	size_t n = strlen(k + 6); if (n < 1 || n > 8) return false;
	for (const char *c = k + 6; *c; c++) if (!((*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9'))) return false;
	return true;
}
static RGame *rg_find(const char *key) { for (int i = 0; i < nrg; i++) if (!strcmp(rg[i].key, key)) return &rg[i]; return NULL; }
static void rg_store(const char *key, const char *json, size_t len) {
	RGame *g = rg_find(key);
	if (!g) {
		if (nrg >= RG_MAX) { int old = 0; for (int i = 1; i < nrg; i++) if (rg[i].updated < rg[old].updated) old = i; free(rg[old].json); free(rg[old].seats); rg[old] = rg[--nrg]; }
		g = &rg[nrg++]; memset(g, 0, sizeof *g); snprintf(g->key, sizeof g->key, "%s", key);
	}
	free(g->json); free(g->seats); g->seats = NULL; g->seats_len = 0;
	g->json = malloc(len + 1); memcpy(g->json, json, len); g->json[len] = 0; g->len = len;
	HbJson *d = hbj_parse(json, len);
	g->rev = hbj_num(hbj_get(d, "rev"), 0); g->updated = hbj_num(hbj_get(d, "updated"), 0); g->n = (int)hbj_num(hbj_get(d, "n"), 0);
	const char *c = hbj_str(hbj_get(d, "code")), *p = hbj_str(hbj_get(d, "phase"));
	snprintf(g->code, sizeof g->code, "%s", c ? c : ""); snprintf(g->phase, sizeof g->phase, "%s", p ? p : "");
	size_t sl; const char *sr = hbj_raw(hbj_get(d, "seats"), &sl);
	if (sr && sl) { g->seats = malloc(sl + 1); memcpy(g->seats, sr, sl); g->seats[sl] = 0; g->seats_len = sl; }
	hbj_free(d);
}
static void rc_send(RClient *c, const char *text, size_t len) {
	if (c->id == LOOP_ID) {
		LoopMsg *m = malloc(sizeof *m); m->next = NULL; m->text = malloc(len + 1); memcpy(m->text, text, len); m->text[len] = 0; m->len = len;
		if (loop_tail) loop_tail->next = m; else loop_head = m; loop_tail = m;
	} else srv_send(c->id, text, len);
}
static void send_snap(RClient *c, const char *key) {
	RGame *g = rg_find(key); Str s = {0};
	s_cat(&s, "{\"t\":\"snap\",\"key\":"); s_jstr(&s, key); s_cat(&s, ",\"data\":");
	if (g) s_put(&s, g->json, g->len); else s_cat(&s, "null");
	s_cat(&s, "}"); rc_send(c, s.p, s.n); free(s.p);
}
static void summary(Str *s) {
	int idx[RG_MAX], n = 0; for (int i = 0; i < nrg; i++) idx[n++] = i;
	for (int i = 1; i < n; i++) for (int j = i; j > 0 && rg[idx[j]].updated > rg[idx[j - 1]].updated; j--) { int t = idx[j]; idx[j] = idx[j - 1]; idx[j - 1] = t; }
	s_cat(s, "[");
	for (int i = 0; i < n && i < 12; i++) {
		RGame *g = &rg[idx[i]];
		if (i) s_cat(s, ",");
		s_cat(s, "{\"code\":"); if (g->code[0]) s_jstr(s, g->code); else s_cat(s, "null");
		s_cat(s, ",\"phase\":"); if (g->phase[0]) s_jstr(s, g->phase); else s_cat(s, "null");
		s_fmt(s, ",\"n\":%d,\"seats\":", g->n); if (g->seats) s_put(s, g->seats, g->seats_len); else s_cat(s, "null");
		s_fmt(s, ",\"updated\":%.0f}", g->updated);
	}
	s_cat(s, "]");
}
static void broadcast_game(const char *key) {
	for (int i = 0; i < RC_MAX; i++) { RClient *c = &rcl[i]; if (!c->used) continue; for (int j = 0; j < c->nsubs; j++) if (!strcmp(c->subs[j], key)) { send_snap(c, key); break; } }
}
static void broadcast_list(void) {
	Str s = {0}; s_cat(&s, "{\"t\":\"list\",\"data\":"); summary(&s); s_cat(&s, "}");
	for (int i = 0; i < RC_MAX; i++) if (rcl[i].used && rcl[i].list) rc_send(&rcl[i], s.p, s.n);
	free(s.p);
}
static void relay_handle(RClient *c, const char *text, size_t len) {
	HbJson *m = hbj_parse(text, len); if (!m) return;
	const char *t = hbj_str(hbj_get(m, "t")), *key = hbj_str(hbj_get(m, "key")); double id = hbj_num(hbj_get(m, "id"), 0);
	Str s = {0};
	if (!t) {}
	else if (!strcmp(t, "sub")) { if (key && key_ok(key)) { bool have = false; for (int j = 0; j < c->nsubs; j++) if (!strcmp(c->subs[j], key)) have = true; if (!have && c->nsubs < 24) snprintf(c->subs[c->nsubs++], 24, "%s", key); send_snap(c, key); } }
	else if (!strcmp(t, "unsub")) { for (int j = 0; key && j < c->nsubs; j++) if (!strcmp(c->subs[j], key)) { memmove(c->subs[j], c->subs[j + 1], (size_t)(c->nsubs - j - 1) * 24); c->nsubs--; break; } }
	else if (!strcmp(t, "list")) { c->list = true; s_cat(&s, "{\"t\":\"list\",\"data\":"); summary(&s); s_cat(&s, "}"); rc_send(c, s.p, s.n); }
	else if (!strcmp(t, "get")) { RGame *g = key ? rg_find(key) : NULL; s_fmt(&s, "{\"t\":\"res\",\"id\":%.0f,\"data\":", id); if (g) s_put(&s, g->json, g->len); else s_cat(&s, "null"); s_cat(&s, "}"); rc_send(c, s.p, s.n); }
	else if (!strcmp(t, "set")) {
		HbJson *d = hbj_get(m, "data"); size_t dl; const char *dr = hbj_raw(d, &dl);
		if (!key || !key_ok(key) || !dr || dr[0] != '{') { s_fmt(&s, "{\"t\":\"res\",\"id\":%.0f,\"err\":\"invalid_argument\"}", id); rc_send(c, s.p, s.n); }
		else {
			RGame *old = rg_find(key);
			if (old && hbj_num(hbj_get(d, "rev"), 0) < old->rev) { s_fmt(&s, "{\"t\":\"res\",\"id\":%.0f,\"stale\":true}", id); rc_send(c, s.p, s.n); send_snap(c, key); }
			else {
				rg_store(key, dr, dl);
				s_fmt(&s, "{\"t\":\"res\",\"id\":%.0f}", id); rc_send(c, s.p, s.n);
				broadcast_game(key); broadcast_list(); save_at = now_ms() + 800;
			}
		}
	}
	else if (!strcmp(t, "acquire")) {
		const char *holder = hbj_str(hbj_get(m, "holder")); double ttl = hbj_num(hbj_get(m, "ttl"), 30000), now = wall_ms();
		Lease *l = NULL; for (int i = 0; key && i < nleases; i++) if (!strcmp(leases[i].key, key)) l = &leases[i];
		if (l && l->until > now && holder && strcmp(l->holder, holder)) { s_fmt(&s, "{\"t\":\"res\",\"id\":%.0f,\"acquired\":false}", id); rc_send(c, s.p, s.n); }
		else if (key) {
			if (!l) { if (nleases >= 32) nleases = 0; l = &leases[nleases++]; snprintf(l->key, sizeof l->key, "%s", key); }
			snprintf(l->holder, sizeof l->holder, "%s", holder ? holder : "");
			l->until = now + (ttl < 1000 ? 1000 : ttl > 600000 ? 600000 : ttl);
			s_fmt(&s, "{\"t\":\"res\",\"id\":%.0f,\"acquired\":true}", id); rc_send(c, s.p, s.n);
		}
	}
	free(s.p); hbj_free(m);
}
static RClient *rc_new(int id) { for (int i = 0; i < RC_MAX; i++) if (!rcl[i].used) { memset(&rcl[i], 0, sizeof rcl[i]); rcl[i].used = true; rcl[i].id = id; return &rcl[i]; } return NULL; }
static RClient *rc_by(int id) { for (int i = 0; i < RC_MAX; i++) if (rcl[i].used && rcl[i].id == id) return &rcl[i]; return NULL; }
static void relay_save(void) {
	/* the 60 most recently touched games, as the app keeps them */
	Str s = {0}; s_cat(&s, "{");
	int idx[RG_MAX], n = 0; for (int i = 0; i < nrg; i++) idx[n++] = i;
	for (int i = 1; i < n; i++) for (int j = i; j > 0 && rg[idx[j]].updated > rg[idx[j - 1]].updated; j--) { int t = idx[j]; idx[j] = idx[j - 1]; idx[j - 1] = t; }
	for (int i = 0; i < n && i < 60; i++) { if (i) s_cat(&s, ","); s_jstr(&s, rg[idx[i]].key); s_cat(&s, ":"); s_put(&s, rg[idx[i]].json, rg[idx[i]].len); }
	s_cat(&s, "}");
	char path[300]; storage_path(path, sizeof path, "hosted_games.json"); storage_write_atomic(path, s.p, s.n); free(s.p);
}
static void relay_load(void) {
	char path[300]; storage_path(path, sizeof path, "hosted_games.json");
	size_t n; char *t = storage_read(path, &n); if (!t) return;
	HbJson *o = hbj_parse(t, n);
	for (int i = 0; i < hbj_len(o); i++) { const char *k = hbj_key(o, i); size_t l; const char *r = hbj_raw(hbj_at(o, i), &l); if (k && key_ok(k) && r) rg_store(k, r, l); }
	hbj_free(o); free(t);
}
static void lan_open(void) {
	if (lan_fd >= 0) return;
	int fd = U_SOCKET(AF_INET, SOCK_DGRAM, IPPROTO_UDP); if (fd < 0) return;
	int one = 1; U_SETSOCKOPT(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one); U_SETSOCKOPT(fd, SOL_SOCKET, SO_BROADCAST, &one, sizeof one);
	struct sockaddr_in sa; memset(&sa, 0, sizeof sa); sa.sin_family = AF_INET; sa.sin_port = htons(LAN_PORT); sa.sin_addr.s_addr = htonl(INADDR_ANY);
	if (U_BIND(fd, (struct sockaddr *)&sa, sizeof sa) < 0) { U_CLOSE(fd); return; }
	u_nonblock(fd); lan_fd = fd;
}
static void lan_answer(void) {
	if (lan_fd < 0) return;
	for (int k = 0; k < 8; k++) {
		char b[64]; struct sockaddr_in from; socklen_t fl = sizeof from;
		int n = (int)U_RECVFROM(lan_fd, b, sizeof b - 1, 0, (struct sockaddr *)&from, &fl);
		if (n <= 0) return;
		b[n] = 0; while (n && (b[n - 1] == '\n' || b[n - 1] == '\r' || b[n - 1] == ' ')) b[--n] = 0;
		if (strncmp(b, "SSQ1 ", 5)) continue;
		char key[24]; snprintf(key, sizeof key, "games/%s", b + 5);
		if (!key_ok(key) || !rg_find(key)) continue;
		char a[48]; int l = snprintf(a, sizeof a, "SSA1 %s %d", b + 5, PORT);
		U_SENDTO(lan_fd, a, (size_t)l, 0, (struct sockaddr *)&from, fl);
	}
}
static void relay_pump(void) {
	if (!hosting) return;
	SrvEvent e;
	while (srv_poll(&e)) {
		if (e.type == SRV_EV_OPEN) rc_new(e.id);
		else if (e.type == SRV_EV_MESSAGE) { RClient *c = rc_by(e.id); if (c) relay_handle(c, e.data, e.len); }
		else if (e.type == SRV_EV_CLOSE) { RClient *c = rc_by(e.id); if (c) c->used = false; }
		free(e.data);
	}
	lan_answer();
	if (save_at && now_ms() > save_at) { save_at = 0; relay_save(); }
}

/* ================================================================ the client */
static int mode = NETM_OFF;
static int wsid; static bool conn_open; static char conn_addr[64]; static double reconnect_at;
static RClient *loop_c;
static thr_mutex info_mu; static bool info_init; static NetInfo info;
static int seq;
enum { W_SET_GAME = 1, W_SET_DEP, W_GET_SEAT, W_ACQ_SEAT };
typedef struct { int id, kind; } Wait;
static Wait waits[32]; static int nwaits;
/* the game being followed */
static char gcode[12]; static bool attached, loaded; static double attach_at;
static bool writing, pending_write;
/* taking a seat: lease, then read the game, then commit */
static int ts_seat = -1, ts_tries; static double ts_next; static char ts_name[32]; static bool ts_waiting;
/* deployment records */
typedef struct { bool have; double born, t; bool ready; int np; char uid[HB_MAXUNITS][HB_IDLEN]; HKey k[HB_MAXUNITS]; } Dep;
static Dep dep[HB_MAXP]; static char dep_key[40]; static double dep_done = -1;
/* finding a room by code */
static int find_fd = -1; static double find_until, find_send; static char find_code[12];

static void raw_send(const char *text, size_t len) {
	if (mode == NETM_HOST && loop_c) relay_handle(loop_c, text, len);
	else if (mode == NETM_CLIENT && wsid && conn_open) ws_send(wsid, text, len);
}
static int req(Str *s, int kind) { int id = ++seq; s_fmt(s, ",\"id\":%d}", id); if (nwaits < 32) { waits[nwaits].id = id; waits[nwaits].kind = kind; nwaits++; } raw_send(s->p, s->n); return id; }
static void send_sub(const char *key, bool sub) { Str s = {0}; s_cat(&s, sub ? "{\"t\":\"sub\",\"key\":" : "{\"t\":\"unsub\",\"key\":"); s_jstr(&s, key); s_cat(&s, "}"); raw_send(s.p, s.n); free(s.p); }
static void send_list(void) { raw_send("{\"t\":\"list\"}", 12); }
static void game_key(char *b, size_t n) { snprintf(b, n, "games/%s", gcode); }
static void write_game(HbState *S) {
	if (writing) { pending_write = true; return; }
	size_t n; char *j = hb_state_to_json(S, &n); if (!j) return;
	char key[24]; game_key(key, sizeof key);
	Str s = {0}; s_cat(&s, "{\"t\":\"set\",\"key\":"); s_jstr(&s, key); s_cat(&s, ",\"data\":"); s_put(&s, j, n); free(j);
	writing = true; req(&s, W_SET_GAME); free(s.p);
}
void onl_on_commit(HbState *S) { if (mode != NETM_OFF && attached && !hb.local) write_game(S); }

static void set_info(void) {
	if (!info_init) { thr_mutex_init(&info_mu); info_init = true; }
	thr_lock(&info_mu);
	info.mode = mode; info.open = mode == NETM_HOST || conn_open; info.finding = find_fd >= 0;
	snprintf(info.addr, sizeof info.addr, "%s", mode == NETM_HOST ? net_ip() : conn_addr);
	snprintf(info.ip, sizeof info.ip, "%s", net_state() == NET_UP ? net_ip() : "");
	int p = 0; for (int i = 0; i < RC_MAX; i++) if (rcl[i].used && rcl[i].id != LOOP_ID) p++; info.players = p;
	thr_unlock(&info_mu);
}
void onl_info(NetInfo *out) { if (!info_init) { memset(out, 0, sizeof *out); return; } thr_lock(&info_mu); *out = info; thr_unlock(&info_mu); }
static void take_list(HbJson *arr) {
	if (!info_init) set_info();
	thr_lock(&info_mu);
	info.ngames = 0;
	for (int i = 0; i < hbj_len(arr) && info.ngames < 12; i++) {
		HbJson *g = hbj_at(arr, i); const char *code = hbj_str(hbj_get(g, "code")), *ph = hbj_str(hbj_get(g, "phase"));
		if (!code || !ph || strlen(code) > 8) continue;   /* (the armies' deployment records are listed too) */
		typeof(info.games[0]) *o = &info.games[info.ngames++];
		snprintf(o->code, sizeof o->code, "%s", code); snprintf(o->phase, sizeof o->phase, "%s", ph);
		o->n = (int)hbj_num(hbj_get(g, "n"), 0); o->updated = hbj_num(hbj_get(g, "updated"), 0);
		HbJson *seats = hbj_get(g, "seats"); o->taken = 0; for (int k = 0; k < hbj_len(seats); k++) if (!hbj_null(hbj_at(seats, k))) o->taken++;
	}
	thr_unlock(&info_mu);
}
static void resubscribe(void) {
	if (attached) { char k[24]; game_key(k, sizeof k); send_sub(k, true); }
	send_list();
}

/* ---- deployment records */
static void dep_subscribe(const HbState *S) {
	char key[40]; snprintf(key, sizeof key, "%s|%.0f", S->code, S->born);
	if (!strcmp(key, dep_key)) return;
	snprintf(dep_key, sizeof dep_key, "%s", key); memset(dep, 0, sizeof dep);
	int seats[HB_MAXP], n = deploySeats(S, seats);
	for (int i = 0; i < n; i++) { char k[24]; snprintf(k, sizeof k, "games/%sD%d", S->code, seats[i]); send_sub(k, true); }
}
bool onl_dep_online(const HbState *S) { return S && S->phase == PH_DEPLOY && !hb.local && attached && mode != NETM_OFF; }
static bool dep_ready(const HbState *S, int i) { return onl_dep_online(S) ? (dep[i].have && dep[i].born == S->born && dep[i].ready) : S->deploy_ready[i]; }
static HKey dep_place(const HbState *S, int seat, const char *uid) {
	if (!dep[seat].have || dep[seat].born != S->born) return (HKey)-2;   /* no record: as the game has it */
	for (int i = 0; i < dep[seat].np; i++) if (!strcmp(dep[seat].uid[i], uid)) return dep[seat].k[i];
	return HNONE;
}
void onl_dep_apply(HbState *v) {
	if (!onl_dep_online(v)) return;
	for (int i = 0; i < v->nunits; i++) { Unit *u = &v->units[i]; HKey k = dep_place(v, u->o, u->id); if (k != (HKey)-2) u->k = k; }
	int seats[HB_MAXP], n = deploySeats(v, seats);
	for (int i = 0; i < n; i++) v->deploy_ready[seats[i]] = dep_ready(v, seats[i]);
}
static void dep_take(const HbState *S, int seat, HbJson *d) {
	if (!d || hbj_null(d) || seat < 0 || seat >= HB_MAXP) return;
	double born = hbj_num(hbj_get(d, "born"), 0), t = hbj_num(hbj_get(d, "t"), 0);
	if (born != S->born || (dep[seat].have && dep[seat].t > t)) return;
	Dep *D = &dep[seat]; D->have = true; D->born = born; D->t = t; D->ready = hbj_true(hbj_get(d, "ready")); D->np = 0;
	HbJson *pl = hbj_get(d, "pl");
	for (int i = 0; i < hbj_len(pl) && D->np < HB_MAXUNITS; i++) {
		const char *uid = hbj_key(pl, i), *k = hbj_str(hbj_at(pl, i)); int q, r;
		if (uid && k && sscanf(k, "%d,%d", &q, &r) == 2) { snprintf(D->uid[D->np], HB_IDLEN, "%s", uid); D->k[D->np] = HK(q, r); D->np++; }
	}
}
void onl_dep_edit(HbState *S, int seat, int what, const char *uid, HKey k) {
	/* as depEdit(): on a copy with everyone's placements, then this army's record */
	static HbState s; hb_state_init(&s); hb_state_copy(&s, S); onl_dep_apply(&s);
	int seats[HB_MAXP], n = deploySeats(S, seats);
	for (int i = 0; i < HB_MAXP; i++) s.deploy_ready[i] = 0;
	for (int i = 0; i < n; i++) s.deploy_ready[seats[i]] = dep_ready(S, seats[i]);
	if (what == 0) { int ui = unit_by_id(&s, uid); if (ui >= 0 && s.units[ui].k == HNONE && unitAt(&s, k) < 0) s.units[ui].k = k; }
	else if (what == 1) { int ui = unit_by_id(&s, uid); if (ui >= 0) s.units[ui].k = HNONE; }
	else if (what == 2) autoDeploy(&s, seat);
	else if (what == 3) { if (!s.deploy_ready[seat]) { autoDeploy(&s, seat); s.deploy_ready[seat] = 1; } }
	else if (what == 4) s.deploy_ready[seat] = 0;
	Dep *D = &dep[seat]; D->have = true; D->born = S->born; D->t = wall_ms(); D->ready = s.deploy_ready[seat]; D->np = 0;
	Str js = {0}; s_fmt(&js, "{\"born\":%.17g,\"pl\":{", S->born);
	bool first = true;
	for (int i = 0; i < s.nunits; i++) {
		Unit *u = &s.units[i]; if (u->o != seat || u->k == HNONE) continue;
		snprintf(D->uid[D->np], HB_IDLEN, "%s", u->id); D->k[D->np] = u->k; D->np++;
		if (!first) s_cat(&js, ","); first = false;
		s_jstr(&js, u->id); s_fmt(&js, ":\"%d,%d\"", HQ(u->k), HR(u->k));
	}
	s_fmt(&js, "},\"ready\":%s,\"t\":%.0f,\"updated\":0}", D->ready ? "true" : "false", D->t);
	char key[24]; snprintf(key, sizeof key, "games/%sD%d", S->code, seat);
	Str m = {0}; s_cat(&m, "{\"t\":\"set\",\"key\":"); s_jstr(&m, key); s_cat(&m, ",\"data\":"); s_put(&m, js.p, js.n);
	req(&m, W_SET_DEP); free(m.p); free(js.p);
	hb_state_free(&s);
	game_view_dirty();
}
static void dep_finish(HbState *S) {
	/* the host folds every army's placements into the game once all are ready */
	if (!onl_dep_online(S) || strcmp(S->host, hb.myId)) return;
	int seats[HB_MAXP], n = deploySeats(S, seats);
	for (int i = 0; i < n; i++) if (!dep_ready(S, seats[i])) return;
	if (dep_done == S->born) return; dep_done = S->born;
	for (int i = 0; i < S->nunits; i++) { Unit *u = &S->units[i]; HKey k = dep_place(S, u->o, u->id); if (k != (HKey)-2 && k != HNONE && unitAt(S, k) < 0) u->k = k; }
	for (int i = 0; i < HB_MAXP; i++) S->deploy_ready[i] = 0;
	for (int i = 0; i < n; i++) { autoDeploy(S, seats[i]); S->deploy_ready[seats[i]] = 1; }
	S->deploy_has_ready = 1;
	hb_log(S, "Every army is in position.");
	nextDeploy(S);
	commit_end(S); if (hb_on_commit) hb_on_commit(S);
}

/* ---- the game's own snapshots */
static void apply_snap(HbState *S, bool *have, HbJson *d) {
	if (hbj_null(d)) {
		if (!loaded && !*have) { char m[64]; snprintf(m, sizeof m, "No game with code %s.", gcode); game_toast_set(m); attached = false; }
		return;
	}
	loaded = true;
	double rev = hbj_num(hbj_get(d, "rev"), 0); const char *w = hbj_str(hbj_get(d, "w"));
	if (*have && !strcmp(S->code, gcode) && (rev < S->rev || (w && !strcmp(w, S->w)))) return;
	size_t l; const char *r = hbj_raw(d, &l);
	static HbState tmp; hb_state_init(&tmp);
	int rc = hb_state_from_json(&tmp, r, l);
	if (rc < 0) { hb_state_free(&tmp); return; }
	if (rc == 1) game_toast_set("This game has characters this GameCube doesn't know yet: update Hexbound Legends.");
	hb_state_free(S); hb_state_copy(S, &tmp); hb_state_free(&tmp);
	hb.local = 0; *have = true; hb_R = S->R ? S->R : 9;
	game_view_dirty();
}
static void handle(HbState *S, bool *have, const char *text, size_t len) {
	HbJson *m = hbj_parse(text, len); if (!m) return;
	const char *t = hbj_str(hbj_get(m, "t"));
	if (t && !strcmp(t, "res")) {
		int id = (int)hbj_num(hbj_get(m, "id"), 0), kind = 0;
		for (int i = 0; i < nwaits; i++) if (waits[i].id == id) { kind = waits[i].kind; waits[i] = waits[--nwaits]; break; }
		const char *err = hbj_str(hbj_get(m, "err"));
		if (kind == W_SET_GAME) {
			writing = false;
			if (err) game_toast_set(!strcmp(err, "invalid_argument") ? "The host didn't accept that move." : "Could not save the last move. Check the connection.");
			if (pending_write && *have) { pending_write = false; write_game(S); }
		} else if (kind == W_ACQ_SEAT) {
			if (hbj_true(hbj_get(m, "acquired"))) { char k[24]; game_key(k, sizeof k); Str s = {0}; s_cat(&s, "{\"t\":\"get\",\"key\":"); s_jstr(&s, k); req(&s, W_GET_SEAT); free(s.p); }
			else { ts_waiting = false; if (++ts_tries >= 30) { game_toast_set("Lots of players are joining at once. Try again in a moment."); ts_seat = -1; } else { if (ts_tries == 1) game_toast_set("Joining..."); ts_next = now_ms() + 250 + (rand() % 250); } }
		} else if (kind == W_GET_SEAT) {
			ts_waiting = false;
			HbJson *d = hbj_get(m, "data"); size_t l; const char *r = hbj_raw(d, &l);
			if (r && !hbj_null(d) && ts_seat >= 0) {
				static HbState tmp; hb_state_init(&tmp);
				if (hb_state_from_json(&tmp, r, l) >= 0) {
					hb_state_free(S); hb_state_copy(S, &tmp); *have = true; hb.local = 0;
					if (ts_seat < S->n && S->seats[ts_seat].present) game_toast_set("That seat was just taken.");
					else if (ts_seat < S->n) {
						Seat *st = &S->seats[ts_seat]; st->present = 1; snprintf(st->id, sizeof st->id, "%s", hb.myId);
						if (ts_name[0]) snprintf(st->name, sizeof st->name, "%s", ts_name); else snprintf(st->name, sizeof st->name, "Player %d", ts_seat + 1);
						commit_end(S); if (hb_on_commit) hb_on_commit(S);
					}
				}
				hb_state_free(&tmp);
			}
			ts_seat = -1;
			game_view_dirty();
		}
	} else if (t && !strcmp(t, "snap")) {
		const char *key = hbj_str(hbj_get(m, "key")); char gk[24]; game_key(gk, sizeof gk);
		if (key && attached && !strcmp(key, gk)) apply_snap(S, have, hbj_get(m, "data"));
		else if (key && *have && !strncmp(key, gk, strlen(gk)) && key[strlen(gk)] == 'D') { dep_take(S, atoi(key + strlen(gk) + 1), hbj_get(m, "data")); game_view_dirty(); }
	} else if (t && !strcmp(t, "list")) take_list(hbj_get(m, "data"));
	hbj_free(m);
}

/* ---- connecting */
static void close_conn(void) { if (wsid) ws_close(wsid); wsid = 0; conn_open = false; }
bool onl_host(void) {
	if (net_state() != NET_UP) { game_toast_set("The network isn't up yet. Check the adapter's cable."); return false; }
	if (!hosting) {
		if (!srv_start(PORT)) { game_toast_set("Could not open port 47800 to host."); return false; }
		relay_load(); lan_open(); hosting = true;
	}
	close_conn();
	if (!loop_c) loop_c = rc_new(LOOP_ID);
	mode = NETM_HOST; conn_addr[0] = 0;
	resubscribe(); set_info();
	return true;
}
void onl_connect(const char *addr0) {
	char addr[64]; snprintf(addr, sizeof addr, "%s", addr0);
	char *p = addr; while (*p == ' ') p++;
	if (!strncmp(p, "ws://", 5)) p += 5;
	char host[64]; int port = PORT; snprintf(host, sizeof host, "%s", p);
	char *c = strchr(host, ':'); if (c) { port = atoi(c + 1); *c = 0; }
	char *sl = strchr(host, '/'); if (sl) *sl = 0;
	if (!host[0]) return;
	if (net_state() != NET_UP) { game_toast_set("The network isn't up yet. Check the adapter's cable."); return; }
	close_conn(); if (loop_c) { loop_c->used = false; loop_c = NULL; }
	mode = NETM_CLIENT; snprintf(conn_addr, sizeof conn_addr, "%s:%d", host, port);
	wsid = ws_open(host, port); reconnect_at = 0;
	set_info();
}
void onl_off(void) { onl_leave(); close_conn(); if (loop_c) { loop_c->used = false; loop_c = NULL; } mode = NETM_OFF; set_info(); }
void onl_leave(void) {
	if (attached) { char k[24]; game_key(k, sizeof k); send_sub(k, false); }
	attached = false; loaded = false; gcode[0] = 0; dep_key[0] = 0; ts_seat = -1; writing = pending_write = false;
}
void onl_join(HbState *S, bool *have, const char *code0) {
	char code[12]; int n = 0; for (const char *c = code0; *c && n < 8; c++) { char ch = *c; if (ch >= 'a' && ch <= 'z') ch -= 32; if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')) code[n++] = ch; } code[n] = 0;
	if (n < 3) { game_toast_set("Type the room code your friend gave you."); return; }
	onl_leave();
	*have = false; hb.local = 0;
	snprintf(gcode, sizeof gcode, "%s", code); attached = true; loaded = false; attach_at = now_ms();
	char k[24]; game_key(k, sizeof k); send_sub(k, true);
	(void)S;
	game_view_dirty();
}
void onl_create(HbState *S, bool *have, int n, int budget, int R, const char *name) {
	static const char A[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
	char code[8]; for (int i = 0; i < 4; i++) code[i] = A[rnd(32)]; code[4] = 0;
	onl_leave();
	hb.local = 0;
	newState(S, code, hb.myId, n, budget, R);
	S->seats[0].present = 1; snprintf(S->seats[0].id, sizeof S->seats[0].id, "%s", hb.myId);
	snprintf(S->seats[0].name, sizeof S->seats[0].name, "%s", name && name[0] ? name : "Player 1");
	*have = true;
	snprintf(gcode, sizeof gcode, "%s", code); attached = true; loaded = true; attach_at = now_ms();
	write_game(S);
	char k[24]; game_key(k, sizeof k); send_sub(k, true);
	game_view_dirty();
}
void onl_take_seat(HbState *S, int seat, const char *name) {
	if (hb.local || !attached || seat < 0 || seat >= S->n) return;
	ts_seat = seat; ts_tries = 0; ts_next = 0; ts_waiting = false; snprintf(ts_name, sizeof ts_name, "%s", name ? name : "");
}
void onl_find_and_join(const char *code0) {
	/* the app's LAN search: "SSQ1 CODE" to everyone on UDP 47801, until someone answers */
	if (net_state() != NET_UP) { game_toast_set("The network isn't up yet. Check the adapter's cable."); return; }
	char code[12]; int n = 0; for (const char *c = code0; *c && n < 8; c++) { char ch = *c; if (ch >= 'a' && ch <= 'z') ch -= 32; if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')) code[n++] = ch; } code[n] = 0;
	if (n < 3) { game_toast_set("Type the room code your friend gave you."); return; }
	/* our own relay may have it */
	char key[24]; snprintf(key, sizeof key, "games/%s", code);
	if (hosting && rg_find(key)) { onl_host(); snprintf(find_code, sizeof find_code, "%s", code); find_until = 1; return; }
	if (find_fd >= 0) U_CLOSE(find_fd);
	find_fd = U_SOCKET(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if (find_fd < 0) { game_toast_set("Could not search the network."); return; }
	int one = 1; U_SETSOCKOPT(find_fd, SOL_SOCKET, SO_BROADCAST, &one, sizeof one);
	struct sockaddr_in sa; memset(&sa, 0, sizeof sa); sa.sin_family = AF_INET; sa.sin_port = 0; sa.sin_addr.s_addr = htonl(INADDR_ANY);
	U_BIND(find_fd, (struct sockaddr *)&sa, sizeof sa); u_nonblock(find_fd);
	snprintf(find_code, sizeof find_code, "%s", code); find_until = now_ms() + 1600; find_send = 0;
	char m[64]; snprintf(m, sizeof m, "Looking for room %s on your network...", code); game_toast_set(m);
	set_info();
}
static void find_pump(HbState *S, bool *have) {
	if (find_until == 1) { find_until = 0; onl_join(S, have, find_code); return; }   /* (our own game) */
	if (find_fd < 0) return;
	double now = now_ms();
	if (now >= find_send) {
		find_send = now + 500;
		char m[24]; int l = snprintf(m, sizeof m, "SSQ1 %s", find_code);
		/* everyone on the network: the limited broadcast, and this subnet's (a /24 is a good guess) */
		const char *targets[3] = { "255.255.255.255", NULL, "127.0.0.1" }; char sub[20];
		const char *ip = net_ip(); if (ip && ip[0]) { snprintf(sub, sizeof sub, "%s", ip); char *d = strrchr(sub, '.'); if (d) { snprintf(d + 1, 4, "255"); targets[1] = sub; } }
		for (int i = 0; i < 3; i++) {
			if (!targets[i]) continue;
			struct sockaddr_in to; memset(&to, 0, sizeof to); to.sin_family = AF_INET; to.sin_port = htons(LAN_PORT);
#ifdef GEKKO
			inet_aton(targets[i], &to.sin_addr);
#else
			inet_pton(AF_INET, targets[i], &to.sin_addr);
#endif
			U_SENDTO(find_fd, m, (size_t)l, 0, (struct sockaddr *)&to, sizeof to);
		}
	}
	char b[64]; struct sockaddr_in from; socklen_t fl = sizeof from;
	int n = (int)U_RECVFROM(find_fd, b, sizeof b - 1, 0, (struct sockaddr *)&from, &fl);
	if (n > 0) {
		b[n] = 0; char code[12]; int port = 0;
		if (sscanf(b, "SSA1 %11s %d", code, &port) == 2 && !strcmp(code, find_code)) {
			U_CLOSE(find_fd); find_fd = -1;
			char host[32];
#ifdef GEKKO
			snprintf(host, sizeof host, "%s", inet_ntoa(from.sin_addr));
#else
			inet_ntop(AF_INET, &from.sin_addr, host, sizeof host);
#endif
			if (!strcmp(host, "127.0.0.1") && hosting) { onl_host(); onl_join(S, have, find_code); }
			else { char a[48]; snprintf(a, sizeof a, "%s:%d", host, port); onl_connect(a); attached = false;   /* joined when the connection opens */ snprintf(gcode, sizeof gcode, "%s", find_code); find_until = -1; }
			set_info();
			return;
		}
	}
	if (now > find_until && find_until > 0) {
		U_CLOSE(find_fd); find_fd = -1;
		char m[120]; snprintf(m, sizeof m, "No room %s found on your network. Check the code, and that the host has the game open.", find_code); game_toast_set(m);
		set_info();
	}
}

void onl_pump(HbState *S, bool *have) {
	relay_pump();
	find_pump(S, have);
	/* the relay's answers to this console's own player */
	while (loop_head) { LoopMsg *m = loop_head; loop_head = m->next; if (!loop_head) loop_tail = NULL; handle(S, have, m->text, m->len); free(m->text); free(m); }
	WsEvent e;
	while (ws_poll(&e)) {
		if (e.id == wsid) {
			if (e.type == WS_EV_OPEN) {
				conn_open = true; game_toast_set("Connected."); resubscribe();
				if (find_until == -1) { find_until = 0; onl_join(S, have, gcode); }
			} else if (e.type == WS_EV_MESSAGE) handle(S, have, e.data, e.len);
			else if (e.type == WS_EV_CLOSE || e.type == WS_EV_ERROR) {
				bool was = conn_open; conn_open = false; wsid = 0; writing = false;
				if (mode == NETM_CLIENT) { reconnect_at = now_ms() + (was ? 800 : 2500); if (was) game_toast_set("Lost connection to the host. Reconnecting..."); }
			}
		}
		free(e.data);
	}
	if (mode == NETM_CLIENT && !wsid && reconnect_at && now_ms() > reconnect_at) {
		reconnect_at = 0; char host[64]; int port = PORT; snprintf(host, sizeof host, "%s", conn_addr); char *c = strchr(host, ':'); if (c) { port = atoi(c + 1); *c = 0; }
		wsid = ws_open(host, port);
	}
	if (attached && !loaded && attach_at && now_ms() - attach_at > 10000) { attach_at = 0; game_toast_set("Still connecting to the game..."); }
	/* taking a seat */
	if (ts_seat >= 0 && !ts_waiting && now_ms() >= ts_next) {
		char k[24]; game_key(k, sizeof k);
		Str s = {0}; s_cat(&s, "{\"t\":\"acquire\",\"key\":"); s_jstr(&s, k); s_cat(&s, ",\"holder\":"); s_jstr(&s, hb.myId); s_cat(&s, ",\"ttl\":1000"); req(&s, W_ACQ_SEAT); free(s.p);
		ts_waiting = true;
	}
	/* deployment */
	if (*have && onl_dep_online(S)) { dep_subscribe(S); dep_finish(S); }
	else if (dep_key[0] && !(*have && S->phase == PH_DEPLOY)) dep_key[0] = 0;
	set_info();
}
