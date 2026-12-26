#!/bin/sh
set -eu
ROOT="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
: "${ANDROID_NDK_HOME:?Set ANDROID_NDK_HOME to your Android NDK directory}"
TOOLCHAIN="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake"
[ -f "$TOOLCHAIN" ] || { echo 'Android NDK CMake toolchain not found' >&2; exit 1; }
for ABI in arm64-v8a armeabi-v7a; do
  DIR="$ROOT/build/cmake-$ABI"
  cmake -S "$ROOT" -B "$DIR" -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" -DANDROID_ABI="$ABI" -DANDROID_PLATFORM=android-23 -DCMAKE_BUILD_TYPE=Release
  cmake --build "$DIR" --parallel
  mkdir -p "$ROOT/build/$ABI"
  cp "$DIR/libsounduniversal.so" "$ROOT/build/$ABI/libsounduniversal.so"
done
