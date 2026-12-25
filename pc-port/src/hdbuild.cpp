// license:BSD-3-Clause
// The HD picture builder of the STUN_HD60 MAME patch (harddriv_v.cpp), for the PC port. The ROM holds the pictures as compressed streams (pointer table $BFE00) and their colours
// ($48068, $47406); each is unpacked, padded, enlarged 4x by Real-ESRGAN (a separate program, built into the packaged game) and brought to 3 x 5 times its size.
#include "hdbuild.h"
#include "extra.h"
#include "inside.h"
#include <SDL3/SDL.h>
#include <zlib.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <sys/resource.h>
#include <sys/stat.h>
#endif
namespace fs = std::filesystem; enum { SX = 3, SY = 5, PAD = 16 };
namespace {
uint32_t s60_palkey(const uint8_t (&ref)[256][3], const std::vector<uint8_t> &used) { uint32_t h = 2166136261u; for (uint8_t p : used) for (int c = 0; c < 3; c++) h = (h ^ ref[p][c]) * 16777619u; return h; }
std::vector<uint8_t> s60_used_pens(const std::vector<uint8_t> &pens) { bool u[256] = { false }; for (uint8_t p : pens) u[p] = true; std::vector<uint8_t> r; for (int i = 0; i < 256; i++) if (u[i]) r.push_back(uint8_t(i)); return r; }
struct s60_img { int stream, index, w, h, prio, pre = 1; bool dark; std::vector<uint8_t> px; uint8_t pal[256][3]; uint32_t key, palkey; std::vector<uint8_t> left, right; int lw, rw; };

uint32_t s60_fnv(const uint8_t *p, size_t n)
{
	uint32_t h = 2166136261u;
	for (size_t i = 0; i < n; i++) h = (h ^ p[i]) * 16777619u;
	return h;
}

// unpack one stream (see hdpack/stunbg.py for the format); returns false on a malformed stream
bool s60_unpack(const std::vector<uint8_t> &rom, uint32_t a, std::vector<uint8_t> &out)
{
	uint8_t t[16] = { 0 };
	if (a >= rom.size() || rom[a] != 0) return false;
	while (a < rom.size() && out.size() < 0x80000)
	{
		const uint8_t c = rom[a++], n = c & 0x3f;
		if (c & 0x80)
		{
			if (!n || a >= rom.size()) return false;
			const uint8_t b = rom[a++];
			for (int i = 0; i < n; i++)
			{
				if (c & 0x40) { out.push_back(t[b >> 4]); out.push_back(t[b & 15]); }
				else out.push_back(b);
			}
		}
		else if (c & 0x40)
		{
			if (!n) return true;
			for (int i = 0; i < n && a < rom.size(); i++, a++) { out.push_back(t[rom[a] >> 4]); out.push_back(t[rom[a] & 15]); }
		}
		else if (n)
			for (int i = 0; i < n && a < rom.size(); i++) out.push_back(rom[a++]);
		else
		{
			if (a + 16 > rom.size()) return false;
			std::memcpy(t, &rom[a], 16); a += 16;
		}
	}
	return false;
}

// unpack every image of stream n (GSP byte order); empty if the stream is not valid
std::vector<s60_img> s60_stream_images(const std::vector<uint8_t> &rom, int n)
{
	auto l32 = [&rom] (uint32_t a) { return a + 4 <= rom.size() ? (uint32_t(rom[a]) << 24) | (rom[a + 1] << 16) | (rom[a + 2] << 8) | rom[a + 3] : 0u; };
	std::vector<s60_img> ims;
	const uint32_t p = l32(0xbfe00 + 4 * n);
	std::vector<uint8_t> buf;
	if (!p || p >= rom.size() || !s60_unpack(rom, p, buf)) return ims;
	if (buf.size() & 1) buf.push_back(0);
	for (size_t i = 0; i + 1 < buf.size(); i += 2) std::swap(buf[i], buf[i + 1]);   // 68010 big-endian words -> GSP order
	for (size_t o = 0; o + 12 <= buf.size(); )
	{
		const int h = buf[o] | (buf[o + 1] << 8), w = buf[o + 2] | (buf[o + 3] << 8);
		if (w <= 0 || w > 1024 || h <= 0 || h > 512 || o + 12 + size_t(w) * h > buf.size()) break;
		s60_img im;
		im.stream = n; im.index = int(ims.size()); im.w = w; im.h = h; im.prio = 0;
		im.px.assign(buf.begin() + o + 12, buf.begin() + o + 12 + size_t(w) * h);
		std::memset(im.pal, 0, sizeof(im.pal));
		im.key = s60_fnv(im.px.data(), im.px.size());
		ims.push_back(std::move(im));
		o += 12 + size_t(w) * h;
	}
	for (size_t i = 0; i < ims.size(); i++)      // wrap-around neighbours (panoramas are drawn as image i next to image i+1)
	{
		const s60_img &l = ims[(i + ims.size() - 1) % ims.size()], &r = ims[(i + 1) % ims.size()];
		const bool same_h = l.h == ims[i].h && r.h == ims[i].h;
		ims[i].left = same_h ? l.px : ims[i].px; ims[i].lw = same_h ? l.w : ims[i].w;
		ims[i].right = same_h ? r.px : ims[i].px; ims[i].rw = same_h ? r.w : ims[i].w;
	}
	return ims;
}

// The header-less streams are whole screens the game copies straight into the frame buffer (no display-list blit):
// 512 pixels wide, 240, 208 or 32 rows. Seen on screen at row 0 (the HUD panel: row 208). Palettes, found by matching
// the live palette against the ROM: the level-1 base palette $44630 for everything, the title's own colours (pens
// 0-223) at $461F0, and the image palette $48068[n] (where there is one) from its first 16-pen block >= 200.
// prio: the title, HUD and course map go in the builder's first batch (seen within seconds of a first launch).
std::vector<s60_img> s60_fullscreen_images(const std::vector<uint8_t> &rom)
{
	auto l32 = [&rom] (uint32_t a) { return a + 4 <= rom.size() ? (uint32_t(rom[a]) << 24) | (rom[a + 1] << 16) | (rom[a + 2] << 8) | rom[a + 3] : 0u; };
	static const struct { int n, prio; } FS[] = { { 2, 0 }, { 1, 0 }, { 25, 0 }, { 3, 400 }, { 24, 400 }, { 26, 400 }, { 27, 400 }, { 28, 400 } };
	std::vector<s60_img> res;
	if (rom.size() < 0x47406 + 0x300) return res;
	for (const auto &e : FS)
	{
		const uint32_t p = l32(0xbfe00 + 4 * e.n);
		std::vector<uint8_t> buf;
		if (!p || p >= rom.size() || !s60_unpack(rom, p, buf)) continue;
		if (buf.size() & 1) buf.push_back(0);
		for (size_t i = 0; i + 1 < buf.size(); i += 2) std::swap(buf[i], buf[i + 1]);
		const int h = int(buf.size() / 512);
		if (buf.size() % 512 || (h != 240 && h != 208 && h != 32)) continue;   // not a whole-screen image
		s60_img im;
		im.stream = e.n; im.index = 0; im.w = 512; im.h = h; im.prio = e.prio;
		im.pre = 2;     // pixel-doubled before Real-ESRGAN: small lettering stays correct (direct: S -> 9 on the course map)
		im.px.assign(buf.begin(), buf.end());
		im.key = s60_fnv(im.px.data(), im.px.size());
		std::memcpy(im.pal, &rom[0x44630], 768);
		const std::vector<uint8_t> used = s60_used_pens(im.px);
		if (used.empty()) continue;
		if (e.n == 2) std::memcpy(im.pal, &rom[0x461f0], 224 * 3);
		const uint32_t ip = l32(0x48068 + 4 * e.n);
		// the image palette starts at the 16-pen block of its first pen >= 200 (s25: 224, s26-28: 208, s3: 240); lower
		// pens come from the base palette (s25's pen 29 is a flashing light)
		int p0 = 256;
		for (uint8_t q : used) if (q >= 200) { p0 = q & ~15; break; }
		if (ip && p0 < 256 && ip + (256 - p0) * 3 <= rom.size()) std::memcpy(im.pal[p0], &rom[ip], (256 - p0) * 3);
		im.palkey = s60_palkey(im.pal, used);
		size_t darkpx = 0;
		for (uint8_t q : im.px) darkpx += std::max({ im.pal[q][0], im.pal[q][1], im.pal[q][2] }) < 48;
		im.dark = darkpx * 2 > im.px.size();
		// padding for the upscaler: repeat the edge columns (these are not panoramas)
		im.lw = im.rw = 1;
		im.left.resize(h); im.right.resize(h);
		for (int y = 0; y < h; y++) { im.left[y] = im.px[y * 512]; im.right[y] = im.px[y * 512 + 511]; }
		res.push_back(std::move(im));
	}
	return res;
}

// Every background the game shows, with the palette it is shown with, in play order. Per level L (ROM tables):
// skyline = image $4CB1C[L], between-level screen = image $4CB36[L]; pens 240-255 come from the image's palette
// ($48068[n]: 16 RGB), pens 0-239 from the level's base palette ($47406[L]: 256 RGB, routine $0296AA).
std::vector<s60_img> s60_find_images(const std::vector<uint8_t> &rom)
{
	auto l32 = [&rom] (uint32_t a) { return a + 4 <= rom.size() ? (uint32_t(rom[a]) << 24) | (rom[a + 1] << 16) | (rom[a + 2] << 8) | rom[a + 3] : 0u; };
	std::vector<s60_img> res;
	std::vector<uint64_t> seen;
	// skylines first (play order), then the level-start screens, then any other image that uses only its own
	// 16 colours (attract mode, ending)
	for (int pass = 0; pass < 3; pass++)
		for (int L = 0; L < (pass == 2 ? 127 : 26); L++)
		{
			const int n = pass == 2 ? L + 1 : rom[(pass ? 0x4cb36 : 0x4cb1c) + L];
			const uint32_t ip = l32(0x48068 + 4 * n), lp = l32(0x47406 + 4 * (pass == 2 ? 0 : L));
			if (n <= 0 || n >= 128 || !ip || ip + 48 > rom.size() || !lp || lp + 768 > rom.size()) continue;
			for (s60_img &im : s60_stream_images(rom, n))
			{
				std::memcpy(im.pal, &rom[lp], 768);
				std::memcpy(im.pal[240], &rom[ip], 48);
				const std::vector<uint8_t> used = s60_used_pens(im.px);
				if (used.empty() || (pass != 1 && used.front() < 240)) continue;   // skylines use only their own 16 colours
				if (used.front() >= 240) std::memset(im.pal, 0, 240 * 3);          // (so one variant serves every level)
				im.palkey = s60_palkey(im.pal, used);
				// dark images (night city, galaxy): the detail is small points of light, which the general model wipes
				// out; the anime-video model keeps them (compared on the night city)
				size_t darkpx = 0;
				for (uint8_t p : im.px) darkpx += std::max({ im.pal[p][0], im.pal[p][1], im.pal[p][2] }) < 48;
				im.dark = darkpx * 2 > im.px.size();
				const uint64_t id = (uint64_t(im.key) << 32) | im.palkey;
				if (std::find(seen.begin(), seen.end(), id) != seen.end()) continue;
				seen.push_back(id);
				im.prio = pass * 100 + L;
				res.push_back(std::move(im));
			}
		}
	return res;
}

// separable Lanczos-3 resample of an RGB float image (PIL-style: the kernel widens when shrinking)
void s60_resample(const std::vector<float> &src, int sw, int sh, std::vector<float> &dst, int dw, int dh)
{
	auto pass = [] (const std::vector<float> &in, int iw, int ih, int ow, bool horiz) {
		const int inlen = horiz ? iw : ih, outlen = ow, other = horiz ? ih : iw;
		const double scale = double(inlen) / outlen, fs = std::max(scale, 1.0), support = 3.0 * fs;
		std::vector<float> out(size_t(horiz ? ow * ih : iw * ow) * 3);
		auto lanczos = [] (double x) { x = std::fabs(x); if (x < 1e-9) return 1.0; if (x >= 3.0) return 0.0;
			const double px = 3.14159265358979323846 * x; return 3.0 * std::sin(px) * std::sin(px / 3.0) / (px * px); };
		for (int o = 0; o < outlen; o++)
		{
			const double c = (o + 0.5) * scale;
			const int i0 = std::max(int(std::floor(c - support)), 0), i1 = std::min(int(std::ceil(c + support)), inlen - 1);
			std::vector<double> wts; double sum = 0;
			for (int i = i0; i <= i1; i++) { const double w = lanczos((i + 0.5 - c) / fs); wts.push_back(w); sum += w; }
			for (int q = 0; q < other; q++)
				for (int ch = 0; ch < 3; ch++)
				{
					double acc = 0;
					for (int i = i0; i <= i1; i++)
					{
						const size_t si = horiz ? (size_t(q) * iw + i) : (size_t(i) * iw + q);
						acc += in[si * 3 + ch] * wts[i - i0];
					}
					const size_t di = horiz ? (size_t(q) * ow + o) : (size_t(o) * iw + q);
					out[di * 3 + ch] = float(acc / sum);
				}
		}
		return out;
	};
	std::vector<float> tmp = pass(src, sw, sh, dw, true);
	dst = pass(tmp, dw, sh, dh, false);
}


std::atomic<bool> stop, busy; std::atomic<int> done, total; std::thread th; std::mutex mx;
#ifdef _WIN32
HANDLE child;
#else
SDL_Process *child;
#endif
fs::path U(const std::string &s) { return fs::path(std::u8string(s.begin(), s.end())); }
std::string N(const fs::path &p) { auto s = p.u8string(); return std::string(s.begin(), s.end()); }

// The upscaler and its models are packed into the game (tools/build_public.sh): name length, name, unpacked size, packed size, zlib data
bool unpack_tools(const fs::path &dir) {
	std::error_code ec; fs::create_directories(dir / "models", ec); const uint8_t *p = inside_tools, *e = p + inside_tools_n; if (p == e) return false; auto u32 = [&] { uint32_t v; memcpy(&v, p, 4); p += 4; return v; };
	while (p + 4 < e && !stop) { uint32_t nl = u32(); std::string name((const char *)p, nl); p += nl; uint32_t n = u32(), c = u32(); const uint8_t *d = p; p += c; fs::path f = dir / U(name); if (fs::file_size(f, ec) == n && !ec) continue;
		std::vector<uint8_t> b(n); uLongf k = n; if (uncompress(b.data(), &k, d, c) != Z_OK || k != n) return false; fs::create_directories(f.parent_path(), ec); fs::path t = f; t += ".tmp"; { std::ofstream o(t, std::ios::binary); o.write((const char *)b.data(), n); if (!o) return false; } fs::rename(t, f, ec); if (ec) return false;
#ifndef _WIN32
		chmod(f.c_str(), 0755);
#endif
	} return !stop; }
bool run(const fs::path &dir, const char *model, const fs::path &in, const fs::path &out, const fs::path &log) {
#ifdef _WIN32
	std::wstring cmd = L"\"" + (dir / "realesrgan-ncnn-vulkan.exe").wstring() + L"\" -i \"" + in.wstring() + L"\" -o \"" + out.wstring() + L"\" -n " + fs::path(model).wstring() + L" -s 4 -m \"" + (dir / "models").wstring() + L"\"";
	STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi; si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
	{ std::lock_guard<std::mutex> g(mx); if (stop || !CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, BELOW_NORMAL_PRIORITY_CLASS | CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return false; child = pi.hProcess; }
	WaitForSingleObject(pi.hProcess, INFINITE); DWORD code = 1; GetExitCodeProcess(pi.hProcess, &code); std::lock_guard<std::mutex> g(mx); child = 0; CloseHandle(pi.hThread); CloseHandle(pi.hProcess); return code == 0;
#else
	std::string exe = N(dir / "realesrgan-ncnn-vulkan"), i = N(in), o = N(out), m = N(dir / "models"); const char *arg[] = { "nice", "-n", "19", exe.c_str(), "-i", i.c_str(), "-o", o.c_str(), "-n", model, "-s", "4", "-m", m.c_str(), nullptr };
	SDL_Environment *env = SDL_CreateEnvironment(true); const char *old = SDL_GetEnvironmentVariable(env, "LD_LIBRARY_PATH"); SDL_SetEnvironmentVariable(env, "LD_LIBRARY_PATH", ((old && *old ? std::string(old) + ":" : "") + N(dir / "lib")).c_str(), true);
	SDL_IOStream *lf = SDL_IOFromFile(N(log).c_str(), "w"); SDL_PropertiesID pr = SDL_CreateProperties(); SDL_SetPointerProperty(pr, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)arg); SDL_SetPointerProperty(pr, SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER, env);
	if (lf) { SDL_SetNumberProperty(pr, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_REDIRECT); SDL_SetPointerProperty(pr, SDL_PROP_PROCESS_CREATE_STDERR_POINTER, lf); } SDL_Process *p; { std::lock_guard<std::mutex> g(mx); p = child = stop ? nullptr : SDL_CreateProcessWithProperties(pr); }
	int code = 1; if (p) SDL_WaitProcess(p, true, &code); { std::lock_guard<std::mutex> g(mx); child = nullptr; if (p) SDL_DestroyProcess(p); } SDL_DestroyProperties(pr); SDL_DestroyEnvironment(env); if (lf) SDL_CloseIO(lf); return p && code == 0;
#endif
}
bool write_png(const fs::path &path, const s60_img &im) {
	const int W = im.w + 2 * PAD, H = im.h + 2 * PAD, k = im.pre; SDL_Surface *s = SDL_CreateSurface(W * k, H * k, SDL_PIXELFORMAT_RGB24); if (!s) return false;
	for (int Y = 0; Y < H * k; Y++) for (int X = 0; X < W * k; X++) { const int y = Y / k, x = X / k, sy = std::clamp(y - PAD, 0, im.h - 1), sx = x - PAD;
		const uint8_t p = sx < 0 ? im.left[sy * im.lw + std::max(im.lw + sx, 0)] : sx >= im.w ? im.right[sy * im.rw + std::min(sx - im.w, im.rw - 1)] : im.px[sy * im.w + sx]; memcpy((uint8_t *)s->pixels + Y * s->pitch + X * 3, im.pal[p], 3); }
	bool ok = SDL_SavePNG(s, N(path).c_str()); SDL_DestroySurface(s); return ok; }
// the finished picture as a pack file (format: hd.cpp, s60_read_bg)
std::vector<uint8_t> pack_file(const s60_img &im, const fs::path &png) {
	SDL_Surface *a = SDL_LoadPNG(N(png).c_str()), *s = a ? SDL_ConvertSurface(a, SDL_PIXELFORMAT_RGB24) : nullptr; SDL_DestroySurface(a); const int W = im.w + 2 * PAD, H = im.h + 2 * PAD, UW = 4 * im.pre * W, UH = 4 * im.pre * H; if (!s || s->w != UW || s->h != UH) { SDL_DestroySurface(s); return {}; }
	std::vector<float> src(size_t(UW) * UH * 3), dst; for (int y = 0; y < UH; y++) { const uint8_t *l = (uint8_t *)s->pixels + y * s->pitch; for (int x = 0; x < UW * 3; x++) src[size_t(y) * UW * 3 + x] = l[x]; } SDL_DestroySurface(s); s60_resample(src, UW, UH, dst, W * SX, H * SY);
	const int IW = im.w * SX, IH = im.h * SY; const size_t n = size_t(IW) * IH; std::vector<uint8_t> raw(n * 4);
	for (int y = 0; y < IH; y++) for (int x = 0; x < IW; x++) { const float *c = &dst[(size_t(y + PAD * SY) * W * SX + x + PAD * SX) * 3]; const size_t i = size_t(y) * IW + x; for (int k = 0; k < 3; k++) raw[k * n + i] = uint8_t(std::clamp(int(std::lround(c[k])), 0, 255)); raw[3 * n + i] = im.px[(y / SY) * im.w + x / SX]; }
	uLongf cl = compressBound(raw.size()); std::vector<uint8_t> o(8 + 4 + 8 + 768 + 4 + cl); const uint16_t hdr[4] = { (uint16_t)im.w, (uint16_t)im.h, SX, SY }; memcpy(&o[0], "S60BG04", 8); memcpy(&o[8], &im.key, 4); memcpy(&o[12], hdr, 8); memcpy(&o[20], im.pal, 768);
	if (compress2(&o[792], &cl, raw.data(), raw.size(), 6) != Z_OK) return {}; const uint32_t c32 = cl; memcpy(&o[788], &c32, 4); o.resize(792 + cl); return o; }
void builder(std::vector<uint8_t> rom, fs::path own) {
#ifdef _WIN32
	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
#else
	setpriority(PRIO_PROCESS, 0, 19);                                     // Linux: only this thread
#endif
	const auto t0 = std::chrono::steady_clock::now(); auto secs = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
	std::vector<s60_img> todo; { auto full = s60_fullscreen_images(rom), bgs = s60_find_images(rom); auto add = [&] (std::vector<s60_img> &v, int which) { for (auto &i : v) if ((which == 1 || (which == 0) == (i.prio == 0)) && !hd_have(i.key, i.palkey)) todo.push_back(i); }; add(full, 0); add(bgs, 1); add(full, 2); }     // title, HUD, map and the first sky come first
	std::error_code ec; const fs::path pack = own / "hdpack", work = pack / "_work", tools = own / "realesrgan"; if (todo.empty()) { busy = false; return; }
	total = (int)todo.size(); fs::create_directories(pack, ec); fprintf(stderr, "making %d HD pictures\n", (int)total);
	bool ok = unpack_tools(tools); size_t first = 0; while (first < todo.size() && todo[first].prio == todo[0].prio) first++; std::stable_sort(todo.begin() + first, todo.end(), [] (const s60_img &a, const s60_img &b) { return a.dark < b.dark; });
	for (size_t b0 = 0; ok && !stop && b0 < todo.size(); ) { size_t b1 = b0 + 1; while (b1 < todo.size() && todo[b1].dark == todo[b0].dark && (b0 >= first || b1 < first)) b1++;       // one start of the upscaler per group (it needs seconds to load a model)
		fs::remove_all(work, ec); fs::create_directories(work / "in", ec); fs::create_directories(work / "out", ec); for (size_t i = b0; i < b1; i++) write_png(work / "in" / (std::to_string(i) + ".png"), todo[i]);
		ok = run(tools, todo[b0].dark ? "realesr-animevideov3" : "realesrgan-x4plus", work / "in", work / "out", own / "hdpictures.log");
		for (size_t i = b0; i < b1 && ok && !stop; i++) { const s60_img &im = todo[i]; auto f = pack_file(im, work / "out" / (std::to_string(i) + ".png")); if (f.empty()) { ok = false; break; } char n[60]; snprintf(n, sizeof n, "s%02d_%d_%08x.s60bg", im.stream, im.index, im.palkey);
			fs::path t = pack / (std::string(n) + ".tmp"); bool w; { std::ofstream o(t, std::ios::binary); o.write((const char *)f.data(), f.size()); w = (bool)o; } if (w) fs::rename(t, pack / n, ec); else fs::remove(t, ec); hd_give(f.data(), f.size()); done++; if (SDL_getenv("HDLOG")) fprintf(stderr, "HD picture %d/%d %s %.1f s\n", (int)done, (int)total, n, secs()); }
		b0 = b1; }
	fs::remove_all(work, ec); if (ok && !stop) fs::remove_all(tools, ec);       // (not needed any more)
	if (!stop) fprintf(stderr, ok ? "HD pictures finished: %d of %d in %.0f s\n" : "HD pictures: stopped after %d of %d (%.0f s), the original ones stay. This needs a graphics card with Vulkan, see hdpictures.log\n", (int)done, (int)total, secs()); busy = false; }
}
extern "C" void hdbuild_start(const unsigned char *main_rom, const char *own) { if (!inside_tools_n || busy || !own[0]) return; busy = true; th = std::thread(builder, std::vector<uint8_t>(main_rom, main_rom + 0xc0000), U(own)); }
extern "C" int hdbuild_status(int *d, int *t) { *d = done; *t = total; return busy && total; }
extern "C" void hdbuild_stop(void) { if (!th.joinable()) return; { std::lock_guard<std::mutex> g(mx); stop = true;
#ifdef _WIN32
	if (child) TerminateProcess(child, 1);
#else
	if (child) SDL_KillProcess(child, true);
#endif
	} th.join(); }
