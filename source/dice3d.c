/* dice3d.c - see dice3d.h. The PC game's DICE: the same rounded dice and d20 (its own
 * geometry and face pictures, baked), the same little rigid-body throw (gravity, a bouncy
 * floor, spin that dies down), slid so each die comes to rest in its row and turned so
 * the rolled face is up, then held and faded out. */
#include "dice3d.h"
#include "assets.h"
#include "gfx.h"
#include <gccore.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define MAXD 12
#define DT (1.f / 120)
#define TT 1.45f
#define STEPS 174          /* round(TT / DT) */
#define BLEND .38f
#define HOLD .55f
#define FADE .38f
typedef struct { float x, y, z, w; } Q;
typedef struct { float p[3]; Q q; } Frame;
typedef struct { Frame fr[STEPS + 1]; Q qf; float end[3]; bool d20; int n20; GXColor col; } Die;
static Die dice[MAXD]; static int ndice;
static bool busy; static float t0;
static u32 rs = 88172645u;
static float rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (rs & 0xffffff) / 16777216.f; }

static Q qmul(Q a, Q b) { return (Q){ a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z }; }
static Q qaxis(float ax, float ay, float az, float ang) { float s = sinf(ang / 2); return (Q){ ax * s, ay * s, az * s, cosf(ang / 2) }; }
static Q qeuler(float x, float y, float z) {   /* three.js 'XYZ' */
	float c1 = cosf(x / 2), c2 = cosf(y / 2), c3 = cosf(z / 2), s1 = sinf(x / 2), s2 = sinf(y / 2), s3 = sinf(z / 2);
	return (Q){ s1 * c2 * c3 + c1 * s2 * s3, c1 * s2 * c3 - s1 * c2 * s3, c1 * c2 * s3 + s1 * s2 * c3, c1 * c2 * c3 - s1 * s2 * s3 };
}
static void qrot(Q q, const float *v, float *o) {
	float ix = q.w * v[0] + q.y * v[2] - q.z * v[1], iy = q.w * v[1] + q.z * v[0] - q.x * v[2], iz = q.w * v[2] + q.x * v[1] - q.y * v[0], iw = -q.x * v[0] - q.y * v[1] - q.z * v[2];
	o[0] = ix * q.w + iw * -q.x + iy * -q.z - iz * -q.y; o[1] = iy * q.w + iw * -q.y + iz * -q.x - ix * -q.z; o[2] = iz * q.w + iw * -q.z + ix * -q.y - iy * -q.x;
}
static Q qfrom_units(const float *a, const float *b) {   /* setFromUnitVectors */
	float r = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + 1; Q q;
	if (r < 1e-6f) { r = 0; if (fabsf(a[0]) > fabsf(a[2])) q = (Q){ -a[1], a[0], 0, r }; else q = (Q){ 0, -a[2], a[1], r }; }
	else q = (Q){ a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0], r };
	float l = sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w); q.x /= l; q.y /= l; q.z /= l; q.w /= l; return q;
}
static Q qslerp(Q a, Q b, float t) {
	float c = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
	if (c < 0) { b = (Q){ -b.x, -b.y, -b.z, -b.w }; c = -c; }
	float k0, k1;
	if (c > .9995f) { k0 = 1 - t; k1 = t; } else { float th = acosf(c), s = sinf(th); k0 = sinf((1 - t) * th) / s; k1 = sinf(t * th) / s; }
	Q q = { a.x * k0 + b.x * k1, a.y * k0 + b.y * k1, a.z * k0 + b.z * k1, a.w * k0 + b.w * k1 };
	float l = sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w); q.x /= l; q.y /= l; q.z /= l; q.w /= l; return q;
}
static void qmtx(Q q, Mtx m) {
	float x = q.x, y = q.y, z = q.z, w = q.w;
	m[0][0] = 1 - 2 * (y * y + z * z); m[0][1] = 2 * (x * y - z * w); m[0][2] = 2 * (x * z + y * w);
	m[1][0] = 2 * (x * y + z * w); m[1][1] = 1 - 2 * (x * x + z * z); m[1][2] = 2 * (y * z - x * w);
	m[2][0] = 2 * (x * z - y * w); m[2][1] = 2 * (y * z + x * w); m[2][2] = 1 - 2 * (x * x + y * y);
	m[0][3] = m[1][3] = m[2][3] = 0;
}

/* the d20's faces: their normal and the way to their top corner (dat/d20) */
static float d20n[20][3], d20a[20][3]; static bool d20ok;
static const int TYPES[6] = { 0, 1, 0, 2, 1, 0 };   /* sk sh sk b sh sk */
static const float NORM[6][3] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
#define D20_REST (.78f * .7947f)

void dice3d_init(void) {
	u32 n; u8 *b = asset_read("dat/d20", &n);
	if (b && n >= 480) {
		for (int i = 0; i < 20; i++) for (int k = 0; k < 6; k++) {
			u32 u = (u32)b[i * 24 + k * 4] << 24 | b[i * 24 + k * 4 + 1] << 16 | b[i * 24 + k * 4 + 2] << 8 | b[i * 24 + k * 4 + 3]; float f; memcpy(&f, &u, 4);
			if (k < 3) d20n[i][k] = f; else d20a[i][k - 3] = f;
		}
		d20ok = true;
	}
	free(b);
}
bool dice3d_busy(void) { return busy; }

void dice3d_play(const int8_t *faces, int nf, int n20, GXColor c20, float now) {
	ndice = 0;
	int n = n20 > 0 ? 1 : nf; if (n > MAXD) n = MAXD; if (n <= 0) return;
	int cols = n < 6 ? n : 6, rows = (n + 5) / 6;
	for (int i = 0; i < n; i++) {
		Die *d = &dice[ndice++]; memset(d, 0, sizeof *d);
		int col = i % 6, row = i / 6; bool is20 = n20 > 0 && d20ok; float rest = is20 ? D20_REST : .5f;
		float xEnd = (col - (cols - 1) / 2.f) * 1.35f + (rnd() - .5f) * .22f, zEnd = -.9f + (row - (rows - 1) / 2.f) * 1.45f + (rnd() - .5f) * .35f;
		float p[3] = { -8 - rnd() * 1.5f + col * .5f, 3.2f + rnd() * 1.4f, 3.5f + rnd() * 1.5f };
		float v[3] = { 5 + rnd() * 2, 1.5f + rnd() * 2, -2.4f - rnd() * 1.2f };
		float w[3] = { rnd() - .5f, rnd() - .5f, rnd() - .5f }; float wl = sqrtf(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]); float sp = 11 + rnd() * 7;
		for (int k = 0; k < 3; k++) w[k] = w[k] / wl * sp;
		Q q = qeuler(rnd() * 6, rnd() * 6, rnd() * 6);
		for (int k = 0; k <= STEPS; k++) {
			v[1] -= 24 * DT; for (int j = 0; j < 3; j++) p[j] += v[j] * DT;
			if (p[1] < rest) {
				p[1] = rest; if (v[1] < 0) v[1] = -v[1] * .38f; v[0] *= .8f; v[2] *= .8f; for (int j = 0; j < 3; j++) w[j] *= .72f;
				if (fabsf(v[1]) > .6f) { w[0] += (rnd() - .5f) * 4; w[2] += (rnd() - .5f) * 4; }
			}
			if (p[1] <= rest + .01f) { v[0] *= .97f; v[2] *= .97f; for (int j = 0; j < 3; j++) w[j] *= .96f; }
			float l = sqrtf(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
			if (l > 1e-4f) q = qmul(qaxis(w[0] / l, w[1] / l, w[2] / l, l * DT), q);
			memcpy(d->fr[k].p, p, sizeof p); d->fr[k].q = q;
		}
		float ox = xEnd - d->fr[STEPS].p[0], oz = zEnd - d->fr[STEPS].p[2];
		for (int k = 0; k <= STEPS; k++) { d->fr[k].p[0] += ox; d->fr[k].p[2] += oz; }
		d->end[0] = d->fr[STEPS].p[0]; d->end[1] = rest; d->end[2] = d->fr[STEPS].p[2];
		float upv[3] = { 0, 1, 0 };
		if (is20) {
			int fi = n20 - 1; if (fi < 0) fi = 0; if (fi > 19) fi = 19;
			Q up = qfrom_units(d20n[fi], upv); float ap[3]; qrot(up, d20a[fi], ap);
			float yaw = atan2f(ap[0], -ap[2]);
			d->qf = qmul(qaxis(0, 1, 0, yaw), up); d->d20 = true; d->n20 = n20;
			/* the seat's colour, a third of the way to white */
			d->col = (GXColor){ (u8)(c20.r + (255 - c20.r) * .35f), (u8)(c20.g + (255 - c20.g) * .35f), (u8)(c20.b + (255 - c20.b) * .35f), 255 };
			continue;
		}
		int want = faces[i] == 0 ? 0 : faces[i] == 1 ? 1 : 2, opts[6], no = 0;
		for (int j = 0; j < 6; j++) if (TYPES[j] == want) opts[no++] = j;
		int fi = opts[(int)(rnd() * no) % no];
		Q up = qfrom_units(NORM[fi], upv);
		float fx[3] = { 1, 0, 0 }, fw[3]; qrot(d->fr[STEPS].q, fx, fw);
		float yaw = atan2f(-fw[2], fw[0]);
		d->qf = qmul(qaxis(0, 1, 0, yaw), up);
		d->col = (GXColor){ 255, 255, 255, 255 };
	}
	busy = true; t0 = now;
}

void dice3d_draw(float x, float y, float w, float h, float now) {
	if (!busy) return;
	float t = (now - t0) / 1000.f;
#ifndef GEKKO
	if (getenv("HB_DICEDBG")) fprintf(stderr, "dice t=%.2f n=%d die=%p\n", t, ndice, (void *)msh_get("die"));
#endif
	if (t > TT + HOLD + FADE) { busy = false; return; }
	const Msh *die = msh_get("die"), *d20 = msh_get("d20");
	GXTexObj blob; bool blob_ok = asset_tex("blob", &blob);
	int n = ndice, cols = n < 6 ? n : 6; float span = cols * 1.32f + 2.5f;
	guVector cp = { 0, 12.5f + span * .35f, 7.5f + span * .25f }, tg = { 0, 0, .4f }, upv = { 0, 1, 0 };
	/* a narrow picture (4:3 with the panel open) would cut the outer dice off: step back until
	 * the row fits across it with a die's width to spare */
	{
		float need = cols * 1.35f / 2 + 1.1f, dx = cp.x - tg.x, dy = cp.y - tg.y, dz = cp.z - tg.z, dist = sqrtf(dx * dx + dy * dy + dz * dz);
		float half = dist * tanf(16 * 3.14159265f / 180) * (w / h);
		if (half < need) { float k = need / half; cp.x = tg.x + dx * k; cp.y = tg.y + dy * k; cp.z = tg.z + dz * k; }
	}
	Mtx view; guLookAt(view, &cp, &upv, &tg);
	Mtx44 proj; guPerspective(proj, 32, w / h, .1f, 100);
	gfx_3d_begin(x, y, w, h);
	/* the dice have their own scene: clear the depth the board left (a far quad, depth only) */
	{
		Mtx44 op; guOrtho(op, 1, -1, -1, 1, .1f, 100); GX_LoadProjectionMtx(op, GX_ORTHOGRAPHIC);
		Mtx id; guMtxIdentity(id); GX_LoadPosMtxImm(id, GX_PNMTX0); GX_SetCurrentMtx(GX_PNMTX0);
		GX_SetColorUpdate(GX_FALSE); GX_SetAlphaUpdate(GX_FALSE); GX_SetZMode(GX_TRUE, GX_ALWAYS, GX_TRUE);
		GX_SetChanCtrl(GX_COLOR0A0, GX_DISABLE, GX_SRC_REG, GX_SRC_VTX, GX_LIGHTNULL, GX_DF_NONE, GX_AF_NONE);
		GX_ClearVtxDesc(); GX_SetVtxDesc(GX_VA_POS, GX_DIRECT); GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
		GX_SetVtxAttrFmt(GX_VTXFMT5, GX_VA_POS, GX_POS_XYZ, GX_F32, 0); GX_SetVtxAttrFmt(GX_VTXFMT5, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
		GX_SetNumTexGens(0); GX_SetNumTevStages(1); GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLOR0A0); GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
		GX_Begin(GX_QUADS, GX_VTXFMT5, 4);
		GX_Position3f32(-1, 1, -99.9f); GX_Color4u8(0, 0, 0, 0); GX_Position3f32(1, 1, -99.9f); GX_Color4u8(0, 0, 0, 0);
		GX_Position3f32(1, -1, -99.9f); GX_Color4u8(0, 0, 0, 0); GX_Position3f32(-1, -1, -99.9f); GX_Color4u8(0, 0, 0, 0);
		GX_End();
		GX_SetColorUpdate(GX_TRUE); GX_SetAlphaUpdate(GX_TRUE);
	}
	GX_LoadProjectionMtx(proj, GX_PERSPECTIVE);
	GX_SetCullMode(GX_CULL_NONE);
	float fade = t < TT + HOLD ? 1 : 1 - (t - TT - HOLD) / FADE; if (fade < 0) fade = 0;
	/* a soft shadow under each die (the PC's ShadowMaterial floor), darker as it lands */
	if (blob_ok) {
		GX_SetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
		GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
		GX_SetChanCtrl(GX_COLOR0A0, GX_DISABLE, GX_SRC_REG, GX_SRC_VTX, GX_LIGHTNULL, GX_DF_NONE, GX_AF_NONE);
		GX_ClearVtxDesc(); GX_SetVtxDesc(GX_VA_POS, GX_DIRECT); GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT); GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
		GX_SetVtxAttrFmt(GX_VTXFMT5, GX_VA_POS, GX_POS_XYZ, GX_F32, 0); GX_SetVtxAttrFmt(GX_VTXFMT5, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0); GX_SetVtxAttrFmt(GX_VTXFMT5, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
		GX_LoadTexObj(&blob, GX_TEXMAP0); GX_SetNumTexGens(1); GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
		GX_SetNumTevStages(1); GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0); GX_SetTevOp(GX_TEVSTAGE0, GX_MODULATE);
		GX_LoadPosMtxImm(view, GX_PNMTX0); GX_SetCurrentMtx(GX_PNMTX0);
		GX_Begin(GX_QUADS, GX_VTXFMT5, (u16)(n * 4));
		for (int i = 0; i < n; i++) {
			Die *d = &dice[i]; int k = (int)(t / DT); if (k > STEPS) k = STEPS; if (k < 0) k = 0;
			float px = d->fr[k].p[0], pz = d->fr[k].p[2], py = d->fr[k].p[1];
			if (t >= TT - BLEND) { float b = fminf(1, (t - (TT - BLEND)) / BLEND), e = b * b * (3 - 2 * b); px += (d->end[0] - px) * e; pz += (d->end[2] - pz) * e; py += (d->end[1] - py) * e; }
			float hgt = fmaxf(0, py - .5f), r = .75f + hgt * .12f; u8 a = (u8)(130 * fade / (1 + hgt * .5f));
			px += hgt * .35f; pz -= hgt * .1f;   /* the light is up and to the left */
			GX_Position3f32(px - r, .01f, pz - r); GX_Color4u8(0, 0, 0, a); GX_TexCoord2f32(0, 0);
			GX_Position3f32(px + r, .01f, pz - r); GX_Color4u8(0, 0, 0, a); GX_TexCoord2f32(1, 0);
			GX_Position3f32(px + r, .01f, pz + r); GX_Color4u8(0, 0, 0, a); GX_TexCoord2f32(1, 1);
			GX_Position3f32(px - r, .01f, pz + r); GX_Color4u8(0, 0, 0, a); GX_TexCoord2f32(0, 1);
		}
		GX_End();
	}
	/* lights: the PC dice scene's hemisphere and key light */
	GX_SetNumChans(1);
	struct { float d[3]; GXColor c; } L[3] = { { { -4, 10, 3 }, { 255, 236, 200, 255 } }, { { 0, 1, 0 }, { 140, 142, 155, 255 } }, { { 0, -1, 0 }, { 50, 40, 25, 255 } } };
	for (int i = 0; i < 3; i++) {
		float l = sqrtf(L[i].d[0] * L[i].d[0] + L[i].d[1] * L[i].d[1] + L[i].d[2] * L[i].d[2]);
		guVector dv = { L[i].d[0] / l * 1e5f, L[i].d[1] / l * 1e5f, L[i].d[2] / l * 1e5f }, o; guVecMultiply(view, &dv, &o);
		GXLightObj lo; GX_InitLightPos(&lo, o.x, o.y, o.z); GX_InitLightColor(&lo, L[i].c); GX_InitLightAttn(&lo, 1, 0, 0, 1, 0, 0); GX_LoadLightObj(&lo, (u8)(1 << i));
	}
	GX_SetChanAmbColor(GX_COLOR0A0, (GXColor){ 70, 70, 76, 255 });
	GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE);
	for (int i = 0; i < n; i++) {
		Die *d = &dice[i]; int k = (int)(t / DT); if (k > STEPS) k = STEPS; if (k < 0) k = 0;
		float p[3] = { d->fr[k].p[0], d->fr[k].p[1], d->fr[k].p[2] }; Q q = d->fr[k].q;
		float b = fmaxf(0, fminf(1, (t - (TT - BLEND)) / BLEND)), e = b * b * (3 - 2 * b);
		if (e > 0) { for (int j = 0; j < 3; j++) p[j] += (d->end[j] - p[j]) * e; q = qslerp(q, d->qf, e); }
		if (t >= TT) { memcpy(p, d->end, sizeof p); q = d->qf; }
		Mtx R, M, mv, nm; qmtx(q, R); guMtxCopy(R, M); M[0][3] = p[0]; M[1][3] = p[1]; M[2][3] = p[2];
		guMtxConcat(view, M, mv); guMtxConcat(view, R, nm); nm[0][3] = nm[1][3] = nm[2][3] = 0;
		GXColor c = d->col; c.a = (u8)(255 * fade);
		const Msh *m = d->d20 ? d20 : die;
		if (c.a < 255) { GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR); GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_FALSE); msh_draw(m, mv, nm, c, true); GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE); }
		else { GX_SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR); msh_draw(m, mv, nm, c, false); }
	}
	GX_SetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
	GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
	gfx_2d();
}
