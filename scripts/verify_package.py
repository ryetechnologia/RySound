#!/usr/bin/env python3
"""Validate the RySound root-module ZIP before publishing an artifact."""
import json
import math
import sys
import zipfile

required = {
    "module.prop", "customize.sh", "service.sh", "uninstall.sh",
    "config/default.json", "webroot/index.html",
    "bin/rysoundd_arm64", "bin/rysoundd_arm",
    "bin/rysound-policy-register_arm64", "bin/rysound-policy-register_arm",
    "lib/sounduniversal_arm64.so", "lib/sounduniversal_arm.so",
    "lib/effect_rysound_arm64.so", "lib/effect_rysound_arm.so",
    "tools/collect_audio_device_diagnostics.sh", "scripts/register_audio_effects.py",
    "system/vendor/lib64/soundfx/libeffect_rysound.so",
    "system/vendor/lib/soundfx/libeffect_rysound.so",
}


def validate_config(raw):
    config = json.loads(raw)
    if not isinstance(config, dict) or config.get("schema") != 1:
        raise SystemExit("unsupported or invalid config schema")
    profiles = config.get("profiles")
    active = config.get("active_profile")
    if not isinstance(profiles, dict) or not profiles:
        raise SystemExit("config must contain at least one profile")
    if not isinstance(active, str) or active not in profiles:
        raise SystemExit("active_profile must reference an existing profile")
    for name, profile in profiles.items():
        if not isinstance(name, str) or not name or len(name) > 32:
            raise SystemExit("profile names must contain 1..32 characters")
        if not isinstance(profile, dict):
            raise SystemExit(f"profile {name!r} must be an object")
        gain = profile.get("gain_db")
        ceiling = profile.get("limiter_ceiling")
        if isinstance(gain, bool) or not isinstance(gain, (int, float)) or not math.isfinite(gain):
            raise SystemExit(f"profile {name!r} has an invalid gain_db")
        if not -24 <= gain <= 12:
            raise SystemExit(f"profile {name!r} gain_db is outside -24..12 dB")
        if isinstance(ceiling, bool) or not isinstance(ceiling, (int, float)) or not math.isfinite(ceiling):
            raise SystemExit(f"profile {name!r} has an invalid limiter_ceiling")
        if not 0.05 <= ceiling <= 1:
            raise SystemExit(f"profile {name!r} limiter_ceiling is outside 0.05..1.0")


if len(sys.argv) != 2:
    raise SystemExit("usage: verify_package.py MODULE.zip")
archive = sys.argv[1]
with zipfile.ZipFile(archive) as zf:
    entries = zf.infolist()
    names = [entry.filename for entry in entries]
    if len(names) != len(set(names)):
        raise SystemExit("duplicate package entries detected")
    missing = sorted(required - set(names))
    if missing:
        raise SystemExit("missing package entries: " + ", ".join(missing))
    if any(name.startswith("/") or "\\" in name or ".." in name.split("/") for name in names):
        raise SystemExit("unsafe archive path detected")
    forbidden = [name for name in names if name.startswith("META-INF/") or name.endswith(".apk") or name == "post-fs-data.sh"]
    if forbidden:
        raise SystemExit("unexpected recovery/APK/early-boot payload: " + ", ".join(sorted(forbidden)))
    prop = zf.read("module.prop").decode("utf-8")
    prop_lines = {line.strip() for line in prop.splitlines()}
    if "id=rysound_universal" not in prop_lines or "versionCode=1403" not in prop_lines:
        raise SystemExit("module metadata mismatch")
    for script in ("customize.sh", "service.sh", "uninstall.sh", "tools/collect_audio_device_diagnostics.sh"):
        data = zf.read(script)
        if data.startswith(b"\xef\xbb\xbf") or b"\r\n" in data:
            raise SystemExit(f"invalid encoding or CRLF line endings: {script}")
    for binary in ("bin/rysoundd_arm64", "bin/rysoundd_arm",
                   "bin/rysound-policy-register_arm64", "bin/rysound-policy-register_arm",
                   "lib/sounduniversal_arm64.so", "lib/sounduniversal_arm.so",
                   "lib/effect_rysound_arm64.so", "lib/effect_rysound_arm.so",
                   "system/vendor/lib64/soundfx/libeffect_rysound.so",
                   "system/vendor/lib/soundfx/libeffect_rysound.so"):
        if not zf.read(binary).startswith(b"\x7fELF"):
            raise SystemExit(f"not an ELF binary: {binary}")
    validate_config(zf.read("config/default.json"))
    generator = zf.read("scripts/register_audio_effects.py")
    if b"def merge(" not in generator or b"audio_effects_conf" not in generator:
        raise SystemExit("audio policy registration generator missing or invalid")
    if b"/api/status" not in zf.read("webroot/index.html"):
        raise SystemExit("WebUI API integration missing")
print(f"RySound module package validation: PASS ({archive})")
