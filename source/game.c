/* game.c - see game.h. Offline play here; online play (game_net.c) uses the same state. */
#include "game.h"
#include "game_net.h"
#include "net/storage.h"
#include <gccore.h>
#include <ogc/lwp_watchdog.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>

static mutex_t lock = LWP_MUTEX_NULL, qlock = LWP_MUTEX_NULL;
static HbState S;             /* the game (game thread) */
static bool have_game;
static HbState V;             /* the interface's copy */
static bool have_view;
static volatile u32 rev_serial = 1;   /* bumped on every change */
static u32 view_serial;
static lwp_t thread = LWP_THREAD_NULL;
static volatile bool running;
#define QN 32
static GameAction queue[QN]; static int qh, qt;
static char bot_speed[8] = "normal";
static volatile bool paused, hold;
static volatile int thinking = -1;
static char my_name[24];
static char toast_msg[160]; static double toast_at;
static double save_at;
static bool ctl_s(const HbState *s, int seat) { if (hb.local) return !isBot(s, seat); return seat >= 0 && seat < HB_MAXP && s->seats[seat].present && !strcmp(s->seats[seat].id, hb.myId); }
static BotRun bot;

static double now_ms(void) { return ticks_to_microsecs(gettime()) / 1000.0; }
static double rand01(void) {
	/* Math.random: xorshift128+, seeded from the clock */
	static u64 s0 = 0x9E3779B97F4A7C15ull, s1 = 0xBF58476D1CE4E5B9ull; static bool seeded;
	if (!seeded) { seeded = true; s0 ^= gettime(); s1 ^= gettime() * 0x94D049BB133111EBull; }
	u64 x = s0, y = s1; s0 = y; x ^= x << 23; s1 = x ^ y ^ (x >> 17) ^ (y >> 26);
	return (double)((s1 + y) >> 11) * (1.0 / 9007199254740992.0);
}
static void changed(HbState *s) { (void)s; rev_serial++; if (hb.local) save_at = now_ms() + 1500; }
void game_view_dirty(void) { rev_serial++; }
static void on_commit(HbState *s) { changed(s); if (!hb.local) onl_on_commit(s); }
void game_toast_set(const char *m) { snprintf(toast_msg, sizeof toast_msg, "%s", m); toast_at = now_ms(); }
const char *game_toast(float now) { (void)now; return toast_msg[0] && now_ms() - toast_at < 2800 ? toast_msg : NULL; }   /* (its own clock: the caller's counts from the start) */
static void save_path(char *p, size_t n) { storage_path(p, n, "offline_game.json"); }
/* whether there's a game to continue: read from the card once, then kept up to date by
 * each save (the main menu asks every frame; it used to read the file every time) */
static volatile int save_state = -1;
static bool save_continuable(const char *t, size_t n) { return t && strstr(t, "\"phase\":\"over\"") == NULL && n > 20; }
/* the state is turned into text here, under the game's lock (quick); the card is written by
 * the background writer, so moves, rolls and the bots never wait on the SD card */
static void save_now(void) {
	if (!have_game || !hb.local || !storage_ok()) return;
	char path[300]; save_path(path, sizeof path);
	size_t n; char *j = hb_state_to_json(&S, &n);
	if (j) { save_state = save_continuable(j, n); storage_write_later(path, j, n); free(j); }
}
bool game_has_save(void) {
	if (save_state < 0) {
		char path[300]; save_path(path, sizeof path);
		size_t n = 0; char *t = storage_ok() ? storage_read(path, &n) : NULL;
		save_state = save_continuable(t, n);
		free(t);
	}
	return save_state == 1;
}

void game_init(void) {
	LWP_MutexInit(&lock, true); LWP_MutexInit(&qlock, false);
	hb_state_init(&S); hb_state_init(&V);
	hb.random = rand01; hb.local = 1;
	/* this GameCube's id in online games, kept on the card */
	char path[300]; storage_path(path, sizeof path, "id.txt");
	size_t n; char *t = storage_read(path, &n);
	if (t && n >= 4 && n < 40) { snprintf(hb.myId, sizeof hb.myId, "%s", t); hb.myId[strcspn(hb.myId, "\r\n")] = 0; }
	else {
		snprintf(hb.myId, sizeof hb.myId, "g");
		for (int i = 0; i < 8; i++) { int d = (int)(rand01() * 36); size_t l = strlen(hb.myId); hb.myId[l] = (char)(d < 10 ? '0' + d : 'a' + d - 10); hb.myId[l + 1] = 0; }
		storage_write_atomic(path, hb.myId, strlen(hb.myId));
	}
	free(t);
	storage_path(path, sizeof path, "name.txt");
	t = storage_read(path, &n);
	if (t) { snprintf(my_name, sizeof my_name, "%s", t); my_name[strcspn(my_name, "\r\n")] = 0; free(t); }
	hb_on_commit = on_commit;
	(void)game_has_save();   /* look for a saved game now, not while the menu draws */
}
void game_set_name(const char *name) {
	snprintf(my_name, sizeof my_name, "%s", name);
	char path[300]; storage_path(path, sizeof path, "name.txt");
	storage_write_later(path, my_name, strlen(my_name));
}
const char *game_name(void) { return my_name; }
void game_set_bot_speed(const char *s) { snprintf(bot_speed, sizeof bot_speed, "%s", s); }
void game_set_paused(bool p) { paused = p; }
void game_set_hold(bool h) { hold = h; }
bool game_paused(void) { return paused; }
int game_thinking(void) { return thinking; }
bool game_local(void) { return hb.local; }
bool game_ctl(int seat) {
	if (!have_view) return false;
	if (hb.local) return !isBot(&V, seat);
	return seat >= 0 && seat < HB_MAXP && V.seats[seat].present && !strcmp(V.seats[seat].id, hb.myId);
}
bool game_is_host(void) { return have_view && (hb.local || !strcmp(V.host, hb.myId)); }

void game_post(const GameAction *a) {
	LWP_MutexLock(qlock);
	if ((qt + 1) % QN != qh) { queue[qt] = *a; qt = (qt + 1) % QN; }
	LWP_MutexUnlock(qlock);
}
static bool next_action(GameAction *a) {
	LWP_MutexLock(qlock);
	bool got = qh != qt;
	if (got) { *a = queue[qh]; qh = (qh + 1) % QN; }
	LWP_MutexUnlock(qlock);
	return got;
}

bool game_view_refresh(void) {
	if (view_serial == rev_serial) return false;
	if (LWP_MutexTryLock(lock) != 0) return false;
	u32 sr = rev_serial;
	if (have_game) { hb_state_free(&V); hb_state_copy(&V, &S); onl_dep_apply(&V); have_view = true; }
	else have_view = false;
	view_serial = sr;
	LWP_MutexUnlock(lock);
	return true;
}
const HbState *game_view(void) { return have_view ? &V : NULL; }

/* ------------------------------------------------------------ actions */
static void edit_hex(HbState *s, HKey k, const char *tool, int terr, int seat, int strc) {
	const char *col0 = ht_get(&s->map, k);
	char col[16]; snprintf(col, sizeof col, "%s", col0 ? col0 : "");
	bool tree = strchr(col, 't') != NULL;
	char g[16]; int ng = 0; for (const char *c = col; *c; c++) if (*c != 't') g[ng++] = *c; g[ng] = 0;
	if (!strcmp(tool, "zone")) { if (!col[0]) return; if (zt_get(&s->zones, k) == seat) zt_del(&s->zones, k); else zt_set(&s->zones, k, seat); return; }
	if (!strcmp(tool, "struct")) {
		if (!col[0]) return;
		static const char *const ST[] = {"ruins", "tower", "wall", "shrine", "bridge"};
		const char *t = ST[strc % 5];
		s->has_struct = 1;
		if (structIs(s, k, t)) { ht_del(&s->strc, k); return; }
		if (!structOk(s, k, t)) { game_toast_set(!strcmp(t, "bridge") ? "Bridges go on water hexes." : "Structures can't go on water or lava."); return; }
		ht_set(&s->strc, k, t); normStruct(s); return;
	}
	if (!strcmp(tool, "lower")) {
		if (tree) ht_set(&s->map, k, g);
		else if (ng > 1) { g[ng - 1] = 0; ht_set(&s->map, k, g); }
		else { ht_del(&s->map, k); zt_del(&s->zones, k); }
		return;
	}
	if (!strcmp(tool, "paint")) {
		if (!col[0]) return;
		if (terr == 't') { char o[16]; snprintf(o, sizeof o, "%s%s", g, tree ? "" : "t"); ht_set(&s->map, k, o); return; }
		g[ng - 1] = (char)terr; char o[16]; snprintf(o, sizeof o, "%s%s", g, tree ? "t" : ""); ht_set(&s->map, k, o); return;
	}
	/* raise */
	if (terr == 't') { if (!col[0]) return; char o[16]; snprintf(o, sizeof o, "%s%s", g, tree ? "" : "t"); ht_set(&s->map, k, o); zt_del(&s->zones, k); return; }
	if (ng >= 8) return;
	g[ng] = (char)terr; g[ng + 1] = 0;
	char o[16]; snprintf(o, sizeof o, "%s%s", g, tree ? "t" : ""); ht_set(&s->map, k, o);
}
static void do_action(const GameAction *a) {
	HbState *s = &S;
	switch (a->type) {
	case GA_NEW_LOCAL:
		onl_leave();
		hb.local = 1; memset(&bot, 0, sizeof bot);
		hb_create_local(s, a->n, a->budget, a->lv, a->R, my_name, a->manual, a->fixed, a->map);
		have_game = true; changed(s);
		return;
	case GA_CONTINUE: {
		char path[300]; save_path(path, sizeof path);
		size_t n; char *t = storage_read(path, &n);
		if (t && hb_state_from_json(s, t, n) == 0) { hb.local = 1; have_game = true; memset(&bot, 0, sizeof bot); game_toast_set("Game restored."); }
		else game_toast_set("That saved game could not be loaded.");
		free(t); changed(s);
		return;
	}
	case GA_LEAVE:
		if (have_game && hb.local) save_now();
		if (!hb.local) onl_leave();
		have_game = false; hb.local = 1; memset(&bot, 0, sizeof bot); changed(s);
		return;
	case GA_NET_HOST: onl_host(); changed(s); return;
	case GA_NET_CONNECT: onl_connect(a->text); changed(s); return;
	case GA_NET_FIND: onl_find_and_join(a->text); return;
	case GA_NET_JOIN: onl_join(s, &have_game, a->text); changed(s); return;
	case GA_NET_CREATE: memset(&bot, 0, sizeof bot); onl_create(s, &have_game, a->n, a->budget, a->R, my_name); changed(s); return;
	case GA_NET_OFF: if (!hb.local) { have_game = false; hb.local = 1; } onl_off(); changed(s); return;
	}
	if (!have_game) return;
	/* placing an army online: its own record (the host folds them in) */
	if (onl_dep_online(s)) switch (a->type) {
		case GA_PLACE: onl_dep_edit(s, a->seat, 0, a->uid, a->k); return;
		case GA_UNPLACE: onl_dep_edit(s, a->seat, 1, a->uid, HNONE); return;
		case GA_AUTODEPLOY: onl_dep_edit(s, a->seat, 2, NULL, HNONE); return;
		case GA_READY: onl_dep_edit(s, a->seat, a->a ? 3 : 4, NULL, HNONE); return;
	}
	switch (a->type) {
	case GA_NET_SEAT: onl_take_seat(s, a->seat, my_name); break;
	case GA_PICK: if (s->phase == PH_DRAFT && ctl_s(s, draftSeat(s))) act_pick(s, a->card); break;
	case GA_PASS: if (s->phase == PH_DRAFT) act_pass(s); break;
	case GA_PLACE: act_place(s, a->uid, a->k); break;
	case GA_UNPLACE: act_place(s, a->uid, HNONE); break;
	case GA_AUTODEPLOY: autoDeploy(s, a->seat); commit_end(s); changed(s); break;
	case GA_READY: act_ready(s, a->seat, a->a); break;
	case GA_ORDERS: act_orders(s, a->seat, a->ord); break;
	case GA_INIT: act_roll_init(s, a->seat); break;
	case GA_CARD: act_select_card(s, a->card); break;
	case GA_MOVE: act_move(s, a->uid, a->k); break;
	case GA_ATTACK: act_attack(s, a->uid, a->k); break;
	case GA_PEND: act_pend_roll(s); break;
	case GA_END: if (s->phase == PH_BATTLE) act_end_turn(s); break;
	case GA_BOTLEVEL: act_bot_level(s, a->seat, a->a); break;
	case GA_GENMAP: act_genmap(s, a->text); break;
	case GA_TODRAFT: act_to_draft(s); break;
	case GA_REMATCH: startDraft(s); commit_end(s); changed(s); break;
	case GA_NEWMAP:
		s->phase = PH_MAP; s->nunits = 0; for (int i = 0; i < HB_MAXP; i++) s->narmy[i] = 0;
		s->turn.present = 0; s->has_winner = 1; s->winner = -2; s->has_roll = 1; s->roll.present = 0;
		commit_end(s); changed(s); break;
	case GA_EDIT: if (s->phase == PH_MAP) { edit_hex(s, a->k, a->text, a->a, a->seat, a->b); commit_end(s); changed(s); } break;
	case GA_BOARDSIZE:
		s->R = a->a; hb_R = a->a; genMap(s, &s->map, "hills"); autoZones(s, 0);
		hb_log(s, "Board resized to %s.", hb_board_name[board_size_index(a->a)]); commit_end(s); changed(s); break;
	case GA_AUTOZONES: autoZones(s, 0); commit_end(s); changed(s); break;
	case GA_CLEARMAP:
		ht_clear(&s->map); for (int q = -hb_R; q <= hb_R; q++) for (int r = -hb_R; r <= hb_R; r++) if (inBoard(q, r) && dist_qr(q, r, 0, 0) <= 6) ht_set(&s->map, HK(q, r), "g");
		zt_clear(&s->zones); commit_end(s); changed(s); break;
	}
}

/* ------------------------------------------------------------ the bots */
static double delay_base(void) { return !strcmp(bot_speed, "slow") ? 1100 : !strcmp(bot_speed, "fast") ? 140 : 520; }
static double bot_next;     /* when the next bot step may happen */
static void bots_step(double now) {
	HbState *s = &S;
	if (!have_game || !hb.local || paused || hold || now < bot_next) return;
	/* rolls the bots make for themselves */
	if (s->has_pend && s->pend.present) {
		int r = pendRoller(s);
		if (r >= 0 && isBot(s, r)) { act_pend_roll(s); bot_next = now + delay_base() * 1.8; }
		return;
	}
	if (s->phase == PH_BATTLE && s->turn.stage == ST_INIT && s->turn.init.present) {
		for (int i = 0; i < s->turn.init.ng; i++) { int b = s->turn.init.group[i]; if (isBot(s, b) && !s->turn.init.has_cur[b]) { act_roll_init(s, b); bot_next = now + delay_base(); return; } }
	}
	if (bot.active) {
		thinking = bot.seat;
		int r = bot_turn_step(s, &bot);
		thinking = -1;
		if (r == 1) bot_next = now + delay_base() * 1.2;
		return;
	}
	int a = bot_actor(s);
	if (a < 0) return;
	thinking = a == HB_BOT_AUTO ? -1 : a;
	if (s->phase == PH_BATTLE && !(classic(s) && s->turn.stage == ST_ORDERS)) { bot_turn_begin(s, &bot, a); bot_next = now + delay_base() * .8; thinking = -1; return; }
	bot_act_sync(s, a);
	thinking = -1;
	bot_next = now + delay_base() * (s->phase == PH_DRAFT ? .6 : 1);
}

static void *game_main(void *arg) {
	(void)arg;
	while (running) {
		GameAction a;
		bool did = false;
		while (next_action(&a)) { LWP_MutexLock(lock); hb.now = (double)time(NULL) * 1000.0; do_action(&a); LWP_MutexUnlock(lock); did = true; }
		double now = now_ms();
		LWP_MutexLock(lock);
		hb.now = (double)time(NULL) * 1000.0;
		bots_step(now);
		onl_pump(&S, &have_game);
		if (save_at && now > save_at) { save_at = 0; save_now(); }
		LWP_MutexUnlock(lock);
		if (!did) usleep(4000);
	}
	LWP_MutexLock(lock); if (save_at) save_now(); LWP_MutexUnlock(lock);
	storage_flush();
	return NULL;
}
void game_start_thread(void) {
	running = true;
	/* the bots look ahead through copies of the game: a big stack */
	const u32 stack = 256 * 1024;
	void *mem = memalign(32, stack);
	LWP_CreateThread(&thread, game_main, NULL, mem, stack, 40);
}
void game_stop(void) {
	running = false;
	if (thread != LWP_THREAD_NULL) LWP_JoinThread(thread, NULL);
}
