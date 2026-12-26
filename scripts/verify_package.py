#!/usr/bin/env python3
"""Validate the RySound root-module ZIP before publishing an artifact."""
import json
import sys
import zipfile

required = {
    "module.prop", "customize.sh", "post-fs-data.sh", "service.sh", "uninstall.sh",
    "config/default.json", "webroot/index.html",
    "bin/rysoundd_arm64", "bin/rysoundd_arm",
    "lib/sounduniversal_arm64.so", "lib/sounduniversal_arm.so",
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
    if "id=rysound_universal" not in prop or "versionCode=1401" not in prop:
        raise SystemExit("module metadata mismatch")
    for script in ("customize.sh", "post-fs-data.sh", "service.sh", "uninstall.sh",
                   "META-INF/com/google/android/update-binary",
                   "META-INF/com/google/android/updater-script"):
        data = zf.read(script)
        if data.startswith(b"\xef\xbb\xbf") or b"\r\n" in data:
            raise SystemExit(f"invalid encoding or CRLF line endings: {script}")
    installer_mode = (zf.getinfo("META-INF/com/google/android/update-binary").external_attr >> 16) & 0o777
    if not installer_mode & 0o111:
        raise SystemExit("recovery update-binary is not executable in the ZIP")
    for binary in ("bin/rysoundd_arm64", "bin/rysoundd_arm",
                   "lib/sounduniversal_arm64.so", "lib/sounduniversal_arm.so"):
        if not zf.read(binary).startswith(b"\x7fELF"):
            raise SystemExit(f"not an ELF binary: {binary}")
    json.loads(zf.read("config/default.json"))
    if b"/api/status" not in zf.read("webroot/index.html"):
        raise SystemExit("WebUI API integration missing")
print(f"RySound module package validation: PASS ({archive})")
