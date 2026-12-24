// Replays a recording of the arcade's main CPU against the translated C game logic: every RAM/hardware access must
// happen in the same order with the same address, size and value, and every interrupt at the same instruction with the same SR.
#include "m68.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include <time.h>
u8 m68_rom[0x100000]; static M68 cpu; static u32 *ev; static size_t nev, pos; static jmp_buf done;
static u32 ring[32]; static unsigned rp; static u32 curpc; static long irqs, steps; static u8 seen[0x60000]; static int quiet;
static void fail(const char *why, u32 a, u32 v, u32 m) {
	printf("MISMATCH %s at PC %06X: port %06X value %04X mask %04X; arcade kind %u addr %06X value %04X mask %04X (access %zu of %zu, %ld interrupts)\n  last PCs:",
		why, curpc, a, v, m, ev[2 * pos] >> 28, ev[2 * pos] & 0xffffff, ev[2 * pos + 1] & 0xffff, ev[2 * pos + 1] >> 16, pos, nev, irqs);
	for (int k = 14; k > 0; k--) printf(" %X", ring[(rp - k) & 31]);
	printf("\n  D"); for (int k = 0; k < 8; k++) printf(" %X", cpu.d[k]); printf("  A"); for (int k = 0; k < 8; k++) printf(" %X", cpu.a[k]);
	if (ev[2 * pos] >> 28 == 4) printf("\n  arcade took an interrupt at PC %X SR %X; port SR %X", (ev[2 * pos + 39] & 0xffff) << 16 | (ev[2 * pos + 41] & 0xffff), ev[2 * pos + 43] & 0xffff, getsr(&cpu));
	printf("\n"); longjmp(done, 2);
}
static u32 next(u32 kind, u32 a, u32 m, u32 v) {      // consume one recorded access
	if (pos >= nev) longjmp(done, 1);
	u32 k = ev[2 * pos], x = ev[2 * pos + 1];
	if (k != (kind << 28 | (a & ~1u)) || x >> 16 != m || (kind == 2 && ((x ^ v) & m))) fail(kind == 2 ? "write" : "read", a, v, m);
	pos++; return x & 0xffff;
}
#define RAMP(a) (&R->ram[(a) - 0xff8000])
u32 m68_r16(M68 *R, u32 a) { u32 v = next(1, a, 0xffff, 0); if (a >= 0xff8000) { u32 o = RAMP(a)[0] << 8 | RAMP(a)[1]; if (o != v) { pos--; fail("RAM content", a, o, 0xffff); } } return v; }
u32 m68_r8(M68 *R, u32 a) { u32 v = next(1, a, a & 1 ? 0xff : 0xff00, 0); v = a & 1 ? v & 0xff : v >> 8; if (a >= 0xff8000 && *RAMP(a) != v) { pos--; fail("RAM content", a, *RAMP(a), 0xff); } return v; }
void m68_w16(M68 *R, u32 a, u32 v) { next(2, a, 0xffff, v); if (a >= 0xff8000) RAMP(a)[0] = v >> 8, RAMP(a)[1] = v; }
void m68_w8(M68 *R, u32 a, u32 v) { next(2, a, a & 1 ? 0xff : 0xff00, a & 1 ? v : v << 8); if (a >= 0xff8000) *RAMP(a) = v; }
u32 m68_bad(M68 *R, u32 pc) { curpc = pc; fail("UNTRANSLATED CODE", pc, 0, 0); return 0; }
u32 m68_stop(M68 *R, u32 n) { fail("STOP", n, 0, 0); return n; }
int m68_irq_here(M68 *R, u32 p) {
	curpc = ring[rp++ & 31] = p; seen[p >> 1] = 1; steps++;
	if (pos >= nev) longjmp(done, 1);
	if (ev[2 * pos] >> 28 != 4) return 0;
	if (pos + 22 > nev) longjmp(done, 1);
	const u32 *f = ev + 2 * (pos + 18);       // stack frame writes: format, PC high, PC low, SR
	if (((f[3] & 0xffff) << 16 | (f[5] & 0xffff)) != p || (f[7] & 0xffff) != getsr(R)) return 0;
	for (int k = 0; k < 16; k++) if (ev[2 * (pos + k) + 1] != (k < 8 ? R->d[k] : R->a[k - 8])) return 0;
	pos += 16; return 1;
}
u32 m68_exc(M68 *R, int vec, u32 pc) {
	if (vec) fail("CPU exception", vec, 0, 0);
	u32 va = ev[2 * pos] & 0xffffff, sr = getsr(R), h = next(3, va, 0xffff, 0), t = h << 16 | next(3, va + 2, 0xffff, 0);
	vec = (va & 0x3ff) >> 2; if (vec < 25 || vec > 31) fail("not an autovector", va, 0, 0);
	R->srhi = 0x2000 | (vec - 24) << 8; push16(R, vec << 2); push32(R, pc); push16(R, sr); irqs++;
	R->rte = 0; while (t = m68_go(R, t), !R->rte) ;
	R->rte = 0; return t;
}
int main(int c, char **v) {
	FILE *f = fopen(v[1], "rb"); if (!f || fread(m68_rom, 1, sizeof m68_rom, f) < 0xc0000) return 2; fclose(f); int bad = 0; long ta = 0, ti = 0;
	for (int a = 2; a < c; a++) {
		f = fopen(v[a], "rb"); if (!f) return 2; fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f); u32 *b = malloc(n); if (fread(b, 1, n, f) != (size_t)n) return 2; fclose(f);
		memset(&cpu, 0, sizeof cpu); memcpy(cpu.d, b, 32); memcpy(cpu.a, b + 8, 32); setsr(&cpu, b[16]); cpu.vbr = b[18]; cpu.usp = b[19];
		memcpy(cpu.ram, b + 20, 0x8000); ev = b + 20 + 0x2000; nev = (n - 80 - 0x8000) / 8; pos = 0; irqs = steps = 0;
		struct timespec t0, t1; clock_gettime(CLOCK_MONOTONIC, &t0); int r = setjmp(done);
		if (!r) for (u32 p = b[17];;) p = m68_go(&cpu, p);
		clock_gettime(CLOCK_MONOTONIC, &t1); bad += r != 1; ta += pos; ti += irqs;
		printf("%-24s %s %zu/%zu accesses, %ld instructions, %ld interrupts, %.2f s\n", v[a], r == 1 ? "EXACT" : "FAILED", pos, nev, steps, irqs, (t1.tv_sec - t0.tv_sec) + (t1.tv_nsec - t0.tv_nsec) * 1e-9); free(b);
	}
	long k = 0; for (int i = 0; i < 0x60000; i++) k += seen[i];
	printf("TOTAL failed %d accesses %ld interrupts %ld distinct-instructions %ld\n", bad, ta, ti, k);
	f = getenv("SEEN") ? fopen(getenv("SEEN"), "wb") : 0; if (f) { fwrite(seen, 1, sizeof seen, f); fclose(f); }
	return bad;
}
