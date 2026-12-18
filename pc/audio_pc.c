/* audio_pc.c - (PC test builds) ARAM and AESND on a PC: ARAM is 16 MB of memory, and the
 * DSP voices are a thread that takes each streamed buffer at the voice's rate and writes
 * what it hears to pc/shots/audio.wav (when HB_WAV is set), so the sound can be checked. */
#include <gccore.h>
#include <aesndlib.h>
#include <ogc/aram.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint8_t aram[16 << 20];
static int ar_ok;
u32 AR_Init(u32 *stack, u32 n) { (void)stack; (void)n; ar_ok = 1; return 0x4000; }
u32 AR_CheckInit(void) { return ar_ok; }
u32 AR_GetDMAStatus(void) { return 0; }
void AR_StartDMA(u32 dir, u32 mem, u32 aaddr, u32 len) { (void)dir; (void)mem; (void)aaddr; (void)len; }   /* (32-bit addresses: see below) */
void pc_aram_dma(u32 dir, void *mem, u32 aaddr, u32 len) {
	if (aaddr + len > sizeof aram) return;
	if (dir == AR_MRAMTOARAM) memcpy(aram + aaddr, mem, len);
	else memcpy(mem, aram + aaddr, len);
}

struct aesndpb_t { AESNDVoiceCallback cb; const void *buf; u32 len, freq, fmt; int playing, stream, looped; u16 vl, vr; };
static struct aesndpb_t pbs[4]; static int npb;
static FILE *wav; static long wav_frames;
static void wav_close(void) {
	if (!wav) return;
	long bytes = wav_frames * 4;
	fseek(wav, 4, SEEK_SET); uint32_t v = (uint32_t)(36 + bytes); fwrite(&v, 4, 1, wav);
	fseek(wav, 40, SEEK_SET); v = (uint32_t)bytes; fwrite(&v, 4, 1, wav);
	fclose(wav); wav = NULL;
}
static void *dsp_main(void *a) {
	(void)a;
	struct timespec t0; clock_gettime(CLOCK_MONOTONIC, &t0);
	double played = 0;
	for (;;) {
		struct timespec ts = { 0, 4 * 1000000 }; nanosleep(&ts, NULL);
		struct timespec now; clock_gettime(CLOCK_MONOTONIC, &now);
		double el = (now.tv_sec - t0.tv_sec) + (now.tv_nsec - t0.tv_nsec) / 1e9;
		for (int i = 0; i < npb; i++) {
			struct aesndpb_t *p = &pbs[i];
			if (!p->playing || !p->freq) continue;
			/* as libaesnd on GameCube: a buffer goes to the DSP in 1152-byte pieces, and the
			 * last piece is padded with silence, so a length that isn't a multiple of 1152
			 * plays a gap after every buffer (heard as crackling) */
			u32 bpf = p->fmt == VOICE_STEREO16 ? 4 : 2, padded = (p->len + 1151) / 1152 * 1152;
			u32 frames = padded / bpf;
			while (played + (double)frames / p->freq <= el) {
				if (wav && p->fmt == VOICE_STEREO16) {
					const s16 *s = p->buf; u32 real = p->len / bpf;
					for (u32 k = 0; k < frames; k++) { s16 o[2] = { 0, 0 }; if (k < real) { o[0] = (s16)(s[k * 2] * p->vl / 255); o[1] = (s16)(s[k * 2 + 1] * p->vr / 255); } fwrite(o, 2, 2, wav); }
					wav_frames += frames; fflush(wav);
				}
				played += (double)frames / p->freq;
				/* as libaesnd: the stream callback runs, then a voice that isn't looped stops */
				if (p->stream && p->cb) p->cb(p, VOICE_STATE_STREAM);
				if (!p->looped) { p->playing = 0; break; }
				padded = (p->len + 1151) / 1152 * 1152; frames = padded / bpf;
				if (!frames) break;
			}
		}
	}
	return NULL;
}
void AESND_Init(void) {
	static int once; if (once) return; once = 1;
	if (getenv("HB_WAV")) {
		wav = fopen("pc/shots/audio.wav", "wb");
		if (wav) {
			/* 32 kHz stereo 16-bit */
			uint8_t h[44] = { 'R','I','F','F',0,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,1,0,2,0,0x00,0x7d,0,0,0x00,0xf4,0x01,0,4,0,16,0,'d','a','t','a',0,0,0,0 };
			fwrite(h, 1, 44, wav); atexit(wav_close);
		}
	}
	pthread_t t; pthread_create(&t, NULL, dsp_main, NULL);
}
void AESND_Reset(void) {}
void AESND_Pause(bool p) { (void)p; }
AESNDPB *AESND_AllocateVoice(AESNDVoiceCallback cb) { if (npb >= 4) return NULL; struct aesndpb_t *p = &pbs[npb++]; memset(p, 0, sizeof *p); p->cb = cb; p->vl = p->vr = 255; return p; }
void AESND_FreeVoice(AESNDPB *pb) { pb->playing = 0; }
void AESND_SetVoiceStream(AESNDPB *pb, bool s) { pb->stream = s; }
void AESND_SetVoiceVolume(AESNDPB *pb, u16 l, u16 r) { pb->vl = l; pb->vr = r; }
void AESND_SetVoiceBuffer(AESNDPB *pb, const void *b, u32 len) { pb->buf = b; pb->len = len; }
void AESND_SetVoiceStop(AESNDPB *pb, bool s) { if (s) pb->playing = 0; }
void AESND_PlayVoice(AESNDPB *pb, u32 fmt, const void *b, u32 len, u32 freq, u32 delay, bool looped) { (void)delay; pb->looped = looped; pb->fmt = fmt; pb->buf = b; pb->len = len; pb->freq = freq; pb->playing = 1; }
