#!/usr/bin/env python3
"""Contract tests for the Android daemon service lifecycle script."""
from pathlib import Path

script = Path("service.sh").read_text(encoding="utf-8")
required = {
    "restrictive umask": "umask 077",
    "private runtime directory": 'chmod 0700 "$BASE"',
    "64-bit ABI selection": 'arm64-v8a|arm64)',
    "32-bit ABI selection": 'armeabi-v7a|armeabi|arm)',
    "ABI-list fallback": 'getprop ro.product.cpu.abilist',
    "process identity check before kill": '*rysoundd*) kill "$OLD_PID"',
    "bounded log rotation": '"$LOG_SIZE" -gt 262144',
    "atomic PID publication": 'mv -f "$BASE/service.pid.tmp" "$BASE/service.pid"',
    "startup process verification": '"/proc/$NEW_PID/cmdline"',
    "loopback-only listener": '--bind 127.0.0.1:8765',
}
for label, needle in required.items():
    if needle not in script:
        raise SystemExit(f"missing service lifecycle safeguard: {label}")

if '--bind 0.0.0.0' in script or '--bind [::]' in script:
    raise SystemExit("service must not expose the control endpoint on network interfaces")

print(f"RySound service lifecycle contract: PASS ({len(required)} safeguards)")
