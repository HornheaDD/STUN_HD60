#!/usr/bin/env python3
"""Compare the port's sound with a MAME recording of the same scripted player.   usage: compare_sound.py headless-log samples.f32 recording.snd"""
import sys, re, struct, numpy as np
log, wav, rec = sys.argv[1:4]
port = [(int(f) / 60.2019, int(c)) for f, c in re.findall(r'\[f(\d+) snd (-?\d+)\]', open(log).read())]
d = np.fromfile(rec, '<u4').reshape(-1, 2); t = d[:, 1].astype(np.int64); t += np.cumsum(np.concatenate([[0], (np.diff(t) < 0)])) * (1 << 32); a = d[:, 0]
m = ((a >> 24 == 1) & ((a >> 8 & 0xffff) == 0x280a)) | (a >> 8 == 0x3fffc)
arc = [(x / 916363520, -1 if v >> 24 == 3 else int(v & 255)) for x, v in zip(t[m], a[m])]
pc, ac = [c for _, c in port if c >= 0], [c for x, c in arc if c >= 0]
import difflib
sm = difflib.SequenceMatcher(None, pc, ac, autojunk=False); print('commands: port %d, arcade %d (reads), same order %.1f%%' % (len(pc), len(ac), 100 * sm.ratio()))
print(' port  ', [(round(x, 1), c) for x, c in port[:26]]); print(' arcade', [(round(x, 1), c) for x, c in arc[:26]])
p = np.fromfile(wav, '<f4'); q = np.fromfile(rec + '.mix', '<f4'); print(' seconds: port %.1f arcade %.1f' % (len(p) / 48000, len(q) / 48000)); print(' loudness per 3 s (port / arcade):')
for i in range(0, min(len(p), len(q)) - 144000, 144000): x, y = p[i:i + 144000], q[i:i + 144000]; y = y - y.mean(); print('  %3d s  %.4f / %.4f' % (i / 48000, x.std(), y.std()), end='')
print('\n peak: port %.3f arcade %.3f' % (abs(p).max(), abs(q - q.mean()).max()))
