// Feeds the chip writes of a recorded arcade run to the port's sound chips and compares every sample with the arcade's.   usage: test_chips oki.bin file.snd...
#include "sound.h"
#include "chips.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
template <class T> static std::vector<T> get(const std::string &n) { FILE *f = fopen(n.c_str(), "rb"); if (!f) { printf("no %s\n", n.c_str()); exit(2); } fseek(f, 0, SEEK_END); std::vector<T> v(ftell(f) / sizeof(T)); rewind(f); if (fread(v.data(), sizeof(T), v.size(), f) != v.size()) exit(2); fclose(f); return v; }
static std::vector<int> ys; static std::vector<float> os, ms;
int main(int c, char **v) {
	auto rom = get<uint8_t>(v[1]); long bad = 0;
	for (int a = 2; a < c; a++) { std::string n = v[a]; auto ev = get<uint32_t>(n); auto ym = get<int16_t>(n + ".ym"); auto ok = get<float>(n + ".oki"), mx = get<float>(n + ".mix"); ys.clear(); os.clear(); ms.clear();
		Chips C; C.oki.rom = rom.data(); C.ym_period = (double)SND_CLOCK / 55930; C.oki_fast = (double)SND_CLOCK / 9039; C.oki_slow = (double)SND_CLOCK / 7231;   // MAME rounds the chips' sample rates down
		C.sy.rate(0, C.ym_period); C.so.rate(0, C.oki_fast); C.b0 = 1; C.a1 = -2; C.a2 = 1;      // filter off
		C.on_ym = [](int l, int r) { ys.push_back(l); ys.push_back(r); }; C.on_oki = [](float x) { os.push_back(x); }; C.on_out = [](float x) { ms.push_back(x); };
		uint64_t hi = 0; uint32_t last = 0; long wrong_status = 0, status = 0;
		for (size_t i = 0; i < ev.size(); i += 2) { uint32_t e = ev[i], t = ev[i + 1]; if (t < last) hi += 1ull << 32; last = t; int k = e >> 24, ad = e >> 8 & 0xffff, x = e & 255; double T = (hi + t) / 256.0;
			if (k == 3 && ad == 0xfffc) { C.to(T); C.reset(); }
			if (k == 1 && ad == 0x2001) { C.to(T); status++; wrong_status += C.ym_read(1) != x; } if (k == 1 && ad >= 0x2800 && ad < 0x2a00 && !(ad & 6)) { C.to(T); status++; wrong_status += C.oki.status() != x; }
			if (k != 2 || ad < 0x2000) continue; C.to(T); if (ad < 0x2002) C.ym_write(ad & 1, x); else if (ad >= 0x2a00 && ad < 0x2c00) { int r = ad & 6; if (r == 0) C.oki.write(x); if (r == 4) C.wrio(x); if (r == 6) C.mix(x); } }
		auto cmp = [&](const char *w, auto &p, auto &q, double unit) { size_t m = p.size() < q.size() ? p.size() : q.size(); double best = 1e9; int bo = 0; for (int o = -6; o <= 6; o++) { double s = 0; for (size_t i = 100; i + 100 < m; i++) { double d = p[i] * unit - q[i + o] * unit; s += d * d; } if (s < best) best = s, bo = o; }
			size_t same = 0; double e = 0, mxd = 0, loud = 0; for (size_t i = 100; i + 100 < m; i++) { double d = fabs((double)p[i] - q[i + bo]) * unit; same += d < 1e-6; e += d * d; loud += (double)q[i + bo] * q[i + bo] * unit * unit; if (d > mxd) mxd = d; }
			printf("  %-4s %zu samples, shift %d, identical %.4f%%, biggest difference %.6f, loudness %.5f, error/signal %.6f\n", w, m, bo, 100.0 * same / (m - 200), mxd, sqrt(loud / m), sqrt(e / (loud + 1e-30))); if (getenv("WHERE")) for (size_t w0 = 0; w0 + 4800 < m; w0 += 4800) { double x = 0; for (size_t i = w0 + 10; i < w0 + 4800; i++) { double d = fabs((double)p[i] - q[i + bo]) * unit; if (d > x) x = d; } if (x > 0.01) printf("    at %.1f s: %.4f\n", w0 / 48000.0, x); }
			return e / (loud + 1e-30); };
		printf("%s: chip status %ld of %ld differ\n", v[a], wrong_status, status); double r1 = cmp("ym", ys, ym, 1 / 32768.0), r2 = cmp("oki", os, ok, 1), r3 = cmp("mix", ms, mx, 1); bad += r1 > 1e-4 || r2 > 1e-4 || r3 > 1e-2; }
	printf("TOTAL bad %ld\n", bad); return bad != 0; }
