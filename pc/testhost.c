/* testhost.c - (PC test builds) runs Hexbound's GameCube program on a PC: the same C,
 * drawn by gxemu.c, with the controllers worked by a script. Snapshots are PNG-ready PPMs.
 *   testhost <script>      (commands, one per line)
 *     wait N | point X Y | press A|B|X|Y|Z|L|R|START|UP|DOWN|LEFT|RIGHT | hold BTN N
 *     snap NAME | until PHASE [max frames] | quit
 * Set HB_WIDE=1 for 16:9. */
#include <gccore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pcemu.h"
#include "game.h"
#include "settings.h"
#include "board3d.h"
void input_warp(float x, float y);
int app_main(int argc, char **argv);
static FILE *script; static int wait_n, held_n; static u16 held_btn; static long frame;
static int until_phase = -1, until_max;
static int btn(const char *s) {
	static const struct { const char *n; int b; } T[] = {{"A", PAD_BUTTON_A}, {"B", PAD_BUTTON_B}, {"X", PAD_BUTTON_X}, {"Y", PAD_BUTTON_Y}, {"Z", PAD_TRIGGER_Z},
		{"L", PAD_TRIGGER_L}, {"R", PAD_TRIGGER_R}, {"START", PAD_BUTTON_START}, {"UP", PAD_BUTTON_UP}, {"DOWN", PAD_BUTTON_DOWN}, {"LEFT", PAD_BUTTON_LEFT}, {"RIGHT", PAD_BUTTON_RIGHT}};
	for (unsigned i = 0; i < sizeof T / sizeof T[0]; i++) if (!strcmp(T[i].n, s)) return T[i].b;
	return 0;
}
static int phase_of(const char *s) { static const char *n[] = {"lobby", "map", "draft", "deploy", "battle", "over"}; for (int i = 0; i < 6; i++) if (!strcmp(s, n[i])) return i; return -1; }
extern int pcemu_fast;
extern int board_tris_drawn;
extern unsigned board_mem(void);
#include <time.h>
static double wall(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec + ts.tv_nsec * 1e-9; }
void pcemu_vsync(void) {
	frame++;
	{ static double last; double n = wall(); if (last && n - last > .1 && getenv("HB_SLOW")) fprintf(stderr, "slowframe %d: %.0f ms\n", frame, (n - last) * 1000); last = n; }
	pcemu_fast = until_phase >= 0 || getenv("HB_NORASTER") != NULL;
	if (held_n > 0) { pcemu_pad[0].held = held_btn; if (--held_n == 0) { held_btn = 0; } return; }
	pcemu_pad[0].held = 0;
	if (until_phase >= 0) {
		const HbState *s = game_view();
		if ((s && s->phase == until_phase) || --until_max <= 0) { if (until_max <= 0) fprintf(stderr, "[test] gave up waiting for phase\n"); until_phase = -1; }
		return;
	}
	if (wait_n > 0) { wait_n--; return; }
	char line[256];
	while (script && fgets(line, sizeof line, script)) {
		char cmd[32], a[64] = "", b[64] = ""; if (sscanf(line, "%31s %63s %63s", cmd, a, b) < 1 || cmd[0] == '#') continue;
		if (!strcmp(cmd, "wait")) { wait_n = atoi(a); return; }
		if (!strcmp(cmd, "point")) { input_warp((float)atof(a), (float)atof(b)); wait_n = 2; return; }
		if (!strcmp(cmd, "press")) { held_btn = (u16)btn(a); held_n = 2; return; }
		if (!strcmp(cmd, "hold")) { held_btn = (u16)btn(a); held_n = atoi(b); return; }
		if (!strcmp(cmd, "snap")) { char p[300]; snprintf(p, sizeof p, "pc/shots/%s.ppm", a); pcemu_save_ppm(p, settings_get().video.widescreen); { const HbState *v = game_view(); int nu = 0; if (v) for (int i = 0; i < v->nunits; i++) if (v->units[i].hp > 0 && v->units[i].k != HNONE) nu++; fprintf(stderr, "[test] %s saved (frame %ld) terrain+scenery tris %d (drawn %d), figures on board %d, board memory %.1f MB\n", a, frame, board_tris(), board_tris_drawn, nu, board_mem() / 1048576.0); } continue; }
		if (!strcmp(cmd, "until")) { until_phase = phase_of(a); until_max = b[0] ? atoi(b) : 20000; return; }
		if (!strcmp(cmd, "detail")) { extern void ui_debug_detail(int); ui_debug_detail(atoi(a)); wait_n = 3; return; }
		if (!strcmp(cmd, "quit")) exit(0);
	}
	exit(0);
}
int main(int argc, char **argv) {
	script = argc > 1 ? fopen(argv[1], "r") : NULL;
	system("mkdir -p pc/shots pc/sd/apps/hexbound");
	if (getenv("HB_WIDE")) { FILE *f = fopen("pc/sd/apps/hexbound/hexbound.ini", "w"); if (f) { fprintf(f, "video.screen=%s\n", atoi(getenv("HB_WIDE")) ? "16:9" : "4:3"); fclose(f); } }
	char *av[1] = { "pc/sd/apps/hexbound/default.dol" };
	return app_main(1, av);
}
