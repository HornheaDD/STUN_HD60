#!/bin/bash
# capture.sh name [ENV=val ...]: one headless arcade run -> private/cap/name.job (scratch cfg/nvram, never the user's)
cd "$(dirname "$0")/.." || exit 1; N=$1; shift
D=$(mktemp -d); export OUT="$PWD/private/cap/$N.${EXT:-job}" STUN60_HD=; [ $# -gt 0 ] && export "$@"
timeout -s KILL 100 "$HOME/mame/build/mame-mame0285/stun60" stunrun -inipath "$D" -rompath "$HOME/mame/roms" -cfg_directory "$D" \
  -nvram_directory "$D" -snapshot_directory "$D" -video none -sound none -nothrottle -autoboot_delay ${DELAY:-0} \
  -autoboot_script "$PWD/tools/${SCRIPT:-capture_jobs.lua}" > "$D/log" 2>&1
echo "$N: exit $? $(grep -aE "^(jobs|start|accesses)" "$D/log" || tail -n 2 "$D/log")"
