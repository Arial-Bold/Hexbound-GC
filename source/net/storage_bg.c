/* storage_bg.c - see storage.h: files written in the background. The SD card can take a
 * while (a slow card, a busy EXI bus), and whoever saves shouldn't wait for it: the game's
 * moves and rolls, or the picture. The data is copied and a low-priority thread writes it;
 * if the same file is saved again before then, only the newest copy is written. */
#include "storage.h"
#include <ogc/lwp.h>
#include <ogc/mutex.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define NJOBS 8
typedef struct { char path[300]; char *data; size_t len; } Job;
static Job jobs[NJOBS];
static int njobs;
static char busy_path[300];   /* the file being written now, or "" */
static mutex_t lk = LWP_MUTEX_NULL;
static lwp_t th = LWP_THREAD_NULL;

static void *writer_main(void *arg) {
	(void)arg;
	for (;;) {
		Job j; bool have = false;
		LWP_MutexLock(lk);
		if (njobs) {
			j = jobs[0]; memmove(jobs, jobs + 1, sizeof(Job) * (size_t)(njobs - 1)); njobs--; have = true;
			snprintf(busy_path, sizeof busy_path, "%s", j.path);
		}
		LWP_MutexUnlock(lk);
		if (!have) { usleep(15000); continue; }
		storage_write_atomic(j.path, j.data, j.len);
		free(j.data);
		LWP_MutexLock(lk); busy_path[0] = 0; LWP_MutexUnlock(lk);
	}
	return NULL;
}

static void start(void) {
	if (lk == LWP_MUTEX_NULL) LWP_MutexInit(&lk, false);
	/* below the game (40), the main loop and the music: it runs when they wait */
	if (th == LWP_THREAD_NULL) LWP_CreateThread(&th, writer_main, NULL, NULL, 64 * 1024, 30);
}

bool storage_write_later(const char *path, const void *data, size_t len) {
	char *copy = malloc(len ? len : 1);
	if (!copy) return storage_write_atomic(path, data, len);
	memcpy(copy, data, len);
	start();
	for (;;) {
		LWP_MutexLock(lk);
		for (int i = 0; i < njobs; i++)
			if (!strcmp(jobs[i].path, path)) { free(jobs[i].data); jobs[i].data = copy; jobs[i].len = len; LWP_MutexUnlock(lk); return true; }
		if (njobs < NJOBS) {
			Job *j = &jobs[njobs++];
			snprintf(j->path, sizeof j->path, "%s", path); j->data = copy; j->len = len;
			LWP_MutexUnlock(lk); return true;
		}
		LWP_MutexUnlock(lk);
		usleep(5000);   /* full: wait for a slot */
	}
}

bool storage_writing(const char *path) {
	if (lk == LWP_MUTEX_NULL) return false;
	bool any = false;
	LWP_MutexLock(lk);
	if (!path) any = njobs > 0 || busy_path[0];
	else { any = !strcmp(busy_path, path); for (int i = 0; i < njobs && !any; i++) if (!strcmp(jobs[i].path, path)) any = true; }
	LWP_MutexUnlock(lk);
	return any;
}

void storage_flush(void) {
	while (storage_writing(NULL)) usleep(2000);
}
