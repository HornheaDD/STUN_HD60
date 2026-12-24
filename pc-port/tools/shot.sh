#!/bin/bash
# shot.sh FRAME: same-run capture of 3D jobs + arcade video memory list + palette + MAME screenshot -> private/shot/FRAME/
cd "$(dirname "$0")/.." || exit 1; R=$PWD; D=$R/private/shot/$1; mkdir -p "$D"; cd "$D" || exit 1
printf 'dofile("%s/tools/capture_jobs.lua")\ndofile(os.getenv("HOME").."/mame/scripts/re-probes/col/capcol.lua")\n' "$R" > both.lua
export OUT=$D/jobs.job ATTRACT=1 F0=$(($1-150)) F1=99999 TF=$1 TAG=c STUN60_HD=
timeout -s KILL 60 "$HOME/mame/build/mame-mame0285/stun60" stunrun -inipath "$D" -rompath "$HOME/mame/roms" -cfg_directory "$D" -nvram_directory "$D" \
  -snapshot_directory "$D/snap" -video none -sound none -nothrottle -autoboot_script both.lua > log 2>&1
echo "$1 exit $? $(ls snap/stunrun | tr '\n' ' ') $(stat -c %s jobs.job c.bin | tr '\n' ' ')"
