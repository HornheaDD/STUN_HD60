// Runs the game without a window, with the same scripted player as the MAME recordings, and saves pictures.
// usage: headless stunrun.zip-or-its-folder ("" = the built-in one) frames [every] [outprefix]     env: ATTRACT=1  LEV=n (force level)  AY=0-255 (course choice)  SEED=n (random player instead)  FREE=1 (free play)  NOCOIN=1 (the player inserts none)  AGAIN=1 (presses start now and then: continues)
#include "board.h"
#include "extra.h"
#include "sound.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <math.h>
#include <time.h>
void board_fatal(const char *f, ...) { va_list a; va_start(a, f); printf("STOP at frame %ld: ", board_frames); vprintf(f, a); printf("\n"); exit(3); }
static void snd(int c) { static int n; if (getenv("SOUND") && n++ < 2000) printf("[f%ld snd %d]\n", board_frames, c); }
extern unsigned *board_prof; extern long board_div0; void board_poke16(uint32_t, uint32_t); uint32_t board_peek16(uint32_t);
int main(int c, char **v) {
	long n = atol(v[2]), every = c > 3 ? atol(v[3]) : 0; char err[300]; if (board_init(v[1], getenv("NV") ? getenv("NV") : "no-settings-file", err, sizeof err)) { printf("%s\n", err); return 2; } board_sound = snd; if (getenv("STOCK")) board_stock_speed(); if (getenv("FREE")) board_free_play(1); if (getenv("WIDESCREEN")) wide_on = 1; if (getenv("IT")) it_on = atoi(getenv("IT")); int hd = !!getenv("HD"); if (hd) printf("%d HD images\n", hd_init(v[1][0] ? "private/hdpack" : "", 3, 5));
	long f0 = getenv("F0") ? atol(getenv("F0")) : 0;
	if (getenv("PCS")) board_prof = calloc(0x80000, 4);   // PCS=1: where does the main CPU spend its time?
	struct timespec t0, t1; clock_gettime(CLOCK_MONOTONIC, &t0); int att = !!getenv("ATTRACT"); long j0 = 0;
	int lev = getenv("LEV") ? atoi(getenv("LEV")) : -1, ay = getenv("AY") ? atoi(getenv("AY")) : 128, seed = getenv("SEED") ? atoi(getenv("SEED")) : 0; srand(seed); int maxl = 0; static int cnt[64];
	FILE *wav = getenv("WAV") ? fopen(getenv("WAV"), "wb") : 0;   // WAV=file: the sound as float32 mono 48000 Hz, no header
	for (long t = 1; t <= n; t++) {
		if (!att) { unsigned b = 0; if (((t >= 600 && t < 620) || (t >= 640 && t < 660)) && !getenv("NOCOIN")) b |= IN_COIN; if ((t >= 700 && t < 720) || (t >= 900 && t < 920)) b |= IN_START; if (t >= 1000 && (t / 30) % 2) b |= IN_FIRE; if (getenv("AGAIN") && t > 2500 && t % 400 < 10) b |= IN_START;
			board_in.buttons = b; if (t > 1100) board_in.x = 128 + (int)floor(60 * sin(t / 70.0)); }
		if (!att && t < 1000) board_in.y = ay; else board_in.y = 128;
		if (lev >= 0 && t >= 960 && t < 1100) board_poke16(0xff9578, lev);
		if (seed && t > 500) { static unsigned hold; static int x = 128, y = 128; if (rand() % 12 == 0) { hold = 0; if (rand() % 2) hold |= IN_FIRE; if (rand() % 5 == 0) hold |= IN_START; if (rand() % 6 == 0) hold |= IN_COIN; x = rand() % 256; y = rand() % 3 ? 128 : rand() % 256; } board_in.buttons = hold; board_in.x = x; board_in.y = y; }
		board_run_frame(); { static float sb[48000]; int k = snd_samples(sb, 48000); if (wav) fwrite(sb, 4, k, wav); } { int l = board_peek16(0xff9578); if (l < 64) cnt[l]++; if (l > maxl && l < 64) maxl = l; }
		int pw = 0, ph = 0; const uint32_t *pic = hd ? hd_picture(&pw, &ph) : 0; if (every && t >= f0 && t % every == 0) { if (!hd) pic = lo_picture(&pw, &ph); char p[600]; snprintf(p, sizeof p, "%s%05ld.ppm", c > 4 ? v[4] : "f", t); FILE *f = fopen(p, "wb"); fprintf(f, "P6 %d %d 255\n", pw, ph); for (int i = 0; i < pw * ph; i++) { uint32_t q = pic[i]; fputc(q >> 16, f); fputc(q >> 8, f); fputc(q, f); } fclose(f);
			printf("frame %ld: %ld 3D jobs since last\n", t, board_jobs - j0); j0 = board_jobs; } }
	if (board_prof) for (int k = 0; k < 16; k++) { int b = 0; for (int i = 0; i < 0x80000; i++) if (board_prof[i] > board_prof[b]) b = i; printf("%06X %u\n", b * 2, board_prof[b]); board_prof[b] = 0; }
	clock_gettime(CLOCK_MONOTONIC, &t1); double s = (t1.tv_sec - t0.tv_sec) + (t1.tv_nsec - t0.tv_nsec) * 1e-9; printf("%ld frames in %.2f s = %.1fx real time\n", n, s, n / 60.0 / s); if (board_div0) printf("divisions by zero skipped: %ld\n", board_div0); printf("side strips: %ld made, %ld missed; extra frames: %ld drawn, %ld missed; check: %ld of %ld differ\n", it_wide, it_nowide, it_made, it_missed, it_wrong, it_checked); printf("sound: %lu commands lost, %lu instructions interpreted\n", snd_lost, snd_untranslated); if (wav) fclose(wav); printf("levels seen:"); for (int i = 0; i < 64; i++) if (cnt[i]) printf(" %d", i); printf("\n"); return 0; }
