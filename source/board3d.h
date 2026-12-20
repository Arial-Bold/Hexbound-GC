/* board3d.h - the battlefield in 3D on the graphics chip: the terrain built hex by hex as
 * the PC game builds it (buildTerrain), the felt table, and the sculpted miniatures on
 * their team-coloured bases, with the PC game's scenery, shadows, rippling water and
 * effects. The camera turns, tilts, zooms and pans like the PC's. */
#pragma once
#include <stdbool.h>
#include <gctypes.h>
#include "rules/hb_core.h"

typedef struct { float yaw, pitch, zoom, panx, pany; } BoardCam;

/* what to show on top of the terrain */
enum { HL_NONE, HL_MOVE, HL_ATTACK, HL_MEND, HL_SELECT, HL_CURSOR, HL_ZONE, HL_PATH, HL_HOVER };
typedef struct { HKey k; u8 kind, seat, strong; } Highlight;

void board_init(void);
void board_sync(const HbState *s);          /* with the state lock held: the map and the figures */
void board_draw(float x, float y, float w, float h, const Highlight *hl, int nhl, float now_ms);
HKey board_pick(float px, float py);        /* the hex under a point of the screen, or HNONE */
bool board_project(HKey k, float lift, float *sx, float *sy);   /* where a hex's top shows on screen */
BoardCam *board_cam(void);
void board_cam_reset(void);
void board_cam_update(void);                 /* apply a camera change now (board_project then sees it) */
void board_set_insets(float left, float top, float right, float bottom);   /* screen units the interface covers */
void board_focus(HKey k);                    /* pan so this hex is in view */
bool board_animating(void);                  /* figures still moving */
int  board_tris(void);                       /* triangles in the terrain (the detail setting) */
void board_overlay_2d(float now_ms);         /* after board_draw, in 2D: the wounds rising over figures */
void board_set_detail(bool low);             /* low: thinner scenery, no shadows, no sway */
