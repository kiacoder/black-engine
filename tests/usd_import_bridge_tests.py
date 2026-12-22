"""Independent geometry, archive, CLI and malformed-source checks for USD bridge."""
from pathlib import Path
import argparse
import hashlib
import json
import math
import os
import struct
import subprocess
import sys
import tempfile
import unittest
import zipfile

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"tools"))
import usd_import_bridge as bridge

FIXTURES=ROOT/"tests/assets/interchange_usd"
INSPECTOR=None

def glb(path):
    data=path.read_bytes()
    magic,version,length=struct.unpack_from("<4sII",data)
    assert magic==b"glTF" and version==2 and length==len(data)
    jsize,kind=struct.unpack_from("<I4s",data,12)
    assert kind==b"JSON"
    doc=json.loads(data[20:20+jsize])
    bsize,kind=struct.unpack_from("<I4s",data,20+jsize)
    assert kind==b"BIN\0" and bsize==len(data)-28-jsize
    binary=data[28+jsize:]
    def read(index):
        a=doc["accessors"][index];view=doc["bufferViews"][a["bufferView"]]
        width={"SCALAR":1,"VEC2":2,"VEC3":3}[a["type"]]
        fmt={5125:"I",5126:"f"}[a["componentType"]]
        values=struct.unpack_from(f"<{width*a['count']}{fmt}",binary,view["byteOffset"])
        return tuple(tuple(values[i:i+width]) for i in range(0,len(values),width))
    return doc,read

def poses(path):
    doc,read=glb(path)
    parts={}
    for node in doc["nodes"]:
        p=doc["meshes"][node["mesh"]]["primitives"][0]
        attrs={k:read(v) for k,v in p["attributes"].items()}
        attrs["indices"]=read(p["indices"])
        attrs["material"]=doc["materials"][p["material"]]
        parts[node["name"]]=attrs
    return parts

def area_and_positive_y(points,indices):
    area=0.
    for i in range(0,len(indices),3):
        a,b,c=(points[indices[j][0]] for j in (i,i+1,i+2))
        u=tuple(b[k]-a[k] for k in range(3));v=tuple(c[k]-a[k] for k in range(3))
        normal=(u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0])
        assert normal[1]>0,("incorrect reflected winding",normal)
        area+=math.sqrt(sum(x*x for x in normal))*.5
    return area

def bounds(points):
    return tuple(min(v[i] for v in points) for i in range(3)),tuple(max(v[i] for v in points) for i in range(3))

class TestBridge(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory()
        self.root=Path(self.temp.name)
    def tearDown(self):
        self.temp.cleanup()
    def compare_xyz(self,a,b):
        for lhs,rhs in zip(a,b):
            self.assertAlmostEqual(lhs,rhs,places=6)
    def manifest(self,src,dst,**kwargs):
        m=bridge.import_asset(src,dst,**kwargs)
        self.assertEqual(m,json.loads((dst/"manifest.json").read_text()))
        self.assertEqual(m["schema"],"black.usd-bridge.v1")
        self.assertEqual(m["source_sha256"],hashlib.sha256(src.read_bytes()).hexdigest())
        self.assertEqual(m["up_axis"],"Z")
        self.assertEqual(m["meters_per_unit"],.01)
        self.assertEqual(m["time_codes_per_second"],24.)
        for frame in m["frames"]:
            data=(dst/frame["file"]).read_bytes()
            self.assertEqual(frame["sha256"],hashlib.sha256(data).hexdigest())
            self.assertEqual(frame["bytes"],len(data))
        return m
    def inspect(self,path):
        if INSPECTOR:
            p=subprocess.run([str(INSPECTOR),"--parts",str(path)],capture_output=True,text=True,timeout=30)
            self.assertEqual(p.returncode,0,p.stderr+p.stdout)
            self.assertIn("Parts: 3",p.stdout)
            self.assertIn("Total vertices: 15",p.stdout)
            self.assertIn("Total triangles: 5",p.stdout)
            self.assertIn("Material-bearing parts: 3",p.stdout)
    def test_all_static_encodings(self):
        hashes=set()
        for ext in (".usd",".usda",".usdc",".usdz"):
            with self.subTest(ext=ext):
                src=FIXTURES/("stage_static"+ext)
                dest=self.root/("static"+ext[1:])
                m=self.manifest(src,dest)
                self.assertEqual(len(m["frames"]),1)
                self.assertTrue(m["default_time"])
                frame=dest/m["frames"][0]["file"]
                hashes.add(m["frames"][0]["sha256"])
                parts=poses(frame)
                self.assertEqual(set(parts),{"/World/Concave","/World/Panel","/World/Panel/BlueFaces"})
                concave=parts["/World/Concave"]
                self.assertEqual(len(concave["POSITION"]),9)
                lo,hi=bounds(concave["POSITION"])
                self.compare_xyz(lo,(0,3,-3));self.compare_xyz(hi,(1,3,-2))
                self.assertAlmostEqual(area_and_positive_y(concave["POSITION"],concave["indices"]),.75,places=6)
                for p,n,uv,col in zip(concave["POSITION"],concave["NORMAL"],concave["TEXCOORD_0"],concave["COLOR_0"]):
                    self.compare_xyz(n,(0,1,0))
                    self.compare_xyz(col,(.2,.3,.4))
                    # Original x scaled negatively, original y up -> engine -Z.
                    self.compare_xyz(uv,(1-p[0],3+p[2]))
                self.compare_xyz(concave["material"]["pbrMetallicRoughness"]["baseColorFactor"],(.7,.1,.2,1.))
                panel=parts["/World/Panel"];blue=parts["/World/Panel/BlueFaces"]
                self.assertEqual(len(panel["POSITION"]),3)
                self.assertEqual(len(blue["POSITION"]),3)
                self.assertAlmostEqual(area_and_positive_y(panel["POSITION"],panel["indices"]),.5)
                for n in panel["NORMAL"]:self.compare_xyz(n,(0,1,0))
                self.compare_xyz(blue["material"]["pbrMetallicRoughness"]["baseColorFactor"],(.1,.2,.9,1.))
                self.inspect(frame)
        self.assertEqual(len(hashes),1,"same semantic stages should produce identical GLB")
    def test_all_animated_encodings(self):
        hashes=set()
        for ext in (".usd",".usda",".usdc",".usdz"):
            with self.subTest(ext=ext):
                src=FIXTURES/("stage_animated"+ext)
                dest=self.root/("animated"+ext[1:])
                m=self.manifest(src,dest,all_samples=True)
                self.assertEqual([x["time_code"] for x in m["frames"]],[-2.,1.,13.])
                self.assertEqual([x["seconds"] for x in m["frames"]],[-2/24,1/24,13/24])
                hashes.add(tuple(x["sha256"] for x in m["frames"]))
                for i,x in enumerate((1.,2.,4.)):
                    frame=dest/m["frames"][i]["file"]
                    parts=poses(frame)
                    lo,hi=bounds(parts["/World/Concave"]["POSITION"])
                    self.compare_xyz(lo,(x-1,3,-3));self.compare_xyz(hi,(x,3,-2))
                    floor=bounds(parts["/World/Panel"]["POSITION"])[0][1]
                    self.assertAlmostEqual(floor,3.5 if i==2 else 3.)
                    self.inspect(frame)
        self.assertEqual(len(hashes),1)
    def test_explicit_intermediate_time_and_animation_not_silent(self):
        src=FIXTURES/"stage_animated.usda"
        dest=self.root/"invalid"
        with self.assertRaisesRegex(bridge.BridgeError,"animated source needs explicit"):
            bridge.import_asset(src,dest)
        self.assertFalse(dest.exists())
        m=self.manifest(src,self.root/"explicit",time=7)
        frame=self.root/"explicit"/m["frames"][0]["file"]
        parts=poses(frame)
        self.compare_xyz(bounds(parts["/World/Concave"]["POSITION"])[0],(2,3,-3))
        self.assertAlmostEqual(bounds(parts["/World/Panel"]["POSITION"])[0][1],3.25)
    def test_negative_inputs_publish_nothing(self):
        base=(FIXTURES/"stage_static.usda").read_text(encoding="utf-8")
        cases={
            "reference":'#usda 1.0\ndef Xform "P" ( references = @missing.usda@</Q> ) {}\n',
            "payload":'#usda 1.0\ndef Xform "P" ( payload = @missing.usda@</Q> ) {}\n',
            "sublayer":'#usda 1.0\n( subLayers = [@missing.usda@] )\n',
            "asset":'#usda 1.0\ndef Xform "X" {\n asset danger = @external.png@\n}\n',
            "variant":'#usda 1.0\ndef Xform "P" ( prepend variantSets = "test" ) {\n variantSet "test" = { "A" { } }\n}\n',
            "unsupported_schema":'#usda 1.0\ndef Sphere "S" {}\n',
            "subdivision":base.replace('uniform token subdivisionScheme = "none"','uniform token subdivisionScheme = "catmullClark"'),
            "invalid_index":base.replace("faceVertexIndices = [0, 1, 2, 3, 4]","faceVertexIndices = [0, 1, 2, 3, 1000000]"),
            "unsupported_deformer":base.replace('def Mesh "Concave" (','def Mesh "Concave" ('), # separate direct mutation below
        }
        cases["unsupported_deformer"]=base.replace("point3f[] points = ","float[] primvars:skel:jointWeights = [1]\n        point3f[] points = ",1)
        for label,content in cases.items():
            with self.subTest(case=label):
                src=self.root/(label+".usda");src.write_text(content,encoding="utf-8")
                dest=self.root/(label+"-out")
                self.assertNotEqual(content,base)
                with self.assertRaises(Exception):bridge.import_asset(src,dest)
                self.assertFalse(dest.exists())
    def test_usdz_bad_archive_and_version_rejection(self):
        valid=(FIXTURES/"stage_static.usda").read_bytes()
        for name,compression in (("../stage.usda",zipfile.ZIP_STORED),("stage.usda",zipfile.ZIP_DEFLATED)):
            src=self.root/"bad.usdz"
            with zipfile.ZipFile(src,"w",compression=compression) as z:z.writestr(name,valid)
            with self.assertRaises(bridge.BridgeError):bridge.import_asset(src,self.root/"reject")
            self.assertFalse((self.root/"reject").exists())
            src.unlink()
        src=self.root/"signature.usdc";src.write_bytes(valid)
        with self.assertRaises(bridge.BridgeError):bridge.import_asset(src,self.root/"reject")
    def test_cli_and_refuse_overwrite(self):
        src=FIXTURES/"stage_static.usda";dest=self.root/"cli"
        cmd=[sys.executable,str(ROOT/"tools/usd_import_bridge.py"),str(src),"--output",str(dest)]
        p=subprocess.run(cmd,capture_output=True,text=True,timeout=30)
        self.assertEqual(p.returncode,0,p.stderr+p.stdout)
        original=(dest/"manifest.json").read_bytes()
        p=subprocess.run(cmd,capture_output=True,text=True,timeout=30)
        self.assertNotEqual(p.returncode,0)
        self.assertEqual((dest/"manifest.json").read_bytes(),original)

if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--inspector",type=Path)
    args,remaining=p.parse_known_args()
    INSPECTOR=args.inspector
    unittest.main(argv=[sys.argv[0],*remaining])
