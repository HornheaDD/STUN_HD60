#!/bin/bash
# the translator inside the game (src/translate.cpp) must write exactly what tools/*2c.py write (src/gen)
cd "$(dirname "$0")/.."; T=$(mktemp -d); g++ -std=gnu++20 -O2 -w -Isrc src/translate.cpp src/test_translate.cpp -o $T/t && $T/t build/rom $T || exit 1; bad=0; for f in src/gen/*; do cmp $f $T/$(basename $f) || bad=1; done; [ $bad = 0 ] && echo "translator: all files identical"; exit $bad
