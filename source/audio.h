/* audio.h - the PC game's music and sound effects (rendered from its own synthesizer by
 * bake/bake_audio.js, 32 kHz ADPCM in hexbound.dat), played through the DSP with AESND.
 * The songs sit in ARAM, as the Propeller Arena port taught; the effects in main memory.
 * One stereo DSP voice streams what a mixer thread makes: the song (crossfading when it
 * changes) and up to 16 effects at once. */
#pragma once
#include <stdbool.h>
#include "rules/hb_core.h"

void audio_init(void);
void audio_shutdown(void);
void audio_set_volume(float music, float sfx);   /* 0..1 each, as the settings show them */
void audio_music(const char *song);              /* "menu", "battle", "victory", "defeat", or NULL for quiet */
/* an effect by the PC game's name ("click", "hit", "dice"...); a = its first argument
 * (dice count, heavy step, big splash...); delay in seconds */
void audio_sfx(const char *name, float delay, float a);
/* sounds that follow the game, as the PC game's audioWatch(): call with each new view
 * (NULL when there's no game); mine: whether this GameCube plays that seat */
void audio_watch(const HbState *s, bool (*mine)(int seat));
