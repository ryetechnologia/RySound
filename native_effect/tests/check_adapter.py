#!/usr/bin/env python3
"""Structural checks for the AOSP-only legacy AudioEffect adapter."""
from pathlib import Path

root = Path(__file__).resolve().parents[1]
mk = (root / "Android.mk").read_text()
src = (root / "android/legacy_effect.cpp").read_text()
required_make = [
    "libeffect_rysound", "src/engine.cpp", "android/legacy_effect.cpp",
    "hardware/libhardware/include", "system/media/audio/include",
    "LOCAL_VENDOR_MODULE := true", "LOCAL_MODULE_RELATIVE_PATH := soundfx",
]
required_api = [
    "effect_process", "effect_command", "create_effect",
    "release_effect", "get_descriptor", "audio_effect_library_t AELI",
    "AUDIO_FORMAT_PCM_FLOAT", "AUDIO_FORMAT_PCM_16_BIT",
]
for token in required_make:
    if token not in mk:
        raise SystemExit(f"Android.mk missing: {token}")
for token in required_api:
    if token not in src:
        raise SystemExit(f"legacy adapter missing API: {token}")
print("Legacy AudioEffect adapter structure: PASS (AOSP compile/device test still required)")
