#!/system/bin/sh
BASE=/data/adb/rysound
if [ -f "$BASE/service.pid" ]; then
  PID="$(cat "$BASE/service.pid" 2>/dev/null)"
  case "$PID" in
    ''|*[!0-9]*) ;;
    *) CMD="$(tr '\000' ' ' < "/proc/$PID/cmdline" 2>/dev/null)"
       case "$CMD" in *rysoundd*) kill "$PID" 2>/dev/null || true ;; esac ;;
  esac
fi
rm -rf "$BASE"
