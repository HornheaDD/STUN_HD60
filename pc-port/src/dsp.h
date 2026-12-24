// Runtime for the translated 3D maths program (originally ADSP-2100 code).
// Arithmetic semantics follow MAME's ADSP-21xx core (BSD-3-Clause, copyright Aaron Giles).
#pragma once
#include <stdint.h>
#include <string.h>

typedef struct Dsp Dsp;
struct Dsp {
	uint16_t ax0, ax1, ay0, ay1, ar, af, mx0, mx1, my0, my1, mf, si, zero;
	int16_t se, sb;
	union { uint64_t v; struct { uint16_t mr0, mr1, mr2, mr3; }; } mr;   // little-endian hosts only
	union { uint32_t v; struct { uint16_t sr0, sr1; }; } sr;
	uint32_t i[8], l[8], base[8];
	int32_t m[8];
	uint8_t astat, px;
	uint32_t cntr, cstk[8];
	int csp;
	uint16_t dm[0x2000];              // data memory (inputs, work area, transformed points)
	uint32_t pm[0x2000];              // program memory; only the tables at 0x1000+ are used here
	// model/track ROM port
	const uint16_t *sim; uint32_t sim_len, sim_base, sim_addr;
	// output polygon list
	uint16_t out[0x2000]; uint32_t out_addr;
	// host hooks
	void (*on_more)(Dsp *);           // object table used up: refill it and clear dm[0x1fe3]
	void (*on_reg)(Dsp *, int reg, uint16_t val);  // optional trace of port writes
	uint32_t cyc;                     // instructions executed (8 per microsecond on the real chip)
	void *user;
	int shift;                        // 0 = the arcade's view; n = everything n pixels further right (interp.cpp: side strips of the wide picture)
};
static inline uint16_t dsp_sh(Dsp *d, uint16_t x, uint32_t za) { if (!d->shift) return x; int v = (int16_t)x + (((int16_t)d->dm[za & 0x1fff] * d->shift + 256) >> 9); return (uint16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }

void dsp_run_job(Dsp *d);             // one complete frame of 3D work (generated code: gen/dsp_gen.c)
void dsp_bad(Dsp *d, int pc);

enum { FZ = 1, FN = 2, FV = 4, FC = 8, FS = 16, FQ = 32, FMV = 64, FSS = 128 };

static inline uint16_t dm_r(Dsp *d, uint32_t a) {
	if (a < 0x2000) return d->dm[a];
	if (a < 0x3000 && !(a & 7)) {
		uint32_t p = d->sim_base + d->sim_addr;
		if (p < d->sim_len) { d->sim_addr = (d->sim_addr + 1) & 0xffff; return d->sim[p]; }
		return 0xff;
	}
	return a < 0x3000 ? 0 : 0xffff;
}
static inline void dm_w(Dsp *d, uint32_t a, uint32_t v) {
	if (a < 0x2000) { d->dm[a] = v; return; }
	if (a >= 0x3000) return;
	if (d->on_reg) d->on_reg(d, a & 7, v);
	switch (a & 7) {
	case 1: d->sim_addr = v & 0xffff; break;
	case 2: d->out[d->out_addr++ & 0x1fff] = v; break;
	case 3: d->out_addr = v & 0xffff; break;
	case 7: d->sim_base = 0x10000 * (v & 0xffff); break;
	}
}
static inline uint32_t dag_mask(uint32_t l) {
	if (l <= 1) return 0x3fff;
	if (l > 0x2000) return 0;
	uint32_t p = 1; while (p < l) p <<= 1;
	return 0x3fff & ~(p - 1);
}
static inline void set_i(Dsp *d, int n, uint32_t v) { d->i[n] = v & 0x3fff; d->base[n] = d->i[n] & dag_mask(d->l[n]); }
static inline void set_l(Dsp *d, int n, uint32_t v) { d->l[n] = v & 0x3fff; d->base[n] = d->i[n] & dag_mask(d->l[n]); }
static inline void set_m(Dsp *d, int n, uint32_t v) { d->m[n] = (int32_t)(v << 18) >> 18; }
static inline uint32_t dag(Dsp *d, int n, int m) {   // post-modify addressing with circular buffers
	uint32_t old = d->i[n], i = (old + d->m[m]) & 0x3fff;
	if (i < d->base[n]) i += d->l[n]; else if (i >= d->base[n] + d->l[n]) i -= d->l[n];
	d->i[n] = i; return old;
}
static inline uint16_t pm_r(Dsp *d, uint32_t a) { uint32_t v = d->pm[a & 0x1fff]; d->px = v; return v >> 8; }
static inline void pm_w(Dsp *d, uint32_t a, uint16_t v) { d->pm[a & 0x1fff] = ((uint32_t)v << 8) | d->px; }
static inline void set_cntr(Dsp *d, uint32_t v) { if (d->csp < 4) d->cstk[d->csp++] = d->cntr; d->cntr = v & 0x3fff; }
static inline void pop_cntr(Dsp *d) { if (d->csp > 0) d->csp--; d->cntr = d->cstk[d->csp]; }
static inline int loop_ce(Dsp *d) { if ((int32_t)--d->cntr > 0) return 1; pop_cntr(d); return 0; }
static inline void set_mr1(Dsp *d, uint16_t v) { d->mr.mr1 = v; d->mr.mr2 = (int16_t)v >> 15; }

static inline int cond(Dsp *d, int c) {
	int a = d->astat, z = a & FZ, lt = ((a >> 1) ^ (a >> 2)) & 1;
	switch (c) {
	case 0: return z; case 1: return !z; case 2: return !(lt | z); case 3: return lt | z;
	case 4: return lt; case 5: return !lt; case 6: return !!(a & FV); case 7: return !(a & FV);
	case 8: return !!(a & FC); case 9: return !(a & FC); case 10: return !!(a & FS); case 11: return !(a & FS);
	case 12: return !!(a & FMV); case 13: return !(a & FMV); case 14: return loop_ce(d); default: return 1;
	}
}

static inline uint16_t alu(Dsp *d, int op, uint32_t x, uint32_t y) {
	uint32_t r = 0, c = (d->astat >> 3) & 1, f = 0; int k = 0; uint32_t s = x, t = y;
	switch (op) {
	case 0: r = y; break;
	case 1: r = y + 1; f = y == 0x7fff ? FV : y == 0xffff ? FC : 0; break;
	case 2: t = y + c; r = x + t; k = 1; break;
	case 3: r = x + y; k = 1; break;
	case 4: r = y ^ 0xffff; break;
	case 5: r = -y; f = (y == 0x8000 ? FV : 0) | (y == 0 ? FC : 0); break;
	case 6: r = x - y + c - 1; k = 2; break;
	case 7: r = x - y; k = 2; break;
	case 8: r = y - 1; f = y == 0x8000 ? FV : y == 0 ? FC : 0; break;
	case 9: r = y - x; k = 2; break;
	case 10: r = y - x + c - 1; k = 2; break;
	case 11: r = x ^ 0xffff; break;
	case 12: r = x & y; break;
	case 13: r = x | y; break;
	case 14: r = x ^ y; break;
	case 15: r = (x & 0x8000) ? -x : x;
		d->astat = (d->astat & ~(FC | FV | FN | FZ | FS)) | (x == 0 ? FZ : 0) | (x == 0x8000 ? FN | FV : 0) | (x & 0x8000 ? FS : 0);
		return r;
	}
	f |= ((r >> 14) & FN) | ((r & 0xffff) == 0);
	if (k) f |= (((s ^ t ^ r ^ (r >> 1)) >> 13) & FV) | (((k == 1 ? r : ~r) >> 13) & FC);
	d->astat = (d->astat & ~(FC | FV | FN | FZ)) | f;
	return r;
}
static inline int64_t mac(Dsp *d, int op, uint16_t x, uint16_t y) {
	int sx = op < 4 || !(op & 2), sy = op < 4 || !(op & 1);
	uint32_t a = sx ? (uint32_t)(int16_t)x : x, b = sy ? (uint32_t)(int16_t)y : y;
	int32_t t = (int32_t)((a * b) << 1); int64_t r;
	if (op < 4) {
		r = op == 1 ? t : op == 2 ? (int64_t)(d->mr.v + (uint64_t)(int64_t)t) : (int64_t)(d->mr.v - (uint64_t)(int64_t)t);
		r += 0x8000; if ((t & 0xffff) == 0x8000) r &= ~(int64_t)0x10000;
	} else r = op < 8 ? t : op < 12 ? (int64_t)(d->mr.v + (uint64_t)(int64_t)t) : (int64_t)(d->mr.v - (uint64_t)(int64_t)t);
	return r;
}
static inline void mac_mr(Dsp *d, int op, uint16_t x, uint16_t y) {
	int64_t r = mac(d, op, x, y); int t = (r >> 31) & 0x1ff;
	d->astat = (d->astat & ~FMV) | (t != 0 && t != 0x1ff ? FMV : 0); d->mr.v = r;
}
static inline void mac_mf(Dsp *d, int op, uint16_t x, uint16_t y) { d->mf = (uint32_t)mac(d, op, x, y) >> 16; }

static inline void shift(Dsp *d, int op, uint16_t x, int sc) {
	uint32_t r = 0; int32_t v; int n;
	switch (op) {
	case 0: case 1: case 2: case 3: {
		uint32_t u = op < 2 ? (uint32_t)x << 16 : x;
		r = sc > 0 ? (sc < 32 ? u << sc : 0) : (sc > -32 ? u >> -sc : 0); break; }
	case 4: case 5: case 6: case 7:
		v = op < 6 ? (int32_t)((uint32_t)x << 16) : (int16_t)x;
		r = sc > 0 ? (sc < 32 ? (uint32_t)v << sc : 0) : (uint32_t)(sc > -32 ? v >> -sc : v >> 31); break;
	case 12:
		v = (int16_t)x; d->astat = (d->astat & ~FSS) | (v < 0 ? FSS : 0);
		v = v < 0 ? ~v : v; n = (v ? __builtin_clz(v) : 32) - 17; d->se = -n; return;
	case 15:
		v = (int16_t)x; v = v < 0 ? ~v : v; n = (v ? __builtin_clz(v) : 32) - 17;
		if ((uint32_t)n < (uint32_t)-d->sb) d->sb = -n;
		return;
	default: dsp_bad(d, 0x10000 | op); return;
	}
	if (op & 1) d->sr.v |= r; else d->sr.v = r;
}
static inline void divs(Dsp *d, uint16_t x, uint16_t y) {
	uint32_t t = x ^ y;
	d->astat = (d->astat & ~FQ) | ((t >> 10) & FQ); d->af = (y << 1) | (d->ay0 >> 15); d->ay0 = (d->ay0 << 1) | (t >> 15);
}
static inline void divq(Dsp *d, uint16_t x) {
	uint32_t r = (d->astat & FQ) ? d->af + x : d->af - x, t = r ^ x;
	d->astat = (d->astat & ~FQ) | ((t >> 10) & FQ); d->af = (r << 1) | (d->ay0 >> 15); d->ay0 = (d->ay0 << 1) | ((~t >> 15) & 1);
}
