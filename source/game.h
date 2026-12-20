/* game.h - the game being played: the state (owned by the game thread), the actions a
 * player takes (queued from the interface, so the picture never waits on a thinking
 * bot), the bots at the chosen pace, rolls the bots make for themselves, and saving an
 * offline game as it goes. The interface reads a copy of the state (game_view). */
#pragma once
#include <stdbool.h>
#include "rules/hb_game.h"

enum {
	GA_NONE, GA_NEW_LOCAL, GA_CONTINUE, GA_LEAVE, GA_PICK, GA_PASS, GA_PLACE, GA_UNPLACE, GA_AUTODEPLOY,
	GA_READY, GA_ORDERS, GA_INIT, GA_CARD, GA_MOVE, GA_ATTACK, GA_PEND, GA_END, GA_BOTLEVEL,
	GA_GENMAP, GA_TODRAFT, GA_REMATCH, GA_NEWMAP, GA_EDIT, GA_BOARDSIZE, GA_AUTOZONES, GA_CLEARMAP,
	/* online (game_net.c) */
	GA_NET_HOST, GA_NET_CONNECT, GA_NET_FIND, GA_NET_JOIN, GA_NET_CREATE, GA_NET_SEAT, GA_NET_OFF,
};
typedef struct {
	int type;
	int seat, card, a, b;
	HKey k;
	char uid[HB_IDLEN];
	int16_t ord[4];
	/* a new offline game */
	int n, budget, R, manual, fixed, map;   /* map: prebuilt index, -1 random */
	int8_t lv[HB_MAXP];
	char text[64];                           /* genmap kind, edit tool, an address or room code */
} GameAction;

void game_init(void);
void game_start_thread(void);
void game_stop(void);
void game_post(const GameAction *a);

/* the interface's copy: refreshed once a frame when the state changed (true if it did) */
bool game_view_refresh(void);
const HbState *game_view(void);   /* NULL when no game */
bool game_local(void);
bool game_ctl(int seat);          /* this GameCube plays that seat */
bool game_is_host(void);
bool game_has_save(void);
void game_set_bot_speed(const char *speed);
void game_set_paused(bool p);
void game_set_hold(bool h);       /* (the interface) the bots wait while a menu is open */
bool game_paused(void);
int  game_thinking(void);          /* the bot seat thinking now, or -1 */
void game_set_name(const char *name);
const char *game_name(void);
const char *game_toast(float now_ms); /* the latest message for a moment, or NULL */
void game_toast_set(const char *msg);
void game_view_dirty(void);           /* (game thread) the interface's copy needs refreshing */
