#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ARCH="${1:-generic}"
BUILD_DIR="$ROOT/build-windows-${ARCH}"

cmake -S "$ROOT/engine" -B "$BUILD_DIR" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_SYSTEM_NAME=Windows \
    -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++-posix \
    -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc-posix \
    -DWATERFISH_ARCH="$ARCH" \
    -DWATERFISH_BUILD_TESTS=OFF

cmake --build "$BUILD_DIR" -j
ls -lh "$BUILD_DIR/waterfish.exe"
