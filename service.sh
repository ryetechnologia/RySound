#!/system/bin/sh
MODDIR="${0%/*}"
BASE=/data/adb/rysound
mkdir -p "$BASE"

ABI="$(getprop ro.product.cpu.abi)"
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
  case "$OLD_PID" in
    ''|*[!0-9]*) ;;
    *) OLD_CMD="$(tr '\000' ' ' < "/proc/$OLD_PID/cmdline" 2>/dev/null)"
       case "$OLD_CMD" in *rysoundd*) kill "$OLD_PID" 2>/dev/null || true ;; esac ;;
  esac
fi

chmod 0755 "$DAEMON"
nohup "$DAEMON" --root "$MODDIR/webroot" --config "$BASE/config.json" --bind 127.0.0.1:8765 >> "$BASE/service.log" 2>&1 &
echo $! > "$BASE/service.pid"
