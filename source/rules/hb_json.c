/* Reads and writes the game state as the PC app's JSON. Members this version doesn't
 * know are kept as text and written back unchanged, so a newer PC version's extra data
 * survives a GameCube turn. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "hb_core.h"

/* ------------------------------------------------------------ a small JSON DOM */
enum { J_NULL, J_FALSE, J_TRUE, J_NUM, J_STR, J_ARR, J_OBJ };
typedef struct JV JV;
struct JV {
	int t;
	double num;
	char *str;              /* J_STR value (UTF-8) */
	int n; JV **kids;       /* J_ARR items / J_OBJ values */
	char **keys;            /* J_OBJ keys */
	const char *raw; size_t rawlen;
};
typedef struct { const char *p, *end; int err; } JP;
static void jv_free(JV *v) {
	if (!v) return;
	for (int i = 0; i < v->n; i++) { jv_free(v->kids[i]); if (v->keys) free(v->keys[i]); }
	free(v->kids); free(v->keys); free(v->str); free(v);
}
static void ws(JP *j) { while (j->p < j->end && (*j->p == ' ' || *j->p == '\t' || *j->p == '\n' || *j->p == '\r')) j->p++; }
static void put_utf8(char **o, unsigned c) {
	char *q = *o;
	if (c < 0x80) *q++ = (char)c;
	else if (c < 0x800) { *q++ = (char)(0xc0 | c >> 6); *q++ = (char)(0x80 | (c & 63)); }
	else if (c < 0x10000) { *q++ = (char)(0xe0 | c >> 12); *q++ = (char)(0x80 | (c >> 6 & 63)); *q++ = (char)(0x80 | (c & 63)); }
	else { *q++ = (char)(0xf0 | c >> 18); *q++ = (char)(0x80 | (c >> 12 & 63)); *q++ = (char)(0x80 | (c >> 6 & 63)); *q++ = (char)(0x80 | (c & 63)); }
	*o = q;
}
static char *parse_str(JP *j) {
	if (j->p >= j->end || *j->p != '"') { j->err = 1; return NULL; }
	j->p++;
	const char *s = j->p; size_t n = 0;
	while (s + n < j->end && s[n] != '"') { if (s[n] == '\\') n++; n++; }
	char *out = malloc(n + 4), *o = out;
	while (j->p < j->end && *j->p != '"') {
		char c = *j->p++;
		if (c != '\\') { *o++ = c; continue; }
		if (j->p >= j->end) break;
		c = *j->p++;
		switch (c) {
		case 'n': *o++ = '\n'; break; case 't': *o++ = '\t'; break; case 'r': *o++ = '\r'; break;
		case 'b': *o++ = '\b'; break; case 'f': *o++ = '\f'; break;
		case 'u': {
			unsigned v = 0;
			for (int i = 0; i < 4 && j->p < j->end; i++) { char h = *j->p++; v = v * 16 + (unsigned)(h <= '9' ? h - '0' : (h | 32) - 'a' + 10); }
			if (v >= 0xd800 && v < 0xdc00 && j->p + 6 <= j->end && j->p[0] == '\\' && j->p[1] == 'u') {
				unsigned w = 0; const char *q = j->p + 2;
				for (int i = 0; i < 4; i++) { char h = q[i]; w = w * 16 + (unsigned)(h <= '9' ? h - '0' : (h | 32) - 'a' + 10); }
				if (w >= 0xdc00 && w < 0xe000) { v = 0x10000 + ((v - 0xd800) << 10) + (w - 0xdc00); j->p += 6; }
			}
			put_utf8(&o, v); break;
		}
		default: *o++ = c;
		}
	}
	*o = 0;
	if (j->p < j->end) j->p++; else j->err = 1;
	return out;
}
static JV *parse_val(JP *j, int depth) {
	ws(j);
	if (j->p >= j->end || depth > 64) { j->err = 1; return NULL; }
	JV *v = calloc(1, sizeof *v);
	v->raw = j->p;
	char c = *j->p;
	if (c == '{' || c == '[') {
		int obj = c == '{'; j->p++;
		v->t = obj ? J_OBJ : J_ARR;
		int cap = 0;
		ws(j);
		if (j->p < j->end && *j->p == (obj ? '}' : ']')) j->p++;
		else for (;;) {
			char *key = NULL;
			if (obj) { ws(j); key = parse_str(j); ws(j); if (j->p < j->end && *j->p == ':') j->p++; else j->err = 1; }
			JV *k = parse_val(j, depth + 1);
			if (j->err) { free(key); jv_free(k); break; }
			if (v->n == cap) { cap = cap ? cap * 2 : 8; v->kids = realloc(v->kids, sizeof(JV *) * (size_t)cap); if (obj) v->keys = realloc(v->keys, sizeof(char *) * (size_t)cap); }
			v->kids[v->n] = k; if (obj) v->keys[v->n] = key; v->n++;
			ws(j);
			if (j->p < j->end && *j->p == ',') { j->p++; continue; }
			if (j->p < j->end && *j->p == (obj ? '}' : ']')) { j->p++; break; }
			j->err = 1; break;
		}
	} else if (c == '"') { v->t = J_STR; v->str = parse_str(j); }
	else if (!strncmp(j->p, "null", 4)) { v->t = J_NULL; j->p += 4; }
	else if (!strncmp(j->p, "true", 4)) { v->t = J_TRUE; j->p += 4; }
	else if (!strncmp(j->p, "false", 5)) { v->t = J_FALSE; j->p += 5; }
	else { char *e; v->t = J_NUM; v->num = strtod(j->p, &e); if (e == j->p) j->err = 1; j->p = e; }
	v->rawlen = (size_t)(j->p - v->raw);
	return v;
}
static JV *jget(const JV *o, const char *k) {
	if (!o || o->t != J_OBJ) return NULL;
	for (int i = 0; i < o->n; i++) if (!strcmp(o->keys[i], k)) return o->kids[i];
	return NULL;
}
static int jnull(const JV *v) { return !v || v->t == J_NULL; }
static double jnum(const JV *v, double d) { return v && v->t == J_NUM ? v->num : d; }
static int jint(const JV *v, int d) { return v && v->t == J_NUM ? (int)v->num : d; }
static int jbool(const JV *v) { return v && v->t == J_TRUE; }
static const char *jstr(const JV *v) { return v && v->t == J_STR ? v->str : NULL; }
static void jcpy(char *dst, size_t cap, const JV *v) { const char *s = jstr(v); snprintf(dst, cap, "%s", s ? s : ""); }
static int parse_hex(const char *s, HKey *k) {
	if (!s) return 0;
	char *e; long q = strtol(s, &e, 10); if (*e != ',') return 0;
	long r = strtol(e + 1, &e, 10); if (*e) return 0;
	if (q < -HB_RMAX || q > HB_RMAX || r < -HB_RMAX || r > HB_RMAX) return 0;
	*k = HK((int)q, (int)r); return 1;
}
/* the members of o not in known[], as JSON text ("key":value,...), or NULL */
static char *extras(const JV *o, const char *const *known) {
	if (!o || o->t != J_OBJ) return NULL;
	size_t cap = 0, len = 0; char *b = NULL;
	for (int i = 0; i < o->n; i++) {
		int k = 0; for (const char *const *p = known; *p; p++) if (!strcmp(*p, o->keys[i])) { k = 1; break; }
		if (k) continue;
		size_t need = len + strlen(o->keys[i]) * 6 + o->kids[i]->rawlen + 8;
		if (need > cap) { cap = need * 2; b = realloc(b, cap); }
		b[len++] = '"';
		for (const char *c = o->keys[i]; *c; c++) { if (*c == '"' || *c == '\\') b[len++] = '\\'; b[len++] = *c; }
		b[len++] = '"'; b[len++] = ':';
		memcpy(b + len, o->kids[i]->raw, o->kids[i]->rawlen); len += o->kids[i]->rawlen;
		b[len++] = ',';
	}
	if (!b) return NULL;
	b[len - 1] = 0;
	return b;
}
static int face_of(const char *s) { return !s ? 2 : !strcmp(s, "sk") ? 0 : !strcmp(s, "sh") ? 1 : 2; }
static void read_dice(const JV *a, Dice *d) {
	d->n = 0;
	if (!a || a->t != J_ARR) return;
	for (int i = 0; i < a->n && d->n < HB_MAXDICE; i++) d->f[d->n++] = (int8_t)face_of(jstr(a->kids[i]));
}
static void read_row(const JV *r, RollRow *w) {
	memset(w, 0, sizeof *w);
	jcpy(w->l, sizeof w->l, jget(r, "l")); jcpy(w->res, sizeof w->res, jget(r, "res"));
	read_dice(jget(r, "a"), &w->a); read_dice(jget(r, "d"), &w->d);
	if (jget(r, "tid")) {
		w->has_hit = 1; w->blink = (int8_t)jbool(jget(r, "blink")); w->rip = (int8_t)jint(jget(r, "rip"), 0); w->w = (int16_t)jint(jget(r, "w"), 0);
		jcpy(w->tid, sizeof w->tid, jget(r, "tid"));
	}
}
static int phase_of(const char *p) {
	static const char *n[] = {"lobby", "map", "draft", "deploy", "battle", "over"};
	for (int i = 0; i < 6; i++) if (p && !strcmp(p, n[i])) return i;
	return PH_LOBBY;
}
static const char *const PHASES[] = {"lobby", "map", "draft", "deploy", "battle", "over"};
static int idx_of_unit(const HbState *s, const char *id) { return unit_by_id(s, id); }
static int unknown_card;

static void read_hextab(const JV *o, HexTab *t) {
	ht_clear(t);
	if (!o || o->t != J_OBJ) return;
	for (int i = 0; i < o->n; i++) { HKey k; if (parse_hex(o->keys[i], &k) && jstr(o->kids[i])) ht_set(t, k, o->kids[i]->str); }
}
static int card_or_flag(const char *id) { int c = card_index(id); if (id && c < 0) unknown_card = 1; return c; }

int hb_state_from_json(HbState *s, const char *json, size_t len) {
	JP j = {json, json + len, 0};
	JV *root = parse_val(&j, 0);
	if (j.err || !root || root->t != J_OBJ) { jv_free(root); return -1; }
	unknown_card = 0;
	hb_state_free(s);
	hb_state_init(s);
	static const char *const top_known[] = {"v","rev","code","phase","host","n","budget","rules","manual","turnOrder","struct","born","R","seats","map","zones",
		"army","units","draft","deploy","turn","log","roll","winner","updated","w","bots","mapName","deco","pend","lastThrow","initRank",NULL};
	s->v = jnum(jget(root, "v"), 1); s->rev = jnum(jget(root, "rev"), 0);
	jcpy(s->code, sizeof s->code, jget(root, "code"));
	s->phase = phase_of(jstr(jget(root, "phase")));
	jcpy(s->host, sizeof s->host, jget(root, "host"));
	s->n = jint(jget(root, "n"), 2); if (s->n < 1) s->n = 1; if (s->n > HB_MAXP) s->n = HB_MAXP;
	s->budget = jint(jget(root, "budget"), 500);
	if (jstr(jget(root, "rules"))) { jcpy(s->rules, sizeof s->rules, jget(root, "rules")); s->has_rules = 1; }
	if (jget(root, "manual")) { s->has_manual = 1; s->manual = jbool(jget(root, "manual")); }
	if (jstr(jget(root, "turnOrder"))) { jcpy(s->turnOrder, sizeof s->turnOrder, jget(root, "turnOrder")); s->has_turnOrder = 1; }
	s->born = jnum(jget(root, "born"), 0);
	s->R = jint(jget(root, "R"), 0);
	s->updated = jnum(jget(root, "updated"), 0);
	jcpy(s->w, sizeof s->w, jget(root, "w"));
	/* seats */
	static const char *const seat_known[] = {"id", "name", NULL};
	JV *seats = jget(root, "seats");
	if (seats && seats->t == J_ARR) for (int i = 0; i < seats->n && i < HB_MAXP; i++) {
		JV *x = seats->kids[i];
		if (jnull(x)) continue;
		s->seats[i].present = 1;
		jcpy(s->seats[i].id, sizeof s->seats[i].id, jget(x, "id"));
		jcpy(s->seats[i].name, sizeof s->seats[i].name, jget(x, "name"));
		s->seats[i].extra = extras(x, seat_known);
	}
	read_hextab(jget(root, "map"), &s->map);
	if (jget(root, "struct")) { s->has_struct = !jnull(jget(root, "struct")); read_hextab(jget(root, "struct"), &s->strc); }
	if (jget(root, "deco")) { s->has_deco = !jnull(jget(root, "deco")); read_hextab(jget(root, "deco"), &s->deco); }
	JV *z = jget(root, "zones");
	if (z && z->t == J_OBJ) for (int i = 0; i < z->n; i++) { HKey k; if (parse_hex(z->keys[i], &k)) zt_set(&s->zones, k, jint(z->kids[i], 0)); }
	JV *army = jget(root, "army");
	if (army && army->t == J_OBJ) {
		s->has_army = 1;
		for (int i = 0; i < army->n; i++) {
			int seat = atoi(army->keys[i]); if (seat < 0 || seat >= HB_MAXP) continue;
			s->has_armyseat[seat] = 1;
			JV *a = army->kids[i];
			if (a && a->t == J_ARR) for (int x = 0; x < a->n && s->narmy[seat] < HB_MAXARMY; x++) { int c = card_or_flag(jstr(a->kids[x])); if (c >= 0) s->army[seat][s->narmy[seat]++] = (int16_t)c; }
		}
	}
	static const char *const unit_known[] = {"id", "card", "o", "hp", "k", NULL};
	JV *units = jget(root, "units");
	if (units && units->t == J_ARR) for (int i = 0; i < units->n && s->nunits < HB_MAXUNITS; i++) {
		JV *x = units->kids[i]; Unit *u = &s->units[s->nunits];
		memset(u, 0, sizeof *u);
		jcpy(u->id, sizeof u->id, jget(x, "id"));
		int c = card_or_flag(jstr(jget(x, "card"))); if (c < 0) continue;
		u->card = (int16_t)c; u->o = (int8_t)jint(jget(x, "o"), 0); u->hp = jnum(jget(x, "hp"), 0);
		HKey k; u->k = parse_hex(jstr(jget(x, "k")), &k) ? k : HNONE;
		u->extra = extras(x, unit_known);
		s->nunits++;
	}
	JV *dr = jget(root, "draft");
	if (dr && dr->t == J_OBJ) {
		static const char *const known[] = {"step", "passed", NULL};
		s->draft_present = 1; s->draft_step = jint(jget(dr, "step"), 0);
		JV *ps = jget(dr, "passed");
		if (ps && ps->t == J_OBJ) for (int i = 0; i < ps->n; i++) { int seat = atoi(ps->keys[i]); if (seat >= 0 && seat < HB_MAXP && !jnull(ps->kids[i]) && ps->kids[i]->t != J_FALSE) s->draft_passed[seat] = 1; }
		s->draft_extra = extras(dr, known);
	}
	JV *de = jget(root, "deploy");
	if (de && de->t == J_OBJ) {
		static const char *const known[] = {"seat", "ready", NULL};
		s->deploy_present = 1; s->deploy_seat = jint(jget(de, "seat"), -1);
		JV *r = jget(de, "ready");
		if (r && r->t == J_OBJ) { s->deploy_has_ready = 1; for (int i = 0; i < r->n; i++) { int seat = atoi(r->keys[i]); if (seat >= 0 && seat < HB_MAXP && r->kids[i]->t == J_TRUE) s->deploy_ready[seat] = 1; } }
		s->deploy_extra = extras(de, known);
	}
	/* turn */
	JV *t = jget(root, "turn");
	if (t && t->t == J_OBJ) {
		Turn *T = &s->turn;
		static const char *const known[] = {"round","stage","orders","order","idx","seat","marker","card","attacking","moved","atk","init",NULL};
		T->present = 1;
		JV *v;
		if ((v = jget(t, "round"))) { T->fl |= TF_ROUND; T->round = jint(v, 0); }
		if ((v = jget(t, "stage"))) { T->fl |= TF_STAGE; const char *st = jstr(v); T->stage = !st ? ST_NONE : !strcmp(st, "orders") ? ST_ORDERS : !strcmp(st, "init") ? ST_INIT : ST_PLAY; }
		if ((v = jget(t, "orders"))) {
			T->fl |= TF_ORDERS;
			if (v->t == J_OBJ) for (int i = 0; i < v->n; i++) {
				int seat = atoi(v->keys[i]); if (seat < 0 || seat >= HB_MAXP || jnull(v->kids[i])) continue;
				T->has_orders[seat] = 1;
				static const char *const mk[4] = {"1", "2", "3", "X"};
				for (int m = 0; m < 4; m++) T->orders[seat][m] = (int16_t)card_or_flag(jstr(jget(v->kids[i], mk[m])));
			}
		}
		if ((v = jget(t, "order"))) {
			T->fl |= TF_ORDER;
			if (v->t == J_ARR) for (int i = 0; i < v->n && T->norder < HB_MAXORDER; i++) {
				JV *e = v->kids[i];
				if (e->t == J_OBJ) { T->order_obj = 1; T->order[T->norder].i = (int8_t)jint(jget(e, "i"), 0); T->order[T->norder++].m = (int8_t)jint(jget(e, "m"), 1); }
				else { T->order[T->norder].i = (int8_t)jint(e, 0); T->order[T->norder++].m = 0; }
			}
		}
		if ((v = jget(t, "idx"))) { T->fl |= TF_IDX; T->idx = jint(v, 0); }
		if ((v = jget(t, "seat"))) { T->fl |= TF_SEAT; T->seat = jint(v, -1); }
		if ((v = jget(t, "marker"))) { T->fl |= TF_MARKER; T->marker = jint(v, 0); }
		if ((v = jget(t, "card"))) { T->fl |= TF_CARD; T->card = card_or_flag(jstr(v)); }
		if ((v = jget(t, "attacking"))) { T->fl |= TF_ATTACKING; T->attacking = jbool(v); }
		if ((v = jget(t, "moved"))) { T->fl |= TF_MOVED; if (v->t == J_OBJ) for (int i = 0; i < v->n; i++) { int ui = idx_of_unit(s, v->keys[i]); if (ui >= 0 && v->kids[i]->t == J_TRUE) T->moved[ui] = 1; } }
		if ((v = jget(t, "atk"))) { T->fl |= TF_ATK; if (v->t == J_OBJ) for (int i = 0; i < v->n; i++) { int ui = idx_of_unit(s, v->keys[i]); if (ui >= 0) T->atk[ui] = (uint8_t)jint(v->kids[i], 0); } }
		if ((v = jget(t, "init")) && v->t == J_OBJ) {
			T->fl |= TF_INIT; Init *it = &T->init; it->present = 1;
			JV *b = jget(v, "buckets");
			if (b && b->t == J_ARR) for (int i = 0; i < b->n && it->nb < HB_MAXP; i++) { JV *x = b->kids[i]; it->blen[it->nb] = 0; if (x->t == J_ARR) for (int k = 0; k < x->n && k < HB_MAXP; k++) it->bucket[it->nb][it->blen[it->nb]++] = (int8_t)jint(x->kids[k], 0); it->nb++; }
			it->bi = jint(jget(v, "bi"), 0);
			JV *g = jget(v, "group");
			if (g && g->t == J_ARR) for (int i = 0; i < g->n && it->ng < HB_MAXP; i++) it->group[it->ng++] = (int8_t)jint(g->kids[i], 0);
			JV *c = jget(v, "cur");
			if (c && c->t == J_OBJ) for (int i = 0; i < c->n; i++) { int seat = atoi(c->keys[i]); if (seat >= 0 && seat < HB_MAXP && c->kids[i]->t == J_NUM) { it->has_cur[seat] = 1; it->cur[seat] = (int16_t)c->kids[i]->num; } }
			JV *h = jget(v, "hist");
			if (h && h->t == J_OBJ) for (int i = 0; i < h->n; i++) { int seat = atoi(h->keys[i]); if (seat < 0 || seat >= HB_MAXP) continue; it->has_hist[seat] = 1; JV *x = h->kids[i]; if (x->t == J_ARR) for (int k = 0; k < x->n && it->nhist[seat] < 32; k++) it->hist[seat][it->nhist[seat]++] = (int16_t)jint(x->kids[k], 0); }
			it->tie = jint(jget(v, "tie"), 0);
		}
		T->extra = extras(t, known);
	}
	JV *lg = jget(root, "log");
	if (lg && lg->t == J_ARR) for (int i = 0; i < lg->n && s->nlog < HB_LOGN; i++) jcpy(s->log[s->nlog++], HB_LOGLEN, lg->kids[i]);
	JV *ro = jget(root, "roll");
	if (ro) {
		s->has_roll = 1;
		if (ro->t == J_OBJ) {
			Roll *r = &s->roll; r->present = 1;
			r->id = jnum(jget(ro, "id"), 0); jcpy(r->t, sizeof r->t, jget(ro, "t"));
			if (jget(ro, "by")) { r->has_by = 1; jcpy(r->by, sizeof r->by, jget(ro, "by")); }
			JV *tg = jget(ro, "tg"); if (tg && tg->t == J_ARR) { r->has_tg = 1; for (int i = 0; i < tg->n && r->ntg < HB_MAXDICE; i++) jcpy(r->tg[r->ntg++], HB_IDLEN, tg->kids[i]); }
			JV *rows = jget(ro, "rows"); if (rows && rows->t == J_ARR) for (int i = 0; i < rows->n && r->nrows < HB_MAXROWS; i++) read_row(rows->kids[i], &r->rows[r->nrows++]);
		}
	}
	JV *wn = jget(root, "winner");
	if (wn) { s->has_winner = 1; s->winner = jnull(wn) ? -2 : jint(wn, -2); }
	JV *bots = jget(root, "bots");
	if (bots && bots->t == J_OBJ) { s->has_bots = 1; for (int i = 0; i < bots->n; i++) { int seat = atoi(bots->keys[i]); if (seat >= 0 && seat < HB_MAXP && jstr(bots->kids[i])) s->bots[seat] = (int8_t)level_index(bots->kids[i]->str); } }
	JV *mn = jget(root, "mapName");
	if (mn) { s->mapName_state = jnull(mn) ? 1 : 2; jcpy(s->mapName, sizeof s->mapName, mn); }
	JV *pe = jget(root, "pend");
	if (pe) {
		s->has_pend = 1;
		if (pe->t == J_OBJ) {
			static const char *const known[] = {"kind","uid","dest","steps","strikers","t0","by","list","i","melee","rows","A","D","ar","dr","step",NULL};
			Pend *p = &s->pend; p->present = 1;
			const char *kind = jstr(jget(pe, "kind"));
			p->kind = kind && !strcmp(kind, "leave") ? 0 : 1;
			p->t0 = jnum(jget(pe, "t0"), 0);
			if (p->kind == 0) {
				jcpy(p->uid, sizeof p->uid, jget(pe, "uid"));
				HKey k; p->dest = parse_hex(jstr(jget(pe, "dest")), &k) ? k : HNONE;
				JV *st = jget(pe, "steps");
				if (st && st->t == J_ARR) for (int i = 0; i < st->n && p->nsteps < 64; i++) { JV *x = st->kids[i]; HKey a, b; if (x->t == J_ARR && x->n == 2 && parse_hex(jstr(x->kids[0]), &a) && parse_hex(jstr(x->kids[1]), &b)) { p->steps[p->nsteps][0] = a; p->steps[p->nsteps++][1] = b; } }
				JV *sk = jget(pe, "strikers");
				if (sk && sk->t == J_ARR) for (int i = 0; i < sk->n && p->nstrikers < 16; i++) jcpy(p->strikers[p->nstrikers++], HB_IDLEN, sk->kids[i]);
			} else {
				jcpy(p->by, sizeof p->by, jget(pe, "by"));
				JV *l = jget(pe, "list"); if (l && l->t == J_ARR) for (int i = 0; i < l->n && p->nlist < 16; i++) jcpy(p->list[p->nlist++], HB_IDLEN, l->kids[i]);
				p->i = jint(jget(pe, "i"), 0); p->melee = jbool(jget(pe, "melee"));
				JV *rows = jget(pe, "rows"); if (rows && rows->t == J_ARR) for (int i = 0; i < rows->n && p->nrows < 16; i++) read_row(rows->kids[i], &p->rows[p->nrows++]);
				if (jget(pe, "A")) { p->has_atkfields = 1; p->A = jint(jget(pe, "A"), 0); p->D = jint(jget(pe, "D"), 0); }
				JV *st = jget(pe, "step"); p->step = jstr(st) && !strcmp(st->str, "def") ? 1 : 0;
			}
			JV *ar = jget(pe, "ar"); if (ar) { p->has_ar = 1; if (jnull(ar)) p->ar.n = -1; else read_dice(ar, &p->ar); }
			JV *drr = jget(pe, "dr"); if (drr) { p->has_dr = 1; if (jnull(drr)) p->dr.n = -1; else read_dice(drr, &p->dr); }
			p->extra = extras(pe, known);
		}
	}
	JV *lt = jget(root, "lastThrow");
	if (lt) {
		s->has_lastThrow = 1;
		if (lt->t == J_OBJ) {
			Throw *T = &s->lastThrow; T->present = 1; T->id = jnum(jget(lt, "id"), 0);
			JV *f = jget(lt, "faces");
			if (f && f->t == J_ARR && f->n && f->kids[0]->t == J_OBJ) {
				T->init = 1; T->n20 = jint(jget(f->kids[0], "n"), 1);
				const char *c = jstr(jget(f->kids[0], "c")); T->seat20 = 0;
				for (int i = 0; i < 6; i++) if (c && !strcmp(c, hb_seat_color[i])) T->seat20 = (int8_t)i;
			} else read_dice(f, &T->faces);
		}
	}
	JV *ir = jget(root, "initRank");
	if (ir && ir->t == J_ARR) { s->has_initRank = 1; for (int i = 0; i < ir->n && s->ninit < HB_MAXP; i++) s->initRank[s->ninit++] = (int8_t)jint(ir->kids[i], 0); }
	s->extra = extras(root, top_known);
	jv_free(root);
	hb_R = s->R ? s->R : 9;
	return unknown_card ? 1 : 0;
}

/* ------------------------------------------------------------ writer */
typedef struct { char *b; size_t n, cap; } SB;
static void sb_put(SB *s, const char *p, size_t n) {
	if (s->n + n + 1 > s->cap) { s->cap = (s->n + n + 1) * 2; s->b = realloc(s->b, s->cap); }
	memcpy(s->b + s->n, p, n); s->n += n; s->b[s->n] = 0;
}
static void sb_s(SB *s, const char *p) { sb_put(s, p, strlen(p)); }
static void sb_num(SB *s, double v) {
	char b[40];
	if (!isfinite(v)) { sb_s(s, "null"); return; }
	if (v == floor(v) && fabs(v) < 1e15) { snprintf(b, sizeof b, "%.0f", v); if (!strcmp(b, "-0")) strcpy(b, "0"); sb_s(s, b); return; }
	for (int p = 15; p <= 17; p++) { snprintf(b, sizeof b, "%.*g", p, v); if (strtod(b, NULL) == v) break; }
	sb_s(s, b);
}
static void sb_int(SB *s, int v) { char b[16]; snprintf(b, sizeof b, "%d", v); sb_s(s, b); }
static void sb_str(SB *s, const char *p) {
	sb_s(s, "\"");
	for (; *p; p++) {
		unsigned char c = (unsigned char)*p;
		if (c == '"') sb_s(s, "\\\""); else if (c == '\\') sb_s(s, "\\\\");
		else if (c == '\n') sb_s(s, "\\n"); else if (c == '\r') sb_s(s, "\\r"); else if (c == '\t') sb_s(s, "\\t");
		else if (c == '\b') sb_s(s, "\\b"); else if (c == '\f') sb_s(s, "\\f");
		else if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); sb_s(s, b); }
		else sb_put(s, (const char *)&c, 1);
	}
	sb_s(s, "\"");
}
static void sb_key(SB *s, int *first, const char *k) { if (!*first) sb_s(s, ","); *first = 0; sb_str(s, k); sb_s(s, ":"); }
static void sb_hex(SB *s, HKey k) { char b[16]; snprintf(b, sizeof b, "%d,%d", HQ(k), HR(k)); sb_str(s, b); }
static void sb_extra(SB *s, int *first, const char *x) { if (x && *x) { if (!*first) sb_s(s, ","); *first = 0; sb_s(s, x); } }
static void sb_hextab(SB *s, const HexTab *t) {
	sb_s(s, "{");
	for (int i = 0; i < t->n; i++) { if (i) sb_s(s, ","); sb_hex(s, t->key[i]); sb_s(s, ":"); sb_str(s, t->val[i]); }
	sb_s(s, "}");
}
static void sb_dice(SB *s, const Dice *d) {
	if (d->n < 0) { sb_s(s, "null"); return; }
	sb_s(s, "[");
	for (int i = 0; i < d->n; i++) { if (i) sb_s(s, ","); sb_str(s, face_name(d->f[i])); }
	sb_s(s, "]");
}
static void sb_row(SB *s, const RollRow *r) {
	int f = 1; sb_s(s, "{");
	sb_key(s, &f, "l"); sb_str(s, r->l);
	sb_key(s, &f, "a"); sb_dice(s, &r->a);
	sb_key(s, &f, "d"); sb_dice(s, &r->d);
	if (r->has_hit) { sb_key(s, &f, "blink"); sb_s(s, r->blink ? "true" : "false"); }
	sb_key(s, &f, "res"); sb_str(s, r->res);
	if (r->has_hit) {
		sb_key(s, &f, "tid"); sb_str(s, r->tid);
		sb_key(s, &f, "w"); sb_int(s, r->w);
		sb_key(s, &f, "rip"); sb_int(s, r->rip);
	}
	sb_s(s, "}");
}
static void sb_seat_set(SB *s, const int8_t *flags, int max) {   /* {"0":true,...} */
	sb_s(s, "{"); int f = 1;
	for (int i = 0; i < max; i++) if (flags[i]) { char k[4]; snprintf(k, sizeof k, "%d", i); sb_key(s, &f, k); sb_s(s, "true"); }
	sb_s(s, "}");
}
char *hb_state_to_json(const HbState *st, size_t *outlen) {
	SB s = {0}; int f = 1;
	sb_s(&s, "{");
	sb_key(&s, &f, "v"); sb_num(&s, st->v);
	sb_key(&s, &f, "rev"); sb_num(&s, st->rev);
	sb_key(&s, &f, "code"); sb_str(&s, st->code);
	sb_key(&s, &f, "phase"); sb_str(&s, PHASES[st->phase]);
	sb_key(&s, &f, "host"); sb_str(&s, st->host);
	sb_key(&s, &f, "n"); sb_int(&s, st->n);
	sb_key(&s, &f, "budget"); sb_int(&s, st->budget);
	if (st->has_rules) { sb_key(&s, &f, "rules"); sb_str(&s, st->rules); }
	if (st->has_manual) { sb_key(&s, &f, "manual"); sb_s(&s, st->manual ? "true" : "false"); }
	if (st->has_turnOrder) { sb_key(&s, &f, "turnOrder"); sb_str(&s, st->turnOrder); }
	if (st->has_struct) { sb_key(&s, &f, "struct"); sb_hextab(&s, &st->strc); }
	sb_key(&s, &f, "born"); sb_num(&s, st->born);
	sb_key(&s, &f, "R"); sb_int(&s, st->R);
	sb_key(&s, &f, "seats"); sb_s(&s, "[");
	for (int i = 0; i < st->n; i++) {
		if (i) sb_s(&s, ",");
		if (!st->seats[i].present) { sb_s(&s, "null"); continue; }
		int g = 1; sb_s(&s, "{");
		sb_key(&s, &g, "id"); sb_str(&s, st->seats[i].id);
		sb_key(&s, &g, "name"); sb_str(&s, st->seats[i].name);
		sb_extra(&s, &g, st->seats[i].extra);
		sb_s(&s, "}");
	}
	sb_s(&s, "]");
	sb_key(&s, &f, "map"); sb_hextab(&s, &st->map);
	sb_key(&s, &f, "zones"); sb_s(&s, "{");
	for (int i = 0; i < st->zones.n; i++) { if (i) sb_s(&s, ","); sb_hex(&s, st->zones.key[i]); sb_s(&s, ":"); sb_int(&s, st->zones.seat[i]); }
	sb_s(&s, "}");
	if (st->has_army) {
		sb_key(&s, &f, "army"); sb_s(&s, "{"); int g = 1;
		for (int i = 0; i < HB_MAXP; i++) if (st->has_armyseat[i]) {
			char k[4]; snprintf(k, sizeof k, "%d", i); sb_key(&s, &g, k); sb_s(&s, "[");
			for (int j = 0; j < st->narmy[i]; j++) { if (j) sb_s(&s, ","); sb_str(&s, hb_cards[st->army[i][j]].id); }
			sb_s(&s, "]");
		}
		sb_s(&s, "}");
	}
	sb_key(&s, &f, "units"); sb_s(&s, "[");
	for (int i = 0; i < st->nunits; i++) {
		const Unit *u = &st->units[i]; int g = 1;
		if (i) sb_s(&s, ",");
		sb_s(&s, "{");
		sb_key(&s, &g, "id"); sb_str(&s, u->id);
		sb_key(&s, &g, "card"); sb_str(&s, hb_cards[u->card].id);
		sb_key(&s, &g, "o"); sb_int(&s, u->o);
		sb_key(&s, &g, "hp"); sb_num(&s, u->hp);
		sb_key(&s, &g, "k"); if (u->k == HNONE) sb_s(&s, "null"); else sb_hex(&s, u->k);
		sb_extra(&s, &g, u->extra);
		sb_s(&s, "}");
	}
	sb_s(&s, "]");
	sb_key(&s, &f, "draft");
	if (!st->draft_present) sb_s(&s, "null");
	else { int g = 1; sb_s(&s, "{"); sb_key(&s, &g, "step"); sb_int(&s, st->draft_step); sb_key(&s, &g, "passed"); sb_seat_set(&s, st->draft_passed, HB_MAXP); sb_extra(&s, &g, st->draft_extra); sb_s(&s, "}"); }
	sb_key(&s, &f, "deploy");
	if (!st->deploy_present) sb_s(&s, "null");
	else { int g = 1; sb_s(&s, "{"); sb_key(&s, &g, "seat"); sb_int(&s, st->deploy_seat); if (st->deploy_has_ready) { sb_key(&s, &g, "ready"); sb_seat_set(&s, st->deploy_ready, HB_MAXP); } sb_extra(&s, &g, st->deploy_extra); sb_s(&s, "}"); }
	sb_key(&s, &f, "turn");
	if (!st->turn.present) sb_s(&s, "null");
	else {
		const Turn *t = &st->turn; int g = 1;
		static const char *const stn[] = {"", "orders", "init", "play"};
		sb_s(&s, "{");
		if (t->fl & TF_ROUND) { sb_key(&s, &g, "round"); sb_int(&s, t->round); }
		if (t->fl & TF_STAGE) { sb_key(&s, &g, "stage"); sb_str(&s, stn[t->stage]); }
		if (t->fl & TF_ORDERS) {
			sb_key(&s, &g, "orders"); sb_s(&s, "{"); int h = 1;
			for (int i = 0; i < HB_MAXP; i++) if (t->has_orders[i]) {
				char k[4]; snprintf(k, sizeof k, "%d", i); sb_key(&s, &h, k);
				static const char *const mk[4] = {"1", "2", "3", "X"}; int e = 1; sb_s(&s, "{");
				for (int m = 0; m < 4; m++) if (t->orders[i][m] >= 0) { sb_key(&s, &e, mk[m]); sb_str(&s, hb_cards[t->orders[i][m]].id); }
				sb_s(&s, "}");
			}
			sb_s(&s, "}");
		}
		if (t->fl & TF_ORDER) {
			sb_key(&s, &g, "order"); sb_s(&s, "[");
			for (int i = 0; i < t->norder; i++) {
				if (i) sb_s(&s, ",");
				if (t->order_obj) { sb_s(&s, "{\"i\":"); sb_int(&s, t->order[i].i); sb_s(&s, ",\"m\":"); sb_int(&s, t->order[i].m); sb_s(&s, "}"); }
				else sb_int(&s, t->order[i].i);
			}
			sb_s(&s, "]");
		}
		if (t->fl & TF_IDX) { sb_key(&s, &g, "idx"); sb_int(&s, t->idx); }
		if (t->fl & TF_SEAT) { sb_key(&s, &g, "seat"); sb_int(&s, t->seat); }
		if (t->fl & TF_MARKER) { sb_key(&s, &g, "marker"); if (t->marker) sb_int(&s, t->marker); else sb_s(&s, "null"); }
		if (t->fl & TF_CARD) { sb_key(&s, &g, "card"); if (t->card >= 0) sb_str(&s, hb_cards[t->card].id); else sb_s(&s, "null"); }
		if (t->fl & TF_ATTACKING) { sb_key(&s, &g, "attacking"); sb_s(&s, t->attacking ? "true" : "false"); }
		if (t->fl & TF_MOVED) { sb_key(&s, &g, "moved"); sb_s(&s, "{"); int h = 1; for (int i = 0; i < st->nunits; i++) if (t->moved[i]) { sb_key(&s, &h, st->units[i].id); sb_s(&s, "true"); } sb_s(&s, "}"); }
		if (t->fl & TF_ATK) { sb_key(&s, &g, "atk"); sb_s(&s, "{"); int h = 1; for (int i = 0; i < st->nunits; i++) if (t->atk[i]) { sb_key(&s, &h, st->units[i].id); sb_int(&s, t->atk[i]); } sb_s(&s, "}"); }
		if ((t->fl & TF_INIT) && t->init.present) {
			const Init *it = &t->init; int h = 1;
			sb_key(&s, &g, "init"); sb_s(&s, "{");
			sb_key(&s, &h, "buckets"); sb_s(&s, "[");
			for (int b = 0; b < it->nb; b++) { if (b) sb_s(&s, ","); sb_s(&s, "["); for (int i = 0; i < it->blen[b]; i++) { if (i) sb_s(&s, ","); sb_int(&s, it->bucket[b][i]); } sb_s(&s, "]"); }
			sb_s(&s, "]");
			sb_key(&s, &h, "bi"); sb_int(&s, it->bi);
			sb_key(&s, &h, "group"); sb_s(&s, "["); for (int i = 0; i < it->ng; i++) { if (i) sb_s(&s, ","); sb_int(&s, it->group[i]); } sb_s(&s, "]");
			sb_key(&s, &h, "cur"); sb_s(&s, "{"); { int e = 1; for (int i = 0; i < HB_MAXP; i++) if (it->has_cur[i]) { char k[4]; snprintf(k, sizeof k, "%d", i); sb_key(&s, &e, k); sb_int(&s, it->cur[i]); } } sb_s(&s, "}");
			sb_key(&s, &h, "hist"); sb_s(&s, "{"); { int e = 1; for (int i = 0; i < HB_MAXP; i++) if (it->has_hist[i]) { char k[4]; snprintf(k, sizeof k, "%d", i); sb_key(&s, &e, k); sb_s(&s, "["); for (int j = 0; j < it->nhist[i]; j++) { if (j) sb_s(&s, ","); sb_int(&s, it->hist[i][j]); } sb_s(&s, "]"); } } sb_s(&s, "}");
			sb_key(&s, &h, "tie"); sb_int(&s, it->tie);
			sb_s(&s, "}");
		}
		sb_extra(&s, &g, t->extra);
		sb_s(&s, "}");
	}
	sb_key(&s, &f, "log"); sb_s(&s, "[");
	for (int i = 0; i < st->nlog; i++) { if (i) sb_s(&s, ","); sb_str(&s, st->log[i]); }
	sb_s(&s, "]");
	if (st->has_roll) {
		sb_key(&s, &f, "roll");
		if (!st->roll.present) sb_s(&s, "null");
		else {
			const Roll *r = &st->roll; int g = 1; sb_s(&s, "{");
			sb_key(&s, &g, "id"); sb_num(&s, r->id);
			if (r->has_by) { sb_key(&s, &g, "by"); sb_str(&s, r->by); }
			if (r->has_tg) { sb_key(&s, &g, "tg"); sb_s(&s, "["); for (int i = 0; i < r->ntg; i++) { if (i) sb_s(&s, ","); sb_str(&s, r->tg[i]); } sb_s(&s, "]"); }
			sb_key(&s, &g, "t"); sb_str(&s, r->t);
			sb_key(&s, &g, "rows"); sb_s(&s, "["); for (int i = 0; i < r->nrows; i++) { if (i) sb_s(&s, ","); sb_row(&s, &r->rows[i]); } sb_s(&s, "]");
			sb_s(&s, "}");
		}
	}
	if (st->has_winner) { sb_key(&s, &f, "winner"); if (st->winner == -2) sb_s(&s, "null"); else sb_int(&s, st->winner); }
	sb_key(&s, &f, "updated"); sb_num(&s, st->updated);
	if (st->w[0]) { sb_key(&s, &f, "w"); sb_str(&s, st->w); }
	if (st->has_bots) {
		sb_key(&s, &f, "bots"); sb_s(&s, "{"); int g = 1;
		for (int i = 0; i < HB_MAXP; i++) if (st->bots[i] != LV_NONE) { char k[4]; snprintf(k, sizeof k, "%d", i); sb_key(&s, &g, k); sb_str(&s, hb_level_key[st->bots[i]]); }
		sb_s(&s, "}");
	}
	if (st->mapName_state) { sb_key(&s, &f, "mapName"); if (st->mapName_state == 1) sb_s(&s, "null"); else sb_str(&s, st->mapName); }
	if (st->has_deco) { sb_key(&s, &f, "deco"); sb_hextab(&s, &st->deco); }
	if (st->has_pend) {
		sb_key(&s, &f, "pend");
		if (!st->pend.present) sb_s(&s, "null");
		else {
			const Pend *p = &st->pend; int g = 1; sb_s(&s, "{");
			sb_key(&s, &g, "kind"); sb_str(&s, p->kind == 0 ? "leave" : "atk");
			if (p->kind == 0) {
				sb_key(&s, &g, "uid"); sb_str(&s, p->uid);
				sb_key(&s, &g, "dest"); sb_hex(&s, p->dest);
				sb_key(&s, &g, "steps"); sb_s(&s, "["); for (int i = 0; i < p->nsteps; i++) { if (i) sb_s(&s, ","); sb_s(&s, "["); sb_hex(&s, p->steps[i][0]); sb_s(&s, ","); sb_hex(&s, p->steps[i][1]); sb_s(&s, "]"); } sb_s(&s, "]");
				sb_key(&s, &g, "strikers"); sb_s(&s, "["); for (int i = 0; i < p->nstrikers; i++) { if (i) sb_s(&s, ","); sb_str(&s, p->strikers[i]); } sb_s(&s, "]");
				sb_key(&s, &g, "t0"); sb_num(&s, p->t0);
				if (p->has_ar) { sb_key(&s, &g, "ar"); sb_dice(&s, &p->ar); }
			} else {
				sb_key(&s, &g, "by"); sb_str(&s, p->by);
				sb_key(&s, &g, "list"); sb_s(&s, "["); for (int i = 0; i < p->nlist; i++) { if (i) sb_s(&s, ","); sb_str(&s, p->list[i]); } sb_s(&s, "]");
				sb_key(&s, &g, "i"); sb_int(&s, p->i);
				sb_key(&s, &g, "melee"); sb_s(&s, p->melee ? "true" : "false");
				sb_key(&s, &g, "rows"); sb_s(&s, "["); for (int i = 0; i < p->nrows; i++) { if (i) sb_s(&s, ","); sb_row(&s, &p->rows[i]); } sb_s(&s, "]");
				if (p->has_atkfields) { sb_key(&s, &g, "A"); sb_int(&s, p->A); sb_key(&s, &g, "D"); sb_int(&s, p->D); }
				if (p->has_ar) { sb_key(&s, &g, "ar"); sb_dice(&s, &p->ar); }
				if (p->has_dr) { sb_key(&s, &g, "dr"); sb_dice(&s, &p->dr); }
				sb_key(&s, &g, "step"); sb_str(&s, p->step ? "def" : "atk");
				sb_key(&s, &g, "t0"); sb_num(&s, p->t0);
			}
			sb_extra(&s, &g, p->extra);
			sb_s(&s, "}");
		}
	}
	if (st->has_lastThrow) {
		sb_key(&s, &f, "lastThrow");
		if (!st->lastThrow.present) sb_s(&s, "null");
		else {
			const Throw *t = &st->lastThrow; sb_s(&s, "{\"id\":"); sb_num(&s, t->id); sb_s(&s, ",\"faces\":");
			if (t->init) { sb_s(&s, "[{\"n\":"); sb_int(&s, t->n20); sb_s(&s, ",\"c\":"); sb_str(&s, hb_seat_color[t->seat20]); sb_s(&s, "}]"); }
			else sb_dice(&s, &t->faces);
			sb_s(&s, "}");
		}
	}
	if (st->has_initRank) { sb_key(&s, &f, "initRank"); sb_s(&s, "["); for (int i = 0; i < st->ninit; i++) { if (i) sb_s(&s, ","); sb_int(&s, st->initRank[i]); } sb_s(&s, "]"); }
	sb_extra(&s, &f, st->extra);
	sb_s(&s, "}");
	if (outlen) *outlen = s.n;
	return s.b;
}

/* ------------------------------------------------------------ a small public reader (the network) */
HbJson *hbj_parse(const char *text, size_t len) {
	JP j = { text, text + len, 0 };
	JV *v = parse_val(&j, 0);
	if (j.err) { jv_free(v); return NULL; }
	return (HbJson *)v;
}
void hbj_free(HbJson *v) { jv_free((JV *)v); }
HbJson *hbj_get(const HbJson *o, const char *key) { const JV *v = (const JV *)o; return v && v->t == J_OBJ ? (HbJson *)jget(v, key) : NULL; }
HbJson *hbj_at(const HbJson *a, int i) { const JV *v = (const JV *)a; return v && (v->t == J_ARR || v->t == J_OBJ) && i >= 0 && i < v->n ? (HbJson *)v->kids[i] : NULL; }
int hbj_len(const HbJson *a) { const JV *v = (const JV *)a; return v && (v->t == J_ARR || v->t == J_OBJ) ? v->n : 0; }
const char *hbj_key(const HbJson *o, int i) { const JV *v = (const JV *)o; return v && v->t == J_OBJ && i >= 0 && i < v->n ? v->keys[i] : NULL; }
const char *hbj_str(const HbJson *v) { const JV *x = (const JV *)v; return x && x->t == J_STR ? x->str : NULL; }
double hbj_num(const HbJson *v, double dflt) { const JV *x = (const JV *)v; return x && x->t == J_NUM ? x->num : dflt; }
bool hbj_true(const HbJson *v) { const JV *x = (const JV *)v; return x && (x->t == J_TRUE || (x->t == J_NUM && x->num != 0)); }
bool hbj_null(const HbJson *v) { const JV *x = (const JV *)v; return !x || x->t == J_NULL; }
const char *hbj_raw(const HbJson *v, size_t *len) { const JV *x = (const JV *)v; if (!x) { *len = 0; return NULL; } *len = x->rawlen; return x->raw; }
