#!/usr/bin/env python3
"""Negative tests for scripts/verify_package.py."""
import json
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
VERIFIER = ROOT / "scripts" / "verify_package.py"
REQUIRED = {
    "module.prop", "customize.sh", "service.sh", "uninstall.sh",
    "config/default.json", "webroot/index.html",
    "bin/rysoundd_arm64", "bin/rysoundd_arm",
    "bin/rysound-policy-register_arm64", "bin/rysound-policy-register_arm",
    "lib/sounduniversal_arm64.so", "lib/sounduniversal_arm.so",
    "lib/effect_rysound_arm64.so", "lib/effect_rysound_arm.so",
    "tools/collect_audio_device_diagnostics.sh", "tools/verify_audioflinger_registration.sh",
    "system/vendor/lib64/soundfx/libeffect_rysound.so",
    "system/vendor/lib/soundfx/libeffect_rysound.so",
}
VALID_CONFIG = {
    "schema": 1,
    "active_profile": "neutral",
    "profiles": {
        "neutral": {"gain_db": 0.0, "limiter_ceiling": 0.98},
        "punch": {"gain_db": 2.0, "limiter_ceiling": 0.92},
    },
}


def make_archive(path, mutate=None):
    entries = {
        "module.prop": b"id=rysound_universal\nversionCode=1403\n",
        "customize.sh": b"#!/system/bin/sh\n",
        "service.sh": b"#!/system/bin/sh\n",
        "uninstall.sh": b"#!/system/bin/sh\n",
        "config/default.json": json.dumps(VALID_CONFIG).encode(),
        "webroot/index.html": b"<html>/api/status</html>",
        "bin/rysoundd_arm64": b"\x7fELFarm64",
        "bin/rysoundd_arm": b"\x7fELFarm",
        "bin/rysound-policy-register_arm64": b"\x7fELFarm64",
        "bin/rysound-policy-register_arm": b"\x7fELFarm",
        "lib/sounduniversal_arm64.so": b"\x7fELFarm64",
        "lib/sounduniversal_arm.so": b"\x7fELFarm",
        "lib/effect_rysound_arm64.so": b"\x7fELFarm64",
        "lib/effect_rysound_arm.so": b"\x7fELFarm",
        "tools/collect_audio_device_diagnostics.sh": b"#!/system/bin/sh\n",
        "tools/verify_audioflinger_registration.sh": b"#!/system/bin/sh\n",
        "scripts/register_audio_effects.py": b"def merge(source, library):\n audio_effects_conf",
        "system/vendor/lib64/soundfx/libeffect_rysound.so": b"\x7fELFarm64",
        "system/vendor/lib/soundfx/libeffect_rysound.so": b"\x7fELFarm",
    }
    extra = []
    if mutate:
        mutate(entries, extra)
    with zipfile.ZipFile(path, "w") as archive:
        for name, data in entries.items():
            archive.writestr(name, data)
        for name, data in extra:
            archive.writestr(name, data)


def run_case(name, mutate=None, should_pass=False):
    with tempfile.TemporaryDirectory() as temp:
        archive = Path(temp) / "fixture.zip"
        make_archive(archive, mutate)
        result = subprocess.run(
            [sys.executable, str(VERIFIER), str(archive)],
            capture_output=True, text=True,
        )
        passed = result.returncode == 0
        if passed != should_pass:
            print(f"FAIL: {name}: expected {'PASS' if should_pass else 'REJECT'}, "
                  f"got {'PASS' if passed else 'REJECT'}")
            print(result.stdout, result.stderr)
            return False
    print(f"PASS: {name}")
    return True


def set_config(entries, update):
    config = json.loads(entries["config/default.json"])
    update(config)
    entries["config/default.json"] = json.dumps(config, allow_nan=True).encode()


def main():
    cases = [
        ("valid package", None, True),
        ("unknown active profile", lambda e, x: set_config(e, lambda c: c.update(active_profile="missing")), False),
        ("NaN gain", lambda e, x: set_config(e, lambda c: c["profiles"]["neutral"].update(gain_db=float("nan"))), False),
        ("gain above limit", lambda e, x: set_config(e, lambda c: c["profiles"]["neutral"].update(gain_db=12.5)), False),
        ("boolean limiter", lambda e, x: set_config(e, lambda c: c["profiles"]["neutral"].update(limiter_ceiling=True)), False),
        ("limiter below limit", lambda e, x: set_config(e, lambda c: c["profiles"]["neutral"].update(limiter_ceiling=0.01)), False),
        ("missing required file", lambda e, x: e.pop("service.sh"), False),
        ("unsafe archive path", lambda e, x: x.append(("../escape", b"x")), False),
        ("duplicate ZIP entry", lambda e, x: x.append(("module.prop", b"id=duplicate")), False),
        ("unexpected APK", lambda e, x: x.append(("payload.apk", b"not allowed")), False),
        ("invalid ELF signature", lambda e, x: e.update({"bin/rysoundd_arm64": b"not-elf"}), False),
        ("WebUI API missing", lambda e, x: e.update({"webroot/index.html": b"<html></html>"}), False),
        ("script BOM rejected", lambda e, x: e.update({"service.sh": b"\xef\xbb\xbf#!/system/bin/sh\n"}), False),
    ]
    failures = [name for name, mutate, expected in cases
                if not run_case(name, mutate, expected)]
    if failures:
        raise SystemExit(f"{len(failures)} package verifier test(s) failed")
    print(f"Package verifier negative tests: PASS ({len(cases)} cases)")


if __name__ == "__main__":
    main()
