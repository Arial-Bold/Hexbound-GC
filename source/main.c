/****************************************************************************
* Hexbound Legends for GameCube
*
* The hex-terrain skirmish game by a friend, for Windows, macOS and the PS Vita,
* as a native GameCube program: the rules and the bots in C (checked against the
* PC game's own code), the battlefield and its sculpted miniatures in 3D on the
* graphics chip, and the System look of the other GameCube apps.
*
* Two threads:
*   the interface thread (this one): the video, the controllers, the pointer,
*     the panel, Settings and the keyboard; it draws every frame, so the picture
*     and the pointer keep moving while a bot is thinking
*   the game thread (game.c): the actions, the bots, saving
****************************************************************************/
#include <gccore.h>
#include <ogc/lwp_watchdog.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "app.h"
#include "assets.h"
#include "audio.h"
#include "dice3d.h"
#include "board3d.h"
#include "dolload.h"
#include "game.h"
#include "gfx.h"
#include "input.h"
#include "osk.h"
#include "settings.h"
#include "ui.h"
#include "net/net.h"
#include "net/storage.h"
#include "netws.h"

const char app_version[] = "1.0";

static volatile bool exit_requested, video_changed;
static float hover_anim;
static bool data_missing;

void app_request_exit(void) { exit_requested = true; }
void app_video_changed(void) { video_changed = true; }
/* milliseconds since the game started. Not since the time base began: launchers can set
 * the time base from the real-time clock, which puts it at years of milliseconds, and a
 * float holding that has steps of a minute, so every timer (the D-Pad's repeat, the
 * camera's turning and zoom, animations) stood still or fired every frame on hardware */
static u64 t_start;
static double now_ms(void) { if (!t_start) t_start = gettime(); return ticks_to_microsecs(gettime() - t_start) / 1000.0; }

/* =================================================== Exit to Launcher */

#define PSOSDLOADID 0x7c6000a6   /* the PSO SD loader's mark at 0x80001800 */
void dol_before_jump(void) { gfx_shutdown(); }
static void exit_to_launcher(void) {
	char err[200];
	const char *name = settings_launcher_current();
	if (name[0]) {
		char path[80];
		snprintf(path, sizeof(path), "sd:/%s", name);
		dol_launch(path, err, sizeof(err));
	}
#ifdef GEKKO
	int *psoid = (int *)0x80001800;
	if (psoid[0] == PSOSDLOADID) { dol_before_jump(); ((void (*)(void))0x80001800)(); }
#endif
	dol_before_jump();
	SYS_ResetSystem(SYS_HOTRESET, 0, 0);
}

/* ===================================================== the interface */

static void draw_hints(void) {
	char h[8][48]; int n;
	if (settings_is_open()) { n = 3; snprintf(h[0], 48, "S:Point"); snprintf(h[1], 48, "A:Change"); snprintf(h[2], 48, "B:Close"); }
	else if (osk_is_open()) { n = 5; snprintf(h[0], 48, "A:Type"); snprintf(h[1], 48, "B:Delete"); snprintf(h[2], 48, "X:Space"); snprintf(h[3], 48, "Z:Cancel"); snprintf(h[4], 48, "ST:Done"); }
	else if (data_missing) { n = 1; snprintf(h[0], 48, "B:Exit to Launcher"); }
	else n = ui_hints(h);
	/* a floating pill at the bottom, inside the overscan margin: centred under the board
	 * (beside the panel), or under the whole screen while Settings or the keyboard is open */
	if (n <= 0) return;
	float W = gfx_width(), sx = gfx_safe_x(), sy = gfx_safe_y(), x0 = sx + 10, x1 = W - sx - 10;
	if (!settings_is_open() && !osk_is_open() && !data_missing) ui_hint_area(&x0, &x1);
	float aw = x1 - x0, ph = 30, y = 480 - sy - 10 - ph;
	/* nothing may spill out of the pill: when the hints don't fit at their tightest spacing,
	 * leave out the ones a player needs least, in this order, until they do (the panel
	 * beside the board is narrower than the screen, and on 4:3 narrower still) */
	static const char *drop_first[] = { "S:", "C:", "L/R:", "Y:", "Z:" };
	while (n > 1 && gfx_hints_width((const char (*)[48])h, n, aw - 36) > aw - 36) {
		int k = n - 1;                          /* none of those left: the last one */
		for (int d = 0, found = 0; d < 5 && !found; d++)
			for (int i = 0; i < n; i++) if (!strncmp(h[i], drop_first[d], strlen(drop_first[d]))) { k = i; found = 1; break; }
		for (int i = k; i < n - 1; i++) memcpy(h[i], h[i + 1], 48);
		n--;
	}
	float w = gfx_hints_width((const char (*)[48])h, n, aw - 36) + 36;
	if (w > aw) w = aw;
	float x = x0 + aw / 2 - w / 2;
	gfx_float_shadow(x, y, w, ph, ph / 2);
	gfx_rrect_v(x, y, w, ph, ph / 2, rgba(38, 32, 28, 236), rgba(16, 13, 11, 242));
	gfx_outline(x, y, w, ph, ph / 2, 1, rgba(107, 74, 20, 255));
	gfx_hints_at((const char (*)[48])h, n, x + w / 2, y + ph / 2, w - 36);
}
static void draw_missing(void) {
	float c = gfx_width() / 2;
	gfx_text(c, 200, "Hexbound Legends", 24, C_TEXT, 1, 0);
	gfx_text(c, 236, "The game's data file (hexbound.dat) wasn't found.", 13, rgba(255, 92, 124, 255), 1, 0);
	gfx_text(c, 258, "Copy the whole hexbound folder from the download to your SD card's apps folder.", 12, C_SOFT, 1, gfx_width() - 60);
}

int app_main(int argc, char **argv) {
	now_ms();   /* starts the clock */
	storage_init();
	if (argc > 0 && argv && argv[0]) storage_set_program(argv[0]);
	settings_load();
	AppSettings s = settings_get();
	gfx_init(&s.video);
	input_init();
	net_start();
	char path[300]; storage_path(path, sizeof path, "hexbound.dat");
	data_missing = !assets_open(path);
	board_init();
	dice3d_init();
	ws_global_init();
	audio_init();
	{ AppSettings a = settings_get(); audio_set_volume(a.music / 10.f, a.sfx / 10.f); }
	game_init();
	ui_init();
#ifdef GEKKO
	LWP_SetThreadPriority(LWP_GetSelf(), 80);   /* the picture and the controls come first */
#endif
	game_start_thread();
	while (!exit_requested) {
		s = settings_get();
		float now = (float)now_ms();
		input_update(gfx_width(), s.pointer_speed);
		input_game_block(settings_is_open() || osk_is_open());
		if (settings_is_open()) settings_update();
		else if (osk_is_open()) osk_update();
		else if (data_missing && (input_down() & PAD_BUTTON_B)) app_request_exit();
		if (video_changed) { video_changed = false; AppSettings v = settings_get(); gfx_set_video(&v.video); ui_video_changed(); }
#ifndef GEKKO
		struct timespec ft0; clock_gettime(CLOCK_MONOTONIC, &ft0);
#endif
		if (!data_missing) ui_update(now);
		if (ui_quit()) app_request_exit();

		gfx_begin();
		gfx_backdrop();
		if (data_missing) draw_missing(); else ui_draw(now);
		settings_draw();
		osk_draw();
		draw_hints();   /* last, so it stays bright over Settings and the keyboard */
#ifndef GEKKO
		if (getenv("HB_FRAMETIME")) { struct timespec ft1; clock_gettime(CLOCK_MONOTONIC, &ft1); static double acc; static int nf; acc += (ft1.tv_sec - ft0.tv_sec) * 1e3 + (ft1.tv_nsec - ft0.tv_nsec) / 1e6; if (++nf == 30) { fprintf(stderr, "frametime %.2f ms\n", acc / nf); acc = 0; nf = 0; } }
#endif
		bool modal = settings_is_open() || osk_is_open();
		hover_anim += (((ui_pointer_hover() && !modal) ? 1.0f : 0.0f) - hover_anim) * 0.25f;
		if (ui_pointer_shown() || modal || data_missing) gfx_pointer(input_px(), input_py(), input_press(), hover_anim);
		/* (not over Settings or the keyboard: it sat on the Settings title) */
		if (s.show_fps && !modal) { float a0 = 0, a1 = gfx_width() - gfx_safe_x(); ui_hint_area(&a0, &a1); gfx_fps_draw(a1); }
		gfx_end();
	}
	gfx_sync();
	game_stop();
	audio_shutdown();
	settings_save();
	storage_flush();   /* the background writer finishes the saves before we leave */
	exit_to_launcher();
	return 0;
}
#ifdef GEKKO
int main(int argc, char **argv) { return app_main(argc, argv); }
#endif
