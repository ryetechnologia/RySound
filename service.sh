#!/system/bin/sh
MODDIR="${0%/*}"
BASE=/data/adb/rysound
umask 077

mkdir -p "$BASE" || exit 0
chmod 0700 "$BASE" 2>/dev/null || true

ABI="$(getprop ro.product.cpu.abi)"
case "$ABI" in
  arm64-v8a|arm64) DAEMON="$MODDIR/bin/rysoundd_arm64" ;;
  armeabi-v7a|armeabi|arm) DAEMON="$MODDIR/bin/rysoundd_arm" ;;
  *)
    ABI_LIST="$(getprop ro.product.cpu.abilist)"
    case ",$ABI_LIST," in
      *,arm64-v8a,*) DAEMON="$MODDIR/bin/rysoundd_arm64" ;;
      *,armeabi-v7a,*) DAEMON="$MODDIR/bin/rysoundd_arm" ;;
      *)
        echo "RySound: unsupported or unknown ABI: $ABI" >> "$BASE/service.log"
        exit 0
        ;;
    esac
    ;;
esac

if [ ! -f "$DAEMON" ]; then
  echo "RySound: Rust daemon missing for $ABI" >> "$BASE/service.log"
  exit 0
fi

# Remove only a stale process that can be identified as the RySound daemon.
if [ -f "$BASE/service.pid" ]; then
  OLD_PID="$(cat "$BASE/service.pid" 2>/dev/null)"
  case "$OLD_PID" in
    ''|*[!0-9]*) ;;
    *)
      OLD_CMD="$(tr '\000' ' ' < "/proc/$OLD_PID/cmdline" 2>/dev/null)"
      case "$OLD_CMD" in
        *rysoundd*) kill "$OLD_PID" 2>/dev/null || true ;;
      esac
      ;;
  esac
  rm -f "$BASE/service.pid"
fi

chmod 0755 "$DAEMON" || {
  echo "RySound: cannot mark daemon executable" >> "$BASE/service.log"
  exit 0
}

# Keep the diagnostic log bounded; preserve one previous log only.
if [ -f "$BASE/service.log" ]; then
  LOG_SIZE="$(wc -c < "$BASE/service.log" 2>/dev/null)"
  case "$LOG_SIZE" in
    ''|*[!0-9]*) ;;
    *) [ "$LOG_SIZE" -gt 262144 ] && mv -f "$BASE/service.log" "$BASE/service.log.1" ;;
  esac
fi

nohup "$DAEMON" --root "$MODDIR/webroot" --config "$BASE/config.json" --bind 127.0.0.1:8765 >> "$BASE/service.log" 2>&1 &
NEW_PID=$!
case "$NEW_PID" in
  ''|*[!0-9]*)
    echo "RySound: daemon launch did not return a valid PID" >> "$BASE/service.log"
    exit 0
    ;;
esac
printf '%s\n' "$NEW_PID" > "$BASE/service.pid.tmp" &&
  mv -f "$BASE/service.pid.tmp" "$BASE/service.pid" || {
    kill "$NEW_PID" 2>/dev/null || true
    rm -f "$BASE/service.pid.tmp"
    exit 0
  }

# Detect immediate startup failures without assuming curl/wget is installed.
STARTED=0
COUNT=0
while [ "$COUNT" -lt 5 ]; do
  if [ -r "/proc/$NEW_PID/cmdline" ]; then
    NEW_CMD="$(tr '\000' ' ' < "/proc/$NEW_PID/cmdline" 2>/dev/null)"
    case "$NEW_CMD" in
      *rysoundd*) STARTED=1; break ;;
    esac
  fi
  COUNT=$((COUNT + 1))
  sleep 1
done

if [ "$STARTED" -ne 1 ]; then
  echo "RySound: daemon failed immediate process verification; inspect service.log" >> "$BASE/service.log"
  rm -f "$BASE/service.pid"
fi
