#!/bin/sh
set -eu
ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
OUT="$ROOT/build/host-test"
mkdir -p "$OUT"
c++ -std=c++17 -O2 -Wall -Wextra -Werror -pthread -I"$ROOT/include" "$ROOT/src/engine.cpp" "$ROOT/tests/test_host.cpp" -o "$OUT/test_host"
"$OUT/test_host"
echo 'RySound host DSP tests: PASS'
