// Replays a recording of the arcade's drawing processor against the C port: every access in the same order with the same
// address and value, every interrupt at the same instruction with all registers equal, and identical video memory at the end.
#include "gsp.h"
#include <stdio.h>
#include <stdlib.h>
#include <setjmp.h>
#include <time.h>
u32 gsp_mem_r(Gsp *, u32); void gsp_mem_w(Gsp *, u32, u32); extern const u32 gsp_code_n, gsp_code[];
static Gsp G; static u32 *ev, *evend; static size_t pos; static jmp_buf done; static u32 ring[32], rp; static long steps, irqs; static u8 seen[0x2000];
static void fail(const char *w, u32 a, u32 v) {
	printf("MISMATCH %s: port addr %08X value %X; arcade kind %u addr %08X value %X (access %zu, %ld interrupts)\n last PCs:", w, a, v, ev[2 * pos] >> 28, ev[2 * pos] << 4, ev[2 * pos + 1], pos, irqs);
	for (int k = 14; k > 0; k--) printf(" %X", ring[(rp - k) & 31]);
	printf("\n ST %X A", getst(&G)); for (int k = 0; k < 16; k++) printf(" %X", G.r[k]); printf("  B"); for (int k = 0; k < 15; k++) printf(" %X", G.r[30 - k]); printf("\n"); longjmp(done, 2); }
static u32 kind(void) { while (ev[2 * pos] >> 28 == 5) { gsp_mem_w(&G, ev[2 * pos] << 4, ev[2 * pos + 1]); pos++; } u32 k = ev[2 * pos] >> 28; if (k == 15) longjmp(done, 1); return k; }
static u32 expect(u32 a) { u32 k = kind(); return ev[2 * pos] == (k << 28 | a >> 4) ? k : 0; }
u32 g_r16(Gsp *g, u32 a) {
	if ((a >= 0xfff40000u && a < 0xfff5a000u) || a < 0xc0000000u) { kind(); return gsp_mem_r(g, a); }
	if (expect(a) != 1) fail("read", a, 0);
	u32 v = ev[2 * pos + 1]; if (a < 0xf4000000u) { pos++; return v; }
	if (a >= 0xff800000u && gsp_mem_r(g, a) != v) fail("memory content", a, gsp_mem_r(g, a)); pos++; return v; }
void g_w16(Gsp *g, u32 a, u32 v) { if (expect(a) != 2 || ev[2 * pos + 1] != v) fail("write", a, v); pos++; if (a < 0xc0000200u && a >= 0xc0000000u) gsp_io_w(g, a >> 4 & 31, v, 0, 0xffff); else gsp_mem_w(g, a, v); }
void gsp_bad(Gsp *g, u32 pc, const char *w) { fail(w, pc, 0); }
int gsp_step(Gsp *g, u32 pc) {
	ring[rp++ & 31] = pc; steps++; seen[(pc >> 4) & 0x1fff] = 1; if (kind() != 4) return 0;
	const u32 *f = ev + 2 * (pos + 31); if (((f[1] & 0xffff) | f[3] << 16) != pc || ((f[5] & 0xffff) | f[7] << 16) != getst(g)) return 0;
	for (int k = 0; k < 31; k++) if (ev[2 * (pos + k) + 1] != g->r[k] - (k == 15 ? 64 : 0)) return 0;
	pos += 31; push(g, pc); push(g, getst(g)); setst(g, 0x10); g->pc = rl(g, ev[2 * pos] << 4) & ~15u; irqs++; return 1; }
int main(int c, char **v) {
	int bad = 0; long ta = 0, ti = 0;
	for (int a = 1; a < c; a++) {
		FILE *f = fopen(v[a], "rb"); if (!f) return 2; fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f); u8 *b = malloc(n); if (fread(b, 1, n, f) != (size_t)n) return 2; fclose(f);
		memset(&G, 0, sizeof G); u32 *r = (u32 *)b; memcpy(G.r, r, 31 * 4); setst(&G, r[31]); G.pc = r[32]; memcpy(G.io, r + 33, 64); memcpy(G.ctl_lo, r + 49, 32);
		if (r[57] != sizeof G.vram) return 2; memcpy(G.vram, r + 58, sizeof G.vram); ev = r + 58 + sizeof G.vram / 4; pos = 0; G.shift_en = 1; steps = irqs = 0; int code = 0;
		for (u32 i = 0; i < gsp_code_n; i++) if (gsp_code[2 * i] >= 0xfff40300u) code += gsp_mem_r(&G, gsp_code[2 * i]) != gsp_code[2 * i + 1];
		if (code) { printf("%s: drawing program differs in %d words\n", v[a], code); bad++; continue; }
		struct timespec t0, t1; clock_gettime(CLOCK_MONOTONIC, &t0); int q = setjmp(done); if (!q) for (;;) gsp_run(&G); clock_gettime(CLOCK_MONOTONIC, &t1);
		int vd = 0; if (q == 1) { u16 *w = (u16 *)(ev + 2 * pos + 2); for (int i = 0; i < 0x40000; i++) vd += w[i] != G.vram[i]; }
		int ok = q == 1 && !vd; bad += !ok; ta += pos; ti += irqs; printf("%-24s %s %zu accesses, %ld instructions, %ld interrupts, %d video words differ, %.2f s\n", v[a], ok ? "EXACT" : "FAILED", pos, steps, irqs, vd, (t1.tv_sec - t0.tv_sec) + (t1.tv_nsec - t0.tv_nsec) * 1e-9); free(b);
	}
	int k = 0; for (int i = 0; i < 0x2000; i++) k += seen[i];
	printf("TOTAL failed %d accesses %ld interrupts %ld distinct-instructions %d\n", bad, ta, ti, k); FILE *f = getenv("SEEN") ? fopen(getenv("SEEN"), "wb") : 0; if (f) { fwrite(seen, 1, sizeof seen, f); fclose(f); } return bad; }
