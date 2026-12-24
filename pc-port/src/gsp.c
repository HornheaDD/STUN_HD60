// Graphics instructions, I/O registers and memory map of the drawing processor (see gsp.h for credits).
#include "gsp.h"
static const u8 optime[32] = { 2,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,5,5,6,5,5,2,2,2,2,2,2,2,2,2,2 };
static u32 pixop(int op, u32 d, u32 m, u32 s) {
	switch (op) {
	case 1: return s & d; case 2: return s & ~d; case 3: return 0; case 4: return (s | ~d) & m; case 5: return ~(s ^ d) & m; case 6: return ~d & m;
	case 7: return ~(s | d) & m; case 8: return (s | d) & m; case 9: return d & m; case 10: return (s ^ d) & m; case 11: case 13: return ~s & d & m; case 12: return m;
	case 14: return ~(s & d) & m; case 15: return s ^ m; case 16: return (s + d) & m; case 17: { u32 t = s + (d & m); return t > m ? m : t; }
	case 18: return (d - s) & m; case 19: { s32 t = (s32)(s - (d & m)); return t < 0 ? 0 : (u32)t; } case 20: d &= m; return s > d ? s : d; case 21: d &= m; return s < d ? s : d;
	} return s; }
static u32 sr_base(u32 a, u32 *len) {
	if (a >= 0x02000000 && a < 0x02100000) { *len = 2048; return ((a - 0x02000000) >> 2 & 0x3ffff) & ~1023u; }
	*len = 512; return a >= 0xff800000u ? ((a - 0xff800000u) >> 4 & 0x3ffff) & ~255u : 0xffffffffu; }
static void sr_load(Gsp *g, u32 a) { u32 l, b = sr_base(a, &l); if (b != 0xffffffffu) g->sr_src = b; }
static void sr_store(Gsp *g, u32 a) {
	u32 l, b = sr_base(a, &l); if (!g->shift_en || b == 0xffffffffu) return;
	u32 n = l; if (b * 2 + n > sizeof g->vram) n = sizeof g->vram - b * 2; if (g->sr_src * 2 + n > sizeof g->vram) n = sizeof g->vram - g->sr_src * 2;
	memmove(&g->vram[b], &g->vram[g->sr_src], n); }
static u32 rd(Gsp *g, u32 a) { if (g->in_shift) { sr_load(g, a); return 0; } return g_r16(g, a); }
static u32 rdf(Gsp *g, u32 a) { return g->in_shift ? 0 : g_r16(g, a); }
static void wr(Gsp *g, u32 a, u32 v) { if (g->in_shift) sr_store(g, a); else g_w16(g, a, v & 0xffff); }
u32 g_rpix(Gsp *g, u32 a) {
	if (g->io[IO_DPYCTL] & 0x800) { sr_load(g, a); return 0; }
	int b = 1 << pshift(g); if (b == 16) return g_r16(g, a & ~15u); return g_r16(g, a & ~15u) >> (a & (16 - b)) & ((1u << b) - 1); }
void g_wpix(Gsp *g, u32 a, u32 v) {
	if (g->io[IO_DPYCTL] & 0x800) { sr_store(g, a); return; }
	int b = 1 << pshift(g), op = g->io[IO_CONTROL] >> 10 & 31, tr = g->io[IO_CONTROL] & 0x20; if (op) { gsp_bad(g, a, "raster op on single pixel"); return; }
	if (b == 16) { if (!tr || v) g_w16(g, a & ~15u, v & 0xffff); return; }
	u32 m = (1u << b) - 1, s = a & (16 - b); a &= ~15u; v &= m; if (tr && !v) return;
	u32 p = g_r16(g, a); g_w16(g, a, ((p & ~(m << s)) | v << s) & 0xffff); }
static int window(Gsp *g, int bpp, u32 *sa, int *px, int *py, int *dx, int *dy) {
	int w = winchk(g), cy = 3; if (!w) return 0;
	int sx = *px, sy = *py, ex = sx + *dx - 1, ey = sy + *dy - 1, d; g->v = w == 1;
	if ((d = X(B(5)) - sx) > 0) { if (sa) *sa += d * bpp; sx += d; g->v = 1; }
	if ((d = ex - X(B(6))) > 0) { ex -= d; g->v = 1; }
	if ((d = Y(B(5)) - sy) > 0) { if (sa) *sa += d * (1u << (~g->io[IO_CONVSP] & 31)); sy += d; g->v = 1; }
	if ((d = ey - Y(B(6))) > 0) { ey -= d; g->v = 1; }
	if (*dx != ex - sx + 1 || *dy != ey - sy + 1) cy += *px != sx || *py != sy ? 11 : 3; else if (*px != sx || *py != sy) cy += 7;
	*px = sx; *py = sy; *dx = ex - sx + 1; *dy = ey - sy + 1; return cy; }
#define SETUP int bpp = 1 << pshift(g), op = g->io[IO_CONTROL] >> 10 & 31, tr = g->io[IO_CONTROL] >> 5 & 1, need = op || tr, ppw = 16 / bpp; u32 pm = bpp == 16 ? 0xffff : (1u << bpp) - 1; \
	int dx = X(B(7)), dy = Y(B(7)); u32 da; g->in_shift = g->io[IO_DPYCTL] >> 11 & 1; if (op > 21) op = 0;
#define DEST(cost, b, sp) if (dxy) { int px = X(B(2)), py = Y(B(2)); g->gfx += (cost) + window(g, b, sp, &px, &py, &dx, &dy); da = xytol(g, XY(px, py), IO_CONVDP); } else da = B(2); \
	da &= ~(u32)(bpp - 1); if (dx <= 0 || dy <= 0) { g->gfx = 0; return; } if (winchk(g) == 1 && dxy) { gsp_bad(g, 0, "window mode 1"); return; }
#define PARTS int lp = (ppw - (int)((da & 15) / bpp)) & (ppw - 1), rp = ((da + dx * bpp) & 15) / bpp, fw = dx - lp - rp; if (fw < 0) lp = dx, rp = fw = 0; else fw /= ppw;
#define PUT(px) { u32 q = (px) & dm; if (op) q = pixop(op, dw, dm, q); if (!tr || q) dw = (dw & ~dm) | q; }
void g_fill(Gsp *g, int dxy) {
	if (!g->p) { SETUP g->gfx = 4; DEST(2, 0, 0) PARTS g->gfx += 2; g->p = 1; u32 col = B(9);
		for (int y = 0; y < dy; y++, da += B(3)) { u32 a = da & ~15u, dw, dm; g->gfx += (fw + !!lp + !!rp) * optime[op];
			if (lp) { dw = rdf(g, a); dm = pm << (da & 15) & 0xffff; for (int x = 0; x < lp; x++, dm = dm << bpp & 0xffff) PUT(col) wr(g, a, dw); a += 16; }
			for (int w = 0; w < fw; w++, a += 16) { dw = need ? rdf(g, a) : 0; dm = pm; for (int x = 0; x < ppw; x++, dm = dm << bpp & 0xffff) PUT(col) wr(g, a, dw); }
			if (rp) { dw = rdf(g, a); dm = pm; for (int x = 0; x < rp; x++, dm = dm << bpp & 0xffff) PUT(col) wr(g, a, dw); } } }
}
void g_pixblt_b(Gsp *g, int dxy) {
	if (!g->p) { SETUP u32 sa = B(0); g->gfx = 4; DEST(2, 1, &sa) PARTS { int n = fw + !!lp + !!rp; g->gfx += (n * optime[op] + n * bpp / 16 * 2) * dy + 2; } g->p = 1; u32 c0 = B(8), c1 = B(9);
		for (int y = 0; y < dy; y++, sa += B(1), da += B(3)) { u32 s = sa & ~15u, a = da & ~15u, dw, dm, sw = rd(g, s), sm = 1u << (sa & 15); s += 16;
#define NEXT { sm = sm << 1 & 0xffff; if (!sm) { sw = rd(g, s); s += 16; sm = 1; } dm = dm << bpp & 0xffff; }
			if (lp) { dw = rd(g, a); dm = pm << (da & 15) & 0xffff; for (int x = 0; x < lp; x++) { PUT(sw & sm ? c1 : c0) NEXT } wr(g, a, dw); a += 16; }
			for (int w = 0; w < fw; w++, a += 16) { dw = need ? rd(g, a) : 0; dm = pm; for (int x = 0; x < ppw; x++) { PUT(sw & sm ? c1 : c0) NEXT } wr(g, a, dw); }
			if (rp) { dw = rd(g, a); dm = pm; for (int x = 0; x < rp; x++) { PUT(sw & sm ? c1 : c0) NEXT } wr(g, a, dw); } } }
}
void g_pixblt(Gsp *g, int sxy, int dxy) {
	if (!g->p) { SETUP u32 sa = sxy ? xytol(g, B(0), IO_CONVSP) : B(0); int yrev = g->io[IO_CONTROL] >> 9 & 1, rw = 0; if (g->io[IO_CONTROL] & 0x100) { gsp_bad(g, 0, "right-to-left copy"); return; }
		g->gfx = 7 + (sxy ? 2 : 0); DEST(2 + sxy, bpp, &sa)
		if ((sxy || dxy) && yrev) { sa += (dy - 1) * (1u << (~g->io[IO_CONVSP] & 31)); da += (dy - 1) * (1u << (~g->io[IO_CONVDP] & 31)); }
		g->p = 1;
		for (int y = 0; y < dy; y++) { u32 s = sa & ~15u, a = da & ~15u, sb = sa & 15, db = da & 15, dw = 0, sw = rd(g, s); s += 16; rw++;
			if (need || db) { dw = rd(g, a); rw++; }
			for (int x = 0; x < dx; x++) {
				if (sb + bpp > 16) { sw |= rd(g, s) << 16; s += 16; rw++; }
				u32 px = sw >> sb & pm; sb += bpp; if (sb > 16) { sb -= 16; sw >>= 16; }
				if (need && db + bpp > 16) { dw |= rd(g, a + 16) << 16; rw++; }
				u32 dm = pm << db; PUT(px << db)
				db += bpp; if (db > 16) { wr(g, a, dw); a += 16; rw++; db -= 16; dw >>= 16; } }
			if (db) { if (db != 16) { u32 o = rd(g, a), k = 0xffffu << db & 0xffff; dw = (dw & ~k) | (o & k); rw++; } wr(g, a, dw); rw++; }
			if (yrev) sa -= B(1), da -= B(3); else sa += B(1), da += B(3); }
		g->gfx += rw * 2 + dx * dy * (optime[op] - 2); }
}
void gsp_io_w(Gsp *g, int r, u32 v, int host, u32 mask) {
	u32 old = g->io[r]; g->io[r] = v;
	if (r == IO_HSTCTLL && mask & 0xff) {
		u32 n = host ? ((((old & 0xfff8) | (v & 7)) & (v | ~0x80u)) | (v & 8)) : ((((old & 0xff8f) | (v & 0x70)) | (v & 0x80)) & (v | ~8u)); g->io[r] = n;
		if ((old ^ n) & 0x80 && g->on_int) g->on_int(g, n >> 7 & 1);
		if (~old & n & 8) g->io[IO_INTPEND] |= 0x200; else if (old & ~n & 8) g->io[IO_INTPEND] &= ~0x200;
	} else if (r == IO_INTPEND) { g->io[r] = old; if (!(v & 0x800)) g->io[r] &= ~0x800; if (!(v & 0x400)) g->io[r] &= ~0x400; } }
u32 gsp_mem_r(Gsp *g, u32 a) {
	if (a >= 0xff800000u) return g->vram[(a - 0xff800000u) >> 4 & 0x3ffff];
	switch (a >> 23) { case 0xf4000000u >> 23: return g->ctl_lo[a >> 4 & 15]; case 0xf4800000u >> 23: return g->ctl_hi[a >> 4 & 15];
		case 0xf5000000u >> 23: return g->pal_lo[g->palbank * 256 + (a >> 4 & 255)]; case 0xf5800000u >> 23: return g->pal_hi[g->palbank * 256 + (a >> 4 & 255)]; }
	return a >= 0x02000000 && a < 0x02100000 ? 0 : 0xffff; }
void gsp_mem_w(Gsp *g, u32 a, u32 v) {
	if (a >= 0xff800000u) { g->vram[(a - 0xff800000u) >> 4 & 0x3ffff] = v; return; }
	if (a >= 0x02000000 && a < 0x02100000) { u8 *d = (u8 *)&g->vram[(a - 0x02000000) >> 4 << 2 & 0x3ffff]; u32 c = g->ctl_lo[0];   // 8 pixels at once, colour from the control register
		for (int i = 0; i < 8; i++) if (v >> (2 * i) & 1) d[i] = i & 1 ? c >> 8 : c; return; }
	switch (a >> 23) {
	case 0xf4000000u >> 23: g->ctl_lo[a >> 4 & 15] = v; return;
	case 0xf4800000u >> 23: { int o = a >> 4 & 15, b = o >> 3; g->ctl_hi[o] = v; switch (o & 7) { case 0: g->shift_en = b; break; case 1: g->finescroll = v & 7; break;
		case 2: g->palbank = (g->palbank & ~1) | b; break; case 3: g->palbank = (g->palbank & ~2) | b << 1; break; case 4: g->palbank = (g->palbank & ~4) | b << 2; break; } return; }
	case 0xf5000000u >> 23: g->pal_lo[g->palbank * 256 + (a >> 4 & 255)] = v; return;
	case 0xf5800000u >> 23: g->pal_hi[g->palbank * 256 + (a >> 4 & 255)] = v; return; } }

int gsp_irq(Gsp *g) {
	u32 vec;
	if (g->io[IO_HSTCTLH] & 0x100) { g->io[IO_HSTCTLH] &= ~0x100; if (!(g->io[IO_HSTCTLH] & 0x200)) { push(g, g->pc); push(g, getst(g)); } vec = 0xfffffee0u; }
	else { u32 q = g->io[IO_INTPEND] & g->io[IO_INTENB]; if (!g->ie || !q) return 0;
		vec = q & 0x200 ? 0xfffffec0u : q & 0x400 ? 0xfffffea0u : q & 0x800 ? 0xfffffe80u : 0; if (!vec) return 0; push(g, g->pc); push(g, getst(g)); }
	setst(g, 0x10); g->pc = rl(g, vec) & ~15u; g->cyc -= 16; return 1; }
