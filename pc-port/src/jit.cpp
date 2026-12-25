// The version for everybody: holds none of the arcade's programs. It translates the player's own ROM to C (translate.cpp) and compiles that in memory with TinyCC,
// at every start: the game and sound programs when the ROM is loaded, the two graphics programs when the game has unpacked them. Linked in place of src/gen.
#include "translate.h"
#include "libtcc.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#undef near
#else
#include <sys/mman.h>
#endif
extern "C" {
#include "m68.h"
#define divs dsp_divs
#include "dsp.h"
#undef divs
#include "gsp.h"
void board_fatal(const char *, ...); extern void (*board_boot)(int); extern int (*board_translate)(const uint8_t *, const uint8_t *, char *, size_t); uint32_t board_program(int which, uint32_t i);
struct Snd; uint8_t snd_io_r(Snd *, uint16_t); void snd_io_w(Snd *, uint16_t, uint8_t);
#define X(n) void n();
#include "names_m68.h"
#include "names_snd.h"
#include "names_gsp.h"
#include "names_dsp.h"
#undef X
}
#ifdef _WIN32
extern "C" void __chkstk();                     // large stack frames; the version of TinyCC (lib/chkstk.S)
#endif
static void *copy(void *d, const void *s, size_t n) { return memcpy(d, s, n); } static void *fill(void *d, int c, size_t n) { return memset(d, c, n); } static int clz(unsigned v) { return __builtin_clz(v); }
struct Sym { const char *n; const void *p; };
#define X(n) { #n, (const void *)n },
static const Sym syms[] = {
#include "names_m68.h"
#include "names_snd.h"
#include "names_gsp.h"
#include "names_dsp.h"
	X(m68_bad) X(m68_exc) X(m68_stop) X(snd_io_r) X(snd_io_w) X(g_fill) X(g_pixblt) X(g_pixblt_b) X(g_rpix) X(g_wpix) X(gsp_bad) X(gsp_irq) X(dsp_bad) { "memcpy", (const void *)copy }, { "memset", (const void *)fill }, { "__builtin_clz", (const void *)clz },
#ifdef _WIN32
	{ "__chkstk", (const void *)__chkstk },
#endif
};
#undef X
static const char h_m68[] = {
#embed "tcc_m68.h"
	, 0 }, h_snd[] = {
#embed "tcc_snd6502.h"
	, 0 }, h_gsp[] = {
#embed "tcc_gsp.h"
	, 0 }, h_dsp[] = {
#embed "tcc_dsp.h"
	, 0 };
static const char types[] = "typedef unsigned char uint8_t; typedef unsigned short uint16_t; typedef unsigned int uint32_t; typedef unsigned long long uint64_t; typedef signed char int8_t; typedef short int16_t; typedef int int32_t; typedef long long int64_t; typedef unsigned long long size_t; void *memcpy(void *, const void *, size_t); void *memset(void *, int, size_t); int __builtin_clz(unsigned);\n";
static std::string no_includes(const std::string &s) { std::string r; for (size_t p = 0; p < s.size(); ) { size_t e = s.find('\n', p); if (e == s.npos) e = s.size() - 1; if (s.compare(p, 8, "#include")) r.append(s, p, e - p + 1); p = e + 1; } return r; }
static void on_error(void *o, const char *m) { std::string &s = *(std::string *)o; if (s.size() < 600) s += std::string(s.empty() ? "" : "\n") + m; }
// Compiles one program. Never freed: another thread may still be inside an older version.
static TCCState *build(const char *head, const std::string &text) {
	std::string err; TCCState *t = tcc_new(); if (!t) throw std::runtime_error("no memory"); tcc_set_error_func(t, &err, on_error); tcc_set_options(t, "-nostdlib -nostdinc -w"); tcc_set_output_type(t, TCC_OUTPUT_MEMORY);
	std::string all = types + no_includes(head) + no_includes(text); if (tcc_compile_string(t, all.c_str()) < 0) throw std::runtime_error(err); for (auto &s : syms) tcc_add_symbol(t, s.n, s.p); if (tcc_relocate(t) < 0) throw std::runtime_error(err); return t; }
template <class T> static T get(TCCState *t, const char *n) { void *p = tcc_get_symbol(t, n); if (!p) throw std::runtime_error(std::string("missing ") + n); return (T)p; }
// A block of memory close to our own code, so that the compiled code can call it directly (tools/tcc/patch.py). Not found: works too, a little slower.
extern "C" { extern char *tcc_near_mem; extern size_t tcc_near_left; }
static void near_memory() {
	const size_t size = 48 << 20, step = 16 << 20; static bool done; if (done) return; done = true; const intptr_t me = (intptr_t)&syms & ~(intptr_t)(step - 1);
	for (int k = 4; k < 100; k++) for (int dir : { 1, -1 }) { intptr_t at = me + dir * k * (intptr_t)step; if (at <= 0) continue;
#ifdef _WIN32
		void *p = VirtualAlloc((void *)at, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); if (!p) continue;
#else
		void *p = mmap((void *)at, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); if (p == MAP_FAILED) continue; if (p != (void *)at) { munmap(p, size); continue; }
#endif
		tcc_near_mem = (char *)p; tcc_near_left = size; return; } }
static double ms() { static const auto t0 = std::chrono::steady_clock::now(); return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); }

static m68fn (*p_lookup)(u32); static void (*p_snd)(Snd *), (*p_reset)(Snd *), (*p_int)(Snd *, uint16_t), (*p_gsp)(Gsp *); static std::atomic<void (*)(Dsp *)> p_dsp;
extern "C" {
m68fn m68_lookup(u32 pc) { return p_lookup(pc); } void snd_run(Snd *s) { p_snd(s); } void snd_reset_cpu(Snd *s) { p_reset(s); } void snd_interrupt(Snd *s, uint16_t v) { p_int(s, v); }
void gsp_run(Gsp *g) { p_gsp(g); } void dsp_run_job(Dsp *d) { if (auto f = p_dsp.load(std::memory_order_acquire)) f(d); }      // (the game starts the 3D chip a few times before it has loaded its program)
extern const u32 gsp_code_n, gsp_code[]; const u32 gsp_code_n = 0, gsp_code[1] = {};
}
static int translate(const uint8_t *rom, const uint8_t *snd, char *err, size_t n) {
	near_memory(); double t0 = ms(); try { GameText g = tr_game(rom); std::string all = g.header; for (auto &p : g.parts) all += p; all += g.table; double t1 = ms(); p_lookup = get<m68fn (*)(u32)>(build(h_m68, all), "m68_lookup"); double t2 = ms();
		TCCState *s = build((std::string("#define SND_IMPL\n") + h_snd).c_str(), tr_sound(snd)); p_snd = get<void (*)(Snd *)>(s, "snd_run"); p_reset = get<void (*)(Snd *)>(s, "snd_reset_cpu"); p_int = get<void (*)(Snd *, uint16_t)>(s, "snd_interrupt");
		if (getenv("JITLOG")) fprintf(stderr, "game program: translated in %.0f ms, compiled in %.0f ms; sound %.0f ms\n", t1 - t0, t2 - t1, ms() - t2); }
	catch (std::runtime_error &e) { snprintf(err, n, "The game could not be translated: %s", e.what()); return 1; } return 0; }
static void boot(int which) {
	double t0 = ms(); static uint32_t seen; static uint32_t pm[0x2000];
	if (!which) { static uint8_t ram[0x80000]; for (uint32_t i = 0; i < 0x40000; i++) { uint32_t v = board_program(0, i); ram[2 * i] = v; ram[2 * i + 1] = v >> 8; } try { p_gsp = get<void (*)(Gsp *)>(build(h_gsp, tr_gsp(ram)), "gsp_run"); } catch (std::runtime_error &e) { board_fatal("The game could not be translated: %s", e.what()); } if (getenv("JITLOG")) fprintf(stderr, "drawing program: %.0f ms\n", ms() - t0); return; }
	uint32_t h = 0; for (int k = 0; k < 0x1000; k++) h = h * 31 + (pm[k] = board_program(1, k)); if (h == seen) return; seen = h; if (!h) { p_dsp = nullptr; return; }    // (from 0x1000 on: tables)
	try { p_dsp.store(get<void (*)(Dsp *)>(build(h_dsp, tr_dsp(pm)), "dsp_run_job"), std::memory_order_release); } catch (std::runtime_error &e) { p_dsp = nullptr; if (getenv("JITLOG")) fprintf(stderr, "3D program: %s\n", e.what()); return; } if (getenv("JITLOG")) fprintf(stderr, "3D program: %.0f ms\n", ms() - t0); }
static struct Hook { Hook() { board_translate = translate; board_boot = boot; } } hook;
