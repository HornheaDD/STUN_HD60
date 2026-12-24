// Runtime for the translated sound program (6502). The generated code is src/gen/snd_gen.c.
#pragma once
#include <stdint.h>
typedef struct Snd {
	uint8_t a, x, y, s, c, z, n, v, i, d;      // z, n: flag = 1/0
	uint16_t pc; int32_t cyc;                  // cycles left to run
	uint8_t ram[0x2000]; const uint8_t *rom; int bank;   // 64 KB program ROM, page shown at 3000-3FFF
	uint8_t irq, nmi, stop;                    // interrupt lines (nmi: edge seen, not taken yet)
	unsigned long interpreted;                 // instructions that were not translated ahead of time
} Snd;
#ifdef __cplusplus
extern "C" {
#endif
uint8_t snd_io_r(Snd *, uint16_t a); void snd_io_w(Snd *, uint16_t a, uint8_t v);   // 2000-2FFF: supplied by the board (or the test)
void snd_ram_w(Snd *, uint16_t a, uint8_t v);
int snd_stop(Snd *, uint16_t pc);              // called before every instruction in the test build
void snd_run(Snd *);                           // run until cyc is used up
void snd_reset_cpu(Snd *); void snd_interrupt(Snd *, uint16_t vector);
#ifdef __cplusplus
}
#endif
#ifdef SND_IMPL
typedef uint8_t u8; typedef uint16_t u16;
#ifdef SND_TEST
#define STOP(p) (s->pc = (p), snd_stop(s, p))   // the test may continue somewhere else
#define SETPC(p)
#define RAMW(a, v) snd_ram_w(s, a, v)
#else
#define SETPC(p) s->pc = (p)
#define STOP(p) (s->cyc <= 0 || s->nmi || (s->irq && !s->i))
#define RAMW(a, v) (s->ram[a] = (v))
#endif
static inline u8 R(Snd *s, u16 a) { return a < 0x2000 ? s->ram[a] : a >= 0x4000 ? s->rom[a] : a >= 0x3000 ? s->rom[(a & 0xfff) | s->bank << 12] : snd_io_r(s, a); }
static inline void Wr(Snd *s, u16 a, u8 v) { if (a < 0x2000) RAMW(a, v); else if (a < 0x3000) snd_io_w(s, a, v); }
#define W(a, v) Wr(s, a, v)
static inline u8 nz(Snd *s, u8 v) { s->z = !v; s->n = v >> 7; return v; }
static inline u16 R16(Snd *s, u16 a) { return R(s, a) | R(s, a + 1) << 8; }
static inline u16 zp16(Snd *s, u8 a) { return s->ram[a] | s->ram[(u8)(a + 1)] << 8; }
static inline void push(Snd *s, u8 v) { RAMW(0x100 + s->s, v); s->s--; }
static inline u8 pop(Snd *s) { return s->ram[0x100 + ++s->s]; }
static inline u8 getp(Snd *s) { return s->n << 7 | s->v << 6 | 0x20 | s->d << 3 | s->i << 2 | s->z << 1 | s->c; }
static inline void setp(Snd *s, u8 p) { s->n = p >> 7; s->v = p >> 6 & 1; s->d = p >> 3 & 1; s->i = p >> 2 & 1; s->z = p >> 1 & 1; s->c = p & 1; }
static inline u16 px(Snd *s, u16 b, u8 i) { u16 a = b + i; if ((a ^ b) & 0xff00) s->cyc--; return a; }     // reads that cross a page take one cycle more
static inline void adc(Snd *s, u8 m) {
	unsigned t = s->a + m + s->c;
	if (s->d) { int l = (s->a & 15) + (m & 15) + s->c, h = (s->a >> 4) + (m >> 4); s->z = !(u8)t; if (l > 9) l += 6, h++; s->n = h >> 3 & 1; s->v = (~(s->a ^ m) & (s->a ^ (h << 4))) >> 7 & 1; if (h > 9) h += 6; s->c = h > 15; s->a = h << 4 | (l & 15); return; }
	s->v = (~(s->a ^ m) & (s->a ^ t)) >> 7 & 1; s->c = t >> 8; s->a = nz(s, t); }
static inline void sbc(Snd *s, u8 m) {
	if (!s->d) { adc(s, ~m); return; }
	int c = !s->c, t = s->a - m - c, l = (s->a & 15) - (m & 15) - c, h = (s->a >> 4) - (m >> 4); if (l < 0) l -= 6, h--; if (h < 0) h -= 6;
	s->v = ((s->a ^ m) & (s->a ^ t)) >> 7 & 1; s->c = t >= 0; nz(s, t); s->a = (h & 15) << 4 | (l & 15); }
static inline void cmp(Snd *s, u8 r, u8 m) { s->c = r >= m; nz(s, r - m); }
static inline u8 asl(Snd *s, u8 v) { s->c = v >> 7; return nz(s, v << 1); }
static inline u8 lsr(Snd *s, u8 v) { s->c = v & 1; return nz(s, v >> 1); }
static inline u8 rol(Snd *s, u8 v) { u8 r = v << 1 | s->c; s->c = v >> 7; return nz(s, r); }
static inline u8 ror(Snd *s, u8 v) { u8 r = v >> 1 | s->c << 7; s->c = v & 1; return nz(s, r); }
#endif
