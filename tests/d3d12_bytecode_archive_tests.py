"""Compiler-independent generated DXBC archive regression."""
import hashlib
from pathlib import Path
import tempfile
import unittest
import sys
import zipfile

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
import compile_d3d12_builtin_bytecode as dxbc

class BytecodeArchiveTests(unittest.TestCase):
    def test_roundtrip_is_deterministic(self):
        raw=b"#pragma once\n"
        self.assertEqual(dxbc.archive_bytes(raw),dxbc.archive_bytes(raw))
        with tempfile.TemporaryDirectory() as temp:
            path=Path(temp)/"generated.zip"
            dxbc.write_header(raw.decode("ascii"),path)
            self.assertEqual(dxbc.read_header(path).encode("ascii"),raw)
            self.assertEqual(path.read_bytes(),dxbc.archive_bytes(raw))

    def test_wrong_digest_and_extra_members_are_rejected(self):
        raw=b"test header\n"
        with tempfile.TemporaryDirectory() as temp:
            path=Path(temp)/"bad.zip"
            with zipfile.ZipFile(path,"w") as archive:
                archive.writestr(dxbc.HEADER_NAME,raw)
                archive.writestr(dxbc.HEADER_NAME+".sha256","0"*64+"\n")
            with self.assertRaisesRegex(ValueError,"SHA-256 mismatch"):
                dxbc.read_header(path)
            with zipfile.ZipFile(path,"w") as archive:
                archive.writestr(dxbc.HEADER_NAME,raw)
                archive.writestr(dxbc.HEADER_NAME+".sha256",hashlib.sha256(raw).hexdigest()+"\n")
                archive.writestr("extra.h",b"unexpected")
            with self.assertRaisesRegex(ValueError,"inventory"):
                dxbc.read_header(path)

if __name__=="__main__":
    unittest.main()
