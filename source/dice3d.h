/* dice3d.h - the dice thrown onto the board in 3D, as the PC game shows every roll:
 * skull/shield dice, or a d20 in the seat's colour for initiative. While they're in the
 * air the board waits (board updates are held back), then they're held a moment and fade. */
#pragma once
#include <gccore.h>
#include <stdbool.h>

void dice3d_init(void);
/* faces: 0 skull, 1 shield, 2 blank; or n20 > 0 for one d20 showing n20 */
void dice3d_play(const int8_t *faces, int nfaces, int n20, GXColor seat_color, float now_ms);
void dice3d_draw(float x, float y, float w, float h, float now_ms);
bool dice3d_busy(void);
