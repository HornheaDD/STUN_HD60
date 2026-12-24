#!/bin/bash
# start the PC port (builds it first if needed). usage: ./play.sh [stunrun.zip]. Keys: 5 coin (only with free play off), 1/Enter start, arrows steer, Ctrl/Space fire, F11 full screen, P pause menu (pad: left bumper), W widescreen, C screen look (CRT, scanlines, plain), M sound, - + volume, Esc quit
cd "$(dirname "$0")"; [ -x build/stunrunner ] || tools/build_port.sh "$1" || exit; exec ./build/stunrunner "$@"
