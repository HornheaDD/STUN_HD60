// Writes the C text of all four programs as files, to compare them with those of tools/*2c.py.   usage: test_translate build/rom outdir
#include "translate.h"
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <stdexcept>
static std::string get(const std::string &n) { std::ifstream f(n, std::ios::binary); return std::string(std::istreambuf_iterator<char>(f), {}); }
static std::string out; static void put(const std::string &n, const std::string &s) { std::ofstream(out + "/" + n, std::ios::binary) << s; }
int main(int c, char **v) { if (c < 3) return 1; std::string r = v[1]; out = v[2]; auto m = get(r + "/main.bin"), s = get(r + "/snd.bin"), g = get(r + "/gsp.bin"), d = get(r + "/adsp.bin"); auto t0 = std::chrono::steady_clock::now();
	auto ms = [&] { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); };
	try { auto t = tr_game((const uint8_t *)m.data()); printf("game %.0f ms\n", ms()); put("game_gen.h", t.header); put("game_table.c", t.table); for (size_t i = 0; i < t.parts.size(); i++) { char n[20]; snprintf(n, sizeof n, "game%02d.c", (int)i); put(n, t.parts[i]); }
		put("snd_gen.c", tr_sound((const uint8_t *)s.data())); put("gsp_gen.c", tr_gsp((const uint8_t *)g.data())); put("dsp_gen.c", tr_dsp((const uint32_t *)d.data())); } catch (std::runtime_error &e) { printf("FAIL %s\n", e.what()); return 1; } printf("all %.0f ms\n", ms()); return 0; }
