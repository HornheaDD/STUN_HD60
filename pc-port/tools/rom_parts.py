#!/usr/bin/env python3
"""Main program and sound program out of the player's stunrun.zip, for the translators.   usage: rom_parts.py stunrun.zip outdir"""
import os, sys, zipfile
MAIN = [(0xe0ed54d8, 0x3008bcf8), (0xf469f91c, 0x096aad68), (0xb445bae5, 0x42736c52), (0x0ce849aa, 0x19bc7495), (0x4f6d22c5, 0xac6d4d4a), (0x3f896aaf, 0x47f010ad)]
z = zipfile.ZipFile(sys.argv[1]); by = {i.CRC: i for i in z.infolist()}; need = [c for p in MAIN for c in p] + [0x121ab09a]
miss = [c for c in need if c not in by]
if miss: sys.exit('%d of %d program files are missing in %s: the set "stunrun" (rev 6) is needed' % (len(miss), len(need), sys.argv[1]))
m = bytearray(b'\xff' * 0x100000)
for k, (a, b) in enumerate(MAIN): m[k * 0x20000:(k + 1) * 0x20000:2] = z.read(by[a]); m[k * 0x20000 + 1:(k + 1) * 0x20000:2] = z.read(by[b])
os.makedirs(sys.argv[2], exist_ok=True); open(sys.argv[2] + '/main.bin', 'wb').write(m); open(sys.argv[2] + '/snd.bin', 'wb').write(z.read(by[0x121ab09a]))
