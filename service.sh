#!/system/bin/sh
MODDIR="${0%/*}"
BASE=/data/adb/rysound
mkdir -p "$BASE/lib" "$BASE"
ABI="$(getprop ro.product.cpu.abi)"

if [ "$ABI" = "arm64-v8a" ] && [ -f "$MODDIR/lib/sounduniversal_arm64.so" ]; then
  cp "$MODDIR/lib/sounduniversal_arm64.so" "$BASE/lib/libsounduniversal.so"
elif [ -f "$MODDIR/lib/sounduniversal_arm.so" ]; then
  cp "$MODDIR/lib/sounduniversal_arm.so" "$BASE/lib/libsounduniversal.so"
else
  echo "RySound: no compatible DSP library for $ABI" >> "$BASE/service.log"
  exit 0
fi

if [ "$ABI" = "arm64-v8a" ]; then
  DAEMON="$MODDIR/bin/rysoundd_arm64"
else
  DAEMON="$MODDIR/bin/rysoundd_arm"
fi

if [ ! -x "$DAEMON" ]; then
  echo "RySound: Rust daemon missing for $ABI" >> "$BASE/service.log"
  exit 0
fi

if [ -f "$BASE/service.pid" ]; then
  OLD_PID="$(cat "$BASE/service.pid" 2>/dev/null)"
  case "$OLD_PID" in ''|*[!0-9]*) ;; *) kill "$OLD_PID" 2>/dev/null || true ;; esac
fi

chmod 0755 "$DAEMON"
chmod 0644 "$BASE/lib/libsounduniversal.so"
nohup "$DAEMON" --root "$MODDIR/webroot" --config "$BASE/config.json" --library "$BASE/lib/libsounduniversal.so" --bind 127.0.0.1:8765 >> "$BASE/service.log" 2>&1 &
echo $! > "$BASE/service.pid"
