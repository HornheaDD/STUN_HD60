#!/bin/bash
# record the main CPU in many situations -> private/cpu/*.cpu   (arg: batch name)
cd "$(dirname "$0")/.."; C=$PWD/private/cpu; mkdir -p $C
one() { n=$1; shift; bash tools/capture.sh cpu_$n SCRIPT=capture_cpu.lua OUT=$C/$n.cpu "$@"; }; export -f one; export C
{ if [ "$1" = levels ]; then for l in $(seq 0 23); do echo "L$(printf %02d $l) LEV=$l F0=1150 F1=1900"; done
else echo "boot ATTRACT=1 F0=30 F1=1000
attract1 ATTRACT=1 F0=1000 F1=2600
attract2 ATTRACT=1 F0=2600 F1=4200
start F0=560 F1=1200
play1 F0=1200 F1=2700
play2 F0=2700 F1=4200
play3 F0=4200 F1=5700
adv1 AY=255 F0=900 F1=2400
adv2 AY=255 F0=2400 F1=3900
adv3 AY=255 F0=3900 F1=5400"; fi; } | xargs -P 10 -L 1 bash -c 'one "$@"' _ | paste - - | sort
