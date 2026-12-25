#!/bin/bash
# start without a ROM, a wrong file, the right file; then a second start that must find the copy by itself. Needs a finished build. SHOTS=dir keeps the pictures
set -e; cd "$(dirname "$0")/.."; P=${P:-build/p}; if [ $P = build/p-lin ]; then SF=-Ibuild/deps/lin/include; LIBS="$(ls build/deps/lin/z/*.o) build/deps/tccsrc/libtcc.a build/deps/lin/lib/libSDL3.a -lm -ldl"; else SF=$(pkg-config --cflags sdl3); LIBS="$(pkg-config --libs sdl3) -lm -lz"; fi     # P=build/p-lin: test the public build
 ZIP=$(realpath "$(tools/find_rom.sh "$1")"); T=$(mktemp -d); mkdir -p "$T/bin" "$T/data" "$T/home"; echo hello > "$T/bad.zip"
gcc -w -O2 -Isrc $SF -c src/test_rom.c -o "$T/t.o"; g++ -o "$T/bin/t" $(ls $P/*.o | grep -v '/main.o\|headless.o\|old_linux') "$T/t.o" $LIBS
export HOME=$T/home XDG_DATA_HOME=$T/data SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy ZIP BAD=$T/bad.zip SHOTS=${SHOTS:-$T} FRAMES=120; cd "$T"
timeout 60 bin/t | grep frames || { echo "FAIL first start"; exit 1; }; cmp "$ZIP" data/stunrunner-pc/stunrun.zip || { echo "FAIL copy"; exit 1; }
unset ZIP; SHOTS=$T BAD= ASKFRAMES=1 timeout 60 bin/t | grep frames || { echo "FAIL second start"; exit 1; }; echo "start without a ROM: ok"
