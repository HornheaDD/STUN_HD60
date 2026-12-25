#!/bin/bash
# The version for everybody: Windows .exe, Linux AppImage and plain Linux program. They hold no ROM and nothing made from it: the player's own stunrun.zip is translated at every start (src/jit.cpp),
# and the HD pictures are made on the player's PC. usage: tools/build_public.sh      result: build/public/
# needs in build/deps: SDL3, zlib, the old C library and TinyCC with tools/tcc/patch.py for both systems, Real-ESRGAN (see NOTES.md), and appimagetool (APPIMAGETOOL=path)
set -e; cd "$(dirname "$0")/.."; D=build/deps; OUT=build/public; H=$HOME/mame/package; mkdir -p $OUT build/p-win build/p-lin build/jit build/tools-win build/tools-lin
for h in m68:m68 snd6502:snd gsp:gsp dsp:dsp; do python3 tools/split_rt.py src/${h%:*}.h ${h#*:} build/jit; done
python3 - "$H/STUNRunnerHD60.AppDir/usr/share/stun60/realesrgan" "$H/out-hd/STUNRunnerHD60-windows/bin/realesrgan" $D/gomp/usr/lib/x86_64-linux-gnu/libgomp.so.1.0.0 <<'P'
import os, struct, sys, zlib
lin, win, gomp = sys.argv[1:]; models = ['models/realesrgan-x4plus.bin', 'models/realesrgan-x4plus.param', 'models/realesr-animevideov3-x4.bin', 'models/realesr-animevideov3-x4.param', 'LICENSE.txt']
def pack(out, files):
    if os.path.exists(out) and all(os.path.getmtime(p) < os.path.getmtime(out) for _, p in files): return
    d = b''
    for n, p in files: b = open(p, 'rb').read(); c = zlib.compress(b, 9); d += struct.pack('<I', len(n)) + n.encode() + struct.pack('<II', len(b), len(c)) + c
    open(out, 'wb').write(d); print(out, len(d))
pack('build/tools-lin/tools.bin', [('realesrgan-ncnn-vulkan', lin + '/realesrgan-ncnn-vulkan'), ('lib/libgomp.so.1', gomp)] + [(m, lin + '/' + m) for m in models])
pack('build/tools-win/tools.bin', [(n, win + '/' + n) for n in ['realesrgan-ncnn-vulkan.exe', 'vcomp140.dll'] + models])
P
one() { t=$1; f=$2; o=build/p-$t/$(basename ${f%.*}).o; [ "$(ls -t $o $f src/*.h build/jit/* build/tools-$t/* 2>/dev/null | head -1)" = $o ] && return 0; case $t in win) C=x86_64-w64-mingw32-gcc; X=x86_64-w64-mingw32-g++; T=tccwin;; lin) C=gcc; X=g++; T=tccsrc;; esac
	case $f in *.cpp) exec $X -std=gnu++20 -O3 -w -Isrc -Ibuild/jit -Ibuild/deps/$T --embed-dir=build/jit --embed-dir=. -Ibuild/deps/$t/include -c $f -o $o;; *) exec $C -O2 -w -DINSIDE_TOOLS --embed-dir=build/tools-$t -Isrc -Ibuild/deps/$t/include -c $f -o $o;; esac; }; export -f one
for t in win lin; do for f in build/jit/rt_{m68,snd,gsp,dsp}.c src/{board,rom,inside,gsp,headless,main,pad,crt,ui}.c src/{hd,hdbuild,interp,sound,jit,translate}.cpp src/ymfm/ymfm_opm.cpp; do echo $t $f; done; done | xargs -P $(nproc) -L1 bash -c 'one $0 $1'
x86_64-w64-mingw32-gcc -c $D/tccwin/win32/lib/chkstk.S -o build/p-win/chkstk.o
objs() { ls build/p-$1/*.o $D/$1/z/*.o | grep -v "/$2.o\|old_linux"; }; small='/pad.o\|/crt.o\|/ui.o\|/hdbuild.o'
x86_64-w64-mingw32-windres package/app.rc -o build/p-win.res.o
WL="-static $D/win/lib/libSDL3.a -lm -lkernel32 -luser32 -lgdi32 -lwinmm -limm32 -lole32 -loleaut32 -lversion -luuid -ladvapi32 -lsetupapi -lshell32 -ldinput8"
x86_64-w64-mingw32-g++ -s -mwindows -o "$OUT/STUN-Runner-windows-x64.exe" $(objs win headless) build/p-win.res.o $D/tccwin/libtcc.a $WL; x86_64-w64-mingw32-g++ -s -o build/headless-pub.exe $(objs win main | grep -v $small) $D/tccwin/libtcc.a -static -lm
gcc -O2 -w -fno-builtin -c src/old_linux.c -o build/p-lin/old_linux.o; G=$D/glibc; A=usr/lib/x86_64-linux-gnu; GG=$(echo $D/gccgen/usr/lib/gcc/x86_64-pc-linux-gnu/*)
LL="$D/tccsrc/libtcc.a build/p-lin/old_linux.o -static-libstdc++ -static-libgcc --sysroot=$PWD/$G -B$PWD/$GG -L$PWD/$GG -B$PWD/$G/$A -L$PWD/$G/$A -L$PWD/$G/lib/x86_64-linux-gnu -Wl,--no-as-needed -lpthread -ldl -Wl,--as-needed -lm -lrt"
g++ -s -o $OUT/STUN-Runner-linux-x86_64 $(objs lin headless) $D/lin/lib/libSDL3.a $LL; g++ -s -o build/headless-pub $(objs lin main | grep -v $small) $LL
T=$(mktemp -d); cp $OUT/STUN-Runner-linux-x86_64 "$T/AppRun"; cp package/stunrunner-pc.desktop "$T/"; cp src/icon.png "$T/stunrunner-pc.png"; cp src/icon.png "$T/.DirIcon"; [ -f package/LICENSES.txt ] && cp package/LICENSES.txt "$T/"
chmod -R a+rX "$T"; ARCH=x86_64 "${APPIMAGETOOL:-$H/tools/appimagetool-x86_64.AppImage}" --appimage-extract-and-run --no-appstream "$T" "$OUT/STUN-Runner-x86_64.AppImage" > build/appimage-pub.log 2>&1 || { tail build/appimage-pub.log; exit 1; }
ls -la $OUT; echo "newest C library function needed: $(objdump -T $OUT/STUN-Runner-linux-x86_64 | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1)"
