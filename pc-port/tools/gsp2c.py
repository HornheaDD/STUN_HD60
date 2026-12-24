#!/usr/bin/env python3
"""Translate the game's TMS34010 drawing program to C.  usage: gsp2c.py gsp_ram.bin gsp_ops.txt out.c
gsp_ram.bin = 512 KB video/program RAM image with the program loaded; gsp_ops.txt = instruction name for each opcode >> 4"""
import sys, struct, re
M = open(sys.argv[1], 'rb').read(); OPS = open(sys.argv[2]).read().split('\n'); BASE = 0xFFC00000
W = lambda a: struct.unpack_from('<H', M, (a - BASE) >> 3)[0]
SW = lambda a: struct.unpack_from('<h', M, (a - BASE) >> 3)[0]
L = lambda a: struct.unpack_from('<I', M, (a - BASE) >> 3)[0]
CC = dict(UC='1', P='!g->n && !g->z', LS='g->c | g->z', HI='!g->c && !g->z', LT='g->n != g->v', GE='g->n == g->v', LE='g->z || g->n != g->v', GT='!g->z && g->n == g->v', C='g->c', NC='!g->c', EQ='g->z', NE='!g->z', V='g->v', NV='!g->v', N='g->n', NN='!g->n')
h = lambda v: '0x%xu' % (v & 0xffffffff)
class I: pass
def dec(pc):
    op = W(pc); name = OPS[op >> 4]; i = I(); i.pc = pc; i.name = name; p = [pc + 16]; i.tgt = None; i.stop = False
    def pw(): v = SW(p[0]); p[0] += 16; return v
    def pl(): v = L(p[0]); p[0] += 32; return v
    m = re.match(r'(.*?)_([ab])x?$', name); base, rf = (m[1], m[2].upper()) if m else (name, 'A'); s, d, k = op >> 5 & 15, op & 15, op >> 5 & 31
    RS, RD = '%s(%d)' % (rf, s), '%s(%d)' % (rf, d); cross = name.endswith('x')
    if cross: RD = ('B' if rf == 'A' else 'A') + '(%d)' % d
    RD1 = '%s(%d)' % (rf, d | 1); K = k or 32; t = None; j = 'goto L%X;'
    simple = {
     'add_xy': (1, '{RD} = addxy(g, {RS}, {RD});'), 'sub_xy': (1, '{RD} = subxy(g, {RS}, {RD});'), 'cmp_xy': (1, 'cmpxy(g, {RS}, {RD});'),
     'movx': (1, '{RD} = ({RD} & 0xffff0000u) | (u16){RS};'), 'movy': (1, '{RD} = ({RS} & 0xffff0000u) | (u16){RD};'),
     'cvxyl': (3, '{RD} = xytol(g, {RS}, IO_CONVDP);'),
     'pixt_ri': (2, 'g_wpix(g, {RD}, {RS});'), 'pixt_rixy': (4, 'if (winpix(g, {RD})) g_wpix(g, xytol(g, {RD}, IO_CONVDP), {RS});'),
     'pixt_ir': (4, '{{ u32 v = g_rpix(g, {RS}); {RD} = v; g->v = v != 0; }}'), 'pixt_ii': (4, 'g_wpix(g, {RD}, g_rpix(g, {RS}));'),
     'pixt_ixyr': (6, '{{ u32 v = g_rpix(g, xytol(g, {RS}, IO_CONVSP)); {RD} = v; g->v = v != 0; }}'),
     'pixt_ixyixy': (7, 'if (winpix(g, {RD})) g_wpix(g, xytol(g, {RD}, IO_CONVDP), g_rpix(g, xytol(g, {RS}, IO_CONVSP)));'),
     'drav': (4, 'if (winpix(g, {RD})) g_wpix(g, xytol(g, {RD}, IO_CONVDP), B(9)); {RD} = XY(X({RD}) + X({RS}), Y({RD}) + Y({RS}));'),
     'add': (1, '{RD} = addg(g, {RS}, {RD}, 0);'), 'addc': (1, '{RD} = addg(g, {RS}, {RD}, g->c);'), 'sub': (1, '{RD} = subg(g, {RD}, {RS}, 0);'), 'subb': (1, '{RD} = subg(g, {RD}, {RS}, g->c);'),
     'addk': (1, '{RD} = addg(g, {K}, {RD}, 0);'), 'subk': (1, '{RD} = subg(g, {RD}, {K}, 0);'), 'cmp': (1, 'subg(g, {RD}, {RS}, 0);'), 'neg': (1, '{RD} = subg(g, 0, {RD}, 0);'),
     'and': (1, '{RD} = zz(g, {RD} & {RS});'), 'andn': (1, '{RD} = zz(g, {RD} & ~{RS});'), 'or': (1, '{RD} = zz(g, {RD} | {RS});'), 'xor': (1, '{RD} = zz(g, {RD} ^ {RS});'), 'not': (1, '{RD} = zz(g, ~{RD});'),
     'btst_k': (1, 'g->z = !({RD} >> %d & 1);' % (31 - k)), 'btst_r': (2, 'g->z = !({RD} >> ({RS} & 31) & 1);'),
     'movk': (1, '{RD} = {K};'), 'move_rr': (1, '{RD} = nz0(g, {RS});'),
     'sll_k': (1, '{RD} = sllg(g, {RD}, %d);' % k), 'sll_r': (1, '{RD} = sllg(g, {RD}, {RS} & 31);'), 'srl_k': (1, '{RD} = srlg(g, {RD}, %d);' % (-k & 31)), 'srl_r': (1, '{RD} = srlg(g, {RD}, -{RS} & 31);'),
     'sra_k': (1, '{RD} = srag(g, {RD}, %d);' % (-k & 31)), 'sra_r': (1, '{RD} = srag(g, {RD}, -{RS} & 31);'), 'rl_k': (1, '{RD} = rlg(g, {RD}, %d);' % k), 'rl_r': (1, '{RD} = rlg(g, {RD}, {RS} & 31);'),
     'lmo': (1, '{{ u32 v = {RS}; g->z = !v; {RD} = v ? __builtin_clz(v) : 0; }}'),
     'mpys': (20, '{{ int w = g->f[1] & 31; s32 m = (s32){RS}; if (w) m = (s32)((u32)m << (32 - w)) >> (32 - w); s64 q = (s64)m * (s32){RD}; g->z = q == 0; g->n = (u64)q >> 63; {RD} = (u64)q >> 32; {RD1} = (u32)q; }}'),
     'mpyu': (21, '{{ int w = g->f[1] & 31; u32 m = {RS}; if (w) m &= 0xffffffffu >> (32 - w); u64 q = (u64)m * {RD}; g->z = q == 0; {RD} = q >> 32; {RD1} = (u32)q; }}'),
     'divs': (39 if d & 1 else 40, 'divsg(g, {RS}, &{RD}, &{RD1}, %d);' % (not d & 1)), 'divu': (37, 'divug(g, {RS}, &{RD}, &{RD1}, %d);' % (not d & 1)),
     'zext0': (1, '{{ int w = g->f[0] & 31; if (w) {RD} &= 0xffffffffu >> (32 - w); zz(g, {RD}); }}'), 'zext1': (1, '{{ int w = g->f[1] & 31; if (w) {RD} &= 0xffffffffu >> (32 - w); zz(g, {RD}); }}'),
     'sext0': (3, '{{ int w = g->f[0] & 31; if (w) {RD} = (u32)((s32)({RD} << (32 - w)) >> (32 - w)); nz(g, {RD}); }}'), 'sext1': (3, '{{ int w = g->f[1] & 31; if (w) {RD} = (u32)((s32)({RD} << (32 - w)) >> (32 - w)); nz(g, {RD}); }}'),
     'movb_rn': (1, 'wbits(g, 8, {RD}, {RS});'), 'movb_nr': (3, '{RD} = nz0(g, (s32)(int8_t)rbits(g, 8, {RS}));'), 'movb_nn': (3, 'wbits(g, 8, {RD}, rbits(g, 8, {RS}));'),
     'getst': (1, '{RD} = getst(g);'), 'putst': (3, 'setst(g, {RD});'), 'pushst': (2, 'push(g, getst(g));'), 'popst': (8, 'setst(g, pop(g));'), 'nop': (1, ';'), 'dint': (3, 'g->ie = 0;'),
     'setf0': (1, 'g->f[0] = %d;' % (op & 63)), 'setf1': (2, 'g->f[1] = %d;' % (op & 63)), 'clrc': (1, 'g->c = 0;'), 'setc': (1, 'g->c = 1;'), 'emu': (6, ';')}
    f = '1' if base.startswith('move1') else '0'
    mv = {'rn': (1, 'wf(g, F, {RD}, {RS});'), 'r_dn': (2, '{RD} -= finc(g, F); wf(g, F, {RD}, {RS});'), 'r_ni': (1, 'wf(g, F, {RD}, {RS}); {RD} += finc(g, F);'), 'nr': (3, '{RD} = nz0(g, rf(g, F, {RS}));'),
          'dn_r': (4, '{RS} -= finc(g, F); {RD} = nz0(g, rf(g, F, {RS}));'), 'ni_r': (3, '{{ u32 v = rf(g, F, {RS}); {RS} += finc(g, F); {RD} = nz0(g, v); }}'), 'nn': (3, 'wf(g, F, {RD}, rf(g, F, {RS}));'),
          'dn_dn': (4, '{{ {RS} -= finc(g, F); u32 v = rf(g, F, {RS}); {RD} -= finc(g, F); wf(g, F, {RD}, v); }}'), 'ni_ni': (4, '{{ u32 v = rf(g, F, {RS}); {RS} += finc(g, F); wf(g, F, {RD}, v); {RD} += finc(g, F); }}')}
    cy = 0; P = pc + 16
    if base in simple: cy, t = simple[base]
    elif re.match(r'move[01]_', base) and base[6:] in mv: cy, t = mv[base[6:]]; t = t.replace('F)', f + ')').replace('g, F', 'g, ' + f)
    elif re.match(r'move[01]_', base):
        b = base[6:]
        if b == 'r_no': cy = 3; t = 'wf(g, %s, {RD} + %d, {RS});' % (f, pw())
        elif b == 'no_r': cy = 5; t = '{RD} = nz0(g, rf(g, %s, {RS} + %d));' % (f, pw())
        elif b == 'no_ni': cy = 5; t = 'wf(g, %s, {RD}, rf(g, %s, {RS} + %d)); {RD} += finc(g, %s);' % (f, f, pw(), f)
        elif b == 'no_no': cy = 5; o1 = pw(); t = 'wf(g, %s, {RD} + %d, rf(g, %s, {RS} + %d));' % (f, pw(), f, o1)
        elif b == 'ra': cy = 3; t = 'wf(g, %s, %s, {RD});' % (f, h(pl()))
        elif b == 'ar': cy = 5; t = '{RD} = nz0(g, rf(g, %s, %s));' % (f, h(pl()))
        elif b == 'a_ni': cy = 5; t = 'wf(g, %s, {RD}, rf(g, %s, %s)); {RD} += finc(g, %s);' % (f, f, h(pl()), f)
        elif b == 'aa' or b == 'a': cy = 7; o1 = pl(); t = 'wf(g, %s, %s, rf(g, %s, %s));' % (f, h(pl()), f, h(o1))
    elif base == 'movb_r_no': cy = 3; t = 'wbits(g, 8, {RD} + %d, {RS});' % pw()
    elif base == 'movb_no_r': cy = 5; t = '{RD} = nz0(g, (s32)(int8_t)rbits(g, 8, {RS} + %d));' % pw()
    elif base == 'movb_no_no': cy = 5; o1 = pw(); t = 'wbits(g, 8, {RD} + %d, rbits(g, 8, {RS} + %d));' % (pw(), o1)
    elif base == 'movb_ra': cy = 1; t = 'wbits(g, 8, %s, {RD});' % h(pl())
    elif base == 'movb_ar': cy = 5; t = '{RD} = nz0(g, (s32)(int8_t)rbits(g, 8, %s));' % h(pl())
    elif name == 'movb_aa' or base == 'movb_a' : cy = 6; o1 = pl(); t = 'wbits(g, 8, %s, rbits(g, 8, %s));' % (h(pl()), h(o1))
    elif base == 'movi_w': cy = 2; t = '{RD} = nz0(g, %s);' % h(pw())
    elif base == 'movi_l': cy = 3; t = '{RD} = nz0(g, %s);' % h(pl())
    elif base == 'addi_w': cy = 2; t = '{RD} = addg(g, %s, {RD}, 0);' % h(pw())
    elif base == 'addi_l': cy = 3; t = '{RD} = addg(g, %s, {RD}, 0);' % h(pl())
    elif base == 'subi_w': cy = 2; t = '{RD} = subg(g, {RD}, %s, 0);' % h(~pw())
    elif base == 'subi_l': cy = 3; t = '{RD} = subg(g, {RD}, %s, 0);' % h(~pl())
    elif base == 'cmpi_w': cy = 2; t = 'subg(g, {RD}, %s, 0);' % h(~pw())
    elif base == 'cmpi_l': cy = 3; t = 'subg(g, {RD}, %s, 0);' % h(~pl())
    elif base == 'andi': cy = 3; t = '{RD} = zz(g, {RD} & %s);' % h(~pl())
    elif base == 'ori': cy = 3; t = '{RD} = zz(g, {RD} | %s);' % h(pl())
    elif base == 'xori': cy = 3; t = '{RD} = zz(g, {RD} ^ %s);' % h(pl())
    elif base == 'mmtm': l = W(P); p[0] += 16; r = [n for n in range(16) if l >> (15 - n) & 1]; cy = 2 + 4 * len(r); t = ' '.join('{RD} -= 32; wl(g, {RD}, %s(%d));' % (rf, n) for n in r)
    elif base == 'mmfm': l = W(P); p[0] += 16; r = [n for n in range(15, -1, -1) if l >> n & 1]; cy = 3 + 4 * len(r); t = ' '.join('%s(%d) = rl(g, {RD}); {RD} += 32;' % (rf, n) for n in r)
    elif base.startswith('fill') or base.startswith('pixblt'):
        fn = {'fill_l': 'g_fill(g, 0)', 'fill_xy': 'g_fill(g, 1)', 'pixblt_b_l': 'g_pixblt_b(g, 0)', 'pixblt_b_xy': 'g_pixblt_b(g, 1)', 'pixblt_l_l': 'g_pixblt(g, 0, 0)', 'pixblt_l_xy': 'g_pixblt(g, 0, 1)', 'pixblt_xy_l': 'g_pixblt(g, 1, 0)', 'pixblt_xy_xy': 'g_pixblt(g, 1, 1)'}[name]
        sx, dxy = name.startswith('pixblt_xy'), name.endswith('_xy'); add = '' 
        if not name.startswith('fill'): add += 'B(0) = XY(X(B(0)), Y(B(0)) + Y(B(7)));' if sx else 'B(0) += Y(B(7)) * B(1);'
        add += ' B(2) = XY(X(B(2)), Y(B(2)) + Y(B(7)));' if dxy else ' B(2) += Y(B(7)) * B(3);'
        t = '%s; if (g->p) { PAUSE(0x%X) CY(g->gfx); g->p = 0; %s }' % (fn, pc, add); t = t.replace('{', '{{').replace('}', '}}')
    elif name == 'line':
        t = ('if (!g->p) { g->p = 1; B(14) = %d; } if ((s32)B(10) > 0) { B(10)--; if (winchk(g) != 3 || inwin(g, B(2))) g_wpix(g, xytol(g, B(2), IO_CONVDP), B(9)); u32 inc; '
             'if ((s32)B(0) >= (s32)B(14)) { B(0) += Y(B(7)) * 2 - X(B(7)) * 2; inc = B(11); } else { B(0) += Y(B(7)) * 2; inc = B(12); } B(2) = XY(X(B(2)) + X(inc), Y(B(2)) + Y(inc)); CY(2); goto L%X; } g->p = 0;' % (op >> 7 & 1, pc)).replace('{', '{{').replace('}', '}}')
    elif base == 'call': cy = 3; t = 'push(g, 0x%X); pc = {RD} & ~15u; goto again;' % P; i.stop = 'call'
    elif base in ('callr', 'calla'):
        if base == 'callr': o = pw(); i.tgt = p[0] + o * 16; cy = 3
        else: i.tgt = pl() & ~15; cy = 4
        t = 'push(g, 0x%X); goto L%X;' % (p[0], i.tgt); i.stop = 'call'
    elif base in ('dsj', 'dsjeq', 'dsjne'):
        o = pw(); i.tgt = p[0] + o * 16; q = {'dsj': '', 'dsjeq': 'g->z && ', 'dsjne': '!g->z && '}[base]; cy = 2; t = 'if (%s--{RD}) {{ CY(1); goto L%X; }}' % (q, i.tgt)
    elif base == 'dsjs': i.tgt = P + (-k if op & 0x400 else k) * 16; cy = 3; t = 'if (--{RD}) {{ CY(-1); goto L%X; }}' % i.tgt
    elif base == 'exgpc': cy = 2; t = 'pc = {RD} & ~15u; {RD} = 0x%X; goto again;' % P; i.stop = 'call'
    elif base == 'jump': cy = 2; t = 'pc = {RD} & ~15u; goto again;'; i.stop = True
    elif name == 'rets': cy = 7; t = 'pc = pop(g) & ~15u; SP += %d; goto again;' % ((op & 31) * 16); i.stop = True
    elif name == 'reti': cy = 11; t = '{{ u32 s = pop(g); pc = pop(g) & ~15u; setst(g, s); goto again; }}'; i.stop = True
    elif name == 'eint': cy = 3; t = 'g->ie = 1; pc = 0x%X; g->pc = pc; gsp_irq(g); pc = g->pc; goto again;' % P; i.stop = 'call'
    elif re.match(r'j_\w+_[08x]$', name):
        cc = name.split('_')[1]; c1, c0 = 2, 1
        if op & 15 or name.endswith('x') and op & 255 not in (0, 0x80): i.tgt = P + (((op & 255) ^ 128) - 128) * 16
        elif name.endswith('0'): o = pw(); i.tgt = p[0] + o * 16; c1, c0 = 3, 2
        elif name.endswith('8'): i.tgt = pl() & ~15; c1, c0 = 3, 4
        cy = c0; t = 'if (%s) {{ CY(%d); goto L%X; }}' % (CC[cc], c1 - c0, i.tgt)
        if cc == 'UC': i.stop = True
    if t is None: raise SystemExit('unknown %s at %08X' % (name, pc))
    i.next = p[0]; i.t = t.format(RS=RS, RD=RD, RD1=RD1, K=K); i.cy = cy; return i
tab = [L(0xFFF470E0 + 32 * k) for k in range(16)]
work = [0xFFF40000, L(0xFFFFFFE0), L(0xFFFFFEA0), L(0xFFFFFEC0)] + tab + [L(0xFFF47390 + 32 * k) for k in range(4)] + [0xFFF45C60, 0xFFF45DF0] + [L(a) for a in range(0xFFFFFC00, 0xFFFFFFE0, 32)]; code = {}
while work:
    a = work.pop()
    if a in code: continue
    if not 0xFFF40000 <= a < 0xFFF60000: raise SystemExit('bad target %08X' % a)
    i = code[a] = dec(a)
    if i.tgt is not None: work.append(i.tgt)
    if i.stop is not True: work.append(i.next)
pcs = sorted(code)
with open(sys.argv[3], 'w') as f:
    f.write('// GENERATED by tools/gsp2c.py from the game\'s drawing program. Do not edit.\n#include "../gsp.h"\nvoid gsp_run(Gsp *g)\n{\n\tu32 pc = g->pc;\nagain:\n\tswitch ((pc - 0xFFF40000u) >> 4) {\n')
    for k, a in enumerate(pcs):
        i = code[a]; f.write('\tcase 0x%X: L%X: STEP(0x%X) %s%s\n' % ((a - 0xFFF40000) >> 4, a, a, 'CY(%d); ' % i.cy if i.cy else '', i.t))
        if i.stop is False and not (k + 1 < len(pcs) and pcs[k + 1] == i.next): f.write('\t\tgoto L%X;\n' % i.next)
    f.write('\t}\n\tg->pc = pc; g->cyc = 0; gsp_bad(g, pc, "untranslated code");\n}\n')
    img = 0
    f.write('// program words this translation was made from (address, value): checked before the first run\nconst u32 gsp_code_n = %d;\nconst u32 gsp_code[] = {\n' % sum((code[a].next - a) // 16 for a in pcs))
    for a in pcs: f.write(''.join('0x%X,0x%X,' % (x, W(x)) for x in range(a, code[a].next, 16)) + '\n')
    f.write('};\n')
print(len(pcs), 'instructions', hex(pcs[0]), hex(code[pcs[-1]].next))
