#!/bin/bash
# Compares pictures of the public builds (Linux, Ubuntu 20.04, Windows through Wine) with the build made from src/gen, all at the same time. usage: tools/test_public.sh stunrun.zip work-folder wine-prefix
cd "$(dirname "$0")/.."; Z=$(realpath "$1"); S=$(realpath "$2"); P=$3; export LEV=11 AY=255 WIDESCREEN=1 JITLOG=1; N="2600 200"; cp "$Z" "$S/stunrun.zip"
build/headless-old "$Z" $N $S/n- > $S/n.log 2>&1 &
build/headless-pub "$Z" $N $S/l- > $S/l.log 2>&1 &
WINEPREFIX=$P WINEDEBUG=-all wine build/headless-pub.exe "Z:$Z" $N "Z:$S/w-" > $S/w.log 2>&1 &
bwrap --bind build/deps/u20 / --dev /dev --proc /proc --bind "$S" /mnt --ro-bind build/headless-pub /tmp/h /tmp/h /mnt/stunrun.zip $N /mnt/u- > $S/u.log 2>&1 &
wait; for k in n l w u; do echo "== $k"; grep -E 'program|real time|side|trans|sound:' $S/$k.log; done
for k in l w u; do same=0; for f in $S/n-*; do cmp -s $f $S/$k-${f#*/n-} && same=$((same + 1)); done; echo "$k: $same of $(ls $S/n-* | wc -l) pictures identical"; done
