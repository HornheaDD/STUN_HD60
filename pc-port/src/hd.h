// Types shared by the HD renderer (hd.cpp) and the in-between frames (interp.cpp).
#pragma once
#include <cstdint>
#include <memory>
#include <vector>
extern "C" {
#include "gsp.h"
}
#include "extra.h"
	struct s60hd_poly { uint16_t flags; uint8_t pen; int y0; std::vector<int64_t> l, r;
		uint8_t outline = 0, left_only = 0; std::vector<int> vy, lxi, rxi; std::vector<double> lxf, rxf;
		// flag bit 12: scaled sprite (GSP FFF48FC0): source image srcw x srch pens (0 = transparent) stretched over the
		// screen rectangle dx0.., dy0.. (list y) of dw x dh pixels with 16.16 steps hstep / vstep
		uint8_t sprite = 0; int dx0 = 0, dy0 = 0, dw = 0, dh = 0; uint16_t srcw = 0, srch = 0; uint32_t hstep = 0, vstep = 0;
		std::vector<uint8_t> spix; };
	struct s60hd_blit { int16_t x, y; uint16_t flags; uint32_t addr; uint16_t w, h; uint32_t key; };
	struct s60hd_list { std::vector<s60hd_poly> polys; std::vector<s60hd_blit> blits; uint16_t gflags = 0; };
struct Rec;
struct HdRec { Rec *r; HdRec(); ~HdRec(); HdRec(const HdRec &) = delete; std::shared_ptr<s60hd_list> shown(); bool flipped(); };
// the frame to show: palette indexes, colours, and the display list it was drawn from
struct OutFrame { uint16_t pens[512 * 240]; uint32_t pal[2048]; int h = 228, bank = 0; std::shared_ptr<s60hd_list> list;
	bool wide = false; uint16_t side[2][512 * 240]; std::shared_ptr<s60hd_list> slist[2]; };   // left / right view, shifted by WIDE
extern OutFrame it_out;
