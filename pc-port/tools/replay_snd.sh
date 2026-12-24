#!/bin/bash
# replay every sound recording: program (must end "failed 0 ... late 0") and chips (compare every sample)
cd "$(dirname "$0")/.."; mkdir -p build/sr; rm -f build/sr/*.txt
ls private/snd/*.snd | xargs -P 10 -I{} sh -c 'b=$(basename {} .snd); HINTS=build/sr/$b.seen ./build/test_snd private/snd.bin {} > build/sr/$b.txt 2>&1; ./build/test_chips private/oki.bin {} > build/sr/$b.chips.txt 2>&1'
grep -h MISMATCH build/sr/*.txt | head; grep -h TOTAL build/sr/*.txt | grep accesses | awk '{f+=$3;a+=$5;i+=$7;t+=$9;l+=$11;u+=$15} END{print NR,"program recordings: failed",f,"accesses",a,"interrupts",i,"times",t,"late",l,"untranslated",u}'
sort -u build/sr/*.seen | wc -l | sed 's/$/ different instructions ran/'; grep -h "chip status" build/sr/*.chips.txt | awk '{w+=$4;n+=$6} END{print "chip status reads",n,"different",w}'; for c in ym oki mix; do echo "worst $c: $(grep -h "^  $c " build/sr/*.chips.txt | sort -t/ -k2 | awk '{print $NF, $0}' | sort -g | tail -1 | cut -d' ' -f2-)"; done
