import hashlib
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from verify_alpine_release import verify, NAME, PREFIX, SOURCE, BASE_MEMBERS, CANDIDATE_SOURCE_FILES


class ReleaseVerificationTests(unittest.TestCase):
    def test_exact_hash_and_claim(self):
        with tempfile.TemporaryDirectory() as temp:
            bundle = Path(temp) / NAME
            checksums = Path(temp) / "SHA256SUMS.txt"
            sha = "a" * 40
            with zipfile.ZipFile(bundle, "w") as archive:
                for name in ("Black-Engine-Alpine-Pass.exe", "START-HERE.txt", "LICENSE"):
                    archive.writestr(PREFIX + name, "fixture")
                archive.writestr(PREFIX + "BUILD-INFO.txt", "Source: " + SOURCE + sha)
            digest = hashlib.sha256(bundle.read_bytes()).hexdigest()
            checksums.write_text(f"{digest}  {NAME}", encoding="ascii")
            self.assertEqual(verify(bundle, checksums, sha), (digest, sha))
            with self.assertRaises(ValueError):
                verify(bundle, checksums, "b" * 40)
            with bundle.open("ab") as stream:
                stream.write(b"changed")
            with self.assertRaisesRegex(ValueError, "SHA-256 mismatch"):
                verify(bundle, checksums, sha)

    def test_candidate_exact_inventory_and_membership(self):
        with tempfile.TemporaryDirectory() as temp:
            bundle = Path(temp) / NAME
            checksums = Path(temp) / "SHA256SUMS.txt"
            sha = "a" * 40
            files = {name: b"fixture" for name in BASE_MEMBERS | CANDIDATE_SOURCE_FILES.keys()}
            files["BUILD-INFO.txt"] = ("Source: " + SOURCE + sha).encode("ascii")

            def write(entries):
                with zipfile.ZipFile(bundle, "w") as archive:
                    for name, data in entries.items():
                        archive.writestr(PREFIX + name, data)
                digest = hashlib.sha256(bundle.read_bytes()).hexdigest()
                checksums.write_text(f"{digest}  {NAME}", encoding="ascii")
                return digest

            with patch("verify_alpine_release.source_file", return_value=b"fixture"):
                digest = write(files)
                self.assertEqual(verify(bundle, checksums, sha, True), (digest, sha))
                with self.assertRaisesRegex(ValueError, "requires"):
                    verify(bundle, checksums, candidate=True)
                bad = dict(files)
                del bad["third-party-native.cdx.json"]
                write(bad)
                with self.assertRaisesRegex(ValueError, "membership"):
                    verify(bundle, checksums, sha, True)
                write(dict(files, **{"third-party-native.cdx.json": b"tampered"}))
                with self.assertRaisesRegex(ValueError, "inventory/notice mismatch"):
                    verify(bundle, checksums, sha, True)
                write(dict(files, **{"../unexpected.exe": b"unexpected"}))
                for strict in (False, True):
                    with self.assertRaisesRegex(ValueError, "membership"):
                        verify(bundle, checksums, sha, strict)

    def test_bad_manifest(self):
        with tempfile.TemporaryDirectory() as temp:
            bundle = Path(temp) / NAME
            bundle.write_bytes(b"fixture")
            checksums = Path(temp) / "SHA256SUMS.txt"
            checksums.write_text("invalid", encoding="ascii")
            with self.assertRaises(ValueError):
                verify(bundle, checksums)


if __name__ == "__main__":
    unittest.main()
