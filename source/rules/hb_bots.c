/* Hexbound Legends bots, translated from the PC game's JavaScript (BOTS section). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "hb_core.h"

double woundValue(const Unit *t) { const HbCard *c = &hb_cards[t->card]; return (double)c->p / (c->f * c->hp) / 30; }
static double expW(const HbState *s, const Unit *u, HKey uk, const Unit *t, HKey tk, int moved) {
	int A, D; diceAB(s, u, uk, t, tk, moved, &A, &D);
	double ev = fmax(0, A * .5 - D / 3.0);
	if (ev < .15 && A > 0) ev += .12 * A / (D + 1);
	if (cardHas(u->card, AB_VENOM) && ev > .1) ev += .6;
	return fmin(ev, t->hp + .5);
}
/* binom(n, p): the chance of 0..n successes, cached as in the JavaScript */
static double bin_tab[2][HB_MAXDICE + 2][HB_MAXDICE + 2]; static int8_t bin_ok[2][HB_MAXDICE + 2];
static const double *binom(int n, int which) {
	if (n > HB_MAXDICE) n = HB_MAXDICE;
	if (!bin_ok[which][n]) {
		double p = which ? 1.0 / 3 : .5, d[HB_MAXDICE + 2] = {1}; int len = 1;
		for (int i = 0; i < n; i++) {
			double nd[HB_MAXDICE + 2] = {0};
			for (int k = 0; k < len; k++) { nd[k] += d[k] * (1 - p); nd[k + 1] += d[k] * p; }
			len++; memcpy(d, nd, sizeof(double) * (size_t)len);
		}
		memcpy(bin_tab[which][n], d, sizeof(double) * (size_t)len);
		bin_ok[which][n] = 1;
	}
	return bin_tab[which][n];
}
typedef struct { double ev, kill, blocked; } Odds;
static Odds woundOdds(int A, int D, int blink, int venom, double hp) {
	const double *sk = binom(A, 0), *sh = binom(D, 1);
	Odds o = {0, 0, 0};
	for (int i = 0; i <= A; i++) for (int j = 0; j <= D; j++) {
		double pr = sk[i] * sh[j];
		int w = i - j - blink; if (w < 0) w = 0;
		if (w && venom) w++;
		o.ev += pr * fmin(w, hp);
		if (w >= hp) o.kill += pr;
		if (j + blink > i) o.blocked += pr;
	}
	return o;
}
double attackScore(const HbState *s, const Unit *u, HKey uk, const Unit *t, int moved, int lvl) {
	const HbCard *c = &hb_cards[t->card];
	if (lvl == LV_BRUTAL) {
		int A, D; diceAB(s, u, uk, t, t->k, moved, &A, &D);
		Odds o = woundOdds(A, D, cardHas(t->card, AB_BLINK), cardHas(u->card, AB_VENOM), t->hp);
		double sc = o.ev * woundValue(t) + o.kill * c->p / c->f / 30 * .9 + (t->hp < c->hp ? .06 : 0);
		if (cardHas(t->card, AB_RIPOSTE) && hdist(uk, t->k) == 1) sc -= o.blocked * woundValue(u) * .9;
		return sc;
	}
	double ev = expW(s, u, uk, t, t->k, moved);
	double sc = fmin(ev, t->hp) * woundValue(t);
	if (ev >= t->hp * .85) sc += (double)c->p / c->f / 30 * .6;
	return sc;
}
typedef struct { double d, u; } DU;
static DU cardDU(const HbCard *c) {
	int ci = (int)(c - hb_cards);
	double dmg = fmax(.12, c->at * .5 - .85);
	if (cardHas(ci, AB_TWIN)) dmg *= 1.7;
	if (cardHas(ci, AB_VENOM)) dmg += .35;
	if (cardHas(ci, AB_SWEEP)) dmg *= 1.25;
	if (cardHas(ci, AB_PIERCE)) dmg += .3;
	dmg *= (1 + (c->rg > 1 ? fmin(c->rg, 7) * .09 : 0)) * (1 + (c->mv - 5) * .06) * (cardHas(ci, AB_FLY) ? 1.15 : 1);
	double take = fmax(.22, 1.5 - c->df / 3.0);
	if (cardHas(ci, AB_BLINK)) take = fmax(.15, take - .3);
	double dur = c->hp / take;
	if (cardHas(ci, AB_REGEN)) dur *= 1.3;
	if (cardHas(ci, AB_MEND)) dur *= 1.15;
	if (cardHas(ci, AB_DRAIN)) dur *= 1.15;
	static const int skip[] = {AB_TWIN, AB_VENOM, AB_SWEEP, AB_PIERCE, AB_FLY, AB_BLINK, AB_REGEN, AB_MEND, AB_DRAIN};
	int others = 0;
	for (int i = 0; i < c->nab; i++) { int sk = 0; for (int j = 0; j < 9; j++) if (c->ab[i] == skip[j]) sk = 1; if (!sk) others++; }
	double extra = 1 + .04 * others;
	DU r = { c->f * dmg * extra, c->f * dur };
	return r;
}
typedef struct { int16_t c; double m; } CM;
static double cm_cmp(const void *a, const void *b, void *x) { (void)x; return ((const CM *)b)->m - ((const CM *)a)->m; }
void botDraftPick(HbState *s, int seat, int lvl, int *out) {
	int left = budgetFor(s, seat) - pts(s, seat);
	CM pool[HB_NCARDS]; int np = 0;
	for (int c = 0; c < HB_NCARDS; c++) {
		int tk = 0; for (int i = 0; i < s->narmy[seat]; i++) if (s->army[seat][i] == c) tk = 1;
		if (!tk && hb_cards[c].p <= left) { pool[np].c = (int16_t)c; pool[np++].m = 0; }
	}
	if (!np) { *out = -1; return; }
	if (lvl == LV_BEGINNER) { *out = pool[rnd(np)].c; return; }
	if (lvl == LV_EASY && hb.random() < .6) { *out = pool[rnd(np)].c; return; }
	double D = 0, U = 0;
	for (int i = 0; i < s->narmy[seat]; i++) { DU x = cardDU(&hb_cards[s->army[seat][i]]); D += x.d; U += x.u; }
	double jit = lvl == LV_NORMAL ? .2 : .1;
	for (int i = 0; i < np; i++) {
		const HbCard *c = &hb_cards[pool[i].c];
		DU x = cardDU(c);
		int riv = 0;
		for (int k = 0; k < HB_MAXP; k++) if (k != seat && s->has_armyseat[k]) for (int j = 0; j < s->narmy[k]; j++) if (s->army[k][j] == pool[i].c) riv = 1;
		pool[i].m = ((D + x.d) * (U + x.u) - D * U) / c->p * (1 - jit / 2 + hb.random() * jit) * (riv ? .8 : 1);
	}
	js_sort(pool, np, sizeof(CM), cm_cmp, NULL);
	*out = (lvl == LV_HARD || lvl == LV_BRUTAL) ? pool[0].c : pool[rnd(np < 3 ? np : 3)].c;
}
typedef struct { HKey k; double sc; } KS;
static double ks_desc(const void *a, const void *b, void *x) { (void)x; return ((const KS *)b)->sc - ((const KS *)a)->sc; }
typedef struct { int i; int rg; } UR;
static double ur_cmp(const void *a, const void *b, void *x) { (void)x; return ((const UR *)a)->rg - ((const UR *)b)->rg; }
void botDeploy(HbState *s, int seat) {
	static KS zone[HB_MAXHEX]; int nz = 0;
	for (int i = 0; i < s->zones.n; i++) { HKey k = s->zones.key[i]; if (s->zones.seat[i] == seat && unitAt(s, k) < 0 && !hasTree(s, k) && topT(s, k) != 'l') zone[nz++].k = k; }
	double fx = 0, fy = 0; int nf = 0;
	for (int i = 0; i < s->zones.n; i++) if (s->zones.seat[i] != seat) { fx += HQ(s->zones.key[i]); fy += HR(s->zones.key[i]); nf++; }
	if (nf) { fx /= nf; fy /= nf; }
	UR units[HB_MAXUNITS]; int nu = 0;
	for (int i = 0; i < s->nunits; i++) if (s->units[i].o == seat && s->units[i].k == HNONE) { units[nu].i = i; units[nu++].rg = hb_cards[s->units[i].card].rg; }
	js_sort(units, nu, sizeof(UR), ur_cmp, NULL);
	for (int x = 0; x < nu; x++) {
		if (!nz) break;
		const HbCard *c = &hb_cards[s->units[units[x].i].card];
		for (int i = 0; i < nz; i++) {
			HKey k = zone[i].k; int q = HQ(k), r = HR(k);
			double d = (fabs(q - fx) + fabs(r - fy) + fabs(q + r - fx - fy)) / 2;   /* dist(P(k), fa) with a fractional fa */
			int tt = topT(s, k);
			zone[i].sc = (c->rg > 2 ? d * .4 + ground(s, k) * .6 : -d + ground(s, k) * .3) + (tt == 'c' ? .8 : 0) + (tt == 'x' ? .6 : 0) - (tt == 'w' ? 2 : 0);
		}
		js_sort(zone, nz, sizeof(KS), ks_desc, NULL);
		s->units[units[x].i].k = zone[0].k;
		memmove(zone, zone + 1, sizeof(KS) * (size_t)(nz - 1)); nz--;
	}
}
static double evalSpot(const HbState *s, int ui, HKey dk, int lvl) {
	const Unit *u0 = &s->units[ui];
	const HbCard *c = &hb_cards[u0->card];
	Unit hu = *u0; hu.k = dk;
	int moved = dk != u0->k;
	double best = 0, second = 0;
	int nfoes = 0;
	for (int i = 0; i < s->nunits; i++) {
		const Unit *e = &s->units[i];
		if (!(e->hp > 0 && e->k != HNONE && e->o != u0->o)) continue;
		nfoes++;
		if (!canHit(s, &hu, e)) continue;
		double a = attackScore(s, &hu, dk, e, moved, lvl);
		if (a > best) { second = best; best = a; } else if (a > second) second = a;
	}
	double sc = best + (cardHas(u0->card, AB_TWIN) ? second * .8 : 0);
	{
		const char *st = structAt(s, dk);
		if (st && !strcmp(st, "ruins")) sc += .12;
		else if (st && !strcmp(st, "shrine") && u0->hp < c->hp) sc += .25;
		else if (st && !strcmp(st, "tower") && c->rg > 1) sc += .08;
	}
	if (cardHas(u0->card, AB_SWEEP)) {
		int n = 0;
		for (int i = 0; i < s->nunits; i++) { const Unit *e = &s->units[i]; if (e->hp > 0 && e->k != HNONE && e->o != u0->o && hdist(e->k, dk) == 1) n++; }
		sc += n * .15;
	}
	if (cardHas(u0->card, AB_MEND)) {
		int hurt = 0;
		for (int i = 0; i < s->nunits; i++) { const Unit *o = &s->units[i]; if (o->o == u0->o && i != ui && strcmp(o->id, u0->id) && o->hp > 0 && o->k != HNONE && o->hp < hb_cards[o->card].hp && hdist(o->k, dk) == 1) hurt = 1; }
		if (hurt) sc = fmax(sc, .25);
	}
	if (!nfoes) return sc;
	int nd = 1000000000;
	for (int i = 0; i < s->nunits; i++) { const Unit *e = &s->units[i]; if (e->hp > 0 && e->k != HNONE && e->o != u0->o) { int d = hdist(e->k, dk); if (d < nd) nd = d; } }
	if (best == 0) sc -= c->rg > 2 ? .14 * (nd - c->rg > 0 ? nd - c->rg : 0) + .03 * abs(nd - c->rg) : .16 * nd;
	else if (c->rg > 2 && nd == 1) sc -= .15;
	int tt = topT(s, dk);
	sc += .035 * ground(s, dk) + (tt == 'x' ? .2 : 0) + (tt == 'c' ? .18 : 0) - (tt == 'i' ? .12 : 0) - (tt == 'w' && !cardHas(u0->card, AB_SWIM) ? .12 : 0) - (tt == 'l' && !cardHas(u0->card, AB_LAVA) ? 1.5 : 0);
	double wThreat = lvl == LV_BRUTAL ? .28 : lvl == LV_HARD ? .2 : lvl == LV_NORMAL ? .14 : lvl == LV_EASY ? .05 : 0;
	double threat = 0;
	for (int i = 0; i < s->nunits; i++) {
		const Unit *e = &s->units[i];
		if (!(e->hp > 0 && e->k != HNONE && e->o != u0->o)) continue;
		const HbCard *ec = &hb_cards[e->card];
		if (hdist(e->k, dk) <= ec->mv + (ec->rg > 1 ? ec->rg : 1)) threat += fmin(expW(s, e, e->k, &hu, dk, 0), u0->hp) * woundValue(u0);
	}
	sc -= wThreat * fmin(threat, 1.5);
	if (moved && !cardHas(u0->card, AB_PHASE) && !cardHas(u0->card, AB_STEADY)) {
		int leave = 0;
		for (int i = 0; i < s->nunits; i++) { const Unit *e = &s->units[i]; if (e->hp > 0 && e->k != HNONE && e->o != u0->o && hdist(e->k, u0->k) == 1 && hdist(e->k, dk) > 1) leave++; }
		sc -= leave * .5 * woundValue(u0) * (1 / fmax(1, u0->hp)) * 3;
	}
	return sc;
}
int bestSpot(const HbState *s, int ui, int lvl, Spot *out) {
	static MoveOpts mo;
	static KS sc[HB_MAXHEX + 1]; int n = 0;
	const Unit *u = &s->units[ui];
	sc[n++].k = u->k;
	if (!s->turn.attacking && !s->turn.moved[ui]) {
		moveOpts(s, ui, &mo);
		for (int i = 0; i < mo.ndest; i++) sc[n++].k = mo.node[mo.dest[i]].k;
	}
	for (int i = 0; i < n; i++) sc[i].sc = evalSpot(s, ui, sc[i].k, lvl) + (sc[i].k == u->k ? .01 : 0);
	js_sort(sc, n, sizeof(KS), ks_desc, NULL);
	int pick = 0;
	if (lvl == LV_BEGINNER) pick = hb.random() < .5 ? rnd(n) : rnd(n < 8 ? n : 8);
	else if (lvl == LV_EASY) pick = rnd(n < 4 ? n : 4);
	else if (lvl == LV_NORMAL && n > 1 && hb.random() < .35) pick = 1 + rnd(n - 1 < 2 ? n - 1 : 2);
	out->k = sc[pick].k; out->sc = sc[pick].sc;
	return 1;
}
static double material(const HbState *s, int seat) {
	double v = 0;
	for (int i = 0; i < s->nunits; i++) {
		const Unit *u = &s->units[i];
		if (u->hp <= 0 || u->k == HNONE) continue;
		const HbCard *c = &hb_cards[u->card];
		double val = (double)c->p / c->f * (.35 + .65 * u->hp / c->hp);
		v += u->o == seat ? val : -val;
	}
	return v;
}
static double danger(const HbState *s, int seat) {
	double d = 0;
	for (int i = 0; i < s->nunits; i++) {
		const Unit *u = &s->units[i];
		if (u->hp <= 0 || u->k == HNONE || u->o != seat) continue;
		double worst = 0, sum = 0;
		for (int j = 0; j < s->nunits; j++) {
			const Unit *e = &s->units[j];
			if (!(e->hp > 0 && e->k != HNONE && e->o != seat)) continue;
			const HbCard *ec = &hb_cards[e->card];
			if (hdist(e->k, u->k) > ec->mv + (ec->rg > 1 ? ec->rg : 1)) continue;
			int A, D; diceAB(s, e, e->k, u, u->k, 0, &A, &D);
			double ev = woundOdds(A, D, cardHas(u->card, AB_BLINK), cardHas(e->card, AB_VENOM), u->hp).ev;
			worst = fmax(worst, ev); sum += ev;
		}
		const HbCard *c = &hb_cards[u->card];
		d += fmin(u->hp, worst + .35 * (sum - worst)) * c->p / c->f / c->hp;
	}
	return d;
}
static int near_foe(const HbState *s, int seat, const Unit *u) {
	int m = 99;
	for (int i = 0; i < s->nunits; i++) { const Unit *e = &s->units[i]; if (e->hp > 0 && e->k != HNONE && e->o != seat) { int d = hdist(e->k, u->k); if (d < m) m = d; } }
	return m;
}
typedef struct { int i; int d; } ID;
static double id_cmp(const void *a, const void *b, void *x) { (void)x; return ((const ID *)a)->d - ((const ID *)b)->d; }
static double simulateCard(const HbState *s0, int seat, int cid) {
	static HbState sim; hb_state_copy(&sim, s0);
	HbState *s = &sim;
	s->turn.card = cid; s->turn.fl |= TF_CARD | TF_MOVED | TF_ATK | TF_ATTACKING;
	memset(s->turn.moved, 0, sizeof s->turn.moved); memset(s->turn.atk, 0, sizeof s->turn.atk); s->turn.attacking = 0;
	ID figs[HB_MAXUNITS]; int nf = 0;
	for (int i = 0; i < s->nunits; i++) { Unit *u = &s->units[i]; if (u->card == cid && u->o == seat && u->hp > 0 && u->k != HNONE) { figs[nf].i = i; figs[nf++].d = near_foe(s, seat, u); } }
	js_sort(figs, nf, sizeof(ID), id_cmp, NULL);
	for (int x = 0; x < nf; x++) {
		Spot b; bestSpot(s, figs[x].i, LV_BRUTAL, &b);
		if (b.k != s->units[figs[x].i].k) { s->units[figs[x].i].k = b.k; s->turn.moved[figs[x].i] = 1; }
	}
	static Targets tg;
	for (int guard = 0; guard < 12; guard++) {
		int bu = -1, bt = -1; double bsc = 0;
		for (int i = 0; i < s->nunits; i++) {
			Unit *u = &s->units[i];
			if (!(u->card == cid && u->o == seat && u->hp > 0 && u->k != HNONE)) continue;
			if (atkLeft(s, i) <= 0) continue;
			targetsFor(s, i, &tg);
			for (int j = 0; j < tg.n; j++) {
				if (tg.what[j] != 1) continue;
				int ti = unitAt(s, tg.k[j]);
				double sc = attackScore(s, u, u->k, &s->units[ti], s->turn.moved[i] ? 1 : -1, LV_BRUTAL);
				if (bu < 0 || sc > bsc) { bu = i; bt = ti; bsc = sc; }
			}
		}
		if (bu < 0) break;
		Unit *u = &s->units[bu], *t = &s->units[bt];
		int A, D; diceAB(s, u, u->k, t, t->k, -1, &A, &D);
		Odds o = woundOdds(A, D, cardHas(t->card, AB_BLINK), cardHas(u->card, AB_VENOM), t->hp);
		s->turn.attacking = 1; s->turn.atk[bu]++;
		t->hp -= o.ev;
		if (o.kill > .5 || t->hp < .4) t->hp = 0;
	}
	double r = material(s, seat) - material(s0, seat) - (danger(s, seat) - danger(s0, seat)) * .55;
	hb_state_free(s);
	return r;
}
typedef struct { int16_t cid; double v; } CV;
static double cv_cmp(const void *a, const void *b, void *x) { (void)x; return ((const CV *)b)->v - ((const CV *)a)->v; }
static int cards_of_seat(const HbState *s, int seat, int16_t *out) {   /* [...new Set(units o==seat, alive, placed .card)] (bases included) */
	int n = 0;
	for (int i = 0; i < s->nunits; i++) {
		const Unit *u = &s->units[i];
		if (!(u->o == seat && u->hp > 0 && u->k != HNONE)) continue;
		int d = 0; for (int j = 0; j < n; j++) if (out[j] == u->card) d = 1;
		if (!d) out[n++] = u->card;
	}
	return n;
}
static double hard_value(HbState *s, int seat, int cid, int lvl) {
	double v = 0;
	for (int i = 0; i < s->nunits; i++) {
		const Unit *x = &s->units[i];
		if (x->card == cid && x->o == seat && x->hp > 0 && x->k != HNONE) { Spot b; bestSpot(s, i, lvl, &b); v += b.sc; }
	}
	return v;
}
void botOrders(HbState *s, int seat, int lvl, int16_t out[4], int *ok) {
	int16_t cards[HB_MAXUNITS]; int nc = cardsAlive(s, seat, cards);
	*ok = nc > 0;
	if (!nc) return;
#define PICK() cards[rnd(nc)]
	if (lvl == LV_BEGINNER || lvl == LV_EASY) { out[0] = PICK(); out[1] = PICK(); out[2] = PICK(); out[3] = PICK(); return; }
	CV val[HB_MAXUNITS];
	for (int i = 0; i < nc; i++) {
		double v = 0;
		if (lvl == LV_BRUTAL) v = simulateCard(s, seat, cards[i]);
		else v = hard_value(s, seat, cards[i], LV_HARD);
		val[i].cid = cards[i]; val[i].v = v * (lvl == LV_NORMAL ? .7 + hb.random() * .6 : 1);
	}
	js_sort(val, nc, sizeof(CV), cv_cmp, NULL);
	int a = val[0].cid, b = (nc > 1 ? val[1] : val[0]).cid, c = (nc > 2 ? val[2] : nc > 1 ? val[1] : val[0]).cid;
	int strong = nc < 2 || val[0].v > 1.6 * fmax(.01, val[1].v);
	out[0] = (int16_t)a; out[1] = (int16_t)(strong ? a : b); out[2] = (int16_t)(strong ? b : (lvl == LV_NORMAL ? a : c)); out[3] = PICK();
#undef PICK
}
int botPickCard(HbState *s, int seat, int lvl) {
	int16_t cards[HB_MAXUNITS]; int nc = cards_of_seat(s, seat, cards);
	if (lvl == LV_BRUTAL) {
		if (!nc) return -1;
		int best = -1; double bv = -1e9;
		for (int i = 0; i < nc; i++) { double v = simulateCard(s, seat, cards[i]); if (v > bv) { bv = v; best = cards[i]; } }
		return best;
	}
	if (!nc) return -1;
	if (lvl == LV_BEGINNER || (lvl == LV_EASY && hb.random() < .5)) return cards[rnd(nc)];
	CV val[HB_MAXUNITS];
	for (int i = 0; i < nc; i++) { double v = hard_value(s, seat, cards[i], LV_HARD); val[i].cid = cards[i]; val[i].v = v * (lvl == LV_NORMAL ? .7 + hb.random() * .6 : 1); }
	js_sort(val, nc, sizeof(CV), cv_cmp, NULL);
	return val[0].cid;
}
