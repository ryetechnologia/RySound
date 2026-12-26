#!/system/bin/sh
SKIPUNZIP=0
ui_print '*******************************'
ui_print '       RySound Universal'
ui_print '       Rust WebUI 1.4.1'
ui_print '*******************************'
if [ "$ARCH" != arm64 ] && [ "$ARCH" != arm ]; then abort "Unsupported architecture: $ARCH"; fi
if [ ! -f "$MODPATH/lib/sounduniversal_arm64.so" ] && [ ! -f "$MODPATH/lib/sounduniversal_arm.so" ]; then abort 'DSP library missing'; fi
if [ ! -f "$MODPATH/bin/rysoundd_arm64" ] && [ ! -f "$MODPATH/bin/rysoundd_arm" ]; then abort 'Rust control service missing'; fi
if [ ! -f "$MODPATH/webroot/index.html" ]; then abort 'WebUI files missing'; fi
set_perm_recursive "$MODPATH" 0 0 0755 0644
[ -f "$MODPATH/post-fs-data.sh" ] && set_perm "$MODPATH/post-fs-data.sh" 0 0 0755
set_perm "$MODPATH/service.sh" 0 0 0755
[ -f "$MODPATH/bin/rysoundd_arm64" ] && set_perm "$MODPATH/bin/rysoundd_arm64" 0 0 0755
[ -f "$MODPATH/bin/rysoundd_arm" ] && set_perm "$MODPATH/bin/rysoundd_arm" 0 0 0755
