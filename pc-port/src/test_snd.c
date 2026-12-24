// Replays a recording of the arcade's sound processor against the translated program: every RAM write and chip access must happen in the same
// order, with the same value and at the same clock cycle, and interrupts at the same instruction.   usage: test_snd snd.bin file.snd...   env HINTS=file: write addresses that ran untranslated
#include "snd6502.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
static uint8_t rom[0x10000]; static uint32_t *ev; static size_t nev, pos; static jmp_buf done; static Snd S; static long irqs, tim, steps, late; static int64_t t0; static int fresh; static uint8_t seen[0x10000]; static uint16_t cur;
#define K(i) (ev[2 * (i)] >> 24)
#define AD(i) (ev[2 * (i)] >> 8 & 0xffff)
#define VA(i) (ev[2 * (i)] & 0xff)
#define TI(i) (ev[2 * (i) + 1])
static uint32_t base_ev; static int64_t base_cyc;
static void fail(const char *w, int a, int v) { printf("MISMATCH %s at %04X: port address %04X value %02X; arcade kind %u address %04X value %02X (event %zu of %zu, %ld interrupts) A %02X X %02X Y %02X S %02X\n", w, cur, a, v, K(pos), AD(pos), VA(pos), pos, nev, irqs, S.a, S.x, S.y, S.s); longjmp(done, 2); }
static void timing(void) {   // cyc counts down; the access is in the last cycle of the instruction
	int64_t c = -(int64_t)S.cyc; if (!t0) { t0 = 1; base_ev = TI(pos); base_cyc = c; return; }
	int64_t e = 512 * (c - base_cyc), d = (int32_t)(TI(pos) - base_ev - (uint32_t)e); tim++; base_ev = TI(pos); base_cyc = c;   // MAME runs this CPU at 1789772 instead of 1789772.5 Hz: a tiny drift
	if (llabs(d) > 2 + e / 1000000) if (late++ < 5) printf("  time differs by %.3f cycles at %04X (event %zu)\n", d / 512.0, cur, pos); }
static uint8_t next(int kind, uint16_t a, uint8_t v) { if (pos >= nev) longjmp(done, 1); if ((int)K(pos) != kind || AD(pos) != a || (kind == 2 && VA(pos) != v)) fail(kind == 1 ? "read" : "write", a, v); return VA(pos++); }
uint8_t snd_io_r(Snd *s, uint16_t a) { if (pos < nev) timing(); return next(1, a, 0); }
void snd_io_w(Snd *s, uint16_t a, uint8_t v) { if (pos < nev) timing(); next(2, a, v); if (a == 0x2a04) s->bank = v >> 6; }
void snd_ram_w(Snd *s, uint16_t a, uint8_t v)  {
	// a reset can cut an instruction in half, so the flags the program starts with are not known: take them from the first PHP
	if (fresh && cur == 0x4238) { fresh = 0; if (pos < nev && K(pos) == 2 && AD(pos) == a) { uint8_t p = VA(pos); if (!((p ^ v) & 0x3c)) { s->n = p >> 7; s->v = p >> 6 & 1; s->z = p >> 1 & 1; s->c = p & 1; v = p; } } }
	next(2, a, v); s->ram[a] = v; }
int snd_stop(Snd *s, uint16_t p) {
	cur = p; seen[p] = 1; steps++;
	for (;;) {
		if (pos + 8 >= nev) longjmp(done, 1);
		if (K(pos) == 3 && AD(pos) == 0xfffc) { t0 = 0; fresh = 1; snd_reset_cpu(s); s->s = 0; s->s -= 3; pos += 2; s->pc = VA(pos - 2) | VA(pos - 1) << 8; s->stop = 0; cur = s->pc; return 1; }
		// an interrupt: three stack writes, then A X Y, then the vector
		if (K(pos) == 2 && K(pos + 3) == 4 && AD(pos + 3) == 0 && VA(pos + 3) == s->a && VA(pos + 4) == s->x && VA(pos + 5) == s->y && (VA(pos) << 8 | VA(pos + 1)) == p) {
			uint8_t f = s->n << 7 | s->v << 6 | 0x20 | s->d << 3 | s->i << 2 | s->z << 1 | s->c; if (VA(pos + 2) != f) return 0;
			uint16_t v = AD(pos + 6); size_t q = pos + 6; 
			for (int k = 0; k < 3; k++) { if (AD(pos + k) != 0x100 + s->s) fail("stack", 0x100 + s->s, 0); s->ram[0x100 + s->s--] = VA(pos + k); }
			s->i = 1; s->cyc -= 7; pos = q + 2; s->pc = VA(q) | VA(q + 1) << 8; irqs++; (void)v; return 1; }
		return 0; } }
int main(int c, char **v) {
	FILE *f = fopen(v[1], "rb"); if (!f || fread(rom, 1, 65536, f) != 65536) return 2; fclose(f); int bad = 0; long ta = 0, ti = 0, tt = 0, tl = 0, un = 0;
	for (int a = 2; a < c; a++) {
		f = fopen(v[a], "rb"); if (!f) return 2; fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f); ev = malloc(n); if (fread(ev, 1, n, f) != (size_t)n) return 2; fclose(f); nev = n / 8; pos = 0;
		memset(&S, 0, sizeof S); S.rom = rom; irqs = tim = steps = late = 0; t0 = 0; S.pc = 0x4000; S.cyc = 0;
		int r = setjmp(done); if (!r) for (;;) snd_run(&S);
		bad += r != 1; ta += pos; ti += irqs; tt += tim; tl += late; un += S.interpreted;
		printf("%-28s %s %zu/%zu accesses, %ld interrupts, %ld instructions (%ld not pre-translated), %ld of %ld times differ\n", v[a], r == 1 ? "EXACT" : "FAILED", pos, nev, irqs, steps, S.interpreted, late, tim); free(ev); }
	int k = 0; for (int i = 0; i < 65536; i++) k += seen[i];
	printf("TOTAL failed %d accesses %ld interrupts %ld times %ld late %ld distinct-instructions %d untranslated %ld\n", bad, ta, ti, tt, tl, k, un);
	if (getenv("HINTS")) { f = fopen(getenv("HINTS"), "w"); for (int i = 0; i < 65536; i++) if (seen[i]) fprintf(f, "%x\n", i); fclose(f); }
	return bad || tl; }
