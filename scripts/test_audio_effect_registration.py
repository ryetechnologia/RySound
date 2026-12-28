#!/usr/bin/env python3
"""Compatibility and safety tests for the audio policy registration generator."""
import importlib.util
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location("register_audio_effects", ROOT / "scripts/register_audio_effects.py")
MOD = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MOD)

BASE = b'''<?xml version="1.0"?>
<audio_effects_conf version="2.0" xmlns="http://schemas.android.com/audio/audio_effects_conf/v2_0">
 <libraries><library name="bundle" path="libbundle.so"/></libraries>
 <effects><effect name="stock" library="bundle" uuid="11111111-1111-1111-1111-111111111111"/></effects>
 <postprocess><stream type="music"/></postprocess>
</audio_effects_conf>'''
ALT_NS = BASE.replace(b"http://schemas.android.com/audio/audio_effects_conf/v2_0",
                      b"http://schemas.android.com/audio/audio_effects_conf/v2_0")
UUID = MOD.UUID.encode()


class RegistrationTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.lib = Path(self.tmp.name) / "libeffect_rysound.so"
        self.lib.write_bytes(b"test library")

    def tearDown(self):
        self.tmp.cleanup()

    def test_qualcomm_style_v2_policy_preserves_stock_nodes(self):
        out = MOD.merge(BASE, self.lib)
        root = MOD.ET.fromstring(out)
        self.assertEqual(len([n for n in root.iter() if MOD.local(n.tag) == "library"]), 2)
        self.assertTrue(any(n.get("name") == "stock" for n in root.iter() if MOD.local(n.tag) == "effect"))
        self.assertTrue(any(n.get("type") == "music" for n in root.iter() if MOD.local(n.tag) == "stream"))

    def test_prefixed_namespace_is_preserved(self):
        source = BASE.replace(b'xmlns="http://schemas.android.com/audio/audio_effects_conf/v2_0"',
                              b'xmlns:ae="http://schemas.android.com/audio/audio_effects_conf/v2_0"')
        source = source.replace(b"<audio_effects_conf", b"<ae:audio_effects_conf")
        source = source.replace(b"</audio_effects_conf>", b"</ae:audio_effects_conf>")
        for tag in (b"libraries", b"library", b"effects", b"effect", b"postprocess", b"stream"):
            source = source.replace(b"<" + tag, b"<ae:" + tag).replace(b"</" + tag, b"</ae:" + tag)
        out = MOD.merge(source, self.lib)
        self.assertIn(b"audio_effects_conf/v2_0", out)

    def test_idempotent_registration(self):
        once = MOD.merge(BASE, self.lib)
        twice = MOD.merge(once, self.lib)
        root = MOD.ET.fromstring(twice)
        self.assertEqual(sum(1 for n in root.iter() if MOD.local(n.tag) == "library" and n.get("name") == "rysound"), 1)
        self.assertEqual(sum(1 for n in root.iter() if MOD.local(n.tag) == "effect" and n.get("uuid") == MOD.UUID), 1)

    def test_duplicate_uuid_conflict_rejected(self):
        bad = BASE.replace(b"11111111-1111-1111-1111-111111111111", UUID)
        with self.assertRaisesRegex(ValueError, "conflicting or duplicate RySound effect name/UUID"):
            MOD.merge(bad, self.lib)

    def test_conflicting_library_name_rejected(self):
        bad = BASE.replace(b'name="bundle" path="libbundle.so"',
                           b'name="rysound" path="different.so"')
        with self.assertRaisesRegex(ValueError, "conflicting RySound library"):
            MOD.merge(bad, self.lib)

    def test_missing_adapter_library_rejected(self):
        with self.assertRaisesRegex(ValueError, "adapter library unavailable"):
            MOD.merge(BASE, Path(self.tmp.name) / "missing.so")

    def test_invalid_xml_rejected(self):
        with self.assertRaisesRegex(ValueError, "invalid audio policy XML"):
            MOD.merge(b"<audio_effects_conf>", self.lib)

    def test_unknown_root_or_namespace_rejected(self):
        with self.assertRaisesRegex(ValueError, "unsupported XML root"):
            MOD.merge(b"<not_audio version='2.0'/>", self.lib)
        bad = BASE.replace(b"schemas.android.com/audio/audio_effects_conf/v2_0",
                           b"example.invalid/audio/v2_0")
        with self.assertRaisesRegex(ValueError, "unsupported audio policy schema"):
            MOD.merge(bad, self.lib)

    def test_namespace_version_mismatch_rejected(self):
        bad = BASE.replace(b'version="2.0"', b'version="1.0"')
        with self.assertRaisesRegex(ValueError, "version/namespace mismatch"):
            MOD.merge(bad, self.lib)


if __name__ == "__main__":
    unittest.main(verbosity=2)
