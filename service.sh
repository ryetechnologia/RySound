#!/system/bin/sh
MODDIR="${0%/*}"
# Safe foundation only: stage the library; do not alter vendor/audio policy.
BASE=/data/adb/rysound
mkdir -p "$BASE/lib"
ABI="$(getprop ro.product.cpu.abi)"
if [ "$ABI" = arm64-v8a ] && [ -f "$MODDIR/lib/sounduniversal_arm64.so" ]; then
  cp "$MODDIR/lib/sounduniversal_arm64.so" "$BASE/lib/libsounduniversal.so"
elif [ -f "$MODDIR/lib/sounduniversal_arm.so" ]; then
  cp "$MODDIR/lib/sounduniversal_arm.so" "$BASE/lib/libsounduniversal.so"
fi
chmod 0755 "$BASE" "$BASE/lib" 2>/dev/null || true
chmod 0644 "$BASE/lib/libsounduniversal.so" 2>/dev/null || true
