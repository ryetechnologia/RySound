#!/system/bin/sh
# Build the legacy adapter inside the exact initialized AOSP/ROM tree.
set -eu
ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
if [ -z "${ANDROID_BUILD_TOP:-}" ]; then
  echo "ANDROID_BUILD_TOP is not set. Run this after sourcing build/envsetup.sh and selecting a product." >&2
  exit 2
fi
case "$ROOT/" in
  "$ANDROID_BUILD_TOP"/*) ;;
  *) echo "RySound must be located inside ANDROID_BUILD_TOP for mmm to resolve platform headers." >&2; exit 2 ;;
esac
if ! command -v mmm >/dev/null 2>&1; then
  echo "mmm is unavailable. Source build/envsetup.sh and run lunch first." >&2
  exit 2
fi
mmm "$ROOT/native_effect"
