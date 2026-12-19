/* assets.c - see assets.h */
#include "assets.h"
#include "gfx.h"
#include "rules/hb_data.h"
#ifndef GEKKO
#include "pcemu.h"
#endif
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

typedef struct { char name[24]; u32 off, size; } Entry;
static FILE *dat;
static Entry *dir; static u32 ndir;
static mutex_t lock = LWP_MUTEX_NULL;

static u32 be32(const u8 *p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static u16 be16(const u8 *p) { return (u16)(p[0] << 8 | p[1]); }
static float bef(const u8 *p) { u32 u = be32(p); float f; memcpy(&f, &u, 4); return f; }

bool assets_open(const char *path) {
	if (lock == LWP_MUTEX_NULL) LWP_MutexInit(&lock, true);
	dat = fopen(path, "rb");
	if (!dat) return false;
	u8 h[12];
	if (fread(h, 1, 12, dat) != 12 || memcmp(h, "HXDT", 4)) { fclose(dat); dat = NULL; return false; }
	ndir = be32(h + 8);
	dir = calloc(ndir, sizeof *dir);
	u8 *raw = malloc(ndir * 32);
	if (fread(raw, 32, ndir, dat) != ndir) { free(raw); fclose(dat); dat = NULL; return false; }
	for (u32 i = 0; i < ndir; i++) { memcpy(dir[i].name, raw + i * 32, 23); dir[i].off = be32(raw + i * 32 + 24); dir[i].size = be32(raw + i * 32 + 28); }
	free(raw);
	return true;
}
bool assets_ok(void) { return dat != NULL; }
u8 *asset_read(const char *name, u32 *size);
static u8 *read_entry(const char *name, u32 *size) { return asset_read(name, size); }
u8 *asset_read(const char *name, u32 *size) {
	if (!dat) return NULL;
	for (u32 i = 0; i < ndir; i++) if (!strcmp(dir[i].name, name)) {
		u8 *b = memalign(32, (dir[i].size + 31) & ~31u);
		if (!b) return NULL;
		LWP_MutexLock(lock);
		int ok = !fseek(dat, (long)dir[i].off, SEEK_SET) && fread(b, 1, dir[i].size, dat) == dir[i].size;
		LWP_MutexUnlock(lock);
		if (!ok) { free(b); return NULL; }
		if (size) *size = dir[i].size;
		return b;
	}
	return NULL;
}

/* ------------------------------------------------------------ textures */
typedef struct { char name[24]; GXTexObj obj; bool ok; } TexSlot;
static TexSlot texs[32]; static int ntex;
bool asset_tex(const char *name, GXTexObj *out) {
	char full[32]; snprintf(full, sizeof full, "tex/%s", name);
	for (int i = 0; i < ntex; i++) if (!strcmp(texs[i].name, full)) { if (texs[i].ok) *out = texs[i].obj; return texs[i].ok; }
	if (ntex >= 32) return false;
	TexSlot *t = &texs[ntex++];
	snprintf(t->name, sizeof t->name, "%s", full);
	u32 n; u8 *b = read_entry(full, &n);
	if (!b) return false;
	u16 w = be16(b), h = be16(b + 2); u8 fmt = b[4], levels = b[5];
	/* the texture data starts 8 bytes in; GX wants it 32-byte aligned, so move it down */
	u8 *img = memalign(32, n - 8);
	memcpy(img, b + 8, n - 8); free(b);
	DCFlushRange(img, n - 8);
	GX_InitTexObj(&t->obj, img, w, h, fmt, GX_REPEAT, GX_REPEAT, levels > 1 ? GX_TRUE : GX_FALSE);
	if (levels > 1) GX_InitTexObjLOD(&t->obj, GX_LIN_MIP_LIN, GX_LINEAR, 0, levels - 1, 0, GX_FALSE, GX_TRUE, GX_ANISO_2);
	else GX_InitTexObjLOD(&t->obj, GX_LINEAR, GX_LINEAR, 0, 0, 0, GX_FALSE, GX_FALSE, GX_ANISO_1);
	t->ok = true; *out = t->obj;
	return true;
}

/* ------------------------------------------------------------ miniatures */
static Fig *figs[HB_NCARDS_ALL]; static u8 fig_failed[HB_NCARDS_ALL];
static void *amalloc(size_t n) { void *p = memalign(32, (n + 31) & ~(size_t)31); if (p) memset(p, 0, (n + 31) & ~(size_t)31); return p; }
static void build_dl(FigGroup *g) {
	/* GX_TRIANGLES, each vertex three 16-bit indexes (position, normal, colour); room for the header and padding */
	u32 cap = ((u32)g->nt * 3 * 6 + 64 + 31) & ~31u;
	g->dl = amalloc(cap);
	DCInvalidateRange(g->dl, cap);
	GX_BeginDispList(g->dl, cap);
	GX_Begin(GX_TRIANGLES, GX_VTXFMT2, g->nt * 3);
	return;
}
const Fig *fig_get(int card) {
	if (card < 0 || card >= HB_NCARDS_ALL) return NULL;
	if (figs[card] || fig_failed[card]) return figs[card];
	char name[32]; snprintf(name, sizeof name, "fig/%s", hb_cards[card].id);
	u32 n; u8 *b = read_entry(name, &n);
	if (!b) { fig_failed[card] = 1; return NULL; }
	Fig *f = calloc(1, sizeof *f);
	const u8 *p = b;
	f->top = bef(p); f->lift = bef(p + 4); f->scale = bef(p + 8); f->ngroups = be16(p + 12); p += 14;
	f->g = calloc((size_t)f->ngroups, sizeof *f->g);
	for (int gi = 0; gi < f->ngroups; gi++) {
		FigGroup *g = &f->g[gi];
		g->mat = *p++; g->nv = be16(p); g->nt = be16(p + 2); p += 4;
		g->pos = amalloc((size_t)g->nv * 6); memcpy(g->pos, p, (size_t)g->nv * 6); p += g->nv * 6;   /* already big-endian s16 */
		g->nrm = amalloc((size_t)g->nv * 3);
		for (int i = 0; i < g->nv * 3; i++) g->nrm[i] = (s8)((s8)p[i] * 64 / 127);                   /* GX reads s8 normals as n/64 */
		p += g->nv * 3;
		g->clr[0] = amalloc((size_t)g->nv * 3); memcpy(g->clr[0], p, (size_t)g->nv * 3); p += g->nv * 3;
		g->nseat = be16(p); p += 2;
		g->seat_v = malloc(sizeof(u16) * (g->nseat ? g->nseat : 1)); g->seat_rgb = malloc((size_t)(g->nseat ? g->nseat : 1) * 15);
		for (int i = 0; i < g->nseat; i++) { g->seat_v[i] = be16(p); memcpy(g->seat_rgb + i * 15, p + 2, 15); p += 17; }
		DCFlushRange(g->pos, (size_t)g->nv * 6); DCFlushRange(g->nrm, (size_t)g->nv * 3); DCFlushRange(g->clr[0], (size_t)g->nv * 3);
		build_dl(g);
		for (int i = 0; i < g->nt * 3; i++) { u16 v = be16(p + i * 2); GX_Position1x16(v); GX_Normal1x16(v); GX_Color1x16(v); }
		GX_End();
		g->dl_size = GX_EndDispList();
		p += g->nt * 6;
	}
	free(b);
	/* the shadow stand-in */
	snprintf(name, sizeof name, "fsh/%s", hb_cards[card].id);
	if ((b = read_entry(name, &n))) {
		u16 nv = be16(b + 4), nt = be16(b + 6);
		f->sh_scale = bef(b);
		f->sh_pos = amalloc((size_t)nv * 6); memcpy(f->sh_pos, b + 8, (size_t)nv * 6); DCFlushRange(f->sh_pos, (size_t)nv * 6);
		u32 cap = ((u32)nt * 3 * 2 + 64 + 31) & ~31u;
		f->sh_dl = amalloc(cap); DCInvalidateRange(f->sh_dl, cap);
		GX_BeginDispList(f->sh_dl, cap);
		GX_Begin(GX_TRIANGLES, GX_VTXFMT7, nt * 3);
		const u8 *ix = b + 8 + nv * 6;
		for (int i = 0; i < nt * 3; i++) GX_Position1x16(be16(ix + i * 2));
		GX_End();
		f->sh_dl_size = GX_EndDispList();
		free(b);
	}
	figs[card] = f;
	return f;
}
static u8 *seat_colors(FigGroup *g, int seat) {
	if (seat <= 0 || seat > 5) return g->clr[0];
	if (!g->nseat) return g->clr[0];
	if (!g->clr[seat]) {
		g->clr[seat] = amalloc((size_t)g->nv * 3);
		memcpy(g->clr[seat], g->clr[0], (size_t)g->nv * 3);
		for (int i = 0; i < g->nseat; i++) memcpy(g->clr[seat] + g->seat_v[i] * 3, g->seat_rgb + i * 15 + (seat - 1) * 3, 3);
		DCFlushRange(g->clr[seat], (size_t)g->nv * 3);
		GX_InvVtxCache();   /* new vertex data: Flipper may hold stale lines for this memory */
	}
	return g->clr[seat];
}
u8 fig_light_mask = GX_LIGHT0 | GX_LIGHT1 | GX_LIGHT2 | GX_LIGHT3;
void fig_draw(const Fig *f, int seat, const Mtx vm, const Mtx vn, bool translucent) {
	if (!f) return;
	GX_ClearVtxDesc();
	GX_SetVtxDesc(GX_VA_POS, GX_INDEX16); GX_SetVtxDesc(GX_VA_NRM, GX_INDEX16); GX_SetVtxDesc(GX_VA_CLR0, GX_INDEX16);
	GX_SetVtxAttrFmt(GX_VTXFMT2, GX_VA_POS, GX_POS_XYZ, GX_S16, 0);
	GX_SetVtxAttrFmt(GX_VTXFMT2, GX_VA_NRM, GX_NRM_XYZ, GX_S8, 6);
	GX_SetVtxAttrFmt(GX_VTXFMT2, GX_VA_CLR0, GX_CLR_RGB, GX_RGB8, 0);
	Mtx m; guMtxScale(m, f->scale / 32767.f, f->scale / 32767.f, f->scale / 32767.f);
	Mtx mv; guMtxConcat((MtxP)vm, m, mv);
	GX_LoadPosMtxImm(mv, GX_PNMTX0);
	GX_LoadNrmMtxImm((MtxP)vn, GX_PNMTX0);
	GX_SetCurrentMtx(GX_PNMTX0);
	for (int i = 0; i < f->ngroups; i++) {
		FigGroup *g = &f->g[i];
		bool tr = g->mat == FM_GHOST || g->mat == FM_CLEAR;
		if (tr != translucent) continue;
		GX_SetArray(GX_VA_POS, g->pos, 6); GX_SetArray(GX_VA_NRM, g->nrm, 3); GX_SetArray(GX_VA_CLR0, seat_colors(g, seat), 3);
		if (g->mat == FM_GLOW) GX_SetChanCtrl(GX_COLOR0A0, GX_DISABLE, GX_SRC_REG, GX_SRC_VTX, GX_LIGHTNULL, GX_DF_NONE, GX_AF_NONE);
		else GX_SetChanCtrl(GX_COLOR0A0, GX_ENABLE, GX_SRC_REG, GX_SRC_VTX, fig_light_mask, GX_DF_CLAMP, GX_AF_NONE);
		if (tr) GX_SetChanMatColor(GX_ALPHA0, (GXColor){ 0, 0, 0, g->mat == FM_GHOST ? 150 : 95 });
		GX_SetChanCtrl(GX_ALPHA0, GX_DISABLE, GX_SRC_REG, GX_SRC_REG, GX_LIGHTNULL, GX_DF_NONE, GX_AF_NONE);
		if (!tr) GX_SetChanMatColor(GX_ALPHA0, (GXColor){ 0, 0, 0, 255 });
		GX_CallDispList(g->dl, g->dl_size);
	}
}
void figs_release_all(void) {
	gfx_sync();
	for (int c = 0; c < HB_NCARDS_ALL; c++) {
		Fig *f = figs[c]; if (!f) continue;
		for (int i = 0; i < f->ngroups; i++) { FigGroup *g = &f->g[i]; free(g->pos); free(g->nrm); for (int s = 0; s < 6; s++) free(g->clr[s]); free(g->seat_v); free(g->seat_rgb); free(g->dl); }
		free(f->g); free(f->sh_pos); free(f->sh_dl); free(f); figs[c] = NULL;
	}
}

/* ------------------------------------------------------------ models */
typedef struct { char name[24]; Msh *m; bool failed; } MshSlot;
static MshSlot mshs[96]; static int nmsh;
static void group_dl(MshGroup *g) {
	u32 cap = ((u32)g->nt * 3 * (g->has_tex ? 8 : 6) + 64 + 31) & ~31u;
	g->dl = amalloc(cap);
	DCInvalidateRange(g->dl, cap);
	GX_BeginDispList(g->dl, cap);
	GX_Begin(GX_TRIANGLES, GX_VTXFMT6, g->nt * 3);
	for (int i = 0; i < g->nt * 3; i++) { u16 v = g->idx[i]; GX_Position1x16(v); GX_Normal1x16(v); GX_Color1x16(v); if (g->has_tex) GX_TexCoord1x16(v); }
	GX_End();
	g->dl_size = GX_EndDispList();
}
/* Vertex clustering: snaps a group's vertices to a grid of g cells across its box (and to
 * the octant of their normal, so the two faces of a thin petal stay apart), merges each
 * cell's vertices into one and drops the triangles that collapse. Only the CPU copies change
 * (what merge_msh reads); the group's own GX arrays and display list stay as they were. */
static int cluster_group(MshGroup *g, int cells) {
	float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
	for (int i = 0; i < g->nv; i++) for (int k = 0; k < 3; k++) { float v = g->p[i * 3 + k]; if (v < lo[k]) lo[k] = v; if (v > hi[k]) hi[k] = v; }
	float ext = fmaxf(hi[0] - lo[0], fmaxf(hi[1] - lo[1], hi[2] - lo[2])), cs = fmaxf(1e-6f, ext / (float)cells);
	int n = g->nv, *rep = malloc(sizeof(int) * (size_t)n), *map = malloc(sizeof(int) * (size_t)n);
	u32 *key = malloc(sizeof(u32) * (size_t)n); int nk = 0;
	float *ap = calloc((size_t)n * 3, sizeof(float)), *an = calloc((size_t)n * 3, sizeof(float)), *ac = calloc((size_t)n * 3, sizeof(float)); int *cnt = calloc((size_t)n, sizeof(int));
	for (int i = 0; i < n; i++) {
		const float *p = &g->p[i * 3], *nn = &g->n[i * 3];
		u32 kx = (u32)((p[0] - lo[0]) / cs), ky = (u32)((p[1] - lo[1]) / cs), kz = (u32)((p[2] - lo[2]) / cs);
		u32 k = (kx & 255) | (ky & 255) << 8 | (kz & 255) << 16 | (u32)((nn[0] < 0) | (nn[1] < 0) << 1 | (nn[2] < 0) << 2) << 24;
		int j = 0; while (j < nk && key[j] != k) j++;   /* few hundred cells: a scan is fine */
		if (j == nk) { key[nk] = k; rep[nk] = i; nk++; }
		map[i] = j; cnt[j]++;
		for (int c = 0; c < 3; c++) { ap[j * 3 + c] += p[c]; an[j * 3 + c] += nn[c]; ac[j * 3 + c] += g->c[i * 3 + c]; }
	}
	int nt = 0;
	for (int t = 0; t < g->nt; t++) {
		int A = map[g->idx[t * 3]], B = map[g->idx[t * 3 + 1]], C = map[g->idx[t * 3 + 2]];
		if (A == B || B == C || A == C) continue;
		g->idx[nt * 3] = (u16)A; g->idx[nt * 3 + 1] = (u16)B; g->idx[nt * 3 + 2] = (u16)C; nt++;
	}
	for (int j = 0; j < nk; j++) {
		float l = 0; for (int c = 0; c < 3; c++) { g->p[j * 3 + c] = ap[j * 3 + c] / cnt[j]; l += an[j * 3 + c] * an[j * 3 + c]; }
		l = sqrtf(l); for (int c = 0; c < 3; c++) g->n[j * 3 + c] = l > 1e-6f ? an[j * 3 + c] / l : g->n[rep[j] * 3 + c];
		for (int c = 0; c < 3; c++) g->c[j * 3 + c] = (u8)(ac[j * 3 + c] / cnt[j] + .5f);
		if (g->uv) { g->uv[j * 2] = g->uv[rep[j] * 2]; g->uv[j * 2 + 1] = g->uv[rep[j] * 2 + 1]; }
	}
	g->nv = (u16)nk; g->nt = (u16)nt;
	free(rep); free(map); free(key); free(ap); free(an); free(ac); free(cnt);
	return nt;
}
/* The holiday decorations (flowers, eggs...) came from the PC game at up to 7,660 triangles
 * each; a board carries dozens of them, hundreds on Epic, which is more than the GameCube's
 * memory or GPU can take. Their board copies are cut to about MAX_DECO_TRIS each (a name ending
 * "@N" asks for about N). */
#define MAX_DECO_TRIS 1800
static void simplify_deco(Msh *m, int budget) {
	int total = 0; for (int i = 0; i < m->ng; i++) total += m->g[i].nt;
	if (total <= budget) return;
	for (int i = 0; i < m->ng; i++) {
		MshGroup *g = &m->g[i]; int want = (int)((long)budget * g->nt / total); if (want < 12) want = 12;
		if (g->nt <= want) continue;
		/* keep backups so a too-coarse grid can be retried finer */
		float *p0 = malloc(sizeof(float) * 3 * g->nv), *n0 = malloc(sizeof(float) * 3 * g->nv); u8 *c0 = malloc(3u * g->nv); u16 *i0 = malloc(sizeof(u16) * 3 * g->nt);
		float *uv0 = g->uv ? malloc(sizeof(float) * 2 * g->nv) : NULL; u16 nv0 = g->nv, nt0 = g->nt;
		memcpy(p0, g->p, sizeof(float) * 3 * nv0); memcpy(n0, g->n, sizeof(float) * 3 * nv0); memcpy(c0, g->c, 3u * nv0); memcpy(i0, g->idx, sizeof(u16) * 3 * nt0); if (uv0) memcpy(uv0, g->uv, sizeof(float) * 2 * nv0);
		for (int cells = 6; cells <= 64; cells += 2) {
			g->nv = nv0; g->nt = nt0;
			memcpy(g->p, p0, sizeof(float) * 3 * nv0); memcpy(g->n, n0, sizeof(float) * 3 * nv0); memcpy(g->c, c0, 3u * nv0); memcpy(g->idx, i0, sizeof(u16) * 3 * nt0); if (uv0) memcpy(g->uv, uv0, sizeof(float) * 2 * nv0);
			int got = cluster_group(g, cells);
			if (got > want) {   /* one step too fine: go back a step and stop */
				if (cells > 6) {
					g->nv = nv0; g->nt = nt0;
					memcpy(g->p, p0, sizeof(float) * 3 * nv0); memcpy(g->n, n0, sizeof(float) * 3 * nv0); memcpy(g->c, c0, 3u * nv0); memcpy(g->idx, i0, sizeof(u16) * 3 * nt0); if (uv0) memcpy(g->uv, uv0, sizeof(float) * 2 * nv0);
					cluster_group(g, cells - 2);
				}
				break;
			}
		}
		free(p0); free(n0); free(c0); free(i0); free(uv0);
	}
}
const Msh *msh_get(const char *name) {
	for (int i = 0; i < nmsh; i++) if (!strcmp(mshs[i].name, name)) return mshs[i].m;
	if (nmsh >= 96) return NULL;
	MshSlot *sl = &mshs[nmsh++]; snprintf(sl->name, sizeof sl->name, "%s", name);
	/* "dc_flower0@700": the same model cut to about 700 triangles (for the bigger boards) */
	char base[24]; snprintf(base, sizeof base, "%s", name); int budget = MAX_DECO_TRIS; char *at = strchr(base, '@'); if (at) { budget = atoi(at + 1); *at = 0; }
	char full[32]; snprintf(full, sizeof full, "msh/%s", base);
	u32 n; u8 *b = read_entry(full, &n);
	if (!b) { sl->failed = true; return NULL; }
	Msh *m = calloc(1, sizeof *m); const u8 *p = b;
	m->ng = be16(p); p += 2; m->g = calloc((size_t)m->ng, sizeof *m->g);
	for (int k = 0; k < 3; k++) { m->lo[k] = 1e9f; m->hi[k] = -1e9f; }
	for (int gi = 0; gi < m->ng; gi++) {
		MshGroup *g = &m->g[gi];
		g->kind = p[0]; g->alpha = p[1]; memcpy(g->tex, p + 2, 13); g->tex[13] = 0;
		g->nv = be16(p + 16); g->nt = be16(p + 18); float sc = bef(p + 20); p += 24;
#ifndef GEKKO
		if (getenv("HB_MSHLOG")) fprintf(stderr, "msh %s group %d: %d tris\n", name, gi, g->nt);
#endif
		g->has_tex = g->tex[0] && asset_tex(g->tex, &g->tex_obj);
		bool uvs = g->tex[0] != 0;
		g->p = malloc(sizeof(float) * 3 * g->nv); g->n = malloc(sizeof(float) * 3 * g->nv); g->c = malloc(3u * g->nv);
		g->gpos = amalloc((size_t)g->nv * 6); g->gnrm = amalloc((size_t)g->nv * 3); g->gclr = amalloc((size_t)g->nv * 3);
		memcpy(g->gpos, p, (size_t)g->nv * 6);
		for (int i = 0; i < g->nv * 3; i++) { g->p[i] = (s16)be16(p + i * 2) * sc / 32767.f; int k = i % 3; if (g->p[i] < m->lo[k]) m->lo[k] = g->p[i]; if (g->p[i] > m->hi[k]) m->hi[k] = g->p[i]; }
		p += g->nv * 6;
		for (int i = 0; i < g->nv * 3; i++) { g->n[i] = (s8)p[i] / 127.f; g->gnrm[i] = (s8)((s8)p[i] * 64 / 127); }
		p += g->nv * 3;
		memcpy(g->c, p, (size_t)g->nv * 3); memcpy(g->gclr, p, (size_t)g->nv * 3); p += g->nv * 3;
		if (uvs) {
			g->uv = malloc(sizeof(float) * 2 * g->nv); g->guv = amalloc((size_t)g->nv * 4); memcpy(g->guv, p, (size_t)g->nv * 4);
			for (int i = 0; i < g->nv * 2; i++) g->uv[i] = (s16)be16(p + i * 2) / 1024.f;
			p += g->nv * 4;
		}
		g->idx = malloc(sizeof(u16) * 3 * g->nt);
		for (int i = 0; i < g->nt * 3; i++) g->idx[i] = be16(p + i * 2);
		p += g->nt * 6;
		g->scale_ = sc;
		DCFlushRange(g->gpos, (size_t)g->nv * 6); DCFlushRange(g->gnrm, (size_t)g->nv * 3); DCFlushRange(g->gclr, (size_t)g->nv * 3); if (g->guv) DCFlushRange(g->guv, (size_t)g->nv * 4);
		if (!g->has_tex && uvs) { free(g->guv); g->guv = NULL; }
		group_dl(g);
	}
	free(b);
#ifndef GEKKO
	if (!getenv("HB_NOSIMPLIFY"))
#endif
	if (!strncmp(base, "dc_", 3)) simplify_deco(m, budget);
	sl->m = m;
#ifndef GEKKO
	if (getenv("HB_MSHLOG")) fprintf(stderr, "mshptr %p %s\n", (void *)m, name);
#endif
	return m;
}
void msh_draw(const Msh *m, const Mtx vm, const Mtx vn, GXColor tint, bool see_pass) {
	if (!m) return;
	GX_SetVtxAttrFmt(GX_VTXFMT6, GX_VA_POS, GX_POS_XYZ, GX_S16, 0);
	GX_SetVtxAttrFmt(GX_VTXFMT6, GX_VA_NRM, GX_NRM_XYZ, GX_S8, 6);
	GX_SetVtxAttrFmt(GX_VTXFMT6, GX_VA_CLR0, GX_CLR_RGB, GX_RGB8, 0);
	GX_SetVtxAttrFmt(GX_VTXFMT6, GX_VA_TEX0, GX_TEX_ST, GX_S16, 10);
	GX_SetNumChans(1);
	GX_SetTevKColor(GX_KCOLOR0, tint);
	for (int i = 0; i < m->ng; i++) {
		MshGroup *g = &m->g[i];
		bool see = g->kind == MK_SEE || (tint.a < 255);
		if (see != see_pass) continue;
		Mtx s, mv; guMtxScale(s, g->scale_ / 32767.f, g->scale_ / 32767.f, g->scale_ / 32767.f); guMtxConcat((MtxP)vm, s, mv);
		GX_LoadPosMtxImm(mv, GX_PNMTX0); GX_LoadNrmMtxImm((MtxP)vn, GX_PNMTX0); GX_SetCurrentMtx(GX_PNMTX0);
		GX_ClearVtxDesc();
		GX_SetVtxDesc(GX_VA_POS, GX_INDEX16); GX_SetVtxDesc(GX_VA_NRM, GX_INDEX16); GX_SetVtxDesc(GX_VA_CLR0, GX_INDEX16);
		if (g->has_tex) GX_SetVtxDesc(GX_VA_TEX0, GX_INDEX16);
		GX_SetArray(GX_VA_POS, g->gpos, 6); GX_SetArray(GX_VA_NRM, g->gnrm, 3); GX_SetArray(GX_VA_CLR0, g->gclr, 3);
		if (g->has_tex) GX_SetArray(GX_VA_TEX0, g->guv, 4);
		GX_InvVtxCache();
		if (g->kind == MK_LIT) GX_SetChanCtrl(GX_COLOR0, GX_ENABLE, GX_SRC_REG, GX_SRC_VTX, GX_LIGHT0 | GX_LIGHT1 | GX_LIGHT2 | GX_LIGHT3, GX_DF_CLAMP, GX_AF_NONE);
		else GX_SetChanCtrl(GX_COLOR0, GX_DISABLE, GX_SRC_REG, GX_SRC_VTX, GX_LIGHTNULL, GX_DF_NONE, GX_AF_NONE);
		GX_SetChanCtrl(GX_ALPHA0, GX_DISABLE, GX_SRC_REG, GX_SRC_REG, GX_LIGHTNULL, GX_DF_NONE, GX_AF_NONE);
		GX_SetChanMatColor(GX_ALPHA0, (GXColor){ 0, 0, 0, g->kind == MK_SEE ? g->alpha : 255 });
		/* stage 0: the texture (if any) times the lit colour; stage 1: times the tint */
		GX_SetNumTevStages(2);
		if (g->has_tex) {
			GX_LoadTexObj(&g->tex_obj, GX_TEXMAP0);
			GX_SetNumTexGens(1); GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
			GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0); GX_SetTevOp(GX_TEVSTAGE0, GX_MODULATE);
		} else {
			GX_SetNumTexGens(0);
			GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLOR0A0); GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
		}
		GX_SetTevOrder(GX_TEVSTAGE1, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLORNULL);
		GX_SetTevKColorSel(GX_TEVSTAGE1, GX_TEV_KCSEL_K0); GX_SetTevKAlphaSel(GX_TEVSTAGE1, GX_TEV_KASEL_K0_A);
		GX_SetTevColorIn(GX_TEVSTAGE1, GX_CC_ZERO, GX_CC_CPREV, GX_CC_KONST, GX_CC_ZERO);
		GX_SetTevColorOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
		GX_SetTevAlphaIn(GX_TEVSTAGE1, GX_CA_ZERO, GX_CA_APREV, GX_CA_KONST, GX_CA_ZERO);
		GX_SetTevAlphaOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
		GX_CallDispList(g->dl, g->dl_size);
	}
	GX_SetNumTevStages(1);
}

/* ------------------------------------------------------------ portraits (kept: the last 64 asked for) */
typedef struct { int card; u32 used; GXTexObj obj; void *img; } PorSlot;
static PorSlot pors[64]; static int npor; static u32 por_clock; static u8 por_missing[HB_NCARDS_ALL];
bool portrait_tex(int card, GXTexObj *out) {
	if (card < 0 || card >= HB_NCARDS_ALL || por_missing[card]) return false;
	por_clock++;
	for (int i = 0; i < npor; i++) if (pors[i].card == card) { pors[i].used = por_clock; *out = pors[i].obj; return true; }
	char name[32]; snprintf(name, sizeof name, "por/%s", hb_cards[card].id);
	u32 n; u8 *b = read_entry(name, &n);
	if (!b) { por_missing[card] = 1; return false; }
	PorSlot *s;
	if (npor < 64) s = &pors[npor++];
	else { s = &pors[0]; for (int i = 1; i < 64; i++) if (pors[i].used < s->used) s = &pors[i]; free(s->img); }
	u16 w = be16(b), h = be16(b + 2); u8 fmt = b[4];
	s->img = memalign(32, n - 8); memcpy(s->img, b + 8, n - 8); free(b);
	DCFlushRange(s->img, n - 8);
	GX_InitTexObj(&s->obj, s->img, w, h, fmt, GX_CLAMP, GX_CLAMP, GX_FALSE);
	GX_InitTexObjLOD(&s->obj, GX_LINEAR, GX_LINEAR, 0, 0, 0, GX_FALSE, GX_FALSE, GX_ANISO_1);
#ifndef GEKKO
	pcemu_texture_changed(s->img);
#endif
	s->card = card; s->used = por_clock; *out = s->obj;
	return true;
}
