import os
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
    def test_morph_accounting(self):
        doc={"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0,"name":"Obj"}],
            "meshes":[{"extras":{"targetNames":["Wide"]},"weights":[.2],
                "primitives":[{"indices":0,"attributes":{"POSITION":1},"targets":[{"POSITION":2}]}]}],
            "accessors":[{"count":3},{"count":3},{"count":3,"type":"VEC3","componentType":5126},
                {"count":2},{"count":2,"type":"SCALAR"}],
            "animations":[{"channels":[{"target":{"node":0,"path":"weights"},"sampler":0}],
                "samplers":[{"input":3,"output":4,"interpolation":"LINEAR"}]}]}
        audit={"mesh_objects":1,"material_map_roles":{},"assignments":{"Obj":{"":1}},
               "morphs":{"Obj":{"names":["Wide"],"weights":[.2],"animated":True}}}
        self.assertEqual(b.check_export_accounting(doc,audit,"animated"),1)
        doc["meshes"][0]["weights"]=[.3]
        self.reject("GLB_MORPH_ACCOUNTING",b.check_export_accounting,doc,audit,"animated")
        doc["meshes"][0]["weights"]=[.2]
        doc["animations"][0]["channels"]=[]
        self.reject("GLB_MORPH_ACCOUNTING",b.check_export_accounting,doc,audit,"animated")
        b.check_native_accounting("Parts: 1\nSkins: 0\nMorph targets: 1\n",1,0,1)
        self.reject("NATIVE_MORPH_ACCOUNTING",b.check_native_accounting,"Parts: 1\nSkins: 0\nMorph targets: 0\n",1,0,1)
    def test_morph_sample_clock_and_weight(self):
        doc={"nodes":[{"name":"Obj"}],"animations":[{"channels":[{"target":{"node":0,"path":"weights"},"sampler":0}],
            "samplers":[{"input":0,"output":1}]}],
            "accessors":[{"type":"SCALAR","componentType":5126,"count":2,"bufferView":0},
                         {"type":"SCALAR","componentType":5126,"count":2,"bufferView":1}],
            "bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":8},{"buffer":0,"byteOffset":8,"byteLength":8}]}
        p=self.path/"weights.glb";raw=glb(doc);data=struct.pack("<4f",0,.5,.2,.4)
        blob=raw+struct.pack("<I4s",len(data),b"BIN\0")+data
        blob=blob[:8]+struct.pack("<I",len(blob))+blob[12:];p.write_bytes(blob)
        audit={"frames":[1,2],"fps":2,"morphs":{"Obj":{"animated":True,"samples":[.2,.4]}}}
        b.check_morph_samples(p,doc,audit)
        audit["morphs"]["Obj"]["samples"][1]=.9
        self.reject("GLB_MORPH_ACCOUNTING",b.check_morph_samples,p,doc,audit)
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
    @unittest.skipUnless(os.name=="nt","Windows suspended process probe")
    def test_job_failure_never_runs_child(self):
        import time
        from unittest.mock import patch
        marker=self.path/"must-not-have-run.txt"
        code="from pathlib import Path;Path("+repr(str(marker))+").write_text('ran')"
        def fail_assignment(proc):
            # Leave enough time for an unsuspended Python child to start;
            # actual Job assignment is intentionally refused.
            time.sleep(.5)
            self.assertFalse(marker.exists(),"Child ran before job assignment")
            raise OSError("intentional benign assignment failure")
        with patch.object(b,"make_windows_job",fail_assignment):
            self.reject("CONTAINMENT_FAILED",b.run_bounded,[sys.executable,"-c",code],self.path,b.environment(self.path),5,"assignment")
        self.assertFalse(marker.exists())

    def test_staging_aggregate_budget(self):
        from unittest.mock import patch
        (self.path/"a").write_bytes(b"x"*25)
        (self.path/"b").write_bytes(b"x"*25)
        with patch.object(b,"MAX_STAGE_BYTES",40):
            self.reject("STAGING_LIMIT",b.check_stage_budget,self.path)
        with patch.object(b,"MAX_STAGE_ENTRIES",1):
            self.reject("STAGING_LIMIT",b.check_stage_budget,self.path)

    def test_staging_isolation_marker(self):
        child=self.path/"sub";child.mkdir()
        (child/"safe").write_bytes(b"x")
        b.check_stage_budget(self.path)
        link=self.path/"link"
        try:link.symlink_to(child,target_is_directory=True)
        except (OSError,NotImplementedError):self.skipTest("Host cannot create test symlink")
        self.reject("UNSAFE_STAGING",b.check_stage_budget,self.path)
    @unittest.skipUnless(os.name=="nt","Strict Windows refusal")
    def test_strict_windows_fails_before_source_or_host_access(self):
        missing=self.path/"does-not-exist"
        out=self.path/"must-not-publish.bchar"
        self.reject("STRICT_ISOLATION_UNAVAILABLE",b.bridge,missing,self.path,out,missing,missing,None,"static",60,False,True)
        self.assertFalse(out.exists())

    @unittest.skipUnless(sys.platform=="linux","Strict Linux compressed refusal")
    def test_strict_compressed_refused_before_codec_or_host(self):
        source=self.path/"compressed.blend"
        source.write_bytes(b.ZSTD_MAGIC+b"not a compressed source")
        before=source.read_bytes()
        out=self.path/"strict.bchar"
        host=Path(sys.executable).resolve()
        self.reject("STRICT_COMPRESSION_UNQUALIFIED",b.bridge,source,self.path,out,host,host,None,"static",60,True,True)
        self.assertFalse(out.exists())
        self.assertEqual(source.read_bytes(),before)

    def test_compressed_concatenated_frame_declared_as_single(self):
        raw=b.PIN_HEADER+block(b"DNA1",b"X")+block(b"ENDB")
        individual=self.compressed_frames([raw,raw])
        size=len(individual)-(8+8*2+9)
        data=individual[:size]
        table=struct.pack("<IIIBI",size,len(raw),1,0,0x8F92EAB1)
        self.source.write_bytes(data+struct.pack("<II",0x184D2A5E,len(table))+table)
        output=self.path/"decoded.blend"
        self.reject("MALFORMED_COMPRESSED_BLEND",b.unpack_blend,self.source,output,True)

    def test_keyboardinterrupt_cleans_process_tree(self):
        import time
        from unittest.mock import patch
        heartbeat=self.path/"cancel-heartbeat.txt"
        child="import time;from pathlib import Path;p=Path("+repr(str(heartbeat))+");\nwhile True: p.write_text(str(time.monotonic())); time.sleep(.025)"
        parent="import subprocess,sys,time;subprocess.Popen([sys.executable,'-c',"+repr(child)+"]);time.sleep(10)"
        real_sleep=time.sleep;interrupt=[False]
        def one_interrupt(seconds):
            if seconds==.05 and not interrupt[0]:
                real_sleep(.5)
                interrupt[0]=True
                raise KeyboardInterrupt
            return real_sleep(seconds)
        with patch.object(b.time,"sleep",one_interrupt):
            with self.assertRaises(KeyboardInterrupt):
                b.run_bounded([sys.executable,"-c",parent],self.path,b.environment(self.path),5,"cancel")
        self.assertTrue(heartbeat.exists(),"Descendant never started")
        value=heartbeat.read_text();real_sleep(.15)
        self.assertEqual(value,heartbeat.read_text(),"Descendant survived cancellation")
if __name__=="__main__":unittest.main()
