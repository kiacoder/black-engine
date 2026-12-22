import json, struct, tempfile, unittest, sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
import blender_asset_bridge as b

def block(code,payload=b"",count=0):
    return struct.pack("<4siQqq",code,0,0,len(payload),count)+payload
def glb(doc):
    payload=json.dumps(doc).encode()
    payload+=b" "*((-len(payload))%4)
    return struct.pack("<4sII",b"glTF",2,20+len(payload))+struct.pack("<I4s",len(payload),b"JSON")+payload
class Tests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory()
        self.path=Path(self.temp.name)
        self.source=self.path/"source.blend"
    def tearDown(self):
        self.temp.cleanup()
    def reject(self,code,func,*args):
        with self.assertRaises(b.BridgeError) as cm:func(*args)
        self.assertEqual(cm.exception.code,code)
    def test_preflight_valid_envelope(self):
        self.source.write_bytes(b.PIN_HEADER+block(b"DNA1",b"X")+block(b"ENDB"))
        self.assertEqual(b.preflight(self.source),2)
    def test_preflight_denied_blocks(self):
        for code in b.DENIED_CODES:
            self.source.write_bytes(b.PIN_HEADER+block(code)+block(b"DNA1",b"X")+block(b"ENDB"))
            self.reject("UNSUPPORTED_DATABLOCK",b.preflight,self.source)
    def test_preflight_truncated(self):
        self.source.write_bytes(b.PIN_HEADER+struct.pack("<4siQqq",b"DNA1",0,0,999,1)+b"x")
        self.reject("MALFORMED_BLEND",b.preflight,self.source)
    def test_preflight_trailing(self):
        self.source.write_bytes(b.PIN_HEADER+block(b"DNA1",b"X")+block(b"ENDB")+b"x")
        self.reject("MALFORMED_BLEND",b.preflight,self.source)
    def test_preflight_old_header(self):
        self.source.write_bytes(b"BLENDER-v280"+b"x"*100)
        self.reject("UNSUPPORTED_HEADER",b.preflight,self.source)
    def test_source_root(self):
        self.source.touch()
        self.assertEqual(b.within_root(self.source,self.path)[1],Path("source.blend"))
        child=self.path/"child";child.mkdir()
        self.reject("UNSAFE_PATH",b.within_root,self.source,child)
    def test_generated_glb(self):
        file=self.path/"test.glb"
        file.write_bytes(glb({"meshes":[{}]}))
        self.assertTrue(b.validate_glb(file)["meshes"])
        file.write_bytes(glb({"meshes":[{}],"images":[{"uri":"bad.png"}]}))
        self.reject("EXTERNAL_GLB",b.validate_glb,file)
        file.write_bytes(glb({"meshes":[{}],"extensionsUsed":["KHR_draco_mesh_compression"]}))
        self.reject("UNSUPPORTED_GLTF_EXTENSION",b.validate_glb,file)
    def test_timeout(self):
        self.reject("TIMEOUT",b.run_bounded,[sys.executable,"-c","import time;time.sleep(10)"],self.path,b.environment(self.path),.1,"timeout")
    def test_output_budget(self):
        self.reject("OUTPUT_LIMIT",b.run_bounded,[sys.executable,"-c","print('x'*2000000)"],self.path,b.environment(self.path),5,"large")
if __name__=="__main__":unittest.main()
