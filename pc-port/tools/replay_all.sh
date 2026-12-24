#!/bin/bash
# replay every CPU recording through the C game logic; prints failures and a total
cd "$(dirname "$0")/.."; rm -f build/seen.*; ls private/cpu/*.cpu | xargs -P 8 -I{} sh -c 'SEEN=build/seen.$(basename {}) ./build/test_game private/main.bin {}' > build/replay.txt
grep -v "EXACT\|^TOTAL" build/replay.txt; awk '/^TOTAL/{f+=$3;a+=$5;i+=$7;n++} END{print n" recordings, failed "f", accesses "a", interrupts "i}' build/replay.txt
python3 - <<'P'
import glob
s=bytearray(0x60000)
for f in glob.glob('build/seen.*'):
    for i,b in enumerate(open(f,'rb').read()):
        if b: s[i]=1
print('distinct instructions executed and verified:',sum(s))
P
