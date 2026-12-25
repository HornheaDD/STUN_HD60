#!/bin/bash
# pad and pause menu test: no window, no sound device, own settings folder. Needs a finished build. SHOTS=dir also saves pictures of the menu
set -e; cd "$(dirname "$0")/.."; P=${P:-build/p}; if [ $P = build/p-lin ]; then SF=-Ibuild/deps/lin/include; LIBS="$(ls build/deps/lin/z/*.o) build/deps/tccsrc/libtcc.a build/deps/lin/lib/libSDL3.a -lm -ldl"; else SF=$(pkg-config --cflags sdl3); LIBS="$(pkg-config --libs sdl3) -lm -lz"; fi     # P=build/p-lin: test the public build
 T=$(mktemp -d); O=$(ls $P/*.o | grep -v "/main.o\|headless.o\|old_linux")
gcc -w -O2 -Isrc $SF -c src/test_pad.c -o "$T/test_pad.o"; g++ -o "$T/test_pad" $O "$T/test_pad.o" $LIBS
XDG_DATA_HOME=$T PADFILE=$T/stunrunner-pc/pad.txt SDL_VIDEO_DRIVER=offscreen SDL_RENDER_DRIVER=software SDL_AUDIO_DRIVER=dummy timeout 110 "$T/test_pad" private
