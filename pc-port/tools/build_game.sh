#!/bin/bash
# translate + compile the step-exact test build of the game logic
set -e; cd "$(dirname "$0")/.."; mkdir -p build/g; python3 tools/m68k2c.py private/main.bin tools/hints/game.txt src/gen
ls src/gen/game*.c src/test_game.c | xargs -P 14 -I{} sh -c 'gcc -O1 -w -DM68_STEP -Isrc -c {} -o build/g/$(basename {} .c).o'
gcc -o build/test_game build/g/*.o
