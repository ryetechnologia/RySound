#!/usr/bin/env python3
"""Safely merge RySound's legacy effect registration into an existing v2 audio policy.

The source is never modified. Output is written atomically only after complete validation.
"""
import argparse
import os
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

UUID = "9e4d6b20-7c31-4a91-a4d8-5259534e4401"
LIB_NAME = "rysound"
LIB_PATH = "libeffect_rysound.so"
EFFECT_NAME = "RySound"
KNOWN_NS_PREFIX = "http://schemas.android.com/audio/audio_effects_conf/"


def local(tag):
    return tag.rsplit("}", 1)[-1] if isinstance(tag, str) else ""


def namespace(tag):
    return tag[1:].split("}", 1)[0] if isinstance(tag, str) and tag.startswith("{") else ""


def qname(ns, name):
    return f"{{{ns}}}{name}" if ns else name


def merge(source: bytes, library_file: Path) -> bytes:
    if not library_file.is_file():
        raise ValueError(f"adapter library unavailable: {library_file}")
    parser = ET.XMLParser(target=ET.TreeBuilder(insert_comments=True))
    try:
        root = ET.fromstring(source, parser=parser)
    except ET.ParseError as exc:
        raise ValueError(f"invalid audio policy XML: {exc}") from exc

    if local(root.tag) != "audio_effects_conf":
        raise ValueError("unsupported XML root; expected audio_effects_conf")
    version = root.attrib.get("version", "")
    ns = namespace(root.tag)
    if not version or not ns.startswith(KNOWN_NS_PREFIX):
        raise ValueError("unsupported audio policy schema or namespace")
    ns_version = ns.rsplit("/", 1)[-1]
    # Android audio policy namespaces encode dots as underscores (v2_0 for 2.0).
    normalized_ns_version = ns_version[1:].replace("_", ".") if ns_version.startswith("v") else ns_version
    if normalized_ns_version != version:
        raise ValueError(f"schema version/namespace mismatch: version={version}, namespace={ns_version}")

    libraries = [node for node in root if local(node.tag) == "libraries"]
    effects = [node for node in root if local(node.tag) == "effects"]
    if len(libraries) != 1 or len(effects) != 1:
        raise ValueError("audio policy must contain exactly one libraries and one effects section")
    libs, effs = libraries[0], effects[0]

    lib_nodes = [node for node in libs if local(node.tag) == "library"]
    matching_lib = [n for n in lib_nodes if n.get("name") == LIB_NAME]
    if matching_lib:
        if len(matching_lib) != 1 or matching_lib[0].get("path") != LIB_PATH:
            raise ValueError("conflicting RySound library name already exists")
    else:
        if any(n.get("path") == LIB_PATH for n in lib_nodes):
            raise ValueError("RySound library path is already assigned to another library name")
        ET.SubElement(libs, qname(ns, "library"), {"name": LIB_NAME, "path": LIB_PATH})

    effect_nodes = [node for node in effs if local(node.tag) in ("effect", "effectProxy")]
    same_uuid = [n for n in effect_nodes if (n.get("uuid") or "").lower() == UUID]
    same_name = [n for n in effect_nodes if n.get("name") == EFFECT_NAME]
    if same_uuid or same_name:
        if (len(same_uuid) != 1 or len(same_name) != 1 or same_uuid[0] is not same_name[0]
                or local(same_uuid[0].tag) != "effect"
                or same_uuid[0].get("library") != LIB_NAME
                or (same_uuid[0].get("uuid") or "").lower() != UUID):
            raise ValueError("conflicting or duplicate RySound effect name/UUID")
    else:
        if any((n.get("uuid") or "").lower() == UUID for n in effect_nodes):
            raise ValueError("RySound UUID collision")
        ET.SubElement(effs, qname(ns, "effect"), {
            "name": EFFECT_NAME, "library": LIB_NAME, "uuid": UUID
        })

    ET.register_namespace("", ns) if ns else None
    return ET.tostring(root, encoding="utf-8", xml_declaration=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--input", required=True)
    ap.add_argument("--output", required=True)
    ap.add_argument("--library-file", required=True)
    args = ap.parse_args()
    src = Path(args.input)
    dst = Path(args.output)
    if not src.is_file():
        raise SystemExit(f"source audio policy missing: {src}")
    try:
        result = merge(src.read_bytes(), Path(args.library_file))
    except (OSError, ValueError) as exc:
        raise SystemExit(f"registration skipped safely: {exc}")
    dst.parent.mkdir(parents=True, exist_ok=True)
    fd, temp_name = tempfile.mkstemp(prefix=".rysound-audio-policy-", dir=str(dst.parent))
    try:
        with os.fdopen(fd, "wb") as handle:
            handle.write(result)
            handle.flush()
            os.fsync(handle.fileno())
        os.replace(temp_name, dst)
    finally:
        try:
            os.unlink(temp_name)
        except FileNotFoundError:
            pass
    print(f"RySound audio policy generated: {dst}")


if __name__ == "__main__":
    main()
