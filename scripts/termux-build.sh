#!/data/data/com.termux/files/usr/bin/sh
# Builds ChessForge3D.muxapp on an Android phone inside Termux.
# Usage (from the project folder):  sh scripts/termux-build.sh [--stockfish]
# A Debian (glibc, aarch64) container is used because binaries built natively in Termux
# link against Android's bionic libc and will not run on muOS.
set -eu

WITH_SF=0
[ "${1:-}" = "--stockfish" ] && WITH_SF=1

pkg update -y
pkg install -y proot-distro
proot-distro list 2>/dev/null | grep -q 'debian.*installed' || proot-distro install debian

ROOT="$(pwd)"
proot-distro login debian --bind "$ROOT:/work" -- sh -c "
set -eu
apt-get update
apt-get install -y g++ cmake pkg-config libsdl2-dev zip git make wget ca-certificates
cd /work
cmake -S . -B build-tests -DCHESSFORGE_BUILD_TESTS=ON
cmake --build build-tests -j2
./build-tests/chess_rules_tests
cmake -S . -B build-rg35xx -DCMAKE_BUILD_TYPE=Release
cmake --build build-rg35xx -j2
SF=''
if [ '$WITH_SF' = 1 ]; then
  rm -rf /tmp/Stockfish
  git clone --depth 1 --branch sf_17.1 https://github.com/official-stockfish/Stockfish.git /tmp/Stockfish
  cd /tmp/Stockfish/src
  make -j2 net
  make -j2 build ARCH=armv8 COMP=gcc
  cp stockfish /work/stockfish.bin
  SF=/work/stockfish.bin
  cd /work
fi
sh scripts/package.sh build-rg35xx \$SF
rm -f /work/stockfish.bin
"
echo "Done: $ROOT/out/ChessForge3D.muxapp"
echo "Copy it to <SD>/MUOS/ARCHIVE/ and install via Applications > Archive Manager."
