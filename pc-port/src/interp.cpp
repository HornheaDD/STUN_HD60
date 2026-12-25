// In-between frames: the game moves its 3D world 20 times a second; this draws two extra pictures per step with the camera and
// all moving objects placed 1/3 and 2/3 of the way to the next step (which the game has already prepared by then).
// The real machine is never touched: the 3D program and the drawing program run again on copies of their state.
// C++ version of scripts/stunrun-interp60.lua from STUN_HD60 (same matching rules, model morph and picture glide).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <unordered_map>
#include <future>
#include "hd.h"
#define divs dsp_divs
extern "C" {
#include "dsp.h"
u32 gsp_mem_r(Gsp *, u32); void gsp_mem_w(Gsp *, u32, u32);
extern Dsp *board_dsp(void);
}
#undef divs
namespace {
struct Word { u16 a, v; u32 pc, obj; };
struct GState { int a, b; double f; int id; };
struct Job { std::unique_ptr<Dsp> pre; std::vector<std::vector<Word>> seg; std::map<u32, int> ids; std::map<u32, GState> gph; bool released = false, done = false; long n = 0; };
typedef std::shared_ptr<Job> JobP;
struct Cycle { std::unique_ptr<Gsp> snap; int line; u32 mb, words; JobP A, B; };
struct Pic { bool ok = false; std::shared_ptr<s60hd_list> list; u16 pens[512 * 240]; };

std::deque<JobP> jobs; JobP rec, refill; long jobcount;
struct Pub { u32 words = 0; JobP A, B; } pub[2];
std::shared_ptr<Cycle> pending, shown, scanned, prev_scanned; long flips, scan_flip, prev_flip = -1; int phase;
std::vector<u16> simrom; int cur_n;

bool is_pos(u32 pc) { switch (pc) { case 0x2E33C: case 0x2E346: case 0x2E350: case 0x2E244: case 0x2E24A: case 0x2E250: case 0x2E162: case 0x2E16C: case 0x2E176: case 0x2DECC: case 0x2DED6: case 0x2DEE0: return true; } return false; }
bool is_mat(u32 pc) { return pc >= 0x22DDE && pc <= 0x22DE6; }

// ---- model morph: flipbook models (tunnel gates, bursts, the bird, the star, the drip) blend from one stage to the next
typedef std::array<double, 3> V3;
struct Face { int c, n; std::vector<int> idx; };
struct Model { std::vector<V3> v; int nvert; std::vector<Face> faces; };
struct Pair { int ca, cb; std::vector<V3> P, Q; V3 na, nb; std::vector<int> key; int fade = 0; };
const int BUF = 0x25000, SLOT = 0x400;
struct Seq { char kind; std::vector<int> ids; bool loop; };
const std::vector<Seq> SEQ = { { 'g', { 0xCC, 0xCD, 0xCE, 0xCF, 0xD0, 0xD1, 0xD2, 0xD3 }, false }, { 's', { 0xE6, 0xE8, 0xEA, 0xEC }, false }, { 'r', { 0x124, 0x125, 0x126, 0x127, 0x128, 0x129 }, true },
	{ 'r', { 0xFB, 0xFC }, true }, { 'r', { 0x12A, 0x12B, 0x12C }, false } };
std::map<std::pair<int, int>, std::vector<Pair>> pairs; std::map<int, u16> orig; std::map<int, int> slot; bool morph_on;
int rw(u32 i) { return i < simrom.size() ? simrom[i] : 0xffff; }
int sw(int v) { return (int16_t)v; }
double dist(const V3 &a, const V3 &b) { return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2])); }
bool load_model(int id, Model &m) {
	u32 a = rw(id) * 4; int n = rw(a); m.nvert = rw(a + 1); if (n < 2 || n > 400 || m.nvert + rw(a + 2) != n) return false;
	for (int i = 0; i < n; i++) m.v.push_back({ (double)sw(rw(a + 3 + 3 * i)), (double)sw(rw(a + 4 + 3 * i)), (double)sw(rw(a + 5 + 3 * i)) });
	u32 base = a & ~0xffffu, q = base + rw(a + 3 + 3 * n);
	while (rw(q)) { if (m.faces.size() >= 200) return false; u32 r = base + rw(q); Face f; f.c = rw(q + 1); q += 2; f.n = rw(r++); if (f.n < 1 || f.n > n) return false;
		while (rw(r) != 0xffff) { int i = rw(r++); if (i < 1 || i > m.nvert || f.idx.size() >= 40) return false; f.idx.push_back(i); }
		if (f.idx.size() < 3) return false; m.faces.push_back(f); }
	return true; }
typedef std::vector<V3> Poly;
double pang(const Poly &p) { double x = 0, y = 0; for (auto &q : p) x += q[0], y += q[1]; return std::atan2(y / p.size() - 1561, x / p.size()); }
double parea(const Poly &p) { double s = 0; for (size_t i = 0; i < p.size(); i++) { auto &a = p[i], &b = p[(i + 1) % p.size()]; s += a[0] * b[1] - b[0] * a[1]; } return s; }
void pads(const Poly &P, int N, std::vector<Poly> &out) {      // every way to add points on the edges of P
	int n = P.size(); std::vector<int> cnt(n);
	std::function<void(int, int)> go = [&] (int i, int left) {
		if (i == n) { if (left) return; Poly o; for (int k = 0; k < n; k++) { auto &a = P[k], &b = P[(k + 1) % n]; o.push_back(a); for (int j = 1; j <= cnt[k]; j++) { double t = double(j) / (cnt[k] + 1); o.push_back({ a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, 0 }); } } out.push_back(o); return; }
		for (int c = 0; c <= left; c++) { cnt[i] = c; go(i + 1, left - c); } };
	go(0, N - n); }
void align2(Poly P, Poly Q, Poly &bp, Poly &bq) {
	int N = std::max(P.size(), Q.size()); if ((parea(P) > 0) != (parea(Q) > 0)) std::reverse(Q.begin(), Q.end());
	std::vector<Poly> pp, qq; pads(P, N, pp); pads(Q, N, qq); double best = 1e300;
	for (auto &a : pp) for (auto &b : qq) for (int r = 0; r < N; r++) { double c = 0; for (int i = 0; i < N && c < best; i++) { auto &x = a[i], &y = b[(i + r) % N]; c += (x[0] - y[0]) * (x[0] - y[0]) + (x[1] - y[1]) * (x[1] - y[1]); }
		if (c < best) { best = c; bp = a; bq.resize(N); for (int i = 0; i < N; i++) bq[i] = b[(i + r) % N]; } } }
bool gate_pairs(const Model &ma, const Model &mb, std::vector<Pair> &out) {
	struct Bl { int c; Poly p; }; auto blades = [] (const Model &m, std::vector<Bl> &o) { for (auto &f : m.faces) { Bl b; b.c = f.c; for (int i : f.idx) { if (m.v[i - 1][2] != 0) return false; b.p.push_back({ m.v[i - 1][0], m.v[i - 1][1], 0 }); } if (b.p.size() > 12) return false; o.push_back(b); }
		std::sort(o.begin(), o.end(), [] (const Bl &x, const Bl &y) { return pang(x.p) < pang(y.p); }); return o.size() == 8; };
	std::vector<Bl> A, B; if (!blades(ma, A) || !blades(mb, B)) return false; double best = 1e300; int bs = 0;
	for (int s = 0; s < 8; s++) { double c = 0; for (int i = 0; i < 8; i++) { auto &g = B[(i + s) % 8]; double d = std::fmod(pang(A[i].p) - pang(g.p) + 5 * M_PI, 2 * M_PI) - M_PI; c += std::fabs(d) + (g.c != A[i].c ? 100 : 0); } if (c < best) best = c, bs = s; }
	for (int i = 0; i < 8; i++) { Pair p; p.ca = p.cb = A[i].c; p.na = p.nb = { 0, 0, -16384 }; align2(A[i].p, B[(i + bs) % 8].p, p.P, p.Q); out.push_back(p); }
	return true; }
struct FD { int c; std::vector<int> idx; Poly p; V3 cen, dir, nrm, nu; std::vector<double> el; };
std::vector<FD> fdesc(const Model &m) {
	std::vector<FD> o; for (auto &f : m.faces) { FD d; d.c = f.c; d.idx = f.idx; d.cen = { 0, 0, 0 }; for (int i : f.idx) d.p.push_back(m.v[i - 1]); for (auto &q : d.p) for (int k = 0; k < 3; k++) d.cen[k] += q[k] / d.p.size();
		auto unit = [] (V3 v) { double l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (!l) l = 1; return V3{ v[0] / l, v[1] / l, v[2] / l }; };
		d.dir = unit(d.cen); d.nrm = m.v[f.n - 1]; d.nu = unit(d.nrm); for (size_t i = 0; i < d.p.size(); i++) d.el.push_back(dist(d.p[i], d.p[(i + 1) % d.p.size()])); std::sort(d.el.begin(), d.el.end()); o.push_back(d); }
	return o; }
double dot(const V3 &a, const V3 &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
double fcost(const FD &f, const FD &g, char kind) {
	double side = (1 - dot(f.nu, g.nu)) * 400; if (kind == 's') return side + (1 - dot(f.dir, g.dir)) * 4000 + (f.p.size() == g.p.size() ? 0 : 500);
	double shape = 400; if (f.el.size() == g.el.size()) { shape = 0; for (size_t i = 0; i < f.el.size(); i++) shape += std::fabs(f.el[i] - g.el[i]); }
	return side + shape + (f.c == g.c ? 0 : 600) + dist(f.cen, g.cen) * 0.5; }
std::vector<int> hungarian(const std::vector<std::vector<double>> &C, int n) {
	std::vector<double> u(n + 1), v(n + 1); std::vector<int> p(n + 1), way(n + 1), r(n + 1);
	for (int i = 1; i <= n; i++) { p[0] = i; int j0 = 0; std::vector<double> mv(n + 1, 1e300); std::vector<char> used(n + 1);
		do { used[j0] = 1; int i0 = p[j0], j1 = 0; double delta = 1e300; for (int j = 1; j <= n; j++) if (!used[j]) { double c = C[i0][j] - u[i0] - v[j]; if (c < mv[j]) mv[j] = c, way[j] = j0; if (mv[j] < delta) delta = mv[j], j1 = j; }
			for (int j = 0; j <= n; j++) if (used[j]) u[p[j]] += delta, v[j] -= delta; else mv[j] -= delta; j0 = j1; } while (p[j0]);
		do { int j1 = way[j0]; p[j0] = p[j1]; j0 = j1; } while (j0); }
	for (int j = 1; j <= n; j++) r[p[j]] = j; return r; }
void gen_pairs(const Model &ma, const Model &mb, char kind, std::vector<Pair> &out) {
	const double UNM = 3000; auto A = fdesc(ma), B = fdesc(mb); int n = std::max(A.size(), B.size()); std::vector<std::vector<double>> C(n + 1, std::vector<double>(n + 1, UNM));
	for (size_t i = 0; i < A.size(); i++) for (size_t j = 0; j < B.size(); j++) C[i + 1][j + 1] = std::min(fcost(A[i], B[j], kind), UNM);
	auto as = hungarian(C, n); auto shrink = [&] (const FD &f, bool gone) { Pair p; p.ca = p.cb = f.c; p.na = p.nb = f.nrm; p.fade = gone ? 1 : 2; for (auto &q : f.p) { p.P.push_back(gone ? q : f.cen); p.Q.push_back(gone ? f.cen : q); } out.push_back(p); };
	for (int i = 1; i <= n; i++) { const FD *a = i <= (int)A.size() ? &A[i - 1] : 0, *b = as[i] <= (int)B.size() ? &B[as[i] - 1] : 0;
		if (a && b && a->p.size() == b->p.size() && C[i][as[i]] < UNM) { int m = a->p.size(), br = 0; double best = 1e300;
			for (int r = 0; r < m; r++) { double c = 0; for (int k = 0; k < m; k++) { V3 x = a->p[k], y = b->p[(k + r) % m]; for (int q = 0; q < 3; q++) x[q] -= a->cen[q], y[q] -= b->cen[q]; c += dist(x, y); } if (c < best) best = c, br = r; }
			Pair p; p.ca = a->c; p.cb = b->c; p.na = a->nrm; p.nb = b->nrm; for (int k = 0; k < m; k++) { int kb = (k + br) % m; p.P.push_back(a->p[k]); p.Q.push_back(b->p[kb]); p.key.push_back(a->idx[k] * 1024 + b->idx[kb]); } out.push_back(p); }
		else { if (a) shrink(*a, true); if (b) shrink(*b, false); } } }
void morph_init() {
	int ns = 0; for (auto &s : SEQ) { std::map<int, Model> ms; bool ok = true; for (int id : s.ids) if (!load_model(id, ms[id])) ok = false; if (!ok) continue;
		std::vector<std::pair<int, int>> links; for (size_t k = 0; k + 1 < s.ids.size(); k++) links.push_back({ s.ids[k], s.ids[k + 1] }); if (s.loop) links.push_back({ s.ids.back(), s.ids[0] });
		std::map<std::pair<int, int>, std::vector<Pair>> t; for (auto &l : links) { auto &o = t[l]; if (s.kind == 'g') { if (!gate_pairs(ms[l.first], ms[l.second], o)) { ok = false; break; } } else gen_pairs(ms[l.first], ms[l.second], s.kind, o); }
		if (!ok) continue; for (auto &x : t) pairs[x.first] = x.second; for (int id : s.ids) orig[id] = rw(id), slot[id] = ns++; }
	morph_on = ns > 0 && BUF + SLOT * ns <= 0x30000; for (int i = BUF; morph_on && i < BUF + SLOT * ns; i++) if (rw(i)) morph_on = false;
	if (getenv("NOMORPH")) morph_on = false; }
const std::vector<Pair> *find_pairs(int a, int b, double &f) { auto i = pairs.find({ a, b }); if (i != pairs.end()) return &i->second; i = pairs.find({ b, a }); if (i == pairs.end()) return 0; f = 1 - f; return &i->second; }
int morph_write(int id, int a, int b, double g) {
	const std::vector<Pair> *prs = find_pairs(a, b, g); if (!prs) return 0; int B = BUF + SLOT * slot[id]; auto rd = [] (double x) { return (int)std::floor(x + 0.5); };
	struct F { int col; std::vector<int> idx; std::array<int, 3> n; }; std::vector<std::array<int, 3>> verts; std::vector<F> faces; std::unordered_map<int, int> vk; size_t extra = 0;
	for (auto &p : *prs) { double s = p.fade == 1 ? 1 - g : p.fade == 2 ? g : 1; if (s < 0.15) continue; F f;
		for (size_t k = 0; k < p.P.size(); k++) { if (!p.key.empty() && vk.count(p.key[k])) { f.idx.push_back(vk[p.key[k]]); continue; } std::array<int, 3> v; for (int q = 0; q < 3; q++) v[q] = rd(p.P[k][q] + (p.Q[k][q] - p.P[k][q]) * g); verts.push_back(v); f.idx.push_back(verts.size()); if (!p.key.empty()) vk[p.key[k]] = verts.size(); }
		V3 n; for (int q = 0; q < 3; q++) n[q] = p.na[q] + (p.nb[q] - p.na[q]) * g; double l = std::sqrt(dot(n, n)); if (l < 1000) n = p.na, l = 16384; for (int q = 0; q < 3; q++) f.n[q] = rd(n[q] * 16384 / l); f.col = g < 0.5 ? p.ca : p.cb; extra += f.idx.size() + 2; faces.push_back(f); }
	int nv = verts.size(), n = nv + faces.size(); if (faces.empty() || 4 + 3 * n + 2 * faces.size() + 2 + extra > (size_t)SLOT) return 0;
	std::vector<int> w = { n, nv, (int)faces.size() }; for (auto &v : verts) for (int q : v) w.push_back(q); for (auto &f : faces) for (int q : f.n) w.push_back(q);
	int L0 = B + w.size() + 1; w.push_back(L0); int fa = L0 + 2 * faces.size() + 2; for (auto &f : faces) { w.push_back(fa); w.push_back(f.col); fa += f.idx.size() + 2; } w.push_back(0); w.push_back(0);
	for (size_t k = 0; k < faces.size(); k++) { w.push_back(nv + k + 1); for (int i : faces[k].idx) w.push_back(i); w.push_back(0xffff); }
	for (size_t i = 0; i < w.size(); i++) simrom[B + i] = w[i]; return B; }
struct Track { int id, prev; long since, last; int d; }; std::map<u32, Track> track;
void morph_job(Job &J) {
	if (!morph_on) return; long jc = J.n;
	for (auto &o : J.ids) { auto it = track.find(o.first); if (it == track.end()) { track[o.first] = { o.second, 0, jc, jc, 1 }; continue; }
		Track &t = it->second; if (o.second != t.id) { double z = 0; bool link = find_pairs(t.id, o.second, z); t.d = std::max(1L, std::min(t.prev ? 8L : 2L, jc - t.since)); t.prev = link ? t.id : 0; t.id = o.second; t.since = jc; } t.last = jc; }
	for (auto it = track.begin(); it != track.end(); ) { Track &t = it->second; if (jc - t.last > 50) { it = track.erase(it); continue; }
		if (orig.count(t.id) && jc - t.last <= 3) { double f = t.prev ? std::min(1.0, double(jc - t.since + 1) / t.d) : 1; J.gph[it->first] = { t.prev ? t.prev : t.id, t.id, f, t.id }; } ++it; } }
void morph_apply(const Job &A, const Job *B, double t) {
	if (!morph_on) return; for (auto &o : orig) simrom[o.first] = o.second;
	for (auto &x : A.gph) { GState s = x.second; if (B) { auto i = B->gph.find(x.first); if (i != B->gph.end()) { const GState &a = x.second, &b = i->second;
			if (b.a == a.a && b.b == a.b) s.f = a.f + (b.f - a.f) * t; else if (b.a == a.b && b.b != a.b) { double u = t * ((1 - a.f) + b.f); if (u <= 1 - a.f) s.f = a.f + u; else { s.a = b.a; s.b = b.b; s.f = u - (1 - a.f); } } } }
		if (s.f < 0.995 && s.a != s.b) { if (s.f < 0.005) simrom[s.id] = orig.count(s.a) ? orig[s.a] : orig[s.id]; else if (int w = morph_write(s.id, s.a, s.b, s.f)) simrom[s.id] = w / 4; } } }

// ---- a job with everything that moves placed at t between job A and job B
std::vector<std::vector<Word>> lerp(const Job &A, const Job *B, double t) {
	if (!B || t == 0) return A.seg; std::unordered_map<u16, u16> bv; std::unordered_map<u32, std::vector<u16>> bo; std::unordered_map<u32, size_t> cnt;
	for (auto &s : B->seg) for (auto &w : s) { bv[w.a] = w.v; if (w.obj) bo[w.obj].push_back(w.v); }
	auto mix32 = [t] (u32 a, u32 b) { return (u32)(int64_t)std::floor((int32_t)a + ((double)(int32_t)b - (int32_t)a) * t + 0.5); }; auto mix16 = [t] (u16 a, u16 b) { return (u16)(int)std::floor((int16_t)a + ((double)(int16_t)b - (int16_t)a) * t + 0.5); };
	auto out = A.seg;
	for (auto &s : out) for (size_t i = 0; i < s.size(); i++) { Word &w = s[i]; bool two = is_pos(w.pc) && i + 1 < s.size() && s[i + 1].a == w.a + 1 && s[i + 1].obj == w.obj; u32 v = two ? (u32)w.v << 16 | s[i + 1].v : w.v;
		if (w.obj) { size_t k = cnt[w.obj]; auto o = bo.find(w.obj); size_t have = o == bo.end() ? 0 : o->second.size(); if (two) { if (k + 1 < have) v = mix32(v, (u32)o->second[k] << 16 | o->second[k + 1]); } else if (is_mat(w.pc) && k < have) v = mix16(v, o->second[k]); cnt[w.obj] = k + 1 + two; }
		else if (two) { if (bv.count(w.a) && bv.count(w.a + 1)) v = mix32(v, (u32)bv[w.a] << 16 | bv[w.a + 1]); } else if (is_mat(w.pc) && bv.count(w.a)) v = mix16(v, bv[w.a]);
		if (two) { w.v = v >> 16; s[++i].v = v; } else w.v = v; }
	return out; }
struct Extra { std::vector<std::vector<Word>> seg; size_t next; bool bad; };
void more(Dsp *d) { if (!d->dm[0x1fe3]) return; Extra *e = (Extra *)d->user; if (e->next < e->seg.size()) for (auto &w : e->seg[e->next++]) d->dm[w.a & 0x1fff] = w.v; else e->bad = true; d->dm[0x1fe3] = 0; }

// ---- picture glide: 2D pictures the game moves in steps (the pilot walking to his craft) move evenly instead
struct GT { int y, x; double from; long since, last; int d; bool moving; }; std::map<int, GT> gt; int gt_k; long gt_n; struct Bl { u32 at; bool tail; int x, y, w, tr; }; std::vector<Bl> blits;
double glide_pos(const GT &t, double tf) { return t.from + (t.x - t.from) * std::min(1.0, (gt_n - t.since + tf) / t.d); }
void scan_blits(Gsp *g, u32 a, int words, bool tail) { for (int i = 0; i + 6 <= words; i++) { u32 p = a + 16 * i; if (gsp_mem_r(g, p) != 0x8000) continue; int y = gsp_mem_r(g, p + 32); u32 hi = gsp_mem_r(g, p + 64); if (y >= 0x118 || hi < 0xff80) continue;
		u32 im = hi << 16 | gsp_mem_r(g, p + 80); int h = gsp_mem_r(g, im), w = gsp_mem_r(g, im + 16); if (h >= 1 && h <= 512 && w >= 1 && w <= 1024) blits.push_back({ tail ? 16u * (i + 1) : p + 16, tail, sw(gsp_mem_r(g, p + 16)), y, w, 0 }); } }
void glide_update() {
	gt_n++; std::map<int, bool> used; for (auto &b : blits) { if (b.w > 256) continue; int best = 0, bd = 1 << 30; for (auto &q : gt) { GT &t = q.second; int dd = std::abs(t.x - b.x); if (!used[q.first] && t.y == b.y && gt_n - t.last <= 8 && dd <= 24 && dd < bd) best = q.first, bd = dd; }
		if (!best) { best = ++gt_k; gt[best] = { b.y, b.x, (double)b.x, gt_n, gt_n, 2, false }; } else { GT &t = gt[best]; if (b.x != t.x) { double cur = glide_pos(t, 0); t.d = std::max(1L, std::min(t.moving ? 8L : 2L, gt_n - t.since)); t.moving = true; if (t.d < 2) cur = b.x; t.from = cur; t.x = b.x; t.since = gt_n; } else if (gt_n - t.since > 8) t.moving = false; }
		gt[best].last = gt_n; used[best] = true; b.tr = best; }
	for (auto it = gt.begin(); it != gt.end(); ) if (gt_n - it->second.last > 30) it = gt.erase(it); else ++it; }

u32 find_block(Gsp *g, u32 mb, u32 d2) { if (d2 < 2 || d2 > 0x1ffe) return 0; for (int k = 0; k <= 800; k++) { u32 p = mb + 0x10 + 16 * k; if (gsp_mem_r(g, p) == 0x7000 && gsp_mem_r(g, p + 16 * d2) == 0xffff) return p; } return 0; }
u32 block;                                         // 3D block of the list on screen (0 = none)
// the model ROM as all views of one picture see it (call before make)
void make_models(const Cycle &c, double t, bool plain) { const Job *B = c.B && c.B->done ? c.B.get() : 0; if (!c.A || !c.A->done || !block || (t > 0 && !B)) return; if (!plain) morph_apply(*c.A, B, t); else if (morph_on) for (auto &o : orig) simrom[o.first] = o.second; }
// pass 0 = the arcade's view; 1 / 2 = the view WIDE pixels further left / right, without the texts and the dashboard. The three may run at the same time.
bool make(const Cycle &c, double t, Pic &out, bool plain, int pass = 0) {
	struct alignas(128) Own { alignas(128) Dsp d; alignas(128) Gsp g; }; static Own own[3]; Dsp &d = own[pass].d; Gsp &g = own[pass].g;   /* each on its own cache lines: they run at the same time */ const int shift = pass == 1 ? WIDE : pass == 2 ? -WIDE : 0; const Job *B = c.B && c.B->done ? c.B.get() : 0; if (!c.A || !c.A->done || !block || (t > 0 && !B)) return false;
	memcpy(&d, c.A->pre.get(), sizeof d); Extra e{ lerp(*c.A, B, t), 1, false };
	for (auto &w : e.seg[0]) d.dm[w.a & 0x1fff] = w.v; d.dm[0x1fff] = 0; d.shift = shift; d.sim = simrom.data(); d.on_reg = 0; d.on_more = more; d.user = &e; dsp_run_job(&d);
	u32 n = d.out[0]; if (e.bad || n == 0 || n > 0x1ffe || d.out[n] != 0xffff) return false;
	memcpy(&g, c.snap.get(), sizeof g); HdRec r; g.rec = &r; u16 tail[700]; u32 q = block + 16 * (c.words + 1); for (int i = 0; i < 700; i++) tail[i] = gsp_mem_r(&g, q + 16 * i);
	for (u32 i = 1; i <= n; i++) gsp_mem_w(&g, block + 16 * i, d.out[i]); q = block + 16 * (n + 1); for (int i = 0; i < 700; i++) gsp_mem_w(&g, q + 16 * i, tail[i]);
	if (pass) {                                    // the sky is two pictures side by side (512 apart, the pattern repeats after 1024): move them along and use the far one where a gap would show
		std::vector<const Bl *> sky; for (auto &b : blits) if (!b.tail) sky.push_back(&b); bool two = sky.size() == 2 && sky[0]->w == 512 && sky[1]->w == 512 && sky[1]->x == sky[0]->x + 512;
		std::vector<int> at; for (auto *b : sky) at.push_back(!plain && b->tr ? (int)std::floor(glide_pos(gt[b->tr], t) + 0.5) : b->x);     // where the middle view has them
		for (size_t i = 0; i < sky.size(); i++) { int x = at[i] + shift; if (two && i == 1 && x - 512 > 0) x -= 1024; if (two && i == 0 && x + 1024 < 512) x += 1024; gsp_mem_w(&g, sky[i]->at, x & 0xffff);
			// the game draws a picture that starts left of the screen one line lower: keep the line it has in the middle view
			const bool low = pass == 1 ? at[0] < 0 : i == 0 && at[i] + shift == x && at[0] < 0; gsp_mem_w(&g, sky[i]->at + 16, sky[i]->y + (low ? 1 : 0) - (x < 0 ? 1 : 0)); }
		// after the 3D scene: pictures that come right behind it (the pilot walking to his craft, 6 words each) move along; then the two setup entries; no texts
		int k = 0; while (k + 16 < 700 && tail[k] == 0x8000) k += 6;
		for (auto &b : blits) if (b.tail && b.at < 16u * k) { int m = !plain && b.tr ? (int)std::floor(glide_pos(gt[b.tr], t) + 0.5) : b.x, x = m + shift; gsp_mem_w(&g, q + b.at, x & 0xffff); gsp_mem_w(&g, q + b.at + 16, b.y + (m < 0 ? 1 : 0) - (x < 0 ? 1 : 0)); }
		if (tail[k] != 0xd001 || tail[k + 5] != 0x5000) return false;      // not a list we know: 4:3
		gsp_mem_w(&g, q + 16 * (k + 10), 0xffff); }
	else if (!plain) for (auto &b : blits) if (b.tr) { int x = (int)std::floor(glide_pos(gt[b.tr], t) + 0.5); gsp_mem_w(&g, b.tail ? q + b.at : b.at, x & 0xffff); }
	int f = 0; struct Flip { int *p; }; memset(out.pens, 0, sizeof out.pens); if (board_draw_copy(&g, c.line, &f, out.pens)) return false; out.list = r.shown(); return true; }
}
OutFrame it_out; static Pic pic, sides[2]; int wide_on; long it_wide, it_nowide; static const bool verify = getenv("ITCHECK") != 0; std::shared_ptr<s60hd_list> live_list; extern "C" std::shared_ptr<s60hd_list> hd_live_list();
extern "C" {
int it_on = 1; long it_made, it_missed, it_checked, it_wrong;
void it_init(const u16 *sim, u32 words) { simrom.assign(sim, sim + words); morph_init(); }
void it_bank(const Dsp *d) { rec = std::make_shared<Job>(); rec->pre.reset(new Dsp(*d)); rec->seg.emplace_back(); }
void it_write(u32 a, u16 v, u32 pc, u32 obj) { Job *j = refill ? refill.get() : rec.get(); if (!j) return; bool cam = a >= 0x1fe4 && a <= 0x1ffe; bool field = (is_pos(pc) || is_mat(pc)) && !cam; if (pc == 0x2E22A || pc == 0x2E35E) j->ids[obj] = v; j->seg.back().push_back({ (u16)a, v, pc, field ? obj : 0 }); }
void it_release(u32 pc) { if (!rec || refill || pc == 0x2E45E || pc == 0x2E40E) return; rec->released = true; rec->n = ++jobcount; jobs.push_back(rec); rec.reset(); if (jobs.size() > 8) jobs.pop_front(); }
void it_refill(int on) { if (on && !jobs.empty()) { refill = jobs.back(); refill->seg.emplace_back(); } else refill.reset(); }
void it_done(void) { if (jobs.empty() || jobs.back()->done) return; jobs.back()->done = true; morph_job(*jobs.back()); }
void it_publish(u32 mb, u32 words) { Pub &p = pub[mb == 0xfffcfc00u]; p = Pub(); p.words = words; if (jobs.size() >= 2) p.A = jobs[jobs.size() - 2], p.B = jobs.back(); }
void it_draw_start(const Gsp *g, int line) { u32 mb = (g->r[5] & ~15u) == 0xfffcfc10u ? 0xfffcfc00u : 0xfff9fc00u; Pub &p = pub[mb == 0xfffcfc00u]; pending = std::make_shared<Cycle>(); pending->snap.reset(new Gsp(*g)); pending->line = line; pending->mb = mb; pending->words = p.words; pending->A = p.A; pending->B = p.B; p = Pub(); }
void it_flip(void) { flips++; shown = pending; pending.reset(); blits.clear(); block = 0; if (!shown) return; Gsp *g = shown->snap.get(); block = find_block(g, shown->mb, shown->words); if (!block) return;
	u32 q = block + 16 * (shown->words + 1); scan_blits(g, shown->mb + 0x10, (block - shown->mb - 0x10) / 16, false); scan_blits(g, q, 700, true); glide_update(); }
void it_first_line(void) { scanned = shown; scan_flip = flips; live_list = hd_live_list(); }
void it_frame(void) {                              // the real machine has finished a picture: decide what to show
	extern int board_fb_h; phase = scan_flip == prev_flip ? phase + 1 : 0; prev_flip = scan_flip; memcpy(it_out.pens, board_pens, sizeof it_out.pens); it_out.h = board_fb_h; it_out.bank = board_pens[512 * 100 + 256] >> 8; it_out.list = live_list; board_palette(it_out.pal);
	it_out.wide = false; if (!(it_on || wide_on) || !scanned || scanned != shown || !block) return;
	if (verify && phase == 0 && scanned->A) { it_checked++; make_models(*scanned, 0, true); bool ok = make(*scanned, 0, pic, true); if (!ok || (getenv("ITLOG") && memcmp(pic.pens, board_pens, 512*2*208) && printf("differs: ok %d frame %ld\n", ok, flips)) || memcmp(pic.pens, board_pens, 512 * 2 * std::min(board_fb_h, 208))) it_wrong++; }
	if (it_on ? phase <= 2 || !pic.ok : phase == 0 || !pic.ok) {
		const double t = it_on ? std::min(phase, 2) / 3.0 : 0; make_models(*scanned, t, !it_on); std::future<void> f[2];
		if (wide_on) for (int k = 0; k < 2; k++) f[k] = std::async(std::launch::async, [k, t] { sides[k].ok = make(*scanned, t, sides[k], !it_on, k + 1); }); else sides[0].ok = sides[1].ok = false;
		bool ok = make(*scanned, t, pic, !it_on); if (ok) pic.ok = true, it_made++; else { it_missed++; if (phase == 0) pic.ok = false; } if (wide_on) f[0].get(), f[1].get(); }
	if (!pic.ok) return;
	if (wide_on) {
		it_out.wide = sides[0].ok && sides[1].ok; if (it_out.wide) it_wide++; else it_nowide++;
		if (it_out.wide) for (int k = 0; k < 2; k++) { for (int i = 0; i < 512 * 240; i++) it_out.side[k][i] = it_out.bank << 8 | (sides[k].pens[i] & 0xff); it_out.slist[k] = sides[k].list; } }
	if (!it_on) return;
	for (int i = 0; i < 512 * 240; i++) it_out.pens[i] = (it_out.pens[i] & 0xff00) | (pic.pens[i] & 0xff); it_out.list = pic.list; }
const u32 *lo_picture(int *w, int *h) {
	static u32 rgb[WIDE_W * 240]; const int o = it_out.wide ? WIDE : 0, W = 512 + 2 * o; *w = W; *h = it_out.h;
	for (int y = 0; y < it_out.h; y++) { u32 *d = rgb + y * W; const u16 *p = it_out.pens + y * 512; for (int x = 0; x < 512; x++) d[o + x] = it_out.pal[p[x] & 2047];
		if (o && y < 208) for (int x = 0, n = o + WIDE_LAP; x < n; x++) d[x] = it_out.pal[it_out.side[0][y * 512 + x] & 2047], d[W - n + x] = it_out.pal[it_out.side[1][y * 512 + 512 - n + x] & 2047];
		if (y >= 208) for (int x = 0; x < o; x++) d[x] = d[o + 496 + ((x - o) & 7)], d[o + 512 + x] = d[o + 496 + (x & 7)]; }   // dashboard: its own last tile goes on
	return rgb; }
}
