#!/usr/bin/env python3
"""Structural checks for the AOSP-only legacy AudioEffect adapter."""
from pathlib import Path
import re
import xml.etree.ElementTree as ET

root = Path(__file__).resolve().parents[1]
repo = root.parent
mk = (root / "Android.mk").read_text()
src = (root / "android/legacy_effect.cpp").read_text()
xml_text = (repo / "config/audio_effects.xml.fragment").read_text()
required_make = [
    "LOCAL_MODULE := effect_rysound", "src/engine.cpp", "android/legacy_effect.cpp",
    "hardware/libhardware/include", "system/media/audio/include",
    "LOCAL_VENDOR_MODULE := true", "LOCAL_MODULE_RELATIVE_PATH := soundfx",
]
required_api = [
    "effect_process", "effect_command", "create_effect", "if (!m->enabled)",
    "release_effect", "get_descriptor", "audio_effect_library_t AELI",
    "AUDIO_FORMAT_PCM_FLOAT", "AUDIO_FORMAT_PCM_16_BIT",
    "kSharedStatePath", "sync_shared_state", "MAP_SHARED",
]
for token in required_make:
    if token not in mk:
        raise SystemExit(f"Android.mk missing: {token}")
for token in required_api:
    if token not in src:
        raise SystemExit(f"legacy adapter missing API: {token}")

module_match = re.search(r"LOCAL_MODULE\s*:=\s*(\S+)", mk)
if not module_match:
    raise SystemExit("Android.mk LOCAL_MODULE is missing")
expected_library = f"lib{module_match.group(1)}.so"
try:
    root_xml = ET.fromstring("<root>" + xml_text + "</root>")
except ET.ParseError as exc:
    raise SystemExit(f"AudioEffect XML fragment is invalid: {exc}")
libraries = root_xml.findall("./libraries/library")
if not any(item.get("path") == expected_library for item in libraries):
    raise SystemExit(
        f"XML library filename mismatch: expected {expected_library}"
    )
effect = root_xml.find("./effects/effect")
if effect is None or effect.get("library") != libraries[0].get("name"):
    raise SystemExit("AudioEffect entry does not reference the declared library")
print(
    "Legacy AudioEffect adapter structure and XML/library naming: PASS "
    "(AOSP compile/device test still required)"
)
