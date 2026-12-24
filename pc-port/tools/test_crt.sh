#!/bin/bash
# pictures of every screen look, no window or sound. usage: SHOTS=dir [AT=1500] [WIDE=1080] tools/test_crt.sh   Needs a finished build.
set -e; cd "$(dirname "$0")/.."; T=$(mktemp -d); gcc -w -O2 -Isrc $(pkg-config --cflags sdl3) -c src/test_crt.c -o "$T/t.o"
g++ -o "$T/test_crt" $(ls build/p/*.o | grep -v '/main.o\|headless.o') "$T/t.o" $(pkg-config --libs sdl3) -lm -lz
XDG_DATA_HOME=$T SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy AUTOPLAY=1 AT=${AT:-1500} timeout 100 "$T/test_crt" private
