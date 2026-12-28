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
  [ -f "$MODPATH/bin/rysound-policy-register_arm64" ] || abort 'ARM64 policy utility missing'
else
  [ -f "$MODPATH/lib/sounduniversal_arm.so" ] || abort 'ARMv7 DSP core missing'
  [ -f "$MODPATH/lib/effect_rysound_arm.so" ] || abort 'ARMv7 AudioEffect adapter missing'
  [ -f "$MODPATH/system/vendor/lib/soundfx/libeffect_rysound.so" ] || abort 'ARMv7 vendor soundfx overlay missing'
  [ -f "$MODPATH/bin/rysoundd_arm" ] || abort 'ARMv7 Rust control service missing'
  [ -f "$MODPATH/bin/rysound-policy-register_arm" ] || abort 'ARMv7 policy utility missing'
fi
if [ ! -f "$MODPATH/webroot/index.html" ]; then abort 'WebUI files missing'; fi

# Generate a device-specific policy overlay with the bundled native Rust utility.
# No Python interpreter or network access is required on the Android device.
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
if [ "$ARCH" = arm64 ]; then
  POLICY_TOOL="$MODPATH/bin/rysound-policy-register_arm64"
  ADAPTER="$MODPATH/system/vendor/lib64/soundfx/libeffect_rysound.so"
else
  POLICY_TOOL="$MODPATH/bin/rysound-policy-register_arm"
  ADAPTER="$MODPATH/system/vendor/lib/soundfx/libeffect_rysound.so"
fi
if [ -n "$POLICY_SOURCE" ] && [ -f "$POLICY_TOOL" ]; then
  mkdir -p /data/adb/rysound/audio_policy
  cp -f "$POLICY_SOURCE" /data/adb/rysound/audio_policy/original_audio_effects.xml 2>/dev/null
  chmod 0755 "$POLICY_TOOL" 2>/dev/null
  if "$POLICY_TOOL" "$POLICY_SOURCE" "$POLICY_TARGET" "$ADAPTER"; then
    echo "$POLICY_SOURCE" > /data/adb/rysound/audio_policy/source_path
    ui_print '- Native Rust audio policy overlay generated'
  else
    rm -f "$POLICY_TARGET"
    ui_print '- Audio policy registration skipped safely; stock policy retained'
  fi
else
  ui_print '- Native policy utility or audio policy unavailable; stock policy retained'
fi
set_perm_recursive "$MODPATH" 0 0 0755 0644
set_perm "$MODPATH/service.sh" 0 0 0755
[ -f "$MODPATH/bin/rysoundd_arm64" ] && set_perm "$MODPATH/bin/rysoundd_arm64" 0 0 0755
[ -f "$MODPATH/bin/rysoundd_arm" ] && set_perm "$MODPATH/bin/rysoundd_arm" 0 0 0755
[ -f "$MODPATH/bin/rysound-policy-register_arm64" ] && set_perm "$MODPATH/bin/rysound-policy-register_arm64" 0 0 0755
[ -f "$MODPATH/bin/rysound-policy-register_arm" ] && set_perm "$MODPATH/bin/rysound-policy-register_arm" 0 0 0755
