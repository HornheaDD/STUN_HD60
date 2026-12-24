#!/bin/bash
# prints where stunrun.zip is: the argument, private/, this folder, or MAME's usual ROM folders
cd "$(dirname "$0")/.."; for f in "$1" "$1/stunrun.zip" private/stunrun.zip stunrun.zip ~/mame/roms/stunrun.zip ~/.mame/roms/stunrun.zip; do [ -f "$f" ] && { echo "$f"; exit 0; }; done
echo "stunrun.zip not found. usage: tools/build_port.sh path/to/stunrun.zip" >&2; exit 1
