#!/bin/sh
set -eu
ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
OUT="$ROOT/build/tsan-test"
mkdir -p "$OUT"
ulimit -c 0 || true

# ThreadSanitizer checks the exact control-thread/audio-thread stress case in
# test_host.cpp. Do not silently fall back: a sanitizer failure is actionable.
c++ -std=c++17 -O1 -g -Wall -Wextra -Werror -pthread \
  -fsanitize=thread -fno-omit-frame-pointer \
  -I"$ROOT/include" "$ROOT/src/engine.cpp" "$ROOT/tests/test_host.cpp" \
  -o "$OUT/test_host_tsan"
TSAN_OPTIONS="halt_on_error=1:second_deadlock_stack=1" "$OUT/test_host_tsan"
echo 'RySound DSP ThreadSanitizer: PASS'
