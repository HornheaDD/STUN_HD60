#!/usr/bin/env python3
"""Translate the game's 68010 program to C, one C function per routine.
usage: m68k2c.py main.bin hints.txt outdir     (hints = hex addresses known to be code)"""
import struct, sys, os, collections
ROM = open(sys.argv[1], 'rb').read(); END = 0xC0000
W = lambda a: struct.unpack_from('>H', ROM, a)[0]
L = lambda a: struct.unpack_from('>I', ROM, a)[0]
SW = lambda a: struct.unpack_from('>h', ROM, a)[0]
SX = {1: 'XB', 2: 'XW', 4: ''}; SET = {1: 'SB', 2: 'SW'}
CC = ['1', '0', '!(R->c | R->z)', '(R->c | R->z)', '!R->c', 'R->c', '!R->z', 'R->z', '!R->v', 'R->v', '!R->n', 'R->n',
      '(R->n == R->v)', '(R->n != R->v)', '(!R->z && R->n == R->v)', '(R->z || R->n != R->v)']
class Bad(Exception): pass
D = lambda n: 'R->d[%d]' % n
A = lambda n: 'R->a[%d]' % n
h = lambda v: '0x%x' % v if v > 9 else '%d' % v
def setd(n, s, v): return '%s = %s;' % (D(n), v) if s == 4 else '%s(%s, %s);' % (SET[s], D(n), v)
def rdn(s, a): return 'r%d(R, %s)' % (s * 8, a)

class Ins:
    """decoder for one instruction; .t = C text, .flow = (kind, target)"""
    def __init__(self, pc):
        self.start = self.pc = pc; self.op = self.w(); self.t = []; self.kind = None; self.target = None; self.cond = None
        self.decode(); self.next = self.pc
    def w(self): v = W(self.pc); self.pc += 2; return v
    def l(self): v = L(self.pc); self.pc += 4; return v
    def imm(self, s): return self.w() & 0xff if s == 1 else self.w() if s == 2 else self.l()
    def index(self, base):
        e = self.w()
        if e & 0x100: raise Bad
        r = (A if e & 0x8000 else D)(e >> 12 & 7); r = r if e & 0x800 else 'XW(%s)' % r
        d = e & 255; d = d - 256 if d > 127 else d
        return base, r, d
    def ea(self, m, r, s, name='ea', ok='dai+-DXWLpqI'):
        """returns ('d',n) ('a',n) ('i',value) ('m',addr expr); emits address computation"""
        k = 'dai+-DX'[m] if m < 7 else ('WLpqI' + '???')[r]
        if k not in ok: raise Bad
        step = 2 if s == 1 and r == 7 else s
        if k == 'd': return 'd', r
        if k == 'a':
            if s == 1: raise Bad
            return 'a', r
        if k == 'I': return 'i', self.imm(s)
        if k == 'i': e = A(r)
        elif k == '+': self.t.append('u32 %s = %s; %s += %d;' % (name, A(r), A(r), step)); return 'm', name
        elif k == '-': self.t.append('%s -= %d; u32 %s = %s;' % (A(r), step, name, A(r))); return '-', name
        elif k == 'D': d = SW(self.pc); self.pc += 2; e = '%s %s %d' % (A(r), '-' if d < 0 else '+', abs(d))
        elif k == 'X': _, x, d = self.index(None); e = '%s + %s %s %d' % (A(r), x, '-' if d < 0 else '+', abs(d))
        elif k == 'W': e = h(SW(self.pc) & 0xffffffff) + 'u'; self.pc += 2
        elif k == 'L': e = h(self.l()) + 'u'
        elif k == 'p': b = self.pc; e = h((b + SW(b)) & 0xffffffff) + 'u'; self.pc += 2
        elif k == 'q': b = self.pc; _, x, d = self.index(None); e = '%s + %s' % (h((b + d) & 0xffffffff) + 'u', x); self.pcx = b + d
        self.t.append('u32 %s = %s;' % (name, e)); return 'm', name
    def rd(self, e, s):
        k, v = e
        return {'d': lambda: D(v), 'a': lambda: A(v), 'i': lambda: h(v) + 'u'}.get(k, lambda: rdn(s, v))()
    def wr(self, e, s, v, movepd=False):
        k, n = e
        if k == 'd': self.t.append(setd(n, s, v))
        elif k == 'a': raise Bad
        elif k == 'i': raise Bad
        else: self.t.append('w%d%s(R, %s, %s);' % (s * 8, 'r' if movepd and k == '-' and s == 4 else '', n, v))
    def rmw(self, m, r, s, expr, ok='di+-DXWL'):
        e = self.ea(m, r, s, ok=ok)
        if e[0] == 'd': self.t.append('u32 d = %s;' % D(r))
        else: self.t.append('u32 d = %s;' % rdn(s, e[1]))
        self.wr(e, s, expr)
    def decode(self):
        op = self.op; hi = op >> 12; m, r = op >> 3 & 7, op & 7; x = op >> 9 & 7; sz = {0: 1, 1: 2, 2: 4}.get(op >> 6 & 3); T = self.t
        if hi == 0:
            if op & 0x100:
                if m == 1:   # MOVEP
                    d = SW(self.pc); self.pc += 2; T.append('u32 e = %s + %d;' % (A(r), d)); n = 4 if op & 0x40 else 2
                    if op & 0x80:
                        for i in range(n): T.append('w8(R, e + %d, %s >> %d);' % (2 * i, D(x), 8 * (n - 1 - i)))
                    else:
                        T.append('u32 v = r8(R, e);' + ''.join(' v = v << 8 | r8(R, e + %d);' % (2 * i) for i in range(1, n))); T.append(setd(x, n, 'v'))
                    return
                return self.bit(op >> 6 & 3, m, r, D(x))
            if x == 4: b = self.w() & 0xff; return self.bit(op >> 6 & 3, m, r, h(b))
            if x == 7 or sz is None: raise Bad
            if op & 0xff in (0x3c, 0x7c):
                v = self.imm(sz); o = {0: '|', 1: '&', 5: '^'}.get(x)
                if not o: raise Bad
                if op & 0x40: T.append('setsr(R, getsr(R) %s %s);' % (o, h(v))); self.kind = 'sr'
                else: T.append('setccr(R, getsr(R) %s %s);' % (o, h(v)))
                return
            v = h(self.imm(sz)) + 'u'
            if x == 6: e = self.ea(m, r, sz, ok='di+-DXWLpq'); T.append('cmp(R, %d, %s, %s);' % (sz, v, self.rd(e, sz))); return
            f = {0: 'tst(R, %d, d | %s)', 1: 'tst(R, %d, d & %s)', 5: 'tst(R, %d, d ^ %s)'}.get(x)
            return self.rmw(m, r, sz, f % (sz, v) if f else '%s(R, %d, %s, d)' % ('sub' if x == 2 else 'add', sz, v))
        if hi in (1, 2, 3):
            s = {1: 1, 3: 2, 2: 4}[hi]; src = self.ea(m, r, s, 'es'); dm = op >> 6 & 7
            if dm == 1:
                if s == 1: raise Bad
                T.append('%s = %s(%s);' % (A(x), SX[s] if s == 2 else '', self.rd(src, s))); return
            T.append('u32 v = %s;' % self.rd(src, s)); e = self.ea(dm, x, s, 'ed', ok='di+-DXWL')
            self.wr(e, s, 'v', True); T.append('tst(R, %d, v);' % s); return
        if hi == 4: return self.misc(op, m, r, x, sz)
        if hi == 5:
            q = x or 8
            if sz is None:
                cc = op >> 8 & 15
                if m == 1:
                    b = self.pc; self.target = b + SW(b); self.pc += 2; self.kind = 'dbcc'
                    self.cond = CC[cc]; self.reg = r; return
                e = self.ea(m, r, 1, ok='di+-DXWL'); self.wr(e, 1, '%s ? 0xff : 0' % CC[cc]); return
            o = 'sub' if op & 0x100 else 'add'
            if m == 1:
                if sz == 1: raise Bad
                T.append('%s %s= %d;' % (A(r), '-' if op & 0x100 else '+', q)); return
            return self.rmw(m, r, sz, '%s(R, %d, %d, d)' % (o, sz, q))
        if hi == 6:
            b = self.pc; d = op & 255
            if d == 255: raise Bad
            if d == 0: d = SW(b); self.pc += 2
            elif d > 127: d -= 256
            self.target = b + d; cc = op >> 8 & 15
            if self.target & 1 or not 0 <= self.target < END: raise Bad
            self.kind = 'bra' if cc == 0 else 'bsr' if cc == 1 else 'bcc'; self.cond = CC[cc]; return
        if hi == 7:
            if op & 0x100: raise Bad
            v = op & 255; v = v | 0xffffff00 if v & 128 else v; T.append('%s = tst(R, 4, 0x%xu);' % (D(x), v)); return
        if hi in (8, 0xC):
            if op & 0xc0 == 0xc0:
                e = self.ea(m, r, 2, ok='di+-DXWLpqI'); s = self.rd(e, 2)
                if hi == 0xC: T.append('%s = tst(R, 4, %s);' % (D(x), '(u32)((s32)(s16)%s * (s16)%s)' % (s, D(x)) if op & 0x100 else '(u32)(u16)%s * (u16)%s' % (s, D(x)))); return
                T.append('u32 s = (u16)%s;' % s); T.append('if (!s) { u32 q = m68_exc(R, 5, %s); if (q != %s) return q; }' % (h(self.pc), h(self.pc)))
                T.append('else %s;' % ('divs(R, &%s, (s16)s)' % D(x) if op & 0x100 else 'divu(R, &%s, s)' % D(x))); return
            if op & 0x1f0 == 0x100:
                f = 'sbcd' if hi == 8 else 'abcd'
                if m == 0: T.append(setd(x, 1, '%s(R, %s, %s)' % (f, D(r), D(x)))); return
                es = self.ea(4, r, 1, 'es'); T.append('u32 s = r8(R, es);'); ed = self.ea(4, x, 1, 'ed'); T.append('w8(R, ed, %s(R, s, r8(R, ed)));' % f); return
            if hi == 0xC and op & 0x1f8 in (0x140, 0x148, 0x188):
                a, b = {0x140: (D(x), D(r)), 0x148: (A(x), A(r)), 0x188: (D(x), A(r))}[op & 0x1f8]; T.append('u32 t = %s; %s = %s; %s = t;' % (a, a, b, b)); return
            o = '|' if hi == 8 else '&'
            if op & 0x100: return self.rmw(m, r, sz, 'tst(R, %d, d %s %s)' % (sz, o, D(x)), ok='i+-DXWL')
            e = self.ea(m, r, sz, ok='di+-DXWLpqI'); T.append(setd(x, sz, 'tst(R, %d, %s %s %s)' % (sz, D(x), o, self.rd(e, sz)))); return
        if hi in (9, 0xD):
            f = 'sub' if hi == 9 else 'add'
            if sz is None:
                s = 4 if op & 0x100 else 2; e = self.ea(m, r, s); T.append('u32 s = %s(%s); %s %s= s;' % (SX[s], self.rd(e, s), A(x), '-' if hi == 9 else '+')); return
            if op & 0x100 and m < 2:
                if m == 0: T.append(setd(x, sz, '%sx(R, %d, %s, %s)' % (f, sz, D(r), D(x)))); return
                es = self.ea(4, r, sz, 'es'); T.append('u32 s = %s;' % rdn(sz, 'es')); ed = self.ea(4, x, sz, 'ed')
                T.append('w%d(R, ed, %sx(R, %d, s, %s));' % (sz * 8, f, sz, rdn(sz, 'ed'))); return
            if op & 0x100: return self.rmw(m, r, sz, '%s(R, %d, %s, d)' % (f, sz, D(x)), ok='i+-DXWL')
            e = self.ea(m, r, sz); T.append('u32 s = %s;' % self.rd(e, sz)); T.append(setd(x, sz, '%s(R, %d, s, %s)' % (f, sz, D(x)))); return
        if hi == 0xB:
            if sz is None: s = 4 if op & 0x100 else 2; e = self.ea(m, r, s); T.append('u32 s = %s(%s); cmp(R, 4, s, %s);' % (SX[s], self.rd(e, s), A(x))); return
            if op & 0x100:
                if m == 1: self.ea(3, r, sz, 'es'); T.append('u32 s = %s;' % rdn(sz, 'es')); self.ea(3, x, sz, 'ed'); T.append('cmp(R, %d, s, %s);' % (sz, rdn(sz, 'ed'))); return
                return self.rmw(m, r, sz, 'tst(R, %d, d ^ %s)' % (sz, D(x)))
            e = self.ea(m, r, sz); T.append('cmp(R, %d, %s, %s);' % (sz, self.rd(e, sz), D(x))); return
        if hi == 0xE:
            if sz is None:
                if op & 0x800: raise Bad
                return self.rmw(m, r, 2, 'shf(R, %d, 2, 1, d)' % ((op >> 8 & 1) * 4 + (op >> 9 & 3)), ok='i+-DXWL')
            cnt = D(x) if op & 0x20 else str(x or 8); T.append(setd(r, sz, 'shf(R, %d, %d, %s, %s)' % ((op >> 8 & 1) * 4 + (op >> 3 & 3), sz, cnt, D(r)))); return
        raise Bad
    def bit(self, o, m, r, n):
        if m == 0:
            self.t.append('u32 b = 1u << (%s & 31); R->z = !(%s & b);' % (n, D(r))); e = D(r)
            if o: self.t.append('%s %s b;' % (e, {1: '^=', 2: '&= ~', 3: '|='}[o]))
            return
        e = self.ea(m, r, 1, ok='i+-DXWL' + ('pqI' if o == 0 else '')); self.t.append('u32 b = 1u << (%s & 7), d = %s; R->z = !(d & b);' % (n, self.rd(e, 1)))
        if o: self.wr(e, 1, 'd %s b' % {1: '^', 2: '& ~', 3: '|'}[o])
    def misc(self, op, m, r, x, sz):
        T = self.t
        if op & 0x1c0 == 0x1c0: e = self.ea(m, r, 4, ok='iDXWLpq'); T.append('%s = %s;' % (A(x), e[1])); return
        if op & 0x100: raise Bad
        g = op >> 8 & 15
        if g in (0, 2, 4, 6) and sz:
            if g == 2: e = self.ea(m, r, sz, ok='di+-DXWL'); self.wr(e, sz, '0'); T.append('tst(R, %d, 0);' % sz); return
            return self.rmw(m, r, sz, {0: 'subx(R, %d, d, 0)', 4: 'sub(R, %d, d, 0)', 6: 'tst(R, %d, ~d)'}[g] % sz)
        if op & 0xffc0 == 0x40c0: e = self.ea(m, r, 2, ok='di+-DXWL'); self.wr(e, 2, 'getsr(R)'); return
        if op & 0xffc0 == 0x42c0: e = self.ea(m, r, 2, ok='di+-DXWL'); self.wr(e, 2, 'getsr(R) & 0x1f'); return
        if op & 0xffc0 == 0x44c0: e = self.ea(m, r, 2); T.append('setccr(R, %s);' % self.rd(e, 2)); return
        if op & 0xffc0 == 0x46c0: e = self.ea(m, r, 2); T.append('setsr(R, %s);' % self.rd(e, 2)); return
        if op & 0xfff8 == 0x4840: T.append('%s = tst(R, 4, %s >> 16 | %s << 16);' % (D(r), D(r), D(r))); return
        if op & 0xffc0 == 0x4840: e = self.ea(m, r, 4, ok='iDXWLpq'); T.append('push32(R, %s);' % e[1]); return
        if op & 0xfff8 == 0x4880: T.append('%s;' % setd(r, 2, 'tst(R, 2, XB(%s))' % D(r)).rstrip(';')); return
        if op & 0xfff8 == 0x48c0: T.append('%s = tst(R, 4, XW(%s));' % (D(r), D(r))); return
        if op & 0xff80 in (0x4880, 0x4c80):
            s = 4 if op & 0x40 else 2; mask = self.w(); load = op & 0x400; rg = lambda i: D(i) if i < 8 else A(i - 8)
            if load:
                if m == 3: T.append('u32 ea = %s;' % A(r)); 
                else: self.ea(m, r, 4, ok='iDXWLpq')
                for i in range(16):
                    if mask >> i & 1: T.append('%s = %s(%s); ea += %d;' % (rg(i), SX[s] if s == 2 else '', rdn(s, 'ea'), s))
                if m == 3: T.append('%s = ea;' % A(r))
            elif m == 4:
                T.append('u32 ea = %s;' % A(r))
                for i in range(16):
                    if mask >> i & 1: T.append('ea -= %d; w%d%s(R, ea, %s);' % (s, s * 8, 'r' if s == 4 else '', rg(15 - i)))
                T.append('%s = ea;' % A(r))
            else:
                self.ea(m, r, 4, ok='iDXWL')
                for i in range(16):
                    if mask >> i & 1: T.append('w%d(R, ea, %s); ea += %d;' % (s * 8, rg(i), s))
            return
        if op == 0x4afc: raise Bad
        if op & 0xffc0 == 0x4ac0: return self.rmw(m, r, 1, 'tst(R, 1, d) | 0x80')
        if g == 10 and sz: e = self.ea(m, r, sz, ok='di+-DXWL'); T.append('tst(R, %d, %s);' % (sz, self.rd(e, sz))); return
        if op & 0xfff8 == 0x4e50: d = SW(self.pc); self.pc += 2; T.append('push32(R, %s); %s = %s; %s %s= %d;' % (A(r), A(r), A(7), A(7), '-' if d < 0 else '+', abs(d))); return
        if op & 0xfff8 == 0x4e58: T.append('%s = %s; { u32 v = pop32(R); %s = v; }' % (A(7), A(r), A(r))); return
        if op & 0xfff8 == 0x4e60: T.append('R->usp = %s;' % A(r)); return
        if op & 0xfff8 == 0x4e68: T.append('%s = R->usp;' % A(r)); return
        if op in (0x4e70, 0x4e71): return      # RESET (pulses the reset line of other chips), NOP
        if op == 0x4e75: self.kind = 'rts'; return
        if op == 0x4e73: self.kind = 'rte'; return
        if op == 0x4e72: v = self.w(); self.kind = 'stop'; T.append('setsr(R, %s);' % h(v)); return
        if op == 0x4e7b:
            e = self.w()
            if e & 0xfff != 0x801: raise Bad
            T.append('R->vbr = %s;' % (A if e & 0x8000 else D)(e >> 12 & 7)); return
        if op & 0xff80 == 0x4e80:
            self.kind = 'jmp' if op & 0x40 else 'jsr'; k = m if m < 7 else 7 + r
            e = self.ea(m, r, 4, ok='iDXWLpq'); self.jea = e[1]
            if k in (7, 8, 9):
                t = int(T[-1].split('=')[1].strip().rstrip(';u'), 16) & 0xffffff; self.target = t; T.pop()
                if t >= END or t & 1: raise Bad
            elif k == 10 and self.kind == 'jmp': self.kind = 'switch'
            return
        raise Bad

CYT = [(int(a, 16), int(b, 16), int(c)) for a, b, c in (l.split() for l in open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'm68k_cycles.txt')))]
cyc_cache = {}
def cycles(i):
    op = i.op
    if op not in cyc_cache: cyc_cache[op] = next((c for m, k, c in CYT if op & k == m), 4)
    c = cyc_cache[op]
    if op & 0xf000 == 0xe000 and op & 0xc0 != 0xc0 and not op & 0x20: c += 2 * (op >> 9 & 7 or 8)
    if op & 0xfb80 == 0x4880 and op & 0x38: c += bin(W(i.start + 2)).count('1') * (8 if op & 0x40 else 4)
    return c
cache = {}
def ins(pc):
    if pc not in cache:
        try: cache[pc] = Ins(pc) if 0 <= pc < END - 10 else None
        except Bad: cache[pc] = None
    return cache[pc]
def switch_targets(pc, prev):
    """compiled C switch: cmp #max / add.w d,d / move.w tab(pc,d),d / jmp base(pc,d)"""
    j = ins(pc); base = j.pcx; mv = ins(prev); assert mv and mv.op & 0xf1ff == 0x303b, hex(pc); tab = mv.pcx; first = pc + 4; lim = None; off = 0
    for a in range(prev - 2, prev - 24, -2):
        w = W(a)
        if w & 0xfff8 == 0x0c40 and lim is None: lim = W(a + 2)
        if (w & 0xfff8 == 0x0440 or w & 0xf1ff == 0x907c) and lim is None: off = W(a + 2)
        if w & 0xf100 == 0x7000 and lim is None and W(a + 2) & 0xf1f8 == 0xb080: lim = w & 0xff
    assert lim is not None, 'no bound at %06X' % pc
    n0 = max(0, (first - tab) // 2); out = {}
    for i in range(n0, lim - off + 1):
        out[SW(tab + 2 * i) & 0xffff] = (base + SW(tab + 2 * i))
    return base, out

entries = set(); hints = [int(x, 16) for x in open(sys.argv[2]).read().split()]
for v in list(range(1, 64)) + []:
    for b in (0, 0x20000):
        t = L(b + 4 * v)
        if 0x200 <= t < END and not t & 1: entries.add(t)
isfn = lambda a: W(a) in (0x4e56, 0x48e7) and W(a - 2) in (0x4e75, 0x4e73, 0x4e71)   # LINK / MOVEM right after another routine's end
entries |= {a for a in hints if isfn(a)}
funcs, swinfo = {}, {}
def reach(e):
    code, work, prev = {}, [e], {}
    while work:
        pc = work.pop()
        if pc in code: continue
        i = code[pc] = ins(pc)
        if i is None: continue
        nx = []
        if i.kind in ('rts', 'rte'): pass
        elif i.kind in ('bra', 'jmp'): nx = [i.target] if i.target is not None else []
        elif i.kind == 'switch':
            try: swinfo[pc] = switch_targets(pc, prev[pc]); nx = list(swinfo[pc][1].values())
            except (AssertionError, KeyError, AttributeError) as x: print('switch?', hex(pc), x); swinfo[pc] = (i.pcx, {})
        else:
            nx = [i.next] + ([i.target] if i.kind in ('bcc', 'dbcc') else [])
            if i.kind in ('bsr', 'jsr') and i.target is not None and i.target not in entries: entries.add(i.target); new.append(i.target)
        for n in nx:
            if n in entries and n != e: continue
            prev.setdefault(n, pc); work.append(n)
    return code
new = []; covered = set()
def close():
    todo = sorted(entries)
    while todo:
        e = todo.pop()
        funcs[e] = reach(e); todo += new; new.clear()
close()
while True:       # a later-discovered entry may sit inside an earlier routine: redo until stable; then add hinted code still missing
    before = set(entries); funcs.clear(); close()
    cov = set().union(*(set(c) for c in funcs.values()))
    miss = [a for a in sorted(hints) if a not in cov and ins(a)]
    if miss: entries.add(miss[0])
    elif entries == before: break
def body(e, code):
    out = ['u32 f_%06X(M68 *R, u32 pc)' % e, '{', '\tswitch (pc) {']; pcs = sorted(code)
    for i in range(0, len(pcs), 6): out.append('\t' + ' '.join('case 0x%X: goto L%X;' % (p, p) for p in pcs[i:i + 6]))
    out += ['\t}', '\treturn m68_bad(R, pc);']
    go = lambda t: 'goto L%X;' % t if t in code else 'return f_%06X(R, 0x%X);' % (t, t) if t in funcs else 'return m68_bad(R, 0x%X);' % t
    for k, pc in enumerate(pcs):
        i = code[pc]
        if i is None: out.append('L%X: return m68_bad(R, 0x%X);' % (pc, pc)); continue
        t = ' '.join(i.t); fall = True; s = ''
        if i.kind == 'bra' or i.kind == 'jmp':
            s = go(i.target) if i.target is not None else '{ %s return m68_go(R, %s); }' % (t, i.jea); fall = False
        elif i.kind == 'bcc': s = 'if (%s) %s' % (i.cond, go(i.target))
        elif i.kind == 'dbcc': s = 'if (!%s) { u32 t = (%s - 1) & 0xffff; SW(%s, t); if (t != 0xffff) %s }' % (i.cond, D(i.reg), D(i.reg), go(i.target))
        elif i.kind in ('bsr', 'jsr'):
            if i.target is not None: s = 'CALL(f_%06X, 0x%X, 0x%X)' % (i.target, i.target, i.next)
            else: s = '{ %s CALL(m68_go, %s, 0x%X) }' % (t, i.jea, i.next)
        elif i.kind == 'rts': s = 'return pop32(R);'; fall = False
        elif i.kind == 'rte': s = '{ if (r16(R, R->a[7] + 6) >> 12) return m68_bad(R, 0x%X); u32 sr = pop16(R), p = pop32(R); R->a[7] += 2; setsr(R, sr); R->rte = 1; return p; }' % pc; fall = False
        elif i.kind == 'stop': s = '%s return m68_stop(R, 0x%X);' % (t, i.next); fall = False
        elif i.kind == 'switch':
            base, tg = swinfo[pc]
            s = '{ %s switch (%s & 0xffffff) { %s } return m68_bad(R, ea); }' % (t, i.jea, ' '.join('case 0x%X: %s' % (a, go(a)) for a in sorted(set(tg.values())))); fall = False
        else: s = '{ %s }' % t if t else ';'
        if i.kind == 'bcc' and i.op & 255: s += ' R->cyc += 4;'
        if i.op & 0xf0e0 in (0xe020, 0xe060, 0xe0a0): s = 'R->cyc -= 2 * (%s & 63); ' % D(i.op >> 9 & 7) + s
        if pc in (0x262C8, 0x2683A, 0x26BE4, 0x2A42A): assert 'push32(R, ea)' in s; s = s.replace('push32(R, ea)', 'push32(R, R->free_play ? ea + 14 : ea)')   # "Credits: %s %s": free play prints its empty end instead
        if pc == 0x262C8: s = s.replace('push32(R, ', 'push32(R, R->credit && R->d[4] == 0x1f ? R->credit + (R->free_play ? 0 : 0x40) : ')   # title screen: the port's own line (texts in board.c)
        if pc in (0x418D4, 0x419D4): s = '{ if (R->free_play) R->d[0] = 0xe0; } ' + s   # the two places that ask for the coin setting: E0 = the arcade's own Free Play
        c = '%d' % cycles(i)
        if 0x2276A <= pc <= 0x22950 or 0x225B0 <= pc <= 0x225CC: c = '(R->quick ? %d : %d)' % (max(1, cycles(i) // 8), cycles(i))   # picture unpacker: the game runs it only while it waits for the graphics chips, and ours are faster
        out.append('L%X: I(0x%X, %s) %s' % (pc, pc, c, s))
        if fall and not (k + 1 < len(pcs) and pcs[k + 1] == i.next): out.append('\t' + go(i.next))
    return out + ['}', '']
od = sys.argv[3]; os.makedirs(od, exist_ok=True)
fl = sorted(funcs); owner = {}
for e in fl:
    for p in funcs[e]: owner.setdefault(p, e)
owner.update({e: e for e in fl})
with open(od + '/game_gen.h', 'w') as f:
    f.write('// GENERATED by tools/m68k2c.py from the game ROM. Do not edit.\n#include "../m68.h"\n' + ''.join('u32 f_%06X(M68 *, u32);\n' % e for e in fl))
N = 12; parts = [[] for _ in range(N)]; size = [0] * N
for e in sorted(fl, key=lambda e: -len(funcs[e])): k = size.index(min(size)); parts[k].append(e); size[k] += len(funcs[e])
for k in range(N):
    with open(od + '/game%02d.c' % k, 'w') as f:
        f.write('// GENERATED by tools/m68k2c.py from the game ROM. Do not edit.\n#include "game_gen.h"\n\n')
        for e in sorted(parts[k]): f.write('\n'.join(body(e, funcs[e])) + '\n')
with open(od + '/game_table.c', 'w') as f:
    f.write('// GENERATED\n#include "game_gen.h"\nstatic const struct { u32 pc; m68fn f; } T[] = {\n' + ''.join('{0x%X,f_%06X},\n' % (p, owner[p]) for p in sorted(owner)))
    f.write('};\nm68fn m68_lookup(u32 pc)\n{\n\tint lo = 0, hi = sizeof T / sizeof *T - 1;\n\twhile (lo <= hi) { int m = (lo + hi) / 2; if (T[m].pc == pc) return T[m].f; if (T[m].pc < pc) lo = m + 1; else hi = m - 1; }\n\treturn 0;\n}\n')
bad = sorted({p for c in funcs.values() for p, i in c.items() if i is None})
print('%d routines, %d distinct instructions (%d emitted), %d switches, undecodable: %s' % (len(fl), len(owner), sum(size), len(swinfo), ' '.join(hex(b) for b in bad[:20])))
print('hinted code not covered:', sum(1 for a in hints if a not in owner))
