"""Offline consistency checks for pinned native vendor source inventory."""
from pathlib import Path
import hashlib
import json
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
PINS = ROOT / "cmake/VerifyBlackVendoredSources.cmake"


class VendorInventoryTests(unittest.TestCase):
    def test_inventory_and_cmake_pins_match_exact_bytes(self):
        manifest = json.loads((ROOT / "third-party-native.cdx.json").read_text())
        self.assertEqual((manifest["bomFormat"], manifest["specVersion"]), ("CycloneDX", "1.5"))
        pins = dict(re.findall(r'black_verify_vendor\("\$\{_black_vendor_root\}/([^"]+)" ([0-9a-f]{64})\)', PINS.read_text()))
        self.assertEqual(len(pins), 6)
        listed = {}
        for component in manifest["components"]:
            for prop in component["properties"]:
                if prop["name"].startswith("black-engine:sha256:"):
                    path = prop["name"].split(":", 2)[2]
                    self.assertNotIn(path, listed)
                    listed[path] = prop["value"]
                    self.assertEqual(hashlib.sha256((ROOT / path).read_bytes()).hexdigest(), prop["value"])
        self.assertEqual(listed, pins)

    def test_component_identities_and_optional_scope(self):
        manifest = json.loads((ROOT / "third-party-native.cdx.json").read_text())
        by_name = {c["name"]: c for c in manifest["components"]}
        self.assertEqual({name: (c["version"], c["scope"]) for name, c in by_name.items()}, {
            "ufbx": ("0.23.1", "required"),
            "libjpeg-turbo": ("3.2.2", "required"),
            "Alembic": ("1.8.13", "optional"),
            "Imath": ("3.1.12", "optional"),
        })
        product_version = re.search(r"project\(BlackEngine VERSION (\d+\.\d+\.\d+)", (ROOT / "CMakeLists.txt").read_text()).group(1)
        self.assertEqual(manifest["metadata"]["component"]["version"], product_version)
        self.assertEqual({d["ref"] for d in manifest["dependencies"]}, {"black-engine-native-source", *by_name})
        self.assertEqual(next(d["dependsOn"] for d in manifest["dependencies"] if d["ref"] == "Alembic"), ["Imath"])

    def test_archive_pins_also_enforced_at_extraction(self):
        pins = dict(re.findall(r'black_verify_vendor\("\$\{_black_vendor_root\}/([^"]+)" ([0-9a-f]{64})\)', PINS.read_text()))
        for path, digest in pins.items():
            if path.endswith(".tar.gz"):
                module = "cmake/BlackJpegImage.cmake" if "jpeg" in path else "engine/alembic_vendor/BlackAlembicDependency.cmake"
                self.assertIn("URL_HASH SHA256=" + digest, (ROOT / module).read_text())


if __name__ == "__main__":
    unittest.main()
