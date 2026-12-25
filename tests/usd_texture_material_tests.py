"""Pixel-oracle and fail-closed tests for the actual USD texture bridge CLI."""
from pathlib import Path
import argparse
import hashlib
import io
import json
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
from PIL.PngImagePlugin import PngInfo
from PIL import Image
from pxr import Sdf

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"tools"))
import usd_import_bridge as bridge
from usd_texture_material import TextureBank, MAX_TOTAL_PIXELS
FIX=ROOT/"tests/assets/interchange_usd/textures"
INSPECTOR=None
BASE=[(32,64,96,12),(128,160,192,34),(224,96,32,56),(10,240,100,78)]
MR=[(11,22,33,44),(55,66,77,88),(99,111,123,135),(147,159,171,183)]
NORMAL=[(130,190,230,255),(90,80,240,255),(210,110,220,255),(80,210,210,255)]

def decoded(path):
    raw=path.read_bytes()
    magic,version,length=struct.unpack_from("<4sII",raw)
    assert (magic,version,length)==(b"glTF",2,len(raw))
    js_size=struct.unpack_from("<I",raw,12)[0]
    doc=json.loads(raw[20:20+js_size])
    binary=raw[28+js_size:]
    def view(i):
        v=doc["bufferViews"][i];start=v.get("byteOffset",0)
        return binary[start:start+v["byteLength"]]
    def attr(name):
        p=doc["meshes"][0]["primitives"][0]
        a=doc["accessors"][p["attributes"][name]]
        width={"VEC2":2,"VEC3":3,"VEC4":4}[a["type"]]
        values=struct.unpack("<"+"f"*(a["count"]*width),view(a["bufferView"]))
        return [tuple(values[i:i+width]) for i in range(0,len(values),width)]
    mat=doc["materials"][0]
    def texture(name):
        props=mat["pbrMetallicRoughness"] if name in {"baseColorTexture","metallicRoughnessTexture"} else mat
        tex=doc["textures"][props[name]["index"]]
        image=doc["images"][tex["source"]]
        assert image["mimeType"]=="image/png"
        with Image.open(io.BytesIO(view(image["bufferView"]))) as decoded_image:
            pixels=list(decoded_image.convert("RGBA").get_flattened_data())
        sampler=doc["samplers"][tex["sampler"]]
        return pixels,(sampler["wrapS"],sampler["wrapT"])
    return mat,attr,texture

class TextureTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory()
        self.root=Path(self.temp.name)
        self.fixture=self.root/"source"
        shutil.copytree(FIX,self.fixture)
    def tearDown(self):
        self.temp.cleanup()
    def cli(self,src,dst):
        return subprocess.run([sys.executable,str(ROOT/"tools/usd_import_bridge.py"),str(src),"--output",str(dst)],capture_output=True,text=True,timeout=30)
    def inspect(self,path):
        if INSPECTOR:
            p=subprocess.run([str(INSPECTOR),"--parts",str(path)],capture_output=True,text=True,timeout=30)
            self.assertEqual(p.returncode,0,p.stdout+p.stderr)
            self.assertIn("Parts: 1",p.stdout)
            self.assertIn("Total vertices: 6",p.stdout)
            self.assertIn("Total triangles: 2",p.stdout)
    def verify_pixel_oracle(self,path,base=BASE):
        mat,attr,tex=decoded(path)
        self.assertEqual(mat["alphaMode"],"MASK")
        self.assertEqual(mat["alphaCutoff"],.5)
        self.assertEqual(mat["pbrMetallicRoughness"]["baseColorFactor"],[1.,1.,1.,1.])
        self.assertEqual(mat["pbrMetallicRoughness"]["roughnessFactor"],1.)
        self.assertEqual(mat["pbrMetallicRoughness"]["metallicFactor"],1.)
        self.assertEqual(mat["emissiveFactor"],[1.,1.,1.])
        self.assertEqual(tex("baseColorTexture"),([(*p[:3],q[3]) for p,q in zip(base,MR)],(10497,33071)))
        self.assertEqual(tex("metallicRoughnessTexture"),([(255,p[1],p[2],255) for p in MR],(10497,33071)))
        self.assertEqual(tex("emissiveTexture"),([(*p[:3],255) for p in base],(10497,33071)))
        self.assertEqual(tex("normalTexture"),([(p[0],255-p[1],p[2],255) for p in NORMAL],(33071,10497)))
        for pos,uv,n,t in zip(attr("POSITION"),attr("TEXCOORD_0"),attr("NORMAL"),attr("TANGENT")):
            self.assertEqual(uv,(pos[0],1+pos[2]))
            self.assertEqual(n,(0.,1.,0.))
            self.assertEqual(t,(1.,0.,0.,-1.))
        self.inspect(path)
    def test_decoder_boundary_preflight_before_pillow(self):
        # A standalone TextureBank still requires validated receipt bytes and
        # material profile validation, independent of the snapshot producer.
        path=self.root/"boundary.png"
        def make_bank(blob, filename=path):
            filename.write_bytes(blob)
            receipt={"file":filename.name,"bytes":len(blob),
                     "sha256":hashlib.sha256(blob).hexdigest()}
            return TextureBank(self.root,[receipt],bridge.require)
        valid=(self.fixture/"lib/images/base.png").read_bytes()
        bank=make_bank(valid)
        with patch.object(Image,"open",wraps=Image.open) as open_image:
            width,height,rgba=bank.image(path)
            self.assertEqual((width,height),(2,2))
            self.assertEqual(list(zip(*[iter(rgba)]*4)),BASE)
            self.assertEqual(open_image.call_args.kwargs["formats"],["PNG"])
            self.assertEqual(bank.image(path),(width,height,rgba))
            open_image.assert_called_once()
        jpg=self.root/"boundary.jpg"
        with Image.open(io.BytesIO(valid)) as image:
            encoded=io.BytesIO()
            image.convert("RGB").save(encoded,format="JPEG",quality=95,subsampling=0)
        jpeg=encoded.getvalue()
        with Image.open(io.BytesIO(jpeg)) as image:expected=image.convert("RGBA").tobytes()
        bank=make_bank(jpeg,jpg)
        with patch.object(Image,"open",wraps=Image.open) as open_image:
            self.assertEqual(bank.image(jpg),(2,2,expected))
            self.assertEqual(open_image.call_args.kwargs["formats"],["JPEG"])
        invalid=[]
        for mode in ("P","LA"):
            encoded=io.BytesIO()
            image=Image.new(mode,(2,2))
            if mode=="P":image.putpalette([x for x in range(256) for _ in range(3)])
            image.save(encoded,format="PNG",bits=8)
            self.assertEqual(encoded.getvalue()[24],8)
            invalid.append((encoded.getvalue(),"precision/mode"))
        encoded=io.BytesIO()
        Image.new("RGB",(2,2)).save(encoded,format="PNG",transparency=(0,0,0))
        invalid.append((encoded.getvalue(),"tRNS"))
        encoded=io.BytesIO()
        metadata=PngInfo();metadata.add_text("comment","ordinary text")
        Image.new("RGB",(2,2)).save(encoded,format="PNG",pnginfo=metadata)
        invalid.append((encoded.getvalue(),"metadata"))
        invalid.append((jpeg,"signature"))
        for blob,error in invalid:
            with self.subTest(error=error):
                bank=make_bank(blob)
                with patch.object(Image,"open") as open_image:
                    with self.assertRaisesRegex(bridge.BridgeError,error):bank.image(path)
                    open_image.assert_not_called()
                self.assertEqual(bank.total_pixels,0)
                self.assertFalse(bank.decoded)
        bank=make_bank(valid)
        with patch("usd_texture_material.MAX_PIXELS",3),patch.object(Image,"open") as open_image:
            with self.assertRaisesRegex(bridge.BridgeError,"pixel budget"):bank.image(path)
            open_image.assert_not_called()
        self.assertEqual(bank.total_pixels,0)
        bank=make_bank(valid)
        bank.total_pixels=MAX_TOTAL_PIXELS-3
        with patch.object(Image,"open") as open_image:
            with self.assertRaisesRegex(bridge.BridgeError,"pixel budget"):bank.image(path)
            open_image.assert_not_called()
        self.assertEqual(bank.total_pixels,MAX_TOTAL_PIXELS-3)
        bank=make_bank(valid)
        path.write_bytes(valid+b"x")
        with patch.object(Image,"open") as open_image:
            with self.assertRaisesRegex(bridge.BridgeError,"snapshot identity"):bank.image(path)
            open_image.assert_not_called()
    def test_four_containers_and_dependency_identity(self):
        layer=Sdf.Layer.FindOrOpen(str(self.fixture/"stage_textured.usda"))
        for ext in (".usd",".usdc"):
            self.assertTrue(layer.Export(str(self.fixture/("stage_textured"+ext))))
        hashes=set()
        for ext in (".usda",".usd",".usdc",".usdz"):
            with self.subTest(ext=ext):
                dst=self.root/ext[1:]
                p=self.cli(self.fixture/("stage_textured"+ext),dst)
                self.assertEqual(p.returncode,0,p.stdout+p.stderr)
                m=json.loads((dst/"manifest.json").read_text())
                self.assertEqual(len(m["layer_dependencies"]),5)
                for item in m["layer_dependencies"]:
                    original=(self.fixture/item["file"]).read_bytes()
                    self.assertEqual((len(original),hashlib.sha256(original).hexdigest()),(item["bytes"],item["sha256"]))
                path=dst/m["frames"][0]["file"]
                hashes.add(m["frames"][0]["sha256"])
                self.verify_pixel_oracle(path)
        self.assertEqual(len(hashes),1)
    def test_unique_named_uv_alias(self):
        stage=self.fixture/"stage_textured.usda"
        stage.write_text(stage.read_text().replace("primvars:st","primvars:UVW"))
        look=self.fixture/"lib/look.usda"
        look.write_text(look.read_text().replace('varname = "st"','varname = "UVW"'))
        out=self.root/"UVW"
        result=self.cli(stage,out)
        self.assertEqual(result.returncode,0,result.stdout+result.stderr)
        self.verify_pixel_oracle(out/"frame-000000.glb")
    def test_jpeg_decode_pixel_oracle(self):
        base=self.fixture/"lib/images/base.png"
        jpg=base.with_suffix(".jpg")
        with Image.open(base) as pic:pic.convert("RGB").save(jpg,quality=95,subsampling=0)
        with Image.open(jpg) as pic:expected=list(pic.convert("RGBA").get_flattened_data())
        look=self.fixture/"lib/look.usda"
        look.write_text(look.read_text().replace("base.png","base.jpg"))
        out=self.root/"jpg"
        p=self.cli(self.fixture/"stage_textured.usda",out)
        self.assertEqual(p.returncode,0,p.stdout+p.stderr)
        self.verify_pixel_oracle(out/"frame-000000.glb",expected)
    def test_unsupported_image_graph_no_publish(self):
        look=self.fixture/"lib/look.usda"
        original=look.read_text()
        changes=(
          ('sourceColorSpace = "sRGB"','sourceColorSpace = "raw"'),
          ('sourceColorSpace = "raw"','sourceColorSpace = "sRGB"'),
          ('wrapT = "clamp"','wrapT = "mirror"'),
          ('varname = "st"','varname = "uv2"'),
          ('scale = (2, 2, 2, 1)','scale = (1, 1, 1, 1)'),
          ('images/base.png','../../outside.png'),
          ('images/base.png','images/nope.png'),
          ('/Look/mr.outputs:g','/Look/mr.outputs:rgb'),
          ('opacityThreshold = 0.5','opacityThreshold = 0'),
        )
        for i,(before,after) in enumerate(changes):
            with self.subTest(before=before):
                self.assertIn(before,original)
                look.write_text(original.replace(before,after,1))
                dst=self.root/("bad"+str(i))
                result=self.cli(self.fixture/"stage_textured.usda",dst)
                self.assertNotEqual(result.returncode,0,result.stdout+result.stderr)
                self.assertFalse(dst.exists())
    def test_mismatch_and_missing_uv_fail(self):
        image=self.fixture/"lib/images/mr.png"
        pic=Image.new("RGBA",(1,2),(1,2,3,4));pic.save(image)
        out=self.root/"mismatch"
        result=self.cli(self.fixture/"stage_textured.usda",out)
        self.assertNotEqual(result.returncode,0);self.assertFalse(out.exists())
        shutil.copyfile(FIX/"lib/images/mr.png",image)
        stage=self.fixture/"stage_textured.usda"
        raw=stage.read_text()
        self.assertIn("primvars:st",raw)
        stage.write_text(raw.replace("primvars:st","primvars:other"))
        result=self.cli(stage,self.root/"missinguv")
        self.assertNotEqual(result.returncode,0);self.assertFalse((self.root/"missinguv").exists())

if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--inspector",type=Path)
    args,remaining=p.parse_known_args()
    INSPECTOR=args.inspector
    unittest.main(argv=[sys.argv[0],*remaining])
