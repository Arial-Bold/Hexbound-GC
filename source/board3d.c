/* board3d.c - see board3d.h.
 *
 * What the PC game draws, on the GameCube's graphics chip:
 *  - the terrain as its buildTerrain(): hex tops with a bevelled rim and corner shading
 *    from taller neighbours, sides for the layers that stand above each neighbour, the
 *    water bed, and the felt table;
 *  - its scenery (grass, reeds, pebbles, crystals, merlons), trees, structures and holiday
 *    decorations, from its own models (msh/ entries), merged into a few big display lists;
 *  - water that ripples (the PC game's wave sum, worked out per vertex each frame, with
 *    foam along the shores and the sun's glint), lava and crystals that glow and pulse;
 *  - real shadows: the figures, trees and structures are drawn from the sun into the EFB,
 *    copied out as a texture (box-filtered for a soft edge) and projected onto the ground
 *    by a texture matrix, as a third TEV stage;
 *  - the miniatures on their bases, moving, dropping in, lunging, shaking and falling as
 *    the PC game animates them, and its effects: hit flashes, shot tracers, the red or
 *    blue mist with the wounds dealt, and splashes. */
#include "board3d.h"
#include "assets.h"
#include "gfx.h"
#include <gccore.h>
#include <malloc.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LHU 0.46f
#define SQ3 1.7320508f
#define RT 0.985f
#define RB 0.925f
#define BEV 0.05f
#define TS 2.6f
#define TAU 6.2831853f
#define DEG (3.14159265f / 180.f)
static const int NB6[6][2] = {{1,-1},{1,0},{0,1},{-1,1},{-1,0},{0,-1}};
static float VA[6], NA[6];
static const float LD0[3] = { -0.55f, 0.9f, -0.7f };   /* towards the sun */
static float LD[3];

static void hexW(int q, int r, float *x, float *z) { *x = SQ3 * (q + r / 2.0f); *z = 1.5f * r; }
/* the PC game's hash(q, r, i), with JavaScript's number rules */
static double toint32(double x) { x = trunc(x); x = fmod(x, 4294967296.0); if (x < 0) x += 4294967296.0; if (x >= 2147483648.0) x -= 4294967296.0; return x; }
static double jhash(int q, int r, int i) {
	double h = toint32((double)q * 374761393.0 + (double)r * 668265263.0 + (double)i * 2147483647.0);
	uint32_t u = (uint32_t)(int32_t)h;
	int32_t x = (int32_t)(u ^ (u >> 13));
	h = toint32((double)x * 1274126177.0);
	u = (uint32_t)(int32_t)h;
	return (double)(u ^ (u >> 16)) / 4294967296.0;
}
static float frnd(int q, int r, int i) { return (float)jhash(q, r, i); }
/* a quick sine for the per-frame work */
static float SINT[1024];
static inline float fsin(float a) { int i = (int)(a * (1024 / TAU)) & 1023; return SINT[i]; }
static inline float fcos(float a) { return fsin(a + TAU / 4); }

/* ------------------------------------------------------------ mesh building */
typedef struct { s16 p[3]; s8 n[3]; u8 c[4]; s16 t[2]; } V;   /* 18 bytes with the padding */
typedef struct Mesh {
	V *v; int nv, capv;
	u16 *ix; int ni, capi;
	void *vbuf; void *dl; u32 dl_size; int ntri;
	int sec;                    /* which part of the board (1-based; 0: not used yet) */
	float bmin[3], bmax[3];     /* its bounds, for skipping parts off the picture */
	struct Mesh *next;          /* more of the same: other parts of the board, or past 65000 vertices */
} Mesh;
enum {
	MT_TOP = 0, MT_SIDE = 12, MT_BED = 24, MT_TABLE,
	MT_SC_LIT, MT_SC_SIDE, MT_SC_BRICK, MT_SC_FLOCK, MT_SC_UNLIT, MT_SC_SEE, MT_SC_CRYSTAL,
	MT_COUNT
};
static const char TERRS[] = "gdrswlnimpcx";
static Mesh meshes[MT_COUNT];
static GXTexObj tex_top[12], tex_side, tex_brick, tex_felt, tex_flock, tex_mist, tex_drop, tex_blob;
static bool tex_ok[12], side_ok, brick_ok, felt_ok, flock_ok, mist_ok, drop_ok, blob_ok;

/* The board is cut into a 4 x 4 grid of parts; each mesh keeps one chunk (display list) per
 * part, so the parts off the picture when zoomed in are skipped whole. cur_sec is the part
 * the next triangles go into. */
#define NSEC 4
static int cur_sec = 1; static float sec_size = 8;
static void set_sector(float x, float z) {
	float half = sec_size * NSEC / 2;
	int i = (int)floorf((x + half) / sec_size), j = (int)floorf((z + half) / sec_size);
	i = i < 0 ? 0 : i >= NSEC ? NSEC - 1 : i; j = j < 0 ? 0 : j >= NSEC ? NSEC - 1 : j;
	cur_sec = 1 + j * NSEC + i;
}
/* the chunk of a mesh, in the current part, with room for n more vertices */
static Mesh *room(Mesh *m, int n) {
	Mesh *last = m;
	for (Mesh *c = m; c; c = c->next) {
		if (!c->sec && !c->nv) c->sec = cur_sec;
		if (c->sec == cur_sec && c->nv + n <= 65000) return c;
		last = c;
	}
	last->next = calloc(1, sizeof(Mesh)); last->next->sec = cur_sec;
	return last->next;
}
static int mesh_vertex(Mesh *m, const float *p, const float *n, const float *uv, const float *c, float a) {
	if (m->nv == m->capv) { m->capv = m->capv ? m->capv * 2 : 1024; m->v = realloc(m->v, sizeof(V) * (size_t)m->capv); }
	V *v = &m->v[m->nv];
	for (int k = 0; k < 3; k++) { if (!m->nv || p[k] < m->bmin[k]) m->bmin[k] = p[k]; if (!m->nv || p[k] > m->bmax[k]) m->bmax[k] = p[k]; }
	for (int k = 0; k < 3; k++) { float x = p[k] * 128.f; v->p[k] = (s16)(x > 32767 ? 32767 : x < -32767 ? -32767 : x); v->n[k] = (s8)lrintf(n[k] * 63.f); }
	for (int k = 0; k < 3; k++) { float x = c[k] < 0 ? 0 : c[k] > 1 ? 1 : c[k]; v->c[k] = (u8)lrintf(x * 255.f); }
	v->c[3] = (u8)lrintf((a < 0 ? 0 : a > 1 ? 1 : a) * 255.f);
	for (int k = 0; k < 2; k++) { float x = (uv ? uv[k] : 0) * 1024.f; v->t[k] = (s16)(x > 32767 ? 32767 : x < -32767 ? -32767 : x); }
	return m->nv++;
}
static void mesh_tri(Mesh *m, int a, int b, int c) {
	if (m->ni + 3 > m->capi) { m->capi = m->capi ? m->capi * 2 : 3072; m->ix = realloc(m->ix, sizeof(u16) * (size_t)m->capi); }
	m->ix[m->ni++] = (u16)a; m->ix[m->ni++] = (u16)b; m->ix[m->ni++] = (u16)c;
}
static void mesh_free(Mesh *m) {
	Mesh *n = m->next;
	free(m->v); free(m->ix); free(m->vbuf); free(m->dl); memset(m, 0, sizeof *m);
	while (n) { Mesh *x = n->next; free(n->v); free(n->ix); free(n->vbuf); free(n->dl); free(n); n = x; }
}
static void vbuf_fill(void *dst, const V *src, int nv) {
	memcpy(dst, src, sizeof(V) * (size_t)nv);
#ifndef GEKKO
	/* (PC test builds) GX reads big-endian, as the GameCube stores them */
	for (int i = 0; i < nv; i++) {
		V *v = (V *)dst + i;
		for (int k = 0; k < 3; k++) v->p[k] = (s16)__builtin_bswap16((u16)v->p[k]);
		for (int k = 0; k < 2; k++) v->t[k] = (s16)__builtin_bswap16((u16)v->t[k]);
	}
#endif
}
/* A display list's size: GX_Begin counts vertices in 16 bits, so long meshes are cut into
 * batches; a list too small for what goes in it runs past its end on the GameCube and
 * corrupts whatever memory follows (that froze big maps with water) */
#define DL_BATCH 65532   /* a whole number of triangles under 65536 */
static u32 dl_cap(int nidx, int bytes_per_vertex) {
	u32 batches = (u32)(nidx + DL_BATCH - 1) / DL_BATCH;
	return ((u32)nidx * (u32)bytes_per_vertex + batches * 3 + 64 + 31) & ~31u;
}
static void mesh_compile_one(Mesh *m) {
	free(m->vbuf); free(m->dl); m->vbuf = NULL; m->dl = NULL; m->dl_size = 0; m->ntri = m->ni / 3;
	if (!m->ni) return;
	size_t vb = (sizeof(V) * (size_t)m->nv + 31) & ~(size_t)31;
	m->vbuf = memalign(32, vb); vbuf_fill(m->vbuf, m->v, m->nv);
	DCFlushRange(m->vbuf, vb);
	/* 8 bytes a vertex (four 16-bit indices), 3 for each GX_Begin, which counts at most
	 * DL_BATCH vertices */
	u32 cap = dl_cap(m->ni, 8);
	m->dl = memalign(32, cap); memset(m->dl, 0, cap);
	DCInvalidateRange(m->dl, cap);
	GX_BeginDispList(m->dl, cap);
	for (int i0 = 0; i0 < m->ni; i0 += DL_BATCH) {
		int n = m->ni - i0 < DL_BATCH ? m->ni - i0 : DL_BATCH;
		GX_Begin(GX_TRIANGLES, GX_VTXFMT3, (u16)n);
		for (int i = i0; i < i0 + n; i++) { u16 x = m->ix[i]; GX_Position1x16(x); GX_Normal1x16(x); GX_Color1x16(x); GX_TexCoord1x16(x); }
		GX_End();
	}
	m->dl_size = GX_EndDispList();
	if (!m->dl_size) { free(m->dl); m->dl = NULL; }   /* never call a list that overflowed */
	/* the CPU copies were only for building: the GPU reads vbuf and the display list. On an
	 * Epic board they came to several megabytes of the GameCube's 24 */
	free(m->v); free(m->ix); m->v = NULL; m->ix = NULL; m->capv = m->capi = 0;
}
static void mesh_compile(Mesh *m) { for (; m; m = m->next) mesh_compile_one(m); }
/* a triangle whose winding faces nrm, as tri() in the PC game */
static void tri3(Mesh *m, const float *P0, const float *P1, const float *P2, const float *nrm, const float *c0, const float *c1, const float *c2, const float uv[3][2], float a) {
	set_sector((P0[0] + P1[0] + P2[0]) / 3, (P0[2] + P1[2] + P2[2]) / 3);
	m = room(m, 3);
	float e1[3] = { P1[0] - P0[0], P1[1] - P0[1], P1[2] - P0[2] }, e2[3] = { P2[0] - P0[0], P2[1] - P0[1], P2[2] - P0[2] };
	float cr[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0] };
	int i0 = mesh_vertex(m, P0, nrm, uv[0], c0, a), i1 = mesh_vertex(m, P1, nrm, uv[1], c1, a), i2 = mesh_vertex(m, P2, nrm, uv[2], c2, a);
	if (cr[0] * nrm[0] + cr[1] * nrm[1] + cr[2] * nrm[2] < 0) mesh_tri(m, i0, i2, i1); else mesh_tri(m, i0, i1, i2);
}
static void gray(float *c, float v) { float g = powf(v < 0 ? 0 : v, 1 / 2.2f); c[0] = c[1] = c[2] = g; }
static void hexcol(const char *h, float *c) { unsigned v = (unsigned)strtoul(h + 1, NULL, 16); c[0] = ((v >> 16) & 255) / 255.f; c[1] = ((v >> 8) & 255) / 255.f; c[2] = (v & 255) / 255.f; }
static GXColor gxc(const char *h, u8 a) { float c[3]; hexcol(h, c); return (GXColor){ (u8)(c[0] * 255), (u8)(c[1] * 255), (u8)(c[2] * 255), a }; }

/* a baked model into the merged scenery: transformed by m (rotation/scale/translation in
 * world space), its colours times tint (linear 0..1, gamma-free like the PC's instance colours) */
#ifndef GEKKO
static const Msh *dbg_m[128]; static long dbg_t[128]; static int dbg_n;
#endif
static void merge_msh(const Msh *ms, const Mtx m, const float *tint) {
	if (!ms) return;
#ifndef GEKKO
	{ int j = 0; while (j < dbg_n && dbg_m[j] != ms) j++; if (j == dbg_n && dbg_n < 128) dbg_m[dbg_n++] = ms; if (j < 128) for (int gi = 0; gi < ms->ng; gi++) dbg_t[j] += ms->g[gi].nt; }
#endif
	Mtx nm; guMtxInverse((MtxP)m, nm); guMtxTranspose(nm, nm);
	for (int gi = 0; gi < ms->ng; gi++) {
		const MshGroup *g = &ms->g[gi];
		int bucket = g->kind == MK_UNLIT ? MT_SC_UNLIT : g->kind == MK_SEE ? MT_SC_SEE : g->kind == MK_CRYSTAL ? MT_SC_CRYSTAL :
			!strcmp(g->tex, "brick") ? MT_SC_BRICK : !strcmp(g->tex, "side") ? MT_SC_SIDE : !strcmp(g->tex, "flock") ? MT_SC_FLOCK : MT_SC_LIT;
		set_sector(m[0][3], m[2][3]);
		Mesh *M = room(&meshes[bucket], g->nv);
		int base = M->nv;
		for (int i = 0; i < g->nv; i++) {
			const float *p = &g->p[i * 3], *n = &g->n[i * 3];
			float wp[3], wn[3];
			for (int r = 0; r < 3; r++) { wp[r] = m[r][0] * p[0] + m[r][1] * p[1] + m[r][2] * p[2] + m[r][3]; wn[r] = nm[r][0] * n[0] + nm[r][1] * n[1] + nm[r][2] * n[2]; }
			float l = sqrtf(wn[0] * wn[0] + wn[1] * wn[1] + wn[2] * wn[2]); if (l > 1e-6f) { wn[0] /= l; wn[1] /= l; wn[2] /= l; }
			float c[3]; for (int k = 0; k < 3; k++) { float lin = powf(g->c[i * 3 + k] / 255.f, 2.2f) * (tint ? tint[k] : 1); c[k] = powf(lin > 1 ? 1 : lin, 1 / 2.2f); }
			mesh_vertex(M, wp, wn, g->uv ? &g->uv[i * 2] : NULL, c, g->kind == MK_SEE ? g->alpha / 255.f : 1);
		}
		for (int i = 0; i < g->nt * 3; i += 3) mesh_tri(M, base + g->idx[i], base + g->idx[i + 1], base + g->idx[i + 2]);
	}
}
/* compose(position, rotation from euler (x, y, z order XYZ as three.js), scale) */
static void compose(Mtx m, float x, float y, float z, float rx, float ry, float rz, float sx, float sy, float sz) {
	Mtx a, b, c; guMtxRotRad(a, 'x', rx); guMtxRotRad(b, 'y', ry); guMtxRotRad(c, 'z', rz);
	Mtx r; guMtxConcat(a, b, r); guMtxConcat(r, c, r);   /* three.js 'XYZ': R = Rx * Ry * Rz */
	Mtx s; guMtxScale(s, sx, sy, sz); guMtxConcat(r, s, m);
	m[0][3] = x; m[1][3] = y; m[2][3] = z;
}

/* ------------------------------------------------------------ the board's state */
static HbState shown;          /* a copy of what's drawn (map, structures, decorations) */
static u32 map_sig = 0;
static float colTop[HB_GRID][HB_GRID];
static int8_t hgt[HB_GRID][HB_GRID];
static int board_R = 9;
static bool low_detail;
#define GI(k) [HQ(k) + HB_RMAX][HR(k) + HB_RMAX]
static int terr_index(int t) { const char *p = t ? strchr(TERRS, t) : NULL; return p ? (int)(p - TERRS) : 0; }
static u32 sig_of(const HbState *s) {
	u32 h = 2166136261u;
	const HexTab *T[3] = { &s->map, &s->strc, &s->deco };
	for (int t = 0; t < 3; t++) for (int i = 0; i < T[t]->n; i++) { h = (h ^ (u32)T[t]->key[i]) * 16777619u; for (const char *c = T[t]->val[i]; *c; c++) h = (h ^ (u8)*c) * 16777619u; }
	return h ^ (u32)s->R;
}
static int H_of(int q, int r) { if (q < -HB_RMAX || q > HB_RMAX || r < -HB_RMAX || r > HB_RMAX) return 0; return hgt[q + HB_RMAX][r + HB_RMAX]; }
static int top_of(HKey k) { const char *c = ht_get(&shown.map, k); int t = 0; for (; c && *c; c++) if (*c != 't') t = *c; return t; }

/* trees stand on their own, so they can sway */
typedef struct { float x, y, z, ry, sc, tint[3], phase; bool pine; } Tree;
static Tree *trees; static int ntrees, cap_trees;

/* the water: its own fine mesh, moved every frame */
typedef struct { float x, z, y0, shore; } WV;
static WV *wv; static int nwv, capwv;
static u16 *wix; static int nwix, capwix;
static V *wvert; static void *wbuf[1]; static void *wdl; static u32 wdl_size; static u8 *wband;
/* the seams between hexes, drawn as soft lines (see draw_seams) */
static void *seam_dl; static u32 seam_dl_size;
static void water_fill(void);
static int w_add(float x, float y, float z, float shore) {
	if (nwv == capwv) { capwv = capwv ? capwv * 2 : 2048; wv = realloc(wv, sizeof(WV) * (size_t)capwv); }
	wv[nwv] = (WV){ x, z, y, shore }; return nwv++;
}
static void w_tri(int a, int b, int c) {
	if (nwix + 3 > capwix) { capwix = capwix ? capwix * 2 : 6144; wix = realloc(wix, sizeof(u16) * (size_t)capwix); }
	/* facing up */
	float cr = (wv[b].x - wv[a].x) * (wv[c].z - wv[a].z) - (wv[b].z - wv[a].z) * (wv[c].x - wv[a].x);
	wix[nwix++] = (u16)a; if (cr > 0) { wix[nwix++] = (u16)c; wix[nwix++] = (u16)b; } else { wix[nwix++] = (u16)b; wix[nwix++] = (u16)c; }
}

static void build_terrain(const HbState *s) {
	gfx_sync();   /* the GPU may still be drawing the last frame from these buffers */
	for (int i = 0; i < MT_COUNT; i++) mesh_free(&meshes[i]);
	free(seam_dl); seam_dl = NULL; seam_dl_size = 0;
	ntrees = 0; nwv = 0; nwix = 0;
	memset(hgt, 0, sizeof hgt); memset(colTop, 0, sizeof colTop);
	board_R = s->R ? s->R : 9;
	sec_size = (board_R * SQ3 + 2.5f) * 2 / NSEC;   /* the grid covers the whole board and its table */
	for (int i = 0; i < s->map.n; i++) {
		HKey k = s->map.key[i]; int q = HQ(k), r = HR(k);
		if (abs(q) > board_R || abs(r) > board_R || abs(q + r) > board_R) continue;
		int h = 0; for (const char *c = s->map.val[i]; *c; c++) if (*c != 't') h++;
		hgt GI(k) = (int8_t)h;
	}
	float up[3] = { 0, 1, 0 };
	float DN = low_detail ? .3f : .6f;   /* the scenery's density (the PC's "medium") */
	/* bigger boards get sparser scenery, so an Epic board (1027 hexes) carries about 1.4 times
	 * a Standard one's grass and pebbles rather than four times: seen whole, the tufts are a
	 * pixel or two each, and zoomed in there is still plenty */
	if (s->map.n > 271) DN *= fmaxf(.35f, 271.f / (float)s->map.n);
	const Msh *m_grass = msh_get("d_grass"), *m_reed = msh_get("d_reed"), *m_pebble = msh_get("d_pebble"), *m_crystal = msh_get("d_crystal"), *m_merlon = msh_get("d_merlon");
	for (int i = 0; i < s->map.n; i++) {
		HKey k = s->map.key[i]; int q = HQ(k), r = HR(k);
		int h = hgt GI(k); if (!h) continue;
		const char *col = s->map.val[i];
		char layers[16]; int nl = 0; for (const char *c = col; *c && nl < 15; c++) if (*c != 't') layers[nl++] = *c;
		layers[nl] = 0;
		float x, z; hexW(q, r, &x, &z);
		float y = h * LHU; colTop GI(k) = y;
		int tt = layers[h - 1];
		int nh[6]; for (int d = 0; d < 6; d++) nh[d] = H_of(q + NB6[d][0], r + NB6[d][1]);
		float occ[6];
		for (int c = 0; c < 6; c++) { float f = 1; int sides[2] = { (c + 5) % 6, c }; for (int j = 0; j < 2; j++) { int d = nh[sides[j]] - h; if (d > 0) f *= 1 - fminf(.5f, .2f + .1f * d); } occ[c] = f; }
		if (tt == 'w') {
			/* the surface: a hex cut into 4 rows of small triangles, with how close each point is to the shore */
			float yw = y - .045f; bool shoreSide[6];
			for (int d = 0; d < 6; d++) { int nq = q + NB6[d][0], nr = r + NB6[d][1]; HKey nk = HK(nq, nr); const char *nc = ht_get(&s->map, nk); int nt = 0; for (const char *c = nc; c && *c; c++) if (*c != 't') nt = *c; shoreSide[d] = !nc || H_of(nq, nr) != h || nt != 'w'; }
			float Vv[6][2]; for (int c = 0; c < 6; c++) { Vv[c][0] = x + cosf(VA[c]); Vv[c][1] = z + sinf(VA[c]); }
			const int n = 4; int idx[6][5][5];
			for (int c = 0; c < 6; c++) for (int u = 0; u <= n; u++) for (int v = 0; v <= u; v++) {
				const float *a = Vv[c], *b = Vv[(c + 1) % 6];
				float px = x + (a[0] - x) * u / n + (b[0] - a[0]) * v / n, pz = z + (a[1] - z) * u / n + (b[1] - a[1]) * v / n;
				float sh = 0;
				for (int e = 0; e < 6; e++) { if (!shoreSide[e]) continue; const float *A = Vv[e], *B = Vv[(e + 1) % 6]; float ex = B[0] - A[0], ez = B[1] - A[1], L = hypotf(ex, ez); float d = fabsf((px - A[0]) * ez - (pz - A[1]) * ex) / L; sh = fmaxf(sh, 1 - fminf(1, d / .32f)); }
				/* points shared with the neighbouring wedge reuse its vertex */
				int found = -1;
				if (u == 0 && c > 0) found = idx[0][0][0];
				else if (v == 0 && c > 0) found = idx[c - 1][u][u];
				else if (v == u && c == 5) found = idx[0][u][0];
				idx[c][u][v] = found >= 0 ? found : w_add(px, yw, pz, sh);
			}
			for (int c = 0; c < 6; c++) for (int u = 0; u < n; u++) for (int v = 0; v <= u; v++) {
				w_tri(idx[c][u][v], idx[c][u + 1][v], idx[c][u + 1][v + 1]);
				if (v < u) w_tri(idx[c][u][v], idx[c][u + 1][v + 1], idx[c][u][v + 1]);
			}
			/* the bed under it */
			Mesh *bd = &meshes[MT_BED]; float yb = (h - 1) * LHU + .03f; float Cb[3] = { x, yb, z };
			float bc[3]; gray(bc, 1); float bo[3]; gray(bo, .7f);
			for (int c = 0; c < 6; c++) {
				int j = (c + 1) % 6; float A[3] = { x + cosf(VA[c]) * RT, yb, z + sinf(VA[c]) * RT }, B[3] = { x + cosf(VA[j]) * RT, yb, z + sinf(VA[j]) * RT };
				float uv[3][2] = {{Cb[0] / TS, Cb[2] / TS},{A[0] / TS, A[2] / TS},{B[0] / TS, B[2] / TS}};
				tri3(bd, Cb, A, B, up, bc, bo, bo, uv, 1);
			}
		} else {
			Mesh *m = &meshes[MT_TOP + terr_index(tt)];
			float C[3] = { x, y, z }, I[6][3], O[6][3];
			for (int c = 0; c < 6; c++) { I[c][0] = x + cosf(VA[c]) * RB; I[c][1] = y; I[c][2] = z + sinf(VA[c]) * RB; O[c][0] = x + cosf(VA[c]) * RT; O[c][1] = y - BEV; O[c][2] = z + sinf(VA[c]) * RT; }
			for (int c = 0; c < 6; c++) {
				int j = (c + 1) % 6;
				float c0[3], ci[3], cj[3]; gray(c0, 1); gray(ci, occ[c]); gray(cj, occ[j]);
				float uv[3][2] = {{C[0] / TS, C[2] / TS},{I[c][0] / TS, I[c][2] / TS},{I[j][0] / TS, I[j][2] / TS}};
				tri3(m, C, I[c], I[j], up, c0, ci, cj, uv, 1);
				float e[3] = { cosf(NA[c]), 1.15f, sinf(NA[c]) }; float l = sqrtf(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]); e[0] /= l; e[1] /= l; e[2] /= l;
				float oj[3], oi[3]; gray(oj, occ[j] * .9f); gray(oi, occ[c] * .9f);
				float uv1[3][2] = {{I[c][0] / TS, I[c][2] / TS},{I[j][0] / TS, I[j][2] / TS},{O[j][0] / TS, O[j][2] / TS}}, uv2[3][2] = {{I[c][0] / TS, I[c][2] / TS},{O[j][0] / TS, O[j][2] / TS},{O[c][0] / TS, O[c][2] / TS}};
				tri3(m, I[c], I[j], O[j], e, ci, cj, oj, uv1, 1);
				tri3(m, I[c], O[j], O[c], e, ci, oj, oi, uv2, 1);
			}
		}
		/* sides: only the layers that stick up above that neighbour */
		float uo = frnd(q, r, 7) * 4;
		for (int sd = 0; sd < 6; sd++) {
			int n2 = nh[sd] < h ? nh[sd] : h; if (n2 >= h) continue;
			float nrm[3] = { cosf(NA[sd]), 0, sinf(NA[sd]) }; float a0 = VA[sd], a1 = VA[(sd + 1) % 6];
			for (int L = n2; L < h; L++) {
				int t = layers[L];
				Mesh *m = &meshes[MT_SIDE + terr_index(t)];
				float y0 = L * LHU, y1 = L == h - 1 ? y - BEV : (L + 1) * LHU;
				float p0[3] = { x + cosf(a0) * RT, y1, z + sinf(a0) * RT }, p1[3] = { x + cosf(a1) * RT, y1, z + sinf(a1) * RT }, p2[3] = { p1[0], y0, p1[2] }, p3[3] = { p0[0], y0, p0[2] };
				float u0 = uo + sd * .5f, u1 = u0 + .5f, v1 = y1 / LHU, v0 = y0 / LHU;
				float bot = L == n2 ? .5f : .85f;
				float sc[3]; hexcol(hb_terr[terr_index(t)].side, sc);
				float ct[3] = { sc[0], sc[1], sc[2] }, cb[3] = { sc[0] * powf(bot, 1 / 2.2f), sc[1] * powf(bot, 1 / 2.2f), sc[2] * powf(bot, 1 / 2.2f) };
				float uv1[3][2] = {{u0, v1},{u1, v1},{u1, v0}}, uv2[3][2] = {{u0, v1},{u1, v0},{u0, v0}};
				tri3(m, p0, p1, p2, nrm, ct, ct, cb, uv1, 1);
				tri3(m, p0, p2, p3, nrm, ct, cb, cb, uv2, 1);
			}
		}
		/* the PC game's scenery, placed by its own rules */
#define RND(i) frnd(q, r, (i))
		bool tree = strchr(col, 't') != NULL;
		if (tree) {
			bool pine = tt == 'n' || tt == 'i' || tt == 'r';
			if (ntrees == cap_trees) { cap_trees = cap_trees ? cap_trees * 2 : 64; trees = realloc(trees, sizeof(Tree) * (size_t)cap_trees); }
			Tree *T = &trees[ntrees++];
			T->x = x; T->y = y; T->z = z; T->sc = .9f + RND(3) * .25f; T->ry = RND(4) * TAU; T->pine = pine; T->phase = RND(9) * TAU;
			if (tt == 'n') { T->tint[0] = .92f; T->tint[1] = .97f; T->tint[2] = 1; }
			else if (pine) { T->tint[0] = .75f + RND(5) * .2f; T->tint[1] = .9f; T->tint[2] = .8f; }
			else { T->tint[0] = .8f + RND(5) * .35f; T->tint[1] = .85f + RND(6) * .3f; T->tint[2] = .75f + RND(7) * .2f; }
		}
		Mtx M;
		#define SPOT(i, r0, r1, ox, oz) do { float a_ = RND(i) * TAU, d_ = (r0) + ((r1) - (r0)) * sqrtf(RND((i) + 50)); ox = x + cosf(a_) * d_; oz = z + sinf(a_) * d_; } while (0)
		if (tt == 'g') for (int j = 0; j < (int)lrintf(10 * DN); j++) {
			float a, b; SPOT(j + 10, tree ? .35f : 0, .86f, a, b); float sc = .75f + RND(j + 40) * .7f;
			float tint[3] = { .8f + RND(j + 60) * .4f, .85f + RND(j + 70) * .35f, .7f + RND(j + 80) * .3f };
			compose(M, a, y, b, 0, RND(j + 30) * TAU, 0, sc, sc, sc); merge_msh(m_grass, M, tint);
		}
		if (tt == 'm') for (int j = 0; j < (int)fmaxf(s->map.n > 450 ? 1 : 3, lrintf(8 * DN)); j++) {   /* reeds: at least 3 a marsh hex, but not on the big boards (their 72 triangles add up) */
			float a, b; SPOT(j + 10, .5f, .86f, a, b); float sc = .8f + RND(j + 40) * .6f;
			float tint[3] = { .9f + RND(j + 60) * .2f, .9f, .8f };
			compose(M, a, y, b, 0, RND(j + 30) * TAU, 0, sc, sc, sc); merge_msh(m_reed, M, tint);
		}
		if (tt == 'd' || tt == 'r' || tt == 's' || tt == 'n') {
			int cnt = (int)fmaxf(1, lrintf((tt == 'r' ? 5 : 3) * fminf(1.3f, DN)));
			for (int j = 0; j < cnt; j++) {
				float a, b; SPOT(j + 10, .45f, .85f, a, b);
				float g0[3]; if (tt == 'd') { g0[0] = .16f; g0[1] = .11f; g0[2] = .07f; } else if (tt == 's') { g0[0] = .45f; g0[1] = .36f; g0[2] = .22f; } else if (tt == 'n') { g0[0] = .75f; g0[1] = .8f; g0[2] = .86f; } else { g0[0] = .16f; g0[1] = .16f; g0[2] = .18f; }
				float sc = (tt == 'r' ? 1.2f : .9f) * (.55f + RND(j + 20) * .8f), v = .8f + RND(j + 90) * .4f;
				float tint[3] = { g0[0] * v, g0[1] * v, g0[2] * v };
				compose(M, a, y, b, 0, RND(j + 30) * TAU, 0, sc, sc * .6f, sc * (.8f + RND(j + 33) * .4f)); merge_msh(m_pebble, M, tint);
			}
		}
		if (tt == 'x') for (int cl = 0; cl < 2; cl++) {
			float a = RND(cl + 10) * TAU + cl * 3.14159265f, d = .62f; float cx = x + cosf(a) * d, cz = z + sinf(a) * d;
			for (int j = 0; j < 4; j++) {
				float sc = .5f + RND(cl * 9 + j) * .7f;
				compose(M, cx + (RND(cl * 9 + j + 3) - .5f) * .2f, y, cz + (RND(cl * 9 + j + 5) - .5f) * .2f, (RND(cl * 9 + j + 13) - .5f) * .6f, RND(j + 7) * TAU, (RND(cl * 9 + j + 17) - .5f) * .6f, sc, sc * (.7f + RND(j + 11) * .8f), sc);
				merge_msh(m_crystal, M, NULL);
			}
		}
		if (tt == 'c') for (int sd = 0; sd < 6; sd++) {
			if (nh[sd] >= h) continue;
			float a0 = VA[sd], a1 = VA[(sd + 1) % 6];
			float ang = atan2f(sinf(a1) - sinf(a0), cosf(a1) - cosf(a0));
			for (int f = 0; f < 2; f++) {
				float t = f ? .73f : .27f, ex = cosf(a0) + (cosf(a1) - cosf(a0)) * t, ez = sinf(a0) + (sinf(a1) - sinf(a0)) * t;
				compose(M, x + ex * .86f, y, z + ez * .86f, 0, -ang, 0, 1, 1, 1); merge_msh(m_merlon, M, NULL);
			}
		}
#undef RND
	}
	/* structures, from the PC game's makeStructure() */
	for (int i = 0; i < s->strc.n; i++) {
		HKey k = s->strc.key[i]; int q = HQ(k), r = HR(k);
		if (!hgt GI(k)) continue;
		float x, z; hexW(q, r, &x, &z); float y = colTop GI(k);
		const char *t = s->strc.val[i]; char name[24]; float ry = 0;
		if (!strcmp(t, "wall") || !strcmp(t, "bridge")) {
			/* walls run toward a neighbouring wall; bridges span toward dry land */
			bool wall = !strcmp(t, "wall"); float a = 1e9f;
			for (int d = 0; d < 6 && a > 1e8f; d++) {
				HKey nk = HK(q + NB6[d][0], r + NB6[d][1]);
				if (wall) { const char *sv = ht_get(&s->strc, nk); if (sv && !strcmp(sv, "wall")) a = NA[d]; }
				else { const char *mc = ht_get(&s->map, nk); int nt = 0; for (const char *c = mc; c && *c; c++) if (*c != 't') nt = *c; if (mc && nt != 'w') a = NA[d]; }
			}
			ry = a > 1e8f ? (wall ? -3.14159265f / 6 : 0) : -a;
			snprintf(name, sizeof name, "st_%s", t);
		} else if (!strcmp(t, "ruins") || !strcmp(t, "shrine")) snprintf(name, sizeof name, "st_%s%d", t, (int)(frnd(q, r, 77) * 4) & 3);
		else snprintf(name, sizeof name, "st_%s", t);
		Mtx M; compose(M, x, y, z, 0, ry, 0, 1, 1, 1);
		merge_msh(msh_get(name), M, NULL);
	}
	/* holiday decorations */
	for (int i = 0; i < s->deco.n; i++) {
		HKey k = s->deco.key[i]; int q = HQ(k), r = HR(k);
		if (!hgt GI(k)) continue;
		const char *mc = ht_get(&s->map, k); int tt = 0; for (const char *c = mc; c && *c; c++) if (*c != 't') tt = *c;
		if (tt == 'w' || tt == 'l') continue;
		float x, z; hexW(q, r, &x, &z);
		/* Huge and Epic boards carry three or four times the decorations: lighter copies */
		char name[24]; snprintf(name, sizeof name, "dc_%s%d%s", s->deco.val[i], (int)(frnd(q, r, 78) * 3) % 3, s->map.n > 450 ? "@400" : "");
		Mtx M; compose(M, x, colTop GI(k), z, 0, 0, 0, 1, 1, 1);
		merge_msh(msh_get(name), M, NULL);
	}
	/* The seams. Between two hexes of the same height there is a gap of 0.026 (about a
	 * tenth of a pixel when a whole Epic board is in view), so it came out as broken,
	 * stair-stepped dark lines. Each seam is covered by a strip: a core as wide as the gap,
	 * fully dark, and an edge on each side that fades to nothing. The edges' outer vertices
	 * carry a matrix index that pushes them out across the seam by about a pixel and a half
	 * at the current zoom (draw_seams loads those matrices every frame; there are only six
	 * directions, so six matrices), so every seam is a soft, unbroken line
	 * with no CPU work per seam. */
	{
		typedef struct { float x, z, y; s8 d; } Seam;
		Seam *sm = malloc(sizeof(Seam) * (size_t)(s->map.n * 3 + 1)); int ns = 0;
		for (int i = 0; i < s->map.n && sm; i++) {
			HKey k = s->map.key[i]; int q = HQ(k), r = HR(k), h = hgt GI(k); if (!h) continue;
			int tt = 0; for (const char *c = s->map.val[i]; *c; c++) if (*c != 't') tt = *c;
			if (tt == 'w') continue;
			for (int d = 0; d < 3; d++) {   /* each pair once */
				int nq = q + NB6[d][0], nr = r + NB6[d][1]; if (H_of(nq, nr) != h) continue;
				const char *nc = ht_get(&s->map, HK(nq, nr)); int nt = 0; for (const char *c = nc; c && *c; c++) if (*c != 't') nt = *c;
				if (!nc || nt == 'w') continue;
				float x, z; hexW(q, r, &x, &z);
				sm[ns++] = (Seam){ x, z, colTop GI(k) - BEV + .002f, (s8)d };
			}
		}
		if (ns) {
			int nvq = ns * 12;   /* three quads a seam */
			u32 cap = dl_cap(nvq, 11);   /* matrix index 1, position 3 x s16, colour RGBA8 */
			GX_SetVtxAttrFmt(GX_VTXFMT4, GX_VA_POS, GX_POS_XYZ, GX_S16, 7);
			GX_SetVtxAttrFmt(GX_VTXFMT4, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
			seam_dl = memalign(32, cap); memset(seam_dl, 0, cap); DCInvalidateRange(seam_dl, cap);
			GX_BeginDispList(seam_dl, cap);
			const float HG = (1 - RT) * .866f;   /* half the gap */
			for (int i0 = 0; i0 < nvq; i0 += DL_BATCH) {
				int n = nvq - i0 < DL_BATCH ? nvq - i0 : DL_BATCH;
				GX_Begin(GX_QUADS, GX_VTXFMT4, (u16)n);
				for (int si = i0 / 12; si < (i0 + n) / 12; si++) {
					const Seam *e = &sm[si]; int d = e->d;
					float ux = cosf(NA[d]), uz = sinf(NA[d]);
					float c0x = e->x + cosf(VA[d]), c0z = e->z + sinf(VA[d]), c1x = e->x + cosf(VA[(d + 1) % 6]), c1z = e->z + sinf(VA[(d + 1) % 6]);
					/* across the seam: A outer, A core, B core, B outer; along: corner 0, corner 1 */
					float off[4] = { -HG, -HG, HG, HG }; u8 mi[4] = { (u8)(1 + (d + 3) % 6), 0, 0, (u8)(1 + d) }, al[4] = { 0, 255, 255, 0 };
					for (int qd = 0; qd < 3; qd++) {
						int a = qd, bq = qd + 1, ord[4][2] = { { a, 0 }, { a, 1 }, { bq, 1 }, { bq, 0 } };
						for (int v = 0; v < 4; v++) {
							int col = ord[v][0]; float cx = ord[v][1] ? c1x : c0x, cz = ord[v][1] ? c1z : c0z;
							float px = cx + ux * off[col], pz = cz + uz * off[col];
							GX_MatrixIndex1x8(GX_PNMTX0 + 3 * mi[col]);
							GX_Position3s16((s16)lrintf(px * 128), (s16)lrintf(e->y * 128), (s16)lrintf(pz * 128));
							GX_Color4u8(0, 0, 0, al[col]);
						}
					}
				}
				GX_End();
			}
			seam_dl_size = GX_EndDispList();
			if (!seam_dl_size) { free(seam_dl); seam_dl = NULL; }
		}
		free(sm);
	}
	/* the felt table under the board */
	{
		Mesh *m = &meshes[MT_TABLE]; float Rw = board_R * SQ3 + 1.3f, rad = Rw * 2.6f + 20; float C[3] = { 0, -.003f, 0 }, w[3] = { 1, 1, 1 };
		for (int i = 0; i < 48; i++) {
			float a0 = TAU * i / 48, a1 = TAU * (i + 1) / 48;
			float A[3] = { cosf(a0) * rad, -.003f, sinf(a0) * rad }, B[3] = { cosf(a1) * rad, -.003f, sinf(a1) * rad };
			float uv[3][2] = {{0, 0},{A[0] / 3.f, A[2] / 3.f},{B[0] / 3.f, B[2] / 3.f}};
			tri3(m, C, A, B, up, w, w, w, uv, 1);
		}
	}
	for (int i = 0; i < MT_COUNT; i++) mesh_compile(&meshes[i]);
#ifndef GEKKO
	if (getenv("HB_MESHLOG")) { for (int i = 0; i < MT_COUNT; i++) for (Mesh *m = &meshes[i]; m; m = m->next) fprintf(stderr, "mesh %d: nv %d ni %d\n", i, m->nv, m->ni); fprintf(stderr, "water: nv %d ni %d\n", nwv, nwix); for (int j = 0; j < dbg_n; j++) fprintf(stderr, "merged %p %ld\n", (void *)dbg_m[j], dbg_t[j]); }
#endif
	/* the water's buffer: filled once. Nothing in it moves: the ripples, the glint and the
	 * foam's flicker are all done by Flipper (indirect texturing and scrolling texture matrices) */
	free(wvert); free(wbuf[0]); free(wdl); free(wband); wvert = NULL; wbuf[0] = NULL; wdl = NULL; wdl_size = 0; wband = NULL;
	if (nwv) {
		wvert = calloc((size_t)nwv, sizeof(V)); wband = calloc((size_t)nwv, 1);
		size_t vb = (sizeof(V) * (size_t)nwv + 31) & ~(size_t)31;
		wbuf[0] = memalign(32, vb);
		water_fill();
		/* 9 bytes a vertex: the wave band's matrix index, then four 16-bit indices */
		u32 cap = dl_cap(nwix, 9);
		wdl = memalign(32, cap); memset(wdl, 0, cap); DCInvalidateRange(wdl, cap);
		GX_BeginDispList(wdl, cap);
		for (int i0 = 0; i0 < nwix; i0 += DL_BATCH) {
			int n = nwix - i0 < DL_BATCH ? nwix - i0 : DL_BATCH;
			GX_Begin(GX_TRIANGLES, GX_VTXFMT3, (u16)n);
			for (int i = i0; i < i0 + n; i++) { u16 x = wix[i]; GX_MatrixIndex1x8(GX_PNMTX0 + 3 * wband[x]); GX_Position1x16(x); GX_Normal1x16(x); GX_Color1x16(x); GX_TexCoord1x16(x); }
			GX_End();
		}
		wdl_size = GX_EndDispList();
		if (!wdl_size) { free(wdl); wdl = NULL; }
		free(wvert); free(wband); wvert = NULL; wband = NULL;   /* only needed to build */
	}
}

/* ------------------------------------------------------------ figures on the board */
enum { AN_MOVE = 1, AN_DROP = 2, AN_LUNGE = 4, AN_SHAKE = 8, AN_DIE = 16 };
typedef struct {
	char id[HB_IDLEN]; int card, o; HKey k; int hp;
	float x, y, z;                 /* where it stands */
	float fx, fy, fz;              /* where a move started */
	float yaw, tyaw;
	float mv0, mvd, dr0, ln0, lndir[2], sh0, die0; bool lnranged;
	bool alive, dying;
} Fig3;
static Fig3 f3[HB_MAXUNITS]; static int nf3;
static float now_ms;
static double last_roll = -1; static char last_game[96];
static int turn_card = -1, turn_seat = -1, cur_phase = -1;
static float base_big(int card) {
	const HbCard *c = &hb_cards[card];
	static const char *bigk[] = {"brute","construct","treant","dragon","kraken","serpent","wbeast","rider"}; static const float bigv[] = {1.25f,1.2f,1.25f,1.3f,1.2f,1.15f,1.1f,1.1f};
	float big = c->kind == 0 ? 1 : .8f;
	for (int i = 0; i < 8; i++) if (!strcmp(c->body, bigk[i])) big *= bigv[i];
	return big;
}
static float fig_top(const Fig3 *f) { const Fig *fg = fig_get(f->card); float big = base_big(f->card); return .105f + (fg ? fg->top : 40) * big / 40.f; }
static Fig3 *fig_by_id(const char *id) { for (int i = 0; i < nf3; i++) if (!strcmp(f3[i].id, id)) return &f3[i]; return NULL; }

/* ------------------------------------------------------------ effects */
enum { FX_RING, FX_SHOT, FX_MIST, FX_MRING, FX_NUM, FX_DROPS, FX_CROWN, FX_WRING, FX_FOAM };
#define NPART 48
typedef struct {
	int kind; float t0, d;
	float at[3], to[3]; GXColor c; float sz, top; bool dmg;
	int n; float base[NPART][3], vel[NPART][3]; u8 pc[NPART];
	char txt[8];
} Fx;
static Fx fxs[48]; static int nfx;
static u32 rng = 2463534242u;
static float rf(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (rng & 0xffffff) / 16777216.f; }
static Fx *fx_new(int kind, float t0, float d) {
	if (nfx >= 48) { memmove(fxs, fxs + 1, sizeof(Fx) * 47); nfx = 47; }
	Fx *f = &fxs[nfx++]; memset(f, 0, sizeof *f); f->kind = kind; f->t0 = t0; f->d = d; return f;
}
static void hit_mist(Fig3 *t, int w, float t0) {
	bool dmg = w > 0; float top = fmaxf(.45f, fig_top(t)); float bx = t->x, by = t->y + top * .55f, bz = t->z;
	Fx *f = fx_new(FX_MIST, t0, dmg ? 1400 : 1250); f->dmg = dmg; f->top = top; f->n = NPART;
	static const u8 RED[3][3] = {{219,15,13},{158,5,8},{255,56,31}}, BLUE[3][3] = {{31,102,255},{13,61,217},{77,153,255}};
	for (int i = 0; i < NPART; i++) {
		float a = rf() * TAU, e = (rf() - .35f) * 1.2f, sp = top * ((dmg ? .75f : .5f) + rf() * (dmg ? 1.1f : .6f)), r = rf() * top * .15f;
		f->base[i][0] = bx + cosf(a) * r; f->base[i][1] = by + (rf() - .5f) * top * .45f; f->base[i][2] = bz + sinf(a) * r;
		f->vel[i][0] = cosf(a) * cosf(e) * sp; f->vel[i][1] = top * (dmg ? .25f : .45f) + sinf(e) * sp * .55f; f->vel[i][2] = sinf(a) * cosf(e) * sp;
		f->pc[i] = (u8)(i % 3);
	}
	f->c = dmg ? (GXColor){ RED[0][0], RED[0][1], RED[0][2], 255 } : (GXColor){ BLUE[0][0], BLUE[0][1], BLUE[0][2], 255 };
	Fx *ring = fx_new(FX_MRING, t0, 900); ring->at[0] = t->x; ring->at[1] = t->y + .12f; ring->at[2] = t->z; ring->c = dmg ? (GXColor){ 212, 24, 15, 255 } : (GXColor){ 58, 140, 255, 255 };
	Fx *num = fx_new(FX_NUM, t0 + 80, 1600); num->at[0] = t->x; num->at[1] = t->y + top * .92f; num->at[2] = t->z; num->dmg = dmg;
	num->sz = fmaxf(.42f, top * .62f) * (dmg ? 1 + fminf(w, 4) * .08f : .92f); num->top = top;
	if (dmg) snprintf(num->txt, sizeof num->txt, "-%d", w); else snprintf(num->txt, sizeof num->txt, "0");
}
static void fx_flash(Fig3 *t, GXColor c, Fig3 *from) {
	Fx *f = fx_new(FX_RING, now_ms + 240, 520); f->at[0] = t->x; f->at[1] = t->y + .14f; f->at[2] = t->z; f->c = c;
	if (from && hdist(from->k, t->k) > 1) {
		Fx *s = fx_new(FX_SHOT, now_ms + 80, 260); s->c = c;
		s->at[0] = from->x; s->at[1] = from->y + fig_top(from) * .62f; s->at[2] = from->z;
		s->to[0] = t->x; s->to[1] = t->y + fig_top(t) * .55f; s->to[2] = t->z;
	}
}
static void splash(float x, float y, float z, float t0, bool big) {
	float sz = big ? 1.25f : 1, y0 = y - .03f;
	Fx *f = fx_new(FX_DROPS, t0, 1100); f->n = 32; f->sz = sz; f->top = y0;
	for (int i = 0; i < f->n; i++) {
		float a = rf() * TAU, r = .25f + rf() * .25f, upv = 2.2f + rf() * 2.6f, out = .6f + rf() * 1.3f;
		f->base[i][0] = x + cosf(a) * r; f->base[i][1] = y0 + .05f; f->base[i][2] = z + sinf(a) * r;
		f->vel[i][0] = cosf(a) * out * sz; f->vel[i][1] = upv * sz * (i % 4 == 0 ? 1.3f : 1); f->vel[i][2] = sinf(a) * out * sz;
	}
	Fx *c = fx_new(FX_CROWN, t0, 620); c->at[0] = x; c->at[1] = y0; c->at[2] = z; c->sz = sz;
	for (int j = 0; j < 3; j++) { Fx *w = fx_new(FX_WRING, t0 + j * 220, 1200 + j * 250); w->at[0] = x; w->at[1] = y0 + .015f; w->at[2] = z; w->sz = sz; }
	Fx *fo = fx_new(FX_FOAM, t0, 900); fo->at[0] = x; fo->at[1] = y0 + .012f; fo->at[2] = z; fo->sz = sz;
}

static void sync_units(const HbState *s) {
	char gid[96]; snprintf(gid, sizeof gid, "%s|%s|%.0f", s->code, s->host, s->born);
	bool battle = s->phase == PH_BATTLE;
	if (strcmp(gid, last_game)) { nf3 = 0; nfx = 0; snprintf(last_game, sizeof last_game, "%s", gid); last_roll = s->has_roll && s->roll.present ? s->roll.id : -1; }
	for (int i = 0; i < nf3; i++) f3[i].alive = false;
	for (int i = 0; i < s->nunits; i++) {
		const Unit *u = &s->units[i];
		if (u->hp <= 0 || u->k == HNONE) continue;
		Fig3 *f = fig_by_id(u->id);
		if (f && (f->o != u->o || f->card != u->card)) { *f = f3[--nf3]; f = NULL; }
		float x, z; hexW(HQ(u->k), HR(u->k), &x, &z); float y = colTop GI(u->k);
		if (!f) {
			if (nf3 >= HB_MAXUNITS) continue;
			f = &f3[nf3++]; memset(f, 0, sizeof *f);
			snprintf(f->id, sizeof f->id, "%s", u->id); f->card = u->card; f->o = u->o; f->k = u->k; f->hp = u->hp;
			f->x = x; f->y = y; f->z = z; f->dr0 = now_ms; f->mv0 = -1e9f; f->ln0 = f->sh0 = -1e9f;
		} else if (f->k != u->k) {
			/* a move: from where it shows now */
			float t = f->mvd > 0 ? fminf(1, (now_ms - f->mv0) / f->mvd) : 1, e = t < .5f ? 2 * t * t : 1 - powf(-2 * t + 2, 2) / 2;
			float cx = f->fx + (f->x - f->fx) * e, cy = f->fy + (f->y - f->fy) * e, cz = f->fz + (f->z - f->fz) * e;
			if (t >= 1) { cx = f->x; cy = f->y; cz = f->z; }
			f->fx = cx; f->fy = cy; f->fz = cz; f->k = u->k; f->mv0 = now_ms;
			f->mvd = 430 + sqrtf((x - cx) * (x - cx) + (y - cy) * (y - cy) + (z - cz) * (z - cz)) * 40;
			f->x = x; f->y = y; f->z = z;
			if (battle && top_of(u->k) == 'w') splash(x, y, z, now_ms + f->mvd * .9f, hb_cards[u->card].hp >= 5);
		} else { f->x = x; f->y = y; f->z = z; }
		if (u->hp < f->hp && battle) f->sh0 = now_ms;
		f->hp = u->hp; f->alive = true; f->dying = false;
	}
	for (int i = 0; i < nf3; i++) if (!f3[i].alive && !f3[i].dying) {
		if (battle) { f3[i].dying = true; f3[i].die0 = now_ms; } else { f3[i] = f3[--nf3]; i--; }
	}
	/* facing: the nearest enemy, or the middle of the board */
	for (int i = 0; i < nf3; i++) {
		Fig3 *f = &f3[i]; if (!f->alive) continue;
		int best = -1, bd = 1 << 30;
		for (int e = 0; e < nf3; e++) if (f3[e].alive && f3[e].o != f->o) { int d = hdist(f3[e].k, f->k); if (d < bd) { bd = d; best = e; } }
		float bx = best >= 0 ? f3[best].x : 0, bz = best >= 0 ? f3[best].z : 0;
		if (fabsf(bx - f->x) + fabsf(bz - f->z) > .01f) f->tyaw = atan2f(-(bz - f->z), bx - f->x);
	}
	/* a new roll: the attacker lunges (or draws back to shoot), the targets shake, flash and show the wounds */
	double rid = s->has_roll && s->roll.present ? s->roll.id : -1;
	if (rid != last_roll) {
		if (last_roll >= 0 && rid >= 0 && s->roll.has_by) {
			Fig3 *ar = fig_by_id(s->roll.by); Fig3 *tg[HB_MAXDICE]; int ntg = 0;
			for (int i = 0; i < s->roll.ntg; i++) { Fig3 *t = fig_by_id(s->roll.tg[i]); if (t) tg[ntg++] = t; }
			if (ar && ntg) {
				float dx = tg[0]->x - ar->x, dz = tg[0]->z - ar->z, l = hypotf(dx, dz); if (l < 1e-4f) l = 1;
				ar->lndir[0] = dx / l; ar->lndir[1] = dz / l; ar->tyaw = atan2f(-dz, dx); ar->ln0 = now_ms + 60; ar->lnranged = hdist(ar->k, tg[0]->k) > 1;
				bool mend = !strcmp(s->roll.t, "Mend");
				for (int i = 0; i < ntg; i++) {
					Fig3 *t = tg[i]; t->sh0 = now_ms + 240;
					const RollRow *row = NULL; for (int r = 0; r < s->roll.nrows; r++) if (s->roll.rows[r].has_hit && !strcmp(s->roll.rows[r].tid, t->id)) row = &s->roll.rows[r];
					fx_flash(t, mend ? (GXColor){ 105, 255, 138, 255 } : (row && row->w == 0 ? (GXColor){ 74, 156, 255, 255 } : (GXColor){ 255, 90, 64, 255 }), ar);
					if (!mend) { if (row) hit_mist(t, row->w, now_ms + 250); if (row && row->rip) hit_mist(ar, 1, now_ms + 700); }
				}
			}
		}
		last_roll = rid;
	}
}

/* ------------------------------------------------------------ camera */
static BoardCam cam = { -18, 48, 1, 0, 0 };
static Mtx view; static Mtx44 proj;
static float vx0, vy0, vw = 640, vh = 440;   /* the board's part of the screen */
BoardCam *board_cam(void) { return &cam; }
void board_cam_reset(void) { cam.yaw = -18; cam.pitch = 48; cam.zoom = 1; cam.panx = cam.pany = 0; }
static float fit_D, fit_offx, fit_offy;
/* the parts of the picture covered by the interface (the floating panel, the hints, the
 * labels): the board fits, centres and is kept in view inside what's left */
static float ins_l, ins_t, ins_r, ins_b;
void board_set_insets(float l, float t, float r, float b) { ins_l = l; ins_t = t; ins_r = r; ins_b = b; }
static void fit_cam(float yaw, float p, float asp, float Rw, float th) {
	/* the PC game's fitCam: the distance that fits the whole board, and how far to shift it */
	float top = 24 + ins_t, bot = 24 + ins_b, sl = 20 + ins_l, sr = 20 + ins_r;
	float ay = 1 - 2 * top / vh, by = -1 + 2 * bot / vh, span = fmaxf(.2f, ay - by);
	float xl = -1 + 2 * sl / vw, xr = 1 - 2 * sr / vw; if (xr - xl < .2f) { float m = (xl + xr) / 2; xl = m - .1f; xr = m + .1f; }
	float cp = cosf(p), sp = sinf(p), cy = cosf(yaw), sy = sinf(yaw);
	float fx = -sy * cp, fy = -sp, fz = -cy * cp; float rx = -fz, rz = fx; float rl = hypotf(rx, rz); if (rl < 1e-6f) rl = 1; rx /= rl; rz /= rl;
	float ux = -rz * fy, uy = rz * fx - rx * fz, uz = rx * fy;
	enum { NBK = 96 }; float far_[NBK][3]; bool has[NBK]; memset(has, 0, sizeof has);
	for (int i = 0; i < shown.map.n; i++) {
		HKey k = shown.map.key[i]; float x, z; hexW(HQ(k), HR(k), &x, &z);
		for (int c = 0; c < 6; c++) {
			float a = 3.14159265f / 6 + c * 3.14159265f / 3, px = x + cosf(a), pz = z + sinf(a), d = px * px + pz * pz;
			int b = (int)floorf((atan2f(pz, px) + 3.14159265f) / TAU * NBK) % NBK;
			if (!has[b] || d > far_[b][2]) { has[b] = true; far_[b][0] = px; far_[b][1] = pz; far_[b][2] = d; }
		}
	}
	float PT[NBK * 2 + 80][3]; int np = 0, nh = 0;
	for (int b = 0; b < NBK; b++) if (has[b]) { nh++; for (int k = 0; k < 2; k++) { PT[np][0] = far_[b][0]; PT[np][1] = (k ? 1.6f : -.6f) - .5f; PT[np][2] = far_[b][1]; np++; } }
	if (nh < 12) { float Rb = Rw - .35f; for (int i = 0; i < 40; i++) { float a = i / 40.f * TAU; PT[np][0] = Rb * cosf(a); PT[np][1] = -.5f; PT[np][2] = Rb * sinf(a); np++; } }
	float lo = Rw * .2f, hi = Rw * 30; float ex0 = 0, ex1 = 0, ey0 = 0, ey1 = 0;
	for (int it = 0; it < 32; it++) {
		float m = (lo + hi) / 2, x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f; bool ok = true;
		for (int i = 0; i < np; i++) {
			float vxx = PT[i][0] + fx * m, vyy = PT[i][1] + fy * m, vzz = PT[i][2] + fz * m, zz = vxx * fx + vyy * fy + vzz * fz;
			if (zz <= .05f) { ok = false; break; }
			float X = (vxx * rx + vzz * rz) / (zz * th * asp), Y = (vxx * ux + vyy * uy + vzz * uz) / (zz * th);
			x0 = fminf(x0, X); x1 = fmaxf(x1, X); y0 = fminf(y0, Y); y1 = fmaxf(y1, Y);
		}
		if (ok && x1 - x0 <= xr - xl && y1 - y0 <= span) { hi = m; ex0 = x0; ex1 = x1; ey0 = y0; ey1 = y1; } else lo = m;
	}
	float yc = (ey0 + ey1) / 2, yt = (ay + by) / 2, xc = (ex0 + ex1) / 2;
	fit_D = hi; fit_offy = (yt - yc) * vh / 2; fit_offx = (xc - (xl + xr) / 2) * vw / 2;
}
static float eye[3];
#define FOV_T .26794919f   /* tan(15 degrees): half the 30-degree vertical field of view */
static void update_cam(void) {
	float yaw = cam.yaw * DEG, p = cam.pitch * DEG, asp = vw / vh, Rw = board_R * SQ3 + 1.3f, th = tanf(30 * DEG / 2);
	fit_cam(yaw, p, asp, Rw, th);
	float D = fit_D / cam.zoom;
	guVector tg = { 0, .5f, 0 }, upv = { 0, 1, 0 };
	guVector e = { tg.x + D * sinf(yaw) * cosf(p), tg.y + D * sinf(p), tg.z + D * cosf(yaw) * cosf(p) };
	eye[0] = e.x; eye[1] = e.y; eye[2] = e.z;
	guLookAt(view, &e, &upv, &tg);
	float nearz = fmaxf(.05f, D * .02f), farz = D + Rw * 4 + 40;
	guPerspective(proj, 30, asp, nearz, farz);
	/* setViewOffset: the picture moves by the pan and the fit's offset */
	float ox = -cam.panx + fit_offx, oy = -cam.pany + fit_offy;
	float dx = -2 * ox / vw, dy = 2 * oy / vh;
	proj[0][2] += -dx; proj[1][2] += -dy;   /* clip.x += dx * clip.w, and clip.w = -eye.z */
}
void board_cam_update(void) { if (vw > 0 && vh > 0) update_cam(); }
static void to_screen(const float *w, float *sx, float *sy, float *depth) {
	float e[3]; for (int r = 0; r < 3; r++) e[r] = view[r][0] * w[0] + view[r][1] * w[1] + view[r][2] * w[2] + view[r][3];
	float c[4]; for (int r = 0; r < 4; r++) c[r] = proj[r][0] * e[0] + proj[r][1] * e[1] + proj[r][2] * e[2] + proj[r][3];
	float iw = fabsf(c[3]) > 1e-6f ? 1 / c[3] : 1e6f;
	*sx = vx0 + vw * .5f * (1 + c[0] * iw); *sy = vy0 + vh * .5f * (1 - c[1] * iw); if (depth) *depth = -e[2];
}

/* ------------------------------------------------------------ drawing helpers */
static void setup_lights(const Mtx v) {
	/* the PC game's sun, a cool rim, and its hemisphere light's sky (from above) and ground (from below) */
	struct { float d[3]; GXColor c; } L[4] = {
		{ { LD[0], LD[1], LD[2] }, { 255, 228, 190, 255 } },
		{ { 30 / 47.6f, 14 / 47.6f, 34 / 47.6f }, { 70, 86, 115, 255 } },
		{ { 0, 1, 0 }, { 120, 125, 140, 255 } },
		{ { 0, -1, 0 }, { 40, 32, 20, 255 } },
	};
	for (int i = 0; i < 4; i++) {
		guVector d = { L[i].d[0] * 100000.f, L[i].d[1] * 100000.f, L[i].d[2] * 100000.f };
		guVector o; guVecMultiply((MtxP)v, &d, &o);
		GXLightObj lo; GX_InitLightPos(&lo, o.x, o.y, o.z); GX_InitLightColor(&lo, L[i].c);
		GX_InitLightAttn(&lo, 1, 0, 0, 1, 0, 0);
		GX_LoadLightObj(&lo, (u8)(1 << i));
	}
	GX_SetChanAmbColor(GX_COLOR0A0, (GXColor){ 52, 52, 58, 255 });
}
static void lit(bool on) {
	if (on) GX_SetChanCtrl(GX_COLOR0, GX_ENABLE, GX_SRC_REG, GX_SRC_VTX, GX_LIGHT0 | GX_LIGHT1 | GX_LIGHT2 | GX_LIGHT3, GX_DF_CLAMP, GX_AF_NONE);
	else GX_SetChanCtrl(GX_COLOR0, GX_DISABLE, GX_SRC_REG, GX_SRC_VTX, GX_LIGHTNULL, GX_DF_NONE, GX_AF_NONE);
	GX_SetChanCtrl(GX_ALPHA0, GX_DISABLE, GX_SRC_REG, GX_SRC_VTX, GX_LIGHTNULL, GX_DF_NONE, GX_AF_NONE);
}
/* the four attributes of a terrain vertex all come through one index */
static void terrain_vtx_fmt(void) {
	GX_SetVtxAttrFmt(GX_VTXFMT3, GX_VA_POS, GX_POS_XYZ, GX_S16, 7);
	GX_SetVtxAttrFmt(GX_VTXFMT3, GX_VA_NRM, GX_NRM_XYZ, GX_S8, 6);
	GX_SetVtxAttrFmt(GX_VTXFMT3, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
	GX_SetVtxAttrFmt(GX_VTXFMT3, GX_VA_TEX0, GX_TEX_ST, GX_S16, 10);
}
static void vtx_arrays(void *vbuf) {
	GX_ClearVtxDesc();
	GX_SetVtxDesc(GX_VA_POS, GX_INDEX16); GX_SetVtxDesc(GX_VA_NRM, GX_INDEX16); GX_SetVtxDesc(GX_VA_CLR0, GX_INDEX16); GX_SetVtxDesc(GX_VA_TEX0, GX_INDEX16);
	GX_SetArray(GX_VA_POS, (u8 *)vbuf + offsetof(V, p), sizeof(V)); GX_SetArray(GX_VA_NRM, (u8 *)vbuf + offsetof(V, n), sizeof(V));
	GX_SetArray(GX_VA_CLR0, (u8 *)vbuf + offsetof(V, c), sizeof(V)); GX_SetArray(GX_VA_TEX0, (u8 *)vbuf + offsetof(V, t), sizeof(V));
	GX_InvVtxCache();
}

/* ---- shadows */
#define SH_SRC 384               /* drawn this big into the EFB... */
#define SH_TEX 192               /* ...and copied out at half size, box-filtered */
static u8 *sh_img; static GXTexObj sh_tex; static bool sh_ok, sh_dirty = true, sh_anim; static Mtx sh_tm;
static bool shadows_on(void) { return sh_img && !low_detail; }
/* TEV: stage 0 the texture (or not) times the vertex/lit colour; then the shadow, then a tint */
static void tev_setup(bool tex, bool shadow, bool tint) {
	int st = 0;
	if (tex) { GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0); GX_SetTevOp(GX_TEVSTAGE0, GX_MODULATE); }
	else { GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLOR0A0); GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR); }
	st = 1;
	int ntg = tex ? 1 : 0;
	if (shadow && shadows_on()) {
		GX_LoadTexObj(&sh_tex, GX_TEXMAP1);
		GX_LoadTexMtxImm(sh_tm, GX_TEXMTX0, GX_MTX2x4);
		GX_SetTexCoordGen(GX_TEXCOORD0 + ntg, GX_TG_MTX2x4, GX_TG_POS, GX_TEXMTX0);
		GX_SetTevOrder(GX_TEVSTAGE0 + st, GX_TEXCOORD0 + ntg, GX_TEXMAP1, GX_COLORNULL);
		GX_SetTevColorIn(GX_TEVSTAGE0 + st, GX_CC_ZERO, GX_CC_CPREV, GX_CC_TEXC, GX_CC_ZERO);
		GX_SetTevColorOp(GX_TEVSTAGE0 + st, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
		GX_SetTevAlphaIn(GX_TEVSTAGE0 + st, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_APREV);
		GX_SetTevAlphaOp(GX_TEVSTAGE0 + st, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
		ntg++; st++;
	}
	if (tint) {
		GX_SetTevOrder(GX_TEVSTAGE0 + st, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLORNULL);
		GX_SetTevKColorSel(GX_TEVSTAGE0 + st, GX_TEV_KCSEL_K1); GX_SetTevKAlphaSel(GX_TEVSTAGE0 + st, GX_TEV_KASEL_K1_A);
		GX_SetTevColorIn(GX_TEVSTAGE0 + st, GX_CC_ZERO, GX_CC_CPREV, GX_CC_KONST, GX_CC_ZERO);
		GX_SetTevColorOp(GX_TEVSTAGE0 + st, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
		GX_SetTevAlphaIn(GX_TEVSTAGE0 + st, GX_CA_ZERO, GX_CA_APREV, GX_CA_KONST, GX_CA_ZERO);
		GX_SetTevAlphaOp(GX_TEVSTAGE0 + st, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
		st++;
	}
	GX_SetNumTexGens(ntg); GX_SetNumTevStages(st);
	if (tex) GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
}
/* true when a chunk's box is wholly off the board's part of the screen */
static void to_screen(const float *w, float *sx, float *sy, float *depth);
static bool off_view(const Mesh *m) {
	int l = 0, r = 0, t = 0, b = 0, bh = 0;
	for (int i = 0; i < 8; i++) {
		float p[3] = { i & 1 ? m->bmax[0] : m->bmin[0], i & 2 ? m->bmax[1] : m->bmin[1], i & 4 ? m->bmax[2] : m->bmin[2] }, sx, sy, d;
		to_screen(p, &sx, &sy, &d);
		if (d <= .01f) { bh++; continue; }
		l += sx < vx0; r += sx > vx0 + vw; t += sy < vy0; b += sy > vy0 + vh;
	}
	if (bh) return bh == 8;   /* partly behind the eye: keep it */
	return l == 8 || r == 8 || t == 8 || b == 8;
}
extern int board_tris_drawn;
#ifndef GEKKO
#define DRAWN(m) (board_tris_drawn += (m)->ntri)
#else
#define DRAWN(m) ((void)0)
#endif
static bool any_dl(const Mesh *m) { for (; m; m = m->next) if (m->dl) return true; return false; }
static void draw_mesh(Mesh *m, GXTexObj *t, bool tex, bool shadow) {
	if (!any_dl(m)) return;
	if (tex && t) GX_LoadTexObj(t, GX_TEXMAP0);
	tev_setup(tex && t, shadow, false);
	for (; m; m = m->next) { if (!m->dl || off_view(m)) continue; DRAWN(m); vtx_arrays(m->vbuf); GX_CallDispList(m->dl, m->dl_size); }
}
/* the same, but a texture matrix scrolls the texture (lava) and a tint multiplies (pulsing glows) */
static void draw_mesh_fx(Mesh *m, GXTexObj *t, bool tex, bool shadow, float su, float sv, GXColor tint) {
	if (!any_dl(m)) return;
	if (tex && t) GX_LoadTexObj(t, GX_TEXMAP0);
	GX_SetTevKColor(GX_KCOLOR1, tint);
	tev_setup(tex && t, shadow, true);
	if (tex && t) { Mtx tm; guMtxIdentity(tm); tm[0][3] = su; tm[1][3] = sv; GX_LoadTexMtxImm(tm, GX_TEXMTX1, GX_MTX2x4); GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_TEXMTX1); }
	for (; m; m = m->next) { if (!m->dl || off_view(m)) continue; DRAWN(m); vtx_arrays(m->vbuf); GX_CallDispList(m->dl, m->dl_size); }
}

/* the lathe-turned base in the seat's colour, with flock on top (in model space) */
static void draw_base(float rb, int seat, bool flat) {
	float sc[3]; hexcol(hb_seat_color[seat < 0 ? 0 : seat % 6], sc);
	GX_ClearVtxDesc(); GX_SetVtxDesc(GX_VA_POS, GX_DIRECT); GX_SetVtxDesc(GX_VA_NRM, GX_DIRECT); GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
	GX_SetVtxAttrFmt(GX_VTXFMT4, GX_VA_POS, GX_POS_XYZ, GX_F32, 0); GX_SetVtxAttrFmt(GX_VTXFMT4, GX_VA_NRM, GX_NRM_XYZ, GX_F32, 0); GX_SetVtxAttrFmt(GX_VTXFMT4, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
	if (!flat) tev_setup(false, false, false);
	const int n = 32; u8 r = (u8)(sc[0] * 255), g = (u8)(sc[1] * 255), b = (u8)(sc[2] * 255);
	GX_Begin(GX_QUADS, GX_VTXFMT4, n * 4 * 2);
	for (int i = 0; i < n; i++) {
		float a0 = TAU * i / n, a1 = TAU * (i + 1) / n, c0 = cosf(a0), s0 = sinf(a0), c1 = cosf(a1), s1 = sinf(a1);
		GX_Position3f32(c0 * rb, 0, s0 * rb); GX_Normal3f32(c0, 0, s0); GX_Color4u8(r, g, b, 255);
		GX_Position3f32(c1 * rb, 0, s1 * rb); GX_Normal3f32(c1, 0, s1); GX_Color4u8(r, g, b, 255);
		GX_Position3f32(c1 * rb, .075f, s1 * rb); GX_Normal3f32(c1, 0, s1); GX_Color4u8(r, g, b, 255);
		GX_Position3f32(c0 * rb, .075f, s0 * rb); GX_Normal3f32(c0, 0, s0); GX_Color4u8(r, g, b, 255);
		float ri = rb - .025f;
		GX_Position3f32(c0 * rb, .075f, s0 * rb); GX_Normal3f32(c0 * .8f, .6f, s0 * .8f); GX_Color4u8(r, g, b, 255);
		GX_Position3f32(c1 * rb, .075f, s1 * rb); GX_Normal3f32(c1 * .8f, .6f, s1 * .8f); GX_Color4u8(r, g, b, 255);
		GX_Position3f32(c1 * ri, .105f, s1 * ri); GX_Normal3f32(c1 * .8f, .6f, s1 * .8f); GX_Color4u8(r, g, b, 255);
		GX_Position3f32(c0 * ri, .105f, s0 * ri); GX_Normal3f32(c0 * .8f, .6f, s0 * .8f); GX_Color4u8(r, g, b, 255);
	}
	GX_End();
	if (flat) return;
	if (flock_ok) {
		GX_ClearVtxDesc(); GX_SetVtxDesc(GX_VA_POS, GX_DIRECT); GX_SetVtxDesc(GX_VA_NRM, GX_DIRECT); GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT); GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
		GX_SetVtxAttrFmt(GX_VTXFMT4, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
		GX_LoadTexObj(&tex_flock, GX_TEXMAP0); tev_setup(true, false, false);
	}
	float rr = rb * .86f;
	GX_Begin(GX_TRIANGLEFAN, GX_VTXFMT4, n + 2);
	GX_Position3f32(0, .107f, 0); GX_Normal3f32(0, 1, 0); GX_Color4u8(255, 255, 255, 255); if (flock_ok) GX_TexCoord2f32(.5f, .5f);
	for (int i = 0; i <= n; i++) {
		float a = -TAU * i / n;
		GX_Position3f32(cosf(a) * rr, .107f, sinf(a) * rr); GX_Normal3f32(0, 1, 0); GX_Color4u8(255, 255, 255, 255);
		if (flock_ok) GX_TexCoord2f32(.5f + cosf(a) * .5f, .5f + sinf(a) * .5f);
	}
	GX_End();
}
/* where a figure stands this frame, and how it's turned, tilted and scaled */
typedef struct { float x, y, z, yaw, tilt, scl, lift; bool show; } Pose;
static float ease(float t) { return t < .5f ? 2 * t * t : 1 - powf(-2 * t + 2, 2) / 2; }
static Pose pose_of(Fig3 *f, float now) {
	Pose P = { f->x, f->y, f->z, f->yaw, 0, 1, 0, true };
	float dy = 0;
	if (f->mvd > 0 && now - f->mv0 < f->mvd) {
		float p = fmaxf(0, (now - f->mv0) / f->mvd), e = ease(p);
		P.x = f->fx + (f->x - f->fx) * e; P.y = f->fy + (f->y - f->fy) * e; P.z = f->fz + (f->z - f->fz) * e;
		float dist = sqrtf((f->x - f->fx) * (f->x - f->fx) + (f->y - f->fy) * (f->y - f->fy) + (f->z - f->fz) * (f->z - f->fz));
		dy += sinf(3.14159265f * p) * (.45f + dist * .08f);
	}
	if (now - f->dr0 < 520) { float p = fmaxf(0, (now - f->dr0) / 520), e = 1 - powf(1 - p, 3); dy += (1 - e) * 2.2f + sinf(p * TAU) * (1 - p) * .06f; }
	if (now >= f->ln0 && now - f->ln0 < 380) { float p = (now - f->ln0) / 380, k = sinf(3.14159265f * p) * (f->lnranged ? -.08f : .32f); P.x += f->lndir[0] * k; P.z += f->lndir[1] * k; }
	if (now >= f->sh0 && now - f->sh0 < 420) { float p = (now - f->sh0) / 420, k = (1 - p) * .06f; P.x += sinf(now * .09f) * k; P.z += cosf(now * .11f) * k; }
	if (f->dying) {
		float p = fminf(1, (now - f->die0) / 900);
		P.tilt = ease(fminf(1, p * 1.6f)) * 1.45f; dy -= fmaxf(0, p - .5f) * 2 * .5f; P.scl = p > .55f ? 1 - (p - .55f) / .45f : 1;
		if (p >= 1) P.show = false;
	}
	P.y += dy;
	const Fig *fg = fig_get(f->card);
	if (fg && fg->lift > 0) P.lift = sinf(now / 650 + strlen(f->id)) * .035f;
	return P;
}
static void fig_matrices(Fig3 *f, const Pose *P, const Mtx v, Mtx mv, Mtx nm, Mtx base_mv, Mtx base_nm) {
	float big = base_big(f->card), k = big / 40.f;
	Mtx T, R, tilt, S, m;
	guMtxIdentity(T); T[0][3] = P->x; T[1][3] = P->y; T[2][3] = P->z;
	guMtxScale(S, P->scl, P->scl, P->scl);
	guMtxRotRad(R, 'y', P->yaw); guMtxRotRad(tilt, 'x', P->tilt);
	Mtx turn; guMtxConcat(R, tilt, turn);
	/* the base: T * S */
	guMtxConcat(T, S, m); guMtxConcat((MtxP)v, m, base_mv);
	guMtxCopy((MtxP)v, base_nm); base_nm[0][3] = base_nm[1][3] = base_nm[2][3] = 0;
	/* the figure: T * S * turn(.105 up) * scale(k) */
	Mtx up; guMtxIdentity(up); up[1][3] = .105f + P->lift;
	Mtx a, b, ks; guMtxConcat(m, up, a); guMtxConcat(a, turn, b); guMtxScale(ks, k, k, k); guMtxConcat(b, ks, a);
	guMtxConcat((MtxP)v, a, mv);
	Mtx rn; guMtxConcat((MtxP)v, turn, rn); guMtxCopy(rn, nm); nm[0][3] = nm[1][3] = nm[2][3] = 0;
}

/* ---- trees: per tree, a gentle sway (a shear that grows with height) */
static void tree_matrix(const Tree *T, float now, bool sway, Mtx out) {
	Mtx M; compose(M, T->x, T->y, T->z, 0, T->ry, 0, T->sc, T->sc, T->sc);
	if (sway) {
		float s = now / 1000, wx = T->x, wz = T->z;
		float g = fsin(wx * .45f + s * .9f) * .5f + fsin(wz * .37f - s * .7f) * .5f, w = fsin(s * 2.3f + wx * 1.7f + wz * 1.3f) * .6f + fsin(s * 3.7f + wx * 3.1f) * .25f;
		float amp = T->pine ? .025f : .03f, k = amp / 1.8f;
		Mtx sh; guMtxIdentity(sh); sh[0][1] = (w * .6f + g * .8f + .5f) * k; sh[2][1] = (w * .4f + g * .3f) * k * .6f;
		guMtxConcat(sh, M, out);
		/* (the shear acts in world space about the ground: move it to the tree's foot) */
		out[0][3] -= sh[0][1] * T->y; out[2][3] -= sh[2][1] * T->y;
	} else guMtxCopy(M, out);
}
static void draw_trees(const Mtx v, float now, bool shadow_pass) {
	const Msh *trunk = msh_get("d_trunk"), *round_ = msh_get("d_round"), *pine = msh_get("d_pine");
	for (int i = 0; i < ntrees; i++) {
		const Tree *T = &trees[i]; Mtx M, mv, nm;
		tree_matrix(T, now, !shadow_pass && !low_detail, M);
		guMtxConcat((MtxP)v, M, mv);
		Mtx inv; guMtxInverse(mv, inv); guMtxTranspose(inv, nm); nm[0][3] = nm[1][3] = nm[2][3] = 0;
		if (shadow_pass) { GXColor k = { 0, 0, 0, 255 }; msh_draw(trunk, mv, nm, k, false); msh_draw(T->pine ? pine : round_, mv, nm, k, false); continue; }
		msh_draw(trunk, mv, nm, (GXColor){ 255, 255, 255, 255 }, false);
		GXColor tc = { (u8)fminf(255, powf(T->tint[0], 1 / 2.2f) * 235), (u8)fminf(255, powf(T->tint[1], 1 / 2.2f) * 235), (u8)fminf(255, powf(T->tint[2], 1 / 2.2f) * 235), 255 };
		msh_draw(T->pine ? pine : round_, mv, nm, tc, false);
	}
}

/* ---- the water. The vertices are flat and never change; the foam's shore mask rides in
 * the vertex alpha. Everything that moves is done per pixel by the GPU:
 *  - a 64x64 bump texture holds the slopes of the PC game's wave sum (made tile-able);
 *    as an indirect texture, scrolled by a texture matrix, it bends the lookups of
 *  - the water texture (the ripples' refraction), and of
 *  - a sun-glint spot texture laid where the sun's reflection falls, so the glint breaks
 *    into sparkles as the waves pass, as the PC game's per-vertex specular does;
 *  - the bump texture read directly also flickers the foam. */
static float w_level, w_spot[2], w_spot_r;
/* The swell, moved by the GPU: every water vertex is tied to one of ten position matrices
 * (its band along the wave); each frame the CPU only works out ten small lifts, and
 * Flipper's transform unit moves the whole mesh. No vertex is touched by the CPU. */
#define WAVE_DX .8f
#define WAVE_DZ .6f
#define WAVE_LEN (2.6f * TS)
#define WAVE_AMP (.04f * TS)   /* how high the swell rises, in world units */
#define WAVE_SPEED .55f         /* waves a second */
static u8 *bump_img, *spot_img; static GXTexObj bump_tex, spot_tex; static bool wfx_ok;
static void water_fill(void) {
	double ysum = 0;
	for (int i = 0; i < nwv; i++) {
		const WV *w = &wv[i]; V *v = &wvert[i]; ysum += w->y0;
		float p[3] = { w->x, w->y0, w->z };
		for (int k = 0; k < 3; k++) v->p[k] = (s16)(p[k] * 128.f);
		v->n[0] = 0; v->n[1] = 63; v->n[2] = 0;
		float sm = w->shore < .55f ? 0 : (w->shore - .55f) / .45f; sm = sm * sm * (3 - 2 * sm);
		v->c[0] = v->c[1] = v->c[2] = 255;
		v->c[3] = (u8)fminf(255, sm * .75f * 255);
		v->t[0] = (s16)(w->x / TS * 1024); v->t[1] = (s16)(w->z / TS * 1024);
		/* the swell's band: where this vertex sits along the wave, in 9 steps; vertices
		 * at the shore keep still (band 9) so the water never parts from the land */
		float ph = (w->x * WAVE_DX + w->z * WAVE_DZ) / WAVE_LEN; ph -= floorf(ph);
		wband[i] = w->shore > .3f ? 9 : (u8)((int)(ph * 9) % 9);
	}
	w_level = nwv ? (float)(ysum / nwv) : 0;
	size_t vb = (sizeof(V) * (size_t)nwv + 31) & ~(size_t)31;
	vbuf_fill(wbuf[0], wvert, nwv);
	DCFlushRange(wbuf[0], vb);
}
static void water_fx_init(void) {
	/* the bump texture: slopes of four waves whose wave numbers are whole, so it tiles.
	 * IA8: A carries the x slope (the indirect S offset), I the z slope (T). */
	enum { B = 64, SP = 64, BLEV = 5 };   /* 64, 32, 16, 8 and 4 texels: IA8 tiles are 4x4 */
	bump_img = memalign(32, B * B * 2 * 4 / 3 + 64); spot_img = memalign(32, SP * SP);
	if (!bump_img || !spot_img) return;
	static const int K[4][2] = { {3, 2}, {-2, 3}, {1, -4}, {-5, -1} }; static const float A[4] = { 1, .7f, .45f, .3f };
	static float sx[B][B], sz[B][B]; float mx = 1e-6f;   /* static: 32 KB is too much for the stack */
	for (int y = 0; y < B; y++) for (int x = 0; x < B; x++) {
		float gx = 0, gz = 0;
		for (int k = 0; k < 4; k++) { float ph = TAU * (K[k][0] * x + K[k][1] * y) / B; float c = cosf(ph + k * 1.7f); gx += A[k] * K[k][0] * c; gz += A[k] * K[k][1] * c; }
		sx[y][x] = gx; sz[y][x] = gz; mx = fmaxf(mx, fmaxf(fabsf(gx), fabsf(gz)));
	}
	/* GX IA8 tiles: 4x4 texels, two bytes each (A, I). Then the smaller mipmap levels, each
	 * the average of the one above: far off, the ripples' slopes average out, so distant
	 * water stops sparkling pixel by pixel as the ripples scroll */
	u8 *o = bump_img;
	for (int lv = 0, n = B; lv < BLEV; lv++, n /= 2) {
		if (lv) for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
			sx[y][x] = (sx[2 * y][2 * x] + sx[2 * y][2 * x + 1] + sx[2 * y + 1][2 * x] + sx[2 * y + 1][2 * x + 1]) * .25f;
			sz[y][x] = (sz[2 * y][2 * x] + sz[2 * y][2 * x + 1] + sz[2 * y + 1][2 * x] + sz[2 * y + 1][2 * x + 1]) * .25f;
		}
		for (int ty = 0; ty < n; ty += 4) for (int tx = 0; tx < n; tx += 4) for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) {
			*o++ = (u8)lrintf(128 + 127 * sx[ty + y][tx + x] / mx); *o++ = (u8)lrintf(128 + 127 * sz[ty + y][tx + x] / mx);
		}
	}
	u32 bump_bytes = (u32)(o - bump_img);
	/* the glint: a soft spot, zero at its edge (the texture clamps). I8 tiles: 8x4 */
	o = spot_img;
	for (int ty = 0; ty < SP; ty += 4) for (int tx = 0; tx < SP; tx += 8) for (int y = 0; y < 4; y++) for (int x = 0; x < 8; x++) {
		float u = (tx + x + .5f) / SP * 2 - 1, v = (ty + y + .5f) / SP * 2 - 1, r = sqrtf(u * u + v * v);
		float t = r >= 1 ? 0 : 1 - r; t = t * t; t = t * t * (3 - 2 * t);
		*o++ = (u8)(t * 235);
	}
	DCFlushRange(bump_img, bump_bytes); DCFlushRange(spot_img, SP * SP);
	GX_InitTexObj(&bump_tex, bump_img, B, B, GX_TF_IA8, GX_REPEAT, GX_REPEAT, GX_TRUE);
	GX_InitTexObjLOD(&bump_tex, GX_LIN_MIP_LIN, GX_LINEAR, 0, BLEV - 1, 0, GX_FALSE, GX_TRUE, GX_ANISO_1);
	GX_InitTexObj(&spot_tex, spot_img, SP, SP, GX_TF_I8, GX_CLAMP, GX_CLAMP, GX_FALSE);
	GX_InitTexObjLOD(&spot_tex, GX_LINEAR, GX_LINEAR, 0, 0, 0, GX_FALSE, GX_FALSE, GX_ANISO_1);
	wfx_ok = true;
}
static void water_update(float now) {
	/* only the glint's place, once a frame: where the sun's mirror image falls on the water */
	(void)now;
	if (!nwv || LD[1] <= .01f) return;
	float t = (eye[1] - w_level) / LD[1];
	/* the eye looks down along (Lx, -Ly, Lz) to where the water mirrors the sun */
	w_spot[0] = eye[0] + t * LD[0]; w_spot[1] = eye[2] + t * LD[2];
	float dx = eye[0] - w_spot[0], dy = eye[1] - w_level, dz = eye[2] - w_spot[1];
	w_spot_r = sqrtf(dx * dx + dy * dy + dz * dz) * .2f;
}
static void draw_water(float now) {
	if (!wdl || !tex_ok[4]) return;
	float s = now / 1000.f;
	GX_LoadTexObj(&tex_top[4], GX_TEXMAP0);
	/* TC0: the water texture, drifting */
	Mtx tm; guMtxIdentity(tm); tm[0][3] = -s * .006f * 4; tm[1][3] = s * .004f * 4; GX_LoadTexMtxImm(tm, GX_TEXMTX1, GX_MTX2x4);
	GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_TEXMTX1);
	GX_SetTevKColor(GX_KCOLOR0, (GXColor){ 235, 247, 255, 209 });
	int ntg = 1, st = 0;
	if (wfx_ok) {
		GX_LoadTexObj(&spot_tex, GX_TEXMAP3); GX_LoadTexObj(&bump_tex, GX_TEXMAP2);
		/* TC1: the glint spot, from world position (x, z) around the sun's reflection */
		Mtx sm; memset(sm, 0, sizeof sm);
		float r = w_spot_r > .01f ? w_spot_r : 1;
		sm[0][0] = .5f / r; sm[0][3] = .5f - w_spot[0] * .5f / r;
		sm[1][2] = .5f / r; sm[1][3] = .5f - w_spot[1] * .5f / r;
		GX_LoadTexMtxImm(sm, GX_TEXMTX3, GX_MTX2x4);
		GX_SetTexCoordGen(GX_TEXCOORD1, GX_TG_MTX2x4, GX_TG_POS, GX_TEXMTX3);
		/* TC2: the bump map, a little under one tile a hex, drifting across the wind */
		Mtx bm; guMtxIdentity(bm); bm[0][0] = bm[1][1] = .55f; bm[0][3] = s * .045f; bm[1][3] = -s * .032f;
		GX_LoadTexMtxImm(bm, GX_TEXMTX2, GX_MTX2x4);
		GX_SetTexCoordGen(GX_TEXCOORD2, GX_TG_MTX2x4, GX_TG_TEX0, GX_TEXMTX2);
		ntg = 3;
		/* the indirect stage: the bump map's slopes, biased about zero, through two matrices:
		 * small offsets (texels) for the water texture, big ones for the glint's sparkle */
		GX_SetNumIndStages(1);
		GX_SetIndTexOrder(GX_INDTEXSTAGE0, GX_TEXCOORD2, GX_TEXMAP2);
		GX_SetIndTexCoordScale(GX_INDTEXSTAGE0, GX_ITS_1, GX_ITS_1);
		const f32 m0[2][3] = { { .5f, 0, 0 }, { 0, .5f, 0 } };
		GX_SetIndTexMatrix(GX_ITM_0, m0, -4);
		GX_SetIndTexMatrix(GX_ITM_1, m0, -1);
		/* stage 0: the water texture, bent; alpha: the shore's foam mask */
		GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
		GX_SetTevIndirect(GX_TEVSTAGE0, GX_INDTEXSTAGE0, GX_ITF_8, GX_ITB_ST, GX_ITM_0, GX_ITW_OFF, GX_ITW_OFF, GX_FALSE, GX_FALSE, GX_ITBA_OFF);
		GX_SetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_TEXC);
		GX_SetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
		GX_SetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_RASA);
		GX_SetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
		/* stage 1: the foam flickers with the bump map (read as a plain texture): mask x slope x 2 */
		GX_SetTevOrder(GX_TEVSTAGE1, GX_TEXCOORD2, GX_TEXMAP2, GX_COLORNULL);
		GX_SetTevDirect(GX_TEVSTAGE1);
		GX_SetTevColorIn(GX_TEVSTAGE1, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_CPREV);
		GX_SetTevColorOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
		GX_SetTevAlphaIn(GX_TEVSTAGE1, GX_CA_ZERO, GX_CA_APREV, GX_CA_TEXA, GX_CA_ZERO);
		GX_SetTevAlphaOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, GX_TRUE, GX_TEVPREV);
		/* stage 2: toward foam-white by the foam, plus the sparkling glint (bent hard);
		 * alpha .82 rising to 1 in the foam, and the glint is opaque */
		GX_SetTevOrder(GX_TEVSTAGE2, GX_TEXCOORD1, GX_TEXMAP3, GX_COLORNULL);
		GX_SetTevIndirect(GX_TEVSTAGE2, GX_INDTEXSTAGE0, GX_ITF_8, GX_ITB_ST, GX_ITM_1, GX_ITW_OFF, GX_ITW_OFF, GX_FALSE, GX_FALSE, GX_ITBA_OFF);
		GX_SetTevKColorSel(GX_TEVSTAGE2, GX_TEV_KCSEL_K0); GX_SetTevKAlphaSel(GX_TEVSTAGE2, GX_TEV_KASEL_K0_A);
		GX_SetTevColorIn(GX_TEVSTAGE2, GX_CC_CPREV, GX_CC_KONST, GX_CC_APREV, GX_CC_TEXC);
		GX_SetTevColorOp(GX_TEVSTAGE2, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
		GX_SetTevAlphaIn(GX_TEVSTAGE2, GX_CA_KONST, GX_CA_APREV, GX_CA_APREV, GX_CA_TEXA);
		GX_SetTevAlphaOp(GX_TEVSTAGE2, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
		st = 3;
	} else {
		/* without the effect textures: the plain look, foam from the vertex alpha */
		GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
		GX_SetTevKColorSel(GX_TEVSTAGE0, GX_TEV_KCSEL_K0); GX_SetTevKAlphaSel(GX_TEVSTAGE0, GX_TEV_KASEL_K0_A);
		GX_SetTevColorIn(GX_TEVSTAGE0, GX_CC_TEXC, GX_CC_KONST, GX_CC_RASA, GX_CC_ZERO);
		GX_SetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
		GX_SetTevAlphaIn(GX_TEVSTAGE0, GX_CA_KONST, GX_CA_RASA, GX_CA_RASA, GX_CA_ZERO);
		GX_SetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
		st = 1;
	}
	if (shadows_on()) {
		GX_LoadTexObj(&sh_tex, GX_TEXMAP1); GX_LoadTexMtxImm(sh_tm, GX_TEXMTX0, GX_MTX2x4);
		u8 tc = ntg == 3 ? GX_TEXCOORD3 : GX_TEXCOORD1;
		GX_SetTexCoordGen(tc, GX_TG_MTX2x4, GX_TG_POS, GX_TEXMTX0);
		GX_SetTevOrder(GX_TEVSTAGE0 + st, tc, GX_TEXMAP1, GX_COLORNULL);
		GX_SetTevDirect(GX_TEVSTAGE0 + st);
		GX_SetTevColorIn(GX_TEVSTAGE0 + st, GX_CC_ZERO, GX_CC_CPREV, GX_CC_TEXC, GX_CC_ZERO);
		GX_SetTevColorOp(GX_TEVSTAGE0 + st, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
		GX_SetTevAlphaIn(GX_TEVSTAGE0 + st, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_APREV);
		GX_SetTevAlphaOp(GX_TEVSTAGE0 + st, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
		ntg++; st++;
	}
	GX_SetNumTexGens(ntg); GX_SetNumTevStages(st);
	lit(false);
	vtx_arrays(wbuf[0]);
	GX_SetVtxDesc(GX_VA_PNMTXIDX, GX_DIRECT);
	{
		Mtx vn9; guMtxCopy(view, vn9); vn9[0][3] = vn9[1][3] = vn9[2][3] = 0;
		for (int k = 0; k < 10; k++) {
			Mtx t, m; guMtxIdentity(t);
			/* a band's lift: the swell at the middle of its ninth of the wavelength */
			if (k < 9) t[1][3] = WAVE_AMP * sinf(6.2831853f * ((k + .5f) / 9.f - s * WAVE_SPEED));
			guMtxConcat(view, t, m);
			GX_LoadPosMtxImm(m, GX_PNMTX0 + 3 * k); GX_LoadNrmMtxImm(vn9, GX_PNMTX0 + 3 * k);
		}
	}
	GX_CallDispList(wdl, wdl_size);
	/* back to one matrix for everything after */
	GX_SetVtxDesc(GX_VA_PNMTXIDX, GX_NONE);
	{ Mtx vn9; guMtxCopy(view, vn9); vn9[0][3] = vn9[1][3] = vn9[2][3] = 0; GX_LoadPosMtxImm(view, GX_PNMTX0); GX_LoadNrmMtxImm(vn9, GX_PNMTX0); GX_SetCurrentMtx(GX_PNMTX0); }
	/* leave the TEV as everything else expects it: no indirect lookups */
	if (wfx_ok) { GX_SetNumIndStages(0); for (int i = 0; i < 4; i++) GX_SetTevDirect(GX_TEVSTAGE0 + i); }
}

/* ---- overlays lying on the hex tops */
static void ov_begin(void) {
	lit(false);
	GX_ClearVtxDesc(); GX_SetVtxDesc(GX_VA_POS, GX_DIRECT); GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
	GX_SetVtxAttrFmt(GX_VTXFMT5, GX_VA_POS, GX_POS_XYZ, GX_F32, 0); GX_SetVtxAttrFmt(GX_VTXFMT5, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
	tev_setup(false, false, false);
}
static float hex_y(HKey k) { float y = colTop GI(k); if (top_of(k) == 'w') y -= .04f; return y; }
static void hex_poly(HKey k, float lift, float r0, float r1, GXColor c) {
	/* a flat ring (r0 > 0) or a filled hexagon (r0 = 0) lying on a hex's top */
	float x, z; hexW(HQ(k), HR(k), &x, &z); float y = hex_y(k) + lift;
	GX_Begin(GX_QUADS, GX_VTXFMT5, 24);
	for (int i = 0; i < 6; i++) {
		float a0 = VA[i], a1 = VA[(i + 1) % 6];
		GX_Position3f32(x + cosf(a0) * r1, y, z + sinf(a0) * r1); GX_Color4u8(c.r, c.g, c.b, c.a);
		GX_Position3f32(x + cosf(a1) * r1, y, z + sinf(a1) * r1); GX_Color4u8(c.r, c.g, c.b, c.a);
		GX_Position3f32(x + cosf(a1) * r0, y, z + sinf(a1) * r0); GX_Color4u8(c.r, c.g, c.b, c.a);
		GX_Position3f32(x + cosf(a0) * r0, y, z + sinf(a0) * r0); GX_Color4u8(c.r, c.g, c.b, c.a);
	}
	GX_End();
}
static void circ_ring(float x, float y, float z, float r0, float r1, GXColor c, bool dash) {
	const int n = 48; int cnt = 0; for (int i = 0; i < n; i++) if (!dash || i % 4 <= 1) cnt++;
	GX_Begin(GX_QUADS, GX_VTXFMT5, (u16)(cnt * 4));
	for (int i = 0; i < n; i++) {
		if (dash && i % 4 > 1) continue;
		float a0 = TAU * i / n, a1 = TAU * (i + 1) / n;
		GX_Position3f32(x + cosf(a0) * r1, y, z + sinf(a0) * r1); GX_Color4u8(c.r, c.g, c.b, c.a);
		GX_Position3f32(x + cosf(a1) * r1, y, z + sinf(a1) * r1); GX_Color4u8(c.r, c.g, c.b, c.a);
		GX_Position3f32(x + cosf(a1) * r0, y, z + sinf(a1) * r0); GX_Color4u8(c.r, c.g, c.b, c.a);
		GX_Position3f32(x + cosf(a0) * r0, y, z + sinf(a0) * r0); GX_Color4u8(c.r, c.g, c.b, c.a);
	}
	GX_End();
}

/* ---- the shadow map */
static void shadow_pass(float now) {
	if (!shadows_on()) return;
	float Rw = board_R * SQ3 + 1.3f, dist = Rw * 3 + 10;
	guVector e = { LD[0] * dist, LD[1] * dist, LD[2] * dist }, tg = { 0, 0, 0 }, upv = { 0, 1, 0 };
	Mtx lv; guLookAt(lv, &e, &upv, &tg);
	float half = Rw * 1.05f;
	Mtx44 op; guOrtho(op, half, -half, -half, half, 1, dist * 2 + 10);
	/* the texture matrix: world -> the shadow texture's u, v */
	for (int c = 0; c < 4; c++) { sh_tm[0][c] = lv[0][c] * .5f / half; sh_tm[1][c] = -lv[1][c] * .5f / half; sh_tm[2][c] = 0; }
	sh_tm[0][3] += .5f; sh_tm[1][3] += .5f;
	if (!sh_dirty) return;
	/* while things move, the shadow map is redrawn every other frame (30 times a second):
	 * the sun's pass is the costliest extra pass, and a shadow a frame behind can't be seen */
	static unsigned sh_frame;
	if (sh_anim && (sh_frame++ & 1)) return;
	sh_dirty = false;
	GX_SetViewport(0, 0, SH_SRC, SH_SRC, 0, 1); GX_SetScissor(0, 0, SH_SRC, SH_SRC);
	GX_LoadProjectionMtx(op, GX_ORTHOGRAPHIC);
	GX_SetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
	GX_SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);
	GX_SetCullMode(GX_CULL_NONE);
	GX_SetColorUpdate(GX_TRUE); GX_SetAlphaUpdate(GX_FALSE);
	GX_SetNumChans(1);
	/* lit ground: white everywhere... */
	Mtx id; guMtxIdentity(id); GX_LoadPosMtxImm(id, GX_PNMTX0); GX_SetCurrentMtx(GX_PNMTX0);
	ov_begin();
	GX_Begin(GX_QUADS, GX_VTXFMT5, 4);
	GX_Position3f32(-half, half, -dist); GX_Color4u8(255, 255, 255, 255); GX_Position3f32(half, half, -dist); GX_Color4u8(255, 255, 255, 255);
	GX_Position3f32(half, -half, -dist); GX_Color4u8(255, 255, 255, 255); GX_Position3f32(-half, -half, -dist); GX_Color4u8(255, 255, 255, 255);
	GX_End();
	/* ...then everything that casts, in the shadow's grey (unlit, the vertex colour replaced by the tint) */
	GX_SetChanCtrl(GX_COLOR0A0, GX_DISABLE, GX_SRC_REG, GX_SRC_REG, GX_LIGHTNULL, GX_DF_NONE, GX_AF_NONE);
	GX_SetChanMatColor(GX_COLOR0A0, (GXColor){ 118, 118, 122, 255 });
	GX_LoadPosMtxImm(lv, GX_PNMTX0);
	GX_SetNumTexGens(0); GX_SetNumTevStages(1);
	GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLOR0A0); GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
	terrain_vtx_fmt();
	int casters[] = { MT_SC_LIT, MT_SC_SIDE, MT_SC_BRICK };
	for (int i = 0; i < 3; i++) for (Mesh *m = &meshes[casters[i]]; m; m = m->next) if (m->dl) { vtx_arrays(m->vbuf); GX_CallDispList(m->dl, m->dl_size); }
	/* trees and figures: their own drawing, with the channel held to the grey */
	{
		const Msh *trunk = msh_get("d_trunk"), *round_ = msh_get("d_round"), *pine = msh_get("d_pine");
		for (int i = 0; i < ntrees; i++) {
			Mtx M, mv; tree_matrix(&trees[i], now, false, M); guMtxConcat(lv, M, mv);
			const Msh *ms[2] = { trunk, trees[i].pine ? pine : round_ };
			for (int j = 0; j < 2; j++) {
				const Msh *m = ms[j]; if (!m) continue;
				for (int gi = 0; gi < m->ng; gi++) {
					const MshGroup *g = &m->g[gi];
					Mtx sc, mm; guMtxScale(sc, g->scale_ / 32767.f, g->scale_ / 32767.f, g->scale_ / 32767.f); guMtxConcat(mv, sc, mm);
					GX_LoadPosMtxImm(mm, GX_PNMTX0);
					GX_SetVtxAttrFmt(GX_VTXFMT6, GX_VA_POS, GX_POS_XYZ, GX_S16, 0); GX_SetVtxAttrFmt(GX_VTXFMT6, GX_VA_NRM, GX_NRM_XYZ, GX_S8, 6); GX_SetVtxAttrFmt(GX_VTXFMT6, GX_VA_CLR0, GX_CLR_RGB, GX_RGB8, 0);
					GX_ClearVtxDesc(); GX_SetVtxDesc(GX_VA_POS, GX_INDEX16); GX_SetVtxDesc(GX_VA_NRM, GX_INDEX16); GX_SetVtxDesc(GX_VA_CLR0, GX_INDEX16);
					if (g->has_tex) { GX_SetVtxDesc(GX_VA_TEX0, GX_INDEX16); GX_SetArray(GX_VA_TEX0, g->guv, 4); }
					GX_SetArray(GX_VA_POS, g->gpos, 6); GX_SetArray(GX_VA_NRM, g->gnrm, 3); GX_SetArray(GX_VA_CLR0, g->gclr, 3); GX_InvVtxCache();
					GX_CallDispList(g->dl, g->dl_size);
				}
			}
		}
	}
	for (int i = 0; i < nf3; i++) {
		Fig3 *f = &f3[i]; if (!f->alive && !f->dying) continue;
		Pose P = pose_of(f, now); if (!P.show) continue;
		Mtx mv, nm, bmv, bnm; fig_matrices(f, &P, lv, mv, nm, bmv, bnm);
		const Fig *fg = fig_get(f->card); if (!fg) continue;
		if (fg->sh_dl) {
			/* the low-poly stand-in: the sun only sees an outline */
			Mtx s, ms; guMtxScale(s, fg->sh_scale / 32767.f, fg->sh_scale / 32767.f, fg->sh_scale / 32767.f); guMtxConcat(mv, s, ms);
			GX_LoadPosMtxImm(ms, GX_PNMTX0);
			GX_ClearVtxDesc(); GX_SetVtxDesc(GX_VA_POS, GX_INDEX16);
			GX_SetVtxAttrFmt(GX_VTXFMT7, GX_VA_POS, GX_POS_XYZ, GX_S16, 0);
			GX_SetArray(GX_VA_POS, fg->sh_pos, 6); GX_InvVtxCache();
			GX_CallDispList(fg->sh_dl, fg->sh_dl_size);
			GX_LoadPosMtxImm(bmv, GX_PNMTX0);
			draw_base(.6f * fminf(1.12f, base_big(f->card)), f->o, true);
			continue;
		}
		Mtx s, ms; guMtxScale(s, fg->scale / 32767.f, fg->scale / 32767.f, fg->scale / 32767.f); guMtxConcat(mv, s, ms);
		GX_LoadPosMtxImm(ms, GX_PNMTX0);
		GX_SetVtxAttrFmt(GX_VTXFMT2, GX_VA_POS, GX_POS_XYZ, GX_S16, 0); GX_SetVtxAttrFmt(GX_VTXFMT2, GX_VA_NRM, GX_NRM_XYZ, GX_S8, 6); GX_SetVtxAttrFmt(GX_VTXFMT2, GX_VA_CLR0, GX_CLR_RGB, GX_RGB8, 0);
		for (int gi = 0; gi < fg->ngroups; gi++) {
			FigGroup *g = &fg->g[gi]; if (g->mat == FM_CLEAR || g->mat == FM_GLOW) continue;
			GX_ClearVtxDesc(); GX_SetVtxDesc(GX_VA_POS, GX_INDEX16); GX_SetVtxDesc(GX_VA_NRM, GX_INDEX16); GX_SetVtxDesc(GX_VA_CLR0, GX_INDEX16);
			GX_SetArray(GX_VA_POS, g->pos, 6); GX_SetArray(GX_VA_NRM, g->nrm, 3); GX_SetArray(GX_VA_CLR0, g->clr[0], 3); GX_InvVtxCache();
			GX_CallDispList(g->dl, g->dl_size);
		}
		GX_LoadPosMtxImm(bmv, GX_PNMTX0);
		draw_base(.6f * fminf(1.12f, base_big(f->card)), f->o, true);
	}
	GX_PixModeSync();
	GX_SetTexCopySrc(0, 0, SH_SRC, SH_SRC);
	GX_SetTexCopyDst(SH_TEX, SH_TEX, GX_CTF_R8, GX_TRUE);
	GX_CopyTex(sh_img, GX_TRUE);
	GX_PixModeSync();
	GX_InvalidateTexAll();
	GX_SetAlphaUpdate(GX_TRUE);
}

/* ---- effects */
static void billboard(const float *p, float size, GXColor c, const Mtx v) {
	/* a camera-facing square in eye space */
	float e[3]; for (int r = 0; r < 3; r++) e[r] = v[r][0] * p[0] + v[r][1] * p[1] + v[r][2] * p[2] + v[r][3];
	float h = size / 2;
	GX_Position3f32(e[0] - h, e[1] + h, e[2]); GX_Color4u8(c.r, c.g, c.b, c.a); GX_TexCoord2f32(0, 0);
	GX_Position3f32(e[0] + h, e[1] + h, e[2]); GX_Color4u8(c.r, c.g, c.b, c.a); GX_TexCoord2f32(1, 0);
	GX_Position3f32(e[0] + h, e[1] - h, e[2]); GX_Color4u8(c.r, c.g, c.b, c.a); GX_TexCoord2f32(1, 1);
	GX_Position3f32(e[0] - h, e[1] - h, e[2]); GX_Color4u8(c.r, c.g, c.b, c.a); GX_TexCoord2f32(0, 1);
}
static void tex_quads_begin(GXTexObj *t) {
	lit(false);
	GX_ClearVtxDesc(); GX_SetVtxDesc(GX_VA_POS, GX_DIRECT); GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT); GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
	GX_SetVtxAttrFmt(GX_VTXFMT5, GX_VA_POS, GX_POS_XYZ, GX_F32, 0); GX_SetVtxAttrFmt(GX_VTXFMT5, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0); GX_SetVtxAttrFmt(GX_VTXFMT5, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
	GX_LoadTexObj(t, GX_TEXMAP0); tev_setup(true, false, false);
}
static void draw_fx(float now) {
	Mtx id; guMtxIdentity(id);
	GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_FALSE);
	GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
	for (int i = 0; i < nfx; i++) {
		Fx *f = &fxs[i]; float p = (now - f->t0) / f->d;
		if (p < 0 || p >= 1) continue;
		GXColor c = f->c;
		switch (f->kind) {
		case FX_RING: case FX_MRING: case FX_WRING: {
			GX_LoadPosMtxImm(view, GX_PNMTX0); ov_begin();
			float sc, a;
			if (f->kind == FX_RING) { sc = 1 + p * 2.4f; a = 1 - p; GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_ONE, GX_LO_CLEAR); circ_ring(f->at[0], f->at[1], f->at[2], .2f * sc, .32f * sc, (GXColor){ c.r, c.g, c.b, (u8)(255 * a) }, false); }
			else if (f->kind == FX_MRING) { sc = 1 + p * 1.6f; a = .7f * (1 - p); circ_ring(f->at[0], f->at[1], f->at[2], .25f * sc, .55f * sc, (GXColor){ c.r, c.g, c.b, (u8)(255 * a) }, false); }
			else { sc = 1 + p * 1.9f * f->sz; a = .95f * (1 - p) * (1 - p); circ_ring(f->at[0], f->at[1], f->at[2], .5f * sc, .62f * sc, (GXColor){ 255, 255, 255, (u8)(255 * a) }, false); }
			GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
			break;
		}
		case FX_SHOT: {
			if (!blob_ok) break;
			GX_LoadPosMtxImm(id, GX_PNMTX0); tex_quads_begin(&tex_blob);
			GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_ONE, GX_LO_CLEAR);
			float pos[3] = { f->at[0] + (f->to[0] - f->at[0]) * p, f->at[1] + (f->to[1] - f->at[1]) * p, f->at[2] + (f->to[2] - f->at[2]) * p };
			GX_Begin(GX_QUADS, GX_VTXFMT5, 8);
			billboard(pos, .45f, c, view); billboard(pos, .2f, (GXColor){ 255, 255, 255, 255 }, view);
			GX_End();
			GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
			break;
		}
		case FX_MIST: {
			if (!mist_ok) break;
			GX_LoadPosMtxImm(id, GX_PNMTX0); tex_quads_begin(&tex_mist);
			float T = p * f->d / 1000, dr = 1 - expf(-T * 2.2f), size = f->top * (.32f + p * (f->dmg ? .75f : .6f)) * .85f;
			float op = (f->dmg ? .95f : .9f) * fminf(1, p * 8) * (1 - p) * (1 - p * .3f);
			static const u8 RED[3][3] = {{219,15,13},{158,5,8},{255,56,31}}, BLUE[3][3] = {{31,102,255},{13,61,217},{77,153,255}};
			GX_Begin(GX_QUADS, GX_VTXFMT5, (u16)(f->n * 4));
			for (int j = 0; j < f->n; j++) {
				float pp[3] = { f->base[j][0] + f->vel[j][0] * dr / 2.2f, f->base[j][1] + f->vel[j][1] * dr / 2.2f + T * f->top * (f->dmg ? .08f : .25f), f->base[j][2] + f->vel[j][2] * dr / 2.2f };
				const u8 *cc = f->dmg ? RED[f->pc[j]] : BLUE[f->pc[j]];
				billboard(pp, size, (GXColor){ cc[0], cc[1], cc[2], (u8)(255 * op) }, view);
			}
			GX_End();
			break;
		}
		case FX_DROPS: {
			if (!drop_ok) break;
			GX_LoadPosMtxImm(id, GX_PNMTX0); tex_quads_begin(&tex_drop);
			float T = p * f->d / 1000, op = p < .75f ? 1 : 1 - (p - .75f) / .25f;
			GX_Begin(GX_QUADS, GX_VTXFMT5, (u16)(f->n * 4));
			for (int j = 0; j < f->n; j++) {
				float pp[3] = { f->base[j][0] + f->vel[j][0] * T, fmaxf(f->top, f->base[j][1] + f->vel[j][1] * T - 4.9f * T * T), f->base[j][2] + f->vel[j][2] * T };
				billboard(pp, .3f * f->sz * .6f, (GXColor){ 244, 251, 255, (u8)(255 * op) }, view);
			}
			GX_End();
			break;
		}
		case FX_CROWN: case FX_FOAM: {
			if (!drop_ok) break;
			GX_LoadPosMtxImm(view, GX_PNMTX0); tex_quads_begin(&tex_drop);
			if (f->kind == FX_FOAM) {
				float r = .8f * f->sz * (.7f + p * .8f); u8 a = (u8)(255 * .85f * (1 - p));
				GX_Begin(GX_QUADS, GX_VTXFMT5, 4);
				GX_Position3f32(f->at[0] - r, f->at[1], f->at[2] - r); GX_Color4u8(255, 255, 255, a); GX_TexCoord2f32(0, 0);
				GX_Position3f32(f->at[0] + r, f->at[1], f->at[2] - r); GX_Color4u8(255, 255, 255, a); GX_TexCoord2f32(1, 0);
				GX_Position3f32(f->at[0] + r, f->at[1], f->at[2] + r); GX_Color4u8(255, 255, 255, a); GX_TexCoord2f32(1, 1);
				GX_Position3f32(f->at[0] - r, f->at[1], f->at[2] + r); GX_Color4u8(255, 255, 255, a); GX_TexCoord2f32(0, 1);
				GX_End();
			} else {
				float e = sinf(fminf(1, p * 1.15f) * 3.14159265f), sx = 1 + p * .7f, h = .7f * f->sz * fmaxf(.001f, e);
				float r0 = .42f * f->sz * sx, r1 = .62f * f->sz * sx; u8 a = (u8)(255 * .6f * (1 - p * p));
				const int n = 28;
				GX_Begin(GX_QUADS, GX_VTXFMT5, n * 4);
				for (int j = 0; j < n; j++) {
					float a0 = TAU * j / n, a1 = TAU * (j + 1) / n;
					GX_Position3f32(f->at[0] + cosf(a0) * r0, f->at[1], f->at[2] + sinf(a0) * r0); GX_Color4u8(234, 247, 255, a); GX_TexCoord2f32(.5f, 1);
					GX_Position3f32(f->at[0] + cosf(a1) * r0, f->at[1], f->at[2] + sinf(a1) * r0); GX_Color4u8(234, 247, 255, a); GX_TexCoord2f32(.5f, 1);
					GX_Position3f32(f->at[0] + cosf(a1) * r1, f->at[1] + h, f->at[2] + sinf(a1) * r1); GX_Color4u8(234, 247, 255, a); GX_TexCoord2f32(.5f, .5f);
					GX_Position3f32(f->at[0] + cosf(a0) * r1, f->at[1] + h, f->at[2] + sinf(a0) * r1); GX_Color4u8(234, 247, 255, a); GX_TexCoord2f32(.5f, .5f);
				}
				GX_End();
			}
			break;
		}
		}
	}
}

/* ------------------------------------------------------------ the frame */
static Highlight hl_copy[1500]; static int nhl_copy;
/* The soft seams (see build_terrain): six matrices push the strips' outer edges out by about
 * a pixel at the current zoom; all of them are pulled a little towards the eye so
 * the strips win against the bevels they lie on. */
static void draw_seams(void) {
	if (!seam_dl) return;
#ifndef GEKKO
	if (getenv("HB_NOSEAMS")) return;
#endif
	float D = fit_D / cam.zoom, pxw = 2 * D * FOV_T / fmaxf(1, vh);   /* one pixel, in world units, at the board's centre */
	float gap_px = 2 * (1 - RT) * .866f / pxw;
	Mtx bias; guMtxIdentity(bias); bias[2][3] = 2.5f * pxw + .03f;   /* eye space: towards the eye */
	Mtx vb; guMtxConcat(bias, view, vb);
	GX_LoadPosMtxImm(vb, GX_PNMTX0);
	for (int d = 0; d < 6; d++) {
		Mtx t; guMtxIdentity(t); t[0][3] = cosf(NA[d]) * 1.1f * pxw; t[2][3] = sinf(NA[d]) * 1.1f * pxw;
		Mtx m; guMtxConcat(vb, t, m); GX_LoadPosMtxImm(m, GX_PNMTX0 + 3 * (1 + d));
	}
	GX_ClearVtxDesc();
	GX_SetVtxDesc(GX_VA_PNMTXIDX, GX_DIRECT); GX_SetVtxDesc(GX_VA_POS, GX_DIRECT); GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
	GX_SetVtxAttrFmt(GX_VTXFMT4, GX_VA_POS, GX_POS_XYZ, GX_S16, 7);
	GX_SetVtxAttrFmt(GX_VTXFMT4, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
	GX_SetNumChans(1); GX_SetNumTexGens(0); GX_SetNumTevStages(1);
	GX_SetChanCtrl(GX_COLOR0A0, GX_DISABLE, GX_SRC_REG, GX_SRC_VTX, GX_LIGHTNULL, GX_DF_NONE, GX_AF_NONE);
	/* about as dark as the gap reads from a little way off: a seam far narrower than a pixel
	 * is drawn lighter, as its share of the pixels it crosses would be */
	u8 a = (u8)(255 * fminf(.85f, .28f + .4f * gap_px));
	GX_SetTevKColor(GX_KCOLOR2, (GXColor){ 14, 16, 14, a });
	GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLOR0A0);
	GX_SetTevKColorSel(GX_TEVSTAGE0, GX_TEV_KCSEL_K2); GX_SetTevKAlphaSel(GX_TEVSTAGE0, GX_TEV_KASEL_K2_A);
	GX_SetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_KONST);
	GX_SetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
	GX_SetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_RASA, GX_CA_KONST, GX_CA_ZERO);
	GX_SetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
	GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
	GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_FALSE);
	GX_CallDispList(seam_dl, seam_dl_size);
	GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE);
	GX_SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);
	GX_SetVtxDesc(GX_VA_PNMTXIDX, GX_NONE);
	GX_LoadPosMtxImm(view, GX_PNMTX0); GX_SetCurrentMtx(GX_PNMTX0);
	terrain_vtx_fmt();
	lit(true);
}
void board_draw(float x, float y, float w, float h, const Highlight *hl, int nhl, float now) {
	now_ms = now;
	vx0 = x; vy0 = y; vw = w; vh = h;
	update_cam();
	board_tris_drawn = 0;
	sh_anim = board_animating(); if (sh_anim) sh_dirty = true;
	shadow_pass(now);
	water_update(now);
	gfx_3d_begin(x, y, w, h);
	GX_LoadProjectionMtx(proj, GX_PERSPECTIVE);
	GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE);
	GX_SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);
	GX_SetCullMode(GX_CULL_NONE);
	GX_SetNumChans(1);
	setup_lights(view);
	lit(true);
	GX_LoadPosMtxImm(view, GX_PNMTX0);
	Mtx vn; guMtxCopy(view, vn); vn[0][3] = vn[1][3] = vn[2][3] = 0;
	GX_LoadNrmMtxImm(vn, GX_PNMTX0);
	GX_SetCurrentMtx(GX_PNMTX0);
	terrain_vtx_fmt();
	float s = now / 1000.f;
	/* the table, the terrain (lava and crystal tops pulse, lava drifts) */
	draw_mesh(&meshes[MT_TABLE], &tex_felt, felt_ok, true);
	for (int t = 0; t < 12; t++) {
		Mesh *m = &meshes[MT_TOP + t];
		if (TERRS[t] == 'l') { float k = .88f + .12f * sinf(s * 1.7f); u8 v = (u8)(255 * k); draw_mesh_fx(m, &tex_top[t], tex_ok[t], true, s * .004f * 4, 0, (GXColor){ 255, v, v, 255 }); }
		else if (TERRS[t] == 'x') { float k = .9f + .1f * sinf(s * 2.3f); u8 v = (u8)(255 * k); draw_mesh_fx(m, &tex_top[t], tex_ok[t], true, 0, 0, (GXColor){ v, v, 255, 255 }); }
		else draw_mesh(m, &tex_top[t], tex_ok[t], true);
	}
	for (int t = 0; t < 12; t++) { GXTexObj *st = t == 10 ? &tex_brick : &tex_side; draw_mesh(&meshes[MT_SIDE + t], st, t == 10 ? brick_ok : side_ok, true); }
	draw_mesh(&meshes[MT_BED], &tex_top[3], tex_ok[3], true);
	draw_seams();
	/* the scenery and structures */
	/* the small scenery (grass, reeds, pebbles: most of the board's triangles) takes the
	 * two main lights (the sun and the sky); Flipper's lighting cost grows with each light per vertex */
	GX_SetChanCtrl(GX_COLOR0, GX_ENABLE, GX_SRC_REG, GX_SRC_VTX, GX_LIGHT0 | GX_LIGHT2, GX_DF_CLAMP, GX_AF_NONE);
	draw_mesh(&meshes[MT_SC_LIT], NULL, false, false);
	lit(true);
	draw_mesh(&meshes[MT_SC_SIDE], &tex_side, side_ok, false);
	draw_mesh(&meshes[MT_SC_BRICK], &tex_brick, brick_ok, false);
	draw_mesh(&meshes[MT_SC_FLOCK], &tex_flock, flock_ok, false);
	lit(false);
	draw_mesh(&meshes[MT_SC_UNLIT], NULL, false, false);
	{ float k = .85f + .15f * sinf(s * 2.3f + 1); u8 v = (u8)(255 * k); draw_mesh_fx(&meshes[MT_SC_CRYSTAL], NULL, false, false, 0, 0, (GXColor){ v, v, v, 255 }); }
	lit(true);
	draw_trees(view, now, false);
	/* the figures */
	GX_SetVtxAttrFmt(GX_VTXFMT6, GX_VA_POS, GX_POS_XYZ, GX_S16, 0);
	for (int pass = 0; pass < 2; pass++) {
		for (int i = 0; i < nf3; i++) {
			Fig3 *f = &f3[i];
			if (!f->alive && !f->dying) continue;
			float dy = f->tyaw - f->yaw; while (dy > 3.14159f) dy -= TAU; while (dy < -3.14159f) dy += TAU;
			if (pass == 0) f->yaw += dy * .16f;
			Pose P = pose_of(f, now); if (!P.show) continue;
			/* off the picture: skip it (Flipper would transform and light every vertex only to
			 * clip them); small on screen: light it with the sun and the sky, not all four */
			float big = fmaxf(1, base_big(f->card) / 40.f), r = 1.6f * P.scl * big, c[3] = { P.x, P.y + .5f * r, P.z }, sx, sy, d;
			to_screen(c, &sx, &sy, &d);
			if (d < -r) continue;
			float R = d > .01f ? r * vh * .5f / (FOV_T * d) : 1e6f;
			if (sx + R < vx0 || sx - R > vx0 + vw || sy + R < vy0 || sy - R > vy0 + vh) continue;
			fig_light_mask = R < 14 ? (GX_LIGHT0 | GX_LIGHT2) : (GX_LIGHT0 | GX_LIGHT1 | GX_LIGHT2 | GX_LIGHT3);
			Mtx mv, nm, bmv, bnm; fig_matrices(f, &P, view, mv, nm, bmv, bnm);
			if (pass == 0) {
				GX_LoadPosMtxImm(bmv, GX_PNMTX0); GX_LoadNrmMtxImm(bnm, GX_PNMTX0); GX_SetCurrentMtx(GX_PNMTX0);
				lit(true);
				draw_base(.6f * fminf(1.12f, base_big(f->card)), f->o, false);
			}
			const Fig *fg = fig_get(f->card);
			if (!fg) continue;
			if (pass == 1) { GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR); GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_FALSE); }
			GX_SetNumTexGens(0); GX_SetNumTevStages(1); GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLOR0A0); GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
			fig_draw(fg, f->o, mv, nm, pass == 1);
			if (pass == 1) { GX_SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR); GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE); }
		}
	}
	/* see-through: the water, the scenery's glows */
	GX_LoadPosMtxImm(view, GX_PNMTX0); GX_LoadNrmMtxImm(vn, GX_PNMTX0); GX_SetCurrentMtx(GX_PNMTX0);
	GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
	GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_FALSE);
	terrain_vtx_fmt();
	draw_water(now);
	lit(false);
	{ float k = .8f + .2f * sinf(s * 2.6f); u8 a = (u8)(230 * k); GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_ONE, GX_LO_CLEAR); draw_mesh_fx(&meshes[MT_SC_SEE], NULL, false, false, 0, 0, (GXColor){ 255, 255, 255, a }); }
	GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
	/* overlays: zones, reach, the cursor; then the rings around figures */
	ov_begin();
	nhl_copy = nhl < 1500 ? nhl : 1500; memcpy(hl_copy, hl, sizeof(Highlight) * (size_t)nhl_copy);
	float pulse = .75f + .25f * sinf(now / 260.f);
	for (int i = 0; i < nhl; i++) {
		const Highlight *H = &hl[i];
		if (H->k == HNONE || ht_find(&shown.map, H->k) < 0) continue;
		switch (H->kind) {
		case HL_ZONE: { GXColor c = gxc(hb_seat_color[H->seat % 6], 255); c.a = (u8)(H->strong ? 107 : 61); hex_poly(H->k, .004f, 0, .93f, c); c.a = 230; hex_poly(H->k, .005f, .74f, .82f, c); break; }
		case HL_MOVE: hex_poly(H->k, .004f, 0, .93f, (GXColor){ 255, 237, 153, 56 }); hex_poly(H->k, .005f, .72f, .8f, (GXColor){ 255, 217, 102, 242 }); break;
		case HL_PATH: hex_poly(H->k, .006f, 0, .5f, (GXColor){ 255, 255, 255, 110 }); break;
		case HL_CURSOR: case HL_HOVER: {
			float k = H->kind == HL_CURSOR ? pulse : 1;
			hex_poly(H->k, .005f, 0, .80f, (GXColor){ 255, 255, 255, (u8)(30 + 26 * k) });
			hex_poly(H->k, .0055f, .80f, 1.0f, (GXColor){ 20, 12, 4, 170 });
			hex_poly(H->k, .006f, .83f, .97f, (GXColor){ 255, 255, (u8)(215 + 40 * k), (u8)(200 + 55 * k) });
			break;
		}
		default: break;
		}
	}
	/* rings at the figures' feet: selected (bright), the active card's (dashed gold), targets (red or green) */
	GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_ONE, GX_LO_CLEAR);
	for (int i = 0; i < nf3; i++) {
		Fig3 *f = &f3[i]; if (!f->alive) continue;
		float rb = .6f * fminf(1.12f, base_big(f->card)); Pose P = pose_of(f, now); float yy = P.y + .006f;
		bool sel = false, tgt = false, mend = false;
		for (int j = 0; j < nhl; j++) if (hl[j].k == f->k) { if (hl[j].kind == HL_SELECT) sel = true; else if (hl[j].kind == HL_ATTACK) tgt = true; else if (hl[j].kind == HL_MEND) mend = true; }
		bool act = cur_phase == PH_BATTLE && f->card == turn_card && f->o == turn_seat;
		if (sel) circ_ring(P.x, yy, P.z, rb + .05f, rb + .12f, (GXColor){ 255, 255, 255, 255 }, false);
		else if (act) circ_ring(P.x, yy, P.z, rb + .05f, rb + .11f, (GXColor){ 255, 200, 90, 255 }, true);
		if (tgt || mend) circ_ring(P.x, yy + .001f, P.z, rb + .14f, rb + .22f, mend ? (GXColor){ 110, 255, 140, (u8)(255 * pulse) } : (GXColor){ 255, 90, 60, (u8)(255 * pulse) }, false);
	}
	GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
	draw_fx(now);
	GX_SetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
	GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
	GX_SetNumTevStages(1);
	gfx_2d();
	/* drop effects that ended */
	int k = 0; for (int i = 0; i < nfx; i++) if (now - fxs[i].t0 < fxs[i].d) fxs[k++] = fxs[i]; nfx = k;
	for (int i = 0; i < nf3; i++) if (f3[i].dying && now - f3[i].die0 > 900) { f3[i] = f3[--nf3]; i--; }
}
/* the wounds dealt, rising over the figure: drawn after the board, as 2D text */
void board_overlay_2d(float now) {
	for (int i = 0; i < nfx; i++) {
		Fx *f = &fxs[i]; if (f->kind != FX_NUM) continue;
		float p = (now - f->t0) / f->d; if (p < 0 || p >= 1) continue;
		float pop = p < .12f ? p / .12f * 1.25f : p < .22f ? 1.25f - (p - .12f) / .1f * .25f : 1;
		float w[3] = { f->at[0], f->at[1] + p * f->top * .38f, f->at[2] }, sx, sy, d;
		to_screen(w, &sx, &sy, &d); if (d <= 0) continue;
		float px = vh * .5f / tanf(15 * DEG) / d;                   /* screen units per world unit there */
		float size = fmaxf(14, fminf(64, f->sz * px * pop * .9f)); u8 a = (u8)(255 * (p < .7f ? 1 : 1 - (p - .7f) / .3f));
		Color fill = f->dmg ? rgba(255, 59, 47, a) : rgba(90, 168, 255, a);
		for (int dx = -2; dx <= 2; dx += 2) for (int dy = -2; dy <= 2; dy += 2) if (dx || dy) gfx_text(sx + dx, sy + dy, f->txt, size, rgba(12, 8, 8, (u8)(a * .9f)), 1, 0);
		gfx_text(sx, sy, f->txt, size, fill, 1, 0);
	}
}
bool board_animating(void) {
	for (int i = 0; i < nf3; i++) {
		Fig3 *f = &f3[i];
		if (f->dying) return true;
		if (f->mvd > 0 && now_ms - f->mv0 < f->mvd) return true;
		if (now_ms - f->dr0 < 520 || (now_ms >= f->ln0 && now_ms - f->ln0 < 380) || (now_ms >= f->sh0 && now_ms - f->sh0 < 420)) return true;
		float dy = f->tyaw - f->yaw; while (dy > 3.14159f) dy -= TAU; while (dy < -3.14159f) dy += TAU;
		if (fabsf(dy) > .002f) return true;
	}
	return nfx > 0;
}

/* ------------------------------------------------------------ picking */
static bool in_poly(float px, float py, const float (*p)[2], int n) {
	bool in = false;
	for (int i = 0, j = n - 1; i < n; j = i++) if (((p[i][1] > py) != (p[j][1] > py)) && (px < (p[j][0] - p[i][0]) * (py - p[i][1]) / (p[j][1] - p[i][1]) + p[i][0])) in = !in;
	return in;
}
HKey board_pick(float px, float py) {
	HKey best = HNONE; float bd = 1e9f;
	/* figures first: their bodies stand in front of the hexes behind them */
	for (int i = 0; i < nf3; i++) {
		Fig3 *f = &f3[i]; if (!f->alive) continue;
		float big = base_big(f->card), top = fig_top(f), rb = .6f * fminf(1.12f, big);
		float a[3] = { f->x, f->y, f->z }, b[3] = { f->x, f->y + top, f->z }, sx0, sy0, sx1, sy1, d0, d1;
		to_screen(a, &sx0, &sy0, &d0); to_screen(b, &sx1, &sy1, &d1);
		float half = fmaxf(6, rb * vh * .5f / tanf(15 * DEG) / fmaxf(1, d0));
		if (px > fminf(sx0, sx1) - half && px < fmaxf(sx0, sx1) + half && py > fminf(sy0, sy1) && py < fmaxf(sy0, sy1) + 4 && d0 < bd) { bd = d0 - 1; best = f->k; }
	}
	for (int i = 0; i < shown.map.n; i++) {
		HKey k = shown.map.key[i]; if (!hgt GI(k)) continue;
		float x, z; hexW(HQ(k), HR(k), &x, &z); float y = colTop GI(k);
		float poly[6][2], d = 0, dd;
		for (int c = 0; c < 6; c++) { float w[3] = { x + cosf(VA[c]) * RT, y, z + sinf(VA[c]) * RT }; to_screen(w, &poly[c][0], &poly[c][1], &dd); d += dd; }
		d /= 6;
		if (d < bd && in_poly(px, py, poly, 6)) { bd = d; best = k; }
	}
	return best;
}
bool board_project(HKey k, float lift, float *sx, float *sy) {
	if (k == HNONE || ht_find(&shown.map, k) < 0) return false;
	float x, z; hexW(HQ(k), HR(k), &x, &z); float w[3] = { x, colTop GI(k) + lift, z }, d;
	to_screen(w, sx, sy, &d);
	return d > 0;
}
void board_focus(HKey k) {
	float sx, sy;
	if (!board_project(k, 0, &sx, &sy)) return;
	float uw = vw - ins_l - ins_r, uh = vh - ins_t - ins_b;
	float cx = vx0 + ins_l + uw / 2, cy = vy0 + ins_t + uh / 2, mx = uw * .32f, my = uh * .3f;
	if (sx < cx - mx) cam.panx += (cx - mx) - sx; else if (sx > cx + mx) cam.panx -= sx - (cx + mx);
	if (sy < cy - my) cam.pany += (cy - my) - sy; else if (sy > cy + my) cam.pany -= sy - (cy + my);
}
int board_tris_drawn;   /* (PC tests) the board triangles drawn last frame, after skipping parts off the picture */
/* (PC tests) what the board's buffers take on the GameCube: CPU copies, vertex buffers and
 * display lists */
unsigned board_mem(void) {
	unsigned n = 0;
	for (int i = 0; i < MT_COUNT; i++) for (Mesh *m = &meshes[i]; m; m = m->next) n += (unsigned)(m->capv * 18 + m->capi * 2 + m->nv * 18 + m->ni * 8 + 64);
	return n + (unsigned)(nwv * 18 * 2 + nwix * 9 + capwv * (int)sizeof(WV) + capwix * 2) + seam_dl_size;
}
int board_tris(void) { int n = 0; for (int i = 0; i < MT_COUNT; i++) for (Mesh *m = &meshes[i]; m; m = m->next) n += m->ntri; return n + nwix / 3; }

/* ------------------------------------------------------------ setup */
void board_init(void) {
	for (int i = 0; i < 6; i++) { VA[i] = (-90 + 60 * i) * DEG; NA[i] = (-60 + 60 * i) * DEG; }
	for (int i = 0; i < 1024; i++) SINT[i] = sinf(i * TAU / 1024);
	float l = sqrtf(LD0[0] * LD0[0] + LD0[1] * LD0[1] + LD0[2] * LD0[2]); for (int k = 0; k < 3; k++) LD[k] = LD0[k] / l;
	for (int t = 0; t < 12; t++) { char n[4] = { TERRS[t], 0 }; tex_ok[t] = asset_tex(n, &tex_top[t]); }
	side_ok = asset_tex("side", &tex_side); brick_ok = asset_tex("brick", &tex_brick); felt_ok = asset_tex("felt", &tex_felt); flock_ok = asset_tex("flock", &tex_flock);
	water_fx_init();
	mist_ok = asset_tex("mist", &tex_mist); drop_ok = asset_tex("drop", &tex_drop); blob_ok = asset_tex("blob", &tex_blob);
	GX_InitTexObjWrapMode(&tex_mist, GX_CLAMP, GX_CLAMP); GX_InitTexObjWrapMode(&tex_drop, GX_CLAMP, GX_CLAMP); GX_InitTexObjWrapMode(&tex_blob, GX_CLAMP, GX_CLAMP);
	sh_img = memalign(32, SH_TEX * SH_TEX);
	if (sh_img) {
		memset(sh_img, 255, SH_TEX * SH_TEX); DCFlushRange(sh_img, SH_TEX * SH_TEX);
		GX_InitTexObj(&sh_tex, sh_img, SH_TEX, SH_TEX, GX_TF_I8, GX_CLAMP, GX_CLAMP, GX_FALSE);
		GX_InitTexObjLOD(&sh_tex, GX_LINEAR, GX_LINEAR, 0, 0, 0, GX_FALSE, GX_FALSE, GX_ANISO_1);
	}
	hb_state_init(&shown);
}
void board_set_detail(bool low) { if (low != low_detail) { low_detail = low; map_sig = 0; sh_dirty = true; } }
void board_sync(const HbState *s) {
	u32 sig = sig_of(s);
	hb_state_free(&shown);
	memcpy(&shown.map, &s->map, sizeof s->map); memcpy(&shown.strc, &s->strc, sizeof s->strc); memcpy(&shown.deco, &s->deco, sizeof s->deco); shown.R = s->R; shown.n = s->n;
	if (sig != map_sig || !meshes[MT_TABLE].dl) { map_sig = sig; build_terrain(s); }
	cur_phase = s->phase; turn_card = s->turn.present ? s->turn.card : -1; turn_seat = s->turn.present ? s->turn.seat : -1;
	sync_units(s);
	sh_dirty = true;
}
