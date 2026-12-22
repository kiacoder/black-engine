"""Native Sdf snapshot texture confinement tests, independent of material lowering."""
from pathlib import Path
import hashlib
import shutil
import struct
import sys
import tempfile
import unittest
import zipfile
import zlib

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"tools"))
from usd_composition import stage_snapshot,validate_image,portable_relative,DEPENDENCY_SUFFIXES,MAX_IMAGE_PIXELS,MAX_TOTAL_IMAGE_PIXELS
from usd_import_bridge import require,is_link,recognized_header,BridgeError
from pxr import Sdf,Usd

def chunk(tag,payload):
    return struct.pack(">I",len(payload))+tag+payload+struct.pack(">I",zlib.crc32(payload,zlib.crc32(tag)))

def png(w=2,h=2,compressed=None,filter_byte=0):
    if compressed is None:
        compressed=zlib.compress((bytes([filter_byte])+b"\x80\x40\x20\xff"*w)*h)
    return (b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",w,h,8,6,0,0,0))+
            chunk(b"IDAT",compressed)+chunk(b"IEND",b""))

def pack(path,files):
    """Build stored ZIP with USDZ's 64-byte data alignment, preserving bytes."""
    with zipfile.ZipFile(path,"w",compression=zipfile.ZIP_STORED) as z:
        for name,data in files:
            info=zipfile.ZipInfo(name)
            n=(-((z.fp.tell()+30+len(name.encode("ascii"))+4)%64))%64
            info.extra=struct.pack("<HH",0x1986,n)+b"\0"*n
            info.compress_type=zipfile.ZIP_STORED
            z.writestr(info,data)

def authored_paths(layer,Sdf):
    # Test the snapshot's contract independently from bridge material policy
    # by enumerating Sdf asset attributes in all authored layer specs.
    paths=list(layer.subLayerPaths)
    count=0
    def visit(path):
        nonlocal count
        count+=1
        spec=layer.GetObjectAtPath(path)
        if isinstance(spec,Sdf.AttributeSpec) and str(spec.typeName)=="asset":
            if spec.default:
                paths.append(spec.default.path)
    layer.Traverse(Sdf.Path.absoluteRootPath,visit)
    return paths,count

ROOT_LAYER='''#usda 1.0
( subLayers = [@./nested/layer.usda@] )
'''
CHILD='''#usda 1.0
def Shader "Textures" (
    variants = { string pick = "one" }
    prepend variantSets = "pick"
)
{
    asset inputs:file = @./textures/selected.png@
    variantSet "pick" = {
        "one" {
            asset inputs:inactive = @./textures/selected.png@
        }
        "two" {
            asset inputs:inactive = @./textures/inactive.jpg@
        }
    }
}
'''

class SnapshotTextureTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory()
        self.base=Path(self.temp.name)
        self.root=self.base/"root.usda"
        self.root.write_text(ROOT_LAYER,encoding="utf-8")
        self.child=self.base/"nested/layer.usda"
        self.child.parent.mkdir()
        self.child.write_text(CHILD,encoding="utf-8")
        self.selected=self.child.parent/"textures/selected.png"
        self.selected.parent.mkdir()
        self.selected.write_bytes(png())
        self.inactive=self.selected.parent/"inactive.jpg"
        shutil.copyfile(ROOT/"tests/assets/jpeg/baseline.jpg",self.inactive)
    def tearDown(self):
        self.temp.cleanup()
    def snapshot(self,path=None,inspect=authored_paths):
        return stage_snapshot(path or self.root,Sdf,require,is_link,recognized_header,inspect)
    def members(self):
        return [(p.relative_to(self.base).as_posix(),p.read_bytes())
                for p in (self.root,self.child,self.selected,self.inactive)]
    def test_exact_local_and_usdz_closure(self):
        package=self.base/"scene.usdz"
        pack(package,self.members())
        for source in (self.root,package):
            with self.subTest(source=source.name),self.snapshot(source) as (root,receipts,verify):
                self.assertEqual(root.name,"root.usda")
                self.assertNotEqual(root.parent,self.base)
                expected=dict(self.members())
                self.assertEqual({r["file"] for r in receipts},set(expected))
                for r in receipts:
                    data=(root.parent/r["file"]).read_bytes()
                    self.assertEqual(data,expected[r["file"]])
                    self.assertEqual(r["sha256"],hashlib.sha256(data).hexdigest())
                    self.assertEqual(r["bytes"],len(data))
                stage=Usd.Stage.Open(str(root))
                attr=stage.GetPrimAtPath("/Textures").GetAttribute("inputs:file")
                resolved=Path(attr.Get().resolvedPath).resolve()
                self.assertEqual(resolved,(root.parent/"nested/textures/selected.png").resolve())
                verify()
            self.assertFalse(root.parent.exists())
    def test_inactive_missing_unsafe_and_changed(self):
        self.inactive.unlink()
        with self.assertRaisesRegex(BridgeError,"missing"):
            with self.snapshot(): pass
        shutil.copyfile(ROOT/"tests/assets/jpeg/baseline.jpg",self.inactive)
        for bad in ("../outside.jpg","C:/outside.jpg","https://example.invalid/a.jpg","./textures/CON.jpg","./textures/inactive.jpg:secret"):
            self.child.write_text(CHILD.replace("./textures/inactive.jpg",bad),encoding="utf-8")
            with self.subTest(bad=bad),self.assertRaises(BridgeError):
                with self.snapshot(): pass
        self.child.write_text(CHILD,encoding="utf-8")
        with self.snapshot() as (_,_,verify):
            self.selected.write_bytes(png(1,1))
            with self.assertRaisesRegex(BridgeError,"changed"):
                verify()
    def test_package_closure_alias_and_trailing(self):
        for suffix,extra in (("unreferenced",[("unused.png",png())]),("case",[("nested/textures/SELECTED.png",png())]),
                             ("dircase",[("Nested/other.png",png())]),("duplicate",[("nested/textures/selected.png",png())]),
                             ("prefix",[("nested/layer.usda/other.png",png())])):
            package=self.base/(suffix+".usdz")
            with self.subTest(suffix=suffix):
                pack(package,self.members()+extra)
                with self.assertRaises(BridgeError):
                    with self.snapshot(package): pass
        package=self.base/"missing.usdz"
        pack(package,self.members()[:-1])
        with self.assertRaisesRegex(BridgeError,"not present"):
            with self.snapshot(package): pass
    def test_image_encoding_and_budget(self):
        self.assertEqual(validate_image(png(),".png",require),(2,2))
        for name in ("baseline.jpg","gray.jpg","progressive.jpg"):
            data=(ROOT/"tests/assets/jpeg"/name).read_bytes()
            self.assertTrue(all(x>0 for x in validate_image(data,".jpg",require)))
            for invalid in (data[:-2],data+b"x"):
                with self.assertRaises(BridgeError):
                    validate_image(invalid,".jpg",require)
        for invalid in (png(4097,1,b""),png(compressed=b"bad"),png(filter_byte=5),
                        png()+b"x",png()[:-1],png(compressed=zlib.compress(b"x"*1000)),
                        png()[:-5]+b"z"+png()[-4:]):
            with self.assertRaises(BridgeError):
                validate_image(invalid,".png",require)
        with self.assertRaises(BridgeError):
            validate_image(b"bad",".png",require)
        with self.assertRaises(BridgeError):
            validate_image(b"bad",".jpg",require)
        self.assertGreaterEqual(MAX_TOTAL_IMAGE_PIXELS,MAX_IMAGE_PIXELS)


    def test_actual_bridge_texture_receipts_and_refusals(self):
        import json
        import subprocess
        fixture=self.base/"actual"
        shutil.copytree(ROOT/"tests/assets/interchange_usd/textures",fixture)
        def run(src,name,success=False):
            out=self.base/name
            p=subprocess.run([sys.executable,str(ROOT/"tools/usd_import_bridge.py"),str(src),"--output",str(out)],
                             capture_output=True,text=True,timeout=30)
            if success:
                self.assertEqual(p.returncode,0,p.stdout+p.stderr)
                return json.loads((out/"manifest.json").read_text())
            self.assertNotEqual(p.returncode,0,p.stdout+p.stderr)
            self.assertFalse(out.exists(),"rejected asset published output")
            return p.stderr+p.stdout
        layers={}
        for ext in (".usda",".usdz"):
            src=fixture/("stage_textured"+ext)
            receipt=run(src,"actual-"+ext,True)
            records=receipt["layer_dependencies"]
            self.assertEqual(len(records),5)
            for rec in records:
                if ext==".usda":
                    data=(fixture/rec["file"]).read_bytes()
                else:
                    with zipfile.ZipFile(src) as z:
                        data=z.read(rec["file"])
                self.assertEqual(len(data),rec["bytes"])
                self.assertEqual(hashlib.sha256(data).hexdigest(),rec["sha256"])
            layers[ext]=receipt["frames"][0]["sha256"]
        self.assertEqual(layers[".usda"],layers[".usdz"])
        src=fixture/"stage_textured.usda"
        layer=fixture/"lib/look.usda"
        original=layer.read_text()
        image=fixture/"lib/images/base.png"
        original_image=image.read_bytes()
        for i,bad in enumerate(("../images/base.png","/tmp/base.png","https://example.invalid/a.png",
                                "./images/missing.png","./images/base.png:stream","./images/base.usda")):
            layer.write_text(original.replace("./images/base.png",bad))
            self.assertTrue(run(src,"reject-path-"+str(i)))
        layer.write_text(original)
        # Bare relative numeric directory is a real USD authoring pattern,
        # e.g. 0/roughness.png. Validate actual SDK path resolution, not just regex.
        numeric=fixture/"lib/0/roughness.png"
        numeric.parent.mkdir()
        numeric.write_bytes(original_image)
        layer.write_text(original.replace("./images/base.png","0/roughness.png"))
        numeric_manifest=run(src,"numeric-relative",True)
        self.assertIn("lib/0/roughness.png",{r["file"] for r in numeric_manifest["layer_dependencies"]})
        layer.write_text(original)
        # Native PNG header dimensions checked prior to SDK material consumption.
        image.write_bytes(png(4097,1,b""))
        self.assertIn("dimension",run(src,"reject-large"))
        image.write_bytes(original_image[:-1])
        self.assertIn("PNG",run(src,"reject-truncated"))
        image.write_bytes(original_image)
        variant=original.replace('def Shader "base"\n    {','''def Shader "base" (
        variants = { string pick = "good" }
        prepend variantSets = "pick"
    )
    {''',1).replace('    }\n\n    def Shader "mr"','''        variantSet "pick" = {
            "good" {
                asset inputs:file = @./images/base.png@
            }
            "bad" {
                asset inputs:file = @../forbidden.png@
            }
        }
    }

    def Shader "mr"''',1)
        self.assertIn('variantSet "pick"',variant)
        layer.write_text(variant)
        self.assertIn("unsafe",run(src,"reject-inactive-variant"))
        layer.write_text(original)
        pkg=fixture/"extra.usdz"
        with zipfile.ZipFile(fixture/"stage_textured.usdz") as z:
            files=[(n,z.read(n)) for n in z.namelist()]
        pack(pkg,files+[("unused.png",png())])
        self.assertIn("unreferenced",run(pkg,"reject-unused-package"))
    def test_aggregate_texture_pixels(self):
        # Three valid 4096-square 8-bit grayscale textures exceed total pixel
        # budget, although each individual source is small compressed.
        w=h=4096
        data=(b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",w,h,8,0,0,0,0))+
              chunk(b"IDAT",zlib.compress(bytes((w+1)*h)))+chunk(b"IEND",b""))
        self.root.write_text('#usda 1.0\n'+'\n'.join(
            f'def Shader "Image{i}" {{\n asset inputs:file = @./image{i}.png@\n}}'
            for i in range(3)),encoding="utf-8")
        for i in range(3):
            (self.base/f"image{i}.png").write_bytes(data)
        with self.assertRaisesRegex(BridgeError,"aggregate texture pixel"):
            with self.snapshot(): pass


    def test_metadata_preflight_refusal(self):
        self.assertEqual(portable_relative("0/roughness.png",require,DEPENDENCY_SUFFIXES).as_posix(),"0/roughness.png")
        for kind,payload in ((b"iCCP",b"name\0\0"+zlib.compress(b"x"*10000)),
                             (b"zTXt",b"name\0\0"+zlib.compress(b"x"*10000)),
                             (b"iTXt",b"key\0\x01\0\0\0"+zlib.compress(b"x"*10000)),
                             (b"eXIf",b"Exif"),(b"tEXt",b"key\0value")):
            data=png()
            with self.subTest(kind=kind),self.assertRaisesRegex(BridgeError,"metadata"):
                validate_image(data[:33]+chunk(kind,payload)+data[33:],".png",require)
        data=(ROOT/"tests/assets/jpeg/baseline.jpg").read_bytes()
        for marker,payload in ((0xe1,b"Exif\0\0x"),(0xe2,b"ICC_PROFILE\0x"),
                               (0xed,b"Photoshop x"),(0xfe,b"comment")):
            segment=bytes([0xff,marker])+struct.pack(">H",len(payload)+2)+payload
            with self.subTest(marker=marker),self.assertRaisesRegex(BridgeError,"metadata"):
                validate_image(data[:2]+segment+data[2:],".jpg",require)

    def test_eager_payload_and_layer_offsets_actual_cli(self):
        import json
        import subprocess
        import math
        from usd_import_bridge_tests import poses,bounds
        scene=self.base/"time-root.usda"
        offset=self.base/"offset.usda"
        child=self.base/"nested/animated.usda"
        scene.write_text('''#usda 1.0
(
  metersPerUnit = 1
  upAxis = "Y"
  timeCodesPerSecond = 24
  subLayers = [@./offset.usda@ (offset = 5; scale = 2)]
)
''')
        layer='''#usda 1.0
( timeCodesPerSecond = 24 )
def Mesh "Payload" (
  prepend payload = @./nested/animated.usda@</Model> (offset = 10; scale = 3)
)
{
}
def Mesh "Reference" (
  prepend references = @./nested/animated.usda@</Model> (offset = 2; scale = 4)
)
{
}
'''
        offset.write_text(layer)
        child.write_text('''#usda 1.0
( timeCodesPerSecond = 24 )
def Mesh "Model"
{
 int[] faceVertexCounts = [3]
 int[] faceVertexIndices = [0,1,2]
 point3f[] points.timeSamples = {
   1: [(0,0,0),(1,0,0),(0,0,-1)],
   2: [(2,0,0),(3,0,0),(2,0,-1)]
 }
 uniform token subdivisionScheme = "none"
}
''')
        def run(src,name,success=False):
            out=self.base/name
            p=subprocess.run([sys.executable,str(ROOT/"tools/usd_import_bridge.py"),str(src),"--all-samples","--output",str(out)],
                             capture_output=True,text=True,timeout=30)
            if success:
                self.assertEqual(p.returncode,0,p.stdout+p.stderr)
                return out,json.loads((out/"manifest.json").read_text())
            self.assertNotEqual(p.returncode,0,p.stdout+p.stderr)
            self.assertFalse(out.exists())
            return p.stderr+p.stdout
        package=self.base/"time.usdz"
        pack(package,[(p.relative_to(self.base).as_posix(),p.read_bytes()) for p in (scene,offset,child)])
        hashes=[]
        for src in (scene,package):
            out,meta=run(src,"time-out-"+src.suffix,True)
            self.assertEqual(len(meta["layer_dependencies"]),3)
            self.assertEqual(len(meta["frames"]),4)
            self.assertEqual([frame["time_code"] for frame in meta["frames"]],[17,25,31,37])
            for i,frame in enumerate(meta["frames"]):
                self.assertTrue(math.isclose(frame["seconds"],[17,25,31,37][i]/24))
                decoded=poses(out/frame["file"])
                self.assertEqual(set(decoded),{"/Payload","/Reference"})
                for part,motion in (("/Payload",[0,0,0,2]),("/Reference",[0,2,2,2])):
                    self.assertEqual(bounds(decoded[part]["POSITION"]),
                                     ((float(motion[i]),0.,-1.),(float(motion[i]+1),0.,0.)))
            hashes.append([f["sha256"] for f in meta["frames"]])
        self.assertEqual(hashes[0],hashes[1])
        for i,bad in enumerate(("../outside.usda","/tmp/outside.usda","https://example.invalid/x.usda",
                                "./nested/missing.usda","./offset.usda")):
            offset.write_text(layer.replace("./nested/animated.usda",bad,1))
            self.assertTrue(run(scene,"payload-bad-"+str(i)))
        offset.write_text(layer.replace("</Model>","</Unknown>",1))
        self.assertIn("composition",run(scene,"payload-target"))
        offset.write_text(layer.replace("scale = 3","scale = 0",1))
        self.assertIn("offset",run(scene,"payload-zero-offset"))

if __name__=="__main__":
    unittest.main()
