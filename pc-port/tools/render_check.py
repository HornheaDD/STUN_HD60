"""Find each arcade video-memory list among the C engine's lists, draw it, and compare with real MAME screenshots."""
import os, struct, subprocess, numpy as np
from PIL import Image, ImageDraw
C = os.path.expanduser('~/mame/scripts/re-probes/col/')
T = [int(x, 16) & 255 for x in open(C + 't3600.txt').readline().split()[1:]]
s16 = lambda v: v - 65536 if v & 0x8000 else v
def polys(b):
    b = [int(x) for x in b]; t = b[0]
    while not b[t] & 0x8000:
        a = b[t]; t += 1; f, xl, xr, y = b[a:a + 4]; a += 4
        if f & 0x9000: continue
        l = (xl << 32) + (1 << 31); r = (xr << 32) + (1 << 31); rows = [(y, xl, xr)]; pts = [(l, r, y)]
        while not (b[a] == 0xffff and b[a + 1] == 0xffff):
            sr = (s16(b[a + 1]) << 16 | b[a]) << 16; sl = (s16(b[a + 3]) << 16 | b[a + 2]) << 16; n = b[a + 4]; a += 5
            for _ in range(n - 1): l += sl; r += sr; y += 1; rows.append((y, l >> 32, r >> 32))
            pts.append((l, r, y))
        yield f, rows, pts
tot = good = 0
for tf in sorted(os.listdir('private/shot')):
    D = f'private/shot/{tf}/'
    subprocess.run(['build/list_dump', 'private/sim.bin', D + 'jobs.job', D + 'lists'], check=True); L = np.fromfile(D + 'lists', '<u2').reshape(-1, 8192)
    g = np.fromfile(D + 'c.bin', '<u2'); a = (int(open(D + 'c.txt').read(), 16) + 16 - 0xFFF00000) // 16; g = g[a:]
    hit = [j for j in range(len(L)) if L[j][0] < 8000 and np.array_equal(L[j][1:1 + L[j][1] + 1], g[:L[j][1] + 1]) and np.array_equal(L[j][1:L[j][0] - 1], g[:L[j][0] - 2])]
    print(f'frame {tf}: arcade list found in C engine output at job {hit}, {int(L[hit[0]][0]) if hit else 0} words')
    if not hit: continue
    pal = [(int(x, 16) >> 8 & 255, int(x, 16) & 255, int(y, 16) & 255) for x, y in (l.split() for l in open(D + 'c.pal'))]
    snaps = [np.array(Image.open(D + f'snap/stunrun/{k:04d}.png').convert('RGB')) for k in range(3)]   # the flip is 0-2 refreshes later
    low = np.zeros((208, 512, 3), np.uint8); mask = np.zeros((208, 512), bool); S = 8
    hd = Image.new('RGB', (512 * S // 2, 208 * S * 6 // 10), (24, 24, 32)); d = ImageDraw.Draw(hd); fx, fy = S / 2, S * .6
    for f, rows, pts in polys(L[hit[0]][1:]):
        col = pal[T[f & 1023]]; sh = (f >> 10 & 3) == 2
        for y, x0, x1 in rows:
            r = y - 40
            if 0 <= r < 208:
                xs = np.arange(max(x0, 0), min(x1, 511) + 1)
                if sh: xs = xs[xs % 4 == (0 if y % 2 == 0 else 2)]
                low[r, xs] = col; mask[r, xs] = True
        if sh: continue
        q = [((l / 2**32 - .5) * fx, (y - 40 + (0 if n == 0 else .5 if n < len(pts) - 1 else 1)) * fy) for n, (l, r, y) in enumerate(pts)]
        q += [((r / 2**32 + .5) * fx, (y - 40 + (0 if n == 0 else .5 if n < len(pts) - 1 else 1)) * fy) for n, (l, r, y) in reversed(list(enumerate(pts)))]
        d.polygon(q, fill=col)
    ok = max((low == s[:208]).all(2)[mask].sum() for s in snaps); tot += mask.sum(); good += ok; print(f'   drawn pixels equal to the MAME screenshot: {ok}/{mask.sum()} = {100 * ok / mask.sum():.3f}%')
    hd.save(f'private/engine-frame{tf}.png')
print(f'ALL: {good}/{tot} pixels equal')
