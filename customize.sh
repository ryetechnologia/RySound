#!/system/bin/sh
SKIPUNZIP=0
ui_print '*******************************'
ui_print '       RySound Universal'
ui_print '       Rust WebUI 1.4.3'
ui_print '*******************************'
if [ "$ARCH" != arm64 ] && [ "$ARCH" != arm ]; then abort "Unsupported architecture: $ARCH"; fi
if [ "$ARCH" = arm64 ]; then
  [ -f "$MODPATH/lib/sounduniversal_arm64.so" ] || abort 'ARM64 DSP core missing'
  [ -f "$MODPATH/lib/effect_rysound_arm64.so" ] || abort 'ARM64 AudioEffect adapter missing'
  [ -f "$MODPATH/system/vendor/lib64/soundfx/libeffect_rysound.so" ] || abort 'ARM64 vendor soundfx overlay missing'
  [ -f "$MODPATH/bin/rysoundd_arm64" ] || abort 'ARM64 Rust control service missing'
else
  [ -f "$MODPATH/lib/sounduniversal_arm.so" ] || abort 'ARMv7 DSP core missing'
  [ -f "$MODPATH/lib/effect_rysound_arm.so" ] || abort 'ARMv7 AudioEffect adapter missing'
  [ -f "$MODPATH/system/vendor/lib/soundfx/libeffect_rysound.so" ] || abort 'ARMv7 vendor soundfx overlay missing'
  [ -f "$MODPATH/bin/rysoundd_arm" ] || abort 'ARMv7 Rust control service missing'
fi
if [ ! -f "$MODPATH/webroot/index.html" ]; then abort 'WebUI files missing'; fi

# Generate a device-specific policy overlay without touching the mounted vendor/odm/system source.
# If Python 3 or a supported v2 policy is unavailable, keep the stock policy untouched.
POLICY_SOURCE=""
POLICY_TARGET=""
for CANDIDATE in /odm/etc/audio_effects.xml /vendor/etc/audio_effects.xml /system/etc/audio_effects.xml; do
  if [ -f "$CANDIDATE" ]; then
    POLICY_SOURCE="$CANDIDATE"
    case "$CANDIDATE" in
      /odm/*) POLICY_TARGET="$MODPATH/system/odm/etc/audio_effects.xml" ;;
      /vendor/*) POLICY_TARGET="$MODPATH/system/vendor/etc/audio_effects.xml" ;;
      /system/*) POLICY_TARGET="$MODPATH/system/etc/audio_effects.xml" ;;
    esac
    break
  fi
done
if [ -n "$POLICY_SOURCE" ] && command -v python3 >/dev/null 2>&1; then
  if [ "$ARCH" = arm64 ]; then ADAPTER="$MODPATH/system/vendor/lib64/soundfx/libeffect_rysound.so"
  else ADAPTER="$MODPATH/system/vendor/lib/soundfx/libeffect_rysound.so"; fi
  mkdir -p /data/adb/rysound/audio_policy
  cp -f "$POLICY_SOURCE" /data/adb/rysound/audio_policy/original_audio_effects.xml 2>/dev/null
  if python3 "$MODPATH/scripts/register_audio_effects.py" --input "$POLICY_SOURCE" --output "$POLICY_TARGET" --library-file "$ADAPTER"; then
    echo "$POLICY_SOURCE" > /data/adb/rysound/audio_policy/source_path
    ui_print '- RySound audio policy overlay generated'
  else
    rm -f "$POLICY_TARGET"
    ui_print '- Audio policy registration skipped safely; stock policy retained'
  fi
else
  ui_print '- Audio policy registration unavailable; stock policy retained'
fi
set_perm_recursive "$MODPATH" 0 0 0755 0644
set_perm "$MODPATH/service.sh" 0 0 0755
[ -f "$MODPATH/bin/rysoundd_arm64" ] && set_perm "$MODPATH/bin/rysoundd_arm64" 0 0 0755
[ -f "$MODPATH/bin/rysoundd_arm" ] && set_perm "$MODPATH/bin/rysoundd_arm" 0 0 0755
