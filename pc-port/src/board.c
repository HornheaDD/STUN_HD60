#include "m68.h"
#define divs dsp_divs
#include "dsp.h"
#undef divs
#include "gsp.h"
#include "board.h"
#include "extra.h"
#include "sound.h"
#include "rom.h"
#include <stdio.h>
#include <stdlib.h>
// time unit = 1/120,000,000 s: main CPU cycle 15, 3D processor 15, drawing processor 20, pixel clock 24
enum { SLICE = 480, IRQ_PERIOD = 491520, ADC_TIME = 7800 };
u8 m68_rom[0x100000]; static u16 sim[0x30000]; static M68 C; static Gsp G; static Dsp D;
static u32 pc; static s64 now, next_irq, next_line, line_start, adc_done; static int line, frame_flag;
static int irq_timer, irq_gsp, irq_adsp, adsp_halt, adsp_br, adsp_reset, adsp_busy, adsp_xflag, bank, zp1, zp2; static u16 som[2][0x2000];
static s64 adsp_irq_at, dsp_base; static u8 nv[0x1000]; static char nvpath[1024]; static u16 adc_ctl; static u8 adc_val; static int gsp_deferred;
Input board_in = { 0, 128, 128 }; uint32_t board_fb[SCREEN_W * SCREEN_H]; int board_fb_h = 228; void (*board_sound)(int); long board_frames, board_draws, board_jobs;
u32 gsp_mem_r(Gsp *, u32); void gsp_mem_w(Gsp *, u32, u32); extern const u32 gsp_code_n, gsp_code[];
static void step(void); unsigned *board_prof; void (*board_boot)(int); int (*board_translate)(const u8 *, const u8 *, char *, size_t); u32 board_program(int which, u32 i) { return which ? D.pm[i] : gsp_mem_r(&G, 0xffc00000u + 16 * i); }   // for boot_dump.c
 uint32_t board_peek16(uint32_t a);
static s32 taken_cyc; // The two graphics chips run faster than on the original board, so the game never slows down. The main CPU must keep its speed: when it
// is faster, the game sometimes writes into a display list the drawing chip has not read yet (0269xx text) and locks up.
static int clk_cpu = 1, clk_gsp = 4, clk_dsp = 8;
void board_stock_speed(void) { clk_cpu = clk_gsp = clk_dsp = 1; C.quick = 0; }
uint16_t board_pens[SCREEN_W * SCREEN_H]; static u8 bank_row[SCREEN_H];

// ---- drawing processor bus
static int htotal(void) { return G.io[3] ? G.io[3] + 1 : 317; }
static int vtotal(void) { return G.io[7] ? G.io[7] + 1 : 262; }
u32 g_r16(Gsp *g, u32 a) {
	if (a < 0xc0000000u || a >= 0xc0000200u) { if (a == 0xfff471e0u) hd_on_blit(g); return gsp_mem_r(g, a); }   // jump table entry of list command 8: a picture is drawn
	int r = a >> 4 & 31;
	if (r == IO_HCOUNT) { int h = (int)((now - line_start) / 24) + g->io[1]; return h > htotal() ? h - htotal() : h; }
	return r == IO_REFCNT ? (u32)(now / 320) & 0xfffc : g->io[r]; }
void g_w16(Gsp *g, u32 a, u32 v) { if (a >= 0xc0000000u && a < 0xc0000200u) gsp_io_w(g, a >> 4 & 31, v, 0, 0xffff); else {
	gsp_mem_w(g, a, v);
	if (a == 0xfff71680u) { if (v) hd_on_drawn(g); else { hd_on_flip(g); if (g == &G) it_flip(); else g->taken = 2; } }   // list drawn / shown
	else if (a == 0xfff77f30u && g == &G) { g->taken = 1; taken_cyc = g->cyc; g->cyc = 0; } } }
void gsp_bad(Gsp *g, u32 p, const char *w) { board_fatal("drawing processor: %s at %08X (pc %08X)", w, p, g->pc); }
static void on_int(Gsp *g, int s) { irq_gsp = s; }
static void gsp_reset(void) { memset(G.r, 0, sizeof G.r); memset(G.io, 0, sizeof G.io); setst(&G, 0x10); G.io[IO_HSTCTLH] = 0x8000; gsp_deferred = 1; G.cyc = 0; irq_gsp = 0; }
static void gsp_slice(void) {
	if (G.io[IO_HSTCTLH] & 0x8000) { G.cyc = 0; return; }
	if (gsp_deferred && board_boot) board_boot(0);   // the game has just finished loading the drawing program
	if (gsp_deferred) { gsp_deferred = 0; G.pc = rl(&G, 0xffffffe0u) & ~15u; int bad = 0; for (u32 i = 0; i < gsp_code_n; i++) bad += gsp_mem_r(&G, gsp_code[2 * i]) != gsp_code[2 * i + 1];
		if (bad) { board_fatal("the drawing program in memory is not the translated one (%d words differ, start %08X)", bad, G.pc); return; } }
	G.cyc += SLICE / 20 * clk_gsp; if (G.cyc <= 0) return;
	gsp_irq(&G); while (G.cyc > 0) { gsp_run(&G); if (G.taken) { G.taken = 0; G.cyc = taken_cyc; it_draw_start(&G, line); } } }

// ---- main CPU bus
static u32 gsp_host_r(int r) {
	if (r == 0) return G.io[IO_HSTADRH]; if (r == 2) return G.io[IO_HSTADRL]; if (r == 4) return (G.io[IO_HSTCTLH] & 0xff00) | (G.io[IO_HSTCTLL] & 0xff);
	u32 a = (u32)G.io[IO_HSTADRH] << 16 | G.io[IO_HSTADRL], v = g_r16(&G, a & ~15u); if (G.io[IO_HSTCTLH] & 0x1000) { a += 16; G.io[IO_HSTADRH] = a >> 16; G.io[IO_HSTADRL] = a; } return v; }
static void gsp_host_w(int r, u32 v) {
	if (r == 0) G.io[IO_HSTADRH] = v; else if (r == 2) G.io[IO_HSTADRL] = v;
	else if (r == 4) { gsp_io_w(&G, IO_HSTCTLH, v & 0xff00, 1, 0xff00); gsp_io_w(&G, IO_HSTCTLL, v & 0xff, 1, 0xff); }
	else { u32 a = (u32)G.io[IO_HSTADRH] << 16 | G.io[IO_HSTADRL]; g_w16(&G, a & ~15u, v); if (v == 0xffff && (a == 0xfff9fc00u || a == 0xfffcfc00u)) it_publish(a, board_peek16(0xffdb4e)); if (G.io[IO_HSTCTLH] & 0x800) { a += 16; G.io[IO_HSTADRH] = a >> 16; G.io[IO_HSTADRL] = a; } } }
static int vblank(void) { int s = G.io[6] ? G.io[6] : 228; return line >= s || line < G.io[5]; }
static u32 port0(void) {
	u32 v = 0x2f; if ((now - line_start) / 12 >= 512) v ^= 2; if (vblank()) v ^= 4; if (now >= adc_done) v |= 0x10;
	if (board_in.buttons & IN_SERVICE) v ^= 0x20; v |= board_in.buttons & IN_COIN ? 0x40 : 0xc0; return v; }
static u32 hw_r(u32 a) {
	switch (a >> 14) {
	case 0x600000 >> 14: return snd_response() << 8 | 0xff;
	case 0x604000 >> 14: if (board_sound) board_sound(-1); snd_board_reset(); return 0xffff;
	case 0x60c000 >> 14: return port0();
	case 0x800000 >> 14: case 0x804000 >> 14: { u32 w = D.pm[(a & 0x7fff) >> 2]; return a & 2 ? w & 0xffff : w >> 16; }
	case 0x808000 >> 14: return D.dm[(a & 0x3fff) >> 1];
	case 0x810000 >> 14: return som[bank][(a & 0x3fff) >> 1];
	case 0x838000 >> 14: case 0x83c000 >> 14: return 0xfffd ^ (adsp_xflag ? 2 : 0) ^ (irq_adsp ? 1 : 0);
	case 0xc00000 >> 14: return gsp_host_r(a >> 1 & 6); }
	if (a >= 0xa80000 && a < 0xb00000) return (snd_cmd_full ? 0x7fff : 0xffff) ^ (board_in.buttons & IN_FIRE ? 1 : 0) ^ (board_in.buttons & IN_FIRE2 ? 2 : 0) ^ (board_in.buttons & IN_START ? 4 : 0);
	if (a >= 0xb00000 && a < 0xb80000) return 0xff00 | adc_val;
	if (a >= 0xb80000 && a < 0xc00000) return adc_ctl & 0x80 ? 0x0f : 0xff;
	if (a >= 0xff4000 && a < 0xff5000) return nv[a & 0xffe] << 8 | nv[(a & 0xffe) + 1];
	return 0xffff; }
static void hw_w(u32 a, u32 v, u32 m) {
	int fn = a >> 1 & 7, val = a >> 4 & 1;
#define MERGE(x) x = (x & ~m) | (v & m)
	switch (a >> 14) {
	case 0x600000 >> 14: if (m & 0xff00) { if (board_sound) board_sound(v >> 8 & 0xff); snd_command(v >> 8); } return;
	case 0x604000 >> 14: if (fn == 4) zp1 = val; else if (fn == 5) zp2 = val; else if (fn == 6 && !val) gsp_reset(); return;
	case 0x608000 >> 14: return;
	case 0x60c000 >> 14: irq_timer = 0; return;
	case 0x800000 >> 14: case 0x804000 >> 14: { u32 *w = &D.pm[(a & 0x7fff) >> 2]; if (a & 2) *w = (*w & ~m) | (v & m); else *w = (*w & ~(m << 16)) | (v & m) << 16; return; }
	case 0x808000 >> 14: MERGE(D.dm[(a & 0x3fff) >> 1]); it_write((a & 0x3fff) >> 1, D.dm[(a & 0x3fff) >> 1], C.ipc, C.a[2]); return;
	case 0x810000 >> 14: MERGE(som[bank][(a & 0x3fff) >> 1]); return;
	case 0x818000 >> 14: if ((a & 0x3fff) >= 0x60 && (a & 0x3fff) < 0x80) { irq_adsp = 0; return; } if ((a & 0x3fff) >= 0x20) return;
		if (fn == 3) { bank = val; it_bank(&D); } else if (fn == 5) { adsp_br = !val; if (val) it_release(C.ipc); } else if (fn == 6) adsp_halt = !val; else if (fn == 7) adsp_reset = !val; return;
	case 0xc00000 >> 14: gsp_host_w(a >> 1 & 6, v); return; }
	if (a >= 0xb80000 && a < 0xc00000) { u16 o = adc_ctl; MERGE(adc_ctl); if (~o & adc_ctl & 8) { int ch = adc_ctl & 7; adc_val = ch == 0 ? board_in.x : ch == 2 ? board_in.y : 0xff; adc_done = now + ADC_TIME; } return; }
	if (a >= 0xff4000 && a < 0xff5000 && !zp1 && zp2) { if (m & 0xff00) nv[a & 0xffe] = v >> 8; if (m & 0xff) nv[(a & 0xffe) + 1] = v; } }
#define RAMP(a) (&R->ram[(a) & 0x7fff])
u32 m68_r16(M68 *R, u32 a) { if (a >= 0xff8000) return RAMP(a)[0] << 8 | RAMP(a)[1]; return hw_r(a & ~1u); }
u32 m68_r8(M68 *R, u32 a) { if (a >= 0xff8000) return *RAMP(a); u32 v = hw_r(a & ~1u); return a & 1 ? v & 0xff : v >> 8; }
void m68_w16(M68 *R, u32 a, u32 v) { if (a >= 0xff8000) RAMP(a)[0] = v >> 8, RAMP(a)[1] = v; else hw_w(a & ~1u, v, 0xffff); }
void m68_w8(M68 *R, u32 a, u32 v) { if (a >= 0xff8000) *RAMP(a) = v; else hw_w(a & ~1u, v * 0x101, a & 1 ? 0xff : 0xff00); }
u32 m68_bad(M68 *R, u32 p) { board_fatal("game logic reached untranslated code at %06X (stack %08X %08X %08X %08X %08X %08X)", p, r32(R, R->a[7]), r32(R, R->a[7] + 4), r32(R, R->a[7] + 8), r32(R, R->a[7] + 12), r32(R, R->a[7] + 16), r32(R, R->a[7] + 20)); return p; }
u32 m68_stop(M68 *R, u32 n) { fprintf(stderr, "game restarted itself at frame %ld (caller %08X)\n", board_frames, r32(R, R->a[7])); return n; }   // the code after STOP restarts the program
// The original program restarts the whole machine on a divide by zero (seen once: an object at distance exactly 0). Skip the division instead.
long board_div0;
u32 m68_exc(M68 *R, int vec, u32 p) { if (vec == 5) { board_div0++; return p; } u32 sr = getsr(R), t = r32(R, R->vbr + vec * 4); push16(R, vec << 2); push32(R, p); push16(R, sr); R->srhi = (R->srhi & 0x700) | 0x2000; R->cyc -= 46; return t; }
static void cpu_slice(void) {
	C.cyc += SLICE / 15 * clk_cpu;
	while (C.cyc > 0) {
		int lv = irq_timer ? 5 : snd_resp_full ? 4 : irq_gsp ? 3 : irq_adsp ? 2 : 0;
		if (lv > (int)(C.srhi >> 8 & 7)) { pc = m68_exc(&C, 24 + lv, pc); C.srhi = 0x2000 | lv << 8; }
		if (board_prof) board_prof[pc >> 1 & 0x7ffff]++;
		pc = m68_go(&C, pc); } }

// ---- 3D processor: a whole job is computed at once; its "done" interrupt arrives when the real chip would have finished
void dsp_bad(Dsp *d, int p) { board_fatal("3D processor: untranslated code %04X", p); }
static void dsp_reg(Dsp *d, int r, uint16_t v) {
	if (r == 2) som[bank ^ 1][d->out_addr & 0x1fff] = v; else if (r == 5) adsp_xflag = v & 1; else if (r == 6) adsp_irq_at = dsp_base + (s64)d->cyc * 15 / clk_dsp; }
static void dsp_more(Dsp *d) {                   // object table empty: let the rest of the machine run until the game has refilled it
	if (!d->dm[0x1fe3]) return;
	it_refill(1); while (d->dm[0x1fe3]) step(); it_refill(0);
	dsp_base = now - (s64)d->cyc * 15 / clk_dsp; }
static void dsp_start(void) { if (board_boot) board_boot(1); adsp_busy = 1; D.cyc = 0; dsp_base = now; board_jobs++; dsp_run_job(&D); adsp_busy = 0; it_done(); }

// ---- video: the pens of one line; the picture of any drawing processor state (the real one, or a copy that draws an in-between frame)
static int line_pens(Gsp *g, int ln, u16 *o) {
	int h0 = g->io[1] * 2, w = g->io[2] * 2 - h0; if (!(g->io[IO_DPYCTL] & 0x8000) || w <= 0) return 0;
	u16 ad = g->io[IO_DPYADR]; if (!(g->io[IO_DPYCTL] & 0x400)) ad ^= 0xfffc;
	const u8 *b = (const u8 *)&g->vram[(u32)(ad >> 4) << 10 & 0x3ffff]; int col = ((ad & 0x7c) << 4) | (g->io[IO_DPYTAP] & 0x3fff), yo = (g->io[IO_DPYSTRT] - g->io[IO_DPYADR]) & 3;
	int c = (yo << 9) + ((col & 0xff) << 3) - 7 + g->finescroll; if (w > SCREEN_W) w = SCREEN_W;
	for (int x = 0; x < w; x++, c++) o[x] = b[c & 0x7ff];
	return w; }
static void line_next(Gsp *g) { u16 a = g->io[IO_DPYADR]; g->io[IO_DPYADR] = a & 3 ? (a & 0xfffc) | ((a - 1) & 3) : (u16)((a & 0xfffc) - (g->io[IO_DPYCTL] & 0x3fc)) | (g->io[IO_DPYSTRT] & 3); }
static void draw_line(void) {
	int y = line - G.io[5]; if (y < 0 || y >= SCREEN_H) return;
	u32 *o = board_fb + y * SCREEN_W; u16 *p = board_pens + y * SCREEN_W; int w = line_pens(&G, line, p); bank_row[y] = G.palbank;
	for (int x = 0; x < w; x++) { int i = p[x] |= G.palbank << 8; o[x] = (u32)G.pal_lo[i] << 8 | (G.pal_hi[i] & 0xff); }
	memset(o + w, 0, (SCREEN_W - w) * 4); memset(p + w, 0, (SCREEN_W - w) * 2); }
void board_palette(uint32_t *p) { for (int i = 0; i < 2048; i++) p[i] = (u32)G.pal_lo[i] << 8 | (G.pal_hi[i] & 0xff); }
// Let a copy of the drawing processor (taken when it started on a list) draw its list and show it: pens in out. 0 = ok.
static void no_int(Gsp *g, int s) { }
int board_draw_copy(Gsp *g, int ln, int *flipped, uint16_t *out) {
	int vs = g->io[6] ? g->io[6] : 228, vt = g->io[7] ? g->io[7] + 1 : 262, show = 0; g->on_int = no_int; g->taken = 0; *flipped = 0;
	for (int n = 0; n < 262 * 12; n++) {
		if (++ln >= vt) ln = 0;
		g->io[IO_VCOUNT] = ln; if (g->io[IO_DPYCTL] & 0x8000 && ln == g->io[IO_DPYINT]) g->io[IO_INTPEND] |= 0x400;
		if (ln == vs) { if (show) return 0; g->io[IO_DPYADR] = g->io[IO_DPYSTRT]; }
		g->cyc = 400 * 4; gsp_irq(g); while (g->cyc > 0) gsp_run(g); if (g->taken == 2) *flipped = 1;
		if (ln >= g->io[5] && ln < vs) { int y = ln - g->io[5]; if (ln == g->io[5]) show = *flipped;
			if (show && y < SCREEN_H) { u16 *p = out + y * SCREEN_W; int w = line_pens(g, ln, p); for (int x = 0; x < w; x++) p[x] |= bank_row[y] << 8; memset(p + w, 0, (SCREEN_W - w) * 2); }
			line_next(g); } }
	return 1; }
static void next_scanline(void) {
	line_start = next_line; next_line += htotal() * 24; if (++line >= vtotal()) line = 0; G.io[IO_VCOUNT] = line;
	int vs = G.io[6] ? G.io[6] : 228;
	if (G.io[IO_DPYCTL] & 0x8000 && line == G.io[IO_DPYINT]) G.io[IO_INTPEND] |= 0x400;
	if (line == vs) { G.io[IO_DPYADR] = G.io[IO_DPYSTRT]; board_fb_h = vs - G.io[5]; if (board_fb_h > SCREEN_H) board_fb_h = SCREEN_H; frame_flag = 1; board_frames++; it_frame(); }
	if (line >= G.io[5] && line < vs) { if (line == G.io[5]) it_first_line(); draw_line(); line_next(&G); } }

static void step(void) {
	cpu_slice(); gsp_slice(); snd_advance(SLICE); now += SLICE;
	if (now >= next_irq) { next_irq += IRQ_PERIOD; irq_timer = 1; }
	if (adsp_irq_at && now >= adsp_irq_at) { adsp_irq_at = 0; irq_adsp = 1; }
	while (now >= next_line) next_scanline();
	if (!adsp_busy && !adsp_irq_at && !D.dm[0x1fff] && !adsp_halt && !adsp_br && !adsp_reset) dsp_start(); }
void board_run_frame(void) { snd_coin = board_in.buttons & IN_COIN; while (!frame_flag) step(); frame_flag = 0; }

static int load(const char *dir, const char *n, void *p, size_t len) { char b[1200]; snprintf(b, sizeof b, "%s/%s", dir, n); FILE *f = fopen(b, "rb"); if (!f) return 1; size_t k = fread(p, 1, len, f); fclose(f); return k != len; }
const uint8_t *board_main_rom(void) { return m68_rom; }
int board_init(const char *rom, const char *nvfile, char *err, size_t errlen) {
	static Rom r; if (rom_load(rom, &r, err, errlen)) return 1; if (board_translate && board_translate(r.main, r.snd, err, errlen)) return 1; memcpy(m68_rom, r.main, sizeof m68_rom); memcpy(sim, r.sim, sizeof sim); static u8 snd[0x10000], oki[0x40000]; memcpy(snd, r.snd, sizeof snd); memcpy(oki, r.oki, sizeof oki);
	C.quick = 1;                                   // our graphics chips are faster than the arcade's, see m68.h
	snprintf(nvpath, sizeof nvpath, "%s", nvfile); FILE *f = fopen(nvpath, "rb"); if (!f || fread(nv, 1, sizeof nv, f) != sizeof nv) load(rom, "nvram.bin", nv, sizeof nv); if (f) fclose(f);
	snd_init(snd, oki); D.sim = sim; D.sim_len = 0x30000; D.on_reg = dsp_reg; D.on_more = dsp_more; adsp_halt = 1;
	// our line on the title screen, in a part of the address space where the arcade has no ROM: free play / with coins (at most 60 letters)
	C.credit = 0xfff00; strcpy((char *)m68_rom + C.credit, "Recompilation by HornHeaDD 2026"); strcpy((char *)m68_rom + C.credit + 0x40, "Recompilation by HornHeaDD 2026   Credits: %s %s");
	it_init(sim, 0x30000); G.on_int = on_int; hd_attach(&G); gsp_reset(); C.srhi = 0x2700; C.a[7] = r32(&C, 0); pc = r32(&C, 4); next_irq = IRQ_PERIOD; next_line = 317 * 24; return 0; }
void board_free_play(int on) { C.free_play = on; }
void board_save(void) { FILE *f = fopen(nvpath, "wb"); if (f) { fwrite(nv, 1, sizeof nv, f); fclose(f); } }
void board_poke16(uint32_t a, uint32_t v) { C.ram[a & 0x7fff] = v >> 8; C.ram[(a & 0x7fff) + 1] = v; }
uint32_t board_peek16(uint32_t a) { return C.ram[a & 0x7fff] << 8 | C.ram[(a & 0x7fff) + 1]; }
