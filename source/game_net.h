/* game_net.h - online play, on the game thread: the PC app's LAN protocol, so GameCubes
 * sit at the same table as PCs and Macs.
 *
 *  - Hosting: a port of the app's game server (server.js / Shardscape's gc_server.js): a
 *    WebSocket relay on port 47800 that keeps each game's latest state, pushes changes to
 *    everyone watching it, and hands out short leases (so two players can't take one seat).
 *    It answers the app's LAN search on UDP 47801 ("SSQ1 CODE" -> "SSA1 CODE 47800"), so a
 *    PC player can type this GameCube's room code. This console's own player talks to the
 *    relay directly.
 *  - Joining: by room code (found on the network the same way), or by the host's address.
 *  - The game: as the PC game's attach()/commit()/queueWrite(): every commit is written
 *    whole with its rev, and a newer state from anyone replaces ours. Deployment uses the
 *    app's per-army records (games/CODEDseat), which the host folds in at the end. */
#pragma once
#include <stdbool.h>
#include "rules/hb_core.h"

typedef struct {
	int mode;                /* NETM_OFF, NETM_CLIENT, NETM_HOST */
	bool open;               /* connected to the server (or hosting) */
	bool finding;            /* looking for a room code on the network */
	char addr[64];           /* the server we're connected to */
	char ip[20];             /* this GameCube's address (hosting) */
	int players;             /* others connected (hosting) */
	int ngames;
	struct { char code[12]; char phase[12]; int n, taken; double updated; } games[12];
} NetInfo;
enum { NETM_OFF, NETM_CLIENT, NETM_HOST };

/* the game thread (game.c), with its lock held */
void onl_pump(HbState *S, bool *have_game);
void onl_on_commit(HbState *S);                       /* after a commit: write it, when online */
bool onl_host(void);                                  /* start hosting here (and play through it) */
void onl_connect(const char *addr);                   /* "192.168.1.20" or "host:port" */
void onl_find_and_join(const char *code);             /* the room code, on this network */
void onl_join(HbState *S, bool *have, const char *code);
void onl_create(HbState *S, bool *have, int n, int budget, int R, const char *name);
void onl_take_seat(HbState *S, int seat, const char *name);
void onl_leave(void);                                 /* stop following the game (still connected) */
void onl_off(void);
bool onl_dep_online(const HbState *S);
/* deployment online: an army's placements go to its own record */
void onl_dep_edit(HbState *S, int seat, int what, const char *uid, HKey k);   /* what: 0 place, 1 unplace, 2 auto, 3 ready, 4 unready */
void onl_dep_apply(HbState *view);                    /* show everyone's latest placements in the interface's copy */
void onl_info(NetInfo *out);                          /* any thread */
