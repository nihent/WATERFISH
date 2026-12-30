#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
VERSION="0.2.0"

chmod +x "$ROOT/scripts/build_wasm.sh" "$ROOT/scripts/build_windows.sh"

mkdir -p "$ROOT/releases/windows" "$ROOT/releases/linux" "$ROOT/releases/macos" \
         "$ROOT/releases/checksums" "$ROOT/releases/manifests"

# Build Linux (generic x86-64 safe baseline + AVX2 optimized)
for ARCH in generic avx2; do
    BDIR="$ROOT/build-linux-${ARCH}"
    cmake -S "$ROOT/engine" -B "$BDIR" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release -DWATERFISH_ARCH="$ARCH" -DWATERFISH_BUILD_TESTS=OFF
    cmake --build "$BDIR" -j
    PKG="$ROOT/releases/linux/waterfish-${VERSION}-linux-x86_64-${ARCH}"
    mkdir -p "$PKG"
    cp "$BDIR/waterfish" "$PKG/waterfish"
    cp "$ROOT/LICENSE" "$ROOT/README.md" "$PKG/"
    if [ -f "$ROOT/networks/wfnn-v1-baseline.wfnn" ]; then
        cp "$ROOT/networks/wfnn-v1-baseline.wfnn" "$PKG/"
    fi
    cat > "$PKG/BUILD_INFO.txt" <<EOF
WATERFISH ${VERSION}
Platform: Linux x86_64
CPU Tier: ${ARCH}
Compiler: $(g++ --version | head -n1)
Built UTC: $(date -u +"%Y-%m-%dT%H:%M:%SZ")
EOF
    tar -C "$ROOT/releases/linux" -czf "${PKG}.tar.gz" "$(basename "$PKG")"
    rm -rf "$PKG"
done

# Build Windows (generic + avx2) using MinGW-w64 posix threads
for ARCH in generic avx2; do
    "$ROOT/scripts/build_windows.sh" "$ARCH"
    BDIR="$ROOT/build-windows-${ARCH}"
    PKG="$ROOT/releases/windows/waterfish-${VERSION}-windows-x86_64-${ARCH}"
    mkdir -p "$PKG"
    cp "$BDIR/waterfish.exe" "$PKG/waterfish.exe"
    cp "$ROOT/LICENSE" "$ROOT/README.md" "$PKG/"
    if [ -f "$ROOT/networks/wfnn-v1-baseline.wfnn" ]; then
        cp "$ROOT/networks/wfnn-v1-baseline.wfnn" "$PKG/"
    fi
    cat > "$PKG/BUILD_INFO.txt" <<EOF
WATERFISH ${VERSION}
Platform: Windows x86_64 (static MinGW-w64 build)
CPU Tier: ${ARCH}
Compiler: $(x86_64-w64-mingw32-g++-posix --version | head -n1)
Built UTC: $(date -u +"%Y-%m-%dT%H:%M:%SZ")
EOF
    (cd "$ROOT/releases/windows" && python3 -c "
import zipfile, os, sys
base = sys.argv[1]
with zipfile.ZipFile(base + '.zip', 'w', zipfile.ZIP_DEFLATED) as zf:
    for r, _, files in os.walk(base):
        for f in files:
            p = os.path.join(r, f)
            zf.write(p, p)
" "$(basename "$PKG")")
    rm -rf "$PKG"
done

# Generate SHA-256 checksums for all real archives
(cd "$ROOT/releases" && find linux windows -type f \( -name '*.tar.gz' -o -name '*.zip' \) | sort | xargs sha256sum) \
    > "$ROOT/releases/checksums/SHA256SUMS.txt"

cat "$ROOT/releases/checksums/SHA256SUMS.txt"
echo "Release packaging complete."
