# TinyCC for both systems, with our change (tools/tcc/patch.py). commit b7f9029d4683bb6081de7052bc5dbac2eb14c0bd
cd "$(dirname "$0")/../.."; mkdir -p build/deps; cd build/deps; [ -f tcc.tar.gz ] || curl -sSfL https://codeload.github.com/TinyCC/tinycc/tar.gz/b7f9029d4683bb6081de7052bc5dbac2eb14c0bd -o tcc.tar.gz
one() { mkdir -p $1; tar xzf tcc.tar.gz -C $1 --strip-components=1; python3 ../../tools/tcc/patch.py $1; cd $1; shift; ./configure --prefix=/usr "$@" && make clean && make libtcc.a; }
one tccsrc > tcc.log 2>&1 & one tccwin --cross-prefix=x86_64-w64-mingw32- --targetos=WIN32 --cpu=x86_64 > tccwin.log 2>&1 & wait; ls -la tccsrc/libtcc.a tccwin/libtcc.a
