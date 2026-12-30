#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$ROOT/build-wasm"
OUT_DIR="$ROOT/website/public/engines"

mkdir -p "$OUT_DIR"

emcmake cmake -S "$ROOT/wasm" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Release
cmake --build "$BUILD_DIR" -j

cp "$BUILD_DIR/waterfish.js" "$OUT_DIR/waterfish.js"
cp "$BUILD_DIR/waterfish.wasm" "$OUT_DIR/waterfish.wasm"

echo "Built WASM engine into $OUT_DIR:"
ls -lh "$OUT_DIR/waterfish.js" "$OUT_DIR/waterfish.wasm"
