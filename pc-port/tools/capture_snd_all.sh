#!/bin/bash
# record the sound board in many situations -> private/snd/*.snd (+ .ym .oki .mix samples); each run starts at power-on
cd "$(dirname "$0")/.."; C=$PWD/private/snd; mkdir -p $C
one() { n=$1; shift; bash tools/capture.sh snd_$n SCRIPT=capture_snd.lua OUT=$C/$n.snd "$@"; }; export -f one; export C
{ echo "attract ATTRACT=1 F1=4200"; echo "play1 F1=3600"; echo "adv1 AY=255 F1=3600"; for l in $(seq 1 23); do echo "L$(printf %02d $l) LEV=$l F1=2100"; done; } | xargs -P 10 -L 1 bash -c 'one "$@"' _ | paste - - | sort
