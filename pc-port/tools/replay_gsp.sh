#!/bin/bash
# replay every drawing recording through the C port; prints failures and a total
cd "$(dirname "$0")/.."; rm -f build/gseen.*; ls private/gsp/*.gsp | xargs -P 10 -I{} sh -c 'SEEN=build/gseen.$(basename {}) ./build/test_gsp {}' > build/replayg.txt
grep -v "EXACT\|^TOTAL" build/replayg.txt; awk '/^TOTAL/{f+=$3;a+=$5;i+=$7;n++} END{print n" drawing recordings, failed "f", accesses "a", interrupts "i}' build/replayg.txt
python3 - <<'P'
import glob
s=bytearray(0x2000)
for f in glob.glob('build/gseen.*'):
    for i,b in enumerate(open(f,'rb').read()):
        if b: s[i]=1
print('distinct drawing instructions verified',sum(s))
P
