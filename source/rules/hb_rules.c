/* Hexbound Legends rules, translated from the PC game's JavaScript. Each function keeps
 * the JavaScript's name and its order of operations, including every call to Math.random,
 * so the same seed plays the same game on both (see verify/). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
#include "hb_core.h"

HbCtx hb;
int hb_R = 9;

const char *const hb_level_key[5] = {"beginner", "easy", "normal", "hard", "brutal"};
const char *const hb_level_name[5] = {"Beginner", "Easy", "Normal", "Hard", "Brutal"};
static const int8_t DIRS[6][2] = {{1,0},{1,-1},{0,-1},{-1,0},{-1,1},{0,1}};
static const int8_t NB[6][2] = {{1,-1},{1,0},{0,1},{-1,1},{-1,0},{0,-1}};
static const int8_t FACES[6] = {0, 0, 0, 1, 1, 2};   /* sk sk sk sh sh bl */

/* ------------------------------------------------------------ js helpers */
double js_round(double x) {   /* Math.round: halves go up, as V8 does it */
	if (!isfinite(x)) return x;
	double r = ceil(x);
	if (r - 0.5 > x) r -= 1.0;
	return r;
}
double js_hypot2(double a, double b) {   /* Math.hypot(a, b), V8's algorithm */
	a = fabs(a); b = fabs(b);
	double mx = a > b ? a : b;
	if (isinf(mx)) return INFINITY;
	if (isnan(a) || isnan(b)) return NAN;
	if (mx == 0) return 0;
	double sum = 0, comp = 0, v[2] = {a, b};
	for (int i = 0; i < 2; i++) {
		double n = v[i] / mx, summand = n * n - comp, pre = sum + summand;
		comp = (pre - sum) - summand; sum = pre;
	}
	return sqrt(sum) * mx;
}
/* Array.prototype.sort. Any correct stable sort gives the same order for a consistent
 * comparator; the game also shuffles with random comparators, so the reference harness
 * swaps the same merge sort into the JavaScript. */
static void msort(char *a, char *tmp, int lo, int hi, size_t sz, JsCmp cmp, void *ctx) {
	if (hi - lo < 2) return;
	int mid = (lo + hi) >> 1;
	msort(a, tmp, lo, mid, sz, cmp, ctx);
	msort(a, tmp, mid, hi, sz, cmp, ctx);
	int i = lo, j = mid, k = 0;
	while (i < mid && j < hi) {
		if (cmp(a + (size_t)i * sz, a + (size_t)j * sz, ctx) > 0) memcpy(tmp + (size_t)k++ * sz, a + (size_t)j++ * sz, sz);
		else memcpy(tmp + (size_t)k++ * sz, a + (size_t)i++ * sz, sz);
	}
	while (i < mid) memcpy(tmp + (size_t)k++ * sz, a + (size_t)i++ * sz, sz);
	while (j < hi) memcpy(tmp + (size_t)k++ * sz, a + (size_t)j++ * sz, sz);
	memcpy(a + (size_t)lo * sz, tmp, (size_t)k * sz);
}
void js_sort(void *base, int n, size_t sz, JsCmp cmp, void *ctx) {
	if (n < 2) return;
	char stackbuf[4096];
	char *tmp = (size_t)n * sz <= sizeof stackbuf ? stackbuf : malloc((size_t)n * sz);
	msort(base, tmp, 0, n, sz, cmp, ctx);
	if (tmp != stackbuf) free(tmp);
}
static double rand_cmp(const void *a, const void *b, void *c) { (void)a; (void)b; (void)c; return hb.random() - .5; }
int rnd(int n) { return (int)floor(hb.random() * n); }
const char *face_name(int f) { return f == 0 ? "sk" : f == 1 ? "sh" : "bl"; }

/* ------------------------------------------------------------ hex tables */
int inBoard(int q, int r) { int s = q + r; return abs(q) <= hb_R && abs(r) <= hb_R && abs(s) <= hb_R; }
static int grid_ok(HKey k) { int q = HQ(k), r = HR(k); return q >= -HB_RMAX && q <= HB_RMAX && r >= -HB_RMAX && r <= HB_RMAX; }
#define GAT(t, k) ((t)->at[HQ(k) + HB_RMAX][HR(k) + HB_RMAX])
void ht_clear(HexTab *t) { t->n = 0; memset(t->at, 0xff, sizeof t->at); }
int ht_find(const HexTab *t, HKey k) { return grid_ok(k) ? GAT(t, k) : -1; }
const char *ht_get(const HexTab *t, HKey k) { int i = ht_find(t, k); return i < 0 ? NULL : t->val[i]; }
void ht_set(HexTab *t, HKey k, const char *v) {
	if (!grid_ok(k)) return;
	int i = GAT(t, k);
	if (i < 0) { if (t->n >= HB_MAXHEX) return; i = t->n++; t->key[i] = k; GAT(t, k) = (int16_t)i; }
	snprintf(t->val[i], sizeof t->val[i], "%s", v);
}
void ht_del(HexTab *t, HKey k) {
	int i = ht_find(t, k);
	if (i < 0) return;
	GAT(t, k) = -1;
	for (int j = i + 1; j < t->n; j++) {
		t->key[j - 1] = t->key[j]; memcpy(t->val[j - 1], t->val[j], sizeof t->val[0]);
		GAT(t, t->key[j - 1]) = (int16_t)(j - 1);
	}
	t->n--;
}
void zt_clear(ZoneTab *t) { t->n = 0; memset(t->at, 0xff, sizeof t->at); }
int zt_get(const ZoneTab *t, HKey k) { if (!grid_ok(k)) return -1; int i = GAT(t, k); return i < 0 ? -1 : t->seat[i]; }
void zt_set(ZoneTab *t, HKey k, int seat) {
	if (!grid_ok(k)) return;
	int i = GAT(t, k);
	if (i < 0) { if (t->n >= HB_MAXHEX) return; i = t->n++; t->key[i] = k; GAT(t, k) = (int16_t)i; }
	t->seat[i] = (int8_t)seat;
}
void zt_del(ZoneTab *t, HKey k) {
	if (!grid_ok(k)) return;
	int i = GAT(t, k);
	if (i < 0) return;
	GAT(t, k) = -1;
	for (int j = i + 1; j < t->n; j++) { t->key[j - 1] = t->key[j]; t->seat[j - 1] = t->seat[j]; GAT(t, t->key[j - 1]) = (int16_t)(j - 1); }
	t->n--;
}

/* ------------------------------------------------------------ HELPERS */
static int col_ground(const char *c) { int n = 0; for (; *c; c++) if (*c != 't') n++; return n; }
static int col_top(const char *c) { int t = 0; for (; *c; c++) if (*c != 't') t = *c; return t; }
static int col_tree(const char *c) { return strchr(c, 't') != NULL; }
int ground(const HbState *s, HKey k) { const char *c = ht_get(&s->map, k); return c ? col_ground(c) : 0; }
int topT(const HbState *s, HKey k) { const char *c = ht_get(&s->map, k); return c ? col_top(c) : 0; }
const char *structAt(const HbState *s, HKey k) { const char *v = ht_get(&s->strc, k); return v && *v ? v : NULL; }
int structIs(const HbState *s, HKey k, const char *t) { const char *v = structAt(s, k); return v && !strcmp(v, t); }
int hasTree(const HbState *s, HKey k) { const char *c = ht_get(&s->map, k); return (c && *c && col_tree(c)) || structIs(s, k, "wall"); }
int unitAt(const HbState *s, HKey k) {
	for (int i = 0; i < s->nunits; i++) if (s->units[i].hp > 0 && s->units[i].k == k && k != HNONE) return i;
	return -1;
}
int unit_by_id(const HbState *s, const char *id) {
	for (int i = 0; i < s->nunits; i++) if (!strcmp(s->units[i].id, id)) return i;
	return -1;
}
int isBase(const HbState *s, const Unit *u) { (void)s; return hb_cards[u->card].kind == 2; }
void roll_dice(int n, Dice *out) {
	out->n = 0;
	for (int i = 0; i < (n > 0 ? n : 0) && i < HB_MAXDICE; i++) out->f[out->n++] = FACES[rnd(6)];
}
void hb_log(HbState *s, const char *fmt, ...) {
	int n = s->nlog < HB_LOGN ? s->nlog : HB_LOGN - 1;
	memmove(s->log[1], s->log[0], (size_t)n * HB_LOGLEN);
	va_list ap; va_start(ap, fmt);
	vsnprintf(s->log[0], HB_LOGLEN, fmt, ap);
	va_end(ap);
	s->nlog = n + 1;
}
const char *seatName(const HbState *s, int i) {
	static char buf[4][HB_NAMELEN]; static int bi;
	if (i >= 0 && i < HB_MAXP && s->seats[i].present && s->seats[i].name[0]) return s->seats[i].name;
	char *b = buf[bi++ & 3]; snprintf(b, HB_NAMELEN, "Player %d", i + 1); return b;
}
int pts(const HbState *s, int seat) {
	int v = 0;
	if (seat < 0 || seat >= HB_MAXP) return 0;
	for (int i = 0; i < s->narmy[seat]; i++) v += hb_cards[s->army[seat][i]].p;
	return v;
}
int card_index(const char *id) {
	if (!id) return -1;
	for (int i = 0; i < HB_NCARDS_ALL; i++) if (!strcmp(hb_cards[i].id, id)) return i;
	return -1;
}
int level_index(const char *name) { for (int i = 0; i < 5; i++) if (!strcmp(hb_level_key[i], name)) return i; return LV_NONE; }
int classic(const HbState *s) { return s->has_rules && !strcmp(s->rules, "classic"); }
int maxRounds(const HbState *s) { int R = s->R ? s->R : 9; return classic(s) ? 40 : (s->n >= 5 ? 14 : 10) + (R - 11 > 0 ? R - 11 : 0); }
int isBot(const HbState *s, int i) { return s->has_bots && i >= 0 && i < HB_MAXP && s->bots[i] != LV_NONE; }
static int figH(int c) { return hb_cards[c].figh; }
static int turnsPer(int n) { return n >= 5 ? 2 : 3; }
static int boardR(int n) { return n >= 5 ? 11 : 9; }
static const char UNDER_FROM[] = "wlgnimpxcsdr", UNDER_TO[] = "drdrdddrcsdr";
static int under_of(int top) { const char *p = top ? strchr(UNDER_FROM, top) : NULL; return p ? UNDER_TO[p - UNDER_FROM] : 0; }
static const char *SEATC[6] = {"#e0533d", "#3d8fe0", "#e0b13d", "#4cb86a", "#9a6ae0", "#2ec4b6"};

/* ------------------------------------------------------------ MAP GENERATION */
static void make_col(char *out, int h, int top, int under, int tree) {
	int n = 0;
	int u = under ? under : (under_of(top) ? under_of(top) : 'd');
	for (int i = 0; i < h - 1 && n < 10; i++) out[n++] = (char)u;
	out[n++] = (char)top;
	if (tree) out[n++] = 't';
	out[n] = 0;
}
void genMap(HbState *s, HexTab *m, const char *kind) {
	(void)s;
	ht_clear(m);
	double sd = hb.random() * 100;
	int R = hb_R;
	for (int q = -R; q <= R; q++) for (int r = -R; r <= R; r++) {
		if (!inBoard(q, r)) continue;
		double x = q + r / 2.0, y = r * 0.866;
		double n = sin(x * .36 + sd) + cos(y * .41 + sd * 1.3) + .6 * sin((x + y) * .27 + sd * .7) + .4 * cos((x - y) * .5 + sd * 2.1);
		int road = fabs(y - sin(x * .35 + sd) * 2.2) < .55 || fabs(x + cos(y * .3 + sd) * 2) < .5;
		int h, top, under = 0, tree = 0;
		double n2 = sin(x * .62 + sd * 3.1) + cos(y * .58 + sd * 1.7) + .5 * sin((x - y) * .9 + sd * .3);
		if (!strcmp(kind, "flat")) {
			h = 1; top = hb.random() < .07 ? 's' : 'g'; if (hb.random() < .05) h = 2;
			if (n2 > 1.55) { top = 'i'; h = 1; } else if (n2 < -1.55) { top = 'm'; h = 1; }
			if (road) top = 'p';
			tree = top == 'g' && hb.random() < .04;
		} else if (!strcmp(kind, "lava")) {
			double rift = fabs(x + sin(y * .45 + sd) * 1.6);
			if (rift < 1.3) { h = 1; top = 'l'; if (fabs(y) < 1.2 || fabs(y - 5) < .7 || fabs(y + 5) < .7) { h = 2; top = 'r'; } }
			else {
				double v = js_round(2 + n * 1.1); h = (int)fmax(1, fmin(6, v));
				top = h >= 4 ? 'r' : (hb.random() < .35 ? 's' : 'd');
				if (h >= 5 && hb.random() < .12) top = 'x';
			}
		} else if (!strcmp(kind, "islands")) {
			double d1 = js_hypot2(x - 4.2, y - 1), d2 = js_hypot2(x + 4.2, y + 1), d = fmin(d1, d2);
			if (d > 5.2 + sin(sd + x) * .6 && !(fabs(y) < .9 && fabs(x) < 3)) { h = 1; top = 'w'; }
			else {
				h = (int)fmax(1, fmin(6, js_round(4.2 - d * .55 + n * .6)));
				top = h >= 5 ? 'r' : (d > 4.3 ? 's' : 'g');
				tree = top == 'g' && hb.random() < .08;
				if (fabs(y) < .9 && fabs(x) < 3) { h = 1; top = 'p'; tree = 0; }
			}
		} else if (!strcmp(kind, "frozen")) {
			h = (int)fmax(1, fmin(8, js_round(2.6 + n * 1.6)));
			top = h <= 1 ? 'i' : h >= 5 ? (hb.random() < .3 ? 'r' : 'n') : (hb.random() < .12 ? 'i' : 'n');
			under = h >= 4 ? 'r' : 'd';
			if (road && h <= 4) { top = 'p'; h = h > 2 ? h : 2; }
			tree = top == 'n' && h <= 4 && hb.random() < .07;
			if (h >= 6 && hb.random() < .1) top = 'x';
		} else if (!strcmp(kind, "swamp")) {
			h = (int)fmax(1, fmin(4, js_round(1.6 + n * .8)));
			top = h <= 1 ? (hb.random() < .55 ? 'w' : 'm') : (hb.random() < .45 ? 'm' : 'g');
			tree = top != 'w' && hb.random() < .12;
			if (road && h >= 1) { top = 'p'; tree = 0; }
		} else if (!strcmp(kind, "castle")) {
			double d = js_hypot2(x, y);
			h = (int)fmax(1, fmin(4, js_round(1.6 + n * .7)));
			top = hb.random() < .06 ? 's' : 'g';
			tree = hb.random() < .05;
			if (d > 3.2 && d < 4.3) {
				h = 4; top = 'c'; tree = 0;
				if (fabs(atan2(y, x) - M_PI / 2) < .32 || fabs(atan2(y, x) + M_PI / 2) < .32) { h = 2; top = 'p'; }
			} else if (d <= 3.2) { h = 2; top = d < 1.1 ? 'x' : 'c'; tree = 0; if (d < 1.1) h = 3; }
			else if (d >= 4.3 && d < 5.2) { h = 1; top = 'w'; tree = 0; }
			if (road && d >= 5.2) { top = 'p'; tree = 0; }
			if (fabs(x) < 0.6 && d >= 4.3 && d < 5.2) { h = 2; top = 'p'; }
		} else {
			h = (int)fmax(1, fmin(7, js_round(2.3 + n * 1.25)));
			top = h <= 1 ? 'w' : h >= 5 ? 'r' : (hb.random() < .07 ? 's' : 'g');
			if (top == 'g' && h <= 2 && n2 < -1.25) top = 'm';
			if (road && (top == 'g' || top == 'm') && h <= 3) top = 'p';
			tree = top == 'g' && hb.random() < .055;
			if (h >= 5 && hb.random() < .06) top = 'x';
		}
		char col[16]; make_col(col, h, top, under, tree);
		ht_set(m, HK(q, r), col);
	}
}

typedef struct { const HexTab *map; HexTab *st; } GsCtx;
static int gs_top(const HexTab *map, HKey k) { const char *c = ht_get(map, k); return c ? col_top(c) : 0; }
static int gs_mid(HKey k) { int m = hb_R - 4 > 3 ? hb_R - 4 : 3; return dist_qr(HQ(k), HR(k), 0, 0) <= m; }
static void gs_pick(const HexTab *map, HexTab *st, const HKey *keys, int nk, const char *t, int n, int (*f)(const HexTab *, HKey)) {
	HKey *c = malloc(sizeof(HKey) * (size_t)(nk ? nk : 1)); int nc = 0;
	for (int i = 0; i < nk; i++) if (!ht_get(st, keys[i]) && f(map, keys[i])) c[nc++] = keys[i];
	js_sort(c, nc, sizeof(HKey), rand_cmp, NULL);
	for (int i = 0; i < nc && i < n; i++) ht_set(st, c[i], t);
	free(c);
}
static int f_c(const HexTab *m, HKey k) { return gs_top(m, k) == 'c'; }
static int f_c_notmid(const HexTab *m, HKey k) { return gs_top(m, k) == 'c' && !gs_mid(k); }
static int f_c_mid(const HexTab *m, HKey k) { return gs_top(m, k) == 'c' && gs_mid(k); }
static int f_mid(const HexTab *m, HKey k) { (void)m; return gs_mid(k); }
static int f_mid_dry(const HexTab *m, HKey k) { int t = gs_top(m, k); return gs_mid(k) && t != 'w' && t != 'l'; }
static int f_w(const HexTab *m, HKey k) { return gs_top(m, k) == 'w'; }
void genStruct(HbState *s, const char *kind, const HexTab *map, HexTab *st) {
	(void)s;
	ht_clear(st);
	HKey *keys = malloc(sizeof(HKey) * (size_t)(map->n ? map->n : 1)); int nk = 0;
	for (int i = 0; i < map->n; i++) { HKey k = map->key[i]; if (inBoard(HQ(k), HR(k)) && !col_tree(map->val[i])) keys[nk++] = k; }
	if (!strcmp(kind, "castle")) { gs_pick(map, st, keys, nk, "tower", 2, f_c); gs_pick(map, st, keys, nk, "wall", 4, f_c_notmid); gs_pick(map, st, keys, nk, "shrine", 1, f_c_mid); }
	else if (!strcmp(kind, "flat")) { gs_pick(map, st, keys, nk, "ruins", 3, f_mid); gs_pick(map, st, keys, nk, "wall", 3, f_mid); }
	else { gs_pick(map, st, keys, nk, "ruins", 2, f_mid_dry); gs_pick(map, st, keys, nk, "bridge", 2, f_w); gs_pick(map, st, keys, nk, "shrine", 1, f_mid_dry); gs_pick(map, st, keys, nk, "tower", 1, f_mid_dry); }
	free(keys);
}

static int okZone(const HbState *s, HKey k) { return ground(s, k) > 0 && !hasTree(s, k) && topT(s, k) != 'l' && zt_get(&s->zones, k) < 0; }
void autoZones(HbState *s, int need) {
	int n = s->n;
	zt_clear(&s->zones);
	for (int i = 0; i < n; i++) {
		double ang = M_PI / 2 + i * 2 * M_PI / n, dx = cos(ang), dy = sin(ang);
		int bq = 0, br = 0, found = 0; double bv = -1e9;
		for (int j = 0; j < s->map.n; j++) {
			int q = HQ(s->map.key[j]), r = HR(s->map.key[j]);
			double x = q + r / 2.0, y = r * .866, v = x * dx + y * dy;
			if (v > bv) { bv = v; bq = q; br = r; found = 1; }
		}
		if (found) growZone(s, i, bq, br, need ? need : 14);
	}
}
int zoneAnchor(const HbState *s, int seat, int *oq, int *or_) {
	int n = 0; double x = 0, y = 0;
	for (int i = 0; i < s->zones.n; i++) if (s->zones.seat[i] == seat) { x += HQ(s->zones.key[i]); y += HR(s->zones.key[i]); n++; }
	if (!n) return 0;
	*oq = (int)js_round(x / n); *or_ = (int)js_round(y / n);
	return 1;
}
typedef struct { HKey k; double d; } KD;
static double kd_cmp(const void *a, const void *b, void *c) { (void)c; return ((const KD *)a)->d - ((const KD *)b)->d; }
void growZone(HbState *s, int seat, int aq, int ar, int need) {
	int have = 0;
	for (int i = 0; i < s->zones.n; i++) if (s->zones.seat[i] == seat) have++;
	int want = need - have;
	if (want <= 0) return;
	KD *c = malloc(sizeof(KD) * (size_t)(s->map.n ? s->map.n : 1)); int nc = 0;
	for (int i = 0; i < s->map.n; i++) {
		HKey k = s->map.key[i];
		if (!okZone(s, k)) continue;
		c[nc].k = k; c[nc].d = dist_qr(HQ(k), HR(k), aq, ar) + (topT(s, k) == 'w' ? 2.5 : 0); nc++;
	}
	js_sort(c, nc, sizeof(KD), kd_cmp, NULL);
	for (int i = 0; i < nc; i++) { if (want <= 0) break; zt_set(&s->zones, c[i].k, seat); want--; }
	free(c);
}
static int struct_known(const char *t) { for (int i = 0; i < 5; i++) if (!strcmp(hb_struct_info[i].key, t)) return 1; return 0; }
int structOk(const HbState *s, HKey k, const char *t) {
	const char *c = ht_get(&s->map, k);
	if (!c || !*c) return 0;
	int tt = topT(s, k);
	return !strcmp(t, "bridge") ? tt == 'w' : tt != 'w' && tt != 'l';
}
void normStruct(HbState *s) {
	if (!s->has_struct) return;
	for (int i = 0; i < s->strc.n;) {
		HKey k = s->strc.key[i]; char t[16]; snprintf(t, sizeof t, "%s", s->strc.val[i]);
		if (!struct_known(t) || !structOk(s, k, t)) { ht_del(&s->strc, k); continue; }
		const char *c = ht_get(&s->map, k);
		if (c && col_tree(c)) { char g[16]; int n = 0; for (; *c; c++) if (*c != 't') g[n++] = *c; g[n] = 0; ht_set(&s->map, k, g); }
		if (!strcmp(t, "wall")) zt_del(&s->zones, k);
		i++;
	}
}
int prebuilt_index(const char *id) { for (int i = 0; i < HB_NPREBUILT; i++) if (!strcmp(hb_prebuilt_info[i].id, id)) return i; return -1; }
int board_size_index(int R) { for (int i = 0; i < 4; i++) if (hb_board_r[i] == R) return i; return 0; }
static void load_tab(HexTab *t, int n, const HbHexQR *k, const char *vals) {
	ht_clear(t);
	const char *p = vals;
	for (int i = 0; i < n; i++) {
		char v[16]; int m = 0;
		while (*p && *p != '|' && m < 15) v[m++] = *p++;
		v[m] = 0; if (*p == '|') p++;
		ht_set(t, HK(k[i].q, k[i].r), v);
	}
}
void dryZones(HbState *s) {
	/* seats: zone hexes grouped by seat, seats in ascending order (JavaScript's integer keys) */
	for (int sd = 0; sd < HB_MAXP; sd++) {
		HKey ks[HB_MAXHEX]; int nks = 0;
		for (int i = 0; i < s->zones.n; i++) if (s->zones.seat[i] == sd) ks[nks++] = s->zones.key[i];
		if (!nks) continue;
		int want = nks; double cx = 0, cy = 0;
		for (int i = 0; i < nks; i++) { int q = HQ(ks[i]), r = HR(ks[i]); cx += q + r / 2.0; cy += r * .866; }
		cx /= want; cy /= want;
#define WET(k) (topT(s, k) == 'w' || topT(s, k) == 'l' || hasTree(s, k))
		int have = 0;
		for (int i = 0; i < nks; i++) { if (WET(ks[i])) zt_del(&s->zones, ks[i]); }
		for (int i = 0; i < nks; i++) if (!WET(ks[i])) have++;
		KD *c = malloc(sizeof(KD) * (size_t)(s->map.n ? s->map.n : 1)); int nc = 0;
		for (int i = 0; i < s->map.n; i++) {
			HKey k = s->map.key[i];
			if (zt_get(&s->zones, k) >= 0 || WET(k) || (s->has_struct && structAt(s, k))) continue;
			int q = HQ(k), r = HR(k);
			c[nc].k = k; c[nc].d = js_hypot2(q + r / 2.0 - cx, r * .866 - cy); nc++;
		}
		js_sort(c, nc, sizeof(KD), kd_cmp, NULL);
		for (int i = 0; i < nc; i++) { if (have >= want) break; zt_set(&s->zones, c[i].k, sd); have++; }
		free(c);
#undef WET
	}
}
void applyPrebuilt(HbState *s, int id) {
	if (s->R) hb_R = s->R;
	const HbPrebuilt *p = &hb_prebuilt[board_size_index(hb_R)][id];
	load_tab(&s->map, p->nmap, p->mk, p->mcol);
	load_tab(&s->strc, p->nstruct, p->sk, p->sval); s->has_struct = 1;
	load_tab(&s->deco, p->ndeco, p->dk, p->dval); s->has_deco = 1;
	snprintf(s->mapName, sizeof s->mapName, "%s", hb_prebuilt_info[id].name); s->mapName_state = 2;
	zt_clear(&s->zones);
	autoZones(s, 0);
	dryZones(s);
	normStruct(s);
}

/* ------------------------------------------------------------ STATE */
static void free_extra(char **p) { free(*p); *p = NULL; }
void hb_state_free(HbState *s) {
	free_extra(&s->extra); free_extra(&s->turn.extra); free_extra(&s->pend.extra);
	free_extra(&s->draft_extra); free_extra(&s->deploy_extra);
	for (int i = 0; i < HB_MAXP; i++) free_extra(&s->seats[i].extra);
	for (int i = 0; i < s->nunits; i++) free_extra(&s->units[i].extra);
}
void hb_state_init(HbState *s) {
	memset(s, 0, sizeof *s);
	ht_clear(&s->map); ht_clear(&s->strc); ht_clear(&s->deco); zt_clear(&s->zones);
	for (int i = 0; i < HB_MAXP; i++) s->bots[i] = LV_NONE;
	s->winner = -2; s->turn.card = -1;
}
static char *dupx(const char *p) { if (!p) return NULL; size_t n = strlen(p) + 1; char *d = malloc(n); memcpy(d, p, n); return d; }
void hb_state_copy(HbState *d, const HbState *s) {
	memcpy(d, s, sizeof *s);
	d->extra = dupx(s->extra); d->turn.extra = dupx(s->turn.extra); d->pend.extra = dupx(s->pend.extra);
	d->draft_extra = dupx(s->draft_extra); d->deploy_extra = dupx(s->deploy_extra);
	for (int i = 0; i < HB_MAXP; i++) d->seats[i].extra = dupx(s->seats[i].extra);
	for (int i = 0; i < s->nunits; i++) d->units[i].extra = dupx(s->units[i].extra);
}
void newState(HbState *s, const char *code, const char *host, int n, int budget, int R) {
	hb_state_free(s);
	hb_state_init(s);
	hb_R = R ? R : boardR(n);
	s->v = 1; s->rev = 0;
	snprintf(s->code, sizeof s->code, "%s", code);
	s->phase = PH_LOBBY;
	snprintf(s->host, sizeof s->host, "%s", host);
	s->n = n; s->budget = budget;
	snprintf(s->rules, sizeof s->rules, "classic"); s->has_rules = 1;
	s->manual = 1; s->has_manual = 1;
	snprintf(s->turnOrder, sizeof s->turnOrder, "fixed"); s->has_turnOrder = 1;
	s->has_struct = 1;
	s->born = hb.now + hb.random();
	s->R = hb_R;
	genMap(s, &s->map, "hills");
	s->has_army = 1;
	s->draft_present = 0; s->deploy_present = 0; s->turn.present = 0;
	s->has_roll = 1; s->roll.present = 0;
	s->has_winner = 1; s->winner = -2;
	s->updated = hb.now;
	autoZones(s, 0);
}
void commit_begin(HbState *s) { (void)s; }
static void base36(double x, char *out, int maxn) {   /* the 5 characters after "0." in x.toString(36) */
	int n = 0;
	for (int i = 0; i < maxn; i++) { x *= 36; int d = (int)x; x -= d; out[n++] = (char)(d < 10 ? '0' + d : 'a' + d - 10); }
	out[n] = 0;
}
void commit_end(HbState *s) {
	s->rev = s->rev + 1;
	char b[8]; base36(hb.random(), b, 5);
	snprintf(s->w, sizeof s->w, "%s:%s", hb.myId, b);
	s->updated = hb.now;
}

/* ------------------------------------------------------------ PHASE ACTIONS */
static void clear_turn(Turn *t) { free(t->extra); memset(t, 0, sizeof *t); t->card = -1; }
void startDraft(HbState *s) {
	s->has_initRank = 0; s->has_pend = 0; s->pend.present = 0;
	s->phase = PH_DRAFT;
	s->has_army = 1;
	for (int i = 0; i < HB_MAXP; i++) { s->narmy[i] = 0; s->has_armyseat[i] = i < s->n; }
	s->draft_present = 1; s->draft_step = 0; memset(s->draft_passed, 0, sizeof s->draft_passed); free_extra(&s->draft_extra);
	for (int i = 0; i < s->nunits; i++) free_extra(&s->units[i].extra);
	s->nunits = 0;
	clear_turn(&s->turn);
	s->has_winner = 1; s->winner = -2;
	s->has_roll = 1; s->roll.present = 0;
	hb_log(s, "Draft begins. Snake order, %d points each.", s->budget);
	normDraft(s);
}
int draftSeat(const HbState *s) { int n = s->n, st = s->draft_step, rd = st / n, ix = st % n; return rd % 2 == 0 ? ix : n - 1 - ix; }
static int taken_has(const HbState *s, int seat, int c) { for (int i = 0; i < s->narmy[seat]; i++) if (s->army[seat][i] == c) return 1; return 0; }
int budgetFor(const HbState *s, int seat) {
	int lv = isBot(s, seat) ? s->bots[seat] : LV_NONE;
	double bonus = lv == LV_BEGINNER ? -.15 : lv == LV_BRUTAL ? .25 : 0;
	return (int)js_round(s->budget * (1 + bonus) / 5) * 5;
}
int canAfford(const HbState *s, int seat) {
	int left = budgetFor(s, seat) - pts(s, seat);
	for (int c = 0; c < HB_NCARDS; c++) if (!taken_has(s, seat, c) && hb_cards[c].p <= left) return 1;
	return 0;
}
static int npassed(const HbState *s) { int n = 0; for (int i = 0; i < HB_MAXP; i++) n += s->draft_passed[i] ? 1 : 0; return n; }
void normDraft(HbState *s) {
	for (int guard = 0; guard < 200; guard++) {
		if (npassed(s) >= s->n) { finishDraft(s); return; }
		int seat = draftSeat(s);
		if (s->draft_passed[seat]) { s->draft_step++; continue; }
		if (!canAfford(s, seat)) { s->draft_passed[seat] = 1; hb_log(s, "%s is out of picks.", seatName(s, seat)); s->draft_step++; continue; }
		return;
	}
}
void draftPick(HbState *s, int cid) {
	int seat = draftSeat(s);
	if (taken_has(s, seat, cid)) return;
	if (s->narmy[seat] < HB_MAXARMY) s->army[seat][s->narmy[seat]++] = (int16_t)cid;
	hb_log(s, "%s drafts %s.", seatName(s, seat), hb_cards[cid].n);
	s->draft_step++;
	normDraft(s);
}
void draftPass(HbState *s) {
	int seat = draftSeat(s);
	s->draft_passed[seat] = 1;
	hb_log(s, "%s stops drafting.", seatName(s, seat));
	s->draft_step++;
	normDraft(s);
}
static void add_unit(HbState *s, const char *id, int card, int o) {
	if (s->nunits >= HB_MAXUNITS) return;
	Unit *u = &s->units[s->nunits++];
	memset(u, 0, sizeof *u);
	snprintf(u->id, sizeof u->id, "%s", id); u->card = (int16_t)card; u->o = (int8_t)o; u->hp = hb_cards[card].hp; u->k = HNONE;
}
void finishDraft(HbState *s) {
	for (int i = 0; i < s->nunits; i++) free_extra(&s->units[i].extra);
	s->nunits = 0;
	for (int i = 0; i < s->n; i++) for (int j = 0; j < s->narmy[i]; j++) {
		int cid = s->army[i][j]; const HbCard *c = &hb_cards[cid]; char id[HB_IDLEN];
		for (int f = 0; f < c->f; f++) { snprintf(id, sizeof id, "%d-%s-%d", i, c->id, f); add_unit(s, id, cid, i); }
		if (c->base >= 0) { snprintf(id, sizeof id, "%d-%s-base", i, c->id); add_unit(s, id, c->base, i); }
	}
	for (int i = 0; i < s->n; i++) {
		int need = 0; for (int j = 0; j < s->nunits; j++) if (s->units[j].o == i) need++;
		int q, r; if (zoneAnchor(s, i, &q, &r)) growZone(s, i, q, r, need + 2);
	}
	s->phase = PH_DEPLOY;
	s->deploy_present = 1; s->deploy_seat = -1; s->deploy_has_ready = 1; memset(s->deploy_ready, 0, sizeof s->deploy_ready); free_extra(&s->deploy_extra);
	nextDeploy(s);
	hb_log(s, "Draft complete. Everyone deploys at the same time: place your figures in your start zone, then press Ready.");
}
int deploySeats(const HbState *s, int *out) {
	int n = 0;
	for (int i = 0; i < s->n; i++) for (int j = 0; j < s->nunits; j++) if (s->units[j].o == i) { out[n++] = i; break; }
	return n;
}
void nextDeploy(HbState *s) {
	s->deploy_has_ready = 1;
	int seats[HB_MAXP], n = deploySeats(s, seats);
	for (int i = 0; i < n; i++) if (!s->deploy_ready[seats[i]]) { s->deploy_seat = seats[i]; return; }
	startBattle(s);
}
void setReady(HbState *s, int seat, int on) {
	if (s->phase != PH_DEPLOY) return;
	s->deploy_has_ready = 1;
	if (on) {
		if (s->deploy_ready[seat]) return;
		autoDeploy(s, seat); s->deploy_ready[seat] = 1;
		hb_log(s, "%s is ready.", seatName(s, seat));
	} else {
		s->deploy_ready[seat] = 0;
		hb_log(s, "%s is changing their deployment.", seatName(s, seat));
	}
	nextDeploy(s);
}
void autoDeploy(HbState *s, int seat) {
	HKey free_[HB_MAXHEX]; int nf = 0;
	for (int i = 0; i < s->zones.n; i++) { HKey k = s->zones.key[i]; if (s->zones.seat[i] == seat && unitAt(s, k) < 0 && !hasTree(s, k)) free_[nf++] = k; }
	js_sort(free_, nf, sizeof(HKey), rand_cmp, NULL);
	for (int i = 0; i < s->nunits; i++) {
		Unit *u = &s->units[i];
		if (u->o == seat && u->k == HNONE) { if (nf > 0) u->k = free_[--nf]; }
	}
}
void startBattle(HbState *s) {
	s->phase = PH_BATTLE;
	clear_turn(&s->turn); s->turn.present = 1; s->turn.fl = TF_ROUND; s->turn.round = 0;
	newRound(s);
	checkWin(s);
}
int aliveSeats(const HbState *s, int *out) {
	int n = 0;
	for (int i = 0; i < s->nunits; i++) {
		const Unit *u = &s->units[i];
		if (!(u->hp > 0 && u->k != HNONE && !isBase(s, u))) continue;
		int dup = 0; for (int j = 0; j < n; j++) if (out[j] == u->o) dup = 1;
		if (!dup) out[n++] = u->o;
	}
	return n;
}
static void reset_turn_moves(Turn *t) { memset(t->moved, 0, sizeof t->moved); memset(t->atk, 0, sizeof t->atk); }
typedef struct { int i, r; } IR;
static double ir_fixed(const void *a, const void *b, void *c) { (void)c; return ((const IR *)a)->i - ((const IR *)b)->i; }
static double ir_init(const void *a, const void *b, void *c) {
	(void)c; int d = ((const IR *)b)->r - ((const IR *)a)->r;
	return d ? d : hb.random() - .5;
}
static void join_names(const HbState *s, const int *seats, int n, char *out, size_t cap, const char *sep) {
	out[0] = 0; size_t l = 0;
	for (int i = 0; i < n; i++) l += (size_t)snprintf(out + l, l < cap ? cap - l : 0, "%s%s", i ? sep : "", seatName(s, seats[i]));
}
void newRound(HbState *s) {
	Turn *t = &s->turn;
	t->round++;
	if (t->round > maxRounds(s)) { endByPoints(s); return; }
	if (classic(s)) {
		t->fl |= TF_STAGE | TF_ORDERS | TF_ORDER | TF_IDX | TF_SEAT | TF_MARKER | TF_CARD | TF_ATTACKING | TF_MOVED | TF_ATK;
		t->stage = ST_ORDERS; memset(t->has_orders, 0, sizeof t->has_orders);
		t->norder = 0; t->order_obj = 0; t->idx = -1; t->seat = -1; t->marker = 0; t->card = -1; t->attacking = 0;
		reset_turn_moves(t);
		hb_log(s, "Round %d: everyone secretly places order markers 1, 2, 3 and X.", t->round);
		return;
	}
	int alive[HB_MAXP], na = aliveSeats(s, alive);
	int fixed = !strcmp(s->turnOrder, "fixed");
	int kept[HB_MAXP], nk = 0, has_kept = 0;
	if (!fixed) { nk = keptOrder(s, kept); has_kept = nk >= 0; }
	IR rolls[HB_MAXP]; int nr = 0;
	if (has_kept) { for (int i = 0; i < nk; i++) { rolls[nr].i = kept[i]; rolls[nr++].r = 0; } }
	else {
		for (int i = 0; i < na; i++) { rolls[nr].i = alive[i]; rolls[nr++].r = fixed ? 0 : 1 + rnd(20); }
		js_sort(rolls, nr, sizeof(IR), fixed ? ir_fixed : ir_init, NULL);
	}
	if (!fixed && !has_kept) { s->has_initRank = 1; s->ninit = nr; for (int i = 0; i < nr; i++) s->initRank[i] = (int8_t)rolls[i].i; }
	char buf[HB_LOGLEN]; size_t l = 0; buf[0] = 0;
	for (int i = 0; i < nr; i++) {
		if (fixed || has_kept) l += (size_t)snprintf(buf + l, sizeof buf - l, "%s%s", i ? ", " : "", seatName(s, rolls[i].i));
		else l += (size_t)snprintf(buf + l, sizeof buf - l, "%s%s %d", i ? ", " : "", seatName(s, rolls[i].i), rolls[i].r);
		if (l >= sizeof buf) l = sizeof buf - 1;
	}
	hb_log(s, "Round %d%s%s.", t->round, fixed ? " turn order: " : has_kept ? " turn order (from the opening initiative roll): " : " initiative: ", buf);
	t->norder = 0; t->order_obj = 0;
	for (int k = 0; k < turnsPer(s->n); k++) for (int i = 0; i < nr; i++) if (t->norder < HB_MAXORDER) t->order[t->norder++].i = (int8_t)rolls[i].i;
	t->fl |= TF_ORDER | TF_IDX | TF_SEAT | TF_CARD | TF_ATTACKING | TF_MOVED | TF_ATK;
	t->idx = 0; t->seat = t->norder ? t->order[0].i : -1; t->card = -1; t->attacking = 0;
	reset_turn_moves(t);
}
int cardsAlive(const HbState *s, int seat, int16_t *out) {
	int n = 0;
	for (int i = 0; i < s->nunits; i++) {
		const Unit *u = &s->units[i];
		if (!(u->o == seat && u->hp > 0 && u->k != HNONE && !isBase(s, u))) continue;
		int dup = 0; for (int j = 0; j < n; j++) if (out[j] == u->card) dup = 1;
		if (!dup) out[n++] = u->card;
	}
	return n;
}
int needOrders(const HbState *s, int *out) {
	if (!(s->phase == PH_BATTLE && classic(s) && s->turn.stage == ST_ORDERS)) return 0;
	int alive[HB_MAXP], na = aliveSeats(s, alive), n = 0;
	for (int i = 0; i < na; i++) if (!s->turn.has_orders[alive[i]]) out[n++] = alive[i];
	return n;
}
int keptOrder(const HbState *s, int *out) {   /* -1 = null */
	if (!s->has_initRank) return -1;
	int alive[HB_MAXP], na = aliveSeats(s, alive), n = 0;
	for (int i = 0; i < s->ninit; i++) for (int j = 0; j < na; j++) if (alive[j] == s->initRank[i]) { out[n++] = s->initRank[i]; break; }
	for (int j = 0; j < na; j++) { int in = 0; for (int i = 0; i < n; i++) if (out[i] == alive[j]) in = 1; if (!in) out[n++] = alive[j]; }
	return n;
}
static int manual_human_alive(const HbState *s, const int *alive, int na) { for (int i = 0; i < na; i++) if (!isBot(s, alive[i])) return 1; return 0; }
/* initiative: everyone rolls a d20; tied players roll again among themselves */
typedef struct { int nr[HB_MAXP]; int r[HB_MAXP][32]; } Roll20;
static double int_desc(const void *a, const void *b, void *c) { (void)c; return *(const int *)b - *(const int *)a; }
static double int_asc(const void *a, const void *b, void *c) { (void)c; return *(const int *)a - *(const int *)b; }
static int resolve_init(Roll20 *rr, int *g, int ng, int depth, int *out) {
	if (ng <= 1 && depth > 0) { memcpy(out, g, sizeof(int) * (size_t)ng); return ng; }
	if (depth > 25) { js_sort(g, ng, sizeof(int), rand_cmp, NULL); memcpy(out, g, sizeof(int) * (size_t)ng); return ng; }
	for (int i = 0; i < ng; i++) { int x = 1 + rnd(20); if (rr->nr[g[i]] < 32) rr->r[g[i]][rr->nr[g[i]]++] = x; }
	int vals[HB_MAXP], nv = 0;
	for (int i = 0; i < ng; i++) { int v = rr->r[g[i]][rr->nr[g[i]] - 1], d = 0; for (int j = 0; j < nv; j++) if (vals[j] == v) d = 1; if (!d) vals[nv++] = v; }
	js_sort(vals, nv, sizeof(int), int_desc, NULL);
	int n = 0;
	for (int j = 0; j < nv; j++) {
		int grp[HB_MAXP], ngp = 0;
		for (int i = 0; i < ng; i++) if (rr->r[g[i]][rr->nr[g[i]] - 1] == vals[j]) grp[ngp++] = g[i];
		if (ngp > 1) n += resolve_init(rr, grp, ngp, depth + 1, out + n);
		else { memcpy(out + n, grp, sizeof(int) * (size_t)ngp); n += ngp; }
	}
	return n;
}
static void fmt_hist(char *b, size_t cap, const int *v, int n) {
	size_t l = 0; b[0] = 0;
	for (int i = 0; i < n; i++) { l += (size_t)snprintf(b + l, l < cap ? cap - l : 0, "%s%d", i ? "\xe2\x86\x92" : "", v[i]); if (l >= cap) l = cap - 1; }
}
void submitOrders(HbState *s, int seat, const int16_t ord[4]) {
	Turn *t = &s->turn;
	if (!(s->phase == PH_BATTLE && classic(s) && t->stage == ST_ORDERS) || t->has_orders[seat]) return;
	t->has_orders[seat] = 1; memcpy(t->orders[seat], ord, sizeof t->orders[seat]);
	hb_log(s, "%s has placed order markers.", seatName(s, seat));
	int tmp[HB_MAXP];
	if (needOrders(s, tmp)) return;
	int fixed = !strcmp(s->turnOrder, "fixed");
	int kept[HB_MAXP], nk;
	if (!fixed && (nk = keptOrder(s, kept)) >= 0) {
		char b[HB_LOGLEN]; join_names(s, kept, nk, b, sizeof b, ", ");
		hb_log(s, "Round %d turn order (from the opening initiative roll): %s.", t->round, b);
		startOrderPlay(s, kept, nk); return;
	}
	int alive[HB_MAXP], na = aliveSeats(s, alive);
	if (!fixed && manualOn(s) && manual_human_alive(s, alive, na)) {
		t->stage = ST_INIT; t->fl |= TF_INIT;
		Init *it = &t->init; memset(it, 0, sizeof *it); it->present = 1;
		it->nb = 1; it->blen[0] = (int8_t)na; for (int i = 0; i < na; i++) it->bucket[0][i] = (int8_t)alive[i];
		it->bi = 0; it->ng = na; for (int i = 0; i < na; i++) { it->group[i] = (int8_t)alive[i]; it->has_hist[alive[i]] = 1; }
		it->tie = 0;
		hb_log(s, "Round %d: everyone rolls a d20 for initiative.", t->round);
		return;
	}
	int ranked[HB_MAXP], nr;
	static Roll20 rr; memset(&rr, 0, sizeof rr);
	if (fixed) {
		memcpy(ranked, alive, sizeof(int) * (size_t)na); nr = na;
		js_sort(ranked, nr, sizeof(int), int_asc, NULL);
		char b[HB_LOGLEN]; join_names(s, ranked, nr, b, sizeof b, ", ");
		hb_log(s, "Round %d turn order: %s.", t->round, b);
	} else {
		int g[HB_MAXP]; memcpy(g, alive, sizeof(int) * (size_t)na);
		nr = resolve_init(&rr, g, na, 0, ranked);
		s->has_initRank = 1; s->ninit = nr; for (int i = 0; i < nr; i++) s->initRank[i] = (int8_t)ranked[i];
		char b[HB_LOGLEN]; size_t l = 0; b[0] = 0;
		for (int i = 0; i < nr; i++) { char h[160]; fmt_hist(h, sizeof h, rr.r[ranked[i]], rr.nr[ranked[i]]); l += (size_t)snprintf(b + l, l < sizeof b ? sizeof b - l : 0, "%s%s %s", i ? ", " : "", seatName(s, ranked[i]), h); if (l >= sizeof b) l = sizeof b - 1; }
		hb_log(s, "Round %d initiative: %s.", t->round, b);
	}
	startOrderPlay(s, ranked, nr);
}
void startOrderPlay(HbState *s, const int *ranked, int n) {
	Turn *t = &s->turn;
	t->norder = 0; t->order_obj = 1;
	for (int m = 1; m <= 3; m++) for (int i = 0; i < n; i++) if (t->norder < HB_MAXORDER) { t->order[t->norder].i = (int8_t)ranked[i]; t->order[t->norder++].m = (int8_t)m; }
	t->fl |= TF_STAGE | TF_ORDER | TF_IDX;
	t->stage = ST_PLAY; t->idx = -1;
	t->fl &= ~TF_INIT; t->init.present = 0;
	nextTurn(s);
}
int rollInit(HbState *s, int seat) {
	Turn *t = &s->turn;
	if (!t->present || !(t->fl & TF_INIT) || !t->init.present || t->stage != ST_INIT) return 0;
	Init *it = &t->init;
	int in = 0; for (int i = 0; i < it->ng; i++) if (it->group[i] == seat) in = 1;
	if (!in || it->has_cur[seat]) return 0;
	int r = 1 + rnd(20);
	it->has_cur[seat] = 1; it->cur[seat] = (int16_t)r;
	if (it->nhist[seat] < 32) it->hist[seat][it->nhist[seat]++] = (int16_t)r;
	s->has_lastThrow = 1; s->lastThrow.present = 1; s->lastThrow.id = hb.random(); s->lastThrow.init = 1; s->lastThrow.n20 = r; s->lastThrow.seat20 = (int8_t)seat; s->lastThrow.faces.n = 0;
	hb_log(s, "%s rolls %d for initiative.", seatName(s, seat), r);
	for (int i = 0; i < it->ng; i++) if (!it->has_cur[it->group[i]]) return 1;
	/* split the group by roll, highest first */
	int vals[HB_MAXP], nv = 0;
	for (int i = 0; i < it->ng; i++) { int v = it->cur[it->group[i]], d = 0; for (int j = 0; j < nv; j++) if (vals[j] == v) d = 1; if (!d) vals[nv++] = v; }
	js_sort(vals, nv, sizeof(int), int_desc, NULL);
	int8_t split[HB_MAXP][HB_MAXP], slen[HB_MAXP];
	for (int j = 0; j < nv; j++) { slen[j] = 0; for (int i = 0; i < it->ng; i++) if (it->cur[it->group[i]] == vals[j]) split[j][slen[j]++] = it->group[i]; }
	/* buckets.splice(bi, 1, ...split) */
	int8_t nb[HB_MAXP][HB_MAXP], nbl[HB_MAXP]; int nn = 0;
	for (int b = 0; b < it->nb && nn < HB_MAXP; b++) {
		if (b == it->bi) { for (int j = 0; j < nv && nn < HB_MAXP; j++) { memcpy(nb[nn], split[j], HB_MAXP); nbl[nn++] = slen[j]; } }
		else { memcpy(nb[nn], it->bucket[b], HB_MAXP); nbl[nn++] = it->blen[b]; }
	}
	memcpy(it->bucket, nb, sizeof nb); memcpy(it->blen, nbl, sizeof nbl); it->nb = nn;
	int tieb = -1; for (int b = 0; b < it->nb; b++) if (it->blen[b] > 1) { tieb = b; break; }
	if (tieb >= 0) {
		it->bi = tieb; it->ng = it->blen[tieb]; memcpy(it->group, it->bucket[tieb], HB_MAXP);
		memset(it->has_cur, 0, sizeof it->has_cur); it->tie++;
		int g[HB_MAXP]; for (int i = 0; i < it->ng; i++) g[i] = it->group[i];
		char b[HB_LOGLEN]; join_names(s, g, it->ng, b, sizeof b, " and ");
		hb_log(s, "Tie! %s roll again.", b);
	} else {
		int ranked[HB_MAXP], nr = 0;
		for (int b = 0; b < it->nb; b++) for (int i = 0; i < it->blen[b]; i++) ranked[nr++] = it->bucket[b][i];
		s->has_initRank = 1; s->ninit = nr; for (int i = 0; i < nr; i++) s->initRank[i] = (int8_t)ranked[i];
		char b[HB_LOGLEN]; size_t l = 0; b[0] = 0;
		for (int i = 0; i < nr; i++) {
			int hv[32], hn = it->nhist[ranked[i]]; for (int j = 0; j < hn; j++) hv[j] = it->hist[ranked[i]][j];
			char h[160]; fmt_hist(h, sizeof h, hv, hn);
			l += (size_t)snprintf(b + l, l < sizeof b ? sizeof b - l : 0, "%s%s %s", i ? ", " : "", seatName(s, ranked[i]), h); if (l >= sizeof b) l = sizeof b - 1;
		}
		hb_log(s, "Round %d initiative: %s.", t->round, b);
		startOrderPlay(s, ranked, nr);
	}
	return 1;
}
void endTurn(HbState *s) {
	if (s->phase != PH_BATTLE) return;
	Turn *t = &s->turn;
	if (t->card >= 0) {
		int healed = 0;
		for (int i = 0; i < s->nunits; i++) { Unit *u = &s->units[i]; if (u->card == t->card && u->o == t->seat && u->hp > 0 && u->k != HNONE && structIs(s, u->k, "shrine") && u->hp < hb_cards[u->card].hp) { u->hp++; healed++; } }
		if (healed) hb_log(s, "%s is healed by the shrine.", hb_cards[t->card].n);
	}
	if (t->card >= 0 && cardHas(t->card, AB_REGEN)) {
		int healed = 0;
		for (int i = 0; i < s->nunits; i++) { Unit *u = &s->units[i]; if (u->card == t->card && u->o == t->seat && u->hp > 0 && u->hp < hb_cards[u->card].hp) { u->hp++; healed++; } }
		if (healed) hb_log(s, "%s regenerates 1 wound.", hb_cards[t->card].n);
	}
	if (t->seat >= 0) raiseDead(s, t->seat);
	nextTurn(s);
}
static int seat_has(const HbState *s, int seat, int need_nonbase, int card) {
	for (int i = 0; i < s->nunits; i++) {
		const Unit *u = &s->units[i];
		if (u->o == seat && u->hp > 0 && u->k != HNONE && (!need_nonbase || !isBase(s, u)) && (card < 0 || u->card == card)) return 1;
	}
	return 0;
}
void nextTurn(HbState *s) {
	Turn *t = &s->turn;
	for (;;) {
		t->idx++;
		if (t->idx >= t->norder) { newRound(s); return; }
		OrdEnt e = t->order[t->idx];
		if (t->order_obj) {
			int seat = e.i;
			int cid = t->has_orders[seat] ? t->orders[seat][e.m - 1] : -1;
			if (!seat_has(s, seat, 0, -1)) continue;
			if (cid < 0 || !seat_has(s, seat, 0, cid)) {
				if (cid >= 0) hb_log(s, "%s reveals order %d on %s, which is destroyed: turn lost.", seatName(s, seat), e.m, hb_cards[cid].n);
				else hb_log(s, "%s reveals order %d: turn lost.", seatName(s, seat), e.m);
				raiseDead(s, seat); continue;
			}
			t->fl |= TF_SEAT | TF_MARKER | TF_CARD | TF_ATTACKING | TF_MOVED | TF_ATK;
			t->seat = seat; t->marker = e.m; t->card = cid; t->attacking = 0; reset_turn_moves(t);
			hb_log(s, "%s reveals order %d: %s.", seatName(s, seat), e.m, hb_cards[cid].n);
			return;
		}
		int se = e.i;
		if (!seat_has(s, se, 1, -1) && seat_has(s, se, 0, -1)) raiseDead(s, se);
		if (seat_has(s, se, 1, -1)) {
			t->fl |= TF_SEAT | TF_CARD | TF_ATTACKING | TF_MOVED | TF_ATK;
			t->seat = se; t->card = -1; t->attacking = 0; reset_turn_moves(t);
			return;
		}
	}
}
void checkWin(HbState *s) {
	if (s->phase != PH_BATTLE) return;
	int alive[HB_MAXP], n = aliveSeats(s, alive);
	if (n <= 1) {
		s->phase = PH_OVER; s->has_winner = 1; s->winner = n ? alive[0] : -1;
		if (n) hb_log(s, "%s wins the battle!", seatName(s, alive[0]));
		else hb_log(s, "Mutual destruction. No winner.");
	}
}
void endByPoints(HbState *s) {
	int best = -1, bv = -1, tie = 0;
	for (int i = 0; i < s->n; i++) {
		int16_t cs[HB_MAXUNITS]; int nc = 0;
		for (int j = 0; j < s->nunits; j++) { const Unit *u = &s->units[j]; if (u->o == i && u->hp > 0) { int d = 0; for (int x = 0; x < nc; x++) if (cs[x] == u->card) d = 1; if (!d) cs[nc++] = u->card; } }
		int v = 0; for (int x = 0; x < nc; x++) v += hb_cards[cs[x]].p;
		hb_log(s, "%s holds %d points of survivors.", seatName(s, i), v);
		if (v > bv) { bv = v; best = i; tie = 0; } else if (v == bv) tie = 1;
	}
	s->phase = PH_OVER; s->has_winner = 1; s->winner = tie ? -1 : best;
	if (tie) hb_log(s, "Time is up: a draw.");
	else hb_log(s, "Time is up: %s wins on points.", seatName(s, best));
}
void raiseDead(HbState *s, int seat) {
	int list[HB_MAXUNITS], nl = 0;
	for (int i = 0; i < s->nunits; i++) { Unit *u = &s->units[i]; if (u->o == seat && u->hp > 0 && u->k != HNONE && hb_cards[u->card].raises >= 0) list[nl++] = i; }
	for (int x = 0; x < nl; x++) {
		Unit *cr = &s->units[list[x]];
		int kind = hb_cards[cr->card].raises, dead = -1;
		for (int i = 0; i < s->nunits; i++) if (s->units[i].o == seat && s->units[i].card == kind && s->units[i].hp <= 0) { dead = i; break; }
		if (dead < 0) continue;
		int q = HQ(cr->k), r = HR(cr->k); HKey spots[6]; int ns = 0;
		for (int d = 0; d < 6; d++) {
			HKey k = HK(q + NB[d][0], r + NB[d][1]);
			const char *c = ht_get(&s->map, k);
			if (!c || !*c || !inBoard(HQ(k), HR(k)) || unitAt(s, k) >= 0 || hasTree(s, k)) continue;
			int tt = topT(s, k); if (tt == 'w' || tt == 'l') continue;
			spots[ns++] = k;
		}
		if (!ns) { hb_log(s, "The %s rumbles, but no ground beside it is free.", hb_cards[cr->card].n); continue; }
		s->units[dead].k = spots[(int)floor(hb.random() * ns)];
		s->units[dead].hp = hb_cards[kind].hp;
		if (hb_cards[cr->card].raiseMsg) hb_log(s, "%s", hb_cards[cr->card].raiseMsg);
		else hb_log(s, "A zombie claws its way out of the %s.", hb_cards[cr->card].n);
	}
}

/* ------------------------------------------------------------ MOVEMENT & COMBAT */
static int terrExtra2(int t, const Unit *u) {   /* terrExtra, in half moves */
	if (t == 'p') return -1;
	if (u && cardHas(u->card, AB_PATHFINDER) && (t == 's' || t == 'n' || t == 'm')) return 0;
	return t == 's' || t == 'n' ? 2 : t == 'm' ? 4 : 0;
}
#define MAT(mo, k) ((mo)->at[HQ(k) + HB_RMAX][HR(k) + HB_RMAX])
typedef struct { const MoveOpts *mo; } QCtx;
static double q_cmp(const void *a, const void *b, void *c) {
	const MoveOpts *mo = ((QCtx *)c)->mo;
	return MAT(mo, *(const HKey *)a) >= 0 && MAT(mo, *(const HKey *)b) >= 0 ?
		(mo->node[MAT(mo, *(const HKey *)a)].c10 - mo->node[MAT(mo, *(const HKey *)b)].c10) : 0;
}
void moveOpts(const HbState *s, int ui, MoveOpts *mo) {
	const Unit *u = &s->units[ui];
	const HbCard *c = &hb_cards[u->card];
	int fly = cardHas(u->card, AB_FLY), phase = cardHas(u->card, AB_PHASE);
	int swim = cardHas(u->card, AB_SWIM), lava = cardHas(u->card, AB_LAVA), burrow = cardHas(u->card, AB_BURROW), leap = cardHas(u->card, AB_LEAP);
	int cl = classic(s), mv2 = c->mv * 2;
	memset(mo->at, 0xff, sizeof mo->at);
	mo->n = 1; mo->node[0].k = u->k; mo->node[0].c10 = 0; mo->node[0].p = -1; MAT(mo, u->k) = 0;
	static HKey q[HB_MAXHEX * 8]; int qn = 1; q[0] = u->k;
	QCtx qc = { mo };
	while (qn) {
		js_sort(q, qn, sizeof(HKey), q_cmp, &qc);
		HKey cur = q[0]; memmove(q, q + 1, sizeof(HKey) * (size_t)(qn - 1)); qn--;
		int ci = MAT(mo, cur), cc = mo->node[ci].c10;
		if (cur != u->k) {
			int tt = topT(s, cur);
			if (!fly && ((tt == 'w' && !swim && !structIs(s, cur, "bridge")) || (tt == 'l' && !lava))) continue;
		}
		int cq = HQ(cur), cr = HR(cur);
		for (int d = 0; d < 6; d++) {
			int nq = cq + DIRS[d][0], nr = cr + DIRS[d][1];
			if (nq < -HB_RMAX || nq > HB_RMAX || nr < -HB_RMAX || nr > HB_RMAX) continue;
			HKey nk = HK(nq, nr);
			int gh = ground(s, nk); if (!gh) continue;
			int occ = unitAt(s, nk);
			if (!fly && !burrow && hasTree(s, nk)) continue;
			if (occ >= 0 && s->units[occ].o != u->o && !fly && !phase) continue;
			int cost = 2;
			if (!fly) {
				int dh = gh - ground(s, cur);
				if (!leap) {
					if (cl) { if (dh > figH(u->card)) continue; }
					else { if (dh > 2) continue; if (dh < -4) continue; }
					cost += 2 * (dh > 0 ? dh : 0);
				}
				cost += structIs(s, nk, "bridge") ? 0 : terrExtra2(topT(s, nk), u);
			}
			int nc = cc + cost;
			if (nc > mv2) continue;
			int bi = MAT(mo, nk);
			if (bi < 0 || mo->node[bi].c10 > nc) {
				if (bi < 0) { if (mo->n >= HB_MAXHEX) continue; bi = mo->n++; mo->node[bi].k = nk; MAT(mo, nk) = (int16_t)bi; }
				mo->node[bi].c10 = (int16_t)nc; mo->node[bi].p = (int16_t)ci;
				if (qn < (int)(sizeof q / sizeof q[0])) q[qn++] = nk;
			}
		}
	}
	mo->ndest = 0;
	for (int i = 1; i < mo->n; i++) { HKey k = mo->node[i].k; if (unitAt(s, k) >= 0 || hasTree(s, k)) continue; mo->dest[mo->ndest++] = (int16_t)i; }
}
int pathTo(const MoveOpts *mo, HKey k, HKey *out) {
	int tmp[HB_MAXHEX], n = 0, i = MAT(mo, k);
	while (i >= 0 && n < HB_MAXHEX) { tmp[n++] = i; i = mo->node[i].p; }
	for (int j = 0; j < n; j++) out[j] = mo->node[tmp[n - 1 - j]].k;
	return n;
}
static int hexLine(HKey a, HKey b, HKey *out) {
	int N = hdist(a, b), n = 0;
	double a0 = HQ(a), a1 = HR(a), b0 = HQ(b), b1 = HR(b);
	for (int i = 1; i < N; i++) {
		double t = (double)i / N, x = a0 + (b0 - a0) * t + 1e-6, z = a1 + (b1 - a1) * t + 1e-6, y = -x - z;
		double rx = js_round(x), rz = js_round(z), ry = js_round(y);
		double dx = fabs(rx - x), dz = fabs(rz - z), dy = fabs(ry - y);
		if (dx > dy && dx > dz) rx = -ry - rz; else if (dz > dy) rz = -rx - ry;
		out[n++] = HK((int)rx, (int)rz);
	}
	return n;
}
int canHit(const HbState *s, const Unit *a, const Unit *t) {
	const HbCard *c = &hb_cards[a->card];
	int d = hdist(a->k, t->k), ha = ground(s, a->k), ht = ground(s, t->k);
	if (d == 1) return !cardHas(a->card, AB_ARC) && abs(ha - ht) <= 4;
	if (c->rg <= 1) return 0;
	int rng = c->rg + (cardHas(a->card, AB_EAGLE) && ha > ht ? 1 : 0) + (structIs(s, a->k, "tower") ? 1 : 0);
	if (d > rng) return 0;
	if (cardHas(a->card, AB_ARC)) return 1;
	int top = ha > ht ? ha : ht, lo = ha < ht ? ha : ht;
	HKey line[64]; int n = hexLine(a->k, t->k, line);
	for (int i = 0; i < n; i++) {
		if (hasTree(s, line[i]) && ground(s, line[i]) + 2 > lo) return 0;
		if (ground(s, line[i]) > top) return 0;
	}
	return 1;
}
int atkLeft(const HbState *s, int ui) { return (cardHas(s->units[ui].card, AB_TWIN) ? 2 : 1) - s->turn.atk[ui]; }
void targetsFor(const HbState *s, int ui, Targets *tg) {
	tg->n = 0;
	if (atkLeft(s, ui) <= 0) return;
	const Unit *u = &s->units[ui];
	for (int i = 0; i < s->nunits; i++) {
		const Unit *o = &s->units[i];
		if (o->hp <= 0 || o->k == HNONE) continue;
		int what = 0;
		if (o->o != u->o && canHit(s, u, o)) what = 1;
		else if (o->o == u->o && i != ui && cardHas(u->card, AB_MEND) && o->hp < hb_cards[o->card].hp && hdist(u->k, o->k) == 1) what = 2;
		if (!what) continue;
		int j; for (j = 0; j < tg->n; j++) if (tg->k[j] == o->k) break;   /* res[o.k] = ... keeps the first key position */
		if (j == tg->n) { tg->k[tg->n] = o->k; tg->n++; }
		tg->what[j] = (int8_t)what;
	}
}
void wound(HbState *s, int ui, int n, const char *why) {
	Unit *u = &s->units[ui];
	u->hp -= n;
	if (u->hp <= 0) {
		u->hp = 0;
		if (why) hb_log(s, "%s (%s) is destroyed by %s.", hb_cards[u->card].n, seatName(s, u->o), why);
		else hb_log(s, "%s (%s) is destroyed.", hb_cards[u->card].n, seatName(s, u->o));
		if (hb.on_wound_sel) hb.on_wound_sel(u->id);
	}
}
static int near_pred(const HbState *s, const Unit *x, HKey xk, int ab, int samecard) {
	for (int i = 0; i < s->nunits; i++) {
		const Unit *o = &s->units[i];
		if (!strcmp(o->id, x->id) || o->hp <= 0 || o->k == HNONE || o->o != x->o || hdist(o->k, xk) != 1) continue;
		if (ab >= 0 ? cardHas(o->card, ab) : o->card == samecard) return 1;
	}
	return 0;
}
static int moved_of(const HbState *s, const Unit *u) {
	if (!s->turn.present || !(s->turn.fl & TF_MOVED)) return 0;
	int i = unit_by_id(s, u->id);
	return i >= 0 && s->turn.moved[i];
}
void diceAB(const HbState *s, const Unit *u, HKey uk, const Unit *t, HKey tk, int moved, int *oA, int *oD) {
	const HbCard *c = &hb_cards[u->card], *tc = &hb_cards[t->card];
	int ha = ground(s, uk), ht = ground(s, tk), dd = hdist(uk, tk);
	int mv = moved >= 0 ? moved : moved_of(s, u);
	int pack = 0;
	if (cardHas(u->card, AB_PACKHUNT)) {
		for (int i = 0; i < s->nunits; i++) { const Unit *o = &s->units[i]; if (strcmp(o->id, u->id) && o->hp > 0 && o->k != HNONE && o->o == u->o && o->card == u->card && hdist(o->k, tk) == 1) pack++; }
		if (pack > 2) pack = 2;
	}
	int A = c->at + (ha > ht) + (cardHas(u->card, AB_RAGE) && u->hp < c->hp) + (cardHas(u->card, AB_CHARGE) && mv)
		+ near_pred(s, u, uk, AB_RALLY, -1) + (cardHas(u->card, AB_BROOD) && near_pred(s, u, uk, -1, u->card)) + (cardHas(u->card, AB_GUNBLADE) && dd == 1)
		+ (cardHas(u->card, AB_NAUGHTY) && t->hp < tc->hp) + pack + (topT(s, uk) == 'x')
		- (cardHas(t->card, AB_CAMO) && dd > 1) - (cardHas(t->card, AB_DREAD) && dd == 1);
	if (A < 0) A = 0;
	int adj = 0;
	if (cardHas(t->card, AB_BULWARK)) {
		for (int i = 0; i < s->nunits; i++) { const Unit *o = &s->units[i]; if (strcmp(o->id, t->id) && o->hp > 0 && o->k != HNONE && o->o == t->o && hdist(o->k, tk) == 1) adj++; }
		if (adj > 2) adj = 2;
	}
	int t0 = topT(s, tk);
	int D = tc->df + (ht > ha) + adj + structIs(s, tk, "ruins") + near_pred(s, t, tk, AB_WARD, -1) + (t0 == 'c') - (t0 == 'i') - cardHas(u->card, AB_PIERCE);
	if (D < 0) D = 0;
	*oA = A; *oD = D;
}
int manualOn(const HbState *s) { return !(s->has_manual && !s->manual); }
static void row_simple(RollRow *r, const char *l, const Dice *a, const char *res) {
	memset(r, 0, sizeof *r);
	snprintf(r->l, sizeof r->l, "%s", l);
	if (a) r->a = *a;
	snprintf(r->res, sizeof r->res, "%s", res);
}
int doMove(HbState *s, const char *uid, HKey dest) {
	int ui = unit_by_id(s, uid);
	if (ui < 0) return 0;
	static MoveOpts mo; moveOpts(s, ui, &mo);
	if (MAT(&mo, dest) < 0) return 0;
	Unit *u = &s->units[ui];
	HKey path[HB_MAXHEX]; int np = pathTo(&mo, dest, path);
	int fly = cardHas(u->card, AB_FLY);
	static HKey steps[HB_MAXHEX][2]; int ns = 0;
	for (int i = 0; i < np - 1; i++) { steps[ns][0] = path[i]; steps[ns][1] = path[i + 1]; ns++; }
	char strikers[64][HB_IDLEN]; int nk = 0;
	if (!cardHas(u->card, AB_PHASE) && !cardHas(u->card, AB_STEADY)) {
		int lim = fly ? (ns < 1 ? ns : 1) : ns;
		for (int st = 0; st < lim; st++) for (int i = 0; i < s->nunits; i++) {
			const Unit *e = &s->units[i];
			if (!(e->hp > 0 && e->k != HNONE && e->o != u->o && hdist(e->k, steps[st][0]) == 1 && hdist(e->k, steps[st][1]) > 1)) continue;
			int dup = 0; for (int j = 0; j < nk; j++) if (!strcmp(strikers[j], e->id)) dup = 1;
			if (!dup && nk < 64) snprintf(strikers[nk++], HB_IDLEN, "%s", e->id);
		}
	}
	if (nk && manualOn(s) && !isBot(s, u->o)) {
		Pend *p = &s->pend; free(p->extra); memset(p, 0, sizeof *p);
		p->present = 1; s->has_pend = 1; p->kind = 0;
		snprintf(p->uid, sizeof p->uid, "%s", uid); p->dest = dest;
		p->nsteps = ns < 64 ? ns : 64; memcpy(p->steps, steps, sizeof(HKey) * 2 * (size_t)p->nsteps);
		p->nstrikers = nk < 16 ? nk : 16; for (int i = 0; i < p->nstrikers; i++) memcpy(p->strikers[i], strikers[i], HB_IDLEN);
		p->t0 = hb.now;
		return 1;
	}
	RollRow rows[HB_MAXROWS]; int nr = 0;
	for (int x = 0; x < nk; x++) {
		if (u->hp <= 0) break;
		int ei = unit_by_id(s, strikers[x]);
		Dice r; roll_dice(1, &r);
		int hit = r.f[0] == 0;
		char l[160]; snprintf(l, sizeof l, "%s parting strike", hb_cards[s->units[ei].card].n);
		if (nr < HB_MAXROWS) row_simple(&rows[nr++], l, &r, hit ? "1 wound" : "miss");
		if (hit) wound(s, ui, 1, "a parting strike");
	}
	finishMove(s, ui, dest, steps, ns, rows, nr, nk);
	return 1;
}
void finishMove(HbState *s, int ui, HKey dest, HKey (*steps)[2], int nsteps, RollRow *rows, int nrows, int nStrike) {
	Unit *u = &s->units[ui];
	const HbCard *c = &hb_cards[u->card];
	int fly = cardHas(u->card, AB_FLY), fallDice = 0;
	if (classic(s) && !fly && !cardHas(u->card, AB_LEAP)) {
		int H = figH(u->card);
		for (int i = 0; i < nsteps; i++) { int drop = ground(s, steps[i][0]) - ground(s, steps[i][1]); if (drop >= H) fallDice += 1 + (int)floor((drop - H) / 5.0); }
	}
	if (u->hp > 0 && fallDice) {
		Dice r; roll_dice(fallDice, &r);
		int w = 0; for (int i = 0; i < r.n; i++) w += r.f[i] == 0;
		char l[160], res[64]; snprintf(l, sizeof l, "%s falls", c->n);
		if (w) snprintf(res, sizeof res, "%d wound%s", w, w > 1 ? "s" : ""); else snprintf(res, sizeof res, "lands safely");
		if (nrows < HB_MAXROWS) row_simple(&rows[nrows++], l, &r, res);
		if (w) hb_log(s, "%s takes a big fall: %d wound%s.", c->n, w, w > 1 ? "s" : ""); else hb_log(s, "%s takes a big fall: no damage.", c->n);
		if (w) { u->k = dest; wound(s, ui, w, "a fall"); }
	}
	if (u->hp > 0) {
		u->k = dest;
		if (nStrike) hb_log(s, "%s moves through %d parting strike%s.", c->n, nStrike, nStrike > 1 ? "s" : "");
		else hb_log(s, "%s moves.", c->n);
		if (topT(s, dest) == 'l' && !cardHas(u->card, AB_LAVA)) {
			if (nrows < HB_MAXROWS) row_simple(&rows[nrows++], "Lava burn", NULL, "1 wound");
			wound(s, ui, 1, "lava");
			hb_log(s, "%s is burned by lava.", c->n);
		}
	}
	s->turn.moved[ui] = 1;
	if (nrows) {
		s->has_roll = 1; Roll *r = &s->roll; memset(r, 0, sizeof *r);
		r->present = 1; r->id = hb.random();
		snprintf(r->t, sizeof r->t, "%s moves", c->n);
		r->nrows = nrows; memcpy(r->rows, rows, sizeof(RollRow) * (size_t)nrows);
	}
	checkWin(s);
}
void resolveHit(HbState *s, int ui, int ti, const Dice *ar, const Dice *dr, int melee, RollRow *row) {
	Unit *u = &s->units[ui], *t = &s->units[ti];
	const HbCard *c = &hb_cards[u->card], *tc = &hb_cards[t->card];
	int sk = 0, sh = 0;
	for (int i = 0; i < ar->n; i++) sk += ar->f[i] == 0;
	for (int i = 0; i < dr->n; i++) sh += dr->f[i] == 1;
	int blink = cardHas(t->card, AB_BLINK); sh += blink;
	int w = sk - sh > 0 ? sk - sh : 0;
	int venom = cardHas(u->card, AB_VENOM);
	if (w && venom) w++;
	char res[96];
	if (w) snprintf(res, sizeof res, "%d wound%s%s", w, w > 1 ? "s" : "", venom ? " (venom)" : ""); else snprintf(res, sizeof res, "blocked");
	char wpart[48]; if (w) snprintf(wpart, sizeof wpart, ", %d wound%s", w, w > 1 ? "s" : ""); else snprintf(wpart, sizeof wpart, ", no damage");
	hb_log(s, "%s attacks %s: %d skull%s vs %d shield%s%s.", c->n, tc->n, sk, sk != 1 ? "s" : "", sh, sh != 1 ? "s" : "", wpart);
	if (w) wound(s, ti, w, c->n);
	if (w && cardHas(u->card, AB_DRAIN) && u->hp < c->hp) { u->hp++; strncat(res, " \xc2\xb7 drain +1", sizeof res - strlen(res) - 1); hb_log(s, "%s drains 1 life.", c->n); }
	int rip = 0;
	if (melee && cardHas(t->card, AB_RIPOSTE) && sh > sk && t->hp > 0) { strncat(res, " \xc2\xb7 riposte!", sizeof res - strlen(res) - 1); hb_log(s, "%s ripostes for 1 wound.", tc->n); wound(s, ui, 1, "a riposte"); rip = 1; }
	memset(row, 0, sizeof *row);
	snprintf(row->l, sizeof row->l, "%s \xe2\x86\x92 %s", c->n, tc->n);
	row->a = *ar; row->d = *dr; row->has_hit = 1; row->blink = (int8_t)blink;
	snprintf(row->res, sizeof row->res, "%s", res);
	snprintf(row->tid, sizeof row->tid, "%s", t->id);
	row->w = (int16_t)w; row->rip = (int8_t)(rip || strstr(res, "riposte") != NULL);
}
void pendSetup(HbState *s) {
	Pend *p = &s->pend;
	int ui = unit_by_id(s, p->by), ti = unit_by_id(s, p->list[p->i]);
	diceAB(s, &s->units[ui], s->units[ui].k, &s->units[ti], s->units[ti].k, -1, &p->A, &p->D);
	p->has_atkfields = 1;
	p->has_ar = 1; p->ar.n = -1; p->has_dr = 1; p->dr.n = -1;
	p->step = 0; p->t0 = hb.now;
}
int doAttack(HbState *s, const char *uid, HKey tk) {
	int ui = unit_by_id(s, uid), ti = unitAt(s, tk);
	if (ui < 0 || ti < 0) return 0;
	Unit *u = &s->units[ui], *tg = &s->units[ti];
	s->turn.attacking = 1; s->turn.fl |= TF_ATTACKING | TF_ATK; s->turn.atk[ui]++;
	if (tg->o == u->o) {
		tg->hp = tg->hp + 1 < hb_cards[tg->card].hp ? tg->hp + 1 : hb_cards[tg->card].hp;
		hb_log(s, "%s mends %s (+1 life).", hb_cards[u->card].n, hb_cards[tg->card].n);
		s->has_roll = 1; Roll *r = &s->roll; memset(r, 0, sizeof *r);
		r->present = 1; r->id = hb.random(); r->has_by = 1; snprintf(r->by, sizeof r->by, "%s", u->id);
		r->has_tg = 1; r->ntg = 1; snprintf(r->tg[0], HB_IDLEN, "%s", tg->id);
		snprintf(r->t, sizeof r->t, "Mend");
		char l[160]; snprintf(l, sizeof l, "%s healed", hb_cards[tg->card].n);
		r->nrows = 1; row_simple(&r->rows[0], l, NULL, "+1 life");
		return 1;
	}
	int melee = hdist(u->k, tk) == 1;
	int list[16], nl = 0;
	if (melee && cardHas(u->card, AB_SWEEP)) {
		for (int i = 0; i < s->nunits && nl < 16; i++) { const Unit *o = &s->units[i]; if (o->hp > 0 && o->k != HNONE && o->o != u->o && hdist(o->k, u->k) == 1) list[nl++] = i; }
	} else list[nl++] = ti;
	int anyHuman = 0; for (int i = 0; i < nl; i++) if (!isBot(s, s->units[list[i]].o)) anyHuman = 1;
	if (manualOn(s) && (!isBot(s, u->o) || anyHuman)) {
		Pend *p = &s->pend; free(p->extra); memset(p, 0, sizeof *p);
		p->present = 1; s->has_pend = 1; p->kind = 1;
		snprintf(p->by, sizeof p->by, "%s", u->id);
		p->nlist = nl; for (int i = 0; i < nl; i++) snprintf(p->list[i], HB_IDLEN, "%s", s->units[list[i]].id);
		p->i = 0; p->melee = melee; p->nrows = 0;
		pendSetup(s);
		return 1;
	}
	RollRow rows[16]; int nr = 0;
	for (int i = 0; i < nl; i++) {
		if (u->hp <= 0) break;
		Unit *t = &s->units[list[i]];
		int A, D; diceAB(s, u, u->k, t, t->k, -1, &A, &D);
		Dice ar, dr; roll_dice(A, &ar); roll_dice(D, &dr);
		resolveHit(s, ui, list[i], &ar, &dr, melee, &rows[nr++]);
	}
	s->has_roll = 1; Roll *r = &s->roll; memset(r, 0, sizeof *r);
	r->present = 1; r->id = hb.random(); r->has_by = 1; snprintf(r->by, sizeof r->by, "%s", u->id);
	r->has_tg = 1; r->ntg = nl; for (int i = 0; i < nl; i++) snprintf(r->tg[i], HB_IDLEN, "%s", s->units[list[i]].id);
	snprintf(r->t, sizeof r->t, "%s attacks", hb_cards[u->card].n);
	r->nrows = nr; memcpy(r->rows, rows, sizeof(RollRow) * (size_t)nr);
	checkWin(s);
	return 1;
}
int pendRoller(const HbState *s) {
	const Pend *p = &s->pend;
	if (!s->has_pend || !p->present) return -1;
	int i;
	if (p->kind == 0) i = unit_by_id(s, p->uid);
	else i = p->step == 0 ? unit_by_id(s, p->by) : unit_by_id(s, p->list[p->i]);
	return i < 0 ? -1 : s->units[i].o;
}
static void set_throw(HbState *s, const Dice *d) {
	s->has_lastThrow = 1; s->lastThrow.present = 1; s->lastThrow.id = hb.random(); s->lastThrow.init = 0; s->lastThrow.faces = *d;
}
void pendRoll(HbState *s) {
	Pend *p = &s->pend;
	if (!s->has_pend || !p->present) return;
	if (p->kind == 0) {
		int ui = unit_by_id(s, p->uid);
		RollRow rows[HB_MAXROWS]; int nr = 0;
		Dice r; roll_dice(p->nstrikers, &r);
		p->has_ar = 1; p->ar = r;
		set_throw(s, &r);
		for (int i = 0; i < p->nstrikers; i++) {
			int ei = unit_by_id(s, p->strikers[i]);
			int hit = r.f[i] == 0;
			char l[160]; snprintf(l, sizeof l, "%s parting strike", hb_cards[s->units[ei].card].n);
			Dice one; one.n = 1; one.f[0] = r.f[i];
			if (nr < HB_MAXROWS) row_simple(&rows[nr++], l, &one, hit ? "1 wound" : "miss");
			if (hit && s->units[ui].hp > 0) wound(s, ui, 1, "a parting strike");
		}
		HKey dest = p->dest; int ns = p->nsteps; HKey steps[64][2]; memcpy(steps, p->steps, sizeof(HKey) * 2 * (size_t)ns);
		int nk = p->nstrikers;
		free(p->extra); memset(p, 0, sizeof *p); s->has_pend = 1;   /* s.pend = null */
		finishMove(s, ui, dest, steps, ns, rows, nr, nk);
		return;
	}
	int ui = unit_by_id(s, p->by), ti = unit_by_id(s, p->list[p->i]);
	if (p->step == 0) {
		roll_dice(p->A, &p->ar); p->has_ar = 1;
		set_throw(s, &p->ar);
		p->step = 1; p->t0 = hb.now;
		if (p->D > 0 || cardHas(s->units[ti].card, AB_BLINK)) return;
		p->has_dr = 1; p->dr.n = 0;
	} else {
		roll_dice(p->D, &p->dr); p->has_dr = 1;
		set_throw(s, &p->dr);
	}
	RollRow row; resolveHit(s, ui, ti, &p->ar, &p->dr, p->melee, &row);
	if (p->nrows < 16) p->rows[p->nrows++] = row;
	s->has_roll = 1; Roll *r = &s->roll; memset(r, 0, sizeof *r);
	r->present = 1; r->id = hb.random(); r->has_by = 1; snprintf(r->by, sizeof r->by, "%s", s->units[ui].id);
	r->has_tg = 1; r->ntg = 1; snprintf(r->tg[0], HB_IDLEN, "%s", s->units[ti].id);
	snprintf(r->t, sizeof r->t, "%s attacks", hb_cards[s->units[ui].card].n);
	r->nrows = p->nrows; memcpy(r->rows, p->rows, sizeof(RollRow) * (size_t)p->nrows);
	p->i++;
	while (p->i < p->nlist) { int x = unit_by_id(s, p->list[p->i]); if (s->units[x].hp > 0 && s->units[x].k != HNONE) break; p->i++; }
	if (s->units[ui].hp > 0 && p->i < p->nlist) pendSetup(s);
	else { free(p->extra); memset(p, 0, sizeof *p); s->has_pend = 1; }
	checkWin(s);
}
double hb_rand_cmp_pub(const void *a, const void *b, void *c) { return rand_cmp(a, b, c); }
