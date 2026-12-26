#!/system/bin/sh
SKIPUNZIP=0
ui_print '*******************************'
ui_print '       RySound Universal'
ui_print '       Rust WebUI 1.4.2'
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
set_perm_recursive "$MODPATH" 0 0 0755 0644
set_perm "$MODPATH/service.sh" 0 0 0755
[ -f "$MODPATH/bin/rysoundd_arm64" ] && set_perm "$MODPATH/bin/rysoundd_arm64" 0 0 0755
[ -f "$MODPATH/bin/rysoundd_arm" ] && set_perm "$MODPATH/bin/rysoundd_arm" 0 0 0755
