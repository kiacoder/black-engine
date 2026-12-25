"""Compiler-independent SPIR-V build materialization and compatibility tests."""
import argparse
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"tools"/"shaders"))
from spirv_artifacts import header_bytes,module_header_name,output_matches
from check_spirv_repository import check,decode_header

def fixture(word=0x12345678):
    return struct.pack("<6I",0x07230203,0x00010000,0x00000000,0x00000001,0,word)

class SpirvMaterializationTests(unittest.TestCase):
    def test_build_output_exact_and_no_timestamp_churn(self):
        with tempfile.TemporaryDirectory() as temp:
            path=Path(temp)
            shaders=path/"shaders";shaders.mkdir()
            output=path/"build";output.mkdir()
            modules=[shaders/"sample_frag.spv",shaders/"black_horizon_lit.spv"]
            for i,module in enumerate(modules):
                module.write_bytes(fixture(100+i))
            command=[CMAKE,"-DSHADERS="+str(shaders),"-DOUTPUT_DIR="+str(output),
                     "-P",str(ROOT/"cmake"/"MaterializeBlackSpirvHeaders.cmake")]
            subprocess.run(command,check=True,capture_output=True)
            generated=[output/module_header_name(module) for module in modules]
            for module,header in zip(modules,generated):
                self.assertEqual(header.read_bytes(),header_bytes(module.read_bytes()))
                self.assertEqual(decode_header(header.read_text()),module.read_bytes())
            self.assertEqual(check(shaders,output)[0],2)
            mtimes=[header.stat().st_mtime_ns for header in generated]
            subprocess.run(command,check=True,capture_output=True)
            self.assertEqual(mtimes,[header.stat().st_mtime_ns for header in generated])
            # Missing outputs are rematerialized; malformed binaries fail closed.
            generated[0].unlink()
            subprocess.run(command,check=True,capture_output=True)
            self.assertEqual(generated[0].read_bytes(),header_bytes(modules[0].read_bytes()))
            modules[0].write_bytes(b"invalid")
            self.assertNotEqual(subprocess.run(command,capture_output=True).returncode,0)

    def test_legacy_check_compares_candidate_without_source_writes(self):
        with tempfile.TemporaryDirectory() as temp:
            shaders=Path(temp)
            generated=shaders/"generated";generated.mkdir()
            module=shaders/"sample_frag.spv";module.write_bytes(fixture())
            header=generated/"sample_frag.h"
            self.assertTrue(output_matches(header,header_bytes(fixture())))
            self.assertFalse(output_matches(header,header_bytes(fixture(42))))
            self.assertFalse(header.exists())
            # Ignored local cache is never authoritative for binary-backed headers.
            header.write_bytes(b"stale cache")
            self.assertTrue(output_matches(header,header_bytes(fixture())))
            self.assertEqual(header.read_bytes(),b"stale cache")
            # Source-only inputs retain actual file comparison.
            standalone=generated/"source_only_comp.h"
            standalone.write_bytes(b"source-only")
            self.assertTrue(output_matches(standalone,b"source-only"))
            self.assertFalse(output_matches(standalone,b"changed"))

if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--cmake",default="cmake")
    args,remaining=parser.parse_known_args()
    CMAKE=args.cmake
    unittest.main(argv=[sys.argv[0],*remaining])
