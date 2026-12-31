#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ANDROID_HOME="${ANDROID_HOME:-/opt/android-sdk}"
NDK_DIR="${ANDROID_NDK:-$(ls -d "$ANDROID_HOME"/ndk/* 2>/dev/null | sort -V | tail -n 1)}"
BUILD_TOOLS="${BUILD_TOOLS:-$(ls -d "$ANDROID_HOME"/build-tools/* 2>/dev/null | sort -V | tail -n 1)}"
PLATFORM_JAR="${PLATFORM_JAR:-$ANDROID_HOME/platforms/android-35/android.jar}"
API_LEVEL="${API_LEVEL:-24}"
ABIS=("arm64-v8a" "armeabi-v7a" "x86_64")

if [[ ! -d "$NDK_DIR" ]]; then
  echo "ERROR: Android NDK not found under $ANDROID_HOME/ndk" >&2
  exit 1
fi
if [[ ! -f "$PLATFORM_JAR" ]]; then
  PLATFORM_JAR="$(ls "$ANDROID_HOME"/platforms/android-*/android.jar | sort -V | tail -n 1)"
fi

TOOLCHAIN="$NDK_DIR/build/cmake/android.toolchain.cmake"
OUT_DIR="$ROOT/releases/android"
STAGE_DIR="$ROOT/build-android-apk"

rm -rf "$STAGE_DIR"
mkdir -p "$OUT_DIR" "$STAGE_DIR/lib" "$STAGE_DIR/classes" "$STAGE_DIR/gen" "$STAGE_DIR/compiled" "$STAGE_DIR/assets"

echo "==> Using NDK: $NDK_DIR"
echo "==> Using build-tools: $BUILD_TOOLS"
echo "==> Using android.jar: $PLATFORM_JAR"

# 1. Cross-compile native C++20 WATERFISH UCI binaries for each Android ABI
for ABI in "${ABIS[@]}"; do
  BUILD_DIR="$ROOT/build-android-${ABI}"
  echo "==> Building native WATERFISH for $ABI..."
  cmake -S "$ROOT/engine" -B "$BUILD_DIR" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" \
    -DANDROID_ABI="$ABI" \
    -DANDROID_PLATFORM="android-${API_LEVEL}" \
    -DANDROID_STL=c++_static \
    -DWATERFISH_ARCH=generic \
    -DWATERFISH_BUILD_TESTS=OFF

  cmake --build "$BUILD_DIR" -j

  mkdir -p "$STAGE_DIR/lib/$ABI"
  cp "$BUILD_DIR/waterfish" "$STAGE_DIR/lib/$ABI/libwaterfish.so"
  chmod 755 "$STAGE_DIR/lib/$ABI/libwaterfish.so"

  # Also package standalone UCI tar.gz for Termux / manual GUI import
  PKG_NAME="waterfish-0.2.0-android-${ABI}"
  PKG_DIR="$STAGE_DIR/pkg/$PKG_NAME"
  mkdir -p "$PKG_DIR"
  cp "$BUILD_DIR/waterfish" "$PKG_DIR/waterfish"
  cp "$ROOT/LICENSE" "$ROOT/README.md" "$ROOT/networks/wfnn-v1-baseline.wfnn" "$PKG_DIR/"
  tar -czf "$OUT_DIR/${PKG_NAME}.tar.gz" -C "$STAGE_DIR/pkg" "$PKG_NAME"
done

# 2. Bundle NNUE baseline network in APK assets
cp "$ROOT/networks/wfnn-v1-baseline.wfnn" "$STAGE_DIR/assets/wfnn-v1-baseline.wfnn"

# 3. Compile Android resources with aapt2
echo "==> Compiling resources with aapt2..."
"$BUILD_TOOLS/aapt2" compile --dir "$ROOT/android/res" -o "$STAGE_DIR/compiled/res.zip"
"$BUILD_TOOLS/aapt2" link \
  -I "$PLATFORM_JAR" \
  --manifest "$ROOT/android/AndroidManifest.xml" \
  --java "$STAGE_DIR/gen" \
  -o "$STAGE_DIR/unsigned-raw.apk" \
  "$STAGE_DIR/compiled/res.zip"

# 4. Compile Java sources -> DEX
echo "==> Compiling Java sources..."
JAVA_FILES=$(find "$ROOT/android/src" "$STAGE_DIR/gen" -name "*.java")
javac -source 8 -target 8 -bootclasspath "$PLATFORM_JAR" -classpath "$PLATFORM_JAR" -d "$STAGE_DIR/classes" $JAVA_FILES

echo "==> Running d8..."
CLASS_FILES=$(find "$STAGE_DIR/classes" -name "*.class")
"$BUILD_TOOLS/d8" --min-api "$API_LEVEL" --lib "$PLATFORM_JAR" --output "$STAGE_DIR" $CLASS_FILES

# 5. Package classes.dex, assets, and native libs (lib/*/libwaterfish.so) into APK
echo "==> Packaging APK..."
cp "$STAGE_DIR/unsigned-raw.apk" "$STAGE_DIR/unsigned.apk"
(
  cd "$STAGE_DIR"
  zip -q -u unsigned.apk classes.dex
  zip -q -r -u unsigned.apk assets
  zip -q -r -0 -u unsigned.apk lib
)

# 6. Zipalign & sign with debug/release keystore
echo "==> Aligning and signing APK..."
"$BUILD_TOOLS/zipalign" -f -p 4 "$STAGE_DIR/unsigned.apk" "$STAGE_DIR/aligned.apk"

KEYSTORE="$HOME/.android/debug.keystore"
if [[ ! -f "$KEYSTORE" ]]; then
  mkdir -p "$HOME/.android"
  keytool -genkeypair -v -keystore "$KEYSTORE" -storepass android -alias androiddebugkey \
    -keypass android -keyalg RSA -keysize 2048 -validity 10000 \
    -dname "CN=WATERFISH,O=Nihent,C=IN" >/dev/null 2>&1
fi

APK_OUT="$OUT_DIR/waterfish-0.2.0-android-oex.apk"
"$BUILD_TOOLS/apksigner" sign \
  --ks "$KEYSTORE" \
  --ks-pass pass:android \
  --key-pass pass:android \
  --out "$APK_OUT" \
  "$STAGE_DIR/aligned.apk"

# 7. Generate SHA-256 checksums
(
  cd "$OUT_DIR"
  sha256sum *.apk *.tar.gz > SHA256SUMS.txt
)

echo "==> Done! Android artifacts:"
ls -lh "$OUT_DIR"
