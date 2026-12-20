/* ui.c - see ui.h. A port of Shardscape's GameCube interface (gc_ui.js) to C, for the
 * native game. The panel is built immediate-mode each frame: a pass to lay it out (and
 * find the focus and scroll), a pass that runs the chosen control, and a pass to draw. */
#include "ui.h"
#include "app.h"
#include "assets.h"
#include "audio.h"
#include "board3d.h"
#include "dice3d.h"
#include "game.h"
#include "game_net.h"
#include "gfx.h"
#include "input.h"
#include "osk.h"
#include "settings.h"
#include <gccore.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------ layout */
/* The layout fills the whole picture; the board is drawn under everything. Overscan keeps
 * the interface in from the edges (SX, SY) instead of shrinking it. The panel floats: a card
 * with a gap all round, docked on 16:9 and sliding in from the right on 4:3. */
#define GAP 10
static struct { float SW, SH, SX, SY, LX, CT, CH, BW, PW, PX, PY, PH, CY, VH; bool dock; } L;   /* CY, VH: where the panel's scrolling content starts and how much shows */
static void layout(void) {
	bool wide = settings_get().video.widescreen;
	L.SW = wide ? 854 : 640; L.SH = 480;
	L.SX = gfx_safe_x(); L.SY = gfx_safe_y();
	L.LX = L.SX + GAP; L.CT = L.SY + GAP;          /* the usable area's left and top */
	L.CH = L.SH - L.SY - GAP - 30 - GAP;           /* ...and its bottom: above the hints pill */
	/* the panel runs the full height, down to the bottom of the hints pill, which sits
	 * centred under the board beside it */
	L.PW = wide ? 300 : 292; L.PX = L.SW - L.SX - GAP - L.PW; L.PY = L.CT; L.PH = L.SH - L.SY - GAP - L.PY;
	L.dock = wide;
	L.BW = L.PX - GAP;                             /* the board's usable right edge beside the panel */
	L.CY = L.PY + 8; L.VH = L.PH - 16;
}
#define PADX 12

/* the System look's colours */
/* one type scale: caption 12, body 13, title 15, display 20; spacing on a 4-unit scale */
enum { T_CAP = 12, T_BODY = 13, T_TITLE = 15, T_DISP = 20 };
enum { SP1 = 4, SP2 = 8, SP3 = 12, SP4 = 16 };
/* the tabletop-box palette: parchment text on black stone, gold for headings and the main
 * action, ember red for banners */
static const Color COL_TEXT = {244, 234, 216, 255}, COL_SOFT = {217, 205, 183, 255}, COL_DIM = {150, 140, 125, 255}, COL_TITLE = {242, 193, 78, 255};
static const Color COL_GOLD = {231, 176, 74, 255}, COL_GOLDHI = {255, 224, 138, 255}, COL_GOLDINK = {42, 18, 0, 255}, COL_RULE = {184, 129, 42, 150};
static const Color COL_EDGE = {184, 129, 42, 200}, COL_DARK = {16, 13, 11, 235}, COL_DANGER = {255, 92, 124, 255}, COL_OK = {95, 227, 154, 255};
static Color hexc(const char *h, u8 a) { unsigned v = (unsigned)strtoul(h + 1, NULL, 16); return rgba((v >> 16) & 255, (v >> 8) & 255, v & 255, a); }
static Color seatc(int i) { return hexc(hb_seat_color[(i < 0 ? 0 : i) % 6], 255); }

/* text: the game's strings are UTF-8, the font is the Windows-1252 set */
static const char *plain(const char *s) {
	static char buf[4][2048]; static int bi; char *o = buf[bi++ & 3]; size_t n = 0;
	for (const unsigned char *p = (const unsigned char *)s; *p && n < sizeof buf[0] - 4;) {
		if (*p < 0x80) { o[n++] = (char)*p++; continue; }
		unsigned c = 0; int len = 0;
		if ((*p & 0xe0) == 0xc0) { c = *p & 31; len = 1; } else if ((*p & 0xf0) == 0xe0) { c = *p & 15; len = 2; } else if ((*p & 0xf8) == 0xf0) { c = *p & 7; len = 3; } else { p++; continue; }
		p++; for (int i = 0; i < len && *p; i++) c = c << 6 | (*p++ & 63);
		if (c >= 0xa0 && c <= 0xff) o[n++] = (char)c;
		else if (c == 0x2019 || c == 0x2018) o[n++] = '\'';
		else if (c == 0x201c || c == 0x201d) o[n++] = '"';
		else if (c == 0x2014 || c == 0x2013) o[n++] = '-';
		else if (c == 0x2026) o[n++] = (char)0x85;
		else if (c == 0x2192) { o[n++] = '-'; o[n++] = '>'; }
		else if (c == 0x00b7) o[n++] = (char)0xb7;
		else if (c == 0x2022) o[n++] = (char)0x95;
	}
	o[n] = 0; return o;
}
static float tw(const char *s, float size) { return gfx_text_width(plain(s), size); }
/* JavaScript-style text: x, the baseline, left/centre/right */
static void txt(const char *s, float x, float base, float size, Color c, int align, float maxw) { gfx_text(x, base - size * .36f, plain(s), size, c, align, maxw); }
static int wrap(const char *s, float width, float size, char lines[][160], int max) {
	int n = 0; const char *p = plain(s);
	char cur[160] = ""; char word[160];
	while (*p && n < max) {
		int wl = 0; while (*p == ' ') p++;
		while (*p && *p != ' ' && wl < 158) word[wl++] = *p++;
		word[wl] = 0; if (!wl) break;
		char test[320]; snprintf(test, sizeof test, "%s%s%s", cur, cur[0] ? " " : "", word);
		if (cur[0] && gfx_text_width(test, size) > width) { snprintf(lines[n++], 160, "%s", cur); snprintf(cur, sizeof cur, "%s", word); }
		else snprintf(cur, sizeof cur, "%.159s", test);
	}
	if (cur[0] && n < max) snprintf(lines[n++], 160, "%s", cur);
	return n;
}
static void box(float x, float y, float w, float h, Color fill, Color stroke, float r, float lw) {
	if (fill.a) gfx_rrect_v(x, y, w, h, r, fill, fill);
	if (stroke.a) gfx_outline(x, y, w, h, r, lw, stroke);
}
static void gold_fill(float x, float y, float w, float h) { gfx_rrect_v(x, y, w, h, 3, COL_GOLDHI, rgba(231, 168, 35, 255)); gfx_outline(x, y, w, h, 3, 1, rgba(106, 70, 16, 230)); }
static void chip(float x, float y, float w, float h) { box(x, y, w, h, rgba(16, 13, 11, 228), rgba(122, 90, 36, 255), 4, 1); }
/* text in the display face (tall condensed capitals), centred on a baseline like txt() */
static void ttl(const char *s, float x, float base, float size, Color c, int align, float maxw) {
	char u[200]; size_t n = 0; for (const char *p = plain(s); *p && n < sizeof u - 1; p++) u[n++] = (char)((*p >= 'a' && *p <= 'z') ? *p - 32 : *p); u[n] = 0;
	gfx_title(x, base - size * .36f, u, size, c, align, maxw);
}
static float ttw(const char *s, float size) { char u[200]; size_t n = 0; for (const char *p = plain(s); *p && n < sizeof u - 1; p++) u[n++] = (char)((*p >= 'a' && *p <= 'z') ? *p - 32 : *p); u[n] = 0; return gfx_title_width(u, size); }
/* the character's portrait (rendered from its miniature, as the PC game ships them) on a
 * plate in its colour; a letter when there's no picture */
static void portrait(float x, float y, float r, int card, int owner) {
	const HbCard *c = &hb_cards[card];
	float w = r * 2, h = r * 2;
	if (owner >= 0) gfx_rrect_v(x - r - 2, y - r - 2, w + 4, h + 4, 5, seatc(owner), seatc(owner));
	gfx_rrect_v(x - r, y - r, w, h, 4, hexc(c->c, 255), color_alpha(hexc(c->c, 255), .55f));
	GXTexObj t;
	if (portrait_tex(card, &t)) {
		/* 64 x 76: fit its height, show the middle, the feet on the plate's floor */
		float ih = h * 1.18f, iw = ih * 64 / 76.f;
		gfx_scissor(x - r, y - r, w, h);
		gfx_image(&t, x - iw / 2, y + r - ih, iw, ih, rgba(255, 255, 255, 255), 0, 0, 1, 1);
		gfx_scissor_off();
	} else { char l[2] = { c->n[0], 0 }; gfx_text(x, y, l, r * 1.05f, rgba(255, 255, 255, 255), 1, 0); }
	gfx_outline(x - r, y - r, w, h, 4, 1, rgba(255, 255, 255, 60));
}

/* ------------------------------------------------------------ state of the interface */
enum { SCR_MENU, SCR_NEWGAME, SCR_ONLINE, SCR_ROSTER, SCR_RULES, SCR_GAME };
enum { F_PANEL, F_BOARD };
enum { IME_NONE, IME_NAME, IME_SEARCH, IME_ADDR, IME_CODE, IME_JOINCODE };
static struct {
	int screen, focus;
	float scroll, contentH;
	char focusKey[32];
	HKey cur;
	int detail;
	bool menuOpen; int menuIdx;
	bool drawerOpen; float drawer;
	bool pointer, pointerOnBoard, hover; float px, py;
	struct { bool on, moved; float sx, sy, panx, pany, scroll; int area; } touch;
	bool dragScroll;
	bool freeScroll;   /* the + Control Pad scrolled the panel's text: the view no longer follows the focus */
	float pointerAt;   /* when the pointer last moved */
	char sel[HB_IDLEN], deploySel[HB_IDLEN];
	struct { int seat, round; int16_t o[4]; } ord;
	int filter, sort; char q[32];
	struct { int n, b, r, map, dice, order; int8_t seats[6]; } off;
	bool showDiff, settings, quit;
	int ime;
	u32 prevButtons; float rep[8];
	char phaseKey[64];
	float yawT, pitchT;
	char edit_tool[8]; int edit_terr, edit_seat, edit_struct;
	char bot_speed[8];
} vs;
static const HbState *S;   /* the interface's copy of the game, or NULL */
static float NOW;

/* ------------------------------------------------------------ the immediate-mode panel */
typedef struct { char key[32]; float x, y, w, h; bool disabled, sel, pref; int row, card; } Item;
#define MAXITEMS 400
static Item items[MAXITEMS]; static int nitems;
static float PY;
enum { P_LAYOUT, P_ACT, P_DRAW };
static int pass;
static char act_key[32]; static int act_dir; static bool act_pending;
static float X0(void) { return L.PX + PADX; }
static float IW(void) { return L.PW - 2 * PADX; }
static float panelX(void) { return L.dock ? L.PX : L.PX + (L.SW - L.PX + 8) * (1 - vs.drawer); }
static float OFF(void) { return panelX() - L.PX; }
static bool vis(float y, float h) { float s = y - vs.scroll; return s + h > -8 && s < L.VH + 8; }
static float sy(float y) { return L.CY + y - vs.scroll; }
static bool focusOn(const char *key) { return vs.focus == F_PANEL && !strcmp(vs.focusKey, key); }
static Item *add_item(const char *key, float h, bool disabled) {
	if (nitems >= MAXITEMS) { static Item dummy; return &dummy; }
	Item *it = &items[nitems++]; memset(it, 0, sizeof *it);
	snprintf(it->key, sizeof it->key, "%s", key); it->x = X0(); it->y = PY; it->w = IW(); it->h = h; it->disabled = disabled; it->card = -1;
	return it;
}
static bool fired(const char *key, int *dir) {
	if (pass != P_ACT || !act_pending || strcmp(act_key, key)) return false;
	act_pending = false; if (dir) *dir = act_dir;
	return true;
}
static bool D(void) { return pass == P_DRAW; }
static void pHead(const char *s) {
	PY += SP3;
	if (D() && vis(PY, 20)) {
		ttl(s, X0() + OFF(), sy(PY + 14), 20, COL_TITLE, 0, IW());
		gfx_rect_h(X0() + OFF(), sy(PY + 19), IW(), 1, COL_RULE, rgba(184, 129, 42, 0));
	}
	PY += 24;
}
static bool pButtonO_(const char *key, const char *label, float x, float w, float h, int row);
static bool pHeadBack(const char *title) {
	float y0 = PY, bw = 96, bh = 28;
	bool hit = pButtonO_("back", "Back", X0() + IW() - bw, bw, bh, (int)y0 + 1);
	if (D() && vis(y0, bh + 4)) {
		ttl(title, X0() + OFF(), sy(y0 + 21), 20, COL_TITLE, 0, IW() - bw - 10);
		gfx_rect_h(X0() + OFF(), sy(y0 + bh + 4), IW(), 1, COL_RULE, rgba(184, 129, 42, 0));
	}
	PY = y0 + bh + 10;
	return hit;
}
static void pText(const char *s, float size, Color c) {
	char lines[40][160]; int n = wrap(s, IW(), size, lines, 40);
	for (int i = 0; i < n; i++) { if (D() && vis(PY, size + 6)) txt(lines[i], X0() + OFF(), sy(PY + size), size, c, 0, 0); PY += roundf(size * 1.38f); }
}
static char banner_text[160]; static Color banner_col; static bool banner_set;
static bool same_rgb(Color a, Color b) { return a.r == b.r && a.g == b.g && a.b == b.b; }
/* a banner says what is happening now. Its colour says what kind of news it is: the seat's
 * colour for a player's turn, green for good news (connected, hosting), bronze for plain
 * information, and the ember-red bar only for danger. cap, when given, is a short caption
 * line above the main text (one line, the same height every time) */
static void pBannerX(const char *cap, const char *s, Color c) {
	if (!banner_set) { if (cap && *cap) snprintf(banner_text, sizeof banner_text, "%s - %s", cap, s); else snprintf(banner_text, sizeof banner_text, "%s", s); banner_col = c; banner_set = true; }
	bool danger = same_rgb(c, COL_DANGER), info = same_rgb(c, COL_GOLD);
	Color accent = info ? rgba(184, 129, 42, 255) : c;
	float tx = 18, tw0 = IW() - tx - 10;
	char lines[6][160]; int n = wrap(s, tw0, 13, lines, 3); if (n < 1) n = 1;
	float hc = cap && *cap ? 17 : 0, h = 12 + hc + n * 18;
	if (D() && vis(PY, h)) {
		float x = X0() + OFF(), y = sy(PY), w = IW();
		if (danger) gfx_desc_bar(x, y, w, h);
		else {
			gfx_rect_v(x, y, w, h, rgba(58, 50, 45, 252), rgba(36, 31, 28, 252));
			gfx_rect(x, y, w, 1, rgba(255, 230, 190, 34));
			gfx_outline(x, y, w, h, 2, 1, color_alpha(accent, .55f));
			gfx_rect(x, y, 5, h, accent);   /* the stripe: whose turn it is, or what kind of news */
		}
		if (hc) txt(cap, x + tx, y + 17, T_CAP, danger ? rgba(255, 214, 190, 255) : COL_SOFT, 0, tw0);
		for (int i = 0; i < n; i++) txt(lines[i], x + tx, y + hc + 22 + i * 18, 13, rgba(255, 244, 220, 255), 0, tw0);
	}
	PY += h + SP2;
}
static void pBanner(const char *s, Color c) { pBannerX(NULL, s, c); }
static void stat_tiles(float x, float y, float w, float h, int card);
static void pStats(int card) {
	if (D() && vis(PY, 40)) stat_tiles(X0() + OFF(), sy(PY), IW(), 40, card);
	PY += 40 + SP2;
}
typedef struct { bool primary, disabled, on, pref; float x, w, h; int row; } BOpt;
static bool pButtonO(const char *key, const char *label, BOpt o) {
	float h = o.h ? o.h : 30;
	Item *it = add_item(key, h, o.disabled);
	if (o.w) { it->x = o.x; it->w = o.w; }
	it->row = o.row; it->pref = o.pref || (o.primary && !o.disabled);
	if (D() && vis(it->y, h)) {
		bool f = focusOn(key); float x = it->x + OFF(), y = sy(it->y), cut = fminf(12, h * .4f);
		/* bars with angled ends, as on the box: gold for the main action, stone for the rest */
		if (o.primary && !o.disabled) { gfx_hexbar(x, y, it->w, h, cut, COL_GOLDHI, rgba(231, 168, 35, 255)); gfx_hexbar_line(x, y, it->w, h, cut, 1, rgba(106, 70, 16, 255)); }
		else { gfx_hexbar(x, y, it->w, h, cut, rgba(58, 51, 48, 250), rgba(29, 25, 22, 252)); gfx_hexbar_line(x, y, it->w, h, cut, 2, o.on ? COL_GOLD : rgba(122, 90, 36, 255)); }
		if (f) gfx_hexbar_line(x - 3, y - 3, it->w + 6, h + 6, cut + 1.5f, 2, COL_GOLDHI);
		ttl(label, x + it->w / 2, y + h / 2 + 7, h >= 30 ? 20 : 18, o.disabled ? COL_DIM : o.primary ? COL_GOLDINK : COL_TEXT, 1, it->w - 2 * cut - 8);
	}
	if (!o.row) PY += h + SP2;
	return !o.disabled && fired(key, NULL);
}
static bool pButton(const char *key, const char *label) { BOpt o = {0}; return pButtonO(key, label, o); }
static bool pButtonO_(const char *key, const char *label, float x, float w, float h, int row) { BOpt o = {0}; o.x = x; o.w = w; o.h = h; o.row = row; return pButtonO(key, label, o); }
static bool pPrimary(const char *key, const char *label, bool primary) { BOpt o = {0}; o.primary = primary; return pButtonO(key, label, o); }
/* a row of buttons: returns which one fired, or -1 */
static int pRow(int n, const char *const *keys, const char *const *labels, const bool *primary, const bool *disabled) {
	float gap = SP2, w = (IW() - gap * (n - 1)) / n, y0 = PY; int row = (int)y0 + 1, hit = -1;
	for (int i = 0; i < n; i++) {
		PY = y0; BOpt o = {0}; o.x = X0() + i * (w + gap); o.w = w; o.row = row; o.h = 28;
		o.primary = primary && primary[i]; o.disabled = disabled && disabled[i];
		if (pButtonO(keys[i], labels[i], o)) hit = i;
	}
	PY = y0 + 28 + SP2;
	return hit;
}
/* left/right through a list of choices: returns the new index, or -1 */
static int pSelect(const char *key, const char *label, const char *const *opts, int nopts, int idx, bool disabled) {
	float h = 30; Item *it = add_item(key, h, disabled); it->sel = true;
	if (idx < 0) idx = 0;
	if (D() && vis(it->y, h)) {
		bool f = focusOn(key); float x = X0() + OFF(), y = sy(it->y), w = IW();
		gfx_frost(x, y, w, h); if (f) gfx_gold_ring(x, y, w, h);
		float lw = fminf(tw(label, 12) + 6, w * .46f);
		txt(label, x + 10, y + 20, 12, COL_SOFT, 0, w * .46f);
		Color ac = disabled ? COL_DIM : f ? COL_GOLDHI : COL_GOLD;
		float ax = x + lw + 14, bx = x + w - 10, cy = y + h / 2;
		gfx_tri(ax, cy, ax + 7, cy - 5.5f, ax + 7, cy + 5.5f, ac);
		gfx_tri(bx, cy, bx - 7, cy - 5.5f, bx - 7, cy + 5.5f, ac);
		txt(nopts ? opts[idx % nopts] : "", (ax + 7 + bx - 7) / 2, y + 20, 13, disabled ? COL_DIM : COL_TEXT, 1, bx - ax - 26);
	}
	PY += h + SP2;
	int dir;
	if (!disabled && nopts && fired(key, &dir)) return ((idx + (dir ? dir : 1)) % nopts + nopts) % nopts;
	return -1;
}
static char *statLine(int card, char *b, size_t n) {
	const HbCard *c = &hb_cards[card];
	snprintf(b, n, "Life %d  Mv %d  Rng %d  Atk %d  Def %d  Ht %d", c->hp, c->mv, c->rg, c->at, c->df, c->figh);
	return b;
}
typedef struct { bool sel, dim, pref, act; int owner; const char *tag; } COpt;
static bool pCard(const char *key, int card, COpt o) {
	float h = 44; Item *it = add_item(key, h, false); it->card = card; it->pref = o.pref;
	const HbCard *c = &hb_cards[card];
	if (D() && vis(it->y, h)) {
		bool f = focusOn(key); float x = X0() + OFF(), y = sy(it->y), w = IW();
		gfx_frost(x, y, w, h);
		if (o.sel && !f) box(x + .5f, y + .5f, w - 1, h - 1, rgba(0, 0, 0, 0), COL_GOLD, 2, 2);
		if (f) gfx_gold_ring(x, y, w, h);
		portrait(x + 21, y + 22, 16, card, o.owner);
		Color tc = o.dim ? COL_DIM : COL_TEXT;
		txt(c->n, x + 44, y + 19, T_BODY, tc, 0, w - 100);
		char sub[200];
		if (o.tag) snprintf(sub, sizeof sub, "%s", o.tag);
		else {
			size_t l = (size_t)snprintf(sub, sizeof sub, "%s", c->kind == 0 ? "Hero" : c->kind == 1 ? "Squad" : "Base");
			if (c->f > 1) l += (size_t)snprintf(sub + l, sizeof sub - l, " of %d", c->f);
			for (int i = 0; i < c->nab && l < sizeof sub; i++) l += (size_t)snprintf(sub + l, sizeof sub - l, "%s%s", i ? ", " : " - ", hb_abil[c->ab[i]].name);
		}
		txt(sub, x + 44, y + 36, T_CAP, o.tag ? (o.owner >= 0 ? seatc(o.owner) : COL_GOLD) : (o.dim ? COL_DIM : COL_SOFT), 0, w - 54);
		char p[8]; snprintf(p, sizeof p, "%d", c->p); txt(p, x + w - 10, y + 19, 13, o.dim ? COL_DIM : COL_GOLD, 2, 0);
	}
	PY += h + SP1;
	return fired(key, NULL);
}
static void pSeatRow(int i, const char *right, bool active) {
	float h = 26;
	if (D() && vis(PY, h)) {
		float x = X0() + OFF(), w = IW(), y = sy(PY);
		box(x, y, w, h, COL_DARK, active ? COL_GOLD : rgba(200, 208, 220, 77), 2, active ? 1.5f : 1);
		gfx_circle(x + 13, y + h / 2, 5, seatc(i));
		char nm[120]; snprintf(nm, sizeof nm, "%s%s", seatName(S, i), S->seats[i].present && !game_local() && !strcmp(S->seats[i].id, hb.myId) ? " (you)" : "");
		float rw = right && *right ? tw(right, T_CAP) + 12 : 0;
		txt(nm, x + 25, y + 17, T_CAP, COL_TEXT, 0, w - 25 - 9 - rw);
		if (right && *right) txt(right, x + w - 9, y + 17, T_CAP, COL_SOFT, 2, 0);
	}
	PY += h + 4;
}
static void die_icon(float x, float y, int f) {
	box(x, y, 16, 16, f == 0 ? rgba(240, 217, 210, 255) : f == 1 ? rgba(214, 227, 242, 255) : rgba(239, 230, 207, 255), rgba(0, 0, 0, 0), 3, 0);
	if (f == 0) { gfx_circle(x + 8, y + 7, 4, rgba(156, 36, 20, 255)); gfx_rect(x + 5.5f, y + 10, 5, 3.5f, rgba(156, 36, 20, 255)); }
	else if (f == 1) { gfx_rect(x + 4, y + 3.5f, 8, 4.5f, rgba(31, 79, 136, 255)); gfx_tri(x + 4, y + 8, x + 12, y + 8, x + 8, y + 13, rgba(31, 79, 136, 255)); }
}
static void pDice(void) {
	if (!S || !S->has_roll || !S->roll.present) return;
	pHead("Last roll");
	if (S->roll.t[0]) { if (D() && vis(PY, 16)) txt(S->roll.t, X0() + OFF(), sy(PY + 12), T_CAP, COL_SOFT, 0, IW()); PY += 18; }
	for (int i = 0; i < S->roll.nrows; i++) {
		const RollRow *r = &S->roll.rows[i];
		bool dice = r->a.n > 0 || r->d.n > 0 || r->blink;
		float hh = 26 + (dice ? 20 : 0);
		if (D() && vis(PY, hh)) {
			float x0 = X0() + OFF(), w = IW(); box(x0, sy(PY), w, hh, COL_DARK, rgba(184, 129, 42, 90), 2, 1);
			float rw = tw(r->res, T_CAP);
			if (dice) { txt(r->l, x0 + 8, sy(PY) + 17, T_CAP, COL_TEXT, 0, w - 16); txt(r->res, x0 + w - 8, sy(PY) + 37, T_CAP, COL_GOLD, 2, 0); }
			else { txt(r->l, x0 + 8, sy(PY) + 17, T_CAP, COL_TEXT, 0, w - 24 - rw); txt(r->res, x0 + w - 8, sy(PY) + 17, T_CAP, COL_GOLD, 2, 0); }
			float x = x0 + 8, y = sy(PY) + 23;
			for (int k = 0; k < r->a.n; k++) { die_icon(x, y, r->a.f[k]); x += 19; }
			if (r->a.n) x += 9;
			for (int k = 0; k < r->d.n; k++) { die_icon(x, y, r->d.f[k]); x += 19; }
			if (r->blink) die_icon(x, y, 1);
		}
		PY += hh + 4;
	}
}
static void pLog(int n) {
	if (!S || !S->nlog) return;
	pHead("Battle log");
	for (int i = 0; i < S->nlog && i < n; i++) pText(S->log[i], T_CAP, COL_SOFT);
}

/* ------------------------------------------------------------ helpers on the game */
static bool ctl(int seat) { return game_ctl(seat); }
static int local_humans(void) { int n = 0; if (S) for (int i = 0; i < S->n; i++) if (game_ctl(i) && !isBot(S, i)) n++; return n; }
static int unit_idx(const char *id) { return id && id[0] && S ? unit_by_id(S, id) : -1; }
static void post(GameAction *a) { game_post(a); }
static void goScreen(int s) { vs.screen = s; vs.scroll = 0; vs.focusKey[0] = 0; vs.focus = F_PANEL; vs.drawerOpen = true; vs.freeScroll = false; }
static bool panelOpenScreen(void) { return !S || vs.screen != SCR_GAME; }
static void setFocus(int f) { bool drawer = f == F_PANEL; if (vs.focus == f && (L.dock || vs.drawerOpen == drawer)) return; vs.focus = f; if (!L.dock) vs.drawerOpen = drawer; }
static float boardRight(void) { return L.dock || vs.drawerOpen ? L.BW : L.SW - L.SX - GAP; }
static void toast(const char *m) { game_toast_set(m); }
static void endMyTurn(void) {
	if (!(S && S->phase == PH_BATTLE && S->turn.stage != ST_ORDERS && S->turn.stage != ST_INIT && ctl(S->turn.seat))) return;
	vs.sel[0] = 0; vs.detail = -1;
	GameAction a = { .type = GA_END }; post(&a);
}
static void leaveGame(void) { GameAction a = { .type = GA_LEAVE }; post(&a); goScreen(SCR_MENU); board_cam_reset(); }

/* ------------------------------------------------------------ screens */
static const char *LEVEL_OPTS[6] = {"Human", "Bot Beginner", "Bot Easy", "Bot Normal", "Bot Hard", "Bot Brutal"};
static const char *SIZE_OPTS[5] = {"Auto", "Standard (271)", "Large (397)", "Huge (631)", "Epic (1027)"};
static const int SIZE_R[5] = {0, 9, 11, 14, 18};
static const char *BUDGET_OPTS[5] = {"300 pts", "400 pts", "500 pts", "700 pts", "1000 pts"};
static const int BUDGETS[5] = {300, 400, 500, 700, 1000};
static int idx_of(const int *a, int n, int v) { for (int i = 0; i < n; i++) if (a[i] == v) return i; return 0; }
static void new_offline(bool watch) {
	GameAction a = { .type = GA_NEW_LOCAL };
	a.n = vs.off.n; a.budget = vs.off.b; a.R = vs.off.r; a.manual = vs.off.dice == 0; a.fixed = vs.off.order == 0; a.map = vs.off.map - 1;
	for (int i = 0; i < a.n; i++) a.lv[i] = watch && vs.off.seats[i] == LV_NONE ? LV_NORMAL : vs.off.seats[i];
	post(&a);
	goScreen(SCR_GAME);
	board_cam_reset();
}
/* the main menu: one thing to do first, two others, the rest in the START menu */
static void screenMenu(void) {
	PY = SP2;
	pHead("Play");
	if (game_has_save()) {
		if (pPrimary("cont", "Continue your game", true)) { GameAction a = { .type = GA_CONTINUE }; post(&a); goScreen(SCR_GAME); }
		if (pButton("newg", "New game")) goScreen(SCR_NEWGAME);
	} else if (pPrimary("newg", "New game", true)) goScreen(SCR_NEWGAME);
	if (pButton("online", "Play online")) goScreen(SCR_ONLINE);
	if (pButton("watch", "Watch bots battle")) { game_set_paused(false); new_offline(true); }
	pHead("Learn");
	static const char *rk[2] = {"roster", "rules"}, *rl[2] = {"Characters", "How to play"};
	int r = pRow(2, rk, rl, NULL, NULL);
	if (r == 0) goScreen(SCR_ROSTER);
	if (r == 1) goScreen(SCR_RULES);
	pText("Settings and Exit to Launcher are in the START menu.", T_CAP, COL_DIM);
}
/* a new game on this GameCube: the form, then Start */
static void screenNewGame(void) {
	PY = SP2;
	if (pHeadBack("New game")) goScreen(SCR_MENU);
	char nm[64]; snprintf(nm, sizeof nm, "Your name: %s", game_name()[0] ? game_name() : "Player 1");
	if (pButton("name", nm)) { vs.ime = IME_NAME; osk_open("Your name", game_name(), 20, 0); }
	{ const char *o[5] = {"2 players", "3 players", "4 players", "5 players", "6 players"}; int v = pSelect("offN", "Players", o, 5, vs.off.n - 2, false); if (v >= 0) vs.off.n = v + 2; }
	for (int i = 0; i < vs.off.n; i++) {
		char k[8], lab[16]; snprintf(k, sizeof k, "seat%d", i); snprintf(lab, sizeof lab, "Seat %d", i + 1);
		int v = pSelect(k, lab, LEVEL_OPTS, 6, vs.off.seats[i] + 1, false); if (v >= 0) vs.off.seats[i] = (int8_t)(v - 1);
	}
	{ int v = pSelect("offB", "Points", BUDGET_OPTS, 5, idx_of(BUDGETS, 5, vs.off.b), false); if (v >= 0) vs.off.b = BUDGETS[v]; }
	{
		const char *maps[HB_NPREBUILT + 1]; maps[0] = "Random";
		for (int i = 0; i < HB_NPREBUILT; i++) maps[i + 1] = hb_prebuilt_info[i].name;
		int v = pSelect("offM", "Battlefield", maps, HB_NPREBUILT + 1, vs.off.map, false); if (v >= 0) vs.off.map = v;
	}
	{ int v = pSelect("offR", "Board", SIZE_OPTS, 5, idx_of(SIZE_R, 5, vs.off.r), false); if (v >= 0) vs.off.r = SIZE_R[v]; }
	{ const char *o[2] = {"Roll them yourself", "Rolled for you"}; int v = pSelect("offD", "Dice", o, 2, vs.off.dice, false); if (v >= 0) vs.off.dice = v; }
	{ const char *o[2] = {"Fixed", "Roll for initiative"}; int v = pSelect("offO", "Turn order", o, 2, vs.off.order, false); if (v >= 0) vs.off.order = v; }
	PY += SP1;
	if (pPrimary("startOff", "Start game", true)) new_offline(false);
}
/* online: host here, or join a PC, Mac or GameCube on this network */
static void screenOnline(void) {
	NetInfo ni; onl_info(&ni);
	PY = SP2;
	if (pHeadBack("Play online")) goScreen(SCR_MENU);
	char nm[64]; snprintf(nm, sizeof nm, "Your name: %s", game_name()[0] ? game_name() : "Player 1");
	if (pButton("name", nm)) { vs.ime = IME_NAME; osk_open("Your name", game_name(), 20, 0); }
	if (ni.mode == NETM_OFF || !ni.open) {
		if (ni.mode == NETM_CLIENT) { char b[120]; snprintf(b, sizeof b, "Connecting to %s...", ni.addr); pBanner(b, COL_GOLD); }
		if (pPrimary("host", "Host a game here", ni.mode == NETM_OFF)) { GameAction a = { .type = GA_NET_HOST }; post(&a); }
		if (pButton("code", ni.finding ? "Looking for the room..." : "Join with a room code")) { vs.ime = IME_JOINCODE; osk_open("Room code", "", 8, 0); }
		if (pButton("addr", "Join by the host's address")) { vs.ime = IME_ADDR; osk_open("The host's address (as 192.168.1.20)", "", 40, 2); }
		pText(ni.ip[0] ? "Play with PCs, Macs and GameCubes on your network." : "The network adapter isn't connected yet. Check its cable, then try again.", T_CAP, COL_DIM);
		return;
	}
	char b[160];
	if (ni.mode == NETM_HOST) snprintf(b, sizeof b, "Hosting at %s%s", ni.addr, ni.players ? "" : " - friends join with a room code");
	else snprintf(b, sizeof b, "Connected to %s", ni.addr);
	pBanner(b, COL_OK);
	if (pPrimary("create", "Create a game", true)) {
		GameAction a = { .type = GA_NET_CREATE, .n = vs.off.n, .budget = vs.off.b, .R = vs.off.r };
		post(&a); goScreen(SCR_GAME);
	}
	{ const char *o[5] = {"2 players", "3 players", "4 players", "5 players", "6 players"}; int v = pSelect("offN", "Players", o, 5, vs.off.n - 2, false); if (v >= 0) vs.off.n = v + 2; }
	{ int v = pSelect("offB", "Points", BUDGET_OPTS, 5, idx_of(BUDGETS, 5, vs.off.b), false); if (v >= 0) vs.off.b = BUDGETS[v]; }
	if (pButton("code", "Join with a room code")) { vs.ime = IME_CODE; osk_open("Room code", "", 8, 0); }
	pHead(ni.ngames ? "Games here" : "No games here yet");
	for (int i = 0; i < ni.ngames; i++) {
		char k[16], lab[96]; snprintf(k, sizeof k, "g%s", ni.games[i].code);
		snprintf(lab, sizeof lab, "%s - %s - %d of %d seats", ni.games[i].code, ni.games[i].phase, ni.games[i].taken, ni.games[i].n);
		if (pButton(k, lab)) { GameAction a = { .type = GA_NET_JOIN }; snprintf(a.text, sizeof a.text, "%s", ni.games[i].code); post(&a); goScreen(SCR_GAME); }
	}
	PY += SP1;
	if (pButton("off", ni.mode == NETM_HOST ? "Stop hosting" : "Disconnect")) { GameAction a = { .type = GA_NET_OFF }; post(&a); }
}
static bool card_matches(int c, int left) {
	const HbCard *k = &hb_cards[c];
	switch (vs.filter) {
	case 1: if (k->kind != 0) return false; break; case 2: if (k->kind != 1) return false; break;
	case 3: if (!cardHas(c, AB_FLY)) return false; break; case 4: if (k->rg <= 1) return false; break;
	case 5: if (left >= 0 && k->p > left) return false; break;
	}
	if (vs.q[0]) {
		char hay[600]; size_t l = (size_t)snprintf(hay, sizeof hay, "%s %s %s", k->n, k->t, k->kind == 0 ? "hero" : "squad");
		for (int i = 0; i < k->nab && l < sizeof hay; i++) l += (size_t)snprintf(hay + l, sizeof hay - l, " %s", hb_abil[k->ab[i]].name);
		for (char *p = hay; *p; p++) if (*p >= 'A' && *p <= 'Z') *p += 32;
		char q[32]; snprintf(q, sizeof q, "%s", vs.q); for (char *p = q; *p; p++) if (*p >= 'A' && *p <= 'Z') *p += 32;
		if (!strstr(hay, q)) return false;
	}
	return true;
}
static int sorted_cards(int *out, int left) {
	int n = 0;
	for (int c = 0; c < HB_NCARDS; c++) if (card_matches(c, left)) out[n++] = c;
	for (int i = 1; i < n; i++) for (int j = i; j > 0; j--) {
		int a = out[j - 1], b = out[j];
		bool swap = vs.sort == 1 ? hb_cards[a].p < hb_cards[b].p : strcasecmp(hb_cards[a].n, hb_cards[b].n) > 0;
		if (!swap) break; out[j - 1] = b; out[j] = a;
	}
	return n;
}
static void pFilters(bool draft) {
	const char *o[6] = {"All", "Heroes", "Squads", "Flyers", "Ranged", "Affordable"};
	int v = pSelect("flt", "Show", o, draft ? 6 : 5, vs.filter, false); if (v >= 0) vs.filter = v;
	const char *so[2] = {"By name", "By points"};
	v = pSelect("srt", "Sort", so, 2, vs.sort, false); if (v >= 0) vs.sort = v;
	char b[64]; if (vs.q[0]) snprintf(b, sizeof b, "Search: %s (change)", vs.q); else snprintf(b, sizeof b, "Search name or ability");
	if (pButton("q", b)) { vs.ime = IME_SEARCH; osk_open("Search characters", vs.q, 24, 0); }
}
static void screenRoster(void) {
	PY = SP2;
	char h[48]; snprintf(h, sizeof h, "%d characters", HB_NCARDS);
	if (pHeadBack(h)) goScreen(S ? SCR_GAME : SCR_MENU);
	pFilters(false);
	static int list[HB_NCARDS]; int n = sorted_cards(list, -1);
	for (int i = 0; i < n; i++) { char k[24]; snprintf(k, sizeof k, "c%s", hb_cards[list[i]].id); COpt o = { .owner = -1 }; if (pCard(k, list[i], o)) vs.detail = list[i]; }
}
static void screenRules(void) {
	PY = SP2;
	if (pHeadBack("How to play")) goScreen(S ? SCR_GAME : SCR_MENU);
	static const char *R_[][2] = {
		{"Build", "The host shapes the battlefield and marks start zones. Trees and walls block movement and sight. Water ends movement; lava ends it and burns. Sand and snow cost 1 extra move, swamp 2; roads cost half. Ice gives -1 defense, castle stone +1 defense, power shards +1 attack."},
		{"Structures", "Ruins give +1 defense, a tower gives +1 range, a shrine heals a wound at the end of each turn, and a bridge lets figures cross water."},
		{"Draft", "Snake draft from one shared roster: every character can be drafted once. Stay within your points, or stop early."},
		{"Order markers", "Each round every player secretly places markers 1, 2 and 3 (and a decoy X) on their army cards. One card can carry several."},
		{"Turns", "Players take the turn marked 1, then 2, then 3, in turn order (fixed, or by a d20 initiative roll). The marked card moves its figures, then attacks. A marker on a destroyed card is a lost turn."},
		{"Moving", "Each space costs 1, plus 1 per level climbed. A figure can climb a ledge up to its Height. Dropping its Height or more is a fall. Leaving an adjacent enemy gives it a 1-die attack."},
		{"Combat", "Dice show 3 skulls, 2 shields, 1 blank. Attacker counts skulls, defender counts shields; each extra skull is a wound. Standing higher gives +1 die."},
		{"Winning", "Be the last army standing (a 40-round limit decides by surviving points)."},
		{"Controls", "The Control Stick moves the pointer and A clicks: select, move and attack on the board, or choose in the panel. Hold A and move to drag the board or scroll the panel, or push the pointer against the panel's top or bottom edge. B cancels, X ends your turn (lowers terrain in the editor), Y shows the card of the figure under the pointer (anywhere else it opens the panel), Z jumps to your next figure. Hold L to zoom out and R to zoom in (press harder to zoom faster). In a game the C-Stick turns and tilts the battlefield; on the menus it scrolls. The + Control Pad steps the cursor hex by hex, or moves through the panel and scrolls its text. START opens the menu."},
	};
	for (unsigned i = 0; i < sizeof R_ / sizeof R_[0]; i++) { pHead(R_[i][0]); pText(R_[i][1], 12, COL_TEXT); }
}
static int owner_of(int card) { for (int s = 0; s < HB_MAXP; s++) for (int j = 0; j < S->narmy[s]; j++) if (S->army[s][j] == card) return s; return -1; }
static void screenGame(void) {
	int ph = S->phase; PY = 10;
	if (ph == PH_LOBBY || ph == PH_MAP) {
		if (game_local()) pBanner(ph == PH_LOBBY ? "Game on this GameCube" : "Battlefield editor", COL_GOLD);
		else {
			char b[96]; snprintf(b, sizeof b, "Room %s", S->code); pBanner(b, COL_GOLD);
			NetInfo ni; onl_info(&ni);
			char t[160]; snprintf(t, sizeof t, ni.mode == NETM_HOST ? "Friends join with this room code, or by this GameCube's address, %s." : "Waiting for everyone to take a seat.", ni.addr);
			pText(t, T_CAP, COL_SOFT);
			bool seated = false; for (int i = 0; i < S->n; i++) if (S->seats[i].present && !strcmp(S->seats[i].id, hb.myId)) seated = true;
			if (!seated) for (int i = 0; i < S->n; i++) if (!S->seats[i].present) {
				char k[12], l[32]; snprintf(k, sizeof k, "take%d", i); snprintf(l, sizeof l, "Take seat %d", i + 1);
				if (pPrimary(k, l, true)) { GameAction a = { .type = GA_NET_SEAT, .seat = i }; post(&a); }
			}
			if (ph == PH_LOBBY && !game_is_host()) pText("The host picks the battlefield and starts the draft.", T_CAP, COL_DIM);
		}
		if (game_is_host()) {
			if (ph == PH_MAP) {
				pText("Move the cursor on the board and press A to build, X to lower.", 12, COL_SOFT);
				const char *tools[5] = {"Raise", "Lower", "Repaint", "Start zone", "Structure"}; static const char *tk[5] = {"raise", "lower", "paint", "zone", "struct"};
				int ti = 0; for (int i = 0; i < 5; i++) if (!strcmp(vs.edit_tool, tk[i])) ti = i;
				int v = pSelect("tool", "Tool", tools, 5, ti, false); if (v >= 0) snprintf(vs.edit_tool, sizeof vs.edit_tool, "%s", tk[v]);
				if (!strcmp(vs.edit_tool, "zone")) { const char *o[HB_MAXP]; for (int i = 0; i < S->n; i++) o[i] = seatName(S, i); v = pSelect("zs", "Zone for", o, S->n, vs.edit_seat, false); if (v >= 0) vs.edit_seat = v; }
				else if (!strcmp(vs.edit_tool, "struct")) { const char *o[5]; for (int i = 0; i < 5; i++) o[i] = hb_struct_info[i].name; v = pSelect("st", "Structure", o, 5, vs.edit_struct, false); if (v >= 0) vs.edit_struct = v; }
				else { const char *o[13]; for (int i = 0; i < 12; i++) o[i] = hb_terr[i].name; o[12] = "Tree"; v = pSelect("terr", "Terrain", o, 13, vs.edit_terr, false); if (v >= 0) vs.edit_terr = v; }
			}
			static const char *kinds[8] = {"choose...", "Rolling Hills", "Lava Rift", "Twin Isles", "Frozen Peaks", "Swamp Delta", "Castle Siege", "Open Field"};
			static const char *kk[8] = {"", "hills", "lava", "islands", "frozen", "swamp", "castle", "flat"};
			int v = pSelect("gen", "New layout", kinds, 8, 0, false);
			if (v > 0) { GameAction a = { .type = GA_GENMAP }; snprintf(a.text, sizeof a.text, "%s", kk[v]); post(&a); }
			v = pSelect("bsz", "Board size", SIZE_OPTS + 1, 4, idx_of(SIZE_R + 1, 4, S->R), false);
			if (v >= 0) { GameAction a = { .type = GA_BOARDSIZE, .a = SIZE_R[v + 1] }; post(&a); board_cam_reset(); }
			static const char *rk[2] = {"autoZ", "clr"}, *rl[2] = {"Auto zones", "Clear"};
			int r = pRow(2, rk, rl, NULL, NULL);
			if (r == 0) { GameAction a = { .type = GA_AUTOZONES }; post(&a); }
			if (r == 1) { GameAction a = { .type = GA_CLEARMAP }; post(&a); }
			if (ph == PH_LOBBY && pButton("toMap", "Edit the battlefield")) { GameAction a = { .type = GA_NEWMAP }; post(&a); }
			if (pPrimary("toDraft", "Lock map and start draft", true)) { GameAction a = { .type = GA_TODRAFT }; post(&a); }
		}
		pHead("Players"); for (int i = 0; i < S->n; i++) pSeatRow(i, game_local() || S->seats[i].present ? "" : "open", false);
	} else if (ph == PH_DRAFT) {
		int seat = draftSeat(S); bool me = ctl(seat); int left = budgetFor(S, seat) - pts(S, seat);
		char b[200]; snprintf(b, sizeof b, "%s - %d pts left", me ? (game_local() ? seatName(S, seat) : "Your pick") : seatName(S, seat), left);
		if (me && game_local()) snprintf(b, sizeof b, "%s, your pick - %d pts left", seatName(S, seat), left);
		else if (!me) snprintf(b, sizeof b, "%s is picking - %d pts left", seatName(S, seat), left);
		pBanner(b, seatc(seat));
		for (int i = 0; i < S->n; i++) { char r[32]; snprintf(r, sizeof r, "%d/%d pts", pts(S, i), budgetFor(S, i)); pSeatRow(i, r, i == seat); }
		if (me && pButton("pass", "Stop drafting")) { GameAction a = { .type = GA_PASS }; post(&a); }
		pFilters(true);
		static int list[HB_NCARDS]; int n = sorted_cards(list, me ? left : -1);
		for (int i = 0; i < n; i++) {
			int c = list[i], o = owner_of(c); bool can = me && o < 0 && hb_cards[c].p <= left;
			char k[24]; snprintf(k, sizeof k, "c%s", hb_cards[c].id);
			char tag[120]; if (o >= 0) snprintf(tag, sizeof tag, "Drafted by %s", seatName(S, o));
			COpt opt = { .pref = can, .dim = o >= 0 || (me && hb_cards[c].p > left), .owner = o, .tag = o >= 0 ? tag : NULL };
			if (pCard(k, c, opt)) { if (can) { GameAction a = { .type = GA_PICK, .card = c }; post(&a); } else vs.detail = c; }
		}
	} else if (ph == PH_DEPLOY) {
		int seat = -1;
		int seats[HB_MAXP], ns = deploySeats(S, seats);
		for (int i = 0; i < ns; i++) if (ctl(seats[i]) && !S->deploy_ready[seats[i]]) { seat = seats[i]; break; }
		if (seat < 0) {
			pBanner("Waiting for the other armies", COL_GOLD);
		} else {
			int un = 0; for (int i = 0; i < S->nunits; i++) if (S->units[i].o == seat && S->units[i].k == HNONE) un++;
			char b[160]; snprintf(b, sizeof b, "%s: deploy your army", seatName(S, seat)); pBanner(b, seatc(seat));
			pText("Pick a card, then press A on an open hex in your colored zone. Press it on a placed figure to pick it up.", 12, COL_SOFT);
			static const char *rk[2] = {"autoDep", "ready"}, *rl[2] = {"Auto-deploy", "Ready"}; bool pr[2] = {false, true};
			int r = pRow(2, rk, rl, pr, NULL);
			if (r == 0) { GameAction a = { .type = GA_AUTODEPLOY, .seat = seat }; post(&a); }
			if (r == 1) {
				vs.deploySel[0] = 0; GameAction a = { .type = GA_READY, .seat = seat, .a = 1 }; post(&a);
				if (un > 0) { char m[80]; if (un == 1) snprintf(m, sizeof m, "1 figure was placed for you."); else snprintf(m, sizeof m, "%d figures were placed for you.", un); toast(m); }
			}
			char h[40]; snprintf(h, sizeof h, "To place - %d", un); pHead(h);
			int16_t cards[64]; int nc = 0;
			for (int i = 0; i < S->nunits; i++) { const Unit *u = &S->units[i]; if (u->o != seat || u->k != HNONE) continue; bool d = false; for (int j = 0; j < nc; j++) if (cards[j] == u->card) d = true; if (!d && nc < 64) cards[nc++] = u->card; }
			int si = unit_idx(vs.deploySel);
			for (int j = 0; j < nc; j++) {
				int cnt = 0; for (int i = 0; i < S->nunits; i++) if (S->units[i].o == seat && S->units[i].k == HNONE && S->units[i].card == cards[j]) cnt++;
				char tag[32]; snprintf(tag, sizeof tag, "%d to place", cnt); char k[24]; snprintf(k, sizeof k, "d%s", hb_cards[cards[j]].id);
				COpt o = { .sel = si >= 0 && S->units[si].card == cards[j], .owner = -1, .tag = tag };
				if (pCard(k, cards[j], o)) {
					for (int i = 0; i < S->nunits; i++) if (S->units[i].o == seat && S->units[i].k == HNONE && S->units[i].card == cards[j]) { snprintf(vs.deploySel, sizeof vs.deploySel, "%s", S->units[i].id); break; }
					setFocus(F_BOARD);
				}
			}
		}
		pHead("Players");
		for (int i = 0; i < S->n; i++) pSeatRow(i, S->deploy_ready[i] ? "ready" : "placing...", false);
	} else if (ph == PH_BATTLE || ph == PH_OVER) {
		const Turn *t = &S->turn;
		if (ph == PH_OVER) {
			char b[160]; if (S->winner >= 0) snprintf(b, sizeof b, "%s is victorious", seatName(S, S->winner)); else snprintf(b, sizeof b, "The battle ends in a draw");
			pBanner(b, S->winner >= 0 ? seatc(S->winner) : COL_GOLD);
			if (game_is_host()) {
				static const char *rk[2] = {"rematch", "newMap"}, *rl[2] = {"Rematch", "New map"}; bool pr[2] = {true, false};
				int r = pRow(2, rk, rl, pr, NULL);
				if (r == 0) { GameAction a = { .type = GA_REMATCH }; post(&a); }
				if (r == 1) { GameAction a = { .type = GA_NEWMAP }; post(&a); }
			}
		} else if (S->has_pend && S->pend.present) {
			int roller = pendRoller(S);
			if (S->pend.kind == 0) pBanner("Parting strikes!", COL_DANGER);
			else { char b[200], c[64]; int ai = unit_by_id(S, S->pend.by), ti = unit_by_id(S, S->pend.list[S->pend.i]);
				snprintf(c, sizeof c, "Attack - %d vs %d dice", S->pend.A, S->pend.D);
				snprintf(b, sizeof b, "%s attacks %s", hb_cards[S->units[ai].card].n, hb_cards[S->units[ti].card].n); pBannerX(c, b, seatc(S->units[ai].o)); }
			if (roller >= 0 && ctl(roller)) {
				if (local_humans() > 1) { char w[120]; snprintf(w, sizeof w, "%s rolls.", seatName(S, roller)); pText(w, T_CAP, COL_SOFT); }
				const char *b = S->pend.kind == 0 ? "Roll strike dice" : S->pend.step == 0 ? "Roll attack dice" : "Roll defense dice";
				if (pPrimary("roll", b, true)) { GameAction a = { .type = GA_PEND }; post(&a); }
			} else { char b[120]; snprintf(b, sizeof b, "Waiting for %s to roll.", seatName(S, roller)); pText(b, 12, COL_SOFT); }
		} else if (t->stage == ST_INIT && t->init.present) {
			char b[64]; snprintf(b, sizeof b, "Round %d - roll for initiative", t->round); pBanner(b, COL_GOLD);
			for (int i = 0; i < t->init.ng; i++) {
				int sseat = t->init.group[i];
				char r[16]; if (t->init.has_cur[sseat]) snprintf(r, sizeof r, "%d", t->init.cur[sseat]); else snprintf(r, sizeof r, "...");
				pSeatRow(sseat, r, false);
				if (!t->init.has_cur[sseat] && ctl(sseat)) { char k[16], lab[120]; snprintf(k, sizeof k, "ini%d", sseat); snprintf(lab, sizeof lab, "Roll the d20"); if (pPrimary(k, lab, true)) { GameAction a = { .type = GA_INIT, .seat = sseat }; post(&a); } }
			}
		} else if (classic(S) && t->stage == ST_ORDERS) {
			char b[80]; snprintf(b, sizeof b, "Round %d - Place order markers", t->round); pBanner(b, COL_GOLD);
			int need[HB_MAXP], nn = needOrders(S, need), seat = -1;
			for (int i = 0; i < nn; i++) if (ctl(need[i])) { seat = need[i]; break; }
			if (seat >= 0) {
				int16_t cards[64]; int nc = cardsAlive(S, seat, cards);
				if (!(vs.ord.seat == seat && vs.ord.round == t->round)) { vs.ord.seat = seat; vs.ord.round = t->round; vs.ord.o[0] = vs.ord.o[1] = vs.ord.o[2] = cards[0]; vs.ord.o[3] = cards[nc - 1]; }
				char h[120]; snprintf(h, sizeof h, "%s: secret orders", seatName(S, seat)); pHead(h);
				int humans = 0; for (int i = 0; i < S->n; i++) if (!isBot(S, i)) humans++;
				pText(humans > 1 && game_local() ? "Choose the card for each of your three turns this round. X is a decoy. Other players: look away." : "Choose the card for each of your three turns this round. X is a decoy.", 12, COL_SOFT);
				const char *names[64]; for (int i = 0; i < nc; i++) names[i] = hb_cards[cards[i]].n;
				static const char *mk[4] = {"ord1", "ord2", "ord3", "ordX"}, *ml[4] = {"Order 1", "Order 2", "Order 3", "Decoy X"};
				for (int m = 0; m < 4; m++) {
					int ci = 0; for (int i = 0; i < nc; i++) if (cards[i] == vs.ord.o[m]) ci = i;
					int v = pSelect(mk[m], ml[m], names, nc, ci, false); if (v >= 0) vs.ord.o[m] = cards[v];
				}
				if (pPrimary("lock", "Lock in orders", true)) { GameAction a = { .type = GA_ORDERS, .seat = seat }; memcpy(a.ord, vs.ord.o, sizeof a.ord); post(&a); setFocus(F_BOARD); }
			}
			pHead("Orders");
			int alive[HB_MAXP], na = aliveSeats(S, alive);
			for (int i = 0; i < na; i++) pSeatRow(alive[i], t->has_orders[alive[i]] ? "placed" : "placing...", false);
		} else {
			bool me = ctl(t->seat);
			char b[200], c[200]; const char *who = me ? (game_local() && local_humans() > 1 ? seatName(S, t->seat) : "Your turn") : seatName(S, t->seat);
			if (classic(S) && t->card >= 0) { snprintf(c, sizeof c, "Round %d - Order %d - %s", t->round, t->marker, who); snprintf(b, sizeof b, "%s", hb_cards[t->card].n); }
			else { snprintf(c, sizeof c, "Round %d", t->round); snprintf(b, sizeof b, "%s", t->card >= 0 ? hb_cards[t->card].n : who); if (t->card >= 0) snprintf(c, sizeof c, "Round %d - %s", t->round, who); }
			pBannerX(c, b, seatc(t->seat));
			if (t->card >= 0) pStats(t->card);
			if (me) {
				pText(t->attacking ? "Attacking: pick a figure, then a red-ringed target." : "Move figures (gold-ringed hexes), then attack. Attacking ends movement.", 12, COL_SOFT);
				int16_t cards[64]; int nc = 0;
				if (classic(S)) { if (t->card >= 0) cards[nc++] = (int16_t)t->card; }
				else nc = cardsAlive(S, t->seat, cards);
				for (int j = 0; j < nc; j++) {
					char tag[200]; size_t l = 0; tag[0] = 0;
					for (int i = 0; i < S->nunits && l < sizeof tag - 40; i++) {
						const Unit *u = &S->units[i]; if (u->card != cards[j] || u->o != t->seat || u->hp <= 0) continue;
						char one[48]; if (hb_cards[u->card].hp > 1) snprintf(one, sizeof one, "HP %d", (int)u->hp); else snprintf(one, sizeof one, "fig");
						l += (size_t)snprintf(tag + l, sizeof tag - l, "%s%s%s%s", l ? ", " : "", one, t->moved[i] ? " moved" : "", t->atk[i] ? " attacked" : "");
					}
					char k[24]; snprintf(k, sizeof k, "a%s", hb_cards[cards[j]].id);
					COpt o = { .sel = t->card == cards[j], .owner = -1, .tag = tag };
					if (pCard(k, cards[j], o)) {
						for (int i = 0; i < S->nunits; i++) { const Unit *u = &S->units[i]; if (u->card == cards[j] && u->o == t->seat && u->hp > 0 && u->k != HNONE) { vs.cur = u->k; snprintf(vs.sel, sizeof vs.sel, "%s", u->id); if (t->card != cards[j]) { GameAction a = { .type = GA_CARD, .card = cards[j] }; post(&a); } setFocus(F_BOARD); board_focus(u->k); break; } }
					}
				}
				if (pPrimary("end", t->card >= 0 ? "End turn (X)" : "Pass turn", true)) endMyTurn();
			}
			if (classic(S)) {
				for (int i = 0; i < HB_MAXP; i++) if (t->has_orders[i] && ctl(i)) {
					char h[120]; snprintf(h, sizeof h, "%s's markers", seatName(S, i)); pHead(h);
					static const char *mn[4] = {"1", "2", "3", "X"};
					for (int m = 0; m < 4; m++) {
						bool used = false; if (m < 3) for (int x = 0; x <= t->idx && x < t->norder; x++) if (t->order[x].i == i && t->order[x].m == m + 1) used = true;
						const char *nm = t->orders[i][m] >= 0 ? hb_cards[t->orders[i][m]].n : "?";
						if (D() && vis(PY, 18)) {
							float x = X0() + OFF(), w = IW(), y = sy(PY);
							txt(mn[m], x + 4, y + 13, T_CAP, used ? COL_DIM : COL_GOLD, 0, 0);
							txt(nm, x + 22, y + 13, T_CAP, used ? COL_DIM : COL_TEXT, 0, w - 22 - (m == 3 ? tw("decoy", T_CAP) : used ? tw("used", T_CAP) : 0) - 14);
							if (used || m == 3) txt(m == 3 ? "decoy" : "used", x + w - 4, y + 13, T_CAP, COL_DIM, 2, 0);
						}
						PY += 18;
					}
				}
			}
		}
		pHead("Armies");
		for (int i = 0; i < S->n; i++) {
			int alive = 0, all = 0; for (int u = 0; u < S->nunits; u++) if (S->units[u].o == i) { all++; if (S->units[u].hp > 0) alive++; }
			char r[32]; snprintf(r, sizeof r, "%d/%d figures", alive, all); pSeatRow(i, r, ph == PH_BATTLE && t->seat == i);
		}
	}
	if (game_local() && S->has_bots && ph != PH_OVER) {
		bool any = false; for (int i = 0; i < S->n; i++) if (isBot(S, i)) any = true;
		if (any) {
			pHead("Bots");
			char sp[32]; snprintf(sp, sizeof sp, "Speed: %s", vs.bot_speed);
			const char *rk[2] = {"bs", "bp"}, *rl[2] = {sp, game_paused() ? "Resume" : "Pause"};
			int r = pRow(2, rk, rl, NULL, NULL);
			if (r == 0) { const char *n = !strcmp(vs.bot_speed, "slow") ? "normal" : !strcmp(vs.bot_speed, "normal") ? "fast" : "slow"; snprintf(vs.bot_speed, sizeof vs.bot_speed, "%s", n); game_set_bot_speed(n); settings_set_value("botSpeed", n); }
			if (r == 1) game_set_paused(!game_paused());
			if (pButton("diff", vs.showDiff ? "Hide bot difficulty" : "Change bot difficulty")) vs.showDiff = !vs.showDiff;
			if (vs.showDiff) for (int i = 0; i < S->n; i++) if (isBot(S, i)) {
				char k[8]; snprintf(k, sizeof k, "lv%d", i);
				int v = pSelect(k, seatName(S, i), hb_level_name, 5, S->bots[i], false);
				if (v >= 0) { GameAction a = { .type = GA_BOTLEVEL, .seat = i, .a = v }; post(&a); }
			}
		}
	}
	if (ph == PH_BATTLE || ph == PH_OVER) pDice();
	if (ph != PH_DRAFT) pLog(ph == PH_OVER ? 12 : 6);
	PY += 6;
	static const char *rk[2] = {"rules", "leave"}, *rl[2] = {"Rules", "Leave game"};
	int r = pRow(2, rk, rl, NULL, NULL);
	if (r == 0) goScreen(SCR_RULES);
	if (r == 1) leaveGame();
}
static void build_panel(int p) {
	pass = p;
	if (p == P_LAYOUT) { nitems = 0; banner_set = false; }
	else nitems = 0;
	if (vs.screen == SCR_ROSTER) screenRoster();
	else if (vs.screen == SCR_RULES) screenRules();
	else if (vs.screen == SCR_NEWGAME) screenNewGame();
	else if (vs.screen == SCR_ONLINE) screenOnline();
	else if (S) screenGame();
	else screenMenu();
	if (p == P_LAYOUT) vs.contentH = PY + 10;
}

/* ------------------------------------------------------------ the board: what A does there */
static void clickHex(HKey k) {
	if (!S || k == HNONE) return;
	if (S->phase == PH_MAP) {
		if (!game_is_host()) return;
		GameAction a = { .type = GA_EDIT, .k = k, .a = vs.edit_terr < 12 ? "gdrswlnimpcx"[vs.edit_terr] : 't', .seat = vs.edit_seat, .b = vs.edit_struct };
		snprintf(a.text, sizeof a.text, "%s", vs.edit_tool); post(&a); return;
	}
	if (S->phase == PH_DEPLOY) {
		int seat = -1, seats[HB_MAXP], ns = deploySeats(S, seats);
		for (int i = 0; i < ns; i++) if (ctl(seats[i]) && !S->deploy_ready[seats[i]]) { seat = seats[i]; break; }
		if (seat < 0) { toast("You are ready."); return; }
		int occ = unitAt(S, k);
		if (occ >= 0 && S->units[occ].o == seat) { snprintf(vs.deploySel, sizeof vs.deploySel, "%s", S->units[occ].id); GameAction a = { .type = GA_UNPLACE, .seat = seat }; snprintf(a.uid, sizeof a.uid, "%s", S->units[occ].id); post(&a); return; }
		if (zt_get(&S->zones, k) != seat || occ >= 0 || hasTree(S, k)) { toast("Place figures on open hexes in your colored start zone."); return; }
		int ui_ = unit_idx(vs.deploySel);
		if (ui_ < 0 || S->units[ui_].k != HNONE) { ui_ = -1; for (int i = 0; i < S->nunits; i++) if (S->units[i].o == seat && S->units[i].k == HNONE) { ui_ = i; break; } }
		if (ui_ < 0) return;
		GameAction a = { .type = GA_PLACE, .k = k, .seat = seat }; snprintf(a.uid, sizeof a.uid, "%s", S->units[ui_].id); post(&a);
		/* the next figure of the same card */
		vs.deploySel[0] = 0;
		for (int i = 0; i < S->nunits; i++) if (i != ui_ && S->units[i].o == seat && S->units[i].k == HNONE && S->units[i].card == S->units[ui_].card) { snprintf(vs.deploySel, sizeof vs.deploySel, "%s", S->units[i].id); break; }
		return;
	}
	if (S->phase != PH_BATTLE || S->turn.stage == ST_ORDERS || S->turn.stage == ST_INIT) return;
	if (S->has_pend && S->pend.present) { if (ctl(pendRoller(S))) toast("Roll the dice first (A in the panel)."); return; }
	const Turn *t = &S->turn; bool me = ctl(t->seat); int occ = unitAt(S, k);
	if (!me) { if (occ >= 0) vs.detail = S->units[occ].card; return; }
	int si = unit_idx(vs.sel);
	if (si >= 0 && S->units[si].hp > 0) {
		static Targets tg; targetsFor(S, si, &tg);
		for (int i = 0; i < tg.n; i++) if (tg.k[i] == k) { GameAction a = { .type = GA_ATTACK, .k = k }; snprintf(a.uid, sizeof a.uid, "%s", vs.sel); post(&a); return; }
		if (!t->attacking && !t->moved[si]) {
			static MoveOpts mo; moveOpts(S, si, &mo);
			for (int i = 0; i < mo.ndest; i++) if (mo.node[mo.dest[i]].k == k) { GameAction a = { .type = GA_MOVE, .k = k }; snprintf(a.uid, sizeof a.uid, "%s", vs.sel); post(&a); return; }
		}
	}
	if (occ >= 0 && S->units[occ].o == t->seat) {
		const Unit *u = &S->units[occ];
		if (classic(S) && t->card != u->card) { char m[200]; snprintf(m, sizeof m, "Order %d is on %s.", t->marker, t->card >= 0 ? hb_cards[t->card].n : "?"); toast(m); vs.detail = u->card; return; }
		if (t->card >= 0 && t->card != u->card) {
			bool started = t->attacking; for (int i = 0; i < S->nunits; i++) if (t->moved[i]) started = true;
			if (started) { char m[200]; snprintf(m, sizeof m, "This turn belongs to %s.", hb_cards[t->card].n); toast(m); vs.detail = u->card; return; }
		}
		if (t->card != u->card) { GameAction a = { .type = GA_CARD, .card = u->card }; post(&a); }
		snprintf(vs.sel, sizeof vs.sel, "%s", u->id);
		return;
	}
	if (occ >= 0) vs.detail = S->units[occ].card;
}
static void moveCursor(int dx, int dy) {
	/* to the neighbouring hex whose direction on screen best matches the + Control Pad */
	static const int NB[6][2] = {{1,-1},{1,0},{0,1},{-1,1},{-1,0},{0,-1}};
	if (vs.cur == HNONE) vs.cur = HK(0, 0);
	float x0, y0; if (!board_project(vs.cur, 0, &x0, &y0)) return;
	HKey best = HNONE; float bs = -1e9f;
	for (int d = 0; d < 6; d++) {
		int q = HQ(vs.cur) + NB[d][0], r = HR(vs.cur) + NB[d][1];
		if (!inBoard(q, r)) continue;
		float x, y; if (!board_project(HK(q, r), 0, &x, &y)) continue;
		float vx = x - x0, vy = y - y0, l = hypotf(vx, vy); if (l < 1e-3f) l = 1;
		float s = (vx * dx + vy * dy) / l;
		if (s > bs) { bs = s; best = HK(q, r); }
	}
	if (best != HNONE && bs > .3f) { vs.cur = best; board_focus(best); }
}
static void centerCursor(void) {
	HKey k = HNONE;
	if (S) {
		for (int i = 0; i < S->nunits && k == HNONE; i++) { const Unit *u = &S->units[i]; if (u->hp > 0 && u->k != HNONE && ctl(u->o) && !isBot(S, u->o)) k = u->k; }
		if (k == HNONE) for (int i = 0; i < S->zones.n; i++) if (ctl(S->zones.seat[i])) { k = S->zones.key[i]; break; }
	}
	vs.cur = k == HNONE ? HK(0, 0) : k;
}

/* ------------------------------------------------------------ pop-ups */
static int menu_items(const char **out) {
	int n = 0; out[n++] = "Resume";
	if (S) out[n++] = "Leave game";
	out[n++] = "How to play"; out[n++] = "Settings"; out[n++] = "Exit to Launcher";
	return n;
}
static void menu_choose(int i) {
	audio_sfx("click", 0, 0);
	const char *o[8]; menu_items(o);
	const char *c = o[i];
	vs.menuOpen = false;
	if (!strcmp(c, "Leave game")) leaveGame();
	else if (!strcmp(c, "How to play")) goScreen(SCR_RULES);
	else if (!strcmp(c, "Settings")) { vs.settings = true; settings_open(); }
	else if (!strcmp(c, "Exit to Launcher")) vs.quit = true;
}
static void menu_geom(float *x, float *y, float *w, float *h, int *n) {
	const char *o[8]; *n = menu_items(o); *w = 300; *h = 58 + *n * 34; *x = (L.SW - *w) / 2; *y = (L.CT + L.CH - *h) / 2;
}
static void draw_menu(void) {
	gfx_rect(0, 0, L.SW, L.SH, rgba(0, 0, 0, 140));
	float x, y, w, h; int n; menu_geom(&x, &y, &w, &h, &n);
	gfx_panel(x, y, w, h);
	ttl("Menu", x + 14, y + 22, 20, COL_TITLE, 0, 0); gfx_rect_h(x + 14, y + 30, w - 28, 1, COL_RULE, rgba(184, 129, 42, 0));
	const char *o[8]; menu_items(o);
	for (int i = 0; i < n; i++) {
		float ry = y + 44 + i * 34, bx = x + 14, bw = w - 28;
		gfx_hexbar(bx, ry, bw, 26, 10, rgba(58, 51, 48, 250), rgba(29, 25, 22, 252)); gfx_hexbar_line(bx, ry, bw, 26, 10, 2, rgba(122, 90, 36, 255));
		if (i == vs.menuIdx) gfx_hexbar_line(bx - 3, ry - 3, bw + 6, 32, 11.5f, 2, COL_GOLDHI);
		ttl(o[i], bx + bw / 2, ry + 20, 18, COL_TEXT, 1, bw - 28);
	}
}
/* the four stats as coloured tiles, as on the box cards: Move green, Range grey, Attack red,
 * Defense blue; the number big in the display face over a small label */
static void stat_tiles(float x, float y, float w, float h, int card) {
	const HbCard *c = &hb_cards[card];
	static const char *lab[4] = {"MOVE", "RANGE", "ATTACK", "DEFENSE"};
	static const u8 col[4][3] = {{31, 107, 58}, {75, 79, 87}, {142, 27, 27}, {29, 79, 145}};
	int v[4] = {c->mv, c->rg, c->at, c->df};
	float g = 4, tw = floorf((w - 3 * g) / 4);
	for (int i = 0; i < 4; i++) {
		float tx = x + i * (tw + g);
		Color k = rgba(col[i][0], col[i][1], col[i][2], 255), d = rgba(col[i][0] * 6 / 10, col[i][1] * 6 / 10, col[i][2] * 6 / 10, 255);
		gfx_rrect_v(tx, y, tw, h, 3, k, d); gfx_outline(tx, y, tw, h, 3, 1, rgba(0, 0, 0, 140));
		char n[8]; snprintf(n, sizeof n, "%d", v[i]);
		gfx_title(tx + tw / 2, y + h * .40f, n, h * .62f, rgba(255, 248, 230, 255), 1, 0);
		gfx_text(tx + tw / 2, y + h - 8, lab[i], 9, rgba(255, 240, 215, 220), 1, tw - 4);
	}
}

/* the card, as on the box: gold rim, red name banner, the portrait and points medal, the four
 * stats as bars, then the abilities on parchment */
void ui_debug_detail(int card) { vs.detail = card; }   /* the PC test host's card check */
static void draw_detail(int cid) {
	const HbCard *c = &hb_cards[cid];
	float right = L.dock || vs.drawer > .5f ? L.BW : L.SW - L.SX - GAP, x = roundf(L.LX), w = roundf(fminf(right - x, 520)), y = roundf(L.CT + 46);
	char lines[40][160]; int nl = 0;
	for (int i = 0; i < c->nab && nl < 36; i++) { char a[400]; snprintf(a, sizeof a, "%s: %s", hb_abil[c->ab[i]].name, hb_abil[c->ab[i]].desc); nl += wrap(a, w - 40, 12, lines + nl, 40 - nl); }
	float h = roundf(fminf(L.CH - y, 168 + nl * 16));
	gfx_float_shadow(x, y, w, h, 4);
	gfx_hexbar(x, y, w, h, 10, rgba(247, 215, 122, 255), rgba(138, 90, 24, 255));        /* gold rim */
	gfx_hexbar(x + 3, y + 3, w - 6, h - 6, 9, rgba(38, 32, 28, 255), rgba(16, 13, 11, 255));
	/* name banner */
	float by = y + 10, bh = 34;
	gfx_rect_v(x + 3, by, w - 6, bh, rgba(196, 40, 26, 255), rgba(110, 14, 12, 255));
	gfx_rect(x + 3, by, w - 6, 1, rgba(255, 160, 110, 200)); gfx_rect(x + 3, by + bh - 1, w - 6, 1, rgba(42, 18, 0, 255));
	{ float room = w - 76 - 64, s = 26, nw = ttw(c->n, 26); if (nw > room) s = fmaxf(17, floorf(26 * room / nw));
	  ttl(c->n, x + 76, by + 17 + s * .36f, s, rgba(255, 244, 220, 255), 0, room); }
	/* portrait in a gold ring, overlapping the banner */
	gfx_circle(x + 40, by + 26, 31, rgba(42, 18, 0, 255)); gfx_circle(x + 40, by + 26, 29, rgba(231, 176, 74, 255));
	portrait(x + 40, by + 26, 26, cid, -1);
	/* points medal */
	float mx = x + w - 36, my = by + bh / 2;
	gfx_circle(mx, my, 22, rgba(42, 18, 0, 255)); gfx_circle(mx, my, 20, rgba(247, 215, 122, 255)); gfx_circle(mx, my, 16, rgba(196, 140, 40, 255));
	char p[8]; snprintf(p, sizeof p, "%d", c->p); gfx_title(mx, my - 3, p, 20, rgba(42, 18, 0, 255), 1, 0);
	gfx_text(mx, my + 11, "PTS", 8, rgba(42, 18, 0, 255), 1, 0);
	/* kind and life */
	char sub[160]; snprintf(sub, sizeof sub, "%s - %s", c->t, c->kind == 0 ? "Hero" : c->kind == 1 ? "Squad" : "Base"); if (c->f > 1) { size_t l = strlen(sub); snprintf(sub + l, sizeof sub - l, " of %d", c->f); }
	char life[24]; snprintf(life, sizeof life, "LIFE %d", c->hp);
	float lw = ttw(life, 18) + 22, lx = x + w - 14 - lw;
	{ /* the title and kind; smaller, then the title alone, when that's too long */
		float room = lx - 8 - (x + 76), s = T_CAP;
		if (tw(sub, s) > room) s = 11;
		if (tw(sub, s) > room) snprintf(sub, sizeof sub, "%s", c->t);
		txt(sub, x + 76, by + bh + 16, s, COL_SOFT, 0, room);
	}
	gfx_rrect_v(lx, by + bh + 4, lw, 20, 10, rgba(196, 40, 26, 255), rgba(110, 14, 12, 255));
	ttl(life, lx + lw / 2, by + bh + 21, 18, rgba(255, 244, 220, 255), 1, 0);
	/* stats */
	stat_tiles(x + 12, y + 74, w - 24, 46, cid);
	/* abilities on parchment */
	float ay = y + 128, ah = h - 128 - 10;
	if (ah > 12) {
		gfx_rrect_v(x + 12, ay, w - 24, ah, 3, rgba(239, 230, 210, 255), rgba(217, 205, 178, 255));
		gfx_outline(x + 12, ay, w - 24, ah, 3, 1, rgba(122, 90, 36, 255));
		gfx_scissor(x + 12, ay, w - 24, ah);
		for (int i = 0; i < nl; i++) {
			float ly = ay + 18 + i * 16; if (ly > ay + ah - 2) break;
			char *colon = strchr(lines[i], ':');
			bool head = colon && i == 0; for (int k = 0; k < c->nab && !head; k++) if (!strncmp(lines[i], hb_abil[c->ab[k]].name, strlen(hb_abil[c->ab[k]].name)) && lines[i][strlen(hb_abil[c->ab[k]].name)] == ':') head = true;
			if (head) {
				*colon = 0; float nw = tw(lines[i], 12);
				txt(lines[i], x + 22, ly, 12, rgba(142, 27, 27, 255), 0, 0); txt(":", x + 22 + nw, ly, 12, rgba(142, 27, 27, 255), 0, 0);
				txt(colon + 1, x + 22 + nw + tw(":", 12), ly, 12, rgba(42, 30, 18, 255), 0, 0); *colon = ':';
			} else txt(lines[i], x + 22, ly, 12, rgba(42, 30, 18, 255), 0, 0);
		}
		gfx_scissor_off();
	}
}

/* ------------------------------------------------------------ the HUD over the board */
static void draw_logo(float cx, float cy, float s) {
	float r = s, k = .866f * r, t = s * .17f, y = 0;
	static const char *cols[3][2] = {{"#76571f", "#96702a"}, {"#4b4c50", "#5f6066"}, {"#3a5426", "#4c6b30"}};
	for (int i = 0; i < 3; i++) {
		Color l = hexc(cols[i][0], 255), rc = hexc(cols[i][1], 255);
		gfx_tri(cx - k, cy + r / 2 + y, cx, cy + r + y, cx, cy + r + y + t, l); gfx_tri(cx - k, cy + r / 2 + y, cx, cy + r + y + t, cx - k, cy + r / 2 + y + t, l);
		gfx_tri(cx, cy + r + y, cx + k, cy + r / 2 + y, cx + k, cy + r / 2 + y + t, rc); gfx_tri(cx, cy + r + y, cx + k, cy + r / 2 + y + t, cx, cy + r + y + t, rc);
		y += t;
	}
	for (int ring = 0; ring < 2; ring++) {
		float rr = ring ? r * .4f : r; Color c = ring ? hexc("#e8e3d3", 255) : hexc("#d4a74a", 255);
		for (int i = 0; i < 6; i++) { float a0 = 3.14159f / 3 * i - 3.14159f / 2, a1 = 3.14159f / 3 * (i + 1) - 3.14159f / 2; gfx_tri(cx, cy, cx + cosf(a0) * rr, cy + sinf(a0) * rr, cx + cosf(a1) * rr, cy + sinf(a1) * rr, c); }
	}
}
static const char *phase_name(int p) { static const char *n[] = {"Lobby", "Building the map", "Draft", "Deployment", "Battle", "Game over"}; return n[p]; }
static void draw_hud(void) {
	float right = boardRight();
	if (!S) {
		/* the wordmark: HEXBOUND in gold on a gold-rimmed hexagon plate, a red LEGENDS ribbon */
		float w = L.BW - L.LX, c = roundf(L.LX + w / 2), k = fminf(1, (w - 24) / 420.f), pw = roundf(420 * k), ph = roundf(100 * k), top = roundf(L.CT + (L.SH * .56f - L.CT) * .5f - ph * .62f);
		float px = c - pw / 2;
		gfx_hexbar(px, top, pw, ph, ph * .36f, rgba(247, 215, 122, 255), rgba(107, 70, 18, 255));
		gfx_hexbar(px + 6, top + 6, pw - 12, ph - 12, ph * .33f, rgba(58, 18, 8, 255), rgba(18, 5, 4, 255));
		gfx_wordmark(c + 2, top + ph / 2 + 3, k, rgba(0, 0, 0, 170));
		gfx_wordmark(c, top + ph / 2 + 1, k, rgba(242, 193, 78, 255));
		float rw = ttw("L E G E N D S", 22) + 40, ry = top + ph - 10;
		gfx_rrect_v(c - rw / 2, ry, rw, 30, 3, rgba(231, 176, 74, 255), rgba(138, 90, 24, 255));
		gfx_rrect_v(c - rw / 2 + 2, ry + 2, rw - 4, 26, 2, rgba(181, 29, 22, 255), rgba(109, 13, 11, 255));
		gfx_title(c, ry + 15, "L E G E N D S", 22, rgba(255, 233, 184, 255), 1, 0);
		gfx_text(c, ry + 44, "HEX SKIRMISH FOR GAMECUBE", 12, rgba(255, 217, 160, 255), 1, 0);
		return;
	}
	bool closed = !L.dock && !vs.drawerOpen;
	char left[200];
	if (closed && banner_set) snprintf(left, sizeof left, "%s", banner_text);
	else { snprintf(left, sizeof left, "%s - %s", game_local() ? "Offline" : S->code, phase_name(S->phase)); if (S->phase == PH_BATTLE && S->turn.present) { size_t l = strlen(left); snprintf(left + l, sizeof left - l, " - Round %d", S->turn.round); } }
	/* a red ribbon with a gold edge, the round on a gold hexagon at its head */
	{
		bool rnd = S->phase == PH_BATTLE && S->turn.present && !(closed && banner_set);
		char rtxt[200]; snprintf(rtxt, sizeof rtxt, "%s", left);
		if (rnd) { char *r = strstr(rtxt, " - Round "); if (r) *r = 0; }
		float hx = L.LX, hw = rnd ? 56 : 0, hy = L.CT, rh = 28;
		float lw = fminf(ttw(rtxt, 20) + 34 + (closed && banner_set ? 14 : 0), right - L.LX - hw - 8);
		float rx = hx + (rnd ? hw - 12 : 0);
		gfx_float_shadow(rx, hy + 2, lw + 12, rh, 2);
		gfx_hexbar(rx, hy + 2, lw + 12, rh, 10, rgba(231, 176, 74, 255), rgba(138, 90, 24, 255));
		gfx_hexbar(rx + 2, hy + 4, lw + 8, rh - 4, 9, rgba(196, 40, 26, 255), rgba(110, 14, 12, 255));
		float x = rx + (rnd ? 20 : 14);
		if (closed && banner_set) { gfx_circle(x + 4, hy + 16, 5, banner_col); x += 14; }
		ttl(rtxt, x, hy + 23, 20, rgba(255, 244, 220, 255), 0, lw - (x - rx) - 6);
		if (rnd) {
			/* the hexagon: ROUND over the number */
			float cx = hx + 26, cy = hy + 16, r = 26;
			gfx_hexbar(cx - r, cy - r * .87f, 2 * r, 2 * r * .87f, r / 2, rgba(255, 224, 138, 255), rgba(184, 129, 42, 255));
			gfx_hexbar_line(cx - r, cy - r * .87f, 2 * r, 2 * r * .87f, r / 2, 1, rgba(106, 70, 16, 255));
			gfx_text(cx, cy - 11, "ROUND", 8, rgba(42, 18, 0, 255), 1, 0);
			char n[8]; snprintf(n, sizeof n, "%d", S->turn.round); gfx_title(cx, cy + 4, n, 26, rgba(42, 18, 0, 255), 1, 0);
		}
	}
	/* the hex under the cursor */
	bool show = vs.pointer ? vs.pointerOnBoard : vs.focus == F_BOARD;
	const char *col = show && vs.cur != HNONE ? ht_get(&S->map, vs.cur) : NULL;
	if (col) {
		char g[16]; int ng = 0; for (const char *c = col; *c; c++) if (*c != 't') g[ng++] = *c; g[ng] = 0;
		const char *tn = "?"; for (int i = 0; i < 12; i++) if (ng && hb_terr[i].key[0] == g[ng - 1]) tn = hb_terr[i].name;
		char l1[160], l0[160]; snprintf(l1, sizeof l1, "%s%s, height %d", strchr(col, 't') ? "Tree on " : "", tn, ng);
		const char *st = structAt(S, vs.cur); if (st) { size_t l = strlen(l1); snprintf(l1 + l, sizeof l1 - l, ", %s", st); }
		int u = unitAt(S, vs.cur); char hp[24] = "";
		if (u >= 0) { snprintf(l0, sizeof l0, "%s", hb_cards[S->units[u].card].n); snprintf(hp, sizeof hp, "HP %d/%d", (int)S->units[u].hp, hb_cards[S->units[u].card].hp); }
		float w0 = u >= 0 ? 16 + tw(l0, 12) + 10 + tw(hp, 12) : 0;
		float w = roundf(fminf(fmaxf(tw(l1, 12), w0) + 22, right - L.LX - 8)), h = 10 + (u >= 0 ? 2 : 1) * 17, by = L.CH - h;
		box(L.LX, by, w, h, rgba(16, 13, 11, 232), rgba(122, 90, 36, 255), 4, 1);
		int li = 0;
		if (u >= 0) {
			float y0 = by + 21;
			gfx_circle(L.LX + 14, y0 - 4, 4.5f, seatc(S->units[u].o));
			txt(hp, L.LX + w - 10, y0, 12, COL_GOLD, 2, 0);
			txt(l0, L.LX + 24, y0, 12, COL_TEXT, 0, w - 34 - tw(hp, 12) - 8); li++;
		}
		txt(l1, L.LX + 10, by + 21 + 17 * li, 12, COL_SOFT, 0, w - 20);
	}
	if (closed) {
		float tx = L.SW - L.SX - GAP - 30, ty = (L.CT + L.CH) / 2 - 40;
		gfx_rrect_v(tx, ty, 30, 80, 4, rgba(76, 94, 114, 230), rgba(40, 54, 70, 235)); gfx_outline(tx, ty, 30, 80, 4, 1, COL_EDGE);
		gfx_tri(tx + 9, ty + 30, tx + 19, ty + 23, tx + 19, ty + 37, COL_TEXT);
		box(tx + 6, ty + 48, 18, 18, rgba(8, 8, 10, 255), rgba(255, 255, 255, 77), 9, 1); txt("Y", tx + 15, ty + 61, 11, COL_SOFT, 1, 0);
	}
	int th = game_thinking();
	if ((th >= 0 || game_paused()) && game_local()) {
		char m[160]; if (game_paused()) snprintf(m, sizeof m, "Bots paused"); else snprintf(m, sizeof m, "%s is thinking...", seatName(S, th));
		float w = ttw(m, 20) + 40, x2 = roundf((L.LX + right - w) / 2), y2 = L.CT + 40;
		gfx_float_shadow(x2, y2, w, 28, 4);
		gfx_hexbar(x2, y2, w, 28, 10, COL_GOLDHI, rgba(231, 168, 35, 255)); gfx_hexbar_line(x2, y2, w, 28, 10, 1, rgba(106, 70, 16, 255));
		ttl(m, x2 + w / 2, y2 + 21, 20, COL_GOLDINK, 1, 0);
	}
}
static void draw_toast(void) {
	const char *m = game_toast(NOW); if (!m) return;
	float right = S ? boardRight() : L.BW;
	char lines[6][160]; int n = wrap(m, fminf(440, right - L.LX - 40), 13, lines, 6);
	float w = 0; for (int i = 0; i < n; i++) w = fmaxf(w, gfx_text_width(lines[i], 13)); w += 36;
	float h = 14 + n * 18, x = (L.LX + right - w) / 2, y = L.CH - h - (S ? 46 : 0);
	gfx_desc_bar(x, y, w, h);
	for (int i = 0; i < n; i++) gfx_text(x + w / 2, y + 20 + i * 18 - 4.7f, lines[i], 13, rgba(236, 235, 255, 255), 1, 0);
}

/* ------------------------------------------------------------ input */
static Item *item_at(float x, float y) {
	float off = OFF(), yy = y - L.CY + vs.scroll;
	for (int i = 0; i < nitems; i++) { Item *it = &items[i]; if (yy >= it->y && yy <= it->y + it->h && x >= it->x + off && x <= it->x + off + it->w) return it; }
	return NULL;
}
static bool overPanel(float x, float y) { float px = panelX(); return y >= L.PY - GAP / 2 && y <= L.PY + L.PH + GAP / 2 && x >= px - GAP / 2 && x <= px + L.PW + GAP / 2 && (L.dock || vs.drawer > .5f); }
static bool overTab(float x, float y) { if (!S || L.dock || vs.drawerOpen) return false; float tx = L.SW - L.SX - GAP - 30 - 6, ty = (L.CT + L.CH) / 2 - 40 - 6; return x >= tx && x <= tx + 38 && y >= ty && y <= ty + 92; }
static void activate(Item *it, int dir) { if (!it || (it->disabled && !it->sel)) { audio_sfx("deny", 0, 0); return; } audio_sfx("click", 0, 0); snprintf(act_key, sizeof act_key, "%s", it->key); act_dir = dir; act_pending = true; }
static Item *focused(void) { for (int i = 0; i < nitems; i++) if (!strcmp(items[i].key, vs.focusKey)) return &items[i]; return NULL; }
#define SCROLL_STEP 48
static bool panel_scroll_step(int d) {
	float mx = fmaxf(0, vs.contentH - L.VH), ns = fmaxf(0, fminf(mx, vs.scroll + d * SCROLL_STEP));
	if (fabsf(ns - vs.scroll) < .5f) return false;
	vs.scroll = ns; vs.freeScroll = true; return true;
}
static void panelMove(int d) {
	int idx[MAXITEMS], n = 0; for (int i = 0; i < nitems; i++) if (!items[i].disabled || items[i].sel) idx[n++] = i;
	if (!n) { panel_scroll_step(d); return; }
	int fi = -1, from; for (int i = 0; i < n; i++) if (!strcmp(items[idx[i]].key, vs.focusKey)) fi = i;
	from = fi;
	if (fi < 0) fi = 0;
	else {
		Item *cur = &items[idx[fi]];
		if (cur->row) { int j = fi; while (j >= 0 && j < n && items[idx[j]].row == cur->row) j += d; fi = j < 0 ? 0 : j >= n ? n - 1 : j; }
		else { fi += d; if (fi < 0) fi = 0; if (fi >= n) fi = n - 1; }
	}
	Item *to = &items[idx[fi]];
	bool far = d > 0 ? to->y + to->h - (vs.scroll + L.VH) > SCROLL_STEP : vs.scroll - to->y > SCROLL_STEP;
	if (fi == from || far) { if (panel_scroll_step(d) || fi == from) return; }   /* at the end: stay put */
	if (strcmp(vs.focusKey, to->key)) audio_sfx("hover", 0, 0);
	snprintf(vs.focusKey, sizeof vs.focusKey, "%s", to->key);
	vs.freeScroll = false;
}
static bool item_shown(const Item *it) { return it->y + it->h > vs.scroll + 2 && it->y < vs.scroll + L.VH - 2; }
static void panelSide(int d) {
	Item *it = focused(); if (!it) return;
	if (it->sel) { activate(it, d); return; }
	if (it->row) {
		int k = -1, row[16], nr = 0; for (int i = 0; i < nitems && nr < 16; i++) if (items[i].row == it->row && !items[i].disabled) { if (&items[i] == it) k = nr; row[nr++] = i; }
		if (k >= 0 && k + d >= 0 && k + d < nr) snprintf(vs.focusKey, sizeof vs.focusKey, "%s", items[row[k + d]].key);
	}
}
static void pointer_hover(void) {
	float x = vs.px, y = vs.py; bool hover = false;
	if (vs.menuOpen) {
		float mx, my, mw, mh; int n; menu_geom(&mx, &my, &mw, &mh, &n);
		for (int i = 0; i < n; i++) { float ry = my + 44 + i * 34; if (x >= mx + 14 && x <= mx + mw - 14 && y >= ry && y <= ry + 26) { vs.menuIdx = i; hover = true; } }
	} else if (vs.detail >= 0) hover = false;
	else if (overTab(x, y)) hover = true;
	else if (overPanel(x, y)) {
		vs.pointerOnBoard = false; vs.focus = F_PANEL;
		Item *it = item_at(x, y); hover = it && !it->disabled;
		if (it) snprintf(vs.focusKey, sizeof vs.focusKey, "%s", it->key);
	} else if (S && vs.screen == SCR_GAME && !overPanel(x, y)) {
		vs.pointerOnBoard = true; vs.focus = F_BOARD;
		HKey k = board_pick(x, y); hover = k != HNONE;
		if (k != HNONE) vs.cur = k;
	}
	vs.hover = hover;
}
/* L and R zoom out and in smoothly while held: how far the analog trigger is pressed sets
 * the speed (a full click is full speed); the zoom keeps a little momentum and eases to a stop */
static float zoom_vel, zoom_last, cam_dt;
static void zoom_update(const GameInput *in) {
	float dt = zoom_last > 0 ? fminf(.1f, (NOW - zoom_last) / 1000.f) : 0; zoom_last = NOW; cam_dt = dt;
	if (!S) { zoom_vel = 0; return; }
	float tl = (in->buttons & PAD_TRIGGER_L) ? 1 : fmaxf(0, fminf(1, (in->lt - 40) / 120.f));
	float tr = (in->buttons & PAD_TRIGGER_R) ? 1 : fmaxf(0, fminf(1, (in->rt - 40) / 120.f));
	float want = (tr - tl) * 1.6f;                   /* log-zoom a second: full press ~5x a second */
	zoom_vel += (want - zoom_vel) * fminf(1, dt * 12);
	if (fabsf(zoom_vel) < .002f && want == 0) { zoom_vel = 0; return; }
	BoardCam *c = board_cam();
	float z = c->zoom * expf(zoom_vel * dt);
	if (z < 1) { z = 1; if (zoom_vel < 0) zoom_vel = 0; }
	if (z > 3.2f) { z = 3.2f; if (zoom_vel > 0) zoom_vel = 0; }
	float k = z / c->zoom; c->zoom = z;
	/* keep what is at the centre in the centre (ui_update then keeps the hex being looked at,
	 * the cursor's or the pointer's, where it is) */
	c->panx *= k; c->pany *= k;
}
/* as the zoom comes back out to the widest, the board re-centres */
static void zoom_recentre(void) {
	BoardCam *c = board_cam();
	if (zoom_vel < 0) { float e = fmaxf(0, fminf(1, (1.25f - c->zoom) / .25f)); c->panx *= 1 - e * .25f; c->pany *= 1 - e * .25f; }
	if (c->zoom <= 1.0001f) c->panx = c->pany = 0;
}
/* the figures Z steps through: on your turn, the active card's; otherwise the figures of the
 * armies you play (all of them when you only watch), in a stable order */
static void jump_next(void) {
	int cand[HB_MAXUNITS], n = 0;
	bool myTurn = S->phase == PH_BATTLE && S->turn.present && S->turn.stage == ST_PLAY && ctl(S->turn.seat) && S->turn.card >= 0;
	/* first the active card's figures that haven't moved, then all of its figures, then yours, then everyone's */
	for (int pass = 0; pass < 4 && !n; pass++)
		for (int i = 0; i < S->nunits; i++) {
			const Unit *u = &S->units[i]; if (u->hp <= 0 || u->k == HNONE) continue;
			bool active = myTurn && u->card == S->turn.card && u->o == S->turn.seat;
			if (pass == 0 && !(active && !S->turn.moved[i])) continue;
			if (pass == 1 && !active) continue;
			if (pass == 2 && !ctl(u->o)) continue;
			cand[n++] = i;
		}
	if (!n) { audio_sfx("deny", 0, 0); return; }
	int cur = vs.cur != HNONE ? unitAt(S, vs.cur) : -1, at = -1;
	for (int i = 0; i < n; i++) if (cand[i] == cur) at = i;
	const Unit *u = &S->units[cand[(at + 1) % n]];
	vs.cur = u->k; vs.pointer = false; setFocus(F_BOARD);
	if (myTurn && u->card == S->turn.card) snprintf(vs.sel, sizeof vs.sel, "%s", u->id);
	board_focus(u->k);
	audio_sfx("hover", 0, 0);
}
static void handle_input(void) {
	GameInput in; input_game_take(&in);
	u32 b = in.buttons, pressed = b & ~vs.prevButtons, released = vs.prevButtons & ~b; vs.prevButtons = b;
	if (vs.ime || vs.settings) { vs.touch.on = false; return; }
	vs.px = in.px; vs.py = in.py;
	if (in.pmoved) { vs.pointer = true; vs.pointerAt = NOW; }
	if (pressed & (PAD_BUTTON_UP | PAD_BUTTON_DOWN | PAD_BUTTON_LEFT | PAD_BUTTON_RIGHT)) vs.pointer = false;
	if (vs.pointer) pointer_hover();
	if (vs.menuOpen) {
		const char *o[8]; int n = menu_items(o);
		if (input_repeat(PAD_BUTTON_UP)) vs.menuIdx = (vs.menuIdx + n - 1) % n;
		if (input_repeat(PAD_BUTTON_DOWN)) vs.menuIdx = (vs.menuIdx + 1) % n;
		if (pressed & PAD_BUTTON_A) {
			if (vs.pointer) { float mx, my, mw, mh; int nn; menu_geom(&mx, &my, &mw, &mh, &nn); bool inside = vs.px >= mx && vs.px <= mx + mw && vs.py >= my && vs.py <= my + mh; bool on = false; for (int i = 0; i < nn; i++) { float ry = my + 44 + i * 34; if (vs.px >= mx + 14 && vs.px <= mx + mw - 14 && vs.py >= ry && vs.py <= ry + 26) on = true; } if (on) menu_choose(vs.menuIdx); else if (!inside) vs.menuOpen = false; }
			else menu_choose(vs.menuIdx);
		}
		if (pressed & (PAD_BUTTON_B | PAD_BUTTON_START)) { vs.menuOpen = false; audio_sfx("close", 0, 0); }
		return;
	}
	if (pressed & PAD_BUTTON_START) { vs.menuOpen = true; vs.menuIdx = 0; vs.touch.on = false; audio_sfx("open", 0, 0); return; }
	if (vs.detail >= 0 && (pressed & (PAD_BUTTON_B | PAD_BUTTON_A | PAD_BUTTON_Y))) { vs.detail = -1; return; }
	BoardCam *cam = board_cam();
	/* Y on a figure: its card; anywhere else: between the board and the panel */
	if ((pressed & PAD_BUTTON_Y) && S) {
		bool onBoard = vs.pointer ? vs.pointerOnBoard : vs.focus == F_BOARD;
		int u = onBoard && vs.cur != HNONE ? unitAt(S, vs.cur) : -1;
		if (u >= 0) { vs.detail = S->units[u].card; audio_sfx("open", 0, 0); return; }
		if (!panelOpenScreen()) setFocus(vs.focus == F_BOARD || (!L.dock && !vs.drawerOpen) ? F_PANEL : F_BOARD);
	}
	/* Z: the cursor jumps to the next figure (as Advance Wars' L and Wargroove's L/R) */
	if ((pressed & PAD_TRIGGER_Z) && S) jump_next();
	zoom_update(&in);
	bool onPanel = vs.pointer ? overPanel(vs.px, vs.py) : vs.focus == F_PANEL, inGame = S && vs.screen == SCR_GAME;
	if (!inGame && abs(in.ry) > 18) { float mx = fmaxf(0, vs.contentH - L.VH); vs.dragScroll = true; vs.scroll = fmaxf(0, fminf(mx, vs.scroll - in.ry / 80.f * 9)); }
	else if (inGame) {
		/* the C-Stick turns and tilts smoothly: the further it's pushed, the faster
		 * (up to 75 degrees a second turning, 40 tilting), with a dead zone at rest */
		float ax = abs(in.rx) > 16 ? (in.rx - (in.rx > 0 ? 16 : -16)) / 64.f : 0, ay = abs(in.ry) > 16 ? (in.ry - (in.ry > 0 ? 16 : -16)) / 64.f : 0;
		ax = fmaxf(-1, fminf(1, ax)); ay = fmaxf(-1, fminf(1, ay));
		vs.yawT += ax * fabsf(ax) * 75 * cam_dt;
		vs.pitchT = fmaxf(22, fminf(88, vs.pitchT - ay * fabsf(ay) * 40 * cam_dt));
	}
	if (abs(in.ry) <= 18 && !vs.touch.on) vs.dragScroll = false;
	/* the pointer pushed against the panel's top or bottom edge scrolls it */
	if (vs.pointer && !vs.touch.on && (L.dock || vs.drawer > .5f)) {
		float px0 = panelX(), top = L.PY + 24, bot = L.PY + L.PH - 24, mx = fmaxf(0, vs.contentH - L.VH);
		if (vs.px >= px0 && vs.px <= px0 + L.PW) {
			float v = 0;
			if (vs.py <= top && in.ly > 20) v = -(in.ly - 20) / 60.f * 9;
			if (vs.py >= bot && in.ly < -20) v = -(in.ly + 20) / 60.f * 9;
			if (v != 0) { vs.dragScroll = true; vs.scroll = fmaxf(0, fminf(mx, vs.scroll + v)); }
		}
	}
	/* the pointer pushed against the edge of the board pans it */
	if (vs.pointer && S && !onPanel && !vs.touch.on) {
		float k = 7 / 80.f, px = 0, py = 0;
		if (vs.px <= 1 && in.lx < -20) px = -in.lx * k;
		if (vs.px >= L.SW - 2 && in.lx > 20 && !L.dock && !vs.drawerOpen) px = -in.lx * k;
		if (vs.py <= 1 && in.ly > 20) py = in.ly * k;
		if (vs.py >= L.SH - 2 && in.ly < -20) py = in.ly * k;
		cam->panx += px; cam->pany += py;
	}
	bool up = input_repeat(PAD_BUTTON_UP), down = input_repeat(PAD_BUTTON_DOWN), left = input_repeat(PAD_BUTTON_LEFT), right = input_repeat(PAD_BUTTON_RIGHT);
	/* A with the pointer: a tap, or (held and moved) a drag */
	if (vs.pointer) {
		float x = vs.px, y = vs.py;
		if (pressed & PAD_BUTTON_A) {
			if (overTab(x, y)) setFocus(F_PANEL);
			else {
				int area = overPanel(x, y) ? 1 : 0;
				if (area >= 0) { vs.touch.on = true; vs.touch.moved = false; vs.touch.sx = x; vs.touch.sy = y; vs.touch.area = area; vs.touch.panx = cam->panx; vs.touch.pany = cam->pany; vs.touch.scroll = vs.scroll; }
			}
		} else if (vs.touch.on && (b & PAD_BUTTON_A)) {
			if (hypotf(x - vs.touch.sx, y - vs.touch.sy) > 10) vs.touch.moved = true;
			if (vs.touch.moved && vs.touch.area == 0) { cam->panx = vs.touch.panx + (x - vs.touch.sx); cam->pany = vs.touch.pany + (y - vs.touch.sy); }
			else if (vs.touch.moved && vs.touch.area == 1) { vs.dragScroll = true; vs.scroll = fmaxf(0, fminf(fmaxf(0, vs.contentH - L.VH), vs.touch.scroll - (y - vs.touch.sy))); }
		} else if (vs.touch.on && (released & PAD_BUTTON_A)) {
			vs.touch.on = false; vs.dragScroll = false;
			if (!vs.touch.moved) {
				if (vs.touch.area == 0) {
					if (!L.dock && vs.drawerOpen && !panelOpenScreen()) setFocus(F_BOARD);
					else if (S && vs.screen == SCR_GAME) { vs.focus = F_BOARD; HKey k = board_pick(vs.touch.sx, vs.touch.sy); if (k != HNONE) { vs.cur = k; clickHex(k); } }
				} else {
					Item *it = item_at(vs.touch.sx, vs.touch.sy);
					if (it) { vs.focus = F_PANEL; snprintf(vs.focusKey, sizeof vs.focusKey, "%s", it->key); if (it->sel) activate(it, vs.touch.sx < it->x + OFF() + it->w * .45f ? -1 : 1); else activate(it, 0); }
				}
			}
		}
	}
	if (vs.focus == F_PANEL && (L.dock || vs.drawerOpen)) {
		if (up) panelMove(-1); if (down) panelMove(1); if (left) panelSide(-1); if (right) panelSide(1);
		if (!vs.pointer && (pressed & PAD_BUTTON_A)) { Item *it = focused(); if (it && (!vs.freeScroll || item_shown(it))) { vs.freeScroll = false; activate(it, 0); } }
		if ((pressed & PAD_BUTTON_B) && S && !panelOpenScreen()) setFocus(F_BOARD);
		else if ((pressed & PAD_BUTTON_B) && vs.screen != SCR_MENU && vs.screen != SCR_GAME) goScreen(S ? SCR_GAME : SCR_MENU);
	} else if (S) {
		if (up) moveCursor(0, -1); if (down) moveCursor(0, 1); if (left) moveCursor(-1, 0); if (right) moveCursor(1, 0);
		if (!vs.pointer && (pressed & PAD_BUTTON_A)) clickHex(vs.cur);
		if ((pressed & PAD_BUTTON_B) && vs.sel[0]) vs.sel[0] = 0;
	}
	if (pressed & PAD_BUTTON_X) {
		if (S && S->phase == PH_MAP) { if (vs.pointer) { HKey k = board_pick(vs.px, vs.py); if (k != HNONE) vs.cur = k; } char t[8]; snprintf(t, sizeof t, "%s", vs.edit_tool); snprintf(vs.edit_tool, sizeof vs.edit_tool, "lower"); clickHex(vs.cur); snprintf(vs.edit_tool, sizeof vs.edit_tool, "%s", t); }
		else endMyTurn();
	}
}

/* ------------------------------------------------------------ the frame */
void ui_init(void) {
	memset(&vs, 0, sizeof vs);
	layout();
	vs.detail = -1; vs.cur = HK(0, 0); vs.drawerOpen = true; vs.drawer = 1;
	vs.off.n = 2; vs.off.b = 500; vs.off.r = 0; vs.off.map = 0;
	vs.off.seats[0] = LV_NONE; for (int i = 1; i < 6; i++) vs.off.seats[i] = LV_NORMAL;
	snprintf(vs.edit_tool, sizeof vs.edit_tool, "raise");
	AppSettings s = settings_get(); snprintf(vs.bot_speed, sizeof vs.bot_speed, "%s", s.bot_speed); game_set_bot_speed(s.bot_speed);
	vs.yawT = -18; vs.pitchT = 48;
	input_game_block(false);
#ifndef GEKKO
	if (getenv("HB_MAP")) vs.off.map = atoi(getenv("HB_MAP"));
	if (getenv("HB_SIZE")) { int k = atoi(getenv("HB_SIZE")); vs.off.r = k >= 1 && k <= 4 ? hb_board_r[k - 1] : 0; }   /* 1 Standard .. 4 Epic */
	/* (PC test builds) online tests without the keyboard: HB_AUTOJOIN=CODE finds and joins a room;
	 * HB_AUTOHOST=1 hosts here and creates a 2-player game */
	{
		const char *j = getenv("HB_AUTOJOIN"), *h = getenv("HB_AUTOHOST");
		if (j) { GameAction a = { .type = GA_NET_FIND }; snprintf(a.text, sizeof a.text, "%s", j); post(&a); vs.screen = SCR_ONLINE; }
		if (h) { GameAction a = { .type = GA_NET_HOST }; post(&a); GameAction c = { .type = GA_NET_CREATE, .n = 2, .budget = 300, .R = 0 }; post(&c); vs.screen = SCR_GAME; }
	}
#endif
}
void ui_video_changed(void) { layout(); board_cam_reset(); vs.scroll = 0; vs.drawer = vs.drawerOpen ? 1 : 0; }
bool ui_quit(void) { return vs.quit; }
/* where the hints pill goes: under the board, beside the panel when it shows */
void ui_hint_area(float *x0, float *x1) {
	*x0 = L.LX; *x1 = boardRight();
}
bool ui_pointer_shown(void) { return vs.pointer; }
bool ui_pointer_hover(void) { return vs.hover; }
static void ime_done(void) {
	char t[64]; int r = osk_poll(t, sizeof t);
	if (!r) return;
	int what = vs.ime; vs.ime = IME_NONE;
	if (r < 0) return;
	char *p = t; while (*p == ' ') p++; size_t l = strlen(p); while (l && p[l - 1] == ' ') p[--l] = 0;
	if (what == IME_NAME) game_set_name(p);
	else if (what == IME_SEARCH) snprintf(vs.q, sizeof vs.q, "%s", p);
	else if (what == IME_ADDR && p[0]) { GameAction a = { .type = GA_NET_CONNECT }; snprintf(a.text, sizeof a.text, "%s", p); post(&a); }
	else if (what == IME_JOINCODE && p[0]) { GameAction a = { .type = GA_NET_FIND }; snprintf(a.text, sizeof a.text, "%s", p); post(&a); }
	else if (what == IME_CODE && p[0]) { GameAction a = { .type = GA_NET_JOIN }; snprintf(a.text, sizeof a.text, "%s", p); post(&a); goScreen(SCR_GAME); }
}
void ui_update(float now) {
	NOW = now;
	static double seen_throw = -1; static bool seen_ok, board_pending;
	if (game_view_refresh()) {
		S = game_view();
		/* a new throw: the dice fly first (the board catches up when they land, as on the PC) */
		if (S) {
			double tid = S->has_lastThrow && S->lastThrow.present ? S->lastThrow.id : -1;
			if (seen_ok && tid >= 0 && tid != seen_throw) {
				const Throw *t = &S->lastThrow; Color c = seatc(t->seat20);
				dice3d_play(t->faces.f, t->faces.n, t->init ? t->n20 : 0, (GXColor){ c.r, c.g, c.b, 255 }, now);
			}
			seen_throw = tid; seen_ok = true;
		} else seen_ok = false;
		audio_watch(S, game_ctl);
		board_pending = true;
	}
	S = game_view();
#ifndef GEKKO
	/* (PC test builds) HB_DICETEST=1: throw dice when a battle starts, HB_DICETEST=20 a d20 */
	{ static bool thrown; const char *dt = getenv("HB_DICETEST"); if (dt && !thrown && S && S->phase == PH_BATTLE) { thrown = true; int8_t f[6] = {0, 1, 2, 0, 0, 1}; dice3d_play(f, 6, atoi(dt) == 20 ? 17 : 0, (GXColor){ 224, 83, 61, 255 }, now); } }
#endif
	if (board_pending && S && !(dice3d_busy() && S->phase == PH_BATTLE)) { board_sync(S); board_pending = false; }
	{
		AppSettings st = settings_get();
		audio_set_volume(st.music / 10.f, st.sfx / 10.f);
		board_set_detail(!strcmp(st.detail, "low") || (!strcmp(st.detail, "auto") && S && S->R >= 14));
	}
	if (vs.ime) ime_done();
	if (vs.settings && !settings_is_open()) {
		vs.settings = false; vs.prevButtons = 0xffff;
		AppSettings s = settings_get(); snprintf(vs.bot_speed, sizeof vs.bot_speed, "%s", s.bot_speed); game_set_bot_speed(s.bot_speed);
		layout();
	}
	/* the panel's items from last frame are what the controls act on */
	handle_input();
	/* the phase changed: the focus goes where the action is */
	char key[64];
	if (S) snprintf(key, sizeof key, "%d.%d.%d.%d", S->phase, S->turn.present ? S->turn.stage : -1, S->turn.present ? S->turn.seat : -1, S->has_pend && S->pend.present);
	else snprintf(key, sizeof key, "none");
	if (strcmp(key, vs.phaseKey)) {
		bool wasNone = !strcmp(vs.phaseKey, "none") || !vs.phaseKey[0];
		snprintf(vs.phaseKey, sizeof vs.phaseKey, "%s", key);
		if (S) {
			if (vs.screen == SCR_MENU || vs.screen == SCR_NEWGAME || vs.screen == SCR_ONLINE) vs.screen = SCR_GAME;
			vs.focusKey[0] = 0; vs.scroll = 0;
			bool myDeploy = false; if (S->phase == PH_DEPLOY) { int seats[HB_MAXP], n = deploySeats(S, seats); for (int i = 0; i < n; i++) if (ctl(seats[i]) && !isBot(S, seats[i]) && !S->deploy_ready[seats[i]]) myDeploy = true; }
			bool boardPhase = (S->phase == PH_MAP && game_is_host()) || myDeploy || (S->phase == PH_BATTLE && S->turn.stage == ST_PLAY && ctl(S->turn.seat) && !isBot(S, S->turn.seat) && !(S->has_pend && S->pend.present));
			if (S->phase == PH_BATTLE && S->turn.stage == ST_ORDERS) boardPhase = false;
			setFocus(boardPhase ? F_BOARD : F_PANEL);
			if (wasNone) centerCursor();
			vs.sel[0] = 0;
			if (S->phase == PH_BATTLE && S->turn.stage == ST_PLAY && ctl(S->turn.seat) && S->turn.card >= 0)
				for (int i = 0; i < S->nunits; i++) { const Unit *u = &S->units[i]; if (u->card == S->turn.card && u->o == S->turn.seat && u->hp > 0 && u->k != HNONE) { vs.cur = u->k; snprintf(vs.sel, sizeof vs.sel, "%s", u->id); board_focus(u->k); break; } }
		} else { if (vs.screen == SCR_GAME) vs.screen = SCR_MENU; setFocus(F_PANEL); }
		vs.freeScroll = false;
	}
	/* in a game on this GameCube the bots wait while the START menu, Settings, the keyboard,
	 * the rules or the characters are open (the Pause button still stops them for good) */
	game_set_hold(S && game_local() && (vs.menuOpen || vs.settings || vs.ime || settings_is_open() || vs.screen != SCR_GAME));
	if (panelOpenScreen() && !L.dock && !vs.drawerOpen) vs.drawerOpen = true;
	float target = L.dock ? 1 : (vs.drawerOpen ? 1 : 0);
	if (vs.drawer != target) { vs.drawer += (target - vs.drawer) * .35f; if (fabsf(target - vs.drawer) < .01f) vs.drawer = target; }
	/* the camera eases to where L, R and the C-Stick asked. It turns, tilts and zooms about the
	 * hex being looked at (the cursor's, or the one under the pointer) when that is on the
	 * picture, so a figure Z jumped to stays put instead of swinging away round the board's
	 * centre; the pan makes up the difference */
	BoardCam *c = board_cam();
	static float last_yaw = 1e9f, last_pitch, last_zoom;
	HKey pv = HNONE; float psx = 0, psy = 0;
	if (S && vs.screen == SCR_GAME && (vs.focus == F_BOARD || vs.pointerOnBoard) && vs.cur != HNONE && board_project(vs.cur, 0, &psx, &psy) &&
	    psx > L.LX && psx < boardRight() && psy > L.CT && psy < L.CH) pv = vs.cur;
	c->yaw += (vs.yawT - c->yaw) * .25f; c->pitch += (vs.pitchT - c->pitch) * .25f;
	bool moved = last_yaw < 1e8f && (fabsf(c->yaw - last_yaw) > 1e-4f || fabsf(c->pitch - last_pitch) > 1e-4f || fabsf(c->zoom - last_zoom) > 1e-5f);
	if (moved && pv != HNONE) {
		board_cam_update();
		float nx, ny; if (board_project(pv, 0, &nx, &ny)) { c->panx -= nx - psx; c->pany -= ny - psy; }
	}
	if (moved) zoom_recentre();
	last_yaw = c->yaw; last_pitch = c->pitch; last_zoom = c->zoom;
	/* the pan never takes the board right off the picture (pushing the pointer against the
	 * edge for long could): at least a quarter of the view stays covered */
	{
		float W = boardRight() - L.LX, Hh = L.CH - L.CT, kx = (.5f * c->zoom + .25f) * W, ky = (.5f * c->zoom + .25f) * Hh;
		c->panx = fmaxf(-kx, fminf(kx, c->panx)); c->pany = fmaxf(-ky, fminf(ky, c->pany));
	}
	/* the panel: lay out, run the chosen control, find the focus and scroll */
	static int anc_screen = -1; static char anc_phase[64];
	char ak[32] = ""; float ay = 0;
	if (anc_screen == vs.screen && !strcmp(anc_phase, vs.phaseKey)) {
		/* (a pointer left resting on the panel for a while isn't aiming at anything) */
		Item *a = vs.pointer ? (overPanel(vs.px, vs.py) && NOW - vs.pointerAt < 2500 ? item_at(vs.px, vs.py) : NULL) : vs.focus == F_PANEL ? focused() : NULL;
		if (a) { snprintf(ak, sizeof ak, "%s", a->key); ay = a->y; }
	}
	anc_screen = vs.screen; snprintf(anc_phase, sizeof anc_phase, "%s", vs.phaseKey);
	build_panel(P_LAYOUT);
	if (act_pending) { build_panel(P_ACT); act_pending = false; build_panel(P_LAYOUT); }
	if (ak[0]) for (int i = 0; i < nitems; i++) if (!strcmp(items[i].key, ak)) { if (fabsf(items[i].y - ay) > .5f) vs.scroll += items[i].y - ay; break; }
	float maxScroll = fmaxf(0, vs.contentH - L.VH);
	Item *f = focused();
	if (!f) { for (int i = 0; i < nitems; i++) if (items[i].pref && !items[i].disabled) { f = &items[i]; break; } if (!f) for (int i = 0; i < nitems; i++) if (!items[i].disabled) { f = &items[i]; break; } if (f) snprintf(vs.focusKey, sizeof vs.focusKey, "%s", f->key); }
	float ns = fminf(fmaxf(vs.scroll, 0), maxScroll);
	if (f && vs.focus == F_PANEL && !vs.dragScroll && !vs.pointer && !vs.freeScroll) {
		float ns0 = ns;
		if (f->y - ns < 8) ns = fmaxf(0, f->y - 40); else if (f->y + f->h - ns > L.VH - 8) ns = fminf(maxScroll, f->y + f->h - L.VH + 40);
		if (ns != ns0 && ns > 0) for (int i = 0; i < nitems; i++) {
			const Item *it = &items[i];
			if (it->y < ns - .5f && it->y + it->h > ns + .5f) {
				float hide = it->y + it->h + 2;
				ns = hide <= maxScroll && f->y + f->h - hide <= L.VH - 8 ? hide : it->y;
				break;
			}
		}
	}
	vs.scroll = ns;
}
static void selection_highlights(Highlight *hl, int *n, int cap) {
	if (!S) return;
	/* start zones, as the PC shows them: every army's, the one being placed stronger */
	if (S->phase == PH_LOBBY || S->phase == PH_MAP || S->phase == PH_DRAFT || S->phase == PH_DEPLOY) {
		int seats[HB_MAXP], ns = S->phase == PH_DEPLOY ? deploySeats(S, seats) : 0;
		for (int i = 0; i < S->zones.n && *n < cap; i++) {
			int z = S->zones.seat[i]; bool strong = false;
			for (int j = 0; j < ns; j++) if (seats[j] == z && ctl(z) && !isBot(S, z) && !S->deploy_ready[z]) strong = true;
			hl[*n] = (Highlight){ S->zones.key[i], HL_ZONE, (u8)z, strong }; (*n)++;
		}
	}
	if (S->phase == PH_BATTLE) {
		int si = unit_idx(vs.sel);
		if (si >= 0 && S->units[si].hp > 0 && S->units[si].k != HNONE && ctl(S->units[si].o)) {
			const Turn *t = &S->turn;
			if (!t->attacking && !t->moved[si] && t->seat == S->units[si].o) {
				static MoveOpts mo; moveOpts(S, si, &mo);
				for (int i = 0; i < mo.ndest && *n < cap; i++) { hl[*n].k = mo.node[mo.dest[i]].k; hl[*n].kind = HL_MOVE; (*n)++; }
			}
			if (t->seat == S->units[si].o) { static Targets tg; targetsFor(S, si, &tg); for (int i = 0; i < tg.n && *n < cap; i++) { hl[*n].k = tg.k[i]; hl[*n].kind = tg.what[i] == 2 ? HL_MEND : HL_ATTACK; (*n)++; } }
			if (*n < cap) { hl[*n].k = S->units[si].k; hl[*n].kind = HL_SELECT; (*n)++; }
		}
	}
	if ((vs.focus == F_BOARD || vs.pointerOnBoard) && vs.cur != HNONE && *n < cap) { hl[*n].k = vs.cur; hl[*n].kind = HL_CURSOR; (*n)++; }
}
void ui_draw(float now) {
	NOW = now;
	if (S && vs.screen != SCR_MENU) {
		static Highlight hl[1200]; int nhl = 0;
		selection_highlights(hl, &nhl, 1200);
		/* the board fills the picture; it fits and centres in what the interface leaves free */
		float br = boardRight();
		board_set_insets(L.LX, L.CT + 30, L.SW - br, L.SH - L.CH);
		board_draw(0, 0, L.SW, L.SH, hl, nhl, now);
		dice3d_draw(0, 0, br + GAP, L.SH, now);
		board_overlay_2d(now);
	} else if (!S || vs.screen != SCR_GAME) {
		/* the title screens: the box's red honeycomb band with an ember glow, a gold swoosh,
		 * black stone below */
		float bh = L.SH * .56f;
		gfx_rect(0, 0, L.SW, L.SH, rgba(13, 11, 10, 255));
		gfx_rect_v(0, 0, L.SW, bh * .55f, rgba(40, 10, 8, 255), rgba(150, 30, 20, 255));
		gfx_rect_v(0, bh * .55f, L.SW, bh * .45f, rgba(150, 30, 20, 255), rgba(70, 12, 10, 255));
		gfx_circle(L.BW * .5f + L.LX * .5f, bh * .62f, bh * .55f, rgba(255, 110, 30, 46));
		gfx_circle(L.BW * .5f + L.LX * .5f, bh * .62f, bh * .32f, rgba(255, 140, 40, 40));
		gfx_honeycomb(0, 0, L.SW, bh, 24, rgba(42, 6, 5, 170));
		/* the swoosh: a gold line across, a little higher on the right */
		for (int i = 0; i < 48; i++) {
			float x0 = L.SW * i / 48.f, x1 = L.SW * (i + 1) / 48.f;
			float y0 = bh - 10 * sinf(3.14159f * i / 48.f) - 14 * i / 48.f, y1 = bh - 10 * sinf(3.14159f * (i + 1) / 48.f) - 14 * (i + 1) / 48.f;
			gfx_tri(x0, y0, x1, y1, x1, L.SH, rgba(13, 11, 10, 255)); gfx_tri(x0, y0, x1, L.SH, x0, L.SH, rgba(13, 11, 10, 255));
			gfx_line(x0, y0, x1, y1, 3, rgba(231, 176, 74, 255));
			gfx_line(x0, y0 + 5, x1, y1 + 5, 2, rgba(107, 74, 20, 255));
		}
	}
	draw_hud();
	/* the panel: a floating card */
	float px = panelX(), py = L.PY, pw = L.PW, ph = L.PH;
	if (L.dock || vs.drawer > .01f) {
		gfx_panel(px, py, pw, ph);   /* black stone with a gold rim */
		gfx_scissor(px + 2, py + 6, pw - 4, ph - 12);   /* inside the rim: nothing touches the border */
		build_panel(P_DRAW);
		/* content hidden above or below fades out instead of stopping on a hard line */
		if (vs.scroll > 1) { gfx_rect(px + 2, py + 6, pw - 12, 6, rgba(29, 25, 22, 252)); gfx_rect_v(px + 2, py + 12, pw - 12, 18, rgba(29, 25, 22, 252), rgba(29, 25, 22, 0)); }
		if (vs.scroll < vs.contentH - L.VH - 1) gfx_rect_v(px + 2, py + ph - 24, pw - 12, 18, rgba(16, 13, 11, 0), rgba(16, 13, 11, 250));
		if (vs.contentH > L.VH) { float h = fmaxf(24, ph * L.VH / vs.contentH), y = py + vs.scroll / (vs.contentH - L.VH) * (ph - h); gfx_rrect_v(px + pw - 8, y + 6, 4, h - 12, 2, rgba(184, 129, 42, 170), rgba(184, 129, 42, 170)); }
		gfx_scissor_off();
	}
	if (vs.menuOpen) draw_menu();
	else if (vs.detail >= 0) draw_detail(vs.detail);
	else if (vs.focus == F_PANEL && !vs.pointerOnBoard) {
		Item *f = focused();
		if (f && f->card >= 0 && (vs.screen == SCR_ROSTER || (S && S->phase == PH_DRAFT))) draw_detail(f->card);
	}
	draw_toast();
}
int ui_hints(char h[][48]) {
	int n = 0;
#define H(s) snprintf(h[n++], 48, "%s", s)
	if (vs.ime || vs.settings) return 0;
	if (vs.menuOpen) { H("S:Point"); H("A:Choose"); H("B:Close"); return n; }
	if (vs.detail >= 0) { H("B:Close"); return n; }
	if (vs.focus == F_PANEL) {
		Item *it = focused();
		H("S:Point"); H(it && it->sel ? "A:Change" : "A:Choose");
		if (S && !panelOpenScreen()) H(L.dock ? "Y:Board" : "Y:Close panel");
		else if (vs.screen != SCR_MENU) H("B:Back");
		H("ST:Menu"); return n;
	}
	if (!S) { H("S:Point"); H("A:Choose"); H("ST:Menu"); return n; }
	const char *p = L.dock ? "Y:Panel" : (vs.drawerOpen ? "Y:Close panel" : "Y:Open panel");
	if (S->phase == PH_MAP && game_is_host()) { H("A:Build"); H("X:Lower"); H("L/R:Zoom"); H(p); H("ST:Menu"); return n; }
	if (S->phase == PH_DEPLOY) { H("A:Place / pick up"); H("L/R:Zoom"); H("C:Turn"); H(p); H("ST:Menu"); return n; }
	if (S->phase == PH_BATTLE && S->turn.stage == ST_PLAY && ctl(S->turn.seat)) { H("A:Select / move / attack"); H("B:Cancel"); H("X:End turn"); H("Z:Next figure"); H(p); H("ST:Menu"); return n; }
	H("S:Point"); H("Z:Next figure"); H("L/R:Zoom"); H("C:Turn / tilt"); H(p);
	return n;
#undef H
}
