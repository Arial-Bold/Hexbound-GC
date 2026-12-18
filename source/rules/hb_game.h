/* The actions a player or bot takes, each one a commit (as commit(s=>...) in the
 * JavaScript): the state changes, rev goes up, and the result is what gets shared. */
#ifndef HB_GAME_H
#define HB_GAME_H
#include "hb_core.h"

/* called after every commit with the new state (the UI redraws, the network sends it) */
extern void (*hb_on_commit)(HbState *s);

void hb_create_local(HbState *s, int n, int budget, const int8_t *seatLevel /* LV_NONE = human */, int R, const char *humanName,
                     int manual, int fixedOrder, int prebuilt /* -1 = random map */);
void act_genmap(HbState *s, const char *kind);
void act_to_draft(HbState *s);
void act_pick(HbState *s, int cid);
void act_pass(HbState *s);
void act_place(HbState *s, const char *uid, HKey k);   /* k = HNONE takes the figure back */
void act_ready(HbState *s, int seat, int on);
void act_orders(HbState *s, int seat, const int16_t ord[4]);
void act_roll_init(HbState *s, int seat);
void act_select_card(HbState *s, int cid);
void act_move(HbState *s, const char *uid, HKey k);
void act_attack(HbState *s, const char *uid, HKey k);
void act_pend_roll(HbState *s);
void act_end_turn(HbState *s);
void act_bot_level(HbState *s, int seat, int lvl);

/* bots: who acts next offline, as botActor(): a seat, HB_BOT_AUTO, or -1 */
#define HB_BOT_AUTO 99
int bot_actor(const HbState *s);
/* one bot action, played straight through (the harness and fast bots). A bot turn
 * makes several commits; pending rolls are rolled as they come up. */
void bot_act_sync(HbState *s, int a);

/* a bot turn as steps, so the UI can pace it: call bot_step until it returns 0 */
typedef struct {
	int active, seat, lvl, cid, stage, idx, n, guard;
	int nfig; char fig[64][HB_IDLEN];
} BotRun;
void bot_turn_begin(HbState *s, BotRun *b, int seat);
int bot_turn_step(HbState *s, BotRun *b);   /* one commit; 0 when the turn is over */
#endif
