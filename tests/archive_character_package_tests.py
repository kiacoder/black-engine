'''Portable release archive regression; no runtime or authoring tool is executed.'''
from pathlib import Path
import json
import stat
import sys
import tempfile
import unittest
import zipfile
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from archive_character_package import make_archive,extract_verified
from package_character_demo import manifest,verify

class ArchiveTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory()
        self.root=Path(self.temp.name)
        self.package=self.root/'fixture'
        (self.package/'assets').mkdir(parents=True)
        (self.package/'assets'/'test.bchar').write_bytes(b'integrity-only fixture')
        (self.package/'README.txt').write_text('fixture',encoding='utf-8')
        (self.package/'manifest.json').write_text(json.dumps({
            'format':'black-character-runtime-package-v1','files':manifest(self.package)
        }),encoding='utf-8')
    def tearDown(self):
        self.temp.cleanup()
    def test_reproducible_archive_fresh_extract(self):
        a,b=self.root/'a.zip',self.root/'b.zip'
        self.assertEqual(make_archive(self.package,a),make_archive(self.package,b))
        self.assertEqual(extract_verified(a,self.root/'extracted'),2)
        with self.assertRaises(FileExistsError):make_archive(self.package,a)
        with self.assertRaises(FileExistsError):extract_verified(a,self.root/'extracted')
    def test_modified_bytes_refused(self):
        (self.package/'assets'/'test.bchar').write_bytes(b'modified')
        with self.assertRaises(RuntimeError):verify(self.package)
    def test_unsafe_names_and_duplicates(self):
        for names in [('../escape',),('C:/escape',),('a/../../escape',),('NUL',),('AUX.txt',),('a\\b',),('Asset.bchar','asset.bchar')]:
            with self.subTest(names=names):
                archive=self.root/'bad.zip'
                with zipfile.ZipFile(archive,'w') as z:
                    for n in names:z.writestr(n,b'bad')
                with self.assertRaises(ValueError):extract_verified(archive,self.root/'bad-out')
                self.assertFalse((self.root/'bad-out').exists())
    def test_symlink_entry_rejected(self):
        archive=self.root/'bad-link.zip'
        info=zipfile.ZipInfo('link');info.create_system=3;info.external_attr=(stat.S_IFLNK|0o777)<<16
        with zipfile.ZipFile(archive,'w') as z:z.writestr(info,'../outside')
        with self.assertRaises(ValueError):extract_verified(archive,self.root/'bad-out')
    def test_transformed_archive_payload_refused(self):
        archive=self.root/'bad-payload.zip'
        with zipfile.ZipFile(archive,'w') as z:
            z.writestr('manifest.json',(self.package/'manifest.json').read_bytes())
            z.writestr('README.txt',b'modified')
            z.writestr('assets/test.bchar',b'integrity-only fixture')
        with self.assertRaises(RuntimeError):extract_verified(archive,self.root/'bad-out')
        self.assertFalse((self.root/'bad-out').exists())
if __name__=='__main__':unittest.main()
