#!/system/bin/sh
BASE=/data/adb/rysound
if [ -f "$BASE/service.pid" ]; then
  PID="$(cat "$BASE/service.pid" 2>/dev/null)"
  case "$PID" in ''|*[!0-9]*) ;; *) kill "$PID" 2>/dev/null || true ;; esac
fi
rm -rf "$BASE"
rm -f /data/misc/audio/rysound_state.bin
