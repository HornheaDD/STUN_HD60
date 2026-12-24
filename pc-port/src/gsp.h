// Runtime for the translated drawing program (originally TMS34010 code). Semantics follow MAME's TMS340x0 core
// (BSD-3-Clause, copyright Alex Pasadyn, Zsolt Vasvari, Aaron Giles).
#pragma once
#include <stdint.h>
#include <string.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64; typedef uint64_t u64;
enum { IO_DPYCTL = 8, IO_DPYSTRT, IO_DPYINT, IO_CONTROL, IO_HSTDATA, IO_HSTADRL, IO_HSTADRH, IO_HSTCTLL, IO_HSTCTLH, IO_INTENB, IO_INTPEND, IO_CONVSP, IO_CONVDP, IO_PSIZE, IO_PMASK, IO_DPYTAP = 27, IO_HCOUNT, IO_VCOUNT, IO_DPYADR, IO_REFCNT };
typedef struct Gsp {
	u32 r[31];                          // A0-A14 = 0-14, SP = 15, B14-B0 = 16-30
	u32 n, c, z, v, p, ie, f[2];        // flags; f = field size (5 bits) | sign extend (bit 5)
	u32 pc, bad; s32 cyc;
	u16 io[32], ctl_lo[16], ctl_hi[16]; int shift_en, palbank, finescroll; u32 sr_src;
	u16 pal_lo[2048], pal_hi[2048];
	u16 vram[0x40000];                  // FF800000/FFC00000 up (addresses count bits)
	s32 gfx; int in_shift;
	void (*on_int)(struct Gsp *, int);  // output interrupt line to the main CPU
	void *rec; int taken;               // display list recorder (hd.cpp); a new list has been taken from its mailbox
} Gsp;
#define A(n) g->r[n]
#define B(n) g->r[30 - (n)]
#define SP g->r[15]
void gsp_run(Gsp *g);                   // run until g->cyc <= 0
void gsp_bad(Gsp *g, u32 pc, const char *why);
u32 g_r16(Gsp *, u32 a); void g_w16(Gsp *, u32 a, u32 v);     // bus (host side: gsp.c, or the replay test)
int gsp_irq(Gsp *g);                    // take a pending interrupt; 1 = pc changed
void gsp_io_w(Gsp *g, int reg, u32 v, int host, u32 mask);
// graphics instructions (gsp.c); return 1 when finished
void g_fill(Gsp *, int xy); void g_pixblt(Gsp *, int sxy, int dxy); void g_pixblt_b(Gsp *, int dxy);
void g_wpix(Gsp *, u32 a, u32 v); u32 g_rpix(Gsp *, u32 a);
#ifdef GSP_STEP
int gsp_step(Gsp *g, u32 pc);
#define STEP(p) if (gsp_step(g, p)) { pc = g->pc; goto again; }
#define PAUSE(p) STEP(p)
#else
#define STEP(p) if (g->cyc <= 0) { g->pc = p; return; }
#define PAUSE(p) if (g->gfx > g->cyc) { if (g->cyc > 0) g->gfx -= g->cyc; g->cyc = 0; g->pc = p; return; }   // a long blit: interrupts are taken in between
#endif
#define CY(k) (g->cyc -= (k))
static inline u32 getst(Gsp *g) { return g->n << 31 | g->c << 30 | g->z << 29 | g->v << 28 | g->p << 25 | g->ie << 21 | g->f[1] << 6 | g->f[0]; }
static inline void setst(Gsp *g, u32 s) { g->n = s >> 31; g->c = s >> 30 & 1; g->z = s >> 29 & 1; g->v = s >> 28 & 1; g->p = s >> 25 & 1; g->ie = s >> 21 & 1; g->f[1] = s >> 6 & 63; g->f[0] = s & 63; }
static inline u32 r32g(Gsp *g, u32 a) { u32 l = g_r16(g, a); return l | g_r16(g, a + 16) << 16; }
static inline void w32g(Gsp *g, u32 a, u32 v) { g_w16(g, a, v & 0xffff); g_w16(g, a + 16, v >> 16); }
static inline u32 rl(Gsp *g, u32 a) { u32 s = a & 15; if (!s) return r32g(g, a); a &= ~15u; u32 l = r32g(g, a); return l >> s | r32g(g, a + 32) << (32 - s); }
static inline void wl(Gsp *g, u32 a, u32 v) {
	u32 s = a & 15; if (!s) { w32g(g, a, v); return; } a &= ~15u;
	u32 o = r32g(g, a) & (0xffffffffu >> (32 - s)), h = r32g(g, a + 32) & (0xffffffffu << s); w32g(g, a, v << s | o); w32g(g, a + 32, v >> (32 - s) | h); }
static inline void wbits(Gsp *g, int n, u32 a, u32 v) {
	if (n == 0) { wl(g, a, v); return; }
	u32 s = a & 15, m = (1u << n) - 1; a &= ~15u; if (n == 16 && !s) { g_w16(g, a, v & 0xffff); return; } if (n > 16) { gsp_bad(g, a, "wide field write"); return; } v &= m;
	if (s + n > 16) { u32 o = r32g(g, a) & ~(m << s); w32g(g, a, v << s | o); } else { u32 o = g_r16(g, a) & ~(m << s); g_w16(g, a, (v << s | o) & 0xffff); } }
static inline u32 rbits(Gsp *g, int n, u32 a) {
	if (n == 0) return rl(g, a);
	u32 s = a & 15, m = (1u << n) - 1; a &= ~15u; if (n > 16) { u32 x = r32g(g, a) >> s; if (s + n > 32) x |= g_r16(g, a + 32) << (32 - s); return x & m; }
	return (s + n > 16 ? r32g(g, a) >> s : g_r16(g, a) >> s) & m; }
static inline u32 finc(Gsp *g, int f) { int n = g->f[f] & 31; return n ? n : 32; }
static inline void wf(Gsp *g, int f, u32 a, u32 v) { wbits(g, g->f[f] & 31, a, v); }
static inline u32 rf(Gsp *g, int f, u32 a) { int n = g->f[f] & 31; u32 x = rbits(g, n, a); if (n && g->f[f] & 32) x = (u32)((s32)(x << (32 - n)) >> (32 - n)); return x; }
static inline void push(Gsp *g, u32 v) { SP -= 32; wl(g, SP, v); }
static inline u32 pop(Gsp *g) { u32 v = rl(g, SP); SP += 32; return v; }
static inline u32 nz(Gsp *g, u32 v) { g->n = v >> 31; g->z = v == 0; return v; }
static inline u32 nz0(Gsp *g, u32 v) { g->v = 0; return nz(g, v); }                  // MOVE family: V cleared
static inline u32 zz(Gsp *g, u32 v) { g->z = v == 0; return v; }
static inline u32 addg(Gsp *g, u32 a, u32 b, u32 c) { u32 r = a + b + c; nz(g, r); g->v = (~(a ^ b) & (a ^ r)) >> 31; g->c = ~a < b; return r; }
static inline u32 subg(Gsp *g, u32 a, u32 b, u32 c) { u32 r = a - b - c; nz(g, r); g->v = ((a ^ b) & (a ^ r)) >> 31; g->c = b > a; return r; }
static inline u32 sllg(Gsp *g, u32 v, int k) { g->c = k ? v >> (32 - k) & 1 : 0; return zz(g, v << k); }
static inline u32 srlg(Gsp *g, u32 v, int k) { g->c = k ? v >> (k - 1) & 1 : 0; return zz(g, v >> k); }
static inline u32 srag(Gsp *g, u32 v, int k) { g->c = k ? v >> (k - 1) & 1 : 0; return nz(g, (u32)((s32)v >> k)); }
static inline u32 rlg(Gsp *g, u32 v, int k) { g->c = k ? v >> (32 - k) & 1 : 0; return zz(g, k ? v << k | v >> (32 - k) : v); }
#define X(r) ((s16)(r))
#define Y(r) ((s16)((r) >> 16))
#define XY(x, y) ((u32)(u16)(x) | (u32)(u16)(y) << 16)
static inline u32 addxy(Gsp *g, u32 a, u32 b) { u32 x = (u16)(a + b), y = (u16)((a >> 16) + (b >> 16)); g->n = x == 0; g->z = y == 0; g->v = x >> 15; g->c = y >> 15; return x | y << 16; }
static inline u32 subxy(Gsp *g, u32 s, u32 d) { g->n = X(s) == X(d); g->z = Y(s) == Y(d); g->v = X(s) > X(d); g->c = Y(s) > Y(d); return XY(X(d) - X(s), Y(d) - Y(s)); }
static inline void cmpxy(Gsp *g, u32 s, u32 d) { u32 x = (u16)(d - s), y = (u16)((d >> 16) - (s >> 16)); g->n = x == 0; g->z = y == 0; g->v = x >> 15; g->c = y >> 15; }
static inline int pshift(Gsp *g) { switch (g->io[IO_PSIZE]) { case 2: return 1; case 4: return 2; case 8: return 3; case 16: return 4; } return 0; }
static inline u32 xytol(Gsp *g, u32 v, int conv) { return (u32)Y(v) * (1u << (~g->io[conv] & 31)) + ((u32)X(v) << pshift(g)) + B(4); }
static inline int winchk(Gsp *g) { return g->io[IO_CONTROL] >> 6 & 3; }
static inline int inwin(Gsp *g, u32 p) { return X(p) >= X(B(5)) && X(p) <= X(B(6)) && Y(p) >= Y(B(5)) && Y(p) <= Y(B(6)); }
static inline int winpix(Gsp *g, u32 p) { if (!winchk(g)) return 1; g->v = 0; if (!inwin(g, p)) { g->v = 1; return 0; } return winchk(g) != 1; }
static inline void divsg(Gsp *g, u32 s, u32 *hi, u32 *lo, int wide) {
	g->n = g->z = g->v = 0; if (!s) { g->v = 1; return; }
	if (!wide) { *hi = nz(g, *hi == 0x80000000u && s == 0xffffffffu ? *hi : (u32)((s32)*hi / (s32)s)); return; }
	s64 d = (s64)((u64)*hi << 32 | *lo), q = d / (s32)s; u32 r = (u32)(d % (s32)s); if ((s32)q != q) { g->v = 1; return; } *hi = nz(g, (u32)q); *lo = r; }
static inline void divug(Gsp *g, u32 s, u32 *hi, u32 *lo, int wide) {
	g->z = g->v = 0; if (!s) { g->v = 1; return; }
	if (!wide) { *hi = zz(g, *hi / s); return; }
	u64 d = (u64)*hi << 32 | *lo, q = d / s; u32 r = (u32)(d % s); if (q >> 32) { g->v = 1; return; } *hi = zz(g, (u32)q); *lo = r; }
