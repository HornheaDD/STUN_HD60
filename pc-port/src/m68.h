// Runtime for the translated game logic (originally 68010 code).
// Each routine is a C function f_XXXXXX(R, pc): runs from pc, returns the address to continue at (normally the caller's).
// Flag semantics cross-checked against MAME's 68010 core.
#pragma once
#include <stdint.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int8_t s8; typedef int16_t s16; typedef int32_t s32;
typedef struct M68 {
	u32 d[8], a[8];
	u32 x, n, z, v, c;                 // flags, each 0 or 1
	u32 srhi, vbr, usp;                // srhi = SR & 0xff00
	int rte;                           // set by RTE: the interrupt routine has finished
	s32 cyc;                           // cycle budget
	u32 bad_pc, ipc;
	int quick;                         // 1: the picture unpacker costs 1/8 of its time (0 in all exactness tests and at arcade speed)
	uint32_t credit;                   // address of the port's own title line (0 in all exactness tests)
	int free_play;                     // 1: the coin setting reads as Free Play (not on the arcade; 0 in all exactness tests)
	u8 ram[0x8000];                    // FF8000-FFFFFF, big-endian as on the board
} M68;
typedef u32 (*m68fn)(M68 *, u32);
extern u8 m68_rom[0x100000];
extern m68fn m68_lookup(u32 pc);       // generated: routine containing an address, or 0

u32 m68_bad(M68 *R, u32 pc);           // reached an address that was never translated
u32 m68_stop(M68 *R, u32 next);         // STOP: the game uses it only to wait for the watchdog reset
u32 m68_exc(M68 *R, int vec, u32 pc);  // take an exception/interrupt, run it to its RTE; returns where to continue
// data accesses (implemented by the host: the game or the test)
u32 m68_r8(M68 *, u32 a); u32 m68_r16(M68 *, u32 a);
void m68_w8(M68 *, u32 a, u32 v); void m68_w16(M68 *, u32 a, u32 v);
#ifdef M68_STEP                        // test build: interrupts may arrive before any instruction
int m68_irq_here(M68 *, u32 pc);
#define I(p, n) while (m68_irq_here(R, p)) { u32 q = m68_exc(R, 0, p); if (q != p) return q; }
#else                                  // game build: stop when the cycle budget is used up; the board resumes at the returned address
#define I(p, n) if (R->cyc <= 0) return p; R->cyc -= n; R->ipc = p;
#endif

static inline u32 r8(M68 *R, u32 a) { a &= 0xffffff; return a < 0x100000 ? m68_rom[a] : m68_r8(R, a); }
static inline u32 r16(M68 *R, u32 a) { a &= 0xffffff; return a < 0x100000 ? (u32)m68_rom[a] << 8 | m68_rom[a + 1] : m68_r16(R, a); }
static inline u32 r32(M68 *R, u32 a) { u32 h = r16(R, a); return h << 16 | r16(R, a + 2); }
static inline void w8(M68 *R, u32 a, u32 v) { m68_w8(R, a & 0xffffff, v & 0xff); }
static inline void w16(M68 *R, u32 a, u32 v) { m68_w16(R, a & 0xffffff, v & 0xffff); }
static inline void w32(M68 *R, u32 a, u32 v) { w16(R, a, v >> 16); w16(R, a + 2, v); }
static inline void w32r(M68 *R, u32 a, u32 v) { w16(R, a + 2, v); w16(R, a, v >> 16); }   // -(An) stores the low word first
static inline void push32(M68 *R, u32 v) { R->a[7] -= 4; w32(R, R->a[7], v); }
static inline void push16(M68 *R, u32 v) { R->a[7] -= 2; w16(R, R->a[7], v); }
static inline u32 pop32(M68 *R) { R->a[7] += 4; return r32(R, R->a[7] - 4); }
static inline u32 pop16(M68 *R) { R->a[7] += 2; return r16(R, R->a[7] - 2); }

#define SB(r, val) ((r) = ((r) & 0xffffff00u) | (u8)(val))
#define SW(r, val) ((r) = ((r) & 0xffff0000u) | (u16)(val))
#define XB(v) ((u32)(s32)(s8)(v))
#define XW(v) ((u32)(s32)(s16)(v))
static inline u32 msk(int s) { return s == 4 ? 0xffffffffu : s == 2 ? 0xffffu : 0xffu; }
static inline u32 msb(int s, u32 v) { return v >> (s * 8 - 1) & 1; }

static inline u32 getsr(M68 *R) { return R->srhi | R->x << 4 | R->n << 3 | R->z << 2 | R->v << 1 | R->c; }
static inline void setccr(M68 *R, u32 v) { R->x = v >> 4 & 1; R->n = v >> 3 & 1; R->z = v >> 2 & 1; R->v = v >> 1 & 1; R->c = v & 1; }
static inline void setsr(M68 *R, u32 v) { R->srhi = v & 0xa700; setccr(R, v); }     // the game never leaves supervisor mode

static inline u32 tst(M68 *R, int s, u32 v) { v &= msk(s); R->n = msb(s, v); R->z = v == 0; R->v = R->c = 0; return v; }
static inline u32 add(M68 *R, int s, u32 b, u32 a) {
	u32 r = (a + b) & msk(s); R->n = msb(s, r); R->z = r == 0; R->v = msb(s, (a ^ r) & (b ^ r)); R->x = R->c = msb(s, (a & b) | (~r & (a | b))); return r; }
static inline u32 cmp(M68 *R, int s, u32 b, u32 a) {
	u32 r = (a - b) & msk(s); R->n = msb(s, r); R->z = r == 0; R->v = msb(s, (a ^ b) & (a ^ r)); R->c = msb(s, (b & r) | (~a & (b | r))); return r; }
static inline u32 sub(M68 *R, int s, u32 b, u32 a) { u32 r = cmp(R, s, b, a); R->x = R->c; return r; }
static inline u32 addx(M68 *R, int s, u32 b, u32 a) {
	u32 z = R->z, r = (a + b + R->x) & msk(s); R->n = msb(s, r); R->z = z & (r == 0); R->v = msb(s, (a ^ r) & (b ^ r)); R->x = R->c = msb(s, (a & b) | (~r & (a | b))); return r; }
static inline u32 subx(M68 *R, int s, u32 b, u32 a) {
	u32 z = R->z, r = (a - b - R->x) & msk(s); R->n = msb(s, r); R->z = z & (r == 0); R->v = msb(s, (a ^ b) & (a ^ r)); R->x = R->c = msb(s, (b & r) | (~a & (b | r))); return r; }
static inline u32 abcd(M68 *R, u32 s, u32 d) {
	u32 r = (s & 15) + (d & 15) + R->x, corf = r > 9 ? 6 : 0, v; r += (s & 0xf0) + (d & 0xf0); v = ~r; r += corf;
	R->x = R->c = r > 0x9f; if (R->c) r -= 0xa0;
	v &= r; R->v = v >> 7 & 1; R->n = r >> 7 & 1; r &= 0xff; if (r) R->z = 0; return r; }
static inline u32 sbcd(M68 *R, u32 s, u32 d) {
	u32 r = (d & 15) - (s & 15) - R->x, corf = r > 0xf ? 6 : 0, v; r += (d & 0xf0) - (s & 0xf0); v = r;
	if (r > 0xff) { r += 0xa0; R->x = R->c = 1; } else if (r < corf) R->x = R->c = 1; else R->x = R->c = 0;
	r = (r - corf) & 0xff; v &= ~r; R->v = v >> 7 & 1; R->n = r >> 7 & 1; if (r) R->z = 0; return r; }
enum { ASR, LSR, ROXR, ROR, ASL, LSL, ROXL, ROL };
static inline u32 shf(M68 *R, int op, int s, u32 cnt, u32 v) {
	u32 m = msk(s); int hi = s * 8 - 1; v &= m; cnt &= 63; u32 c = 0, ov = 0, x = R->x;
	if (op == ROXL || op == ROXR) c = x;
	while (cnt--) switch (op) {
		case ASL: c = v >> hi; v = v << 1 & m; ov |= (v >> hi) ^ c; x = c; break;
		case LSL: c = v >> hi; v = v << 1 & m; x = c; break;
		case ASR: c = v & 1; v = v >> 1 | (v & 1u << hi); x = c; break;
		case LSR: c = v & 1; v >>= 1; x = c; break;
		case ROL: c = v >> hi; v = (v << 1 & m) | c; break;
		case ROR: c = v & 1; v = v >> 1 | c << hi; break;
		case ROXL: c = v >> hi; v = (v << 1 & m) | x; x = c; break;
		case ROXR: c = v & 1; v = v >> 1 | x << hi; x = c; break;
	}
	R->x = x; R->c = c; R->v = ov; R->n = v >> hi; R->z = v == 0; return v; }
static inline void divu(M68 *R, u32 *d, u32 s) {
	u32 q = *d / s, r = *d % s; R->c = 0; if (q >= 0x10000) { R->v = 1; return; }
	R->z = q == 0; R->n = q >> 15 & 1; R->v = 0; *d = q | r << 16; }
static inline void divs(M68 *R, u32 *d, s32 s) {
	R->c = 0; if (*d == 0x80000000u && s == -1) { R->z = 1; R->n = R->v = 0; *d = 0; return; }
	s32 q = (s32)*d / s, r = (s32)*d % s; if (q != (s16)q) { R->v = 1; return; }
	R->z = q == 0; R->n = q < 0; R->v = 0; *d = (u16)q | (u32)r << 16; }

// call a routine; if control does not come back to the return address (restart, unwinding), pass it on to our caller
#define CALL(fn, target, ret) { push32(R, ret); u32 q = fn(R, target); if (q != (ret)) return q; }
static inline u32 m68_go(M68 *R, u32 pc) { m68fn f = m68_lookup(pc & 0xffffff); return f ? f(R, pc & 0xffffff) : m68_bad(R, pc); }
