#!/bin/bash
# Translates the programs in the player's stunrun.zip to C and builds the game (build/stunrunner) and the windowless test program (build/headless).
# usage: tools/build_port.sh [stunrun.zip]      needs: gcc 15 or newer, python3, SDL3, zlib
set -e; cd "$(dirname "$0")/.."; ROM=$(tools/find_rom.sh "$1"); mkdir -p build/p build/rom src/gen; G=src/gen; P=build/p
python3 tools/rom_parts.py "$ROM" build/rom
python3 tools/m68k2c.py build/rom/main.bin tools/hints/game.txt $G; python3 tools/snd2c.py build/rom/snd.bin tools/hints/sound.txt $G/snd_gen.c
export SDL=$(pkg-config --cflags sdl3)
cc() { printf '%s\n' "$@" | xargs -P $(nproc) -I{} sh -c 'case {} in *.cpp) C="g++ -std=c++20 -O3";; *) C="gcc -O2";; esac; exec $C -w -Isrc $SDL -c {} -o build/p/$(basename $(basename {} .c) .cpp).o'; }
cc $G/game*.c $G/snd_gen.c src/board.c src/rom.c src/inside.c src/gsp.c src/hd.cpp src/hdbuild.cpp src/interp.cpp src/sound.cpp src/ymfm/ymfm_opm.cpp src/headless.c src/main.c src/pad.c src/crt.c src/ui.c
CORE="$P/game*.o $P/snd_gen.o $P/board.o $P/rom.o $P/inside.o $P/gsp.o $P/hd.o $P/interp.o $P/sound.o $P/ymfm_opm.o"
# the two graphics programs are packed in the ROM: the game unpacks them itself (src/boot_dump.c)
mkdir -p build/boot; B=build/boot; gcc -w -O1 -Isrc -c src/boot_dump.c -o $B/main.o; gcc -w -DSTUB_GSP -Isrc -c src/stubs.c -o $B/nogsp.o; gcc -w -Isrc -c src/stubs.c -o $B/nodsp.o
g++ -o $B/dump1 $CORE $B/*.o -lm -lz; $B/dump1 "$ROM" gsp build/rom/gsp.bin; python3 tools/gsp2c.py build/rom/gsp.bin tools/gsp_ops.txt $G/gsp_gen.c; cc $G/gsp_gen.c
g++ -o $B/dump2 $CORE $B/main.o $B/nodsp.o $P/gsp_gen.o -lm -lz; $B/dump2 "$ROM" adsp build/rom/adsp.bin; python3 tools/dsp2c.py build/rom/adsp.bin $G/dsp_gen.c; cc $G/dsp_gen.c
CORE="$CORE $P/gsp_gen.o $P/dsp_gen.o"; g++ -o build/headless $CORE $P/headless.o -lm -lz
g++ -o build/stunrunner $CORE $P/main.o $P/pad.o $P/crt.o $P/ui.o $P/hdbuild.o $(pkg-config --libs sdl3) -lm -lz; echo "built: build/stunrunner"
