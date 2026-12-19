/* assets.h - hexbound.dat, the data file beside default.dol (made by tools/bake_assets.js
 * from the PC game's own 3D code): the terrain textures and every miniature. Textures
 * are loaded once; a miniature is read from the card when its card is first drawn. */
#pragma once
#include <gccore.h>
#include <stdbool.h>

bool assets_open(const char *path);
bool assets_ok(void);
bool asset_tex(const char *name, GXTexObj *out);   /* loaded on first use, then kept */

enum { FM_PAINT, FM_CLOTH, FM_SKIN, FM_LEATHER, FM_HAIR, FM_GLOSS, FM_METAL, FM_GLOW, FM_GHOST, FM_CLEAR, FM_COUNT };
typedef struct {
	u8 mat;
	u16 nv, nt;
	s16 *pos;          /* 32-byte aligned, as GX reads them */
	s8 *nrm;
	u8 *clr[6];        /* per seat (made when first needed) */
	u16 nseat; u16 *seat_v; u8 *seat_rgb;   /* the seat-coloured vertices: rgb for seats 1..5 */
	void *dl; u32 dl_size;
} FigGroup;
typedef struct {
	float top, lift, scale;   /* scale: what a position of 32767 means */
	int ngroups;
	FigGroup *g;
	/* the shadow stand-in: positions alone, a few hundred triangles, its own display list */
	float sh_scale; s16 *sh_pos; void *sh_dl; u32 sh_dl_size;
} Fig;
const Fig *fig_get(int card);     /* NULL if it can't be read */
extern u8 fig_light_mask;   /* the lights fig_draw uses: fewer for figures small on screen */
void fig_draw(const Fig *f, int seat, const Mtx view_model, const Mtx view_normal, bool translucent_pass);
void figs_release_all(void);      /* drop the loaded miniatures (a new game) */

/* any entry, read whole into a new 32-byte aligned buffer (free() it); NULL if missing */
u8 *asset_read(const char *name, u32 *size);

/* the PC game's other models (structures, scenery, decorations, the dice), baked by
 * bake/bake_extra.js. Each group keeps CPU copies too, so static scenery can be merged
 * into the terrain's meshes. */
enum { MK_LIT, MK_UNLIT, MK_SEE, MK_CRYSTAL };
typedef struct {
	u8 kind, alpha; char tex[14];
	u16 nv, nt;
	float *p, *n;          /* CPU copies: positions and normals as floats */
	u8 *c;                 /* rgb per vertex */
	float *uv;             /* textured groups */
	u16 *idx;
	s16 *gpos; s8 *gnrm; u8 *gclr; s16 *guv;   /* for GX */
	void *dl; u32 dl_size;
	bool has_tex; GXTexObj tex_obj;
	float scale_;
} MshGroup;
typedef struct { int ng; MshGroup *g; float lo[3], hi[3]; } Msh;
const Msh *msh_get(const char *name);   /* "st_wall", "d_grass", "die"...; NULL if missing */
/* draws one pass (opaque groups, or the see-through ones) with the matrices loaded as given;
 * tint multiplies every colour (alpha too); unlit groups ignore the lights */
void msh_draw(const Msh *m, const Mtx vm, const Mtx vn, GXColor tint, bool see_through_pass);

/* a character's portrait (64 x 76, with alpha), loaded when first asked for */
bool portrait_tex(int card, GXTexObj *out);
