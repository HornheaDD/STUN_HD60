#!/bin/bash
# pad and pause menu test: no window, no sound device, own settings folder. Needs a finished build. SHOTS=dir also saves pictures of the menu
set -e; cd "$(dirname "$0")/.."; T=$(mktemp -d); O=$(ls build/p/*.o | grep -v "/main.o\|headless.o")
gcc -w -O2 -Isrc $(pkg-config --cflags sdl3) -c src/test_pad.c -o "$T/test_pad.o"; g++ -o build/test_pad $O "$T/test_pad.o" $(pkg-config --libs sdl3) -lm -lz
XDG_DATA_HOME=$T PADFILE=$T/stunrunner-pc/pad.txt SDL_VIDEO_DRIVER=offscreen SDL_RENDER_DRIVER=software SDL_AUDIO_DRIVER=dummy timeout 110 build/test_pad private
