#!/system/bin/sh
# Prepare the shared-state inode before audio services may load the effect.
STATE_DIR=/data/misc/audio
STATE_FILE="$STATE_DIR/rysound_state.bin"
mkdir -p "$STATE_DIR" 2>/dev/null || exit 0
if [ ! -f "$STATE_FILE" ]; then
  dd if=/dev/zero of="$STATE_FILE" bs=20 count=1 2>/dev/null || exit 0
fi
chmod 0644 "$STATE_FILE" 2>/dev/null || true
if command -v restorecon >/dev/null 2>&1; then
  restorecon "$STATE_DIR" "$STATE_FILE" 2>/dev/null || true
fi
exit 0
