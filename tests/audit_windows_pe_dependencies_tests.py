"""Portable synthetic tests of the Windows package audit, no executable loads."""
import importlib.util
from pathlib import Path
import struct
import tempfile
import unittest

spec=importlib.util.spec_from_file_location('pe_audit',Path(__file__).resolve().parents[1]/'tools'/'audit_windows_pe_dependencies.py')
pe=importlib.util.module_from_spec(spec);spec.loader.exec_module(pe)


def fixture(path, regular='KERNEL32.dll', delay='VCRUNTIME140.dll'):
    # Minimal x64 image with a single file-backed section. Not executable.
    data=bytearray(0x600)
    def put(fmt, off, *vals):
        struct.pack_into(fmt,data,off,*vals)
    data[:2]=b'MZ';put('<I',0x3c,0x80)
    data[0x80:0x84]=b'PE\x00\x00'
    put('<HHIIIHH',0x84,0x8664,1,0,0,0,240,0)
    opt=0x98
    put('<H',opt,0x20b);put('<Q',opt+24,0x140000000)
    put('<I',opt+60,0x200);put('<I',opt+108,16)
    put('<II',opt+112+8,0x1000,40)
    put('<II',opt+112+13*8,0x1040,64)
    put('<IIII',opt+240+8,0x400,0x1000,0x400,0x200)
    put('<IIIII',0x200,0,0,0,0x1100,0)
    put('<IIIIIIII',0x240,1,0x1140,0,0,0,0,0,0)
    for off,name in [(0x300,regular),(0x340,delay)]:
        raw=name.encode('ascii')+b'\x00';data[off:off+len(raw)]=raw
    path.write_bytes(data)
    return data


class AuditTests(unittest.TestCase):
    def test_static_crt_gate(self):
        for dll in ('msvcp140.dll','vcruntime140_1.dll','api-ms-win-crt-heap-l1-1-0.dll','ucrtbase.dll','msvcrt.dll'):
            self.assertTrue(pe.is_crt_import(dll))
        self.assertFalse(pe.is_crt_import('kernel32.dll'))

    def test_import_and_delay(self):
        with tempfile.TemporaryDirectory() as d:
            src=Path(d)/'fixture.exe';fixture(src)
            self.assertEqual(pe.imports(src),(['kernel32.dll'],['vcruntime140.dll']))
            result=pe.audit(src,vulkan=True)
            self.assertEqual(result['external'],['vcruntime140.dll','vulkan-1.dll'])
            self.assertFalse(result['clean_machine_verified'])
            self.assertEqual(result['modules'],1)

    def test_packaged_transitive(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d);src=root/'fixture.exe';fixture(src,delay='engine.dll')
            fixture(root/'engine.dll',regular='user32.dll',delay='unknown.dll')
            result=pe.audit(src)
            self.assertEqual(result['modules'],2)
            self.assertEqual(result['external'],['unknown.dll'])

    def test_malformed_descriptors(self):
        with tempfile.TemporaryDirectory() as d:
            src=Path(d)/'fixture.exe';data=fixture(src)
            for off,value in [(0x200+12,0x1900),(0x240,2),(0x214+12,0x1100)]:
                broken=bytearray(data);struct.pack_into('<I',broken,off,value);src.write_bytes(broken)
                with self.assertRaises(ValueError):pe.imports(src)
            src.write_bytes(data[:0x210])
            with self.assertRaises(ValueError):pe.imports(src)

if __name__=='__main__':
    unittest.main()
