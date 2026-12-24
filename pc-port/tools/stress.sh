#!/bin/bash
# run the finished port on every level, both course choices and with random players; anything untranslated or a restart is reported
cd "$(dirname "$0")/.."; export N=${1:-9000}; mkdir -p build/st; rm -f build/st/*.txt
{ for l in $(seq 0 23); do echo "LEV=$l"; done; echo AY=255; echo AY=0; for s in $(seq 1 30); do echo "SEED=$s"; done; } | xargs -P 12 -I{} sh -c 'env {} ./build/headless private $N > build/st/{}.txt 2>&1 || true'
echo "runs: $(ls build/st | wc -l)  finished: $(grep -l 'real time' build/st/*.txt | wc -l)"; grep -h "STOP\|restarted" build/st/*.txt | sed 's/frame [0-9]*/frame N/' | sort | uniq -c | sort -rn; grep -h "levels seen" build/st/*.txt | tr ' ' '\n' | grep '^[0-9]' | sort -nu | tr '\n' ' '
