// The two sound chips and the mixer of the sound board. Time is counted in clocks of 3579545 Hz.
// YM2151: ymfm by Aaron Giles (BSD-3-Clause, src/ymfm/LICENSE). OKI6295 and the mixing/resampling formulas follow MAME
// (okim6295.cpp by Mirko Buffoni, Aaron Giles; okiadpcm.cpp by Andrew Gardner, Aaron Giles; resampler.cpp by Olivier Galibert; BSD-3-Clause).
#pragma once
#include <cmath>
#include <cstring>
#include "ymfm/ymfm_opm.h"
struct Oki {
	const uint8_t *rom = nullptr; int command = -1; struct V { bool on; int base, pos, count, signal, step; float vol; } v[4] = {}; int diff[49 * 16];
	Oki() { for (int s = 0; s < 49; s++) { int b = (int)floor(16.0 * pow(1.1, (double)s)); for (int n = 0; n < 16; n++) diff[s * 16 + n] = (n & 8 ? -1 : 1) * ((n & 4 ? b : 0) + (n & 2 ? b / 2 : 0) + (n & 1 ? b / 4 : 0) + b / 8); } }
	void reset() { for (auto &e : v) e.on = false; }
	uint8_t status() const { uint8_t r = 0xf0; for (int i = 0; i < 4; i++) r |= v[i].on << i; return r; }
	void write(uint8_t c) {
		static const uint8_t volume[16] = { 32, 22, 16, 11, 8, 6, 4, 3, 2 };
		if (command != -1) {
			for (int i = 0; i < 4; i++) if (c >> (4 + i) & 1 && !v[i].on) { const uint8_t *t = rom + command * 8; int a = (t[0] << 16 | t[1] << 8 | t[2]) & 0x3ffff, b = (t[3] << 16 | t[4] << 8 | t[5]) & 0x3ffff;
				if (a < b) v[i] = { true, a, 0, 2 * (b - a + 1), 0, 0, volume[c & 15] / 32.0f }; }
			command = -1; }
		else if (c & 0x80) command = c & 0x7f;
		else for (int i = 0; i < 4; i++) if (c >> (3 + i) & 1) v[i].on = false; }
	float sample() {
		static const int8_t shift[8] = { -1, -1, -1, -1, 2, 4, 6, 8 }; float o = 0;
		for (auto &e : v) if (e.on) { int n = rom[(e.base + e.pos / 2) & 0x3ffff] >> (e.pos & 1 ? 0 : 4) & 15;
			e.signal += diff[e.step * 16 + n]; e.signal = e.signal > 2047 ? 2047 : e.signal < -2048 ? -2048 : e.signal; e.step += shift[n & 7]; e.step = e.step > 48 ? 48 : e.step < 0 ? 0 : e.step;
			o += (int)(e.signal * e.vol) / 2048.0f; if (++e.pos >= e.count) e.on = false; }
		return o; } };
// brings a chip's samples to 48000 Hz: 4-point interpolation, on pairs of samples if the chip is faster than the output
struct Stream {
	float h[16] = {}; uint64_t n = 0; double period = 1; int div = 1;                          // sample n is made at time n * period
	void rate(double now, double p) { if (p == period) return; period = p; n = now > 0 ? (uint64_t)floor(now / p) + 1 : 0; div = SND_CLOCK / p > 48000 ? 2 : 1; }
	double next() const { return n * period; }
	void put(float v) { h[n++ & 15] = v; }
	float at(double t) const {
		double x = t / period; uint64_t i0 = (uint64_t)x, g = i0 - i0 % div; double p = (x - g) / div; if (p > 1) p = 1; if (p < 0) p = 0; float s[4];
		for (int i = 0; i < 4; i++) { float a = 0; for (int k = 0; k < div; k++) a += h[(g - (4 - i) * div + k) & 15]; s[i] = a / div; }
		double q = 1 - p, c = (p - p * p * p) / 6, d = (q - q * q * q) / 6;                      // cubic: the four weights add up to 1
		auto mid = [](double x) { return x <= 0.5 ? x + (x * x - x * x * x) / 2 : 1 + (x - x * x * x) / 6 + ((1 - x) - (1 - x) * (1 - x) * (1 - x)) / 6 - ((1 - x) + ((1 - x) * (1 - x) - (1 - x) * (1 - x) * (1 - x)) / 2); };
		return (float)(-s[0] * d + s[1] * mid(q) + s[2] * mid(p) - s[3] * c); } };
struct Chips : ymfm::ymfm_interface {
	ymfm::ym2151 ym; Oki oki; Stream sy, so; double ym_period = 64, oki_fast = 396, oki_slow = 495;
	uint64_t out_n = 0; double t = 0, timer[2] = { -1, -1 }, busy = 0, out_t = 0, out_step = (double)SND_CLOCK / SND_RATE; bool ym_run = true; int ct1 = 0; float ym_vol = 1, oki_vol = 1; bool irq = false;
	void (*on_ym)(int, int) = nullptr; void (*on_oki)(float) = nullptr; void (*on_out)(float) = nullptr;
	double x1 = 0, x2 = 0, y1 = 0, y2 = 0, b0, a1, a2;
	Chips() : ym(*this) { ym.reset(); sy.rate(0, ym_period); so.rate(0, oki_fast); double K = tan(M_PI * 20 / SND_RATE), Q = 0.7, d = K * K * Q + K + Q; b0 = Q / d; a1 = 2 * Q * (K * K - 1) / d; a2 = (K * K * Q - K + Q) / d; }
	virtual void ymfm_set_timer(uint32_t n, int32_t clocks) override { timer[n] = clocks < 0 ? -1 : t + clocks; }
	virtual void ymfm_update_irq(bool a) override { irq = a; }
	virtual void ymfm_set_busy_end(uint32_t c) override { busy = t + c; }
	virtual bool ymfm_is_busy() override { return t < busy; }
	virtual void ymfm_external_write(ymfm::access_class k, uint32_t, uint8_t d) override { if (k == ymfm::ACCESS_IO) ct1 = d & 1; }
	void out() { float v = 0.5f * (0.60f * ym_vol * sy.at(out_t) + 0.75f * oki_vol * ct1 * so.at(out_t));
		double y = b0 * (v - 2 * x1 + x2) - a1 * y1 - a2 * y2; x2 = x1; x1 = v; y2 = y1; y1 = y;             // no constant offset (20 Hz high-pass)
		out_t = ++out_n * out_step; if (on_out) on_out((float)y); }
	void to(double end) {                                                                                         // run both chips until this time
		for (;;) { double a = sy.next(), b = so.next(), e = a < b ? a : b; int w = a < b ? 0 : 1; if (out_t < e) e = out_t, w = 2; for (int i = 0; i < 2; i++) if (timer[i] >= 0 && timer[i] < e) e = timer[i], w = 3 + i;
			if (e > end) break; if (e > t) t = e;
			if (w == 0) { ymfm::ym2151::output_data o; ym.generate(&o); if (on_ym) on_ym(o.data[0], o.data[1]); sy.put((o.data[0] + o.data[1]) / 32768.0f); }
			else if (w == 1) { float v = oki.sample(); if (on_oki) on_oki(v); so.put(v); } else if (w == 2) out(); else { timer[w - 3] = -1; m_engine->engine_timer_expired(w - 3); } }
		t = end; }
	uint8_t ym_read(int a) { return ym.read(a); }
	void ym_write(int a, uint8_t v) { if (ym_run) ym.write(a, v); }
	void wrio(uint8_t v) { so.rate(t, v & 8 ? oki_fast : oki_slow); if (!(v & 4)) oki.reset(); bool r = v & 1; if (r != ym_run) { ym_run = r; if (r) ym.reset(); } }
	void mix(uint8_t v) { ym_vol = (v >> 1 & 7) / 7.0f; oki_vol = v & 1 ? 1.0f : 0.5f; }
	void reset() { ym.reset(); oki.reset(); ym_vol = oki_vol = 1; ct1 = 0; } };
