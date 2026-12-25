#include "translate.h"
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
using std::string; using std::vector; typedef int64_t i64; typedef uint32_t u32;
static const char t_cycles[] = {
#embed "../tools/m68k_cycles.txt"
	, 0 }, t_hints[] = {
#embed "../tools/hints/game.txt"
	, 0 }, t_ops[] = {
#embed "../tools/gsp_ops.txt"
	, 0 };
__attribute__((format(printf, 1, 2))) static string F(const char *f, ...) {
	char b[400]; va_list a; va_start(a, f); int n = vsnprintf(b, sizeof b, f, a); va_end(a); if (n < (int)sizeof b) return string(b, n);
	string s(n + 1, 0); va_start(a, f); vsnprintf(s.data(), n + 1, f, a); va_end(a); s.resize(n); return s; }
#define S(x) (x).c_str()
[[noreturn]] static void fail(const string &s) { throw std::runtime_error(s); }
static string rep(string s, const string &a, const string &b) { for (size_t p = 0; (p = s.find(a, p)) != string::npos; p += b.size()) s.replace(p, a.size(), b); return s; }
static bool starts(const string &s, const char *p) { return s.rfind(p, 0) == 0; }
static bool ends(const string &s, const char *p) { size_t n = strlen(p); return s.size() >= n && !s.compare(s.size() - n, n, p); }

// ---------------------------------------------------------------- 68010 game program (tools/m68k2c.py)
namespace m68 {
static const uint8_t *ROM; enum { END = 0xC0000 }; struct Bad {};
static int W(i64 a) { return ROM[a] << 8 | ROM[a + 1]; } static i64 L(i64 a) { return (i64)W(a) << 16 | W(a + 2); } static int SW(i64 a) { return (int16_t)W(a); }
static const char *SX(int s) { return s == 1 ? "XB" : s == 2 ? "XW" : ""; }
static const char *const CC[16] = { "1", "0", "!(R->c | R->z)", "(R->c | R->z)", "!R->c", "R->c", "!R->z", "R->z", "!R->v", "R->v", "!R->n", "R->n", "(R->n == R->v)", "(R->n != R->v)", "(!R->z && R->n == R->v)", "(R->z || R->n != R->v)" };
static string D(int n) { return F("R->d[%d]", n); } static string A(int n) { return F("R->a[%d]", n); }
static string h(i64 v) { return v > 9 ? F("0x%llx", (long long)v) : F("%lld", (long long)v); }
static string setd(int n, int s, const string &v) { return s == 4 ? D(n) + " = " + v + ";" : string(s == 1 ? "SB(" : "SW(") + D(n) + ", " + v + ");"; }
static string rdn(int s, const string &a) { return F("r%d(R, ", s * 8) + a + ")"; }
enum Kind { NONE, SR, DBCC, BRA, BSR, BCC, RTS, RTE, STOP, JMP, JSR, SWITCH };
struct Ea { char k; int n; string x; };
struct Ins {
	i64 start, pc, next, target = -1, pcx = -1, eaddr = 0; int op, reg = 0; vector<string> t; Kind kind = NONE; string cond, jea;
	explicit Ins(i64 p) { start = pc = p; op = w(); decode(); next = pc; }
	int w() { int v = W(pc); pc += 2; return v; } i64 l() { i64 v = L(pc); pc += 4; return v; } i64 imm(int s) { return s == 1 ? w() & 0xff : s == 2 ? w() : l(); }
	void T(const string &s) { t.push_back(s); }
	void index(string &r, int &d) { int e = w(); if (e & 0x100) throw Bad(); r = e & 0x8000 ? A(e >> 12 & 7) : D(e >> 12 & 7); if (!(e & 0x800)) r = "XW(" + r + ")"; d = (int8_t)(e & 255); }
	Ea ea(int m, int r, int s, const char *name = "ea", const char *ok = "dai+-DXWLpqI") {
		char k = m < 7 ? "dai+-DX"[m] : "WLpqI???"[r]; if (k == '?' || !strchr(ok, k)) throw Bad(); int step = s == 1 && r == 7 ? 2 : s, d; string e, x;
		if (k == 'd') return { 'd', r, "" }; if (k == 'a') { if (s == 1) throw Bad(); return { 'a', r, "" }; } if (k == 'I') { i64 v = imm(s); return { 'i', 0, h(v) + "u" }; }
		switch (k) {
		case 'i': e = A(r); break;
		case '+': T(F("u32 %s = %s; %s += %d;", name, S(A(r)), S(A(r)), step)); return { 'm', 0, name };
		case '-': T(F("%s -= %d; u32 %s = %s;", S(A(r)), step, name, S(A(r)))); return { '-', 0, name };
		case 'D': d = SW(pc); pc += 2; e = F("%s %c %d", S(A(r)), d < 0 ? '-' : '+', abs(d)); break;
		case 'X': index(x, d); e = F("%s + %s %c %d", S(A(r)), S(x), d < 0 ? '-' : '+', abs(d)); break;
		case 'W': eaddr = (u32)SW(pc); e = h(eaddr) + "u"; pc += 2; break;
		case 'L': eaddr = l(); e = h(eaddr) + "u"; break;
		case 'p': eaddr = (u32)(pc + SW(pc)); e = h(eaddr) + "u"; pc += 2; break;
		case 'q': { i64 b = pc; index(x, d); e = h((u32)(b + d)) + "u + " + x; pcx = b + d; } }
		T(string("u32 ") + name + " = " + e + ";"); return { 'm', 0, name }; }
	string rd(const Ea &e, int s) { return e.k == 'd' ? D(e.n) : e.k == 'a' ? A(e.n) : e.k == 'i' ? e.x : rdn(s, e.x); }
	void wr(const Ea &e, int s, const string &v, bool movepd = false) {
		if (e.k == 'd') T(setd(e.n, s, v)); else if (e.k == 'a' || e.k == 'i') throw Bad(); else T(F("w%d%s(R, %s, ", s * 8, movepd && e.k == '-' && s == 4 ? "r" : "", S(e.x)) + v + ");"); }
	void rmw(int m, int r, int s, const string &x, const char *ok = "di+-DXWL") { Ea e = ea(m, r, s, "ea", ok); T("u32 d = " + (e.k == 'd' ? D(r) : rdn(s, e.x)) + ";"); wr(e, s, x); }
	void bit(int o, int m, int r, const string &n) {
		static const char *const f0[] = { "", "^=", "&= ~", "|=" }, *const f1[] = { "", "^", "& ~", "|" };
		if (m == 0) { T(F("u32 b = 1u << (%s & 31); R->z = !(%s & b);", S(n), S(D(r)))); if (o) T(D(r) + " " + f0[o] + " b;"); return; }
		Ea e = ea(m, r, 1, "ea", o ? "i+-DXWL" : "i+-DXWLpqI"); T(F("u32 b = 1u << (%s & 7), d = %s; R->z = !(d & b);", S(n), S(rd(e, 1)))); if (o) wr(e, 1, string("d ") + f1[o] + " b"); }
	void decode() {
		int hi = op >> 12, m = op >> 3 & 7, r = op & 7, x = op >> 9 & 7, sz = "\1\2\4\0"[op >> 6 & 3];
		if (hi == 0) {
			if (op & 0x100) {
				if (m == 1) { int d = SW(pc); pc += 2; T(F("u32 e = %s + %d;", S(A(r)), d)); int n = op & 0x40 ? 4 : 2;
					if (op & 0x80) for (int i = 0; i < n; i++) T(F("w8(R, e + %d, %s >> %d);", 2 * i, S(D(x)), 8 * (n - 1 - i)));
					else { string s = "u32 v = r8(R, e);"; for (int i = 1; i < n; i++) s += F(" v = v << 8 | r8(R, e + %d);", 2 * i); T(s); T(setd(x, n, "v")); } return; }
				return bit(op >> 6 & 3, m, r, D(x)); }
			if (x == 4) { int b = w() & 0xff; return bit(op >> 6 & 3, m, r, h(b)); }
			if (x == 7 || !sz) throw Bad();
			if ((op & 0xff) == 0x3c || (op & 0xff) == 0x7c) { i64 v = imm(sz); char o = x == 0 ? '|' : x == 1 ? '&' : x == 5 ? '^' : 0; if (!o) throw Bad(); if (op & 0x40) { T(F("setsr(R, getsr(R) %c %s);", o, S(h(v)))); kind = SR; } else T(F("setccr(R, getsr(R) %c %s);", o, S(h(v)))); return; }
			string v = h(imm(sz)) + "u"; if (x == 6) { Ea e = ea(m, r, sz, "ea", "di+-DXWLpq"); T(F("cmp(R, %d, %s, %s);", sz, S(v), S(rd(e, sz)))); return; }
			char o = x == 0 ? '|' : x == 1 ? '&' : x == 5 ? '^' : 0; return rmw(m, r, sz, o ? F("tst(R, %d, d %c %s)", sz, o, S(v)) : F("%s(R, %d, %s, d)", x == 2 ? "sub" : "add", sz, S(v))); }
		if (hi <= 3) { int s = hi == 1 ? 1 : hi == 3 ? 2 : 4; Ea src = ea(m, r, s, "es"); int dm = op >> 6 & 7;
			if (dm == 1) { if (s == 1) throw Bad(); T(A(x) + " = " + SX(s) + "(" + rd(src, s) + ");"); return; }
			T("u32 v = " + rd(src, s) + ";"); Ea e = ea(dm, x, s, "ed", "di+-DXWL"); wr(e, s, "v", true); T(F("tst(R, %d, v);", s)); return; }
		if (hi == 4) return misc(m, r, x, sz);
		if (hi == 5) { int q = x ? x : 8;
			if (!sz) { int cc = op >> 8 & 15; if (m == 1) { target = pc + SW(pc); pc += 2; kind = DBCC; cond = CC[cc]; reg = r; return; } Ea e = ea(m, r, 1, "ea", "di+-DXWL"); wr(e, 1, string(CC[cc]) + " ? 0xff : 0"); return; }
			if (m == 1) { if (sz == 1) throw Bad(); T(F("%s %c= %d;", S(A(r)), op & 0x100 ? '-' : '+', q)); return; }
			return rmw(m, r, sz, F("%s(R, %d, %d, d)", op & 0x100 ? "sub" : "add", sz, q)); }
		if (hi == 6) { i64 b = pc; int d = op & 255; if (d == 255) throw Bad(); if (!d) { d = SW(b); pc += 2; } else d = (int8_t)d; target = b + d; int cc = op >> 8 & 15; if (target & 1 || target < 0 || target >= END) throw Bad(); kind = cc == 0 ? BRA : cc == 1 ? BSR : BCC; cond = CC[cc]; return; }
		if (hi == 7) { if (op & 0x100) throw Bad(); T(F("%s = tst(R, 4, 0x%xu);", S(D(x)), (u32)(int8_t)(op & 255))); return; }
		if (hi == 8 || hi == 0xC) {
			if ((op & 0xc0) == 0xc0) { Ea e = ea(m, r, 2, "ea", "di+-DXWLpqI"); string s = rd(e, 2);
				if (hi == 0xC) { T(D(x) + " = tst(R, 4, " + (op & 0x100 ? "(u32)((s32)(s16)" + s + " * (s16)" + D(x) + ")" : "(u32)(u16)" + s + " * (u16)" + D(x)) + ");"); return; }
				T("u32 s = (u16)" + s + ";"); T(F("if (!s) { u32 q = m68_exc(R, 5, %s); if (q != %s) return q; }", S(h(pc)), S(h(pc)))); T(op & 0x100 ? "else divs(R, &" + D(x) + ", (s16)s);" : "else divu(R, &" + D(x) + ", s);"); return; }
			if ((op & 0x1f0) == 0x100) { const char *f = hi == 8 ? "sbcd" : "abcd"; if (m == 0) { T(setd(x, 1, F("%s(R, %s, %s)", f, S(D(r)), S(D(x))))); return; } ea(4, r, 1, "es"); T("u32 s = r8(R, es);"); ea(4, x, 1, "ed"); T(F("w8(R, ed, %s(R, s, r8(R, ed)));", f)); return; }
			int g = op & 0x1f8; if (hi == 0xC && (g == 0x140 || g == 0x148 || g == 0x188)) { string a = g == 0x148 ? A(x) : D(x), b = g == 0x140 ? D(r) : A(r); T("u32 t = " + a + "; " + a + " = " + b + "; " + b + " = t;"); return; }
			char o = hi == 8 ? '|' : '&'; if (op & 0x100) return rmw(m, r, sz, F("tst(R, %d, d %c %s)", sz, o, S(D(x))), "i+-DXWL");
			Ea e = ea(m, r, sz, "ea", "di+-DXWLpqI"); T(setd(x, sz, F("tst(R, %d, %s %c %s)", sz, S(D(x)), o, S(rd(e, sz))))); return; }
		if (hi == 9 || hi == 0xD) { const char *f = hi == 9 ? "sub" : "add";
			if (!sz) { int s = op & 0x100 ? 4 : 2; Ea e = ea(m, r, s); T(F("u32 s = %s(%s); %s %c= s;", SX(s), S(rd(e, s)), S(A(x)), hi == 9 ? '-' : '+')); return; }
			if (op & 0x100 && m < 2) { if (m == 0) { T(setd(x, sz, F("%sx(R, %d, %s, %s)", f, sz, S(D(r)), S(D(x))))); return; }
				ea(4, r, sz, "es"); T("u32 s = " + rdn(sz, "es") + ";"); ea(4, x, sz, "ed"); T(F("w%d(R, ed, %sx(R, %d, s, %s));", sz * 8, f, sz, S(rdn(sz, "ed")))); return; }
			if (op & 0x100) return rmw(m, r, sz, F("%s(R, %d, %s, d)", f, sz, S(D(x))), "i+-DXWL");
			Ea e = ea(m, r, sz); T("u32 s = " + rd(e, sz) + ";"); T(setd(x, sz, F("%s(R, %d, s, %s)", f, sz, S(D(x))))); return; }
		if (hi == 0xB) {
			if (!sz) { int s = op & 0x100 ? 4 : 2; Ea e = ea(m, r, s); T(F("u32 s = %s(%s); cmp(R, 4, s, %s);", SX(s), S(rd(e, s)), S(A(x)))); return; }
			if (op & 0x100) { if (m == 1) { ea(3, r, sz, "es"); T("u32 s = " + rdn(sz, "es") + ";"); ea(3, x, sz, "ed"); T(F("cmp(R, %d, s, %s);", sz, S(rdn(sz, "ed")))); return; } return rmw(m, r, sz, F("tst(R, %d, d ^ %s)", sz, S(D(x)))); }
			Ea e = ea(m, r, sz); T(F("cmp(R, %d, %s, %s);", sz, S(rd(e, sz)), S(D(x)))); return; }
		if (hi == 0xE) { if (!sz) { if (op & 0x800) throw Bad(); return rmw(m, r, 2, F("shf(R, %d, 2, 1, d)", (op >> 8 & 1) * 4 + (op >> 9 & 3)), "i+-DXWL"); }
			string cnt = op & 0x20 ? D(x) : F("%d", x ? x : 8); T(setd(r, sz, F("shf(R, %d, %d, %s, %s)", (op >> 8 & 1) * 4 + (op >> 3 & 3), sz, S(cnt), S(D(r))))); return; }
		throw Bad(); }
	void misc(int m, int r, int x, int sz) {
		if ((op & 0x1c0) == 0x1c0) { Ea e = ea(m, r, 4, "ea", "iDXWLpq"); T(A(x) + " = " + e.x + ";"); return; }
		if (op & 0x100) throw Bad(); int g = op >> 8 & 15;
		if ((g == 0 || g == 2 || g == 4 || g == 6) && sz) { if (g == 2) { Ea e = ea(m, r, sz, "ea", "di+-DXWL"); wr(e, sz, "0"); T(F("tst(R, %d, 0);", sz)); return; } return rmw(m, r, sz, F(g == 0 ? "subx(R, %d, d, 0)" : g == 4 ? "sub(R, %d, d, 0)" : "tst(R, %d, ~d)", sz)); }
		int c0 = op & 0xffc0, f8 = op & 0xfff8;
		if (c0 == 0x40c0) { Ea e = ea(m, r, 2, "ea", "di+-DXWL"); wr(e, 2, "getsr(R)"); return; }
		if (c0 == 0x42c0) { Ea e = ea(m, r, 2, "ea", "di+-DXWL"); wr(e, 2, "getsr(R) & 0x1f"); return; }
		if (c0 == 0x44c0) { Ea e = ea(m, r, 2); T("setccr(R, " + rd(e, 2) + ");"); return; }
		if (c0 == 0x46c0) { Ea e = ea(m, r, 2); T("setsr(R, " + rd(e, 2) + ");"); return; }
		if (f8 == 0x4840) { string d = D(r); T(d + " = tst(R, 4, " + d + " >> 16 | " + d + " << 16);"); return; }
		if (c0 == 0x4840) { Ea e = ea(m, r, 4, "ea", "iDXWLpq"); T("push32(R, " + e.x + ");"); return; }
		if (f8 == 0x4880) { T(setd(r, 2, "tst(R, 2, XB(" + D(r) + "))")); return; }
		if (f8 == 0x48c0) { T(D(r) + " = tst(R, 4, XW(" + D(r) + "));"); return; }
		if ((op & 0xff80) == 0x4880 || (op & 0xff80) == 0x4c80) { int s = op & 0x40 ? 4 : 2, mask = w(); auto rg = [] (int i) { return i < 8 ? D(i) : A(i - 8); };
			if (op & 0x400) { if (m == 3) T("u32 ea = " + A(r) + ";"); else ea(m, r, 4, "ea", "iDXWLpq"); for (int i = 0; i < 16; i++) if (mask >> i & 1) T(F("%s = %s(%s); ea += %d;", S(rg(i)), s == 2 ? "XW" : "", S(rdn(s, "ea")), s)); if (m == 3) T(A(r) + " = ea;"); }
			else if (m == 4) { T("u32 ea = " + A(r) + ";"); for (int i = 0; i < 16; i++) if (mask >> i & 1) T(F("ea -= %d; w%d%s(R, ea, %s);", s, s * 8, s == 4 ? "r" : "", S(rg(15 - i)))); T(A(r) + " = ea;"); }
			else { ea(m, r, 4, "ea", "iDXWL"); for (int i = 0; i < 16; i++) if (mask >> i & 1) T(F("w%d(R, ea, %s); ea += %d;", s * 8, S(rg(i)), s)); } return; }
		if (op == 0x4afc) throw Bad(); if (c0 == 0x4ac0) return rmw(m, r, 1, "tst(R, 1, d) | 0x80");
		if (g == 10 && sz) { Ea e = ea(m, r, sz, "ea", "di+-DXWL"); T(F("tst(R, %d, %s);", sz, S(rd(e, sz)))); return; }
		if (f8 == 0x4e50) { int d = SW(pc); pc += 2; T(F("push32(R, %s); %s = %s; %s %c= %d;", S(A(r)), S(A(r)), S(A(7)), S(A(7)), d < 0 ? '-' : '+', abs(d))); return; }
		if (f8 == 0x4e58) { T(A(7) + " = " + A(r) + "; { u32 v = pop32(R); " + A(r) + " = v; }"); return; }
		if (f8 == 0x4e60) { T("R->usp = " + A(r) + ";"); return; } if (f8 == 0x4e68) { T(A(r) + " = R->usp;"); return; }
		if (op == 0x4e70 || op == 0x4e71) return; if (op == 0x4e75) { kind = RTS; return; } if (op == 0x4e73) { kind = RTE; return; }
		if (op == 0x4e72) { int v = w(); kind = STOP; T("setsr(R, " + h(v) + ");"); return; }
		if (op == 0x4e7b) { int e = w(); if ((e & 0xfff) != 0x801) throw Bad(); T("R->vbr = " + (e & 0x8000 ? A(e >> 12 & 7) : D(e >> 12 & 7)) + ";"); return; }
		if ((op & 0xff80) == 0x4e80) { kind = op & 0x40 ? JMP : JSR; int k = m < 7 ? m : 7 + r; Ea e = ea(m, r, 4, "ea", "iDXWLpq"); jea = e.x;
			if (k >= 7 && k <= 9) { target = eaddr & 0xffffff; t.pop_back(); if (target >= END || target & 1) throw Bad(); } else if (k == 10 && kind == JMP) kind = SWITCH; return; }
		throw Bad(); } };
struct Cy { int m, k, c; }; static vector<Cy> cyt;
static int cycles(const Ins &i) { int op = i.op, c = 4; for (auto &y : cyt) if ((op & y.k) == y.m) { c = y.c; break; }
	if ((op & 0xf000) == 0xe000 && (op & 0xc0) != 0xc0 && !(op & 0x20)) { int n = op >> 9 & 7; c += 2 * (n ? n : 8); } if ((op & 0xfb80) == 0x4880 && op & 0x38) c += __builtin_popcount(W(i.start + 2)) * (op & 0x40 ? 8 : 4); return c; }
typedef std::map<i64, Ins *> Code;
struct Tr {
	std::unordered_map<i64, std::unique_ptr<Ins>> cache; std::set<i64> entries; std::map<i64, Code> funcs; std::map<i64, vector<i64>> sw; vector<i64> fresh;
	Ins *ins(i64 pc) { auto f = cache.find(pc); if (f != cache.end()) return f->second.get(); std::unique_ptr<Ins> i; if (pc >= 0 && pc < END - 10) try { i = std::make_unique<Ins>(pc); } catch (Bad &) {} return (cache[pc] = std::move(i)).get(); }
	vector<i64> switch_targets(i64 pc, i64 prev) {    // compiled C switch: cmp #max / add.w d,d / move.w tab(pc,d),d / jmp base(pc,d)
		vector<i64> out; i64 base = ins(pc)->pcx; Ins *mv = prev < 0 ? 0 : ins(prev); if (!mv || (mv->op & 0xf1ff) != 0x303b) return out; i64 tab = mv->pcx, first = pc + 4; int lim = -1, off = 0;
		for (i64 a = prev - 2; a > prev - 24; a -= 2) { int w = W(a); if ((w & 0xfff8) == 0x0c40 && lim < 0) lim = W(a + 2); if (((w & 0xfff8) == 0x0440 || (w & 0xf1ff) == 0x907c) && lim < 0) off = W(a + 2); if ((w & 0xf100) == 0x7000 && lim < 0 && (W(a + 2) & 0xf1f8) == 0xb080) lim = w & 0xff; }
		if (lim < 0) return out; std::set<int> seen; for (i64 i = std::max<i64>(0, (first - tab) >> 1); i < lim - off + 1; i++) { int v = SW(tab + 2 * i); if (seen.insert(v).second) out.push_back(base + v); } return out; }
	Code reach(i64 e) {
		Code code; vector<i64> work{ e }; std::unordered_map<i64, i64> prev;
		while (!work.empty()) { i64 pc = work.back(); work.pop_back(); if (code.count(pc)) continue; Ins *i = code[pc] = ins(pc); if (!i) continue; vector<i64> nx;
			if (i->kind == RTS || i->kind == RTE) ; else if (i->kind == BRA || i->kind == JMP) { if (i->target >= 0) nx = { i->target }; }
			else if (i->kind == SWITCH) nx = sw[pc] = switch_targets(pc, prev.count(pc) ? prev[pc] : -1);
			else { nx = { i->next }; if (i->kind == BCC || i->kind == DBCC) nx.push_back(i->target); if ((i->kind == BSR || i->kind == JSR) && i->target >= 0 && entries.insert(i->target).second) fresh.push_back(i->target); }
			for (i64 n : nx) { if (n != e && entries.count(n)) continue; prev.emplace(n, pc); work.push_back(n); } }
		return code; }
	void close() { funcs.clear(); vector<i64> todo(entries.begin(), entries.end()); while (!todo.empty()) { i64 e = todo.back(); todo.pop_back(); funcs[e] = reach(e); todo.insert(todo.end(), fresh.begin(), fresh.end()); fresh.clear(); } }
	string body(i64 e, const Code &code) {
		#define X(v) (unsigned)(v)
		string o = F("u32 f_%06X(M68 *R, u32 pc)\n{\n\tswitch (pc) {", X(e)); int n = 0; for (auto &c : code) o += F("%scase 0x%X: goto L%X;", n++ % 6 ? " " : "\n\t", X(c.first), X(c.first)); o += "\n\t}\n\treturn m68_bad(R, pc);\n";
		auto go = [&] (i64 t) { return code.count(t) ? F("goto L%X;", X(t)) : funcs.count(t) ? F("return f_%06X(R, 0x%X);", X(t), X(t)) : F("return m68_bad(R, 0x%X);", X(t)); };
		for (auto k = code.begin(); k != code.end(); ++k) { i64 pc = k->first; Ins *i = k->second; if (!i) { o += F("L%X: return m68_bad(R, 0x%X);\n", X(pc), X(pc)); continue; }
			string t, s; for (auto &q : i->t) t += (t.empty() ? "" : " ") + q; bool fall = true;
			switch (i->kind) {
			case BRA: case JMP: s = i->target >= 0 ? go(i->target) : "{ " + t + " return m68_go(R, " + i->jea + "); }"; fall = false; break;
			case BCC: s = "if (" + i->cond + ") " + go(i->target); break;
			case DBCC: s = "if (!" + i->cond + ") { u32 t = (" + D(i->reg) + " - 1) & 0xffff; SW(" + D(i->reg) + ", t); if (t != 0xffff) " + go(i->target) + " }"; break;
			case BSR: case JSR: s = i->target >= 0 ? F("CALL(f_%06X, 0x%X, 0x%X)", X(i->target), X(i->target), X(i->next)) : "{ " + t + " CALL(m68_go, " + i->jea + F(", 0x%X) }", X(i->next)); break;
			case RTS: s = "return pop32(R);"; fall = false; break;
			case RTE: s = F("{ if (r16(R, R->a[7] + 6) >> 12) return m68_bad(R, 0x%X); u32 sr = pop16(R), p = pop32(R); R->a[7] += 2; setsr(R, sr); R->rte = 1; return p; }", X(pc)); fall = false; break;
			case STOP: s = t + F(" return m68_stop(R, 0x%X);", X(i->next)); fall = false; break;
			case SWITCH: { auto &v = sw[pc]; std::set<i64> tg(v.begin(), v.end()); s = "{ " + t + " switch (" + i->jea + " & 0xffffff) { "; bool f = true; for (i64 a : tg) { s += (f ? "" : " ") + F("case 0x%X: ", X(a)) + go(a); f = false; } s += " } return m68_bad(R, ea); }"; fall = false; break; }
			default: s = t.empty() ? ";" : "{ " + t + " }"; }
			if (i->kind == BCC && i->op & 255) s += " R->cyc += 4;"; int g = i->op & 0xf0e0; if (g == 0xe020 || g == 0xe060 || g == 0xe0a0) s = "R->cyc -= 2 * (" + D(i->op >> 9 & 7) + " & 63); " + s;
			if (pc == 0x262C8 || pc == 0x2683A || pc == 0x26BE4 || pc == 0x2A42A) { if (s.find("push32(R, ea)") == string::npos) fail("credits text"); s = rep(s, "push32(R, ea)", "push32(R, R->free_play ? ea + 14 : ea)"); }   // "Credits: %s %s": free play prints its empty end instead
			if (pc == 0x262C8) s = rep(s, "push32(R, ", "push32(R, R->credit && R->d[4] == 0x1f ? R->credit + (R->free_play ? 0 : 0x40) : ");   // title screen: the port's own line (texts in board.c)
			if (pc == 0x418D4 || pc == 0x419D4) s = "{ if (R->free_play) R->d[0] = 0xe0; } " + s;   // the two places that ask for the coin setting
			int cy = cycles(*i); string c = F("%d", cy); if ((pc >= 0x2276A && pc <= 0x22950) || (pc >= 0x225B0 && pc <= 0x225CC)) c = F("(R->quick ? %d : %d)", std::max(1, cy / 8), cy);   // picture unpacker, see m68.h
			o += F("L%X: I(0x%X, ", X(pc), X(pc)) + c + ") " + s + "\n"; auto nk = std::next(k); if (fall && !(nk != code.end() && nk->first == i->next)) o += "\t" + go(i->next) + "\n"; }
		return o + "}\n\n"; } };
}
GameText tr_game(const uint8_t *rom) {
	using namespace m68; ROM = rom; Tr T; cyt.clear(); { const char *p = t_cycles; int a, b, c, n; while (sscanf(p, "%x %x %d%n", &a, &b, &c, &n) == 3) cyt.push_back({ a, b, c }), p += n; }
	std::set<i64> hints; { char *q; for (const char *p = t_hints; ; p = q) { i64 v = strtol(p, &q, 16); if (q == p) break; hints.insert(v); } }
	for (int v = 1; v < 64; v++) for (int b : { 0, 0x20000 }) { i64 t = L(b + 4 * v); if (t >= 0x200 && t < END && !(t & 1)) T.entries.insert(t); }
	for (i64 a : hints) { int w = W(a), p = W(a - 2); if ((w == 0x4e56 || w == 0x48e7) && (p == 0x4e75 || p == 0x4e73 || p == 0x4e71)) T.entries.insert(a); }
	T.close(); for (;;) { auto before = T.entries; T.close(); std::unordered_set<i64> cov; for (auto &f : T.funcs) for (auto &c : f.second) cov.insert(c.first); i64 miss = -1; for (i64 a : hints) if (!cov.count(a) && T.ins(a)) { miss = a; break; } if (miss >= 0) T.entries.insert(miss); else if (T.entries == before) break; }
	GameText g; std::map<i64, i64> owner; vector<i64> fl; for (auto &f : T.funcs) { fl.push_back(f.first); for (auto &c : f.second) owner.emplace(c.first, f.first); } for (i64 e : fl) owner[e] = e;
	g.header = "// GENERATED by tools/m68k2c.py from the game ROM. Do not edit.\n#include \"../m68.h\"\n"; for (i64 e : fl) g.header += F("u32 f_%06X(M68 *, u32);\n", X(e));
	vector<vector<i64>> parts(12); vector<size_t> size(12); std::stable_sort(fl.begin(), fl.end(), [&] (i64 a, i64 b) { return T.funcs[a].size() > T.funcs[b].size(); });
	for (i64 e : fl) { size_t k = std::min_element(size.begin(), size.end()) - size.begin(); parts[k].push_back(e); size[k] += T.funcs[e].size(); }
	for (auto &p : parts) { std::sort(p.begin(), p.end()); string s = "// GENERATED by tools/m68k2c.py from the game ROM. Do not edit.\n#include \"game_gen.h\"\n\n"; for (i64 e : p) s += T.body(e, T.funcs[e]); g.parts.push_back(s); }
	g.table = "// GENERATED\n#include \"game_gen.h\"\nstatic const struct { u32 pc; m68fn f; } T[] = {\n"; for (auto &o : owner) g.table += F("{0x%X,f_%06X},\n", X(o.first), X(o.second));
	g.table += "};\nm68fn m68_lookup(u32 pc)\n{\n\tint lo = 0, hi = sizeof T / sizeof *T - 1;\n\twhile (lo <= hi) { int m = (lo + hi) / 2; if (T[m].pc == pc) return T[m].f; if (T[m].pc < pc) lo = m + 1; else hi = m - 1; }\n\treturn 0;\n}\n"; return g; }

// ---------------------------------------------------------------- 6502 sound program (tools/snd2c.py)
namespace snd {
struct Op { const char *name; int ln, cy; string c; const char *flow; }; static std::map<int, Op> OPS;
struct Mode { const char *m; int ln; const char *w, *r; };
static const Mode EA[] = { { "zp", 2, "O", 0 }, { "zx", 2, "(u8)(O + s->x)", 0 }, { "zy", 2, "(u8)(O + s->y)", 0 }, { "ab", 3, "O", 0 }, { "ax", 3, "(u16)(O + s->x)", "px(s, O, s->x)" }, { "ay", 3, "(u16)(O + s->y)", "px(s, O, s->y)" }, { "ix", 2, "zp16(s, O + s->x)", 0 }, { "iy", 2, "(u16)(zp16(s, O) + s->y)", "px(s, zp16(s, O), s->y)" } };
static const Mode &mode(const char *m) { for (auto &e : EA) if (!strcmp(e.m, m)) return e; fail("mode"); }
static void add(int op, const char *n, int ln, int cy, const string &c, const char *flow = "") { OPS[op] = { n, ln, cy, c, flow }; }
struct Use { const char *m; int op, cy; }; typedef std::initializer_list<Use> Uses;
static void group(const char *n, Uses u, const char *body) { for (auto &q : u) if (*q.m == '#') add(q.op, n, 2, 2, rep(body, "M", "O")); else { auto &e = mode(q.m); add(q.op, n, e.ln, q.cy, rep(body, "M", string("R(s, ") + (e.r ? e.r : e.w) + ")")); } }
static void alu(const char *n, int b, const char *body) { group(n, { { "#", b + 8, 2 }, { "zp", b + 4, 3 }, { "zx", b + 0x14, 4 }, { "ab", b + 12, 4 }, { "ax", b + 0x1c, 4 }, { "ay", b + 0x18, 4 }, { "ix", b, 6 }, { "iy", b + 0x10, 5 } }, body); }
static void st(const char *n, const char *reg, Uses u) { for (auto &q : u) { auto &e = mode(q.m); add(q.op, n, e.ln, q.cy, string("W(") + e.w + ", s->" + reg + ");"); } }
static void setup() {
	if (!OPS.empty()) return; alu("ora", 0x01, "s->a = nz(s, s->a | M);"); alu("and", 0x21, "s->a = nz(s, s->a & M);"); alu("eor", 0x41, "s->a = nz(s, s->a ^ M);"); alu("adc", 0x61, "adc(s, M);"); alu("lda", 0xa1, "s->a = nz(s, M);"); alu("cmp", 0xc1, "cmp(s, s->a, M);"); alu("sbc", 0xe1, "sbc(s, M);");
	group("ldx", { { "#", 0xa2, 2 }, { "zp", 0xa6, 3 }, { "zy", 0xb6, 4 }, { "ab", 0xae, 4 }, { "ay", 0xbe, 4 } }, "s->x = nz(s, M);"); group("ldy", { { "#", 0xa0, 2 }, { "zp", 0xa4, 3 }, { "zx", 0xb4, 4 }, { "ab", 0xac, 4 }, { "ax", 0xbc, 4 } }, "s->y = nz(s, M);");
	group("cpx", { { "#", 0xe0, 2 }, { "zp", 0xe4, 3 }, { "ab", 0xec, 4 } }, "cmp(s, s->x, M);"); group("cpy", { { "#", 0xc0, 2 }, { "zp", 0xc4, 3 }, { "ab", 0xcc, 4 } }, "cmp(s, s->y, M);"); group("bit", { { "zp", 0x24, 3 }, { "ab", 0x2c, 4 } }, "{ u8 m = M; s->z = !(s->a & m); s->n = m >> 7; s->v = m >> 6 & 1; }");
	st("sta", "a", { { "zp", 0x85, 3 }, { "zx", 0x95, 4 }, { "ab", 0x8d, 4 }, { "ax", 0x9d, 5 }, { "ay", 0x99, 5 }, { "ix", 0x81, 6 }, { "iy", 0x91, 6 } }); st("stx", "x", { { "zp", 0x86, 3 }, { "zy", 0x96, 4 }, { "ab", 0x8e, 4 } }); st("sty", "y", { { "zp", 0x84, 3 }, { "zx", 0x94, 4 }, { "ab", 0x8c, 4 } });
	static const struct { const char *n; int b; const char *f; } RMW[] = { { "asl", 0x06, "asl(s, m)" }, { "rol", 0x26, "rol(s, m)" }, { "lsr", 0x46, "lsr(s, m)" }, { "ror", 0x66, "ror(s, m)" }, { "dec", 0xc6, "nz(s, m - 1)" }, { "inc", 0xe6, "nz(s, m + 1)" } };
	for (auto &q : RMW) { for (Use u : Uses{ { "zp", 0, 5 }, { "zx", 0x10, 6 }, { "ab", 8, 6 }, { "ax", 0x18, 7 } }) { auto &e = mode(u.m); add(q.b + u.op, q.n, e.ln, u.cy, F("{ u16 e = %s; u8 m = R(s, e); W(e, m); W(e, %s); }", e.w, q.f)); } if (q.b < 0x80) add(q.b + 4, q.n, 1, 2, F("{ u8 m = s->a; s->a = %s; }", q.f)); }
	static const struct { int op; const char *n, *c; } ONE[] = { { 0xaa, "tax", "s->x = nz(s, s->a);" }, { 0x8a, "txa", "s->a = nz(s, s->x);" }, { 0xa8, "tay", "s->y = nz(s, s->a);" }, { 0x98, "tya", "s->a = nz(s, s->y);" }, { 0xba, "tsx", "s->x = nz(s, s->s);" }, { 0x9a, "txs", "s->s = s->x;" }, { 0xe8, "inx", "s->x = nz(s, s->x + 1);" }, { 0xca, "dex", "s->x = nz(s, s->x - 1);" }, { 0xc8, "iny", "s->y = nz(s, s->y + 1);" }, { 0x88, "dey", "s->y = nz(s, s->y - 1);" },
		{ 0x18, "clc", "s->c = 0;" }, { 0x38, "sec", "s->c = 1;" }, { 0x58, "cli", "s->i = 0;" }, { 0x78, "sei", "s->i = 1;" }, { 0xb8, "clv", "s->v = 0;" }, { 0xd8, "cld", "s->d = 0;" }, { 0xf8, "sed", "s->d = 1;" }, { 0xea, "nop", ";" } }; for (auto &q : ONE) add(q.op, q.n, 1, 2, q.c);
	add(0x48, "pha", 1, 3, "push(s, s->a);"); add(0x68, "pla", 1, 4, "s->a = nz(s, pop(s));"); add(0x08, "php", 1, 3, "push(s, getp(s) | 0x10);"); add(0x28, "plp", 1, 4, "setp(s, pop(s));");
	static const struct { int op; const char *n, *c; } BR[] = { { 0x10, "bpl", "!s->n" }, { 0x30, "bmi", "s->n" }, { 0x50, "bvc", "!s->v" }, { 0x70, "bvs", "s->v" }, { 0x90, "bcc", "!s->c" }, { 0xb0, "bcs", "s->c" }, { 0xd0, "bne", "!s->z" }, { 0xf0, "beq", "s->z" } }; for (auto &q : BR) add(q.op, q.n, 2, 2, q.c, "br");
	add(0x4c, "jmp", 3, 3, "O", "jmp"); add(0x6c, "jmp ()", 3, 5, "R(s, O) | R(s, (O & 0xff00) | (u8)(O + 1)) << 8", "dyn"); add(0x20, "jsr", 3, 6, "O", "jsr"); add(0x60, "rts", 1, 6, "", "dyn"); add(0x40, "rti", 1, 6, "", "dyn"); add(0, "brk", 1, 7, "", "dyn"); }
static string dyn(int op) { return op == 0x60 ? "{ u16 l = pop(s); s->pc = (l | pop(s) << 8) + 1; return; }" : op == 0x40 ? "{ setp(s, pop(s)); u16 l = pop(s); s->pc = l | pop(s) << 8; return; }" : op == 0 ? "{ s->pc = P + 2; push(s, s->pc >> 8); push(s, s->pc); push(s, getp(s) | 0x10); s->i = 1; s->pc = R16(s, 0xfffe); return; }" : ""; }
static string sub(const string &t, const string &O) { string r; auto word = [] (char c) { return isalnum((unsigned char)c) || c == '_'; }; for (size_t i = 0; i < t.size(); i++) if (t[i] == 'O' && !(i && word(t[i - 1])) && !(i + 1 < t.size() && word(t[i + 1]))) r += O; else r += t[i]; return r; }
}
string tr_sound(const uint8_t *ROM) {
	using namespace snd; setup(); auto W = [ROM] (int a) { return ROM[a] | ROM[(a + 1) & 0xffff] << 8; }; auto rel = [ROM] (int a) { return a + 2 + (int8_t)ROM[a + 1]; }; std::map<int, const Op *> code; vector<int> todo{ W(0xfffa), W(0xfffc), W(0xfffe) };
	auto trace = [&] { while (!todo.empty()) { int a = todo.back(); todo.pop_back(); while (a >= 0x4000 && a < 0xfffa && !code.count(a)) { auto o = OPS.find(ROM[a]); if (o == OPS.end()) break; code[a] = &o->second; string f = o->second.flow; if (f == "br") todo.push_back(rel(a)); if (f == "jmp" || f == "jsr") todo.push_back(W(a + 1)); if (f == "jmp" || f == "dyn") break; a += o->second.ln; } } };
	trace(); for (auto [t, n] : { std::pair{ 0x472f, 0x15 }, { 0x50af, 0xbb - 0x80 }, { 0x61dc, 4 } }) for (int i = 0; i < n; i++) todo.push_back(W(t + 2 * i) + 1); trace();
	auto gen = [&] (int a, const Op &o) -> string { string O = o.ln > 1 ? F("0x%x", o.ln == 2 ? ROM[a + 1] : W(a + 1)) : "", f = o.flow; int nx = a + o.ln; auto go = [&] (int t) { return code.count(t) ? F("goto L%04X;", t) : F("{ s->pc = 0x%x; return; }", t); };
		if (f == "br") { int t = rel(a); return F("if (%s) { s->cyc -= %d; %s }", S(o.c), 1 + ((t ^ nx) >> 8 != 0), S(go(t))); } if (f == "jmp") return go(W(a + 1)); if (f == "jsr") return F("push(s, 0x%x); push(s, 0x%x); %s", (nx - 1) >> 8, (nx - 1) & 255, S(go(W(a + 1))));
		if (f == "dyn") { string d = dyn(ROM[a]); return d.empty() ? "{ s->pc = " + sub(o.c, O) + "; return; }" : rep(d, "P", F("0x%x", a)); } return sub(o.c, O); };
	string s = "// generated by tools/snd2c.py from the sound program ROM - do not edit\n#define SND_IMPL\n#include \"../snd6502.h\"\n#define I(p, n) case 0x##p: L##p: if (STOP(0x##p)) { SETPC(0x##p); continue; } s->cyc -= n;\n\nstatic void one(Snd *s) {   // any single instruction, for addresses that were not translated\n"
		"\tu16 P = s->pc, O = R16(s, P + 1); if (STOP(P)) return; s->interpreted++;\n\tswitch (R(s, P)) {\n";
	for (auto &[op, o] : OPS) { string c = o.c, f = o.flow, o1 = o.ln == 2 ? "O &= 0xff; " : ""; if (f == "br") c = "{ u16 n = P + 2, t = n + (int8_t)O; s->pc = n; if (" + c + ") { s->cyc -= 1 + ((t ^ n) >> 8 != 0); s->pc = t; } return; }", o1 = ""; else if (f == "jmp") c = "s->pc = O; return;"; else if (f == "jsr") c = "push(s, (P + 2) >> 8); push(s, P + 2); s->pc = O; return;";
		else if (f == "dyn") { string d = dyn(op); c = d.empty() ? "s->pc = " + c + "; return;" : d; } else c += F(" s->pc = P + %d; return;", o.ln); s += F("\tcase 0x%02x: s->cyc -= %d; ", op, o.cy) + o1 + c + "   // " + o.name + "\n"; }
	s += "\t}\n\ts->cyc -= 2; s->pc = P + 1;   // undocumented instruction: skipped\n}\n\nvoid snd_run(Snd *s) {\n\tfor (;;) {\n#ifndef SND_TEST\n\t\tif (s->cyc <= 0) return; if (s->nmi) { s->nmi = 0; snd_interrupt(s, 0xfffa); } else if (s->irq && !s->i) snd_interrupt(s, 0xfffe);\n#else\n\t\tif (s->stop) return;\n#endif\n\t\tswitch (s->pc) {\n\t\tdefault: one(s); continue;\n";
	int prev = -1; for (auto &[a, o] : code) { if (prev >= 0 && prev != a) s += "\t\t" + (code.count(prev) ? F("goto L%04X;", prev) : F("{ s->pc = 0x%x; continue; }", prev)) + "\n"; s += F("\t\tI(%04X, %d) ", a, o->cy) + rep(gen(a, *o), "return;", "continue;") + "   // " + o->name + "\n"; string f = o->flow; prev = f == "jmp" || f == "dyn" || f == "jsr" ? -1 : a + o->ln; }
	if (prev >= 0) s += F("\t\ts->pc = 0x%x; continue;\n", prev);
	return s + "\t\t} } }\nvoid snd_interrupt(Snd *s, u16 v) { push(s, s->pc >> 8); push(s, s->pc); push(s, getp(s)); s->i = 1; s->cyc -= 7; s->pc = R16(s, v); }\nvoid snd_reset_cpu(Snd *s) { s->i = 1; s->s -= 3; s->nmi = 0; s->bank = 0; s->cyc -= 7; s->pc = R16(s, 0xfffc); }\n"; }

// ---------------------------------------------------------------- ADSP-2100 3D program (tools/dsp2c.py)
namespace dsp {
static const u32 *P; static u32 B(u32 v, int p, int n = 1) { return v >> p & ((1u << n) - 1); }
static const char *const G0[] = { "ax0", "ax1", "mx0", "mx1", "ay0", "ay1", "my0", "my1", "si", "se", "ar", "mr.mr0", "mr.mr1", "mr.mr2", "sr.sr0", "sr.sr1" }, *const AX[] = { "ax0", "ax1", "ar", "mr.mr0", "mr.mr1", "mr.mr2", "sr.sr0", "sr.sr1" }, *const AY[] = { "ay0", "ay1", "af", "zero" },
	*const MX[] = { "mx0", "mx1", "ar", "mr.mr0", "mr.mr1", "mr.mr2", "sr.sr0", "sr.sr1" }, *const MY[] = { "my0", "my1", "mf", "zero" }, *const SX[] = { "si", "si", "ar", "mr.mr0", "mr.mr1", "mr.mr2", "sr.sr0", "sr.sr1" };
enum { ENTRY = 6, WAIT = 0x4D, DISPATCH = 0x186 }; enum K { PLAIN, JUMP, CALL, RET, DO, DISP };
struct I { string t; K k = PLAIN; int tgt = 0, c = 15; };
static string rd(int g, int r) { if (g == 0) return string("d->") + G0[r]; if (g < 3) return F("d->%c[%d]", "imll"[r >> 2], (r & 3) + 4 * (g - 1)); return r == 5 ? "d->cntr" : r == 6 ? "d->sb" : r == 7 ? "d->px" : r == 0 ? "d->astat" : (fail("3D program"), ""); }
static string wr(int g, int r, const string &v) {
	if (g == 0) return r == 9 ? "d->se = (int8_t)(" + v + ");" : r == 12 ? "set_mr1(d, " + v + ");" : r == 13 ? "d->mr.mr2 = (int8_t)(" + v + ");" : string("d->") + G0[r] + " = " + v + ";";
	if (g < 3) { if (r >= 12) fail("3D program"); return F("set_%c(d, %d, ", "iml"[r >> 2], (r & 3) + 4 * (g - 1)) + v + ");"; }
	return r == 5 ? "set_cntr(d, " + v + ");" : r == 6 ? "d->sb = (int32_t)((uint32_t)(" + v + ") << 27) >> 27;" : r == 7 ? "d->px = " + v + ";" : (fail("3D program"), ""); }
static string compute(u32 op) { int amf = B(op, 13, 5), f = amf & 15, to = B(op, 18); if (amf >= 16) return F("d->%s = alu(d, %d, d->%s, d->%s);", to ? "af" : "ar", f, AX[B(op, 8, 3)], AY[B(op, 11, 2)]); if (!f) return ""; return F("mac_%s(d, %d, d->%s, d->%s);", to ? "mf" : "mr", f, MX[B(op, 8, 3)], MY[B(op, 11, 2)]); }
static string shiftop(u32 op, const string &imm = "d->se") { return F("shift(d, %d, d->%s, ", B(op, 11, 4), SX[B(op, 8, 3)]) + imm + ");"; }
static string dag(u32 op, int g) { return F("dag(d, %d, %d)", B(op, 2, 2) + 4 * g, B(op, 0, 2) + 4 * g); }
static string J(std::initializer_list<string> l) { string r; for (auto &s : l) if (!s.empty()) r += (r.empty() ? "" : " ") + s; return r; }
static I ins(int pc) {
	u32 op = P[pc] & 0xffffff; int h = op >> 16, c = op & 15, reg = B(op, 4, 4); auto must = [&] (bool b) { if (!b) fail(F("3D program: %06X at %04X", op, pc)); };
	if (h == 0) return {}; if (h == 4) { must(!(op & 2)); return { op & 4 ? "pop_cntr(d);" : "" }; } if (h == 6) return { F("divs(d, d->%s, d->%s);", AX[B(op, 8, 3)], AY[B(op, 11, 2)]) }; if (h == 7) return { F("divq(d, d->%s);", AX[B(op, 8, 3)]) };
	if (h == 9) { int n = B(op, 2, 3); return { F("dag(d, %d, %d);", n, (n & 4) | (op & 3)) }; } if (h == 0xa) { must(!(op & 16)); return { "", RET, 0, c }; } if (h == 0xb) { must(pc == DISPATCH && c == 15 && !(op & 16)); return { "", DISP }; }
	if (h == 0xd) return { wr(B(op, 10, 2), reg, rd(B(op, 8, 2), c)) }; if (h == 0xe) return { shiftop(op), PLAIN, 0, c }; if (h == 0xf) return { shiftop(op, F("%d", (int8_t)(op & 255))) }; if (h == 0x10) return { J({ shiftop(op), wr(0, reg, rd(0, c)) }) };
	if (h >= 0x11 && h <= 0x13) { string a = dag(op, h != 0x12), mem = h == 0x11 ? "pm" : "dm"; return { B(op, 15) ? J({ mem + "_w(d, " + a + ", " + rd(0, reg) + ");", shiftop(op) }) : J({ shiftop(op), wr(0, reg, mem + "_r(d, " + a + ")") }) }; }
	int j = B(op, 4, 14); if (h >= 0x14 && h <= 0x17) return { "", DO, j, c }; if (h >= 0x18 && h <= 0x1b) return { "", JUMP, j, c }; if (h >= 0x1c && h <= 0x1f) return { "", CALL, j, c }; if (h >= 0x20 && h <= 0x27) return { compute(op), PLAIN, 0, c };
	if (h >= 0x28 && h <= 0x2f) return { J({ "{ uint16_t t = " + rd(0, c) + ";", compute(op), wr(0, reg, "t"), "}" }) };
	if (h >= 0x30 && h <= 0x3f) { int g = B(op, 18, 2); return { wr(g, c, c > 11 || g == 0 || g == 3 ? F("%d", j & 0x2000 ? j - 0x4000 : j) : F("0x%x", j)) }; } if (h >= 0x40 && h <= 0x4f) return { wr(0, c, F("0x%04x", B(op, 4, 16))) };
	if (h >= 0x50 && h <= 0x7f) { string mem = h < 0x60 ? "pm" : "dm", a = dag(op, h < 0x60 || h >= 0x70); return { B(op, 19) ? J({ mem + "_w(d, " + a + ", " + rd(0, reg) + ");", compute(op) }) : J({ compute(op), wr(0, reg, mem + "_r(d, " + a + ")") }) }; }
	if (h >= 0x80 && h <= 0x8f) return { wr(B(op, 18, 2), c, F("dm_r(d, 0x%04x)", j)) }; if (h >= 0x90 && h <= 0x9f) return { F("dm_w(d, 0x%04x, ", j) + rd(B(op, 18, 2), c) + ");" }; if (h >= 0xa0 && h <= 0xbf) return { "dm_w(d, " + dag(op, h >= 0xb0) + F(", 0x%04x);", B(op, 4, 16)) };
	must(h >= 0xc0); static const char *const Y[] = { "ay0", "ay1", "my0", "my1" }; return { J({ compute(op & ~(1u << 18)), wr(0, B(op, 18, 2), "dm_r(d, " + dag(op, 0) + ")"), string("d->") + Y[B(op, 20, 2)] + " = pm_r(d, " + dag(op >> 4, 1) + ");" }) }; }
static string function(int entry, std::set<int> &calls) {
	std::map<int, I> code; vector<int> work{ entry }; std::map<int, std::pair<int, int>> loops; std::set<int> labels;
	while (!work.empty()) { int pc = work.back(); work.pop_back(); if (pc < 0 || pc >= 0x2000) fail("3D program"); if (code.count(pc)) continue; const I &i = code[pc] = ins(pc); bool next = true;
		if (i.k == RET) next = i.c != 15; else if (i.k == JUMP) { if (i.tgt == ENTRY) next = false; else { work.push_back(i.tgt); next = i.c != 15; labels.insert(i.tgt); } } else if (i.k == CALL) calls.insert(i.tgt); else if (i.k == DISP) { next = false; for (int n = 0; n < 16; n++) work.push_back(DISPATCH + 1 + n), labels.insert(DISPATCH + 1 + n); }
		else if (i.k == DO) { auto v = std::pair(pc + 1, i.c); if (!loops.emplace(i.tgt, v).second && loops[i.tgt] != v) fail("3D program: loop"); labels.insert(pc + 1); } if (next) work.push_back(pc + 1); }
	string o = F("static void f_%04X(Dsp *d)\n{\n", entry); if (code.begin()->first != entry) { o += F("\tgoto L%04X;\n", entry); labels.insert(entry); } vector<std::pair<int, string>> body;
	for (auto n = code.begin(); n != code.end(); ++n) { int pc = n->first; const I &i = n->second; string line; bool flow = true;
		if (i.k == RET) line = "return;", flow = i.c != 15; else if (i.k == JUMP) line = i.tgt == ENTRY ? "return;" : F("goto L%04X;", i.tgt), flow = i.c != 15; else if (i.k == CALL) line = F("f_%04X(d);", i.tgt);
		else if (i.k == DISP) { line = "switch (d->i[4]) { "; for (int k = 0; k < 16; k++) line += F("%scase 0x%04X: goto L%04X;", k ? " " : "", DISPATCH + 1 + k, DISPATCH + 1 + k); line += F(" default: dsp_bad(d, 0x%04X); return; }", pc); flow = false; } else line = i.t;
		if (i.c != 15 && i.k != DO && !line.empty()) line = F("if (cond(d, %d)) { ", i.c) + line + " }"; if (pc == WAIT) line = "if (d->on_more) d->on_more(d); " + line;
		if (loops.count(pc)) line = F("{ int again = cond(d, %d); ", loops[pc].second) + line + F(" if (again) goto L%04X; }", loops[pc].first); else if (i.k == DO) line = F("// loop to %04X", i.tgt);
		static const struct { int pc; const char *a, *b; } SHIFT[] = { { 0x075B, "dm_r(d, dag(d, 1, 1))", "dsp_sh(d, dm_r(d, dag(d, 1, 1)), 0x94b)" }, { 0x0201, "d->mx0", "dsp_sh(d, d->mx0, d->i[0] + 1)" }, { 0x01B8, "d->ar", "dsp_sh(d, d->ar, d->i[1] + 1)" } };   // the shifted view, see dsp2c.py
		for (auto &q : SHIFT) if (q.pc == pc) { if (line.find(q.a) == string::npos) fail("3D program: view"); line = rep(line, q.a, q.b); }
		body.push_back({ pc, "d->cyc++; " + line }); if (flow && !code.count(pc + 1)) fail("3D program: end"); auto nn = std::next(n); if (flow && (nn == code.end() || nn->first != pc + 1)) body.push_back({ -1, F("goto L%04X;", pc + 1) }), labels.insert(pc + 1); }
	for (auto &b : body) { if (labels.count(b.first)) o += F("L%04X:;\n", b.first); o += "\t" + b.second + "\n"; } return o + "}\n\n"; }
}
string tr_dsp(const u32 *pm) {
	using namespace dsp; P = pm; std::map<int, string> done; vector<int> todo{ ENTRY }; while (!todo.empty()) { int e = todo.back(); todo.pop_back(); if (done.count(e)) continue; std::set<int> calls; string f = function(e, calls); done[e] = f; todo.insert(todo.end(), calls.begin(), calls.end()); }
	string s = "// GENERATED by tools/dsp2c.py from the game ROM's 3D program. Do not edit.\n#include \"../dsp.h\"\n\n"; for (auto &d : done) s += F("static void f_%04X(Dsp *d);\n", d.first); s += "\n"; for (auto &d : done) s += d.second; return s + F("void dsp_run_job(Dsp *d) { f_%04X(d); }\n", ENTRY); }

// ---------------------------------------------------------------- TMS34010 drawing program (tools/gsp2c.py)
namespace gsp {
static const uint8_t *M; static vector<string> OPS; static const i64 BASE = 0xFFC00000;
static const uint8_t *at(i64 a) { i64 o = (a - BASE) >> 3; if (o < 0 || o + 4 > 0x80000) fail("drawing program: address"); return M + o; }
static int W(i64 a) { auto p = at(a); return p[0] | p[1] << 8; } static i64 L(i64 a) { auto p = at(a); return p[0] | p[1] << 8 | p[2] << 16 | (i64)p[3] << 24; }
static string h(i64 v) { return F("0x%xu", (u32)v); }
struct I { string t; int cy = 0; i64 next = 0, tgt = -1; int stop = 0; };   // stop: 1 = nothing follows, 2 = goes elsewhere, comes back
struct Simple { const char *n; int cy; const char *t; };
static const Simple SIMPLE[] = {
	{ "add_xy", 1, "@D = addxy(g, @S, @D);" }, { "sub_xy", 1, "@D = subxy(g, @S, @D);" }, { "cmp_xy", 1, "cmpxy(g, @S, @D);" }, { "movx", 1, "@D = (@D & 0xffff0000u) | (u16)@S;" }, { "movy", 1, "@D = (@S & 0xffff0000u) | (u16)@D;" }, { "cvxyl", 3, "@D = xytol(g, @S, IO_CONVDP);" },
	{ "pixt_ri", 2, "g_wpix(g, @D, @S);" }, { "pixt_rixy", 4, "if (winpix(g, @D)) g_wpix(g, xytol(g, @D, IO_CONVDP), @S);" }, { "pixt_ir", 4, "{ u32 v = g_rpix(g, @S); @D = v; g->v = v != 0; }" }, { "pixt_ii", 4, "g_wpix(g, @D, g_rpix(g, @S));" }, { "pixt_ixyr", 6, "{ u32 v = g_rpix(g, xytol(g, @S, IO_CONVSP)); @D = v; g->v = v != 0; }" },
	{ "pixt_ixyixy", 7, "if (winpix(g, @D)) g_wpix(g, xytol(g, @D, IO_CONVDP), g_rpix(g, xytol(g, @S, IO_CONVSP)));" }, { "drav", 4, "if (winpix(g, @D)) g_wpix(g, xytol(g, @D, IO_CONVDP), B(9)); @D = XY(X(@D) + X(@S), Y(@D) + Y(@S));" },
	{ "add", 1, "@D = addg(g, @S, @D, 0);" }, { "addc", 1, "@D = addg(g, @S, @D, g->c);" }, { "sub", 1, "@D = subg(g, @D, @S, 0);" }, { "subb", 1, "@D = subg(g, @D, @S, g->c);" }, { "addk", 1, "@D = addg(g, @K, @D, 0);" }, { "subk", 1, "@D = subg(g, @D, @K, 0);" }, { "cmp", 1, "subg(g, @D, @S, 0);" }, { "neg", 1, "@D = subg(g, 0, @D, 0);" },
	{ "and", 1, "@D = zz(g, @D & @S);" }, { "andn", 1, "@D = zz(g, @D & ~@S);" }, { "or", 1, "@D = zz(g, @D | @S);" }, { "xor", 1, "@D = zz(g, @D ^ @S);" }, { "not", 1, "@D = zz(g, ~@D);" }, { "btst_k", 1, "g->z = !(@D >> @b & 1);" }, { "btst_r", 2, "g->z = !(@D >> (@S & 31) & 1);" }, { "movk", 1, "@D = @K;" }, { "move_rr", 1, "@D = nz0(g, @S);" },
	{ "sll_k", 1, "@D = sllg(g, @D, @k);" }, { "sll_r", 1, "@D = sllg(g, @D, @S & 31);" }, { "srl_k", 1, "@D = srlg(g, @D, @n);" }, { "srl_r", 1, "@D = srlg(g, @D, -@S & 31);" }, { "sra_k", 1, "@D = srag(g, @D, @n);" }, { "sra_r", 1, "@D = srag(g, @D, -@S & 31);" }, { "rl_k", 1, "@D = rlg(g, @D, @k);" }, { "rl_r", 1, "@D = rlg(g, @D, @S & 31);" },
	{ "lmo", 1, "{ u32 v = @S; g->z = !v; @D = v ? __builtin_clz(v) : 0; }" }, { "mpys", 20, "{ int w = g->f[1] & 31; s32 m = (s32)@S; if (w) m = (s32)((u32)m << (32 - w)) >> (32 - w); s64 q = (s64)m * (s32)@D; g->z = q == 0; g->n = (u64)q >> 63; @D = (u64)q >> 32; @1 = (u32)q; }" },
	{ "mpyu", 21, "{ int w = g->f[1] & 31; u32 m = @S; if (w) m &= 0xffffffffu >> (32 - w); u64 q = (u64)m * @D; g->z = q == 0; @D = q >> 32; @1 = (u32)q; }" }, { "divs", 40, "divsg(g, @S, &@D, &@1, @e);" }, { "divu", 37, "divug(g, @S, &@D, &@1, @e);" },
	{ "zext0", 1, "{ int w = g->f[0] & 31; if (w) @D &= 0xffffffffu >> (32 - w); zz(g, @D); }" }, { "zext1", 1, "{ int w = g->f[1] & 31; if (w) @D &= 0xffffffffu >> (32 - w); zz(g, @D); }" }, { "sext0", 3, "{ int w = g->f[0] & 31; if (w) @D = (u32)((s32)(@D << (32 - w)) >> (32 - w)); nz(g, @D); }" }, { "sext1", 3, "{ int w = g->f[1] & 31; if (w) @D = (u32)((s32)(@D << (32 - w)) >> (32 - w)); nz(g, @D); }" },
	{ "movb_rn", 1, "wbits(g, 8, @D, @S);" }, { "movb_nr", 3, "@D = nz0(g, (s32)(int8_t)rbits(g, 8, @S));" }, { "movb_nn", 3, "wbits(g, 8, @D, rbits(g, 8, @S));" }, { "getst", 1, "@D = getst(g);" }, { "putst", 3, "setst(g, @D);" }, { "pushst", 2, "push(g, getst(g));" }, { "popst", 8, "setst(g, pop(g));" }, { "nop", 1, ";" }, { "dint", 3, "g->ie = 0;" },
	{ "setf0", 1, "g->f[0] = @f;" }, { "setf1", 2, "g->f[1] = @f;" }, { "clrc", 1, "g->c = 0;" }, { "setc", 1, "g->c = 1;" }, { "emu", 6, ";" } };
static const Simple MOVES[] = { { "rn", 1, "wf(g, @F, @D, @S);" }, { "r_dn", 2, "@D -= finc(g, @F); wf(g, @F, @D, @S);" }, { "r_ni", 1, "wf(g, @F, @D, @S); @D += finc(g, @F);" }, { "nr", 3, "@D = nz0(g, rf(g, @F, @S));" }, { "dn_r", 4, "@S -= finc(g, @F); @D = nz0(g, rf(g, @F, @S));" }, { "ni_r", 3, "{ u32 v = rf(g, @F, @S); @S += finc(g, @F); @D = nz0(g, v); }" }, { "nn", 3, "wf(g, @F, @D, rf(g, @F, @S));" },
	{ "dn_dn", 4, "{ @S -= finc(g, @F); u32 v = rf(g, @F, @S); @D -= finc(g, @F); wf(g, @F, @D, v); }" }, { "ni_ni", 4, "{ u32 v = rf(g, @F, @S); @S += finc(g, @F); wf(g, @F, @D, v); @D += finc(g, @F); }" } };
static const std::map<string, const char *> CC = { { "UC", "1" }, { "P", "!g->n && !g->z" }, { "LS", "g->c | g->z" }, { "HI", "!g->c && !g->z" }, { "LT", "g->n != g->v" }, { "GE", "g->n == g->v" }, { "LE", "g->z || g->n != g->v" }, { "GT", "!g->z && g->n == g->v" }, { "C", "g->c" }, { "NC", "!g->c" }, { "EQ", "g->z" }, { "NE", "!g->z" }, { "V", "g->v" }, { "NV", "!g->v" }, { "N", "g->n" }, { "NN", "!g->n" } };
static const std::map<string, const char *> BLT = { { "fill_l", "g_fill(g, 0)" }, { "fill_xy", "g_fill(g, 1)" }, { "pixblt_b_l", "g_pixblt_b(g, 0)" }, { "pixblt_b_xy", "g_pixblt_b(g, 1)" }, { "pixblt_l_l", "g_pixblt(g, 0, 0)" }, { "pixblt_l_xy", "g_pixblt(g, 0, 1)" }, { "pixblt_xy_l", "g_pixblt(g, 1, 0)" }, { "pixblt_xy_xy", "g_pixblt(g, 1, 1)" } };
static I dec(i64 pc) {
	int op = W(pc); const string &name = OPS[op >> 4]; I i; i64 p = pc + 16; const i64 P = p; auto pw = [&] { int v = (int16_t)W(p); p += 16; return v; }; auto pl = [&] { i64 v = L(p); p += 32; return v; };
	string base = name; char rf = 'A'; { string n = ends(name, "x") ? name.substr(0, name.size() - 1) : name; for (int x = 0; x < 2; x++) { const string &q = x ? n : name; if (ends(q, "_a") || ends(q, "_b")) { rf = toupper(q.back()); base = q.substr(0, q.size() - 2); break; } } }
	int s = op >> 5 & 15, d = op & 15, k = op >> 5 & 31; char rd = ends(name, "x") ? "BA"[rf == 'B'] : rf; string RS = F("%c(%d)", rf, s), RD = F("%c(%d)", rd, d), RD1 = F("%c(%d)", rf, d | 1); char fl = starts(base, "move1") ? '1' : '0';
	auto fill = [&] (const char *t) { string r; for (; *t; t++) if (*t != '@') r += *t; else switch (*++t) { case 'S': r += RS; break; case 'D': r += RD; break; case '1': r += RD1; break; case 'K': r += F("%d", k ? k : 32); break; case 'k': r += F("%d", k); break; case 'n': r += F("%d", -k & 31); break; case 'b': r += F("%d", 31 - k); break; case 'e': r += d & 1 ? '0' : '1'; break; case 'f': r += F("%d", op & 63); break; case 'F': r += fl; break; } return r; };
	auto find = [] (const Simple *l, size_t n, const string &q) -> const Simple * { for (size_t j = 0; j < n; j++) if (q == l[j].n) return l + j; return 0; };
	const Simple *q = find(SIMPLE, std::size(SIMPLE), base); string &t = i.t; int &cy = i.cy; const char *D = RD.c_str(), *Sr = RS.c_str(); bool mv = starts(base, "move0_") || starts(base, "move1_"); string b = mv ? base.substr(6) : "";
	#define IS(x) (base == x)
	if (q) { cy = q->cy; if (IS("divs") && d & 1) cy = 39; t = fill(q->t); }
	else if (mv && (q = find(MOVES, std::size(MOVES), b))) cy = q->cy, t = fill(q->t);
	else if (mv) {
		if (b == "r_no") cy = 3, t = F("wf(g, %c, %s + %d, %s);", fl, D, pw(), Sr); else if (b == "no_r") cy = 5, t = F("%s = nz0(g, rf(g, %c, %s + %d));", D, fl, Sr, pw()); else if (b == "no_ni") cy = 5, t = F("wf(g, %c, %s, rf(g, %c, %s + %d)); %s += finc(g, %c);", fl, D, fl, Sr, pw(), D, fl);
		else if (b == "no_no") { cy = 5; int o1 = pw(), o2 = pw(); t = F("wf(g, %c, %s + %d, rf(g, %c, %s + %d));", fl, D, o2, fl, Sr, o1); } else if (b == "ra") cy = 3, t = F("wf(g, %c, %s, %s);", fl, S(h(pl())), D); else if (b == "ar") cy = 5, t = F("%s = nz0(g, rf(g, %c, %s));", D, fl, S(h(pl())));
		else if (b == "a_ni") cy = 5, t = F("wf(g, %c, %s, rf(g, %c, %s)); %s += finc(g, %c);", fl, D, fl, S(h(pl())), D, fl); else if (b == "aa" || b == "a") { cy = 7; i64 o1 = pl(), o2 = pl(); t = F("wf(g, %c, %s, rf(g, %c, %s));", fl, S(h(o2)), fl, S(h(o1))); } }
	else if IS("movb_r_no") cy = 3, t = F("wbits(g, 8, %s + %d, %s);", D, pw(), Sr); else if IS("movb_no_r") cy = 5, t = F("%s = nz0(g, (s32)(int8_t)rbits(g, 8, %s + %d));", D, Sr, pw()); else if IS("movb_no_no") { cy = 5; int o1 = pw(), o2 = pw(); t = F("wbits(g, 8, %s + %d, rbits(g, 8, %s + %d));", D, o2, Sr, o1); }
	else if IS("movb_ra") cy = 1, t = F("wbits(g, 8, %s, %s);", S(h(pl())), D); else if IS("movb_ar") cy = 5, t = F("%s = nz0(g, (s32)(int8_t)rbits(g, 8, %s));", D, S(h(pl()))); else if (name == "movb_aa" || IS("movb_a")) { cy = 6; i64 o1 = pl(), o2 = pl(); t = F("wbits(g, 8, %s, rbits(g, 8, %s));", S(h(o2)), S(h(o1))); }
	else if IS("movi_w") cy = 2, t = F("%s = nz0(g, %s);", D, S(h(pw()))); else if IS("movi_l") cy = 3, t = F("%s = nz0(g, %s);", D, S(h(pl()))); else if IS("addi_w") cy = 2, t = F("%s = addg(g, %s, %s, 0);", D, S(h(pw())), D); else if IS("addi_l") cy = 3, t = F("%s = addg(g, %s, %s, 0);", D, S(h(pl())), D);
	else if IS("subi_w") cy = 2, t = F("%s = subg(g, %s, %s, 0);", D, D, S(h(~pw()))); else if IS("subi_l") cy = 3, t = F("%s = subg(g, %s, %s, 0);", D, D, S(h(~pl()))); else if IS("cmpi_w") cy = 2, t = F("subg(g, %s, %s, 0);", D, S(h(~pw()))); else if IS("cmpi_l") cy = 3, t = F("subg(g, %s, %s, 0);", D, S(h(~pl())));
	else if IS("andi") cy = 3, t = F("%s = zz(g, %s & %s);", D, D, S(h(~pl()))); else if IS("ori") cy = 3, t = F("%s = zz(g, %s | %s);", D, D, S(h(pl()))); else if IS("xori") cy = 3, t = F("%s = zz(g, %s ^ %s);", D, D, S(h(pl())));
	else if IS("mmtm") { int l = W(P), c = 0; p += 16; for (int n = 0; n < 16; n++) if (l >> (15 - n) & 1) t += (c++ ? " " : "") + F("%s -= 32; wl(g, %s, %c(%d));", D, D, rf, n); cy = 2 + 4 * c; } else if IS("mmfm") { int l = W(P), c = 0; p += 16; for (int n = 15; n >= 0; n--) if (l >> n & 1) t += (c++ ? " " : "") + F("%c(%d) = rl(g, %s); %s += 32;", rf, n, D, D); cy = 3 + 4 * c; }
	else if (starts(base, "fill") || starts(base, "pixblt")) { bool sx = starts(name, "pixblt_xy"), dxy = ends(name, "_xy"); t = string(BLT.at(name)) + F("; if (g->p) { PAUSE(0x%X) CY(g->gfx); g->p = 0; ", (u32)pc); if (!starts(name, "fill")) t += sx ? "B(0) = XY(X(B(0)), Y(B(0)) + Y(B(7)));" : "B(0) += Y(B(7)) * B(1);"; t += dxy ? " B(2) = XY(X(B(2)), Y(B(2)) + Y(B(7))); }" : " B(2) += Y(B(7)) * B(3); }"; }
	else if (name == "line") t = F("if (!g->p) { g->p = 1; B(14) = %d; } if ((s32)B(10) > 0) { B(10)--; if (winchk(g) != 3 || inwin(g, B(2))) g_wpix(g, xytol(g, B(2), IO_CONVDP), B(9)); u32 inc; if ((s32)B(0) >= (s32)B(14)) { B(0) += Y(B(7)) * 2 - X(B(7)) * 2; inc = B(11); } else { B(0) += Y(B(7)) * 2; inc = B(12); } B(2) = XY(X(B(2)) + X(inc), Y(B(2)) + Y(inc)); CY(2); goto L%X; } g->p = 0;", op >> 7 & 1, (u32)pc);
	else if IS("call") cy = 3, t = F("push(g, 0x%X); pc = %s & ~15u; goto again;", (u32)P, D), i.stop = 2; else if (IS("callr") || IS("calla")) { if IS("callr") { int o = pw(); i.tgt = p + o * 16; cy = 3; } else i.tgt = pl() & ~15ll, cy = 4; t = F("push(g, 0x%X); goto L%X;", (u32)p, (u32)i.tgt); i.stop = 2; }
	else if (IS("dsj") || IS("dsjeq") || IS("dsjne")) { int o = pw(); i.tgt = p + o * 16; cy = 2; t = F("if (%s--%s) { CY(1); goto L%X; }", IS("dsj") ? "" : IS("dsjeq") ? "g->z && " : "!g->z && ", D, (u32)i.tgt); } else if IS("dsjs") i.tgt = P + (op & 0x400 ? -k : k) * 16, cy = 3, t = F("if (--%s) { CY(-1); goto L%X; }", D, (u32)i.tgt);
	else if IS("exgpc") cy = 2, t = F("pc = %s & ~15u; %s = 0x%X; goto again;", D, D, (u32)P), i.stop = 2; else if IS("jump") cy = 2, t = F("pc = %s & ~15u; goto again;", D), i.stop = 1; else if (name == "rets") cy = 7, t = F("pc = pop(g) & ~15u; SP += %d; goto again;", (op & 31) * 16), i.stop = 1;
	else if (name == "reti") cy = 11, t = "{ u32 s = pop(g); pc = pop(g) & ~15u; setst(g, s); goto again; }", i.stop = 1; else if (name == "eint") cy = 3, t = F("g->ie = 1; pc = 0x%X; g->pc = pc; gsp_irq(g); pc = g->pc; goto again;", (u32)P), i.stop = 2;
	else if (starts(name, "j_") && name.size() > 4 && name[name.size() - 2] == '_' && strchr("08x", name.back())) { string cc = name.substr(2, name.find('_', 2) - 2); int c1 = 2, c0 = 1; if (op & 15 || (name.back() == 'x' && (op & 255) != 0 && (op & 255) != 0x80)) i.tgt = P + (((op & 255) ^ 128) - 128) * 16; else if (name.back() == '0') { int o = pw(); i.tgt = p + o * 16; c1 = 3; c0 = 2; } else if (name.back() == '8') i.tgt = pl() & ~15ll, c1 = 3, c0 = 4;
		cy = c0; if (!CC.count(cc)) fail("drawing program: " + name); t = F("if (%s) { CY(%d); goto L%X; }", CC.at(cc), c1 - c0, (u32)i.tgt); if (cc == "UC") i.stop = 1; }
	if (t.empty()) fail(F("drawing program: %s at %08X", S(name), (u32)pc)); i.next = p; return i; }
}
string tr_gsp(const uint8_t *ram) {
	using namespace gsp; M = ram; if (OPS.empty()) for (const char *p = t_ops; *p; ) { const char *e = strchr(p, '\n'); if (!e) e = p + strlen(p); OPS.emplace_back(p, e); p = *e ? e + 1 : e; } OPS.resize(4096);
	vector<i64> work{ 0xFFF40000, L(0xFFFFFFE0), L(0xFFFFFEA0), L(0xFFFFFEC0) }; for (int k = 0; k < 16; k++) work.push_back(L(0xFFF470E0 + 32 * k)); for (int k = 0; k < 4; k++) work.push_back(L(0xFFF47390 + 32 * k)); work.push_back(0xFFF45C60); work.push_back(0xFFF45DF0); for (i64 a = 0xFFFFFC00; a < 0xFFFFFFE0; a += 32) work.push_back(L(a));
	std::map<i64, I> code; while (!work.empty()) { i64 a = work.back(); work.pop_back(); if (code.count(a)) continue; if (a < 0xFFF40000 || a >= 0xFFF60000) fail(F("drawing program: target %08X", (u32)a)); I &i = code[a] = dec(a); if (i.tgt >= 0) work.push_back(i.tgt); if (i.stop != 1) work.push_back(i.next); }
	string s = "// GENERATED by tools/gsp2c.py from the game's drawing program. Do not edit.\n#include \"../gsp.h\"\nvoid gsp_run(Gsp *g)\n{\n\tu32 pc = g->pc;\nagain:\n\tswitch ((pc - 0xFFF40000u) >> 4) {\n"; int n = 0; string words;
	for (auto k = code.begin(); k != code.end(); ++k) { u32 a = k->first; I &i = k->second; s += F("\tcase 0x%X: L%X: STEP(0x%X) ", (a - 0xFFF40000u) >> 4, a, a) + (i.cy ? F("CY(%d); ", i.cy) : "") + i.t + "\n"; auto nk = std::next(k); if (!i.stop && !(nk != code.end() && nk->first == i.next)) s += F("\t\tgoto L%X;\n", (u32)i.next); for (i64 x = k->first; x < i.next; x += 16) words += F("0x%X,0x%X,", (u32)x, W(x)), n++; words += "\n"; }
	return s + "\t}\n\tg->pc = pc; g->cyc = 0; gsp_bad(g, pc, \"untranslated code\");\n}\n// program words this translation was made from (address, value): checked before the first run\n" + F("const u32 gsp_code_n = %d;\n", n) + "const u32 gsp_code[] = {\n" + words + "};\n"; }
