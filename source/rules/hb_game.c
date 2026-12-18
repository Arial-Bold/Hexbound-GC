/* Player and bot actions as commits, translated from the PC game's menus, input and
 * botTurn/botAct. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hb_game.h"

void (*hb_on_commit)(HbState *s);
static void done(HbState *s) { commit_end(s); hb_R = s->R ? s->R : 9; if (hb_on_commit) hb_on_commit(s); }

/* createGame(n, budget, true, cfg, size) and the Start button's commit */
void hb_create_local(HbState *s, int n, int budget, const int8_t *lv, int R, const char *humanName, int manual, int fixedOrder, int prebuilt) {
	newState(s, "LOCAL", hb.myId, n, budget, R);
	hb.local = 1;
	s->has_bots = 1;
	int names[8] = {0, 1, 2, 3, 4, 5, 6, 7};
	extern double hb_rand_cmp_pub(const void *, const void *, void *);
	js_sort(names, 8, sizeof(int), hb_rand_cmp_pub, NULL);
	int hn = 0, nb = 0;
	for (int i = 0; i < n; i++) {
		Seat *st = &s->seats[i]; st->present = 1; snprintf(st->id, sizeof st->id, "%s", hb.myId);
		if (lv[i] != LV_NONE) { s->bots[i] = lv[i]; nb++; snprintf(st->name, sizeof st->name, "%s (%s)", hb_bot_names[names[i]], hb_level_name[lv[i]]); continue; }
		hn++;
		if (hn == 1 && humanName && *humanName) snprintf(st->name, sizeof st->name, "%s", humanName);
		else snprintf(st->name, sizeof st->name, "Player %d", i + 1);
	}
	if (nb) {
		char b[HB_LOGLEN]; size_t l = 0; b[0] = 0;
		for (int i = 0; i < HB_MAXP; i++) if (s->bots[i] != LV_NONE) l += (size_t)snprintf(b + l, sizeof b - l, "%s%s", l ? ", " : "", hb_level_name[s->bots[i]]);
		hb_log(s, "Offline game against %s bot%s.", b, nb > 1 ? "s" : "");
	}
	if (hb_on_commit) hb_on_commit(s);
	/* the Start button: commit(s => { manual, turnOrder, map }) */
	s->manual = manual; s->has_manual = 1;
	snprintf(s->turnOrder, sizeof s->turnOrder, "%s", fixedOrder ? "fixed" : "random"); s->has_turnOrder = 1;
	if (prebuilt >= 0) {
		applyPrebuilt(s, prebuilt);
		hb_log(s, "Battlefield: %s.", hb_prebuilt_info[prebuilt].name);
		startDraft(s);
	}
	done(s);
}
void act_genmap(HbState *s, const char *kind) {
	genMap(s, &s->map, kind);
	genStruct(s, kind, &s->map, &s->strc); s->has_struct = 1;
	ht_clear(&s->deco); s->has_deco = 1;
	s->mapName_state = 1;
	autoZones(s, 0);
	done(s);
}
void act_to_draft(HbState *s) {
	int bad = 0;
	for (int i = 0; i < s->n; i++) { int in = 0; for (int z = 0; z < s->zones.n; z++) if (s->zones.seat[z] == i) { in = 1; break; } if (!in) { bad = 1; break; } }
	if (bad) autoZones(s, 0);
	startDraft(s);
	done(s);
}
void act_pick(HbState *s, int cid) { draftPick(s, cid); done(s); }
void act_pass(HbState *s) { draftPass(s); done(s); }
void act_place(HbState *s, const char *uid, HKey k) {
	int ui = unit_by_id(s, uid);
	if (k == HNONE) { if (ui >= 0) s->units[ui].k = HNONE; }
	else if (ui >= 0 && s->units[ui].k == HNONE && unitAt(s, k) < 0 && s->phase == PH_DEPLOY) s->units[ui].k = k;
	done(s);
}
void act_ready(HbState *s, int seat, int on) { setReady(s, seat, on); done(s); }
void act_orders(HbState *s, int seat, const int16_t ord[4]) { submitOrders(s, seat, ord); done(s); }
void act_roll_init(HbState *s, int seat) { rollInit(s, seat); done(s); }
void act_select_card(HbState *s, int cid) { s->turn.card = cid; s->turn.fl |= TF_CARD; done(s); }
void act_move(HbState *s, const char *uid, HKey k) { if (s->has_pend && s->pend.present) return; doMove(s, uid, k); done(s); }
void act_attack(HbState *s, const char *uid, HKey k) { if (s->has_pend && s->pend.present) return; doAttack(s, uid, k); done(s); }
void act_pend_roll(HbState *s) { if (!(s->has_pend && s->pend.present)) return; pendRoll(s); done(s); }
void act_end_turn(HbState *s) {
	int seat = s->turn.seat;
	if (s->turn.card >= 0) hb_log(s, "%s ends the turn of %s.", seatName(s, seat), hb_cards[s->turn.card].n);
	else hb_log(s, "%s passes.", seatName(s, seat));
	endTurn(s);
	done(s);
}
void act_bot_level(HbState *s, int seat, int lvl) {
	s->bots[seat] = (int8_t)lvl; s->has_bots = 1;
	char *nm = s->seats[seat].name; char *p = strrchr(nm, '(');
	if (s->seats[seat].present && p && nm[strlen(nm) - 1] == ')') snprintf(p, sizeof s->seats[seat].name - (size_t)(p - nm), "(%s)", hb_level_name[lvl]);
	hb_log(s, "%s is now %s.", seatName(s, seat), hb_level_name[lvl]);
	done(s);
	if (s->phase == PH_DRAFT) { normDraft(s); done(s); }
}

/* ------------------------------------------------------------ bots */
int bot_actor(const HbState *s) {
	if (!hb.local || !s->has_bots) return -1;
	int all = 1; for (int i = 0; i < s->n; i++) if (!isBot(s, i)) all = 0;
	if (s->phase == PH_LOBBY || s->phase == PH_MAP) return all ? HB_BOT_AUTO : -1;
	if (s->phase == PH_DRAFT) { int x = draftSeat(s); return isBot(s, x) ? x : -1; }
	if (s->phase == PH_DEPLOY) { int seats[HB_MAXP], n = deploySeats(s, seats); for (int i = 0; i < n; i++) if (isBot(s, seats[i]) && !s->deploy_ready[seats[i]]) return seats[i]; return -1; }
	if (s->phase == PH_BATTLE) {
		if (classic(s) && s->turn.stage == ST_ORDERS) { int need[HB_MAXP], n = needOrders(s, need); for (int i = 0; i < n; i++) if (isBot(s, need[i])) return need[i]; return -1; }
		return isBot(s, s->turn.seat) ? s->turn.seat : -1;
	}
	return -1;
}
static const char *const AUTO_KINDS[7] = {"hills", "lava", "islands", "frozen", "swamp", "castle", "flat"};
static int bot_alive(const HbState *s, const BotRun *b) { return s->phase == PH_BATTLE && s->turn.seat == b->seat; }
typedef struct { int i, d; } FD;
static double fd_cmp(const void *a, const void *b, void *x) { (void)x; return ((const FD *)a)->d - ((const FD *)b)->d; }
static int figs_of(const HbState *s, int seat, int cid, char (*out)[HB_IDLEN], int sorted) {
	FD f[HB_MAXUNITS]; int n = 0;
	for (int i = 0; i < s->nunits; i++) {
		const Unit *u = &s->units[i];
		if (!(u->card == cid && u->o == seat && u->hp > 0 && u->k != HNONE)) continue;
		int m = 99;
		for (int j = 0; j < s->nunits; j++) { const Unit *e = &s->units[j]; if (e->hp > 0 && e->k != HNONE && e->o != seat) { int d = hdist(e->k, u->k); if (d < m) m = d; } }
		f[n].i = i; f[n++].d = m;
	}
	if (sorted) js_sort(f, n, sizeof(FD), fd_cmp, NULL);
	if (n > 64) n = 64;
	for (int i = 0; i < n; i++) snprintf(out[i], HB_IDLEN, "%s", s->units[f[i].i].id);
	return n;
}
enum { BS_START, BS_MOVES, BS_ATTACKS, BS_END, BS_DONE };
void bot_turn_begin(HbState *s, BotRun *b, int seat) { (void)s; memset(b, 0, sizeof *b); b->active = 1; b->seat = seat; b->lvl = s->bots[seat]; b->stage = BS_START; }
/* returns 1 after a commit, 2 when a pending roll waits on a person, 0 when done */
int bot_turn_step(HbState *s, BotRun *b) {
	for (;;) {
		if (b->stage == BS_DONE) { b->active = 0; return 0; }
		if (s->has_pend && s->pend.present) {
			int r = pendRoller(s);
			if (r >= 0 && !isBot(s, r)) return 2;
			act_pend_roll(s); return 1;
		}
		switch (b->stage) {
		case BS_START: {
			int cid = classic(s) ? s->turn.card : botPickCard(s, b->seat, b->lvl);
			if (cid < 0) {
				hb_log(s, "%s passes.", seatName(s, b->seat)); endTurn(s); done(s);
				b->stage = BS_DONE; return 1;
			}
			b->cid = cid;
			b->nfig = figs_of(s, b->seat, cid, b->fig, 1); b->idx = 0;
			b->stage = BS_MOVES;
			if (!classic(s)) {
				/* the commit comes before figs() in the JavaScript, but it only sets the card */
				s->turn.card = cid; s->turn.fl |= TF_CARD; done(s);
				return 1;
			}
			break;
		}
		case BS_MOVES:
			if (!bot_alive(s, b)) { b->stage = BS_DONE; continue; }
			while (b->idx < b->nfig) {
				int ui = unit_by_id(s, b->fig[b->idx++]);
				if (ui < 0 || s->units[ui].hp <= 0) continue;
				Spot sp; bestSpot(s, ui, b->lvl, &sp);
				if (sp.k != s->units[ui].k) {
					char id[HB_IDLEN]; snprintf(id, sizeof id, "%s", s->units[ui].id);
					act_move(s, id, sp.k); return 1;
				}
				if (!bot_alive(s, b)) break;
			}
			b->stage = BS_ATTACKS; b->guard = 0; b->idx = 0; b->n = 0;
			if (b->lvl != LV_BRUTAL) b->nfig = figs_of(s, b->seat, b->cid, b->fig, 0);
			break;
		case BS_ATTACKS:
			if (b->lvl == LV_BRUTAL) {
				if (!bot_alive(s, b)) { b->stage = BS_DONE; continue; }
				if (b->guard >= 12) { b->stage = BS_END; break; }
				int bu = -1; HKey bk = HNONE; double bsc = 0;
				static Targets tg;
				for (int i = 0; i < s->nunits; i++) {
					const Unit *u = &s->units[i];
					if (!(u->card == b->cid && u->o == b->seat && u->hp > 0 && u->k != HNONE)) continue;
					if (atkLeft(s, i) <= 0) continue;
					targetsFor(s, i, &tg);
					for (int j = 0; j < tg.n; j++) {
						int ti = unitAt(s, tg.k[j]); if (ti < 0) continue;
						const Unit *t = &s->units[ti];
						double sc = tg.what[j] == 2 ? (t->hp < hb_cards[t->card].hp ? .3 + woundValue(t) : 0) : attackScore(s, u, u->k, t, -1, LV_BRUTAL);
						if (sc > 0 && (bu < 0 || sc > bsc)) { bu = i; bk = tg.k[j]; bsc = sc; }
					}
				}
				if (bu < 0) { b->stage = BS_END; break; }
				b->guard++;
				char id[HB_IDLEN]; snprintf(id, sizeof id, "%s", s->units[bu].id);
				act_attack(s, id, bk); return 1;
			}
			while (b->idx < b->nfig) {
				if (b->n >= 2) { b->idx++; b->n = 0; continue; }
				if (!bot_alive(s, b)) { b->stage = BS_DONE; break; }
				int ui = unit_by_id(s, b->fig[b->idx]);
				if (ui < 0 || s->units[ui].hp <= 0 || atkLeft(s, ui) <= 0) { b->idx++; b->n = 0; continue; }
				static Targets tg; targetsFor(s, ui, &tg);
				HKey bestK = HNONE; double bv = 0;
				for (int j = 0; j < tg.n; j++) {
					int ti = unitAt(s, tg.k[j]); if (ti < 0) continue;
					const Unit *t = &s->units[ti];
					double v = tg.what[j] == 2 ? (t->hp < hb_cards[t->card].hp ? .3 + woundValue(t) : 0)
						: b->lvl == LV_BEGINNER ? hb.random() : attackScore(s, &s->units[ui], s->units[ui].k, t, -1, b->lvl) + (b->lvl == LV_EASY ? hb.random() * .3 : 0);
					if (v > bv) { bv = v; bestK = tg.k[j]; }
				}
				if (bestK == HNONE) { b->idx++; b->n = 0; continue; }
				b->n++;
				char id[HB_IDLEN]; snprintf(id, sizeof id, "%s", s->units[ui].id);
				act_attack(s, id, bestK); return 1;
			}
			if (b->stage == BS_ATTACKS) b->stage = BS_END;
			break;
		case BS_END:
			if (!bot_alive(s, b)) { b->stage = BS_DONE; continue; }
			hb_log(s, "%s ends the turn of %s.", seatName(s, b->seat), hb_cards[b->cid].n);
			endTurn(s); done(s);
			b->stage = BS_DONE; return 1;
		}
	}
}
void bot_act_sync(HbState *s, int a) {
	if (a == HB_BOT_AUTO) {
		const char *lk = AUTO_KINDS[rnd(7)];
		genMap(s, &s->map, lk); genStruct(s, lk, &s->map, &s->strc); s->has_struct = 1;
		autoZones(s, 0);
		hb_log(s, "The bots roll out a random battlefield.");
		startDraft(s); done(s);
		return;
	}
	int lvl = s->bots[a];
	if (s->phase == PH_DRAFT) { int id; botDraftPick(s, a, lvl, &id); if (id >= 0) act_pick(s, id); else act_pass(s); return; }
	if (s->phase == PH_DEPLOY) { botDeploy(s, a); setReady(s, a, 1); done(s); return; }
	if (s->phase == PH_BATTLE && classic(s) && s->turn.stage == ST_ORDERS) {
		int16_t o[4]; int ok; botOrders(s, a, lvl, o, &ok);
		if (ok) act_orders(s, a, o);
		return;
	}
	if (s->phase == PH_BATTLE) {
		BotRun b; bot_turn_begin(s, &b, a);
		for (;;) { int r = bot_turn_step(s, &b); if (r == 0) break; if (r == 2) act_pend_roll(s); }
	}
}
