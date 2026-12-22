'''Manifest and native bridge-cache boundary proof on Windows and Linux.'''
import argparse
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from cook_geometry_cache import load_manifest,cook

CACHE=None
class BridgeCache(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory()
        self.root=Path(self.temp.name)
        ref=ROOT/'tests/assets/interchange_corpus/khronos/Box/Box.glb'
        data=ref.read_bytes()
        self.frames=[]
        for i,t in enumerate((-0.25,1.)):
            filename=f'frame-{i:06}.glb'
            (self.root/filename).write_bytes(data)
            self.frames.append({'seconds':t,'file':filename,'bytes':len(data),'sha256':hashlib.sha256(data).hexdigest()})
        self.path=self.root/'manifest.json'
        self.manifest={'schema':'black.usd-bridge.v1','source_sha256':'a'*64,'frames':self.frames}
        self.write()
    def tearDown(self):self.temp.cleanup()
    def write(self):self.path.write_text(json.dumps(self.manifest),encoding='utf-8')
    def test_valid(self):
        self.assertEqual(len(load_manifest(self.path)['frames']),2)
    def test_unsafe_duplicate_and_time(self):
        original=self.frames[1].copy()
        for key,value in [('file','../state.glb'),('file','C:/data.glb'),('file','FRAME-000000.glb'),
                          ('seconds',-.25),('seconds',float('nan')),('seconds',4000),('bytes',-1),('sha256','invalid')]:
            with self.subTest(key=key,value=value):
                self.frames[1]=original.copy();self.frames[1][key]=value;self.write()
                with self.assertRaises(ValueError):load_manifest(self.path)
    def test_unknown_origin_and_duplicate_key(self):
        self.manifest['schema']='native-usd';self.write()
        with self.assertRaises(ValueError):load_manifest(self.path)
        self.path.write_text('{"schema":"black.usd-bridge.v1","schema":"black.usd-bridge.v1"}',encoding='utf-8')
        with self.assertRaises(ValueError):load_manifest(self.path)
    def test_native_transaction_and_replay(self):
        if CACHE is None:self.skipTest('No native cache executable supplied')
        target=self.root/'result.bgcache'
        result=cook(self.path,CACHE,target)
        self.assertEqual(result['samples'],2);old=target.read_bytes()
        with self.assertRaises(ValueError):cook(self.path,CACHE,target)
        self.assertEqual(target.read_bytes(),old)
        self.frames[0]['sha256']='b'*64;self.write()
        with self.assertRaises(ValueError):cook(self.path,CACHE,self.root/'bad.bgcache')
        self.assertFalse((self.root/'bad.bgcache').exists())
if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--cache-exe',type=Path)
    args,remaining=p.parse_known_args()
    CACHE=args.cache_exe
    unittest.main(argv=[sys.argv[0],*remaining])
