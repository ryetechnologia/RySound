#!/usr/bin/env python3
"""Validate the produced RySound module archive before publishing CI artifacts."""
import sys
import zipfile

required = {
    "module.prop",
    "customize.sh",
    "service.sh",
    "uninstall.sh",
    "config/default.json",
    "lib/sounduniversal_arm64.so",
    "lib/sounduniversal_arm.so",
    "META-INF/com/google/android/update-binary",
    "META-INF/com/google/android/updater-script",
}
if len(sys.argv) != 2:
    raise SystemExit("usage: verify_package.py MODULE.zip")
archive = sys.argv[1]
with zipfile.ZipFile(archive) as zf:
    names = set(zf.namelist())
    missing = sorted(required - names)
    if missing:
        raise SystemExit("missing package entries: " + ", ".join(missing))
    if any(name.startswith("/") or ".." in name.split("/") for name in names):
        raise SystemExit("unsafe archive path detected")
    prop = zf.read("module.prop").decode("utf-8")
    if "id=rysound_universal" not in prop:
        raise SystemExit("module id mismatch")
    for script in ("customize.sh", "service.sh", "uninstall.sh",
                   "META-INF/com/google/android/update-binary",
                   "META-INF/com/google/android/updater-script"):
        data = zf.read(script)
        if data.startswith(b"\xef\xbb\xbf") or b"\r\n" in data:
            raise SystemExit(f"invalid encoding or CRLF line endings: {script}")
print(f"Package structure OK: {archive}")
