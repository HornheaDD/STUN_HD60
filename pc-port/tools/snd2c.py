#!/usr/bin/env python3
"""Translate the 6502 sound program to C.   usage: snd2c.py snd.bin hints.txt out.c     (hints = hex addresses known to be code)
Everything reachable from the vectors, the hints and "push address, RTS" tables is translated; an address that was missed is not an error:
snd_run() then executes that one instruction with the generic version, generated from the same instruction table."""
import re, sys, os
ROM = open(sys.argv[1], 'rb').read(); hints = [int(x, 16) for x in open(sys.argv[2]).read().split()] if os.path.exists(sys.argv[2]) else []
W = lambda a: ROM[a] | ROM[a + 1] << 8
# addressing modes: length, address expression (write/modify), (read, may take one cycle more)
EA = {'zp': (2, 'O', None), 'zx': (2, '(u8)(O + s->x)', None), 'zy': (2, '(u8)(O + s->y)', None), 'ab': (3, 'O', None), 'ax': (3, '(u16)(O + s->x)', 'px(s, O, s->x)'),
      'ay': (3, '(u16)(O + s->y)', 'px(s, O, s->y)'), 'ix': (2, 'zp16(s, O + s->x)', None), 'iy': (2, '(u16)(zp16(s, O) + s->y)', 'px(s, zp16(s, O), s->y)')}
OPS = {}   # opcode -> (name, length, cycles, C text, flow)
def add(op, name, ln, cy, c, flow=None): assert op not in OPS; OPS[op] = (name, ln, cy, c, flow)
def group(name, ops, body):
    for m, op, cy in ops:
        if m == '#': add(op, name, 2, 2, body.replace('M', 'O')); continue
        ln, w, r = EA[m]; add(op, name, ln, cy, body.replace('M', 'R(s, %s)' % (r or w)))
def alu(name, base, body):
    group(name, [('#', base + 8, 2), ('zp', base + 4, 3), ('zx', base + 0x14, 4), ('ab', base + 12, 4), ('ax', base + 0x1c, 4), ('ay', base + 0x18, 4), ('ix', base, 6), ('iy', base + 0x10, 5)], body)
alu('ora', 0x01, 's->a = nz(s, s->a | M);'); alu('and', 0x21, 's->a = nz(s, s->a & M);'); alu('eor', 0x41, 's->a = nz(s, s->a ^ M);'); alu('adc', 0x61, 'adc(s, M);')
alu('lda', 0xa1, 's->a = nz(s, M);'); alu('cmp', 0xc1, 'cmp(s, s->a, M);'); alu('sbc', 0xe1, 'sbc(s, M);')
group('ldx', [('#', 0xa2, 2), ('zp', 0xa6, 3), ('zy', 0xb6, 4), ('ab', 0xae, 4), ('ay', 0xbe, 4)], 's->x = nz(s, M);')
group('ldy', [('#', 0xa0, 2), ('zp', 0xa4, 3), ('zx', 0xb4, 4), ('ab', 0xac, 4), ('ax', 0xbc, 4)], 's->y = nz(s, M);')
group('cpx', [('#', 0xe0, 2), ('zp', 0xe4, 3), ('ab', 0xec, 4)], 'cmp(s, s->x, M);'); group('cpy', [('#', 0xc0, 2), ('zp', 0xc4, 3), ('ab', 0xcc, 4)], 'cmp(s, s->y, M);')
group('bit', [('zp', 0x24, 3), ('ab', 0x2c, 4)], '{ u8 m = M; s->z = !(s->a & m); s->n = m >> 7; s->v = m >> 6 & 1; }')
def st(name, reg, ops):
    for m, op, cy in ops: add(op, name, EA[m][0], cy, 'W(%s, s->%s);' % (EA[m][1], reg))
st('sta', 'a', [('zp', 0x85, 3), ('zx', 0x95, 4), ('ab', 0x8d, 4), ('ax', 0x9d, 5), ('ay', 0x99, 5), ('ix', 0x81, 6), ('iy', 0x91, 6)])
st('stx', 'x', [('zp', 0x86, 3), ('zy', 0x96, 4), ('ab', 0x8e, 4)]); st('sty', 'y', [('zp', 0x84, 3), ('zx', 0x94, 4), ('ab', 0x8c, 4)])
for name, base, f in (('asl', 0x06, 'asl(s, m)'), ('rol', 0x26, 'rol(s, m)'), ('lsr', 0x46, 'lsr(s, m)'), ('ror', 0x66, 'ror(s, m)'), ('dec', 0xc6, 'nz(s, m - 1)'), ('inc', 0xe6, 'nz(s, m + 1)')):
    for m, d, cy in (('zp', 0, 5), ('zx', 0x10, 6), ('ab', 8, 6), ('ax', 0x18, 7)): add(base + d, name, EA[m][0], cy, '{ u16 e = %s; u8 m = R(s, e); W(e, m); W(e, %s); }' % (EA[m][1], f))
    if base < 0x80: add(base + 4, name, 1, 2, '{ u8 m = s->a; s->a = %s; }' % f)
for op, name, c in ((0xaa, 'tax', 's->x = nz(s, s->a);'), (0x8a, 'txa', 's->a = nz(s, s->x);'), (0xa8, 'tay', 's->y = nz(s, s->a);'), (0x98, 'tya', 's->a = nz(s, s->y);'), (0xba, 'tsx', 's->x = nz(s, s->s);'),
    (0x9a, 'txs', 's->s = s->x;'), (0xe8, 'inx', 's->x = nz(s, s->x + 1);'), (0xca, 'dex', 's->x = nz(s, s->x - 1);'), (0xc8, 'iny', 's->y = nz(s, s->y + 1);'), (0x88, 'dey', 's->y = nz(s, s->y - 1);'),
    (0x18, 'clc', 's->c = 0;'), (0x38, 'sec', 's->c = 1;'), (0x58, 'cli', 's->i = 0;'), (0x78, 'sei', 's->i = 1;'), (0xb8, 'clv', 's->v = 0;'), (0xd8, 'cld', 's->d = 0;'), (0xf8, 'sed', 's->d = 1;'), (0xea, 'nop', ';')): add(op, name, 1, 2, c)
add(0x48, 'pha', 1, 3, 'push(s, s->a);'); add(0x68, 'pla', 1, 4, 's->a = nz(s, pop(s));'); add(0x08, 'php', 1, 3, 'push(s, getp(s) | 0x10);'); add(0x28, 'plp', 1, 4, 'setp(s, pop(s));')
for op, name, c in ((0x10, 'bpl', '!s->n'), (0x30, 'bmi', 's->n'), (0x50, 'bvc', '!s->v'), (0x70, 'bvs', 's->v'), (0x90, 'bcc', '!s->c'), (0xb0, 'bcs', 's->c'), (0xd0, 'bne', '!s->z'), (0xf0, 'beq', 's->z')): add(op, name, 2, 2, c, 'br')
add(0x4c, 'jmp', 3, 3, 'O', 'jmp'); add(0x6c, 'jmp ()', 3, 5, 'R(s, O) | R(s, (O & 0xff00) | (u8)(O + 1)) << 8', 'dyn')
add(0x20, 'jsr', 3, 6, 'O', 'jsr'); add(0x60, 'rts', 1, 6, None, 'dyn'); add(0x40, 'rti', 1, 6, None, 'dyn'); add(0, 'brk', 1, 7, None, 'dyn')
assert len(OPS) == 151
DYN = {0x60: '{ u16 l = pop(s); s->pc = (l | pop(s) << 8) + 1; return; }', 0x40: '{ setp(s, pop(s)); u16 l = pop(s); s->pc = l | pop(s) << 8; return; }', 0: '{ s->pc = P + 2; push(s, s->pc >> 8); push(s, s->pc); push(s, getp(s) | 0x10); s->i = 1; s->pc = R16(s, 0xfffe); return; }'}
def rel(a): d = ROM[a + 1]; return a + 2 + (d - 256 if d > 127 else d)
code = {}; todo = [W(0xfffa), W(0xfffc), W(0xfffe)] + hints
def trace():
    while todo:
        a = todo.pop()
        while 0x4000 <= a < 0xfffa and a not in code:
            o = OPS.get(ROM[a])
            if not o: break
            code[a] = o; f = o[4]
            if f == 'br': todo.append(rel(a))
            if f in ('jmp', 'jsr'): todo.append(W(a + 1))
            if f in ('jmp', 'dyn'): break
            a += o[1]
trace()
# tables of addresses used as LDA t+1,x / PHA / LDA t,x / PHA / RTS: {table: entries}, entries from the range checks in front of them
for t, n in {0x472f: 0x15, 0x50af: 0xbb - 0x80, 0x61dc: 4}.items():
    todo += [W(t + 2 * i) + 1 for i in range(n)]
trace()
def gen(a, o):
    name, ln, cy, c, f = o; O = '0x%x' % (ROM[a + 1] if ln == 2 else W(a + 1)) if ln > 1 else ''; sub = lambda t: re.sub(r'\bO\b', O, t); nx = a + ln
    go = lambda t: 'goto L%04X;' % t if t in code else '{ s->pc = 0x%x; return; }' % t
    if f == 'br': t = rel(a); return 'if (%s) { s->cyc -= %d; %s }' % (c, 1 + ((t ^ nx) >> 8 != 0), go(t))
    if f == 'jmp': return go(W(a + 1))
    if f == 'jsr': return 'push(s, 0x%x); push(s, 0x%x); %s' % (nx - 1 >> 8, nx - 1 & 255, go(W(a + 1)))
    if f == 'dyn': return DYN[ROM[a]].replace('P', '0x%x' % a) if ROM[a] in DYN else '{ s->pc = %s; return; }' % sub(c)
    return sub(c)
out = ['// generated by tools/snd2c.py from the sound program ROM - do not edit', '#define SND_IMPL', '#include "../snd6502.h"',
    '#define I(p, n) case 0x##p: L##p: if (STOP(0x##p)) { SETPC(0x##p); return; } s->cyc -= n;', '', 'static void one(Snd *s) {   // any single instruction, for addresses that were not translated',
    '\tu16 P = s->pc, O = R16(s, P + 1); if (STOP(P)) return; s->interpreted++;', '\tswitch (R(s, P)) {']
for op, (name, ln, cy, c, f) in sorted(OPS.items()):
    o1 = '' if ln == 3 or ln == 1 else 'O &= 0xff; '
    if f == 'br': c = '{ u16 n = P + 2, t = n + (int8_t)O; s->pc = n; if (%s) { s->cyc -= 1 + ((t ^ n) >> 8 != 0); s->pc = t; } return; }' % c; o1 = ''
    elif f == 'jmp': c = 's->pc = O; return;'
    elif f == 'jsr': c = 'push(s, (P + 2) >> 8); push(s, P + 2); s->pc = O; return;'
    elif f == 'dyn': c = DYN.get(op) or 's->pc = %s; return;' % c
    else: c += ' s->pc = P + %d; return;' % ln
    out.append('\tcase 0x%02x: s->cyc -= %d; %s%s   // %s' % (op, cy, o1, c, name))
out += ['\t}', '\ts->cyc -= 2; s->pc = P + 1;   // undocumented instruction: skipped', '}', '', 'void snd_run(Snd *s) {', '\tfor (;;) {', '#ifndef SND_TEST',
    '\t\tif (s->cyc <= 0) return; if (s->nmi) { s->nmi = 0; snd_interrupt(s, 0xfffa); } else if (s->irq && !s->i) snd_interrupt(s, 0xfffe);', '#else', '\t\tif (s->stop) return;', '#endif', '\t\tswitch (s->pc) {', '\t\tdefault: one(s); continue;']
prev = None
for a in sorted(code):
    o = code[a]
    if prev is not None and prev != a: out.append('\t\t' + ('goto L%04X;' % prev if prev in code else '{ s->pc = 0x%x; continue; }' % prev))
    t = gen(a, o).replace('return;', 'continue;'); out.append('\t\tI(%04X, %d) %s   // %s' % (a, o[2], t, o[0])); prev = None if o[4] in ('jmp', 'dyn', 'jsr') else a + o[1]
if prev: out.append('\t\ts->pc = 0x%x; continue;' % prev)
out = [l.replace('{ SETPC(0x##p); return; }', '{ SETPC(0x##p); continue; }') for l in out]
out += ['\t\t} } }', 'void snd_interrupt(Snd *s, u16 v) { push(s, s->pc >> 8); push(s, s->pc); push(s, getp(s)); s->i = 1; s->cyc -= 7; s->pc = R16(s, v); }',
    'void snd_reset_cpu(Snd *s) { s->i = 1; s->s -= 3; s->nmi = 0; s->bank = 0; s->cyc -= 7; s->pc = R16(s, 0xfffc); }']
open(sys.argv[3], 'w').write('\n'.join(out) + '\n'); print('sound program: %d instructions translated' % len(code))
