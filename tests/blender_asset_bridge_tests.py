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
    def test_scene_accounting(self):
        doc={"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0,"name":"Obj"}],"meshes":[{"primitives":[{"indices":0,"material":0},{"indices":0,"material":0}]}],
             "accessors":[{"count":3}],"materials":[{"name":"PBR","normalTexture":{}}]}
        audit={"mesh_objects":1,"material_map_roles":{"PBR":["normal"]},"assignments":{"Obj":{"PBR":2}}}
        self.assertEqual(b.check_export_accounting(doc,audit,"static"),2)
        doc["nodes"][0]["children"]=[0]
        self.reject("GLB_SCENE_ACCOUNTING",b.check_export_accounting,doc,audit,"static")
        del doc["nodes"][0]["children"]
        audit["material_map_roles"]["PBR"]=["baseColor"]
        self.reject("GLB_MATERIAL_ACCOUNTING",b.check_export_accounting,doc,audit,"static")
    def test_native_part_accounting(self):
        b.check_native_accounting("Native summary\nParts: 3\n",3)
        self.reject("NATIVE_PART_ACCOUNTING",b.check_native_accounting,"Parts: 2\n",3)
        self.reject("NATIVE_PART_ACCOUNTING",b.check_native_accounting,"No report",3)
    def test_timed_out_descendant_stops(self):
        import time
        heartbeat=self.path/"heartbeat.txt"
        child="import time;from pathlib import Path;p=Path("+repr(str(heartbeat))+");\nwhile True: p.write_text(str(time.monotonic())); time.sleep(.025)"
        parent="import subprocess,sys,time;subprocess.Popen([sys.executable,'-c',"+repr(child)+"]);time.sleep(10)"
        self.reject("TIMEOUT",b.run_bounded,[sys.executable,"-c",parent],self.path,b.environment(self.path),.8,"tree")
        self.assertTrue(heartbeat.exists(),"Descendant never started")
        value=heartbeat.read_text()
        time.sleep(.15)
        self.assertEqual(heartbeat.read_text(),value,"Descendant survived cancellation")
    def compressed_frames(self,raws):
        try:
            from compression import zstd
            frames=[zstd.compress(raw) for raw in raws]
        except ImportError:
            try:import zstandard as zstd
            except ImportError:self.skipTest("Optional compressed-source dependency unavailable")
            frames=[zstd.ZstdCompressor().compress(raw) for raw in raws]
        table=b"".join(struct.pack("<II",len(c),len(d)) for c,d in zip(frames,raws))
        payload=table+struct.pack("<IBI",len(frames),0,0x8F92EAB1)
        return b"".join(frames)+struct.pack("<II",0x184D2A5E,len(payload))+payload

    def test_compressed_seekable_exact_and_refuse_without_opt_in(self):
        raw=b.PIN_HEADER+block(b"DNA1",b"X")+block(b"ENDB")
        self.source.write_bytes(self.compressed_frames([raw[:20],raw[20:]]))
        output=self.path/"decoded.blend"
        self.reject("UNSUPPORTED_HEADER",b.unpack_blend,self.source,output,False)
        self.assertFalse(output.exists())
        meta=b.unpack_blend(self.source,output,True)
        self.assertEqual(meta["frames"],2)
        self.assertEqual(output.read_bytes(),raw)
        self.assertEqual(b.preflight(output),2)

    def test_malformed_compressed_table_bounds_and_trailing(self):
        raw=b.PIN_HEADER+block(b"DNA1",b"X")+block(b"ENDB")
        data=self.compressed_frames([raw])
        output=self.path/"decoded.blend"
        for damaged in (data[:-1],data+b"x"):
            self.source.write_bytes(damaged)
            self.reject("MALFORMED_COMPRESSED_BLEND",b.unpack_blend,self.source,output,True)
            self.assertFalse(output.exists())
        bad=bytearray(data)
        struct.pack_into("<I",bad,len(bad)-13,b.MAX_ZSTD_FRAME+1)
        self.source.write_bytes(bad)
        self.reject("SOURCE_LIMIT",b.unpack_blend,self.source,output,True)
        self.assertFalse(output.exists())

    def test_compressed_declared_size_mismatch(self):
        raw=b.PIN_HEADER+block(b"DNA1",b"X")+block(b"ENDB")
        data=bytearray(self.compressed_frames([raw]))
        struct.pack_into("<I",data,len(data)-13,len(raw)-1)
        self.source.write_bytes(data)
        output=self.path/"decoded.blend"
        self.reject("MALFORMED_COMPRESSED_BLEND",b.unpack_blend,self.source,output,True)

    def test_native_skin_count_accounting(self):
        b.check_native_accounting("Parts: 2\nSkins: 2\n",2,2)
        self.reject("NATIVE_SKIN_ACCOUNTING",b.check_native_accounting,"Parts: 2\nSkins: 1\n",2,2)

    def test_exact_source_headers(self):
        for header in b.SOURCE_PROFILES:
            self.source.write_bytes(header+block(b"DNA1",b"X")+block(b"ENDB"))
            self.assertEqual(b.preflight(self.source),2)
            self.assertEqual(b.source_profile(self.source)[0],header)
        self.source.write_bytes(b"BLENDER17-01v0504"+block(b"DNA1",b"X")+block(b"ENDB"))
        self.reject("UNSUPPORTED_HEADER",b.preflight,self.source)
    def test_project_ancestor_marker(self):
        child=self.path/"child";child.mkdir()
        b.no_project_ancestry(child)
        marker=self.path/".blender_project";marker.mkdir()
        self.reject("PROJECT_CONFIGURATION",b.no_project_ancestry,child)
if __name__=="__main__":unittest.main()
