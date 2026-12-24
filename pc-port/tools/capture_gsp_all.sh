#!/bin/bash
# record the drawing processor in many situations -> private/gsp/*.gsp
cd "$(dirname "$0")/.."; export C=$PWD/private/gsp; mkdir -p $C
one() { n=$1; shift; bash tools/capture.sh gsp_$n SCRIPT=capture_gsp.lua OUT=$C/$n.gsp "$@"; }; export -f one
{ for l in $(seq 0 23); do echo "L$(printf %02d $l) LEV=$l F0=1150 F1=1450"; done
echo "attract1 ATTRACT=1 F0=600 F1=1600
attract2 ATTRACT=1 F0=1600 F1=2600
attract3 ATTRACT=1 F0=2600 F1=3600
start F0=620 F1=1200
play1 F0=1200 F1=2200
play2 F0=3000 F1=4000
play3 F0=4500 F1=5500
adv1 AY=255 F0=900 F1=1900
adv2 AY=255 F0=3500 F1=4500"; } | xargs -P 12 -L 1 bash -c 'one "$@"' _ | paste - - | sort
