#!/bin/sh
# Compile the legacy adapter against real AOSP platform headers with the NDK.
set -eu
ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
: "${ANDROID_NDK_HOME:?ANDROID_NDK_HOME must point to an installed Android NDK}"
HOST_TAG=linux-x86_64
TOOLCHAIN="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/$HOST_TAG"
if [ ! -x "$TOOLCHAIN/bin/clang++" ]; then
  echo "Android NDK clang++ not found at $TOOLCHAIN/bin/clang++" >&2
  exit 2
fi
TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT INT TERM
git clone --depth 1 https://android.googlesource.com/platform/hardware/libhardware "$TMP_DIR/libhardware"
git clone --depth 1 https://android.googlesource.com/platform/system/media "$TMP_DIR/system-media"
git clone --depth 1 https://android.googlesource.com/platform/system/core "$TMP_DIR/system-core"
INCLUDES="
-I$ROOT/include
-I$TMP_DIR/libhardware/include
-I$TMP_DIR/system-media/audio/include
-I$TMP_DIR/system-core/libcutils/include
-I$TMP_DIR/system-core/libutils/include
-I$TMP_DIR/system-core/libsystem/include
"
"$TOOLCHAIN/bin/clang++" --target=aarch64-linux-android23 --sysroot="$TOOLCHAIN/sysroot" -std=c++17 -fsyntax-only -Wall -Wextra -Werror -Wno-unused-parameter $INCLUDES "$ROOT/android/legacy_effect.cpp" "$ROOT/src/engine.cpp"
"$TOOLCHAIN/bin/clang++" --target=armv7a-linux-androideabi23 --sysroot="$TOOLCHAIN/sysroot" -std=c++17 -fsyntax-only -Wall -Wextra -Werror -Wno-unused-parameter $INCLUDES "$ROOT/android/legacy_effect.cpp" "$ROOT/src/engine.cpp"
echo "Legacy AudioEffect adapter: AOSP-header syntax compile PASS (arm64 + armv7)"
