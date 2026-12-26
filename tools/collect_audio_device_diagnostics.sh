#!/system/bin/sh
# Read-only AudioFlinger / SELinux diagnostics for RySound.
# Run as root after installing the module. This script does not modify policy or audio config.
set +e
MODDIR="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
AUDIOSERVER_PID="$(pidof audioserver 2>/dev/null | awk '{print $1}')"
DAEMON_PID="$(cat /data/adb/rysound/service.pid 2>/dev/null)"
case "$DAEMON_PID" in
  ''|*[!0-9]*) DAEMON_PID="" ;;
esac

section() { printf '\n===== %s =====\n' "$1"; }
show_file() {
  FILE="$1"
  if [ -f "$FILE" ]; then
    echo "FOUND: $FILE"
    ls -lZ "$FILE" 2>/dev/null
    grep -inE 'rysound|effect_rysound|9e4d6b20-7c31-4a91-a4d8-5259534e4401' "$FILE" 2>/dev/null
    [ "$?" -eq 0 ] || echo "No RySound registration entry in this file."
  fi
}

section "Platform"
echo "SDK=$(getprop ro.build.version.sdk)"
echo "Release=$(getprop ro.build.version.release)"
echo "ABI=$(getprop ro.product.cpu.abi)"
echo "Hardware=$(getprop ro.hardware)"
echo "SELinux=$(getenforce 2>/dev/null)"
echo "Shell context=$(id -Z 2>/dev/null)"
echo "Audioserver PID=${AUDIOSERVER_PID:-not-found}"
echo "RySound daemon PID=${DAEMON_PID:-not-found}"

section "Process security contexts"
if [ -n "$AUDIOSERVER_PID" ] && [ -r "/proc/$AUDIOSERVER_PID/attr/current" ]; then
  printf "audioserver context: "
  cat "/proc/$AUDIOSERVER_PID/attr/current"
else
  echo "Cannot read audioserver SELinux context."
fi
echo "Current shell PID=$"
cat "/proc/$/attr/current" 2>/dev/null
if [ -n "$DAEMON_PID" ] && [ -r "/proc/$DAEMON_PID/cmdline" ]; then
  DAEMON_CMD="$(tr '\000' ' ' < "/proc/$DAEMON_PID/cmdline" 2>/dev/null)"
  case "$DAEMON_CMD" in
    *rysoundd*)
      printf "RySound daemon context: "
      cat "/proc/$DAEMON_PID/attr/current" 2>/dev/null
      ;;
    *)
      echo "PID file does not identify a live rysoundd process."
      ;;
  esac
else
  echo "Cannot read RySound daemon process (service may not be running)."
fi

section "Packaged adapter libraries"
for LIB in "$MODDIR/lib/effect_rysound_arm64.so" "$MODDIR/lib/effect_rysound_arm.so" \
  "$MODDIR/system/vendor/lib64/soundfx/libeffect_rysound.so" \
  "$MODDIR/system/vendor/lib/soundfx/libeffect_rysound.so"; do
  if [ -f "$LIB" ]; then
    ls -lZ "$LIB" 2>/dev/null
    sha256sum "$LIB" 2>/dev/null
  else
    echo "MISSING: $LIB"
  fi
done

section "Mounted vendor soundfx paths"
for LIB in /vendor/lib64/soundfx/libeffect_rysound.so /vendor/lib/soundfx/libeffect_rysound.so; do
  if [ -f "$LIB" ]; then
    echo "FOUND: $LIB"
    ls -lZ "$LIB" 2>/dev/null
  else
    echo "NOT MOUNTED: $LIB"
  fi
done

section "Audio effects policy files"
for FILE in \
  /odm/etc/audio_effects.xml /vendor/etc/audio_effects.xml \
  /system/etc/audio_effects.xml /product/etc/audio_effects.xml \
  /odm/etc/audio_effects.conf /vendor/etc/audio_effects.conf \
  /system/etc/audio_effects.conf; do
  show_file "$FILE"
done

section "AudioFlinger mapped libraries"
if [ -n "$AUDIOSERVER_PID" ] && [ -r "/proc/$AUDIOSERVER_PID/maps" ]; then
  grep -iE 'effect_rysound|sounduniversal' "/proc/$AUDIOSERVER_PID/maps"
  [ "$?" -eq 0 ] || echo "No RySound library mapping found in audioserver."
else
  echo "Cannot inspect audioserver memory maps."
fi

section "AudioFlinger effect-chain snapshot"
dumpsys media.audio_flinger 2>&1 | grep -i -C 3 -E 'rysound|9e4d6b20|effect_rysound'
[ "$?" -eq 0 ] || echo "No RySound entry found in AudioFlinger dump."

section "Relevant logcat / SELinux AVC records"
logcat -d -b all 2>/dev/null | grep -iE 'rysound|effect_rysound|9e4d6b20|avc: denied' | tail -n 120
[ "$?" -eq 0 ] || echo "No matching log records found."

section "End"
echo "Read-only diagnostic completed. Library presence or XML text alone does not prove an attached, processing playback effect."
