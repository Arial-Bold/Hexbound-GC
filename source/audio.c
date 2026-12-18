/* audio.c - see audio.h */
#include "audio.h"
#include "assets.h"
#include <aesndlib.h>
#include <gccore.h>
#include <math.h>
#include <ogc/aram.h>
#include <ogc/arqueue.h>
#include <ogc/lwp_watchdog.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include "net/thr.h"

#define RATE 32000
#define BLOCK 1024                 /* samples per channel per ADPCM block */
#define BLK_BYTES (4 + BLOCK / 2)
/* stereo frames handed to the DSP at a time: 36 ms. It MUST fill whole 1152-byte pieces
 * (288 stereo frames): libaesnd copies a buffer to the DSP in pieces that size and pads the
 * last one with silence, so 1024 frames played a 4 ms gap every 32 ms, a crackle */
#define CHUNK 1152
#define NCHUNKS 6
#define MUSIC_BASE 0x400000u       /* ARAM: the songs from 4 MB in */
#define ARAM_TOP 0x1000000u

/* ------------------------------------------------------------ IMA ADPCM */
static const s16 STEP[89] = {7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
static const s8 IDX[16] = {-1,-1,-1,-1,2,4,6,8,-1,-1,-1,-1,2,4,6,8};
/* one channel's block into out (stride 1) */
static void dec_block(const u8 *b, s16 *out) {
	int pred = (s16)(b[0] << 8 | b[1]), idx = b[2]; if (idx > 88) idx = 88;
	const u8 *d = b + 4;
	for (int i = 0; i < BLOCK; i++) {
		int code = (i & 1) ? d[i >> 1] >> 4 : d[i >> 1] & 15, step = STEP[idx];
		int diff = step >> 3;
		if (code & 4) diff += step; if (code & 2) diff += step >> 1; if (code & 1) diff += step >> 2;
		pred += (code & 8) ? -diff : diff; if (pred > 32767) pred = 32767; if (pred < -32768) pred = -32768;
		idx += IDX[code]; if (idx < 0) idx = 0; if (idx > 88) idx = 88;
		out[i] = (s16)pred;
	}
}
typedef struct { u32 rate; u8 nc, loop; u32 n, nblocks; const u8 *data; } Clip;
static bool clip_parse(const u8 *b, Clip *c) {
	c->rate = (u32)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]; c->nc = b[4]; c->loop = b[5];
	c->n = (u32)b[8] << 24 | b[9] << 16 | b[10] << 8 | b[11]; c->nblocks = (u32)b[12] << 24 | b[13] << 16 | b[14] << 8 | b[15];
	c->data = b + 16; return c->nc == 1 || c->nc == 2;
}

/* ------------------------------------------------------------ ARAM */
#ifdef GEKKO
/* through libogc's ARAM queue, the same one AESND streams its voices through, so the two
 * never start a transfer on top of each other (called from the loader and mixer threads) */
static bool dma(u32 dir, void *mram, u32 aram, u32 len) {
	static ARQRequest req;
	static mutex_t m = LWP_MUTEX_NULL;
	if (m == LWP_MUTEX_NULL) LWP_MutexInit(&m, false);
	LWP_MutexLock(m);
	ARQ_PostRequest(&req, 0x48425344, dir == AR_MRAMTOARAM ? ARQ_MRAMTOARAM : ARQ_ARAMTOMRAM, ARQ_PRIO_LO, aram, (u32)MEM_VIRTUAL_TO_PHYSICAL(mram), len);
	LWP_MutexUnlock(m);
	return true;
}
#else
void pc_aram_dma(u32 dir, void *mem, u32 aaddr, u32 len);   /* (PC test builds: pc/audio_pc.c) */
static bool dma(u32 dir, void *mram, u32 aram, u32 len) { pc_aram_dma(dir, mram, aram, len); return true; }
#endif

/* ------------------------------------------------------------ the songs */
enum { SONG_MENU, SONG_BATTLE, SONG_VICTORY, SONG_DEFEAT, NSONGS };
static const char *SONG_NAMES[NSONGS] = { "menu", "battle", "victory", "defeat" };
#define SBLK 1056                  /* a stereo block (2 x 516 bytes) padded to 32 */
typedef struct { bool loaded, failed; u32 aram; Clip c; } Song;
static Song songs[NSONGS];
static u32 aram_next = MUSIC_BASE;
static bool load_song(int i) {
	Song *s = &songs[i];
	if (s->loaded || s->failed) return s->loaded;
	char name[32]; snprintf(name, sizeof name, "snd/m_%s", SONG_NAMES[i]);
	u32 n; u8 *b = asset_read(name, &n);
	if (!b || !clip_parse(b, &s->c) || s->c.nc != 2) { free(b); s->failed = true; return false; }
	u32 need = s->c.nblocks * SBLK;
	if (aram_next + need > ARAM_TOP) { free(b); s->failed = true; return false; }
	s->aram = aram_next; aram_next += need;
	static u8 bounce[SBLK * 16] __attribute__((aligned(32)));
	for (u32 k = 0; k < s->c.nblocks; k += 16) {
		u32 m = s->c.nblocks - k < 16 ? s->c.nblocks - k : 16;
		memset(bounce, 0, sizeof bounce);
		for (u32 j = 0; j < m; j++) memcpy(bounce + j * SBLK, s->c.data + (size_t)(k + j) * 2 * BLK_BYTES, 2 * BLK_BYTES);
		DCFlushRange(bounce, m * SBLK);
		dma(AR_MRAMTOARAM, bounce, s->aram + k * SBLK, m * SBLK);
	}
	free(b);
	s->c.data = NULL;
	s->loaded = true;
	return true;
}
/* a song playing: where it is, and its fade */
typedef struct { int song; u32 pos; float gain, target, rate; bool on; s16 buf[2][BLOCK]; int buf_blk; } Track;
static Track tracks[2];
static volatile int want_song = -1;   /* asked for; the mixer moves to it */
static volatile bool running;
static int cur_song = -1;
static u32 song_done_at;                /* a song that played once ended: back to the menu after a moment */

static void track_fetch(Track *t, int blk) {
	static u8 raw[SBLK] __attribute__((aligned(32)));
	Song *s = &songs[t->song];
	DCInvalidateRange(raw, SBLK);
	if (!dma(AR_ARAMTOMRAM, raw, s->aram + (u32)blk * SBLK, SBLK)) memset(raw, 0, SBLK);
	DCInvalidateRange(raw, SBLK);
	dec_block(raw, t->buf[0]); dec_block(raw + BLK_BYTES, t->buf[1]);
	t->buf_blk = blk;
}

/* ------------------------------------------------------------ the effects */
typedef struct { char name[24]; u8 *raw; Clip c; bool failed; } Sfx;
static Sfx sfxs[64]; static int nsfx;
static mutex_t lock = LWP_MUTEX_NULL;
static Sfx *sfx_find(const char *name) {
	for (int i = 0; i < nsfx; i++) if (!strcmp(sfxs[i].name, name)) return sfxs[i].failed ? NULL : &sfxs[i];
	if (nsfx >= 64) return NULL;
	Sfx *s = &sfxs[nsfx++]; snprintf(s->name, sizeof s->name, "%s", name);
	char full[32]; snprintf(full, sizeof full, "snd/%s", name);
	u32 n; s->raw = asset_read(full, &n);
	if (!s->raw || !clip_parse(s->raw, &s->c)) { free(s->raw); s->raw = NULL; s->failed = true; return NULL; }
	return s;
}
#define NVOICES 16
typedef struct { Sfx *s; u32 pos; s32 wait; float gain; int blk; s16 buf[2][BLOCK]; } Voice;
static Voice voices[NVOICES];
/* asked from other threads: a small queue the mixer drains */
typedef struct { Sfx *s; float delay, gain; } Req;
static Req reqs[32]; static volatile int req_w, req_r;

/* ------------------------------------------------------------ the mixer */
static s16 chunks[NCHUNKS][CHUNK * 2] __attribute__((aligned(32)));
static s16 quiet[CHUNK * 2] __attribute__((aligned(32)));
static volatile u32 filled, handed;
static AESNDPB *pb;
static volatile float vol_music = .36f, vol_sfx = .64f;
static lwp_t mix_thread = LWP_THREAD_NULL;

static void voice_cb(AESNDPB *p, u32 st) {
	if (st != VOICE_STATE_STREAM) return;
	if (filled > handed) { AESND_SetVoiceBuffer(p, chunks[handed % NCHUNKS], CHUNK * 4); handed++; }
	else AESND_SetVoiceBuffer(p, quiet, CHUNK * 4);
}
static void mix_chunk(s16 *out) {
	static float acc[CHUNK * 2];
	memset(acc, 0, sizeof acc);
	/* the song: start what was asked for; fade the old one out */
	int w = want_song;
	if (w != cur_song) {
		if (w < 0 || songs[w].loaded) {
			if (tracks[0].on) { tracks[1] = tracks[0]; tracks[1].target = 0; tracks[1].rate = 1.f / (RATE * (w == SONG_VICTORY || w == SONG_DEFEAT ? .6f : 1.6f)); }
			tracks[0].on = false;
			if (w >= 0) { Track *t = &tracks[0]; t->song = w; t->pos = 0; t->buf_blk = -1; t->on = true; t->gain = 0; t->target = 1; t->rate = 1.f / (RATE * .4f); }
			cur_song = w;
		}
	}
	for (int ti = 0; ti < 2; ti++) {
		Track *t = &tracks[ti]; if (!t->on) continue;
		Song *s = &songs[t->song];
		float vm = vol_music;
		for (int i = 0; i < CHUNK; i++) {
			if (t->pos >= s->c.n) {
				if (s->c.loop) t->pos = 0;
				else { t->on = false; if (ti == 0) { song_done_at = filled; } break; }
			}
			int blk = (int)(t->pos / BLOCK);
			if (blk != t->buf_blk) track_fetch(t, blk);
			int j = (int)(t->pos % BLOCK);
			if (t->gain < t->target) { t->gain += t->rate; if (t->gain > t->target) t->gain = t->target; }
			else if (t->gain > t->target) { t->gain -= t->rate; if (t->gain <= t->target) { t->gain = t->target; if (t->target <= 0) { t->on = false; break; } } }
			float g = t->gain * vm;
			acc[i * 2] += t->buf[0][j] * g; acc[i * 2 + 1] += t->buf[1][j] * g;
			t->pos++;
		}
	}
	/* a song that plays once is followed by the menu's, as in the PC game */
	if (cur_song >= 0 && !tracks[0].on && song_done_at && filled - song_done_at > 25) { song_done_at = 0; want_song = SONG_MENU; }
	/* new effects */
	while (req_r != req_w) {
		Req *r = &reqs[req_r % 32]; req_r++;
		Voice *v = NULL;
		for (int i = 0; i < NVOICES; i++) if (!voices[i].s) { v = &voices[i]; break; }
		if (!v) { v = &voices[0]; for (int i = 1; i < NVOICES; i++) if (voices[i].pos > v->pos) v = &voices[i]; }   /* the oldest gives way */
		v->s = r->s; v->pos = 0; v->wait = (s32)(r->delay * RATE); v->gain = r->gain; v->blk = -1;
	}
	float vs = vol_sfx;
	for (int vi = 0; vi < NVOICES; vi++) {
		Voice *v = &voices[vi]; if (!v->s) continue;
		const Clip *c = &v->s->c; int nc = c->nc;
		for (int i = 0; i < CHUNK; i++) {
			if (v->wait > 0) { v->wait--; continue; }
			if (v->pos >= c->n) { v->s = NULL; break; }
			int blk = (int)(v->pos / BLOCK);
			if (blk != v->blk) { for (int ch = 0; ch < nc; ch++) dec_block(c->data + ((size_t)blk * nc + ch) * BLK_BYTES, v->buf[ch]); v->blk = blk; }
			int j = (int)(v->pos % BLOCK); float g = v->gain * vs;
			acc[i * 2] += v->buf[0][j] * g; acc[i * 2 + 1] += v->buf[nc - 1][j] * g;
			v->pos++;
		}
	}
	for (int i = 0; i < CHUNK * 2; i++) { float x = acc[i]; if (x > 32767) x = 32767; if (x < -32768) x = -32768; out[i] = (s16)x; }
}
static lwp_t load_thread = LWP_THREAD_NULL;
static void *loader_main(void *arg) {
	(void)arg;
	/* the songs into ARAM (menu first), then every effect into memory */
	for (int i = 0; i < NSONGS && running; i++) load_song(i);
	return NULL;
}
static void *mixer_main(void *arg) {
	(void)arg;
	while (running) {
		while (filled < handed + NCHUNKS - 1) {
			s16 *c = chunks[filled % NCHUNKS];
			LWP_MutexLock(lock);
			mix_chunk(c);
			LWP_MutexUnlock(lock);
			DCFlushRange(c, CHUNK * 4);
			filled++;
		}
		thr_sleep_ms(8);
	}
	return NULL;
}

void audio_init(void) {
	LWP_MutexInit(&lock, false);
	AESND_Init();   /* (it sets up ARAM and its queue, which the songs use too) */
	AESND_Pause(false);
	memset(quiet, 0, sizeof quiet); DCFlushRange(quiet, sizeof quiet);
	pb = AESND_AllocateVoice(voice_cb);
	if (!pb) return;
	running = true;
	LWP_CreateThread(&mix_thread, mixer_main, NULL, NULL, 64 * 1024, 70);
	LWP_CreateThread(&load_thread, loader_main, NULL, NULL, 32 * 1024, 40);
	AESND_SetVoiceStream(pb, true);
	AESND_SetVoiceVolume(pb, 255, 255);
	/* looped: a streaming voice must be, or AESND stops it when its first buffer runs out
	 * instead of moving on to the buffer the callback hands it */
	AESND_PlayVoice(pb, VOICE_STEREO16, quiet, CHUNK * 4, RATE, 0, true);
}
void audio_shutdown(void) {
	if (!running) return;
	running = false;
	if (mix_thread != LWP_THREAD_NULL) LWP_JoinThread(mix_thread, NULL);
	if (load_thread != LWP_THREAD_NULL) LWP_JoinThread(load_thread, NULL);
	if (pb) { AESND_SetVoiceStop(pb, true); AESND_FreeVoice(pb); pb = NULL; }
	AESND_Pause(true);
}
void audio_set_volume(float music, float sfx) {
	/* the PC game's buses: music^2 x .75 (the songs were rendered at .75), effects sfx^2 */
	vol_music = music * music;
	vol_sfx = sfx * sfx;
}
void audio_music(const char *song) {
	int w = -1;
	for (int i = 0; song && i < NSONGS; i++) if (!strcmp(song, SONG_NAMES[i])) w = i;
	want_song = w;
}
void audio_sfx(const char *name, float delay, float a) {
	if (!running) return;
	char full[32]; float gain = 1;
	/* the variants baked for the effects that take an argument, or that are random */
	static u32 rr = 12345; rr = rr * 1103515245u + 12345u; int v3 = (int)((rr >> 16) % 3), v2 = (int)((rr >> 16) & 1);
	if (!strcmp(name, "dice")) {
		int n = (int)a; static const int have[] = {1, 2, 3, 4, 5, 6, 8, 10}; int best = 3;
		if (a < 0) snprintf(full, sizeof full, "dice_q");
		else { for (int i = 0; i < 8; i++) if (abs(have[i] - n) < abs(best - n)) best = have[i]; snprintf(full, sizeof full, "dice_%d", best); }
	}
	else if (!strcmp(name, "step")) snprintf(full, sizeof full, "step_%s", a > 0 ? "h" : "l");
	else if (!strcmp(name, "icestep") || !strcmp(name, "squelch")) { if (a > 0) snprintf(full, sizeof full, "%s_h", name); else snprintf(full, sizeof full, "%s_l%d", name, v2); }
	else if (!strcmp(name, "splash")) snprintf(full, sizeof full, "splash_%s", a > 0 ? "b" : "s");
	else if (!strcmp(name, "tick") || !strcmp(name, "build")) snprintf(full, sizeof full, "%s_%d", name, v3);
	else if (!strcmp(name, "hit") || !strcmp(name, "death")) snprintf(full, sizeof full, "%s_%d", name, v2);
	else snprintf(full, sizeof full, "%s", name);
	Sfx *s = sfx_find(full);   /* (read from the card the first time: the mixer isn't held up) */
	if (!s) return;
	LWP_MutexLock(lock);
	if (req_w - req_r < 32) { Req *r = &reqs[req_w % 32]; r->s = s; r->delay = delay; r->gain = gain; req_w++; }
	LWP_MutexUnlock(lock);
}

/* ------------------------------------------------------------ sounds follow the game (audioWatch) */
typedef struct { char id[HB_IDLEN]; HKey k; int16_t hp; int16_t card; } USnap;
typedef struct {
	bool on; double born; char code[16]; int phase; char turn[48];
	int nu; USnap u[HB_MAXUNITS];
	double roll, thr; int thrN; bool d20; u32 st, map; int army;
} Snap;
static Snap prev;
static u32 fnv_tab(const HexTab *t) { u32 h = 2166136261u; for (int i = 0; i < t->n; i++) { h = (h ^ (u32)t->key[i]) * 16777619u; for (const char *c = t->val[i]; *c; c++) h = (h ^ (u8)*c) * 16777619u; } return h; }
void audio_watch(const HbState *s, bool (*mine)(int seat)) {
	static Snap snap;
	if (!s) { prev.on = false; audio_music("menu"); return; }
	memset(&snap, 0, sizeof snap);
	snap.on = true; snap.born = s->born; snprintf(snap.code, sizeof snap.code, "%s", s->code); snap.phase = s->phase;
	if (s->turn.present && s->turn.seat >= 0) snprintf(snap.turn, sizeof snap.turn, "%d|%d|%d", s->turn.round, s->turn.idx, s->turn.seat);
	for (int i = 0; i < s->nunits && i < HB_MAXUNITS; i++) { USnap *u = &snap.u[snap.nu++]; snprintf(u->id, sizeof u->id, "%s", s->units[i].id); u->k = s->units[i].k; u->hp = s->units[i].hp; u->card = s->units[i].card; }
	snap.roll = s->has_roll && s->roll.present ? s->roll.id : 0;
	snap.thr = s->has_lastThrow && s->lastThrow.present ? s->lastThrow.id : 0;
	snap.thrN = s->has_lastThrow ? s->lastThrow.faces.n : 0; snap.d20 = s->has_lastThrow && s->lastThrow.init;
	snap.st = fnv_tab(&s->strc); snap.map = s->phase == PH_MAP ? fnv_tab(&s->map) : 0;
	for (int i = 0; i < HB_MAXP; i++) snap.army += s->narmy[i];
	/* the music follows the game */
	if (s->phase == PH_DEPLOY || s->phase == PH_BATTLE) audio_music("battle");
	else if (s->phase == PH_OVER) {
		bool any = false, won = false; for (int i = 0; i < s->n; i++) if (mine(i) && !isBot(s, i)) { any = true; if (i == s->winner) won = true; }
		static double over_born = -1;
		if (over_born != s->born) { over_born = s->born; audio_music((s->winner >= 0 && (!any || won)) ? "victory" : any ? "defeat" : "victory"); }
	} else audio_music("menu");
	Snap *p = &prev;
	bool same = p->on && p->born == snap.born && !strcmp(p->code, snap.code);
	if (same) {
		float delay = 0; bool attack = false;
		if (snap.thr && snap.thr != p->thr) { if (snap.d20) audio_sfx("d20", 0, 0); else audio_sfx("dice", 0, snap.thrN); delay = 1.2f; }
		if (snap.roll && snap.roll != p->roll && s->roll.present) {
			if (strstr(s->roll.t, "attacks") || strstr(s->roll.t, "moves")) {
				attack = true;
				if (!delay) { int by = s->roll.has_by ? unit_by_id(s, s->roll.by) : -1; audio_sfx(by >= 0 && hb_cards[s->units[by].card].rg > 1 ? "shot" : "swing", 0, 0); audio_sfx("dice", .12f, -1); delay = .85f; }
			}
		}
		int hits = 0, deaths = 0, heals = 0, rises = 0, placed = 0; int mover = -1; HKey mfrom = HNONE, mto = HNONE;
		for (int i = 0; i < snap.nu; i++) {
			USnap *u = &snap.u[i]; USnap *q = NULL;
			for (int j = 0; j < p->nu; j++) if (!strcmp(p->u[j].id, u->id)) { q = &p->u[j]; break; }
			if (!q) continue;
			if (u->hp < q->hp) { if (u->hp <= 0) deaths++; else hits++; } else if (u->hp > q->hp) { if (q->hp <= 0) rises++; else heals++; }
			if (u->k != HNONE && u->k != q->k) { if (q->k == HNONE) placed++; else if (mover < 0) { mover = u->card; mfrom = q->k; mto = u->k; } }
		}
		for (int i = 0; i < deaths && i < 3; i++) audio_sfx("death", delay + i * .2f, 0);
		for (int i = 0; i < hits && i < 3; i++) audio_sfx("hit", delay + (deaths ? .15f : 0) + i * .16f, 0);
		if (attack && !hits && !deaths) audio_sfx("block", delay, 0);
		if (heals) audio_sfx("heal", delay, 0);
		if (rises) audio_sfx("rise", delay + .3f, 0);
		if (mover >= 0) {
			const HbCard *c = &hb_cards[mover]; int tt = topT(s, mto); bool wet = tt == 'w', heavy = c->hp >= 5;
			int n = hdist(mfrom, mto); if (n < 1) n = 1; if (n > 6) n = 6;
			if (cardHas(mover, AB_FLY)) { audio_sfx("wing", 0, 0); audio_sfx("wing", .3f, 0); if (!wet) audio_sfx("step", .62f, heavy); }
			else { const char *fx = tt == 'i' ? "icestep" : tt == 'm' ? "squelch" : "step"; for (int i = 0; i < (wet ? n - 1 : n); i++) audio_sfx(i == n - 1 ? fx : "step", i * .17f, heavy); }
			if (wet) audio_sfx("splash", fminf(1.1f, .3f + n * .07f), heavy);
		}
		for (int i = 0; i < placed && i < 3; i++) audio_sfx("place", i * .08f, 0);
		if (snap.phase != p->phase) { if (snap.phase == PH_BATTLE) audio_sfx("warhorn", 0, 0); else if (snap.phase == PH_MAP || snap.phase == PH_DRAFT || snap.phase == PH_DEPLOY) audio_sfx("phase", 0, 0); }
		else if (snap.phase == PH_BATTLE && snap.turn[0] && strcmp(snap.turn, p->turn)) audio_sfx(mine(s->turn.seat) && !isBot(s, s->turn.seat) ? "yourturn" : "turn", fmaxf(delay, mover >= 0 ? .4f : 0), 0);
		if (snap.st != p->st) audio_sfx("build", 0, 0); else if (snap.map != p->map && snap.map && p->map) audio_sfx("tick", 0, 0);
		if (snap.army > p->army) audio_sfx("card", 0, 0); else if (snap.army < p->army && snap.phase == PH_DRAFT) audio_sfx("close", 0, 0);
	}
	prev = snap;
}
