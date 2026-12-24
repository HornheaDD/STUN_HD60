#!/bin/bash
# Rebuild the 3D engine and replay every recorded arcade job (private/cap/*.job). Must end with "wrong 0".
set -e; cd "$(dirname "$0")"; mkdir -p build src/gen
[ -f src/gen/dsp_gen.c ] || tools/build_port.sh
gcc -O2 -Wall -Wno-misleading-indentation -o build/test_dsp src/test_dsp.c src/gen/dsp_gen.c
gcc -O2 -w -o build/list_dump src/list_dump.c src/gen/dsp_gen.c
ls private/cap/*.job | xargs -P 10 -n 3 ./build/test_dsp private/sim.bin > build/all.txt || true
grep -v TOTAL build/all.txt | grep -v " 0 wrong" || true
awk '/TOTAL/{j+=$2;w+=$4;p+=$6} END{print "jobs",j,"wrong",w,"port writes compared",p; exit w||!j}' build/all.txt
