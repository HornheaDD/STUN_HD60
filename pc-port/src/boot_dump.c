// Building only: the programs of the two graphics chips are packed inside the ROM and the game itself unpacks them when it starts. Runs the translated game
// until it has loaded one of them and saves that.   usage: boot_dump stunrun.zip gsp|adsp out.bin    (the chip in question is still a stand-in, stubs.c)
#include "board.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern void (*board_boot)(int); uint32_t board_program(int which, uint32_t i); static int want; static const char *out;
void board_fatal(const char *f, ...) { va_list a; va_start(a, f); vfprintf(stderr, f, a); fprintf(stderr, "\n"); exit(3); }
static void save(void) {
	FILE *f = fopen(out, "wb"); if (!f) exit(4); int n = want ? 0x2000 : 0x40000, size = want ? 4 : 2;      // 8192 x 32 bits / 512 KB in 16-bit words, low byte first
	for (int i = 0; i < n; i++) { uint32_t v = board_program(want, i); for (int b = 0; b < size; b++) fputc(v >> 8 * b & 255, f); } fclose(f); exit(0); }
static void boot(int which) { if (!want && !which) save(); }          // the drawing chip is about to start: its program is complete
int main(int c, char **v) { char err[300]; if (c < 4) return 1; want = !strcmp(v[2], "adsp"); out = v[3]; board_boot = boot; if (board_init(v[1], "/dev/null", err, sizeof err)) { fprintf(stderr, "%s\n", err); return 2; }
	uint32_t last = 0; int same = 0;                                       // the 3D chip is started several times before its program is there: wait until it is, and stays as it is
	for (int i = 0; i < 1500; i++) { board_run_frame(); if (!want) continue; uint32_t h = 0; for (int k = 0; k < 0x2000; k++) h = h * 31 + board_program(1, k); same = h && h == last ? same + 1 : 0; last = h; if (same == 60) save(); }
	fprintf(stderr, "the game did not load the %s program\n", v[2]); return 5; }
