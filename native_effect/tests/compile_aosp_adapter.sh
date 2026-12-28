#!/bin/sh
# Compile and exercise the legacy adapter against real AOSP platform headers.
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
-isystem $TMP_DIR/libhardware/include
-isystem $TMP_DIR/system-media/audio/include
-isystem $TMP_DIR/system-core/libcutils/include
-isystem $TMP_DIR/system-core/libutils/include
-isystem $TMP_DIR/system-core/libsystem/include
-isystem $TMP_DIR/system-core/liblog/include
"
# Compile and run a host harness against the real AOSP headers. It exercises
# descriptor flags, deferred/commit/readback, proprietary validation, and process().
c++ -std=c++17 -Wall -Wextra -Werror -Wno-unused-parameter $INCLUDES \
  "$ROOT/android/legacy_effect.cpp" "$ROOT/src/engine.cpp" \
  "$ROOT/tests/test_effect_command.cpp" -o "$TMP_DIR/test_effect_command"
"$TMP_DIR/test_effect_command"
# Cross-compile the same adapter for both Android ABIs using the NDK sysroot.
for ABI in arm64-v8a armeabi-v7a; do
  OUT="$ROOT/build/$ABI"
  mkdir -p "$OUT"
  if [ "$ABI" = arm64-v8a ]; then
    TARGET=aarch64-linux-android23
    PAGE_FLAGS="-Wl,-z,max-page-size=16384"
  else
    TARGET=armv7a-linux-androideabi23
    PAGE_FLAGS=""
  fi
  # First perform a strict compile-only pass against the downloaded AOSP headers.
  "$TOOLCHAIN/bin/clang++" --target="$TARGET" --sysroot="$TOOLCHAIN/sysroot" \
    -std=c++17 -fPIC -fvisibility=hidden -Wall -Wextra -Werror \
    -Wno-unused-parameter $INCLUDES -c "$ROOT/android/legacy_effect.cpp" \
    -o "$OUT/legacy_effect.o"
  "$TOOLCHAIN/bin/clang++" --target="$TARGET" --sysroot="$TOOLCHAIN/sysroot" \
    -std=c++17 -fPIC -fvisibility=hidden -Wall -Wextra -Werror \
    -Wno-unused-parameter $INCLUDES -c "$ROOT/src/engine.cpp" \
    -o "$OUT/engine.o"
  # Link the actual AudioEffect factory as a loadable Android shared object.
  # Static libc++ avoids adding an undeclared libc++_shared.so dependency.
  "$TOOLCHAIN/bin/clang++" --target="$TARGET" --sysroot="$TOOLCHAIN/sysroot" \
    -shared -static-libstdc++ -Wl,--no-undefined -Wl,-soname,libeffect_rysound.so \
    $PAGE_FLAGS "$OUT/legacy_effect.o" "$OUT/engine.o" \
    -o "$OUT/libeffect_rysound.so"
done
echo "Legacy AudioEffect adapter: AOSP-header compile + Android shared linking PASS (arm64 + armv7)"
