#!/system/bin/sh
SKIPUNZIP=0
ui_print '*******************************'
ui_print '       RySound Universal'
ui_print '       Foundation 1.3.1'
ui_print '*******************************'
if [ "$ARCH" != arm64 ] && [ "$ARCH" != arm ]; then abort "Unsupported architecture: $ARCH"; fi
if [ ! -f "$MODPATH/lib/sounduniversal_arm64.so" ] && [ ! -f "$MODPATH/lib/sounduniversal_arm.so" ]; then abort 'Native DSP library missing'; fi
set_perm_recursive "$MODPATH" 0 0 0755 0644
set_perm "$MODPATH/service.sh" 0 0 0755
