"""Check the exact bytes of independently sourced interchange fixtures."""
import hashlib
import json
from pathlib import Path
import unittest

ROOT=Path(__file__).resolve().parent/'assets/interchange_corpus/khronos'


class CorpusManifest(unittest.TestCase):
    def test_pinned_fixture_bytes(self):
        manifest=json.loads((ROOT/'MANIFEST.json').read_text(encoding='utf-8'))
        commit=manifest['sourceCommit']
        self.assertRegex(commit,r'^[0-9a-f]{40}$')
        prefix='https://raw.githubusercontent.com/KhronosGroup/glTF-Sample-Assets/'+commit+'/Models/'
        models=manifest['models']
        self.assertIn('Fox',models)
        for model,details in models.items():
            self.assertTrue(details['license'])
            self.assertTrue(details['copyright'])
            self.assertTrue(details['sourceREADME'].startswith(prefix+model+'/'))
            for name,record in details['files'].items():
                with self.subTest(model=model,file=name):
                    self.assertEqual(Path(name).name,name)
                    self.assertEqual(Path(model).name,model)
                    self.assertTrue(record['source'].startswith(prefix+model+'/'))
                    path=ROOT/model/name
                    self.assertFalse(path.is_symlink())
                    raw=path.read_bytes()
                    self.assertEqual(len(raw),record['bytes'])
                    self.assertEqual(hashlib.sha256(raw).hexdigest(),record['sha256'])
        print('Pinned independent corpus hashes:',sum(len(v['files']) for v in models.values()))


if __name__=='__main__':
    unittest.main()
