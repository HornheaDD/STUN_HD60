#!/bin/bash
# Private single-file copies with the ROM and the HD pictures inside: Windows .exe, Linux AppImage, plain Linux program. They hold ROM data: never publish them.
# usage: tools/build_all.sh [stunrun.zip] [HD pack folder]      result: build/private-copy/     needs build/deps (SDL3 and zlib for both systems, old C library, see NOTES.md) and appimagetool (APPIMAGETOOL=path)
set -e; cd "$(dirname "$0")/.."; ROM=$(realpath "$(tools/find_rom.sh "$1")"); PACK=${2:-$HOME/mame/hdpack/pack}; [ -f src/gen/dsp_gen.c ] || tools/build_port.sh "$ROM"
D=build/deps; I=build/inside; OUT=build/private-copy; mkdir -p $I $OUT build/o-win build/o-lin; cmp -s "$ROM" $I/stunrun.zip || cp "$ROM" $I/stunrun.zip
python3 - "$PACK" $I/hdpack.bin <<'P'
import glob, struct, sys
f = sorted(glob.glob(sys.argv[1] + '/*.s60bg')); assert f, 'no HD pictures'
d = b"".join(struct.pack("<I", len(d)) + d for d in (open(n, "rb").read() for n in f)); import os
if not os.path.exists(sys.argv[2]) or open(sys.argv[2], "rb").read() != d: open(sys.argv[2], "wb").write(d)
print(len(f), "HD pictures inside")
P
one() { t=$1; f=$2; o=build/o-$t/$(basename ${f%.*}).o; new=$(ls -t $o $f src/*.h build/inside/* 2>/dev/null | head -1); [ "$new" = $o ] && return 0; case $t in win) C=x86_64-w64-mingw32-gcc; X=x86_64-w64-mingw32-g++;; lin) C=gcc; X=g++;; esac; o=build/o-$t/$(basename ${f%.*}).o
	case $f in *.cpp) exec $X -std=gnu++20 -O3 -w -Isrc -Ibuild/deps/$t/include -c $f -o $o;; *) exec $C -O2 -w -DINSIDE --embed-dir=build/inside -Isrc -Ibuild/deps/$t/include -c $f -o $o;; esac; }; export -f one
for t in win lin; do for f in src/gen/{game*,snd_gen,gsp_gen,dsp_gen}.c src/{board,rom,inside,gsp,headless,main,pad,crt,ui}.c src/{hd,hdbuild,interp,sound}.cpp src/ymfm/ymfm_opm.cpp; do echo $t $f; done; done | xargs -P $(nproc) -L1 bash -c 'one $0 $1'
objs() { ls build/o-$1/*.o $D/$1/z/*.o | grep -v "/$2.o\|old_linux"; }
x86_64-w64-mingw32-windres package/app.rc -o build/o-win.res.o
WL="-static $D/win/lib/libSDL3.a -lm -lkernel32 -luser32 -lgdi32 -lwinmm -limm32 -lole32 -loleaut32 -lversion -luuid -ladvapi32 -lsetupapi -lshell32 -ldinput8"
x86_64-w64-mingw32-g++ -s -mwindows -o "$OUT/STUN Runner.exe" $(objs win headless) build/o-win.res.o $WL; x86_64-w64-mingw32-g++ -s -o build/headless.exe $(objs win main | grep -v '/pad.o\|/crt.o\|/ui.o') -static -lm
# Linux: C++ library of plain Arch (runs on every 64-bit processor), linked against the C library of Debian 11
gcc -O2 -w -fno-builtin -c src/old_linux.c -o build/o-lin/old_linux.o; G=$D/glibc; A=usr/lib/x86_64-linux-gnu; GG=$(echo $D/gccgen/usr/lib/gcc/x86_64-pc-linux-gnu/*)
LL="build/o-lin/old_linux.o -static-libstdc++ -static-libgcc --sysroot=$PWD/$G -B$PWD/$GG -L$PWD/$GG -B$PWD/$G/$A -L$PWD/$G/$A -L$PWD/$G/lib/x86_64-linux-gnu -Wl,--no-as-needed -lpthread -ldl -Wl,--as-needed -lm -lrt"
g++ -s -o $OUT/stunrunner $(objs lin headless) $D/lin/lib/libSDL3.a $LL; g++ -s -o build/headless-old $(objs lin main | grep -v '/pad.o\|/crt.o\|/ui.o') $LL
T=$(mktemp -d); cp $OUT/stunrunner "$T/AppRun"; cp package/stunrunner-pc.desktop "$T/"; cp src/icon.png "$T/stunrunner-pc.png"; cp src/icon.png "$T/.DirIcon"
chmod -R a+rX "$T"; ARCH=x86_64 "${APPIMAGETOOL:-$HOME/mame/package/tools/appimagetool-x86_64.AppImage}" --appimage-extract-and-run --no-appstream "$T" "$OUT/STUN_Runner-x86_64.AppImage" > build/appimage.log 2>&1 || { tail build/appimage.log; exit 1; }
ls -la $OUT
