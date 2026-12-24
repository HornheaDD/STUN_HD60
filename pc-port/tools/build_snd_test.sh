#!/bin/bash
# translate the sound program and build its replay test
set -e; cd "$(dirname "$0")/.."; python3 tools/snd2c.py private/snd.bin tools/hints/sound.txt src/gen/snd_gen.c
gcc -O2 -Wall -Wno-misleading-indentation -Wno-unused-label -DSND_TEST -Isrc -o build/test_snd src/test_snd.c src/gen/snd_gen.c
g++ -std=c++20 -O3 -w -Isrc -o build/test_chips src/test_chips.cpp src/ymfm/ymfm_opm.cpp
