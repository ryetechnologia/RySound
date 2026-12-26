#!/usr/bin/env python3
"""Static contract checks for the AOSP-only legacy AudioEffect adapter."""
from pathlib import Path
import re
import xml.etree.ElementTree as ET

root = Path(__file__).resolve().parents[1]
repo = root.parent
mk = (root / "Android.mk").read_text()
src = (root / "android/legacy_effect.cpp").read_text()
header = (root / "include/rysound/engine.h").read_text()
engine = (root / "src/engine.cpp").read_text()
xml_text = (repo / "config/audio_effects.xml.fragment").read_text()

required_make = [
    "LOCAL_MODULE := effect_rysound", "src/engine.cpp",
    "android/legacy_effect.cpp", "hardware/libhardware/include",
    "system/media/audio/include", "LOCAL_VENDOR_MODULE := true",
    "LOCAL_MODULE_RELATIVE_PATH := soundfx",
]
required_api = [
    "effect_process", "effect_command", "create_effect",
    "release_effect", "get_descriptor", "audio_effect_library_t AELI",
    "audio_channel_count_from_in_mask", "audio_channel_count_from_out_mask",
    "descriptor.type = kTypeUuid", "descriptor.uuid = kUuid", "EFFECT_FLAG_INSERT_ANY",
    "std::atomic<bool> configured", "std::atomic<bool> enabled",
    "std::array<float", "Fixed-capacity storage avoids reallocating", "processing.test_and_set", "config_access.test_and_set", "audio_config_bits", "ProcessGuard",
    "std::memory_order_acquire",
    "rysound_state_process", "rysound_state_set_gain", "rysound_state_set_params", "rysound_state_get_params",
    "case EFFECT_CMD_SET_PARAM", "case EFFECT_CMD_SET_PARAM_DEFERRED",
    "case EFFECT_CMD_SET_PARAM_COMMIT", "case EFFECT_CMD_GET_PARAM",
    "sizeof(effect_param_t)", "padded_param_size", "parameter_id == 1",
    "parameter_id == 2", "request->vsize != sizeof(float)", "rysound_state_get_params", "rysound_state_set_params",
    "pending_gain", "pending_limiter_valid", "command_size > 65536u",
    "rysound_state_set_limiter", "frames != output->frameCount",
    "case EFFECT_CMD_GET_CONFIG", "return -ENODATA;",
    "required_config_fields", "EFFECT_BUFFER_ACCESS_READ", "EFFECT_BUFFER_ACCESS_WRITE",
    "#include <cmath>", "parameter_command_status(command",
    "std::atomic<bool>::is_always_lock_free",
    "std::atomic<uint32_t>::is_always_lock_free",
]
required_header = [
    "rysound_state_t", "rysound_state_init", "rysound_state_process",
    "rysound_state_set_gain", "rysound_state_set_limiter", "rysound_state_set_params", "rysound_state_get_params",
]
for token in required_make:
    if token not in mk:
        raise SystemExit(f"Android.mk missing: {token}")
for token in required_api:
    if token not in src:
        raise SystemExit(f"legacy adapter missing safety/API contract: {token}")
for token in ["__atomic_always_lock_free(sizeof(uint32_t)", "alignof(rysound_state_t) >= alignof(uint32_t)"]:
    if token not in engine:
        raise SystemExit(f"engine missing real-time atomic guarantee: {token}")
for token in required_header:
    if token not in header:
        raise SystemExit(f"engine header missing state API: {token}")

deferred_start = src.index("case EFFECT_CMD_SET_PARAM:\n        case EFFECT_CMD_SET_PARAM_DEFERRED:")
deferred_end = src.index("case EFFECT_CMD_SET_PARAM_COMMIT:", deferred_start)
deferred_block = src[deferred_start:deferred_end]
if "reply_status(reply_size, reply_data" in deferred_block:
    raise SystemExit("SET_PARAM_DEFERRED must not write a status reply; its reply size is zero")
commit_start = src.index("case EFFECT_CMD_SET_PARAM_COMMIT:")
commit_end = src.index("case EFFECT_CMD_GET_PARAM:", commit_start)
commit_block = src[commit_start:commit_end]
for token in ["command_size != 0", "const bool no_reply", "reply_size == nullptr || *reply_size == 0", "rysound_state_set_params", "rysound_state_get_params"]:
    if token not in commit_block:
        raise SystemExit(f"SET_PARAM_COMMIT missing transactional contract: {token}")
get_start = src.index("case EFFECT_CMD_GET_PARAM:")
get_end = src.index("case EFFECT_CMD_FIRST_PROPRIETARY", get_start)
get_block = src[get_start:get_end]
if "reply_status(reply_size, reply_data" in get_block:
    raise SystemExit("GET_PARAM errors must not use the SET_PARAM integer status reply")

if "std::vector<float>" in src or "scratch.swap" in src:
    raise SystemExit("Audio callback scratch storage must not be reallocated by SET_CONFIG")
if "__builtin_popcount" in src:
    raise SystemExit("Raw popcount is invalid for Android input channel masks")
if "std::min(input->frameCount" in src:
    raise SystemExit("Adapter must not silently process only a partial frame span")

module_match = re.search(r"LOCAL_MODULE\s*:=\s*(\S+)", mk)
if not module_match:
    raise SystemExit("Android.mk LOCAL_MODULE is missing")
expected_library = f"lib{module_match.group(1)}.so"
root_xml = ET.fromstring("<root>" + xml_text + "</root>")
libraries = root_xml.findall("./libraries/library")
if not any(item.get("path") == expected_library for item in libraries):
    raise SystemExit(f"XML library filename mismatch: expected {expected_library}")
effect = root_xml.find("./effects/effect")
if effect is None or effect.get("library") != libraries[0].get("name"):
    raise SystemExit("AudioEffect entry does not reference the declared library")
print("Legacy AudioEffect adapter contract: PASS (AOSP compile/device test still required)")
