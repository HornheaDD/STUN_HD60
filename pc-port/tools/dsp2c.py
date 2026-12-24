#!/usr/bin/env python3
"""Translate the game's ADSP-2100 3D program into C (one C function per subroutine).
usage: dsp2c.py program_memory.bin out.c      (8192 little-endian u32 words, 24-bit opcodes)"""
import struct, sys
P = struct.unpack('<8192I', open(sys.argv[1], 'rb').read())
B = lambda v, p, n=1: (v >> p) & ((1 << n) - 1)
G0 = ['ax0','ax1','mx0','mx1','ay0','ay1','my0','my1','si','se','ar','mr.mr0','mr.mr1','mr.mr2','sr.sr0','sr.sr1']
AX = ['ax0','ax1','ar','mr.mr0','mr.mr1','mr.mr2','sr.sr0','sr.sr1']; AY = ['ay0','ay1','af','zero']
MX = ['mx0','mx1'] + AX[2:]; MY = ['my0','my1','mf','zero']; SX = ['si','si'] + AX[2:]
R = lambda n: 'd->' + n
ENTRY, WAIT, DISPATCH = 0x0006, 0x004D, 0x0186

def rd(g, r):
    if g == 0: return R(G0[r])
    if g in (1, 2):
        n = (r & 3) + 4 * (g - 1)
        return 'd->%s[%d]' % ('imll'[r >> 2], n)
    return {5: 'd->cntr', 6: 'd->sb', 7: 'd->px', 0: 'd->astat'}[r]
def wr(g, r, v):
    if g == 0:
        if r == 9: return 'd->se = (int8_t)(%s);' % v
        if r == 12: return 'set_mr1(d, %s);' % v
        if r == 13: return 'd->mr.mr2 = (int8_t)(%s);' % v
        return 'd->%s = %s;' % (G0[r], v)
    if g in (1, 2):
        assert r < 12
        return 'set_%s(d, %d, %s);' % ('iml'[r >> 2], (r & 3) + 4 * (g - 1), v)
    return {5: 'set_cntr(d, %s);', 6: 'd->sb = (int32_t)((uint32_t)(%s) << 27) >> 27;', 7: 'd->px = %s;'}[r] % v
def compute(op):          # ALU / MAC field, bits 8-17
    amf = B(op, 13, 5); f = amf & 15; to_f = B(op, 18)
    if amf >= 16: return 'd->%s = alu(d, %d, %s, %s);' % ('af' if to_f else 'ar', f, R(AX[B(op, 8, 3)]), R(AY[B(op, 11, 2)]))
    if f == 0: return ''
    return 'mac_%s(d, %d, %s, %s);' % ('mf' if to_f else 'mr', f, R(MX[B(op, 8, 3)]), R(MY[B(op, 11, 2)]))
def shiftop(op, imm=None): return 'shift(d, %d, %s, %s);' % (B(op, 11, 4), R(SX[B(op, 8, 3)]), 'd->se' if imm is None else imm)
def dag(op, g): return 'dag(d, %d, %d)' % (B(op, 2, 2) + 4 * g, B(op, 0, 2) + 4 * g)
s8 = lambda v: v - 256 if v & 128 else v
s14 = lambda v: v - 0x4000 if v & 0x2000 else v

def ins(pc):
    """-> (C text, kind, target, cond): kind None | jump | call | ret | do | dispatch"""
    op = P[pc] & 0xffffff; h = op >> 16; c = op & 15; reg = B(op, 4, 4)
    J = lambda *a: ' '.join(x for x in a if x)
    if h == 0: return '', None, 0, 15
    if h == 4:
        assert not op & 2; return ('pop_cntr(d);' if op & 4 else ''), None, 0, 15   # loop/pc stack pops: implied by the goto
    if h == 6: return 'divs(d, %s, %s);' % (R(AX[B(op, 8, 3)]), R(AY[B(op, 11, 2)])), None, 0, 15
    if h == 7: return 'divq(d, %s);' % R(AX[B(op, 8, 3)]), None, 0, 15
    if h == 9: n = B(op, 2, 3); return 'dag(d, %d, %d);' % (n, (n & 4) | (op & 3)), None, 0, 15
    if h == 0xa: assert not op & 16; return '', 'ret', 0, c
    if h == 0xb: assert pc == DISPATCH and c == 15 and not op & 16; return '', 'dispatch', 0, 15
    if h == 0xd: return wr(B(op, 10, 2), reg, rd(B(op, 8, 2), c)), None, 0, 15
    if h == 0xe: return shiftop(op), None, 0, c
    if h == 0xf: return shiftop(op, s8(op & 255)), None, 0, 15
    if h == 0x10: return J(shiftop(op), wr(0, reg, rd(0, c))), None, 0, 15
    if h in (0x11, 0x12, 0x13):
        a = dag(op, h != 0x12); mem = 'pm' if h == 0x11 else 'dm'
        if B(op, 15): return J('%s_w(d, %s, %s);' % (mem, a, rd(0, reg)), shiftop(op)), None, 0, 15
        return J(shiftop(op), wr(0, reg, '%s_r(d, %s)' % (mem, a))), None, 0, 15
    if 0x14 <= h <= 0x17: return '', 'do', B(op, 4, 14), c
    if 0x18 <= h <= 0x1b: return '', 'jump', B(op, 4, 14), c
    if 0x1c <= h <= 0x1f: return '', 'call', B(op, 4, 14), c
    if 0x20 <= h <= 0x27: return compute(op), None, 0, c
    if 0x28 <= h <= 0x2f: return J('{ uint16_t t = %s;' % rd(0, c), compute(op), wr(0, reg, 't'), '}'), None, 0, 15
    if 0x30 <= h <= 0x3f: return wr(B(op, 18, 2), c, '%d' % s14(B(op, 4, 14)) if c > 11 or B(op, 18, 2) in (0, 3) else '0x%x' % B(op, 4, 14)), None, 0, 15
    if 0x40 <= h <= 0x4f: return wr(0, c, '0x%04x' % B(op, 4, 16)), None, 0, 15
    if 0x50 <= h <= 0x7f:
        mem, g = ('pm', 1) if h < 0x60 else ('dm', h >= 0x70); a = dag(op, g)
        if B(op, 19): return J('%s_w(d, %s, %s);' % (mem, a, rd(0, reg)), compute(op)), None, 0, 15
        return J(compute(op), wr(0, reg, '%s_r(d, %s)' % (mem, a))), None, 0, 15
    if 0x80 <= h <= 0x8f: return wr(B(op, 18, 2), c, 'dm_r(d, 0x%04x)' % B(op, 4, 14)), None, 0, 15
    if 0x90 <= h <= 0x9f: return 'dm_w(d, 0x%04x, %s);' % (B(op, 4, 14), rd(B(op, 18, 2), c)), None, 0, 15
    if 0xa0 <= h <= 0xbf: return 'dm_w(d, %s, 0x%04x);' % (dag(op, h >= 0xb0), B(op, 4, 16)), None, 0, 15
    if h >= 0xc0:
        op2 = op & ~(1 << 18)      # result always goes to MR / AR here
        return J(compute(op2), wr(0, B(op, 18, 2), 'dm_r(d, %s)' % dag(op, 0)),
                 'd->%s = pm_r(d, %s);' % (['ay0','ay1','my0','my1'][B(op, 20, 2)], dag(op >> 4, 1))), None, 0, 15
    raise SystemExit('unsupported opcode %06X at %04X' % (op, pc))

def table():              # targets of the dispatch jump: RTS at 0187, then a run of jumps
    a = DISPATCH + 1; return [a + n for n in range(16)]

def function(entry):
    code, work, calls, loops, labels = {}, [entry], set(), {}, set()
    while work:
        pc = work.pop()
        if pc in code: continue
        t, k, tgt, c = code[pc] = ins(pc); nxt = [pc + 1]
        if k == 'ret': nxt = nxt if c != 15 else []
        elif k == 'jump':
            if tgt == ENTRY: nxt = []
            else:
                nxt = [tgt] + (nxt if c != 15 else []); labels.add(tgt)
        elif k == 'call': calls.add(tgt)
        elif k == 'dispatch': nxt = table(); labels.update(nxt)
        elif k == 'do':
            assert loops.get(tgt, (pc + 1, c)) == (pc + 1, c), hex(tgt); loops[tgt] = (pc + 1, c); labels.add(pc + 1)
        work += nxt
    out = ['static void f_%04X(Dsp *d)' % entry, '{']; pcs = sorted(code)
    if pcs[0] != entry: out.append('\tgoto L%04X;' % entry); labels.add(entry)
    body = []
    for n, pc in enumerate(pcs):
        t, k, tgt, c = code[pc]; line = ''; flow = True
        if k == 'ret': line = 'return;'; flow = c != 15
        elif k == 'jump': line = 'return;' if tgt == ENTRY else 'goto L%04X;' % tgt; flow = c != 15
        elif k == 'call': line = 'f_%04X(d);' % tgt
        elif k == 'dispatch':
            line = 'switch (d->i[4]) { %s default: dsp_bad(d, 0x%04X); return; }' % (' '.join('case 0x%04X: goto L%04X;' % (a, a) for a in table()), pc); flow = False
        else: line = t
        if c != 15 and k != 'do' and line: line = 'if (cond(d, %d)) { %s }' % (c, line)
        if pc == WAIT: line = 'if (d->on_more) d->on_more(d); ' + line
        if pc in loops:
            s, lc = loops[pc]; line = '{ int again = cond(d, %d); %s if (again) goto L%04X; }' % (lc, line, s)
        elif k == 'do': line = '// loop to %04X' % tgt
        if pc in SHIFT: assert k is None and SHIFT[pc][0] in line, line; line = line.replace(*SHIFT[pc])
        body.append((pc, 'd->cyc++; ' + line))
        if flow and pc + 1 not in code: raise SystemExit('flow falls off at %04X' % pc)
        if flow and (n + 1 >= len(pcs) or pcs[n + 1] != pc + 1): body.append((None, 'goto L%04X;' % (pc + 1))); labels.add(pc + 1)
    for pc, line in body:
        if pc in labels: out.append('L%04X:;' % pc)
        if line: out.append('\t' + line)
    return out + ['}', ''], calls, set(code)

# Shifted view (off unless d->shift is set): sideways position + distance * shift after the "does it face the camera" test, for objects (075B) and corners (0201, 01B8).
SHIFT = { 0x075B: ('dm_r(d, dag(d, 1, 1))', 'dsp_sh(d, dm_r(d, dag(d, 1, 1)), 0x94b)'), 0x0201: ('d->mx0', 'dsp_sh(d, d->mx0, d->i[0] + 1)'), 0x01B8: ('d->ar', 'dsp_sh(d, d->ar, d->i[1] + 1)') }
done, todo, funcs, covered = {}, [ENTRY], [], set()
while todo:
    e = todo.pop()
    if e in done: continue
    done[e], calls, cv = function(e); covered |= cv; todo += sorted(calls)
with open(sys.argv[2], 'w') as f:
    f.write('// GENERATED by tools/dsp2c.py from the game ROM\'s 3D program. Do not edit.\n#include "../dsp.h"\n\n')
    for e in sorted(done): f.write('static void f_%04X(Dsp *d);\n' % e)
    f.write('\n')
    for e in sorted(done): f.write('\n'.join(done[e]) + '\n')
    f.write('void dsp_run_job(Dsp *d) { f_%04X(d); }\n' % ENTRY)
print('%d functions, %d instructions translated' % (len(done), len(covered)))
