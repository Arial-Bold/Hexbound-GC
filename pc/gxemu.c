/* gxemu.c - (PC test builds) the GameCube's graphics chip and the rest of libogc that the
 * program uses, in software: vertex formats and arrays, display lists, matrices, hardware
 * lighting, texture coordinate generation, the TEV stages, GameCube texture formats
 * (CMPR, I8, IA8, RGB565, RGB5A3, RGBA8 ...), depth, blending and the copy to the TV.
 * Enough of it that the same drawing code runs here and on the console, so screens
 * can be checked without one. */
#include <gccore.h>
#include <ogc/lwp_watchdog.h>
#include <pthread.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "pcemu.h"

/* ------------------------------------------------------------------ framebuffer */
#define EW 640
#define EH 528
static float efb[EH][EW][4];      /* RGBA 0..1 */
static float zbuf[EH][EW];
static uint8_t disp[EH][EW][3];   /* what the TV shows (the last copy) */
static int fbw = 640, efbh = 480;
static GXColor clear_c = {0, 0, 0, 255};
static u32 clear_z = 0xffffff;

/* ------------------------------------------------------------------ state */
typedef struct { u8 cnt, type, frac; } AttrFmt;
static u8 vdesc[GX_VA_MAX_ATTR];
static AttrFmt vfmt[8][GX_VA_MAX_ATTR];
static const u8 *arr_base[GX_VA_MAX_ATTR]; static u8 arr_stride[GX_VA_MAX_ATTR];
static float pmtx[10][3][4], nmtx[10][3][3], tmtx[20][3][4];
static float proj[4][4]; static int proj_type;
static u32 cur_pn = 0, cur_tex[8];
static float vp_x, vp_y, vp_w = 640, vp_h = 480, vp_n = 0, vp_f = 1;
static int sc_x0 = 0, sc_y0 = 0, sc_x1 = 640, sc_y1 = 528;
static int cull_mode = GX_CULL_NONE;
static int z_en = 0, z_func = GX_LEQUAL, z_upd = 0;
static int bm_type = GX_BM_NONE, bm_src = GX_BL_ONE, bm_dst = GX_BL_ZERO;
static int cupd = 1, aupd = 1;
static int ac_c0 = GX_ALWAYS, ac_r0 = 0, ac_op = GX_AOP_AND, ac_c1 = GX_ALWAYS, ac_r1 = 0;
/* lighting */
typedef struct { int en, amb_src, mat_src, litmask, diff, attn; } Chan;
static Chan chan[4];   /* COLOR0, COLOR1, ALPHA0, ALPHA1 */
static GXColor amb_c[2] = {{0,0,0,255},{0,0,0,255}}, mat_c[2] = {{255,255,255,255},{255,255,255,255}};
static int nchans = 1;
typedef struct { float pos[3], dir[3], a[3], k[3]; GXColor c; } Light;
static Light lights[8];
/* texgen */
typedef struct { int type, src, mtx; } TexGen;
static TexGen tg[8]; static int ntexgens;
/* textures */
typedef struct { const void *img; int w, h, fmt, ws, wt, filt; } Tex;
static Tex texmap[8];
/* TEV */
typedef struct { int ca, cb, cc, cd, cop, cbias, cscale, cclamp, cout; int aa, ab, ac, ad, aop, abias, ascale, aclamp, aout; int tc, tm, ch; int ksel, kasel; int ind, ifmt, ibias, imtx, iaddprev; } Stage;
static Stage tev[16]; static int ntev = 1;
static float tevreg[4][4];   /* PREV, REG0..2 */
/* indirect texturing: per indirect stage a texcoord and map, a coordinate scale; three matrices */
static int nind, ind_tc[4], ind_tm[4], ind_ss[4], ind_st[4]; static float ind_m[3][2][3]; static int ind_exp[3];
static float kreg[4][4];
/* fog */
static int fog_type = GX_FOG_NONE; static float fog_s, fog_e, fog_n, fog_f; static GXColor fog_c;

/* ------------------------------------------------------------------ vertices */
typedef struct { float clip[4]; float col[2][4]; float tex[8][2]; float eyez; } OV;
typedef struct { float pos[3], nrm[3]; float clr[2][4]; float tex[8][2]; int has_nrm; } IV;
static IV cv; static int have_v;
static int prim, prim_fmt, prim_n;
static OV pv[65536]; static int npv;

static float mtx_dot3(const float m[3][4], int r, const float *v) { return m[r][0] * v[0] + m[r][1] * v[1] + m[r][2] * v[2] + m[r][3]; }
static void norm3(float *v) { float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l > 1e-12f) { v[0] /= l; v[1] /= l; v[2] /= l; } }
static float clamp01(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }

static void light_chan(int ci, const IV *v, const float *ep, const float *en, float *out) {
	/* colour channel ci (0, 1): rgb from COLORn, a from ALPHAn */
	for (int part = 0; part < 2; part++) {
		Chan *c = &chan[ci + part * 2];
		float mat[4], amb[4];
		const GXColor mc = mat_c[ci], ac = amb_c[ci];
		for (int k = 0; k < 4; k++) {
			mat[k] = c->mat_src == GX_SRC_VTX ? v->clr[ci][k] : (&mc.r)[k] / 255.f;
			amb[k] = c->amb_src == GX_SRC_VTX ? v->clr[ci][k] : (&ac.r)[k] / 255.f;
		}
		float res[4];
		if (!c->en) memcpy(res, mat, sizeof res);
		else {
			float acc[4] = { amb[0], amb[1], amb[2], amb[3] };
			for (int l = 0; l < 8; l++) {
				if (!(c->litmask & (1 << l))) continue;
				Light *L = &lights[l];
				float d[3] = { L->pos[0] - ep[0], L->pos[1] - ep[1], L->pos[2] - ep[2] };
				float dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); norm3(d);
				float nd = en[0] * d[0] + en[1] * d[1] + en[2] * d[2];
				float diff = c->diff == GX_DF_NONE ? 1 : c->diff == GX_DF_SIGNED ? nd : (nd > 0 ? nd : 0);
				float att = 1;
				if (c->attn == GX_AF_SPOT) {
					float cs = -(d[0] * L->dir[0] + d[1] * L->dir[1] + d[2] * L->dir[2]);
					float num = L->a[0] + L->a[1] * cs + L->a[2] * cs * cs, den = L->k[0] + L->k[1] * dist + L->k[2] * dist * dist;
					att = (num > 0 ? num : 0) / (den > 1e-9f ? den : 1e-9f);
				} else if (c->attn == GX_AF_SPEC) {
					/* specular: the half-angle vector is in dir, the power comes from the attenuation */
					float h[3] = { L->dir[0], L->dir[1], L->dir[2] }; norm3(h);
					float nh = en[0] * h[0] + en[1] * h[1] + en[2] * h[2];
					float cs = nd > 0 ? (nh > 0 ? nh : 0) : 0;
					float num = L->a[0] + L->a[1] * cs + L->a[2] * cs * cs, den = L->k[0] + L->k[1] * cs + L->k[2] * cs * cs;
					att = (num > 0 ? num : 0) / (den > 1e-9f ? den : 1e-9f);
					diff = c->diff == GX_DF_NONE ? 1 : (nd > 0 ? 1 : 0);
				}
				for (int k = 0; k < 4; k++) acc[k] += diff * att * (&L->c.r)[k] / 255.f;
			}
			for (int k = 0; k < 4; k++) res[k] = clamp01(acc[k]) * mat[k];
		}
		if (part == 0) { out[0] = clamp01(res[0]); out[1] = clamp01(res[1]); out[2] = clamp01(res[2]); }
		else out[3] = clamp01(res[3]);
	}
}

static void emit_vertex(void) {
	if (!have_v) return;
	have_v = 0;
	if (npv >= 65536) return;
	OV *o = &pv[npv++];
	int pn = cur_pn / 3;
	float ep[3] = { mtx_dot3(pmtx[pn], 0, cv.pos), mtx_dot3(pmtx[pn], 1, cv.pos), mtx_dot3(pmtx[pn], 2, cv.pos) };
	float en[3] = { 0, 0, 1 };
	if (cv.has_nrm) {
		for (int r = 0; r < 3; r++) en[r] = nmtx[pn][r][0] * cv.nrm[0] + nmtx[pn][r][1] * cv.nrm[1] + nmtx[pn][r][2] * cv.nrm[2];
		norm3(en);
	}
	for (int r = 0; r < 4; r++) o->clip[r] = proj[r][0] * ep[0] + proj[r][1] * ep[1] + proj[r][2] * ep[2] + proj[r][3];
	o->eyez = ep[2];
	for (int ci = 0; ci < 2; ci++) { if (ci < nchans) light_chan(ci, &cv, ep, en, o->col[ci]); else memset(o->col[ci], 0, sizeof o->col[ci]); }
	for (int t = 0; t < ntexgens; t++) {
		float src[4] = {0, 0, 1, 1};
		if (tg[t].src >= GX_TG_TEX0 && tg[t].src <= GX_TG_TEX7) { src[0] = cv.tex[tg[t].src - GX_TG_TEX0][0]; src[1] = cv.tex[tg[t].src - GX_TG_TEX0][1]; src[2] = 1; }
		else if (tg[t].src == GX_TG_POS) { memcpy(src, cv.pos, sizeof cv.pos); }
		else if (tg[t].src == GX_TG_NRM) { memcpy(src, cv.nrm, sizeof cv.nrm); }
		float s = src[0], u = src[1];
		if (tg[t].mtx != GX_IDENTITY && tg[t].mtx >= GX_TEXMTX0) {
			int mi = (tg[t].mtx - GX_TEXMTX0) / 3; float (*m)[4] = tmtx[mi];
			float in[4] = { src[0], src[1], src[2], 1 };
			s = m[0][0] * in[0] + m[0][1] * in[1] + m[0][2] * in[2] + m[0][3] * in[3];
			u = m[1][0] * in[0] + m[1][1] * in[1] + m[1][2] * in[2] + m[1][3] * in[3];
			if (tg[t].type == GX_TG_MTX3x4) { float q = m[2][0] * in[0] + m[2][1] * in[1] + m[2][2] * in[2] + m[2][3] * in[3]; if (fabsf(q) > 1e-9f) { s /= q; u /= q; } }
		}
		o->tex[t][0] = s; o->tex[t][1] = u;
	}
}

/* ------------------------------------------------------------------ textures */
typedef struct TexCache { const void *img; int w, h, fmt; uint8_t *rgba; struct TexCache *next; } TexCache;
static TexCache *tcache;
static uint16_t be16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }
static void rgb565(uint16_t c, uint8_t *o) { o[0] = (uint8_t)(((c >> 11) & 31) * 255 / 31); o[1] = (uint8_t)(((c >> 5) & 63) * 255 / 63); o[2] = (uint8_t)((c & 31) * 255 / 31); o[3] = 255; }
static void rgb5a3(uint16_t c, uint8_t *o) {
	if (c & 0x8000) { o[0] = (uint8_t)(((c >> 10) & 31) * 255 / 31); o[1] = (uint8_t)(((c >> 5) & 31) * 255 / 31); o[2] = (uint8_t)((c & 31) * 255 / 31); o[3] = 255; }
	else { o[3] = (uint8_t)(((c >> 12) & 7) * 255 / 7); o[0] = (uint8_t)(((c >> 8) & 15) * 17); o[1] = (uint8_t)(((c >> 4) & 15) * 17); o[2] = (uint8_t)((c & 15) * 17); }
}
static uint8_t *decode(const void *img, int w, int h, int fmt) {
	for (TexCache *t = tcache; t; t = t->next) if (t->img == img && t->w == w && t->h == h && t->fmt == fmt) return t->rgba;
	uint8_t *o = calloc((size_t)w * h, 4); const uint8_t *s = img;
#define PX(x, y) (o + ((size_t)(y) * w + (x)) * 4)
	int bw, bh;
	switch (fmt) {
	case GX_TF_I4: bw = 8; bh = 8; break; case GX_TF_I8: case GX_TF_IA4: bw = 8; bh = 4; break;
	case GX_TF_CMPR: bw = 8; bh = 8; break; default: bw = 4; bh = 4;
	}
	for (int by = 0; by < h; by += bh) for (int bx = 0; bx < w; bx += bw) {
		if (fmt == GX_TF_RGBA8) {
			for (int i = 0; i < 16; i++) { int x = bx + i % 4, y = by + i / 4; if (x < w && y < h) { uint8_t *p = PX(x, y); p[3] = s[i * 2]; p[0] = s[i * 2 + 1]; p[1] = s[32 + i * 2]; p[2] = s[32 + i * 2 + 1]; } }
			s += 64; continue;
		}
		if (fmt == GX_TF_CMPR) {
			for (int sb = 0; sb < 4; sb++) {
				int ox = bx + (sb & 1) * 4, oy = by + (sb >> 1) * 4;
				uint16_t c0 = be16(s), c1 = be16(s + 2); uint8_t pal[4][4];
				rgb565(c0, pal[0]); rgb565(c1, pal[1]);
				if (c0 > c1) { for (int k = 0; k < 3; k++) { pal[2][k] = (uint8_t)((2 * pal[0][k] + pal[1][k]) / 3); pal[3][k] = (uint8_t)((pal[0][k] + 2 * pal[1][k]) / 3); } pal[2][3] = pal[3][3] = 255; }
				else { for (int k = 0; k < 3; k++) pal[2][k] = (uint8_t)((pal[0][k] + pal[1][k]) / 2); pal[2][3] = 255; memset(pal[3], 0, 4); }
				for (int y = 0; y < 4; y++) { uint8_t row = s[4 + y]; for (int x = 0; x < 4; x++) { int ix = (row >> (6 - 2 * x)) & 3; if (ox + x < w && oy + y < h) memcpy(PX(ox + x, oy + y), pal[ix], 4); } }
				s += 8;
			}
			continue;
		}
		for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) {
			int X = bx + x, Y = by + y; uint8_t px[4] = {0, 0, 0, 255};
			switch (fmt) {
			case GX_TF_I4: { uint8_t v = s[(y * bw + x) / 2]; v = (x & 1) ? (v & 15) * 17 : (v >> 4) * 17; px[0] = px[1] = px[2] = px[3] = v; break; }
			case GX_TF_I8: px[0] = px[1] = px[2] = px[3] = s[y * bw + x]; break;
			case GX_TF_IA4: { uint8_t v = s[y * bw + x]; px[3] = (v >> 4) * 17; px[0] = px[1] = px[2] = (v & 15) * 17; break; }
			case GX_TF_IA8: px[3] = s[(y * bw + x) * 2]; px[0] = px[1] = px[2] = s[(y * bw + x) * 2 + 1]; break;
			case GX_TF_RGB565: rgb565(be16(s + (y * bw + x) * 2), px); break;
			case GX_TF_RGB5A3: rgb5a3(be16(s + (y * bw + x) * 2), px); break;
			}
			if (X < w && Y < h) memcpy(PX(X, Y), px, 4);
		}
		s += fmt == GX_TF_I4 ? 32 : (fmt == GX_TF_I8 || fmt == GX_TF_IA4) ? 32 : 32;
	}
#undef PX
	TexCache *t = calloc(1, sizeof *t); t->img = img; t->w = w; t->h = h; t->fmt = fmt; t->rgba = o; t->next = tcache; tcache = t;
	return o;
}
void pcemu_texture_changed(const void *img) {   /* the program rewrote a texture's bytes */
	for (TexCache **p = &tcache; *p;) { if ((*p)->img == img) { TexCache *d = *p; *p = d->next; free(d->rgba); free(d); } else p = &(*p)->next; }
}
static int wrap(int i, int n, int mode) {
	if (mode == GX_REPEAT) { i %= n; return i < 0 ? i + n : i; }
	if (mode == GX_MIRROR) { int p = n * 2; i %= p; if (i < 0) i += p; return i < n ? i : p - 1 - i; }
	return i < 0 ? 0 : i >= n ? n - 1 : i;
}
static void sample(int map, float s, float t, float *out) {
	Tex *tx = &texmap[map];
	if (!tx->img) { out[0] = out[1] = out[2] = out[3] = 1; return; }
	uint8_t *d = decode(tx->img, tx->w, tx->h, tx->fmt);
	float fx = s * tx->w - .5f, fy = t * tx->h - .5f;
	if (tx->filt == GX_NEAR) {
		int x = wrap((int)floorf(fx + .5f), tx->w, tx->ws), y = wrap((int)floorf(fy + .5f), tx->h, tx->wt);
		const uint8_t *p = d + ((size_t)y * tx->w + x) * 4; for (int k = 0; k < 4; k++) out[k] = p[k] / 255.f; return;
	}
	int x0 = (int)floorf(fx), y0 = (int)floorf(fy); float ax = fx - x0, ay = fy - y0;
	int xs[2] = { wrap(x0, tx->w, tx->ws), wrap(x0 + 1, tx->w, tx->ws) }, ys[2] = { wrap(y0, tx->h, tx->wt), wrap(y0 + 1, tx->h, tx->wt) };
	for (int k = 0; k < 4; k++) {
		float a = d[((size_t)ys[0] * tx->w + xs[0]) * 4 + k], b = d[((size_t)ys[0] * tx->w + xs[1]) * 4 + k];
		float c = d[((size_t)ys[1] * tx->w + xs[0]) * 4 + k], e = d[((size_t)ys[1] * tx->w + xs[1]) * 4 + k];
		out[k] = ((a * (1 - ax) + b * ax) * (1 - ay) + (c * (1 - ax) + e * ax) * ay) / 255.f;
	}
}

/* ------------------------------------------------------------------ fragments */
static int zcmp(int f, float a, float b) {
	switch (f) { case GX_NEVER: return 0; case GX_LESS: return a < b; case GX_EQUAL: return a == b; case GX_LEQUAL: return a <= b;
	case GX_GREATER: return a > b; case GX_NEQUAL: return a != b; case GX_GEQUAL: return a >= b; default: return 1; }
}
static void kcolor(int sel, float *o, int alpha) {
	if (sel <= 7) { float v = (8 - sel) / 8.f; o[0] = o[1] = o[2] = o[3] = v; return; }
	if (sel >= 0x0c && sel <= 0x0f) { memcpy(o, kreg[sel - 0x0c], 16); return; }
	int r = (sel - 0x10) & 3, comp = (sel - 0x10) >> 2; float v = kreg[r][comp]; o[0] = o[1] = o[2] = o[3] = v; (void)alpha;
}
static void tev_run(const float *ras0, const float *ras1, const float tex[8][2], float *out) {
	float reg[4][4]; memcpy(reg, tevreg, sizeof reg);
	for (int st = 0; st < ntev; st++) {
		Stage *S = &tev[st];
		float tc[4] = {1, 1, 1, 1}, rc[4] = {0, 0, 0, 0}, kc[4], ka[4];
		if (S->tm != GX_TEXMAP_NULL && S->tc != GX_TEXCOORDNULL) {
			float su = tex[S->tc & 7][0], sv = tex[S->tc & 7][1];
			/* an indirect stage: look up the offset texture, bias it, through the matrix, in texels */
			if (S->ind >= 0 && S->ind < nind && S->imtx > 0) {
				int is = S->ind; float it[4];
				float iu = tex[ind_tc[is] & 7][0] / (float)(1 << ind_ss[is]), iv = tex[ind_tc[is] & 7][1] / (float)(1 << ind_st[is]);
				sample(ind_tm[is] & 7, iu, iv, it);
				/* (the hardware's S, T, U are the texel's A, B, G) */
				float v3[3] = { it[3] * 255, it[2] * 255, it[1] * 255 };
				if (S->ibias & 1) v3[0] -= 128; if (S->ibias & 2) v3[1] -= 128; if (S->ibias & 4) v3[2] -= 128;
				int mi = (S->imtx - 1) % 4; if (mi < 3) {
					float k = ldexpf(1, ind_exp[mi]);
					float du = (ind_m[mi][0][0] * v3[0] + ind_m[mi][0][1] * v3[1] + ind_m[mi][0][2] * v3[2]) * k;
					float dv = (ind_m[mi][1][0] * v3[0] + ind_m[mi][1][1] * v3[1] + ind_m[mi][1][2] * v3[2]) * k;
					Tex *T = &texmap[S->tm & 7];
					if (T->w && T->h) { su += du / T->w; sv += dv / T->h; }
				}
			}
			sample(S->tm & 7, su, sv, tc);
		}
		if (S->ch == GX_COLOR0A0 || S->ch == GX_COLOR0) memcpy(rc, ras0, 16);
		else if (S->ch == GX_COLOR1A1 || S->ch == GX_COLOR1) memcpy(rc, ras1, 16);
		kcolor(S->ksel, kc, 0); kcolor(S->kasel, ka, 1);
		float in[4][3], ain[4];
		int cs[4] = { S->ca, S->cb, S->cc, S->cd }, as[4] = { S->aa, S->ab, S->ac, S->ad };
		for (int i = 0; i < 4; i++) {
			float *v = in[i];
			switch (cs[i]) {
			case GX_CC_CPREV: memcpy(v, reg[0], 12); break; case GX_CC_APREV: v[0] = v[1] = v[2] = reg[0][3]; break;
			case GX_CC_C0: memcpy(v, reg[1], 12); break; case GX_CC_A0: v[0] = v[1] = v[2] = reg[1][3]; break;
			case GX_CC_C1: memcpy(v, reg[2], 12); break; case GX_CC_A1: v[0] = v[1] = v[2] = reg[2][3]; break;
			case GX_CC_C2: memcpy(v, reg[3], 12); break; case GX_CC_A2: v[0] = v[1] = v[2] = reg[3][3]; break;
			case GX_CC_TEXC: memcpy(v, tc, 12); break; case GX_CC_TEXA: v[0] = v[1] = v[2] = tc[3]; break;
			case GX_CC_RASC: memcpy(v, rc, 12); break; case GX_CC_RASA: v[0] = v[1] = v[2] = rc[3]; break;
			case GX_CC_ONE: v[0] = v[1] = v[2] = 1; break; case GX_CC_HALF: v[0] = v[1] = v[2] = .5f; break;
			case GX_CC_KONST: memcpy(v, kc, 12); break; default: v[0] = v[1] = v[2] = 0;
			}
			switch (as[i]) {
			case GX_CA_APREV: ain[i] = reg[0][3]; break; case GX_CA_A0: ain[i] = reg[1][3]; break; case GX_CA_A1: ain[i] = reg[2][3]; break;
			case GX_CA_A2: ain[i] = reg[3][3]; break; case GX_CA_TEXA: ain[i] = tc[3]; break; case GX_CA_RASA: ain[i] = rc[3]; break;
			case GX_CA_KONST: ain[i] = ka[3]; break; default: ain[i] = 0;
			}
		}
		static const float scl[4] = {1, 2, 4, .5f}, bias[3] = {0, .5f, -.5f};
		float res[4];
		for (int k = 0; k < 3; k++) {
			float l = in[0][k] * (1 - in[2][k]) + in[1][k] * in[2][k];
			float r = (S->cop == GX_TEV_SUB ? in[3][k] - l : in[3][k] + l) + bias[S->cbias];
			r *= scl[S->cscale]; res[k] = S->cclamp ? clamp01(r) : r;
		}
		{
			float l = ain[0] * (1 - ain[2]) + ain[1] * ain[2];
			float r = (S->aop == GX_TEV_SUB ? ain[3] - l : ain[3] + l) + bias[S->abias];
			r *= scl[S->ascale]; res[3] = S->aclamp ? clamp01(r) : r;
		}
		memcpy(reg[S->cout & 3], res, 12); reg[S->aout & 3][3] = res[3];
	}
	memcpy(out, reg[0], 16);
}
static int acomp(int f, float a, int ref) { return zcmp(f, a * 255.f, (float)ref); }
static float blendf(int f, const float *s, const float *d, int k) {
	switch (f) { case GX_BL_ZERO: return 0; case GX_BL_ONE: return 1; case GX_BL_SRCCLR: return s[k]; case GX_BL_INVSRCCLR: return 1 - s[k];
	case GX_BL_SRCALPHA: return s[3]; case GX_BL_INVSRCALPHA: return 1 - s[3]; case GX_BL_DSTALPHA: return d[3]; case GX_BL_INVDSTALPHA: return 1 - d[3]; }
	return 1;
}
static void fragment(int x, int y, float z, float eyez, const float *c0, const float *c1, const float tex[8][2]) {
	if (x < sc_x0 || y < sc_y0 || x >= sc_x1 || y >= sc_y1 || x >= EW || y >= EH || x < 0 || y < 0) return;
	if (z_en && !zcmp(z_func, z, zbuf[y][x])) return;
	float c[4]; tev_run(c0, c1, tex, c);
	int p0 = acomp(ac_c0, c[3], ac_r0), p1 = acomp(ac_c1, c[3], ac_r1);
	int pass = ac_op == GX_AOP_AND ? p0 && p1 : ac_op == GX_AOP_OR ? p0 || p1 : ac_op == GX_AOP_XOR ? p0 != p1 : p0 == p1;
	if (!pass) return;
	if (fog_type != GX_FOG_NONE) {
		float d = -eyez, t = (fog_e > fog_s) ? clamp01((d - fog_s) / (fog_e - fog_s)) : 0;
		if (fog_type == GX_FOG_EXP || fog_type == GX_FOG_PERSP_EXP) t = 1 - expf(-8 * t);
		else if (fog_type == GX_FOG_EXP2) t = 1 - expf(-8 * t * 8 * t);
		for (int k = 0; k < 3; k++) c[k] = c[k] * (1 - t) + (&fog_c.r)[k] / 255.f * t;
	}
	float *d = efb[y][x];
	if (bm_type == GX_BM_BLEND) {
		float o[4];
		for (int k = 0; k < 4; k++) o[k] = clamp01(c[k] * blendf(bm_src, c, d, k) + d[k] * blendf(bm_dst, c, d, k));
		memcpy(c, o, sizeof o);
	} else if (bm_type == GX_BM_SUBTRACT) for (int k = 0; k < 4; k++) c[k] = clamp01(d[k] - c[k]);
	if (cupd) { d[0] = clamp01(c[0]); d[1] = clamp01(c[1]); d[2] = clamp01(c[2]); }
	if (aupd) d[3] = clamp01(c[3]);
	if (z_en && z_upd) zbuf[y][x] = z;
}
typedef struct { float x, y, z, iw, eyez; float col[2][4]; float tex[8][2]; } SV;
static void to_screen(const OV *o, SV *s) {
	float w = o->clip[3]; if (fabsf(w) < 1e-9f) w = 1e-9f;
	float nx = o->clip[0] / w, ny = o->clip[1] / w, nz = o->clip[2] / w;
	s->x = vp_x + vp_w * .5f * (1 + nx); s->y = vp_y + vp_h * .5f * (1 - ny);
	s->z = vp_n + (vp_f - vp_n) * (nz + 1);   /* GX's depth runs -1 (near) .. 0 (far) */
	s->iw = 1 / w; s->eyez = o->eyez;
	memcpy(s->col, o->col, sizeof s->col); memcpy(s->tex, o->tex, sizeof s->tex);
}
int pcemu_fast;   /* testhost: skip drawing while it fast-forwards to a phase */
static void raster_tri(const SV *a, const SV *b, const SV *c) {
	if (pcemu_fast) return;
	float area = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y);
	if (fabsf(area) < 1e-9f) return;
	/* GX: front faces are clockwise on screen */
	if (cull_mode == GX_CULL_ALL) return;
	if (cull_mode == GX_CULL_BACK && area < 0) return;
	if (cull_mode == GX_CULL_FRONT && area > 0) return;
	int x0 = (int)floorf(fminf(a->x, fminf(b->x, c->x))), x1 = (int)ceilf(fmaxf(a->x, fmaxf(b->x, c->x)));
	int y0 = (int)floorf(fminf(a->y, fminf(b->y, c->y))), y1 = (int)ceilf(fmaxf(a->y, fmaxf(b->y, c->y)));
	if (x0 < sc_x0) x0 = sc_x0; if (y0 < sc_y0) y0 = sc_y0; if (x1 > sc_x1) x1 = sc_x1; if (y1 > sc_y1) y1 = sc_y1;
	if (x1 > EW) x1 = EW; if (y1 > EH) y1 = EH;
	for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) {
		float px = x + .5f, py = y + .5f;
		float w0 = ((b->x - px) * (c->y - py) - (c->x - px) * (b->y - py)) / area;
		float w1 = ((c->x - px) * (a->y - py) - (a->x - px) * (c->y - py)) / area;
		float w2 = 1 - w0 - w1;
		if (w0 < -1e-6f || w1 < -1e-6f || w2 < -1e-6f) continue;
		float z = w0 * a->z + w1 * b->z + w2 * c->z;
		float iw = w0 * a->iw + w1 * b->iw + w2 * c->iw;
		float p0 = w0 * a->iw / iw, p1 = w1 * b->iw / iw, p2 = w2 * c->iw / iw;   /* perspective-correct weights */
		float c0[4], c1[4], tx[8][2];
		for (int k = 0; k < 4; k++) { c0[k] = p0 * a->col[0][k] + p1 * b->col[0][k] + p2 * c->col[0][k]; c1[k] = p0 * a->col[1][k] + p1 * b->col[1][k] + p2 * c->col[1][k]; }
		for (int t = 0; t < ntexgens; t++) for (int k = 0; k < 2; k++) tx[t][k] = p0 * a->tex[t][k] + p1 * b->tex[t][k] + p2 * c->tex[t][k];
		float ez = p0 * a->eyez + p1 * b->eyez + p2 * c->eyez;
		fragment(x, y, z, ez, c0, c1, tx);
	}
}
static void lerp_ov(const OV *a, const OV *b, float t, OV *o) {
	for (int k = 0; k < 4; k++) o->clip[k] = a->clip[k] + (b->clip[k] - a->clip[k]) * t;
	for (int c = 0; c < 2; c++) for (int k = 0; k < 4; k++) o->col[c][k] = a->col[c][k] + (b->col[c][k] - a->col[c][k]) * t;
	for (int x = 0; x < 8; x++) for (int k = 0; k < 2; k++) o->tex[x][k] = a->tex[x][k] + (b->tex[x][k] - a->tex[x][k]) * t;
	o->eyez = a->eyez + (b->eyez - a->eyez) * t;
}
static void draw_tri(const OV *a, const OV *b, const OV *c) {
	/* clip against the near plane (z > -w is behind GX's near plane at z = -w) */
	const OV *in[3] = {a, b, c}; OV poly[6]; int n = 0;
	for (int i = 0; i < 3; i++) {
		const OV *p = in[i], *q = in[(i + 1) % 3];
		float dp = p->clip[3] + p->clip[2], dq = q->clip[3] + q->clip[2];   /* >= 0 inside */
		if (dp >= 0) poly[n++] = *p;
		if ((dp >= 0) != (dq >= 0)) { lerp_ov(p, q, dp / (dp - dq), &poly[n]); n++; }
	}
	if (n < 3) return;
	SV s[6]; for (int i = 0; i < n; i++) to_screen(&poly[i], &s[i]);
	for (int i = 1; i + 1 < n; i++) raster_tri(&s[0], &s[i], &s[i + 1]);
}
static void draw_line(const OV *a, const OV *b) {
	SV p, q; to_screen(a, &p); to_screen(b, &q);
	int n = (int)fmaxf(fabsf(q.x - p.x), fabsf(q.y - p.y)) + 1;
	for (int i = 0; i <= n; i++) {
		float t = (float)i / n, tx[8][2], c0[4], c1[4];
		for (int k = 0; k < 4; k++) { c0[k] = p.col[0][k] + (q.col[0][k] - p.col[0][k]) * t; c1[k] = p.col[1][k] + (q.col[1][k] - p.col[1][k]) * t; }
		for (int x = 0; x < 8; x++) for (int k = 0; k < 2; k++) tx[x][k] = p.tex[x][k] + (q.tex[x][k] - p.tex[x][k]) * t;
		fragment((int)(p.x + (q.x - p.x) * t), (int)(p.y + (q.y - p.y) * t), p.z + (q.z - p.z) * t, p.eyez, c0, c1, tx);
	}
}
static void flush_prim(void) {
	int n = npv;
	switch (prim) {
	case GX_QUADS: for (int i = 0; i + 3 < n; i += 4) { draw_tri(&pv[i], &pv[i + 1], &pv[i + 2]); draw_tri(&pv[i], &pv[i + 2], &pv[i + 3]); } break;
	case GX_TRIANGLES: for (int i = 0; i + 2 < n; i += 3) draw_tri(&pv[i], &pv[i + 1], &pv[i + 2]); break;
	case GX_TRIANGLESTRIP: for (int i = 0; i + 2 < n; i++) { if (i & 1) draw_tri(&pv[i + 1], &pv[i], &pv[i + 2]); else draw_tri(&pv[i], &pv[i + 1], &pv[i + 2]); } break;
	case GX_TRIANGLEFAN: for (int i = 1; i + 1 < n; i++) draw_tri(&pv[0], &pv[i], &pv[i + 1]); break;
	case GX_LINES: for (int i = 0; i + 1 < n; i += 2) draw_line(&pv[i], &pv[i + 1]); break;
	case GX_LINESTRIP: for (int i = 0; i + 1 < n; i++) draw_line(&pv[i], &pv[i + 1]); break;
	default: break;
	}
	npv = 0;
}

/* ------------------------------------------------------------------ display lists */
/* A list made with GX_BeginDispList keeps a pointer to the recorded calls in its first bytes. */
typedef struct { uint8_t *b; size_t n, cap; } Rec;
static Rec *rec; static void *rec_list;
/* the bytes the same calls take in a real display list (the indexed and matrix-index ones,
 * which are what our lists hold), so a list too small for its contents is caught here */
static size_t dl_real, dl_cap;
#define DLB(n) do { if (rec) dl_real += (n); } while (0)
static void rec_put(const void *p, size_t n) {
	if (!rec) return;
	if (rec->n + n > rec->cap) { rec->cap = (rec->n + n) * 2 + 256; rec->b = realloc(rec->b, rec->cap); }
	memcpy(rec->b + rec->n, p, n); rec->n += n;
}
enum { OP_BEGIN = 1, OP_POS, OP_NRM, OP_CLR, OP_TEX, OP_END, OP_PIDX, OP_NIDX, OP_CIDX, OP_TIDX, OP_MIDX };
#define REC(op, ...) do { if (rec) { uint8_t o = op; rec_put(&o, 1); float rec_args_[] = {__VA_ARGS__}; rec_put(rec_args_, sizeof rec_args_); return; } } while (0)

/* ------------------------------------------------------------------ attribute input */
static void attr_fetch_pos(const u8 *p, AttrFmt f, float *o) {
	int n = f.cnt == GX_POS_XY ? 2 : 3; float sc = 1.f / (1 << f.frac);
	for (int i = 0; i < n; i++) {
		switch (f.type) {
		case GX_F32: { uint32_t u = (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; float x; memcpy(&x, &u, 4); o[i] = x; p += 4; break; }
		case GX_S16: o[i] = (int16_t)be16(p) * sc; p += 2; break; case GX_U16: o[i] = be16(p) * sc; p += 2; break;
		case GX_S8: o[i] = (int8_t)*p * sc; p++; break; default: o[i] = *p * sc; p++;
		}
	}
	if (n == 2) o[2] = 0;
}
static int clr_slot, tex_slot;
static void set_pos(float x, float y, float z) { emit_vertex(); memset(&cv, 0, sizeof cv); clr_slot = 0; tex_slot = 0; cv.pos[0] = x; cv.pos[1] = y; cv.pos[2] = z; cv.clr[0][3] = cv.clr[1][3] = 1; have_v = 1; }
void GX_Begin(u8 p, u8 fmt, u16 n) {
	DLB(3);
	prim_fmt = fmt;   /* also while recording: direct s16/s8 values are scaled by this format's fractions as they are recorded */
	REC(OP_BEGIN, p, fmt, n);
	prim = p; prim_fmt = fmt; prim_n = n; npv = 0; have_v = 0; clr_slot = 0;
}
void GX_End(void) {
	if (rec) { uint8_t o = OP_END; rec_put(&o, 1); return; }
	emit_vertex(); flush_prim();
}
void GX_Position3f32(f32 x, f32 y, f32 z) { REC(OP_POS, x, y, z); set_pos(x, y, z); clr_slot = 0; }
void GX_Position2f32(f32 x, f32 y) { GX_Position3f32(x, y, 0); }
void GX_Position3s16(s16 x, s16 y, s16 z) { float s = 1.f / (1 << vfmt[prim_fmt][GX_VA_POS].frac); GX_Position3f32(x * s, y * s, z * s); }
void GX_Position3u16(u16 x, u16 y, u16 z) { float s = 1.f / (1 << vfmt[prim_fmt][GX_VA_POS].frac); GX_Position3f32(x * s, y * s, z * s); }
void GX_Position3s8(s8 x, s8 y, s8 z) { float s = 1.f / (1 << vfmt[prim_fmt][GX_VA_POS].frac); GX_Position3f32(x * s, y * s, z * s); }
void GX_Position3u8(u8 x, u8 y, u8 z) { float s = 1.f / (1 << vfmt[prim_fmt][GX_VA_POS].frac); GX_Position3f32(x * s, y * s, z * s); }
void GX_Position2s16(s16 x, s16 y) { GX_Position3s16(x, y, 0); }
void GX_Position2u16(u16 x, u16 y) { GX_Position3u16(x, y, 0); }
void GX_Position2s8(s8 x, s8 y) { GX_Position3s8(x, y, 0); }
void GX_Position2u8(u8 x, u8 y) { GX_Position3u8(x, y, 0); }
static void pos_index(int i) {
	if (rec) { uint8_t o = OP_PIDX; rec_put(&o, 1); float a = (float)i; rec_put(&a, 4); return; }
	float p[3]; attr_fetch_pos(arr_base[GX_VA_POS] + (size_t)i * arr_stride[GX_VA_POS], vfmt[prim_fmt][GX_VA_POS], p);
	set_pos(p[0], p[1], p[2]); clr_slot = 0;
}
void GX_Position1x16(u16 i) { DLB(2); pos_index(i); }
void GX_Position1x8(u8 i) { DLB(1); pos_index(i); }
void GX_Normal3f32(f32 x, f32 y, f32 z) { REC(OP_NRM, x, y, z); cv.nrm[0] = x; cv.nrm[1] = y; cv.nrm[2] = z; cv.has_nrm = 1; }
void GX_Normal3s16(s16 x, s16 y, s16 z) { GX_Normal3f32(x / 16384.f, y / 16384.f, z / 16384.f); }
void GX_Normal3s8(s8 x, s8 y, s8 z) { GX_Normal3f32(x / 64.f, y / 64.f, z / 64.f); }
static void nrm_index(int i) {
	if (rec) { uint8_t o = OP_NIDX; rec_put(&o, 1); float a = (float)i; rec_put(&a, 4); return; }
	const u8 *p = arr_base[GX_VA_NRM] + (size_t)i * arr_stride[GX_VA_NRM]; AttrFmt f = vfmt[prim_fmt][GX_VA_NRM];
	if (f.type == GX_F32) { float o[3]; AttrFmt g = { GX_POS_XYZ, GX_F32, 0 }; attr_fetch_pos(p, g, o); cv.nrm[0] = o[0]; cv.nrm[1] = o[1]; cv.nrm[2] = o[2]; }
	else if (f.type == GX_S16) { cv.nrm[0] = (int16_t)be16(p) / 16384.f; cv.nrm[1] = (int16_t)be16(p + 2) / 16384.f; cv.nrm[2] = (int16_t)be16(p + 4) / 16384.f; }
	else { cv.nrm[0] = (int8_t)p[0] / 64.f; cv.nrm[1] = (int8_t)p[1] / 64.f; cv.nrm[2] = (int8_t)p[2] / 64.f; }
	cv.has_nrm = 1;
}
void GX_Normal1x16(u16 i) { DLB(2); nrm_index(i); }
void GX_Normal1x8(u8 i) { DLB(1); nrm_index(i); }
void GX_Color4u8(u8 r, u8 g, u8 b, u8 a) {
	REC(OP_CLR, r, g, b, a);
	int s = clr_slot > 1 ? 1 : clr_slot; clr_slot++;
	cv.clr[s][0] = r / 255.f; cv.clr[s][1] = g / 255.f; cv.clr[s][2] = b / 255.f; cv.clr[s][3] = a / 255.f;
}
void GX_Color3u8(u8 r, u8 g, u8 b) { GX_Color4u8(r, g, b, 255); }
void GX_Color3f32(f32 r, f32 g, f32 b) { GX_Color4u8((u8)(r * 255), (u8)(g * 255), (u8)(b * 255), 255); }
void GX_Color1u32(u32 c) { GX_Color4u8(c >> 24, c >> 16, c >> 8, c); }
void GX_Color1u16(u16 c) { uint8_t o[4]; rgb565(c, o); GX_Color4u8(o[0], o[1], o[2], o[3]); }
static void clr_index(int i) {
	if (rec) { uint8_t o = OP_CIDX; rec_put(&o, 1); float a = (float)i; rec_put(&a, 4); return; }
	int attr = clr_slot ? GX_VA_CLR1 : GX_VA_CLR0;
	const u8 *p = arr_base[attr] + (size_t)i * arr_stride[attr]; AttrFmt f = vfmt[prim_fmt][attr];
	if (f.type == GX_RGBA8) GX_Color4u8(p[0], p[1], p[2], p[3]);
	else if (f.type == GX_RGB8 || f.type == GX_RGBX8) GX_Color4u8(p[0], p[1], p[2], 255);
	else if (f.type == GX_RGB565) GX_Color1u16(be16(p));
	else GX_Color4u8(p[0], p[1], p[2], 255);
}
void GX_Color1x16(u16 i) { DLB(2); clr_index(i); }
void GX_Color1x8(u8 i) { DLB(1); clr_index(i); }
void GX_TexCoord2f32(f32 s, f32 t) {
	REC(OP_TEX, s, t);
	/* texture coordinates come in order TEX0, TEX1... */
	int k = tex_slot; if (k > 7) k = 7; cv.tex[k][0] = s; cv.tex[k][1] = t; tex_slot++;
}
void GX_TexCoord2s16(s16 s, s16 t) { float f = 1.f / (1 << vfmt[prim_fmt][GX_VA_TEX0].frac); GX_TexCoord2f32(s * f, t * f); }
void GX_TexCoord2u16(u16 s, u16 t) { float f = 1.f / (1 << vfmt[prim_fmt][GX_VA_TEX0].frac); GX_TexCoord2f32(s * f, t * f); }
void GX_TexCoord2s8(s8 s, s8 t) { float f = 1.f / (1 << vfmt[prim_fmt][GX_VA_TEX0].frac); GX_TexCoord2f32(s * f, t * f); }
void GX_TexCoord2u8(u8 s, u8 t) { float f = 1.f / (1 << vfmt[prim_fmt][GX_VA_TEX0].frac); GX_TexCoord2f32(s * f, t * f); }
void GX_TexCoord1f32(f32 s) { GX_TexCoord2f32(s, 0); }
void GX_TexCoord1s16(s16 s) { GX_TexCoord2s16(s, 0); }
void GX_TexCoord1u16(u16 s) { GX_TexCoord2u16(s, 0); }
void GX_TexCoord1s8(s8 s) { GX_TexCoord2s8(s, 0); }
void GX_TexCoord1u8(u8 s) { GX_TexCoord2u8(s, 0); }
static void tex_index(int i) {
	if (rec) { uint8_t o = OP_TIDX; rec_put(&o, 1); float a = (float)i; rec_put(&a, 4); return; }
	int attr = GX_VA_TEX0 + (tex_slot > 7 ? 7 : tex_slot);
	const u8 *p = arr_base[attr] + (size_t)i * arr_stride[attr]; AttrFmt f = vfmt[prim_fmt][attr];
	float o[3]; AttrFmt g = { GX_POS_XY, f.type, f.frac }; attr_fetch_pos(p, g, o);
	GX_TexCoord2f32(o[0], o[1]);
}
void GX_TexCoord1x16(u16 i) { DLB(2); tex_index(i); }
void GX_TexCoord1x8(u8 i) { DLB(1); tex_index(i); }
void GX_MatrixIndex1x8(u8 i) { DLB(1); REC(OP_MIDX, i); if (!rec) emit_vertex(); cur_pn = i; }   /* the index belongs to the vertex that follows: finish the one before first */
static void reset_tex_slot(void) { tex_slot = 0; }

void GX_BeginDispList(void *list, u32 size) { rec = calloc(1, sizeof *rec); rec_list = list; dl_real = 0; dl_cap = size; }
u32 GX_EndDispList(void) {
	if (!rec) return 0;
	Rec *r = rec; rec = NULL;
	if (dl_real > dl_cap) { fprintf(stderr, "gxemu: display list overflow: %zu bytes into a %zu-byte list (the GameCube returns 0 and the list is junk)\n", dl_real, dl_cap); abort(); }
	memcpy(rec_list, &r, sizeof r);
	return (u32)(r->n > 32 ? r->n : 32);
}
void GX_CallDispList(const void *list, u32 nbytes) {
	(void)nbytes; Rec *r; memcpy(&r, list, sizeof r);
	if (!r) return;
	const uint8_t *p = r->b, *e = r->b + r->n;
	while (p < e) {
		uint8_t op = *p++; float a[4] = {0};
		int na = op == OP_BEGIN ? 3 : op == OP_POS || op == OP_NRM ? 3 : op == OP_CLR ? 4 : op == OP_TEX ? 2 : op == OP_END ? 0 : 1;
		memcpy(a, p, (size_t)na * 4); p += na * 4;
		switch (op) {
		case OP_BEGIN: GX_Begin((u8)a[0], (u8)a[1], (u16)a[2]); break;
		case OP_POS: GX_Position3f32(a[0], a[1], a[2]); reset_tex_slot(); break;
		case OP_PIDX: pos_index((int)a[0]); reset_tex_slot(); break;
		case OP_NRM: GX_Normal3f32(a[0], a[1], a[2]); break; case OP_NIDX: nrm_index((int)a[0]); break;
		case OP_CLR: GX_Color4u8((u8)a[0], (u8)a[1], (u8)a[2], (u8)a[3]); break; case OP_CIDX: clr_index((int)a[0]); break;
		case OP_TEX: GX_TexCoord2f32(a[0], a[1]); break; case OP_TIDX: tex_index((int)a[0]); break;
		case OP_MIDX: GX_MatrixIndex1x8((u8)a[0]); break;
		case OP_END: GX_End(); break;
		}
	}
}
void GX_FastCallDispList(const void *list, u32 nbytes) { GX_CallDispList(list, nbytes); }
void GX_FastBegin(u8 p, u8 fmt, u16 n) { GX_Begin(p, fmt, n); }

/* ------------------------------------------------------------------ state setters */
void GX_SetVtxDesc(u8 attr, u8 type) { if (attr < GX_VA_MAX_ATTR) vdesc[attr] = type; }
void GX_ClearVtxDesc(void) { memset(vdesc, 0, sizeof vdesc); }
void GX_SetVtxAttrFmt(u8 vtxfmt, u32 attr, u32 comptype, u32 compsize, u32 frac) { if (attr < GX_VA_MAX_ATTR) { vfmt[vtxfmt & 7][attr].cnt = (u8)comptype; vfmt[vtxfmt & 7][attr].type = (u8)compsize; vfmt[vtxfmt & 7][attr].frac = (u8)frac; } }
void GX_SetArray(u32 attr, const void *ptr, u8 stride) { if (attr < GX_VA_MAX_ATTR) { arr_base[attr] = ptr; arr_stride[attr] = stride; } }
void GX_InvVtxCache(void) {}
void GX_LoadProjectionMtx(const Mtx44 mt, u8 type) { memcpy(proj, mt, sizeof proj); proj_type = type; }
void GX_LoadPosMtxImm(const Mtx mt, u32 idx) { memcpy(pmtx[(idx / 3) % 10], mt, sizeof(float) * 12); }
void GX_LoadNrmMtxImm(const Mtx mt, u32 idx) { for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) nmtx[(idx / 3) % 10][r][c] = mt[r][c]; }
void GX_LoadNrmMtxImm3x3(const Mtx33 mt, u32 idx) { memcpy(nmtx[(idx / 3) % 10], mt, sizeof(float) * 9); }
void GX_LoadTexMtxImm(const Mtx mt, u32 idx, u8 type) { (void)type; int i = idx >= GX_TEXMTX0 ? (int)(idx - GX_TEXMTX0) / 3 : 0; memcpy(tmtx[i % 20], mt, sizeof(float) * 12); }
void GX_SetCurrentMtx(u32 mtx) { cur_pn = mtx; }
void GX_SetViewport(f32 x, f32 y, f32 w, f32 h, f32 n, f32 f) { vp_x = x; vp_y = y; vp_w = w; vp_h = h; vp_n = n; vp_f = f; }
void GX_SetScissor(u32 x, u32 y, u32 w, u32 h) { sc_x0 = (int)x; sc_y0 = (int)y; sc_x1 = (int)(x + w); sc_y1 = (int)(y + h); }
void GX_SetCullMode(u8 m) { cull_mode = m; }
void GX_SetZMode(u8 en, u8 f, u8 upd) { z_en = en; z_func = f; z_upd = upd; }
void GX_SetZCompLoc(u8 before) { (void)before; }
void GX_SetBlendMode(u8 type, u8 src, u8 dst, u8 op) { (void)op; bm_type = type; bm_src = src; bm_dst = dst; }
void GX_SetColorUpdate(u8 en) { cupd = en; }
void GX_SetAlphaUpdate(u8 en) { aupd = en; }
void GX_SetAlphaCompare(u8 c0, u8 r0, u8 op, u8 c1, u8 r1) { ac_c0 = c0; ac_r0 = r0; ac_op = op; ac_c1 = c1; ac_r1 = r1; }
void GX_SetNumChans(u8 n) { nchans = n; }
void GX_SetChanCtrl(s32 ch, u8 en, u8 amb, u8 mat, u8 lit, u8 diff, u8 attn) {
	Chan c = { en, amb, mat, lit, diff, attn };
	if (ch == GX_COLOR0 || ch == GX_COLOR0A0) chan[0] = c;
	if (ch == GX_ALPHA0 || ch == GX_COLOR0A0) chan[2] = c;
	if (ch == GX_COLOR1 || ch == GX_COLOR1A1) chan[1] = c;
	if (ch == GX_ALPHA1 || ch == GX_COLOR1A1) chan[3] = c;
}
void GX_SetChanAmbColor(s32 ch, GXColor c) { int i = (ch == GX_COLOR1 || ch == GX_COLOR1A1 || ch == GX_ALPHA1) ? 1 : 0; if (ch == GX_ALPHA0 || ch == GX_ALPHA1) amb_c[i].a = c.a; else if (ch == GX_COLOR0 || ch == GX_COLOR1) { amb_c[i].r = c.r; amb_c[i].g = c.g; amb_c[i].b = c.b; } else amb_c[i] = c; }
void GX_SetChanMatColor(s32 ch, GXColor c) { int i = (ch == GX_COLOR1 || ch == GX_COLOR1A1 || ch == GX_ALPHA1) ? 1 : 0; if (ch == GX_ALPHA0 || ch == GX_ALPHA1) mat_c[i].a = c.a; else if (ch == GX_COLOR0 || ch == GX_COLOR1) { mat_c[i].r = c.r; mat_c[i].g = c.g; mat_c[i].b = c.b; } else mat_c[i] = c; }
typedef union { GXLightObj o; Light l; } LU;
void GX_InitLightPos(GXLightObj *lo, f32 x, f32 y, f32 z) { LU *u = (LU *)lo; u->l.pos[0] = x; u->l.pos[1] = y; u->l.pos[2] = z; }
void GX_InitLightDir(GXLightObj *lo, f32 x, f32 y, f32 z) { LU *u = (LU *)lo; u->l.dir[0] = x; u->l.dir[1] = y; u->l.dir[2] = z; }
void GX_InitLightColor(GXLightObj *lo, GXColor c) { ((LU *)lo)->l.c = c; }
void GX_InitLightAttn(GXLightObj *lo, f32 a0, f32 a1, f32 a2, f32 k0, f32 k1, f32 k2) { Light *l = &((LU *)lo)->l; l->a[0] = a0; l->a[1] = a1; l->a[2] = a2; l->k[0] = k0; l->k[1] = k1; l->k[2] = k2; }
void GX_InitLightAttnA(GXLightObj *lo, f32 a0, f32 a1, f32 a2) { Light *l = &((LU *)lo)->l; l->a[0] = a0; l->a[1] = a1; l->a[2] = a2; }
void GX_InitLightAttnK(GXLightObj *lo, f32 k0, f32 k1, f32 k2) { Light *l = &((LU *)lo)->l; l->k[0] = k0; l->k[1] = k1; l->k[2] = k2; }
void GX_InitLightSpot(GXLightObj *lo, f32 cut, u8 fn) { (void)cut; (void)fn; Light *l = &((LU *)lo)->l; l->a[0] = 1; l->a[1] = 0; l->a[2] = 0; }
void GX_InitLightDistAttn(GXLightObj *lo, f32 rd, f32 rb, u8 fn) { (void)rd; (void)rb; (void)fn; Light *l = &((LU *)lo)->l; l->k[0] = 1; l->k[1] = 0; l->k[2] = 0; }
void GX_InitSpecularDir(GXLightObj *lo, f32 nx, f32 ny, f32 nz) {
	Light *l = &((LU *)lo)->l;
	float h[3] = { -nx, -ny, -nz + 1 }; norm3(h);   /* the half-angle between the light and the viewer (along +z) */
	l->dir[0] = h[0]; l->dir[1] = h[1]; l->dir[2] = h[2];
	l->pos[0] = -nx * 1e18f; l->pos[1] = -ny * 1e18f; l->pos[2] = -nz * 1e18f;
}
void GX_InitSpecularDirHA(GXLightObj *lo, f32 nx, f32 ny, f32 nz, f32 hx, f32 hy, f32 hz) { Light *l = &((LU *)lo)->l; l->dir[0] = hx; l->dir[1] = hy; l->dir[2] = hz; l->pos[0] = -nx * 1e18f; l->pos[1] = -ny * 1e18f; l->pos[2] = -nz * 1e18f; }
void GX_LoadLightObj(const GXLightObj *lo, u8 id) { for (int i = 0; i < 8; i++) if (id & (1 << i)) lights[i] = ((const LU *)lo)->l; }
void GX_SetNumTexGens(u32 n) { ntexgens = (int)n; }
void GX_SetTexCoordGen(u16 tc, u32 type, u32 src, u32 mtx) { if (tc < 8) { tg[tc].type = (int)type; tg[tc].src = (int)src; tg[tc].mtx = (int)mtx; } }
void GX_SetTexCoordGen2(u16 tc, u32 type, u32 src, u32 mtx, u32 norm, u32 pt) { (void)norm; (void)pt; GX_SetTexCoordGen(tc, type, src, mtx); }
typedef struct { const void *img; u16 w, h; u8 fmt, ws, wt, filt; } TexRec;
void GX_InitTexObj(GXTexObj *o, void *img, u16 w, u16 h, u8 fmt, u8 ws, u8 wt, u8 mip) {
	(void)mip; TexRec r = { img, w, h, fmt, ws, wt, GX_LINEAR }; memset(o, 0, sizeof *o); memcpy(o, &r, sizeof r);
}
void GX_InitTexObjLOD(GXTexObj *o, u8 minf, u8 magf, f32 minlod, f32 maxlod, f32 lodbias, u8 biasclamp, u8 edgelod, u8 maxaniso) {
	(void)minf; (void)minlod; (void)maxlod; (void)lodbias; (void)biasclamp; (void)edgelod; (void)maxaniso; TexRec r; memcpy(&r, o, sizeof r); r.filt = magf; memcpy(o, &r, sizeof r);
}
void GX_InitTexObjWrapMode(GXTexObj *o, u8 ws, u8 wt) { TexRec r; memcpy(&r, o, sizeof r); r.ws = ws; r.wt = wt; memcpy(o, &r, sizeof r); }
void GX_InitTexObjFilterMode(GXTexObj *o, u8 minf, u8 magf) { (void)minf; TexRec r; memcpy(&r, o, sizeof r); r.filt = magf; memcpy(o, &r, sizeof r); }
void GX_LoadTexObj(const GXTexObj *o, u8 map) { TexRec r; memcpy(&r, o, sizeof r); if (map < 8) { texmap[map].img = r.img; texmap[map].w = r.w; texmap[map].h = r.h; texmap[map].fmt = r.fmt; texmap[map].ws = r.ws; texmap[map].wt = r.wt; texmap[map].filt = r.filt; } }
void GX_InvalidateTexAll(void) {}
u32 GX_GetTexBufferSize(u16 w, u16 h, u32 fmt, u8 mip, u8 maxlod) {
	(void)mip; (void)maxlod;
	int bpp = fmt == GX_TF_I4 || fmt == GX_TF_CMPR || fmt == GX_TF_CI4 ? 4 : fmt == GX_TF_I8 || fmt == GX_TF_IA4 || fmt == GX_TF_CI8 ? 8 : fmt == GX_TF_RGBA8 ? 32 : 16;
	return (u32)((w + 7) & ~7) * ((h + 7) & ~7) * bpp / 8;
}
void GX_SetNumTevStages(u8 n) { ntev = n; }
void GX_SetTevOrder(u8 st, u8 tc, u32 tm, u8 ch) { tev[st & 15].tc = tc; tev[st & 15].tm = (int)tm; tev[st & 15].ch = ch; }
void GX_SetTevColorIn(u8 st, u8 a, u8 b, u8 c, u8 d) { Stage *s = &tev[st & 15]; s->ca = a; s->cb = b; s->cc = c; s->cd = d; }
void GX_SetTevAlphaIn(u8 st, u8 a, u8 b, u8 c, u8 d) { Stage *s = &tev[st & 15]; s->aa = a; s->ab = b; s->ac = c; s->ad = d; }
void GX_SetTevColorOp(u8 st, u8 op, u8 bias, u8 scale, u8 clamp, u8 out) { Stage *s = &tev[st & 15]; s->cop = op; s->cbias = bias; s->cscale = scale; s->cclamp = clamp; s->cout = out; }
void GX_SetTevAlphaOp(u8 st, u8 op, u8 bias, u8 scale, u8 clamp, u8 out) { Stage *s = &tev[st & 15]; s->aop = op; s->abias = bias; s->ascale = scale; s->aclamp = clamp; s->aout = out; }
void GX_SetTevOp(u8 st, u8 mode) {
	u8 dc = st ? GX_CC_CPREV : GX_CC_RASC, da = st ? GX_CA_APREV : GX_CA_RASA;
	switch (mode) {
	case GX_MODULATE: GX_SetTevColorIn(st, GX_CC_ZERO, GX_CC_TEXC, dc, GX_CC_ZERO); GX_SetTevAlphaIn(st, GX_CA_ZERO, GX_CA_TEXA, da, GX_CA_ZERO); break;
	case GX_DECAL: GX_SetTevColorIn(st, dc, GX_CC_TEXC, GX_CC_TEXA, GX_CC_ZERO); GX_SetTevAlphaIn(st, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, da); break;
	case GX_BLEND: GX_SetTevColorIn(st, dc, GX_CC_ONE, GX_CC_TEXC, GX_CC_ZERO); GX_SetTevAlphaIn(st, GX_CA_ZERO, GX_CA_TEXA, da, GX_CA_ZERO); break;
	case GX_REPLACE: GX_SetTevColorIn(st, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_TEXC); GX_SetTevAlphaIn(st, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_TEXA); break;
	case GX_PASSCLR: GX_SetTevColorIn(st, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, dc); GX_SetTevAlphaIn(st, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, da); break;
	}
	GX_SetTevColorOp(st, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
	GX_SetTevAlphaOp(st, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
}
void GX_SetTevColor(u8 reg, GXColor c) { float *r = tevreg[reg & 3]; r[0] = c.r / 255.f; r[1] = c.g / 255.f; r[2] = c.b / 255.f; r[3] = c.a / 255.f; }
void GX_SetTevKColor(u8 reg, GXColor c) { float *r = kreg[reg & 3]; r[0] = c.r / 255.f; r[1] = c.g / 255.f; r[2] = c.b / 255.f; r[3] = c.a / 255.f; }
void GX_SetTevKColorSel(u8 st, u8 sel) { tev[st & 15].ksel = sel; }
void GX_SetTevKAlphaSel(u8 st, u8 sel) { tev[st & 15].kasel = sel; }
void GX_SetTevSwapMode(u8 st, u8 ras, u8 tex) { (void)st; (void)ras; (void)tex; }
void GX_SetTevDirect(u8 st) { tev[st & 15].ind = -1; tev[st & 15].imtx = 0; }
void GX_SetNumIndStages(u8 n) { nind = n; }
void GX_SetIndTexOrder(u8 is, u8 tc, u8 tm) { ind_tc[is & 3] = tc; ind_tm[is & 3] = tm; }
void GX_SetIndTexCoordScale(u8 is, u8 ss, u8 st) { ind_ss[is & 3] = ss; ind_st[is & 3] = st; }
void GX_SetIndTexMatrix(u8 m, const f32 o[2][3], s8 e) { int i = (m - 1) % 4; if (i < 0 || i > 2) return; memcpy(ind_m[i], o, sizeof ind_m[i]); ind_exp[i] = e; }
void GX_SetTevIndirect(u8 st, u8 is, u8 fmt, u8 bias, u8 mtx, u8 ws, u8 wt, u8 addprev, u8 utclod, u8 a) {
	(void)ws; (void)wt; (void)utclod; (void)a;
	Stage *S = &tev[st & 15]; S->ind = is; S->ifmt = fmt; S->ibias = bias; S->imtx = mtx; S->iaddprev = addprev;
}
void GX_SetTevIndWarp(u8 st, u8 is, u8 signed_off, u8 replace, u8 mtx) {
	GX_SetTevIndirect(st, is, GX_ITF_8, signed_off ? GX_ITB_STU : GX_ITB_NONE, mtx, replace ? 6 : 0, replace ? 6 : 0, 0, 0, 0);
}
void GX_SetFog(u8 type, f32 s, f32 e, f32 n, f32 f, GXColor c) { fog_type = type; fog_s = s; fog_e = e; fog_n = n; fog_f = f; fog_c = c; }
void GX_SetFogRangeAdj(u8 en, u16 c, const GXFogAdjTbl *t) { (void)en; (void)c; (void)t; }
void GX_SetLineWidth(u8 w, u8 fmt) { (void)w; (void)fmt; }
void GX_SetPointSize(u8 w, u8 fmt) { (void)w; (void)fmt; }
void GX_SetDither(u8 d) { (void)d; }
void GX_SetDstAlpha(u8 en, u8 a) { (void)en; (void)a; }
void GX_SetCoPlanar(u8 en) { (void)en; }
void GX_SetClipMode(u8 m) { (void)m; }
void GX_PokeARGB(u16 x, u16 y, GXColor c) { if (x < EW && y < EH) { efb[y][x][0] = c.r / 255.f; efb[y][x][1] = c.g / 255.f; efb[y][x][2] = c.b / 255.f; efb[y][x][3] = c.a / 255.f; } }

/* ------------------------------------------------------------------ setup and the copy to the TV */
GXFifoObj *GX_Init(void *base, u32 size) { (void)base; (void)size; static GXFifoObj f; for (int i = 0; i < 16; i++) { tev[i].ind = -1; tev[i].imtx = 0; } for (int i = 0; i < 10; i++) { guMtxIdentity(pmtx[i]); for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) nmtx[i][r][c] = r == c; } GX_SetTevOp(0, GX_PASSCLR); return &f; }
void GX_SetCopyClear(GXColor c, u32 z) { clear_c = c; clear_z = z; }
void GX_SetPixelFmt(u8 pix, u8 z) { (void)pix; (void)z; }
f32 GX_GetYScaleFactor(u16 efbh_, u16 xfbh) { return (f32)xfbh / efbh_; }
u32 GX_SetDispCopyYScale(f32 s) { return (u32)(efbh * s); }
void GX_SetDispCopySrc(u16 l, u16 t, u16 w, u16 h) { (void)l; (void)t; fbw = w; efbh = h; }
void GX_SetDispCopyDst(u16 w, u16 h) { (void)w; (void)h; }
void GX_SetCopyFilter(u8 aa, const u8 sp[12][2], u8 vf, const u8 *vfilter) { (void)aa; (void)sp; (void)vf; (void)vfilter; }
void GX_SetFieldMode(u8 f, u8 half) { (void)f; (void)half; }
void GX_SetDispCopyGamma(u8 g) { (void)g; }
static void clear_efb(void) {
	for (int y = 0; y < EH; y++) for (int x = 0; x < EW; x++) { efb[y][x][0] = clear_c.r / 255.f; efb[y][x][1] = clear_c.g / 255.f; efb[y][x][2] = clear_c.b / 255.f; efb[y][x][3] = clear_c.a / 255.f; zbuf[y][x] = (clear_z & 0xffffff) / 16777215.f; }
}
void GX_CopyDisp(void *dest, u8 clear) {
	(void)dest;
	for (int y = 0; y < EH; y++) for (int x = 0; x < EW; x++) for (int k = 0; k < 3; k++) disp[y][x][k] = (uint8_t)(clamp01(efb[y][x][k]) * 255 + .5f);
	if (clear) clear_efb();
}
/* render-to-texture: a part of the EFB into a texture, in the GX layout (box-filtered to half size with mip) */
static int tc_l, tc_t, tc_w, tc_h, tc_dw, tc_dh; static u32 tc_fmt; static int tc_mip;
void GX_SetTexCopySrc(u16 l, u16 t, u16 w, u16 h) { tc_l = l; tc_t = t; tc_w = w; tc_h = h; }
void GX_SetTexCopyDst(u16 w, u16 h, u32 fmt, u8 mip) { tc_dw = w; tc_dh = h; tc_fmt = fmt; tc_mip = mip; }
void GX_CopyTex(void *dest, u8 clear) {
	int W = tc_dw, H = tc_dh, f = tc_mip ? 2 : 1;
	uint8_t *o = dest;
	int fmt = (int)tc_fmt;
	int bw = 4, bh = 4, bpp = 2;
	if (fmt == GX_TF_I8 || fmt == GX_CTF_R8 || fmt == GX_CTF_G8 || fmt == GX_CTF_B8 || fmt == GX_CTF_A8) { bw = 8; bh = 4; bpp = 1; }
	else if (fmt == GX_TF_RGBA8) { bpp = 4; }
	#define PIX(x, y, k) ({ float a_ = 0; for (int dy_ = 0; dy_ < f; dy_++) for (int dx_ = 0; dx_ < f; dx_++) { int X_ = tc_l + (x) * f + dx_, Y_ = tc_t + (y) * f + dy_; if (X_ >= 0 && X_ < EW && Y_ >= 0 && Y_ < EH) a_ += efb[Y_][X_][k]; } (uint8_t)(clamp01(a_ / (f * f)) * 255 + .5f); })
	for (int ty = 0; ty < H; ty += bh) for (int tx = 0; tx < W; tx += bw) {
		if (bpp == 4) {
			for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) { *o++ = PIX(tx + x, ty + y, 3); *o++ = PIX(tx + x, ty + y, 0); }
			for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) { *o++ = PIX(tx + x, ty + y, 1); *o++ = PIX(tx + x, ty + y, 2); }
			continue;
		}
		for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) {
			if (bpp == 1) {
				int k = fmt == GX_CTF_G8 ? 1 : fmt == GX_CTF_B8 ? 2 : fmt == GX_CTF_A8 ? 3 : 0;
				if (fmt == GX_TF_I8) { float yv = (PIX(tx + x, ty + y, 0) * .257f + PIX(tx + x, ty + y, 1) * .504f + PIX(tx + x, ty + y, 2) * .098f) + 16; *o++ = (uint8_t)(yv > 255 ? 255 : yv); }
				else *o++ = PIX(tx + x, ty + y, k);
			} else {
				uint16_t c = (uint16_t)((PIX(tx + x, ty + y, 0) >> 3) << 11 | (PIX(tx + x, ty + y, 1) >> 2) << 5 | PIX(tx + x, ty + y, 2) >> 3);
				*o++ = (uint8_t)(c >> 8); *o++ = (uint8_t)c;
			}
		}
	}
	#undef PIX
	pcemu_texture_changed(dest);
	if (clear) for (int y = tc_t; y < tc_t + tc_h && y < EH; y++) for (int x = tc_l; x < tc_l + tc_w && x < EW; x++) {
		efb[y][x][0] = clear_c.r / 255.f; efb[y][x][1] = clear_c.g / 255.f; efb[y][x][2] = clear_c.b / 255.f; efb[y][x][3] = clear_c.a / 255.f; zbuf[y][x] = (clear_z & 0xffffff) / 16777215.f;
	}
}
void GX_DrawDone(void) {}
void GX_Flush(void) {}
void GX_AbortFrame(void) {}
static GXDrawDoneCallback dd_cb;
GXDrawDoneCallback GX_SetDrawDoneCallback(GXDrawDoneCallback cb) { GXDrawDoneCallback o = dd_cb; dd_cb = cb; return o; }
void GX_SetDrawDone(void) { if (dd_cb) dd_cb(); }   /* the emulator draws at once, so the frame is done */
void GX_WaitDrawDone(void) {}
void GX_InvalidateTexRegion(const GXTexRegion *r) { (void)r; }
void GX_SetMisc(u32 t, u32 v) { (void)t; (void)v; }

/* the picture the TV shows, w x 480 (16:9 is stretched back out from 640, as the TV does) */
int pcemu_save_ppm(const char *path, int wide) {
	FILE *f = fopen(path, "wb"); if (!f) return 0;
	int W = wide ? 854 : 640;
	fprintf(f, "P6\n%d %d\n255\n", W, 480);
	for (int y = 0; y < 480; y++) for (int x = 0; x < W; x++) { int sx = x * 640 / W; fwrite(disp[y][sx], 1, 3, f); }
	fclose(f); return 1;
}
const uint8_t *pcemu_display(void) { return &disp[0][0][0]; }

/* ------------------------------------------------------------------ video */
GXRModeObj TVNtsc480Prog = { VI_TVMODE_NTSC_PROG, 640, 480, 480, 40, 0, 640, 480, VI_XFBMODE_SF, GX_FALSE, GX_FALSE, {{6,6},{6,6},{6,6},{6,6},{6,6},{6,6},{6,6},{6,6},{6,6},{6,6},{6,6},{6,6}}, {0, 0, 21, 22, 21, 0, 0} };
GXRModeObj TVNtsc480IntDf = { VI_TVMODE_NTSC_INT, 640, 480, 480, 40, 0, 640, 480, VI_XFBMODE_DF, GX_FALSE, GX_FALSE, {{6,6},{6,6},{6,6},{6,6},{6,6},{6,6},{6,6},{6,6},{6,6},{6,6},{6,6},{6,6}}, {7, 7, 12, 12, 12, 7, 7} };
GXRModeObj TVEurgb60Hz480Prog = { VI_TVMODE_EURGB60_PROG, 640, 480, 480, 40, 0, 640, 480, VI_XFBMODE_SF, GX_FALSE, GX_FALSE, {{6,6},{6,6},{6,6},{6,6},{6,6},{6,6},{6,6},{6,6},{6,6},{6,6},{6,6},{6,6}}, {0, 0, 21, 22, 21, 0, 0} };
GXRModeObj TVPal528IntDf = { VI_TVMODE_PAL_INT, 640, 528, 528, 40, 23, 640, 528, VI_XFBMODE_DF, GX_FALSE, GX_FALSE, {{6,6},{6,6},{6,6},{6,6},{6,6},{6,6},{6,6},{6,6},{6,6},{6,6},{6,6},{6,6}}, {7, 7, 12, 12, 12, 7, 7} };
void VIDEO_Init(void) {}
GXRModeObj *VIDEO_GetPreferredMode(GXRModeObj *m) { (void)m; return &TVNtsc480Prog; }
u32 VIDEO_GetCurrentTvMode(void) { return VI_NTSC; }
u32 VIDEO_HaveComponentCable(void) { return 1; }
void VIDEO_Configure(const GXRModeObj *m) { efbh = m->efbHeight; }
void VIDEO_ClearFrameBuffer(const GXRModeObj *m, void *fb, u32 c) { (void)m; (void)fb; (void)c; }
void VIDEO_SetNextFramebuffer(void *fb) { (void)fb; }
void VIDEO_SetBlack(bool b) { (void)b; }
void VIDEO_Flush(void) {}
static u32 retrace;
void VIDEO_WaitVSync(void) { retrace++; pcemu_vsync(); }
u32 VIDEO_GetRetraceCount(void) { return retrace; }
u32 VIDEO_GetNextField(void) { return 0; }

/* ------------------------------------------------------------------ controllers (the test script sets them) */
PcPad pcemu_pad[4];
static u16 prev_btn[4];
u32 PAD_Init(void) { return 1; }
u32 PAD_ScanPads(void) { for (int i = 0; i < 4; i++) { pcemu_pad[i].down = pcemu_pad[i].held & ~prev_btn[i]; prev_btn[i] = pcemu_pad[i].held; } return 1; }
u32 PAD_ButtonsHeld(s32 c) { return pcemu_pad[c & 3].held; }
u32 PAD_ButtonsDown(s32 c) { return pcemu_pad[c & 3].down; }
u32 PAD_ButtonsUp(s32 c) { (void)c; return 0; }
s8 PAD_StickX(s32 c) { return pcemu_pad[c & 3].sx; }
s8 PAD_StickY(s32 c) { return pcemu_pad[c & 3].sy; }
s8 PAD_SubStickX(s32 c) { return pcemu_pad[c & 3].cx; }
s8 PAD_SubStickY(s32 c) { return pcemu_pad[c & 3].cy; }
u8 PAD_TriggerL(s32 c) { (void)c; return 0; }
u8 PAD_TriggerR(s32 c) { (void)c; return 0; }
void PAD_ControlMotor(s32 c, u32 cmd) { (void)c; (void)cmd; }
u32 PAD_Read(PADStatus *s) { memset(s, 0, sizeof *s * 4); return 0; }
u32 SI_Probe(s32 ch) { (void)ch; return SI_GC_CONTROLLER; }
u32 SI_GetType(s32 ch) { (void)ch; return SI_GC_CONTROLLER; }
void SI_SetCommand(s32 ch, u32 cmd) { (void)ch; (void)cmd; }
u32 SI_GetResponse(s32 ch, void *buf) { (void)ch; (void)buf; return 0; }
void SI_EnablePolling(u32 p) { (void)p; }
void SI_DisablePolling(u32 p) { (void)p; }
void SI_TransferCommands(void) {}

/* ------------------------------------------------------------------ threads, time, the rest */
typedef struct { void *(*fn)(void *); void *arg; } ThrArg;
static void *thr_tramp(void *p) { ThrArg a = *(ThrArg *)p; free(p); return a.fn(a.arg); }
s32 LWP_CreateThread(lwp_t *t, void *(*fn)(void *), void *arg, void *stack, u32 size, u8 prio) {
	(void)stack; (void)prio; pthread_t th; pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setstacksize(&at, size > (1 << 20) ? size : (1 << 20) * 4);
	ThrArg *a = malloc(sizeof *a); a->fn = fn; a->arg = arg;
	int r = pthread_create(&th, &at, thr_tramp, a);
	if (t) *t = (lwp_t)(uintptr_t)th;   /* only used to join, as in the program */
	return r ? -1 : 0;
}
s32 LWP_JoinThread(lwp_t t, void **v) { (void)t; (void)v; return 0; }
void LWP_YieldThread(void) { sched_yield(); }
static pthread_mutex_t mtx[64]; static int n_mutex;
s32 LWP_MutexInit(mutex_t *m, bool rec_) { (void)rec_; pthread_mutexattr_t a; pthread_mutexattr_init(&a); pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE); pthread_mutex_init(&mtx[n_mutex], &a); *m = (mutex_t)++n_mutex; return 0; }
s32 LWP_MutexLock(mutex_t m) { if (m && m <= (u32)n_mutex) pthread_mutex_lock(&mtx[m - 1]); return 0; }
s32 LWP_MutexUnlock(mutex_t m) { if (m && m <= (u32)n_mutex) pthread_mutex_unlock(&mtx[m - 1]); return 0; }
s32 LWP_MutexTryLock(mutex_t m) { return (m && m <= (u32)n_mutex) ? pthread_mutex_trylock(&mtx[m - 1]) : 0; }
s32 LWP_MutexDestroy(mutex_t m) { (void)m; return 0; }
u64 gettime(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (u64)t.tv_sec * TB_TIMER_CLOCK * 1000ull + (u64)t.tv_nsec * TB_TIMER_CLOCK / 1000000ull; }
u32 diff_msec(u64 s, u64 e) { return (u32)ticks_to_millisecs(e - s); }
void DCFlushRange(void *p, u32 n) { (void)p; (void)n; }
void DCInvalidateRange(void *p, u32 n) { (void)p; (void)n; }
void DCStoreRange(void *p, u32 n) { (void)p; (void)n; }
void ICInvalidateRange(void *p, u32 n) { (void)p; (void)n; }
void SYS_ResetSystem(s32 r, u32 t, s32 f) { (void)r; (void)t; (void)f; exit(0); }
resetcallback SYS_SetResetCallback(resetcallback cb) { (void)cb; return NULL; }
powercallback SYS_SetPowerCallback(powercallback cb) { (void)cb; return NULL; }
void GX_PixModeSync(void) {}
