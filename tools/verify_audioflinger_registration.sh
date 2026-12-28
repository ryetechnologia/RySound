#!/system/bin/sh
# Read-only AudioFlinger registration verification. Run as root after reboot.
set -u
OUT="/data/adb/rysound/audio_policy/audioflinger_verification.txt"
TMP="/data/local/tmp/rysound-af-verify-$$"
mkdir -p "$(dirname "$OUT")" "$TMP" 2>/dev/null
trap 'rm -rf "$TMP"' EXIT
PID="$(pidof audioserver 2>/dev/null | awk '{print $1}')"
{
  echo "RySound AudioFlinger verification"
  echo "Timestamp: $(date 2>/dev/null)"
  echo "Audioserver PID: ${PID:-not-found}"
  echo
  echo "[1] Active audio policy overlay"
  FOUND_POLICY=0
  for p in /odm/etc/audio_effects.xml /vendor/etc/audio_effects.xml /system/etc/audio_effects.xml; do
    if [ -f "$p" ] && grep -qi '9e4d6b20-7c31-4a91-a4d8-5259534e4401' "$p"; then
      echo "FOUND: $p"
      FOUND_POLICY=1
    fi
  done
  [ "$FOUND_POLICY" -eq 1 ] || echo "NOT FOUND"
  echo
  echo "[2] Adapter mapped inside audioserver"
  MAP_FOUND=0
  if [ -n "$PID" ] && [ -r "/proc/$PID/maps" ] && grep -i 'libeffect_rysound.so' "/proc/$PID/maps" > "$TMP/maps"; then
    cat "$TMP/maps"
    MAP_FOUND=1
  else
    echo "NOT MAPPED"
  fi
  echo
  echo "[3] AudioFlinger effect-chain registration"
  dumpsys media.audio_flinger > "$TMP/flinger" 2>&1
  if grep -in 'rysound' "$TMP/flinger" > "$TMP/flinger_hits"; then
    cat "$TMP/flinger_hits"
    CHAIN_FOUND=1
  else
    echo "NO RySound entry in AudioFlinger dump"
    CHAIN_FOUND=0
  fi
  echo
  echo "[4] Audio policy service registration"
  dumpsys media.audio_policy > "$TMP/policy" 2>&1
  if grep -in 'rysound' "$TMP/policy" > "$TMP/policy_hits"; then
    cat "$TMP/policy_hits"
    SERVICE_FOUND=1
  else
    echo "NO RySound entry in audio policy dump"
    SERVICE_FOUND=0
  fi
  echo
  echo "[5] Recent loader / policy logs"
  logcat -d -t 3000 2>/dev/null | grep -i 'rysound' | tail -n 40 || echo "No matching log entries"
  echo
  echo "=== SUMMARY ==="
  echo "policy_xml_registration=$FOUND_POLICY"
  echo "audioserver_library_mapped=$MAP_FOUND"
  echo "audioflinger_chain_entry=$CHAIN_FOUND"
  echo "audio_policy_service_entry=$SERVICE_FOUND"
  if [ "$MAP_FOUND" -eq 1 ] && [ "$CHAIN_FOUND" -eq 1 ]; then
    echo "RESULT=LOADED_IN_AUDIOFLINGER (live processing still requires playback verification)"
  else
    echo "RESULT=NOT_PROVEN"
  fi
} 2>&1 | tee "$OUT"
echo "Saved: $OUT"
