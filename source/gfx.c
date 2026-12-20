/* gfx.c - see gfx.h. The video modes, the projection and the System look
 * come from BrainBox (ui.c); the pointer from CubeBrowser. */
#include "gfx.h"
#include "ui_assets.h"
#include "ui_buttons.h"
#include <ogc/lwp_watchdog.h>
#include <malloc.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define FIFO_SIZE (512 * 1024)
static void *fifo;
static u32 *xfb[2];
static int fb;
static GXRModeObj mode;
static GXRModeObj *rmode = &mode;
static VideoSettings vset;
static volatile u32 frames;
static void on_draw_done(void);
static GXTexObj tex_buttons;
static GXTexObj tex_font_small, tex_font_large, tex_font_display, tex_wordmark;
static bool use_display;   /* gfx_title: the display face */

Color color_alpha(Color c, float k) { if (k < 0) k = 0; if (k > 1) k = 1; c.a = (u8)(c.a * k); return c; }
static inline float clamp01(float t) { return t < 0 ? 0 : t > 1 ? 1 : t; }
static Color mix(Color a, Color b, float t) {
	t = clamp01(t);
	return rgba(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t);
}
/* the tabletop look's parchment text and gold titles (Settings and the keyboard use these too) */
const Color C_TEXT = { 244, 234, 216, 255 }, C_SOFT = { 217, 205, 183, 255 }, C_TITLE = { 242, 193, 78, 255 };
const Color C_GOLD = { 231, 176, 74, 255 }, C_GOLD_HI = { 255, 224, 138, 255 }, C_DIM = { 150, 140, 125, 255 };

/* ================================================================== video */

/* The GPU draws 640 pixels across. Full width stretches that to 704, the
 * whole width of the TV picture (as games do); Standard leaves it at 640. */
static void pick_mode(void) {
	bool pal = VIDEO_GetCurrentTvMode() == VI_PAL;
	GXRModeObj *base;
	if (vset.resolution == RES_480P && VIDEO_HaveComponentCable())
		base = pal ? &TVEurgb60Hz480Prog : &TVNtsc480Prog;
	else if (vset.resolution == RES_480I)
		base = pal ? &TVPal528IntDf : &TVNtsc480IntDf;
	else if (VIDEO_HaveComponentCable())
		base = pal ? &TVEurgb60Hz480Prog : &TVNtsc480Prog;
	else
		base = VIDEO_GetPreferredMode(NULL);
	mode = *base;
	if (vset.full_width) { mode.viWidth = 704; mode.viXOrigin = (720 - 704) / 2; }
	else { mode.viWidth = 640; mode.viXOrigin = (720 - 640) / 2; }
}

static void setup_gx(void) {
	f32 yscale = GX_GetYScaleFactor(rmode->efbHeight, rmode->xfbHeight);
	u32 xfb_h = GX_SetDispCopyYScale(yscale);
	GX_SetViewport(0, 0, rmode->fbWidth, rmode->efbHeight, 0, 1);
	GX_SetScissor(0, 0, rmode->fbWidth, rmode->efbHeight);
	GX_SetDispCopySrc(0, 0, rmode->fbWidth, rmode->efbHeight);
	GX_SetDispCopyDst(rmode->fbWidth, xfb_h);
	GX_SetCopyFilter(rmode->aa, rmode->sample_pattern, GX_TRUE, rmode->vfilter);
	GX_SetFieldMode(rmode->field_rendering, (rmode->viHeight == 2 * rmode->xfbHeight) ? GX_ENABLE : GX_DISABLE);
	GX_SetPixelFmt(rmode->aa ? GX_PF_RGB565_Z16 : GX_PF_RGB8_Z24, GX_ZC_LINEAR);
	GX_SetDispCopyGamma(GX_GM_1_0);
}

static void configure_vi(void) {
	VIDEO_Configure(rmode);
	VIDEO_ClearFrameBuffer(rmode, xfb[0], COLOR_BLACK);
	VIDEO_ClearFrameBuffer(rmode, xfb[1], COLOR_BLACK);
	VIDEO_SetNextFramebuffer(xfb[0]);
	VIDEO_SetBlack(FALSE);
	VIDEO_Flush();
	VIDEO_WaitVSync();
	if (rmode->viTVMode & VI_NON_INTERLACE) VIDEO_WaitVSync();
	fb = 1;
}

static void tex_init(GXTexObj *t, const void *data, int w, int h, u8 fmt) {
	DCFlushRange((void *)data, GX_GetTexBufferSize(w, h, fmt, GX_FALSE, 0));
	GX_InitTexObj(t, (void *)data, w, h, fmt, GX_CLAMP, GX_CLAMP, GX_FALSE);
	GX_InitTexObjLOD(t, GX_LINEAR, GX_LINEAR, 0, 0, 0, GX_FALSE, GX_FALSE, GX_ANISO_1);
}

void gfx_init(const VideoSettings *v) {
	vset = *v;
	VIDEO_Init();
	/* framebuffers big enough for any mode (PAL's 576 lines included) */
	size_t fb_bytes = 640 * 576 * 2;
	xfb[0] = MEM_K0_TO_K1(memalign(32, fb_bytes));
	xfb[1] = MEM_K0_TO_K1(memalign(32, fb_bytes));
	pick_mode();
	configure_vi();
	fifo = memalign(32, FIFO_SIZE);
	memset(fifo, 0, FIFO_SIZE);
	GX_Init(fifo, FIFO_SIZE);
	GX_SetDrawDoneCallback(on_draw_done);
	GX_SetCopyClear((GXColor){ 6, 6, 8, 255 }, 0x00FFFFFF);
	setup_gx();
	GX_SetCullMode(GX_CULL_NONE);
	GX_CopyDisp(xfb[0], GX_TRUE);
	tex_init(&tex_font_small, font_small.tex, font_small.w, font_small.h, GX_TF_I8);
	tex_init(&tex_font_large, font_large.tex, font_large.w, font_large.h, GX_TF_I8);
	tex_init(&tex_font_display, font_display.tex, font_display.w, font_display.h, GX_TF_I8);
	tex_init(&tex_wordmark, wordmark_tex, wordmark_w, wordmark_h, GX_TF_I8);
	tex_init(&tex_buttons, btn_atlas, btn_atlas_w, btn_atlas_h, GX_TF_RGB5A3);
}

void gfx_set_video(const VideoSettings *v) {
	gfx_sync();
	vset = *v;
	GXRModeObj old = mode;
	pick_mode();
	if (memcmp(&old, &mode, sizeof(mode))) {
		GX_DrawDone();
		VIDEO_SetBlack(TRUE);
		VIDEO_Flush();
		VIDEO_WaitVSync();
		configure_vi();
		setup_gx();
	}
}

void gfx_shutdown(void) {
	GX_DrawDone();
	VIDEO_SetBlack(TRUE);
	VIDEO_Flush();
	VIDEO_WaitVSync();
}

float gfx_width(void) { return vset.widescreen ? 854.0f : 640.0f; }
bool gfx_progressive(void) { return (rmode->viTVMode & VI_NON_INTERLACE) != 0; }
u32 gfx_frames(void) { return frames; }

/* the visible part of the layout */
static float vl, vt, vr, vb;
static void view_bounds(void) {
	/* the layout always fills the whole picture at its own size; overscan no longer shrinks
	 * everything, it only moves the interface in from the edges (gfx_safe_x / gfx_safe_y) */
	float w = vset.widescreen ? 640.0f * 4.0f / 3.0f : 640.0f, h = 480.0f;
	float c = gfx_width() / 2;
	vl = c - w / 2; vr = c + w / 2; vt = 240 - h / 2; vb = 240 + h / 2;
}
float gfx_safe_x(void) { return gfx_width() * vset.overscan / 200.0f; }
float gfx_safe_y(void) { return 480.0f * vset.overscan / 200.0f; }
float gfx_pixel_w(void) { return (vr - vl) / rmode->fbWidth; }
float gfx_pixel_h(void) { return (vb - vt) / rmode->efbHeight; }

enum { M_NONE, M_COLOR, M_TEX, M_ALPHA };
static int cur_mode = M_NONE;
static int cur_desc = 0;   /* 0 full, 1 colour only */

void gfx_desc_full(void) {
	if (cur_desc == 0) return;
	cur_desc = 0;
	GX_ClearVtxDesc();
	GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
	GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
	GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
}
void gfx_desc_color_only(void) {
	if (cur_desc == 1) return;
	cur_desc = 1;
	GX_ClearVtxDesc();
	GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
	GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
}

void gfx_identity(void) {
	Mtx m;
	guMtxIdentity(m);
	GX_LoadPosMtxImm(m, GX_PNMTX0);
}
void gfx_layer_matrix(float sx, float tx, float ty) {
	Mtx m;
	guMtxIdentity(m);
	m[0][0] = sx; m[1][1] = sx; m[0][3] = tx; m[1][3] = ty;
	GX_LoadPosMtxImm(m, GX_PNMTX0);
}
/* Scissor boxes nest: a box set inside another is cut to it, and gfx_scissor_off goes back
 * to the box around it. (A portrait's own clip inside the scrolling panel used to switch
 * clipping off for everything drawn after it, so the panel's list spilled out.) */
static int sc_n; static int sc_box[8][4];
static void sc_apply(void) {
	if (!sc_n) { GX_SetScissor(0, 0, rmode->fbWidth, rmode->efbHeight); return; }
	int *b = sc_box[sc_n - 1];
	if (b[2] <= b[0] || b[3] <= b[1]) GX_SetScissor(0, 0, 1, 1);
	else GX_SetScissor(b[0], b[1], b[2] - b[0], b[3] - b[1]);
}
void gfx_scissor(float x, float y, float w, float h) {
	float sx = rmode->fbWidth / (vr - vl), sy = rmode->efbHeight / (vb - vt);
	int x0 = (int)floorf((x - vl) * sx), y0 = (int)floorf((y - vt) * sy);
	int x1 = (int)ceilf((x + w - vl) * sx), y1 = (int)ceilf((y + h - vt) * sy);
	if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0;
	if (x1 > rmode->fbWidth) x1 = rmode->fbWidth; if (y1 > rmode->efbHeight) y1 = rmode->efbHeight;
	if (sc_n) { int *o = sc_box[sc_n - 1]; if (x0 < o[0]) x0 = o[0]; if (y0 < o[1]) y0 = o[1]; if (x1 > o[2]) x1 = o[2]; if (y1 > o[3]) y1 = o[3]; }
	if (sc_n < 8) sc_n++;
	int *b = sc_box[sc_n - 1]; b[0] = x0; b[1] = y0; b[2] = x1; b[3] = y1;
	sc_apply();
}
void gfx_scissor_off(void) { if (sc_n) sc_n--; sc_apply(); }

void gfx_mode_color(void) {
	if (cur_mode == M_COLOR) return;
	cur_mode = M_COLOR;
	GX_SetNumTexGens(0);
	GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLOR0A0);
	GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
}
static void mode_tex(GXTexObj *t, bool alpha_only) {
	GX_LoadTexObj(t, GX_TEXMAP0);
	int m = alpha_only ? M_ALPHA : M_TEX;
	if (cur_mode == m) return;
	cur_mode = m;
	GX_SetNumTexGens(1);
	GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
	GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
	if (alpha_only) {
		/* text: the vertex colour, with the font's coverage as alpha */
		GX_SetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_RASC);
		GX_SetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
		GX_SetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_TEXA, GX_CA_RASA, GX_CA_ZERO);
		GX_SetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
	} else {
		GX_SetTevOp(GX_TEVSTAGE0, GX_MODULATE);
	}
}

static inline void vtx(float x, float y, Color c, float s, float t) {
	GX_Position2f32(x, y);
	GX_Color4u8(c.r, c.g, c.b, c.a);
	GX_TexCoord2f32(s, t);
}

void gfx_begin(void) {
	sc_n = 0;   /* every frame starts unclipped */
	view_bounds();
	gfx_2d();
}

/* 3D drawn into a rectangle of the layout (screen units): the viewport and scissor for it */
void gfx_3d_begin(float x, float y, float w, float h) {
	float sx = rmode->fbWidth / (vr - vl), sy = rmode->efbHeight / (vb - vt);
	GX_SetViewport((x - vl) * sx, (y - vt) * sy, w * sx, h * sy, 0, 1);
	gfx_scissor(x, y, w, h);
	cur_mode = M_NONE; cur_desc = -1;
}
/* back to the 2D state after 3D */
void gfx_2d(void) {
	GX_SetViewport(0, 0, rmode->fbWidth, rmode->efbHeight, 0, 1);
	Mtx44 proj;
	guOrtho(proj, vt, vb, vl, vr, 0, 1);
	GX_LoadProjectionMtx(proj, GX_ORTHOGRAPHIC);
	gfx_identity();
	GX_SetCurrentMtx(GX_PNMTX0);
	cur_desc = -1;
	gfx_desc_full();
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XY, GX_F32, 0);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
	GX_SetVtxAttrFmt(GX_VTXFMT1, GX_VA_POS, GX_POS_XY, GX_F32, 0);
	GX_SetVtxAttrFmt(GX_VTXFMT1, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
	GX_SetNumChans(1);
	GX_SetChanCtrl(GX_COLOR0A0, GX_DISABLE, GX_SRC_REG, GX_SRC_VTX, GX_LIGHTNULL, GX_DF_NONE, GX_AF_NONE);
	GX_SetNumTevStages(1);
	GX_SetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
	GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
	GX_SetAlphaUpdate(GX_FALSE);
	GX_SetColorUpdate(GX_TRUE);
	GX_SetCullMode(GX_CULL_NONE);
	GX_InvalidateTexAll();
	gfx_scissor_off();
	cur_mode = M_NONE;
}

/* The CPU and Flipper work side by side: gfx_end hands the frame to the GPU and returns,
 * and the CPU builds the next frame while the GPU is still drawing this one. A draw-done
 * token after the copy to the framebuffer tells us (in an interrupt) that the frame is
 * finished; only then is it put on screen. Before a frame is copied into a framebuffer,
 * the one shown before it must have finished and been on screen for a retrace, so a
 * buffer on screen is never drawn over. */
static volatile int queued_fb = -1;
static volatile u32 gpu_done, done_retrace;
static u64 t_work0, t_last;   /* when the CPU started this frame's work; the last frame's end */
static float fps_avg, cpu_avg, gpu_wait_avg;
static void on_draw_done(void) {
	if (queued_fb >= 0) { VIDEO_SetNextFramebuffer(xfb[queued_fb]); VIDEO_Flush(); }
	done_retrace = VIDEO_GetRetraceCount();
	gpu_done++;
}
void gfx_sync(void) {
	/* everything sent so far drawn (before framebuffers or the mode change) */
	while (gpu_done < frames) VIDEO_WaitVSync();
}
void gfx_end(void) {
	u64 t0 = gettime();
	GX_SetZMode(GX_TRUE, GX_ALWAYS, GX_TRUE);   /* so the copy clears depth too */
	/* wait for the last frame: finished, and shown for a retrace */
	while (frames && (gpu_done < frames || VIDEO_GetRetraceCount() <= done_retrace)) VIDEO_WaitVSync();
	u64 t1 = gettime();
	GX_CopyDisp(xfb[fb], GX_TRUE);
	queued_fb = fb;
	GX_SetDrawDone();
	GX_Flush();
	frames++;
	fb ^= 1;
	/* the counters: frames a second, CPU time spent building a frame, time waiting on the GPU or the TV */
	if (t_last) {
		float dt = ticks_to_microsecs(t1 - t_last) / 1000.f, cpu = ticks_to_microsecs(t0 - t_work0) / 1000.f, wait = ticks_to_microsecs(t1 - t0) / 1000.f;
		float fps = dt > 0 ? 1000.f / dt : 0;
		fps_avg += (fps - fps_avg) * .08f; cpu_avg += (cpu - cpu_avg) * .08f; gpu_wait_avg += (wait - gpu_wait_avg) * .08f;
	}
	t_last = t1; t_work0 = gettime();
}
void gfx_stats(float *fps, float *cpu_ms, float *wait_ms) { if (fps) *fps = fps_avg; if (cpu_ms) *cpu_ms = cpu_avg; if (wait_ms) *wait_ms = gpu_wait_avg; }
void gfx_fps_draw(float right) {
	char b[48]; snprintf(b, sizeof b, "%.0f fps  cpu %.1f ms", fps_avg, cpu_avg);
	float w = gfx_text_width(b, 12) + 16, x = roundf(right - w - 8), y = gfx_safe_y() + 10;   /* top right of the board, clear of the ribbon, panel and card */
	gfx_rrect_v(x, y, w, 22, 5, rgba(10, 14, 20, 200), rgba(10, 14, 20, 200));
	Color c = fps_avg >= 57 ? rgba(150, 230, 160, 255) : fps_avg >= 40 ? rgba(240, 210, 120, 255) : rgba(245, 130, 120, 255);
	gfx_text(x + 8, y + 4, b, 12, c, 0, 0);
}

/* ================================================================= shapes */

/* Snap a rectangle's edges to whole screen pixels, at least one pixel thick. On 16:9 the
 * 854-unit layout is drawn into 640 pixels, so a 1-unit line is 0.75 px and, left between
 * pixels, it can miss every pixel centre and vanish (or flicker as things move). */
static void snap_rect(float *x, float *y, float *w, float *h) {
	float pw = gfx_pixel_w(), ph = gfx_pixel_h();
	float x0 = floorf((*x - vl) / pw + .5f), x1 = floorf((*x + *w - vl) / pw + .5f);
	float y0 = floorf((*y - vt) / ph + .5f), y1 = floorf((*y + *h - vt) / ph + .5f);
	if (x1 < x0 + 1) x1 = x0 + 1;
	if (y1 < y0 + 1) y1 = y0 + 1;
	*x = vl + x0 * pw; *w = (x1 - x0) * pw; *y = vt + y0 * ph; *h = (y1 - y0) * ph;
}
void gfx_rect_v(float x, float y, float w, float h, Color top, Color bot) {
	if (!(w > 0) || !(h > 0)) return;
	snap_rect(&x, &y, &w, &h);
	gfx_mode_color();
	GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
	vtx(x, y, top, 0, 0); vtx(x + w, y, top, 0, 0); vtx(x + w, y + h, bot, 0, 0); vtx(x, y + h, bot, 0, 0);
	GX_End();
}
void gfx_rect_h(float x, float y, float w, float h, Color l, Color r) {
	if (!(w > 0) || !(h > 0)) return;
	snap_rect(&x, &y, &w, &h);
	gfx_mode_color();
	GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
	vtx(x, y, l, 0, 0); vtx(x + w, y, r, 0, 0); vtx(x + w, y + h, r, 0, 0); vtx(x, y + h, l, 0, 0);
	GX_End();
}
void gfx_rect(float x, float y, float w, float h, Color c) { gfx_rect_v(x, y, w, h, c, c); }
void gfx_image(GXTexObj *t, float x, float y, float w, float h, Color tint, float u0, float v0, float u1, float v1) {
	if (!t || !(w > 0) || !(h > 0)) return;
	mode_tex(t, false);
	GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
	vtx(x, y, tint, u0, v0); vtx(x + w, y, tint, u1, v0); vtx(x + w, y + h, tint, u1, v1); vtx(x, y + h, tint, u0, v1);
	GX_End();
}
void gfx_tri(float x0, float y0, float x1, float y1, float x2, float y2, Color c) {
	gfx_mode_color();
	GX_Begin(GX_TRIANGLES, GX_VTXFMT0, 3);
	vtx(x0, y0, c, 0, 0); vtx(x1, y1, c, 0, 0); vtx(x2, y2, c, 0, 0);
	GX_End();
}
void gfx_circle(float cx, float cy, float r, Color c) {
	gfx_mode_color();
	GX_Begin(GX_TRIANGLEFAN, GX_VTXFMT0, 26);
	vtx(cx, cy, c, 0, 0);
	for (int i = 0; i <= 24; i++) {
		float a = 6.2831853f * i / 24;
		vtx(cx + cosf(a) * r, cy + sinf(a) * r, c, 0, 0);
	}
	GX_End();
}
void gfx_line(float x0, float y0, float x1, float y1, float w, Color c) {
	float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy);
	if (l < 0.01f) { gfx_circle(x0, y0, w / 2, c); return; }
	float nx = -dy / l * w / 2, ny = dx / l * w / 2;
	gfx_mode_color();
	GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
	vtx(x0 + nx, y0 + ny, c, 0, 0); vtx(x1 + nx, y1 + ny, c, 0, 0); vtx(x1 - nx, y1 - ny, c, 0, 0); vtx(x0 - nx, y0 - ny, c, 0, 0);
	GX_End();
	gfx_circle(x0, y0, w / 2, c); gfx_circle(x1, y1, w / 2, c);
}

#define RR_SEG 4
#define RR_PTS (4 * (RR_SEG + 1))
static int rr_points(float x, float y, float w, float h, float r, float *px, float *py) {
	if (r > w / 2) r = w / 2;
	if (r > h / 2) r = h / 2;
	if (r < 0) r = 0;
	const float cx[4] = { x + w - r, x + w - r, x + r, x + r }, cy[4] = { y + r, y + h - r, y + h - r, y + r };
	int n = 0;
	for (int c = 0; c < 4; c++) {
		float a0 = (-90.0f + 90.0f * c) * 3.14159265f / 180.0f;
		for (int i = 0; i <= RR_SEG; i++) {
			float a = a0 + 3.14159265f * 0.5f * i / RR_SEG;
			px[n] = cx[c] + cosf(a) * r; py[n] = cy[c] + sinf(a) * r; n++;
		}
	}
	return n;
}
void gfx_rrect_v(float x, float y, float w, float h, float r, Color top, Color bot) {
	if (!(w > 0) || !(h > 0)) return;
	float px[RR_PTS], py[RR_PTS];
	int n = rr_points(x, y, w, h, r, px, py);
	gfx_mode_color();
	GX_Begin(GX_TRIANGLEFAN, GX_VTXFMT0, n + 2);
	vtx(x + w / 2, y + h / 2, mix(top, bot, 0.5f), 0, 0);
	for (int i = 0; i <= n; i++) { int k = i % n; vtx(px[k], py[k], mix(top, bot, (py[k] - y) / h), 0, 0); }
	GX_End();
}
void gfx_outline(float x, float y, float w, float h, float r, float t, Color c) {
	if (!(w > 0) || !(h > 0)) return;
	snap_rect(&x, &y, &w, &h);   /* whole pixels, so the two sides of a box come out equally thick */
	float ux = gfx_pixel_w() * 1.02f, uy = gfx_pixel_h() * 1.02f;   /* never thinner than a pixel */
	float tx = t < ux ? ux : t, ty = t < uy ? uy : t;
	if (2 * tx >= w || 2 * ty >= h) { gfx_rrect_v(x, y, w, h, r, c, c); return; }
	float ox[RR_PTS], oy[RR_PTS], ix[RR_PTS], iy[RR_PTS];
	int n = rr_points(x, y, w, h, r, ox, oy);
	float ri = r - (tx > ty ? tx : ty);
	rr_points(x + tx, y + ty, w - 2 * tx, h - 2 * ty, ri > 0 ? ri : 0, ix, iy);
	gfx_mode_color();
	GX_Begin(GX_TRIANGLESTRIP, GX_VTXFMT0, (n + 1) * 2);
	for (int i = 0; i <= n; i++) { int k = i % n; vtx(ox[k], oy[k], c, 0, 0); vtx(ix[k], iy[k], c, 0, 0); }
	GX_End();
}
void gfx_shadow(float x, float y, float w, float h, float r, float spread, Color c) {
	for (int i = 4; i >= 1; i--) {
		float s = spread * i / 4;
		Color k = color_alpha(c, 0.28f);
		gfx_rrect_v(x - s, y - s, w + 2 * s, h + 2 * s, r + s, k, k);
	}
}

/* =================================================================== text */

static const UiFont *font_for(float size, GXTexObj **t) {
	if (use_display) { *t = &tex_font_display; return &font_display; }
	if (size <= 16) { *t = &tex_font_small; return &font_small; }
	*t = &tex_font_large; return &font_large;
}

float gfx_text_width(const char *s, float size) {
	GXTexObj *t;
	const UiFont *f = font_for(size, &t);
	float k = size / f->px, w = 0;
	for (; *s; s++) w += f->glyphs[(u8)*s].adv16 / 16.0f * k;
	return w;
}

static void glyphs(float px, float base, const char *buf, float size, Color col) {
	GXTexObj *t;
	const UiFont *f = font_for(size, &t);
	float k = size / f->px;
	mode_tex(t, true);
	float pen = px;
	for (const char *p = buf; *p; p++) {
		const UiGlyph *g = &f->glyphs[(u8)*p];
		if (g->w && g->h && *p != ' ') {
			float gx = pen + g->left * k, gy = base + g->top * k;
			float s0 = (float)g->x / f->w, t0 = (float)g->y / f->h, s1 = (float)(g->x + g->w) / f->w, t1 = (float)(g->y + g->h) / f->h;
			GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
			vtx(gx, gy, col, s0, t0); vtx(gx + g->w * k, gy, col, s1, t0);
			vtx(gx + g->w * k, gy + g->h * k, col, s1, t1); vtx(gx, gy + g->h * k, col, s0, t1);
			GX_End();
		}
		pen += g->adv16 / 16.0f * k;
	}
}

/* the display face (Teko): tall condensed capitals, as on the box and the cards */
/* the HEXBOUND wordmark at its baked size, centred on (cx, cy), snapped to whole pixels */
void gfx_wordmark(float cx, float cy, float scale, Color c) {
	float w = roundf(wordmark_w * scale), h = roundf(wordmark_h * scale), x = roundf(cx - w / 2), y = roundf(cy - h / 2);
	mode_tex(&tex_wordmark, true);
	GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
	vtx(x, y, c, 0, 0); vtx(x + w, y, c, 1, 0); vtx(x + w, y + h, c, 1, 1); vtx(x, y + h, c, 0, 1);
	GX_End();
}
void gfx_title(float x, float y, const char *s, float size, Color c, int align, float max_w) { use_display = true; gfx_text(x, y, s, size, c, align, max_w); use_display = false; }
float gfx_title_width(const char *s, float size) { use_display = true; float w = gfx_text_width(s, size); use_display = false; return w; }
void gfx_text(float x, float y, const char *s, float size, Color c, int align, float max_w) {
	if (!s || !*s) return;
	char buf[200];
	snprintf(buf, sizeof(buf), "%s", s);
	if (max_w > 0 && gfx_text_width(buf, size) > max_w) {
		size_t n = strlen(buf);
		while (n > 0) {
			buf[--n] = 0;
			char tmp[204];
			snprintf(tmp, sizeof(tmp), "%s\x85", buf);
			if (gfx_text_width(tmp, size) <= max_w) { snprintf(buf, sizeof(buf), "%s", tmp); break; }
		}
	}
	GXTexObj *t;
	const UiFont *f = font_for(size, &t);
	float k = size / f->px;
	float w = gfx_text_width(buf, size);
	float px = align == 1 ? x - w / 2 : align == 2 ? x - w : x;
	/* the baseline, so that capitals sit centred on y */
	float base = y + (f->ascent - f->descent) * 0.5f * k * 0.9f;
	glyphs(px + 1, base + 1, buf, size, rgba(0, 0, 0, (u8)(c.a * 0.55f)));
	glyphs(px, base, buf, size, c);
}

void gfx_text_base(float x, float base, const char *s, float size, Color c) {
	if (!s || !*s) return;
	glyphs(x, base, s, size, c);
}

/* ===================================================== the tabletop-box look
 * From the boxed board game: black stone panels with a gold rim, ember-red banners,
 * gold bars with angled ends for the main action, condensed capitals for headings. */
static const Color STONE_TOP = { 29, 25, 22, 246 }, STONE_BOT = { 16, 13, 11, 250 };
static const Color RIM_GOLD = { 184, 129, 42, 255 }, RIM_DARK = { 122, 90, 36, 255 };

/* a bar with angled ends (a stretched hexagon), filled top to bottom */
static void hexbar_pts(float x, float y, float w, float h, float cut, float *px, float *py) {
	if (cut > w / 2) cut = w / 2;
	px[0] = x + cut; py[0] = y; px[1] = x + w - cut; py[1] = y; px[2] = x + w; py[2] = y + h / 2;
	px[3] = x + w - cut; py[3] = y + h; px[4] = x + cut; py[4] = y + h; px[5] = x; py[5] = y + h / 2;
}
void gfx_hexbar(float x, float y, float w, float h, float cut, Color top, Color bot) {
	if (!(w > 0) || !(h > 0)) return;
	float px[6], py[6]; hexbar_pts(x, y, w, h, cut, px, py);
	Color mid = { (u8)((top.r + bot.r) / 2), (u8)((top.g + bot.g) / 2), (u8)((top.b + bot.b) / 2), (u8)((top.a + bot.a) / 2) };
	Color c[6] = { top, top, mid, bot, bot, mid };
	gfx_mode_color();
	GX_Begin(GX_TRIANGLEFAN, GX_VTXFMT0, 6);
	for (int i = 0; i < 6; i++) vtx(px[i], py[i], c[i], 0, 0);
	GX_End();
}
/* its edge, t thick (never under a pixel), inside the shape */
void gfx_hexbar_line(float x, float y, float w, float h, float cut, float t, Color c) {
	float ux = gfx_pixel_w() * 1.02f; if (t < ux) t = ux;
	float ox[6], oy[6], ix[6], iy[6]; hexbar_pts(x, y, w, h, cut, ox, oy);
	/* the inner shape: the same angle, t in from every side */
	float k = cut / (h / 2), dx = t * sqrtf(1 + k * k);
	hexbar_pts(x + dx, y + t, w - 2 * dx, h - 2 * t, cut - (dx - t * k) , ix, iy);
	gfx_mode_color();
	GX_Begin(GX_TRIANGLESTRIP, GX_VTXFMT0, 14);
	for (int i = 0; i <= 6; i++) { int j = i % 6; vtx(ox[j], oy[j], c, 0, 0); vtx(ix[j], iy[j], c, 0, 0); }
	GX_End();
}

void gfx_panel(float x, float y, float w, float h) {
	gfx_shadow(x, y + 3, w, h, 8, 10, rgba(0, 0, 0, 130));
	gfx_rrect_v(x, y, w, h, 7, RIM_GOLD, rgba(138, 90, 24, 255));
	gfx_rrect_v(x + 2, y + 2, w - 4, h - 4, 6, STONE_TOP, STONE_BOT);
	/* a faint warm sheen at the top, as on lacquered card */
	gfx_rrect_v(x + 3, y + 3, w - 6, fminf(60, h * .3f), 5, rgba(90, 60, 30, 40), rgba(90, 60, 30, 0));
}

/* a row, field or plain button: dark stone with a bronze edge */
void gfx_frost(float x, float y, float w, float h) {
	gfx_rect_v(x, y, w, h, rgba(52, 45, 41, 250), rgba(29, 25, 22, 252));
	gfx_rect(x + 2, y + 1, w - 4, 1, rgba(255, 220, 160, 30));
	gfx_outline(x, y, w, h, 3, 1, RIM_DARK);
}

/* what has focus: a bright gold edge, a step outside */
void gfx_gold_ring(float x, float y, float w, float h) {
	gfx_outline(x - 3, y - 3, w + 6, h + 6, 4, 2, C_GOLD_HI);
	gfx_outline(x - 1, y - 1, w + 2, h + 2, 3, 1, rgba(42, 18, 0, 220));
}

/* a banner: ember red with a gold edge */
void gfx_desc_bar(float x, float y, float w, float h) {
	gfx_rrect_v(x, y, w, h, 3, rgba(231, 176, 74, 255), rgba(138, 90, 24, 255));
	gfx_rrect_v(x + 2, y + 2, w - 4, h - 4, 2, rgba(196, 40, 26, 255), rgba(110, 14, 12, 255));
	gfx_rect_v(x + 3, y + 3, w - 6, (h - 6) * .45f, rgba(255, 140, 80, 50), rgba(255, 140, 80, 0));
}

/* the honeycomb pattern of the box: hexagon outlines, faded downwards */
void gfx_honeycomb(float x, float y, float w, float h, float r, Color line) {
	float hx = r * 1.7320508f, step_y = r * 1.5f;
	for (int row = 0; ; row++) {
		float cy = y + row * step_y; if (cy - r > y + h) break;
		float a = 1 - (cy - y) / h; if (a <= 0) break;
		Color c = color_alpha(line, a);
		for (float cx = x + (row & 1 ? hx / 2 : 0); cx - hx < x + w; cx += hx) {
			for (int i = 0; i < 6; i++) {
				float a0 = 3.14159265f / 3 * i + 3.14159265f / 6, a1 = a0 + 3.14159265f / 3;
				gfx_line(cx + cosf(a0) * r, cy + sinf(a0) * r, cx + cosf(a1) * r, cy + sinf(a1) * r, 2, c);
			}
		}
	}
}

void gfx_grid_patch(float x, float y, float w, float h, float cell, float span, int side, Color c) {
	float sw = w * span, x0 = side > 0 ? x + w - sw : x;
	float lw = gfx_pixel_w();
	for (float gx = cell; gx < sw; gx += cell) {
		float px = side > 0 ? x0 + sw - gx : x0 + gx;
		float k = 1 - gx / sw;
		gfx_rect(px, y, lw, h, color_alpha(c, k));
	}
	Color clear = c;
	clear.a = 0;
	for (float gy = cell; gy < h; gy += cell) {
		if (side > 0) gfx_rect_h(x0, y + gy, sw, gfx_pixel_h(), clear, c);
		else gfx_rect_h(x0, y + gy, sw, gfx_pixel_h(), c, clear);
	}
}

/* Under the board: a deep sea-green, lighter where the board sits, darker at the edges,
 * so the playfield's own dark ground carries on to every edge of the screen. */
void gfx_backdrop(void) {
	gfx_rect(vl, vt, vr - vl, vb - vt, rgba(20, 34, 32, 255));
	Color dark = rgba(6, 12, 12, 200), none = rgba(6, 12, 12, 0);
	float bw = (vr - vl) * 0.25f, bh = (vb - vt) * 0.28f;
	gfx_rect_h(vl, vt, bw, vb - vt, dark, none);
	gfx_rect_h(vr - bw, vt, bw, vb - vt, none, dark);
	gfx_rect_v(vl, vt, vr - vl, bh, dark, none);
	gfx_rect_v(vl, vb - bh, vr - vl, bh, none, dark);
}

/* ------------------------------------------------- the controls (hints)
 * As CubeVerse and BrainBox draw them: a dark pill for each button (A
 * green, B red, Z purple, C yellow), the Control Stick as a little stick,
 * three dots, then what it does. */
static void hint_stick(float x, float cy, float d) {
	float r = d / 2, cx = x + r;
	gfx_circle(cx, cy + 1, r + 1, rgba(0, 0, 0, 150));
	gfx_circle(cx, cy, r, rgba(0x4a, 0x4a, 0x52, 255));
	gfx_circle(cx, cy, r * 0.78f, rgba(0x2a, 0x2a, 0x30, 255));
	float nr = d * 0.30f;
	gfx_circle(cx, cy + 1, nr, rgba(0, 0, 0, 128));
	for (int i = 4; i >= 0; i--)
		gfx_circle(cx, cy, nr * (i + 1) / 5.0f, (i & 1) ? rgba(0x9a, 0x9b, 0xa6, 255) : rgba(0xd6, 0xd7, 0xde, 255));
}

/* the controller's own buttons, from SmashWiki's GameCube icon set, some of them animated:
 * the sticks lean the way they're used, the D-Pad lights its arrows, L and R take turns
 * clicking, and the face buttons dip now and then as if pressed */
void gfx_button(int id, float x, float y, float size, float alpha) {
	if (id < 0 || id >= BTN_COUNT) return;
	float u0 = (float)(id % btn_cols) * btn_cell / btn_atlas_w, v0 = (float)(id / btn_cols) * btn_cell / btn_atlas_h;
	gfx_image(&tex_buttons, x, y, size, size, rgba(255, 255, 255, (u8)(alpha * 255)), u0, v0, u0 + (float)btn_cell / btn_atlas_w, v0 + (float)btn_cell / btn_atlas_h);
}
static int anim_frame(int n, float per_s) { return (int)(frames / (60.0f / per_s)) % n; }
static float hint_icon(const char *key, const char *label, float x, float cy, bool draw) {
	const float S = 30;   /* an icon's size on screen (the art has a margin) */
	if (!strcmp(key, "S")) {
		static const int seq[] = { BTN_CONTROL_STICK, BTN_CONTROL_STICK_U, BTN_CONTROL_STICK_UR, BTN_CONTROL_STICK_R, BTN_CONTROL_STICK_DR, BTN_CONTROL_STICK_D, BTN_CONTROL_STICK_DL, BTN_CONTROL_STICK_L, BTN_CONTROL_STICK_UL };
		if (draw) gfx_button(seq[anim_frame(9, 5)], x, cy - S / 2, S, 1);
		return S;
	}
	if (!strcmp(key, "C")) {
		static const int turn[] = { BTN_C_STICK, BTN_C_STICK_L, BTN_C_STICK, BTN_C_STICK_R };
		static const int both[] = { BTN_C_STICK_L, BTN_C_STICK_R, BTN_C_STICK_U, BTN_C_STICK_D };
		bool tilt = strstr(label, "tilt") != NULL;
		if (draw) gfx_button(tilt ? both[anim_frame(4, 2.5f)] : turn[anim_frame(4, 3)], x, cy - S / 2, S, 1);
		return S;
	}
	if (!strcmp(key, "D") || !strcmp(key, "+")) {
		static const int seq[] = { BTN_D_PAD_U, BTN_D_PAD_R, BTN_D_PAD_D, BTN_D_PAD_L };
		if (draw) gfx_button(seq[anim_frame(4, 3)], x, cy - S / 2, S, 1);
		return S;
	}
	if (!strcmp(key, "L/R")) {
		/* both shoulders, clicking in turn */
		int f = anim_frame(4, 2.5f);
		if (draw) { gfx_button(f == 1 ? BTN_L_C : BTN_L, x, cy - S / 2, S, 1); gfx_button(f == 3 ? BTN_R_C : BTN_R, x + S - 2, cy - S / 2, S, 1); }
		return S * 2 - 2;
	}
	if (!strcmp(key, "ST")) {
		float tw = gfx_title_width("START", 14), pw = roundf(tw + 16), ph = 18, y = roundf(cy - ph / 2);
		if (draw) {
			gfx_rrect_v(x, y, pw, ph, ph / 2, rgba(222, 224, 230, 255), rgba(150, 153, 162, 255));
			gfx_outline(x, y, pw, ph, ph / 2, 1, rgba(40, 40, 48, 255));
			gfx_title(x + pw / 2, cy + .5f, "START", 14, rgba(34, 34, 42, 255), 1, 0);
		}
		return pw;
	}
	if (!strcmp(key, "Z")) {
		const float W = 42;   /* the art fills the width of its cell, a third as tall */
		if (draw) gfx_button(BTN_Z, x, cy - W / 2, W, 1);
		return W;
	}
	int id = -1;
	if (!strcmp(key, "A")) id = BTN_A; else if (!strcmp(key, "B")) id = BTN_B; else if (!strcmp(key, "X")) id = BTN_X;
	else if (!strcmp(key, "Y")) id = BTN_Y; else if (!strcmp(key, "Z")) id = BTN_Z; else if (!strcmp(key, "ST")) id = BTN_START_PAUSE;
	else if (!strcmp(key, "L")) id = BTN_L; else if (!strcmp(key, "R")) id = BTN_R;
	if (id < 0) return -1;
	if (draw) {
		/* a short press about every 7 s, each button at its own moment (kept rare: it's decoration) */
		float t = (float)((frames + (unsigned)(id * 97)) % 420), dip = t < 10 ? sinf(t / 10 * 3.14159f) : 0;
		float k = 1 - dip * .1f;
		if ((id == BTN_L || id == BTN_R) && dip > .3f) id = id == BTN_L ? BTN_L_C : BTN_R_C;
		gfx_button(id, x + S * (1 - k) / 2, cy - S / 2 + S * (1 - k) / 2 + dip * 1.5f, S * k, 1);
	}
	return S;
}
static float hint_one(const char *h, float x, float cy, bool draw) {
	char key[8] = "";
	const char *colon = strchr(h, ':');
	const char *label = colon ? colon + 1 : h;
	if (colon && colon - h < 7) { memcpy(key, h, colon - h); key[colon - h] = 0; }
	float w = 0;
	float iw = key[0] ? hint_icon(key, label, x, cy, draw) : -1;
	if (iw >= 0) w = iw + 6;
	else if (key[0]) {
		/* anything without an icon (the keyboard): a labelled pill */
		const char *t = !strcmp(key, "KB") ? "Keyboard" : key;
		float pw = gfx_text_width(t, 11) + 12;
		if (pw < 20) pw = 20;
		if (draw) {
			float y = cy - 10;
			gfx_rrect_v(x, y, pw, 20, 10, rgba(0x3c, 0x3c, 0x46, 255), rgba(0x08, 0x08, 0x0a, 255));
			gfx_outline(x, y, pw, 20, 10, 1, rgba(255, 255, 255, 36));
			gfx_text(x + pw / 2, cy, t, 11, rgba(0xd8, 0xda, 0xe6, 255), 1, 0);
		}
		w = pw + 8;
	}
	if (draw) gfx_text(x + w, cy, label, 12, rgba(244, 234, 216, 255), 0, 0);
	return w + gfx_text_width(label, 12);
}

float gfx_hints_width(const char hints[][48], int n, float maxw) {
	if (n <= 0) return 0;
	float total = 0, gap = 30;
	for (int i = 0; i < n; i++) total += hint_one(hints[i], 0, 0, false);
	if (n > 1 && total + gap * (n - 1) > maxw) gap = fmaxf(10, (maxw - total) / (n - 1));
	return total + gap * (n - 1);
}
void gfx_hints_at(const char hints[][48], int n, float cx, float y, float maxw) {
	if (n <= 0) return;
	float total = 0, gap = 30;
	for (int i = 0; i < n; i++) total += hint_one(hints[i], 0, 0, false);
	if (n > 1 && total + gap * (n - 1) > maxw) gap = fmaxf(10, (maxw - total) / (n - 1));
	float x = cx - (total + gap * (n - 1)) / 2;
	for (int i = 0; i < n; i++) x += hint_one(hints[i], x, y, true) + gap;
}
void gfx_hints(const char hints[][48], int n, float y) {
	gfx_hints_at(hints, n, gfx_width() / 2, y, gfx_width() - 60 - 2 * gfx_safe_x());
}

/* ------------------------------------------------------------- the pointer
 * CubeBrowser's: an arrow (white, edged in the System look's indigo) with a
 * soft shadow; it dips a little while A is held, and a gold glow pulses
 * round it over something it can click. */
void gfx_pointer(float x, float y, float press, float hover) {
	if (hover > 0.01f) {
		float pulse = 0.5f + 0.5f * sinf(frames * 0.1f);
		gfx_circle(x, y, 9 + 3 * pulse, color_alpha(C_GOLD, 0.45f * hover));
	}
	float s = 1.0f - press * 0.15f;
	for (int pass = 0; pass < 3; pass++) {
		float ox = pass == 0 ? 3 : 0, oy = pass == 0 ? 4 : 0, grow = pass == 2 ? 0 : 2.2f;
		Color c = pass == 0 ? rgba(0, 0, 0, 128) : (pass == 1 ? rgba(60, 24, 6, 255) : rgba(255, 246, 228, 255));
		float bx = x + ox, by = y + oy;
		gfx_tri(bx - grow * 0.6f, by - grow * 1.6f, bx - grow * 0.6f, by + (22 + grow * 1.4f) * s,
		        bx + (17 + grow * 1.7f) * s, by + (16 + grow * 0.6f) * s, c);
		gfx_line(bx + 7 * s, by + 15 * s, bx + 12 * s, by + 26 * s, 5 + grow * 1.8f, c);
	}
}
