/* ui.h - Hexbound's screens on the GameCube, in the System look of the other apps (a port
 * of Shardscape's GameCube interface): the command panel (docked beside the board on 16:9,
 * a drawer on 4:3), the board's HUD, card details, the START menu, and the controls. */
#pragma once
#include <stdbool.h>

void ui_init(void);
void ui_update(float now_ms);   /* once a frame, before drawing: the controls */
void ui_draw(float now_ms);
bool ui_quit(void);              /* Exit to Launcher was chosen */
bool ui_pointer_shown(void);
void ui_hint_area(float *x0, float *x1);   /* the span the hints pill centres in */
bool ui_pointer_hover(void);
int  ui_hints(char out[][48]);   /* the button hints for the bar at the bottom */
void ui_video_changed(void);     /* the screen shape changed */
