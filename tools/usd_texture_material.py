"""Bounded OpenUSD Preview Surface image-map translation to glTF RGBA8.

All decoded images come from verified private snapshot receipts. USD samples
image bottom-left while glTF samples top-left; retain row order and invert UV V.
The tangent-space bitangent reverses with V, so invert normal green only.
Normal RGB output discards alpha; finite W scale/bias is immaterial.
"""
from pathlib import Path
from dataclasses import dataclass
import hashlib
import io
import math
import struct
import zlib
import re
from usd_composition import validate_image

MAX_PIXELS=4*1024*1024
MAX_TOTAL_PIXELS=8*1024*1024
MAX_IMAGE_BYTES=8*1024*1024
MAX_GENERATED_BYTES=64*1024*1024
MAX_UV_TRANSFORMS=8
IDENTITY_UV=(1.,0.,0.,1.,0.,0.)

@dataclass(frozen=True)
class Map:
    width:int
    height:int
    rgba:bytes
    wrap:tuple
    channel:str
    uv:str
    transform:tuple=IDENTITY_UV

def png(width,height,rgba):
    def chunk(tag,body):
        return struct.pack(">I",len(body))+tag+body+struct.pack(">I",zlib.crc32(tag+body)&0xffffffff)
    rows=b"".join(b"\0"+rgba[y*width*4:(y+1)*width*4] for y in range(height))
    return (b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",width,height,8,6,0,0,0))+
            chunk(b"IDAT",zlib.compress(rows,6))+chunk(b"IEND",b""))

class TextureBank:
    def __init__(self,root,receipts,require):
        self.require=require
        self.receipts={str((root/Path(r["file"])).resolve()):r for r in receipts}
        self.decoded={}
        self.total_pixels=0
        self.generated={}
        self.generated_size=0
        self.materials={}
        self.generated_pixels=0

    def image(self,path):
        r=self.require
        r(bool(path),"USD texture has no resolved staged path")
        target=Path(path).resolve()
        key=str(target)
        receipt=self.receipts.get(key)
        r(receipt is not None,"USD texture resolves outside verified snapshot")
        if key in self.decoded:
            return self.decoded[key]
        r(target.suffix.lower() in {".png",".jpg",".jpeg"} and 0<receipt["bytes"]<=MAX_IMAGE_BYTES,
          "unsupported image payload")
        # A changed staged file may be larger than its receipt. Never read an
        # unbounded replacement before discovering the identity mismatch.
        with target.open("rb") as stream:
            blob=stream.read(receipt["bytes"]+1)
        r(len(blob)==receipt["bytes"] and hashlib.sha256(blob).hexdigest()==receipt["sha256"],
          "image snapshot identity changed")
        # Independently validate the exact receipt bytes at the decoder boundary.
        # Apply the tighter material and remaining aggregate pixel limits before
        # any Pillow parser or PNG inflate, not just after Image.open. Refuse
        # unsupported PNG modes and color-key transparency at the same boundary.
        suffix=target.suffix.lower()
        dimensions=validate_image(blob,suffix,r,
                                  max_pixels=min(MAX_PIXELS,MAX_TOTAL_PIXELS-self.total_pixels),
                                  material=True)
        try:
            from PIL import Image, __version__
        except ImportError as e:
            raise ValueError("textured USD requires optional pinned Pillow dependency") from e
        r(__version__=="13.0.0","Pillow version mismatch, require 13.0.0")
        expected="PNG" if target.suffix.lower()==".png" else "JPEG"
        with Image.open(io.BytesIO(blob),formats=[expected]) as img:
            width,height=img.size
            r((width,height)==dimensions and img.format==expected and
              img.mode in ({"L","RGB","RGBA"} if expected=="PNG" else {"L","RGB"}) and
              getattr(img,"n_frames",1)==1 and 0<width*height<=MAX_PIXELS and max(width,height)<=4096,
              "unsupported image precision/mode/dimensions")
            r(not img.info.get("icc_profile") and not img.getexif(),"embedded ICC/EXIF image transforms unsupported")
            if expected=="PNG":
                r(blob[24]==8,"non-8-bit PNG unsupported")
                r("transparency" not in img.info,"PNG tRNS color-key transparency unsupported; use explicit RGBA")
            raw=img.convert("RGBA").tobytes()
            r(len(raw)==width*height*4,"decoded texture byte count mismatch")
        self.total_pixels+=width*height
        result=(width,height,raw)
        self.decoded[key]=result
        return result

    def connection(self,value,UsdShade,expected):
        r=self.require
        paths=value.GetRawConnectedSourcePaths()
        r(len(paths)==1,"texture connection must have exactly one authored source")
        result=value.GetConnectedSource()
        r(result is not None,"unresolved texture connection")
        source,name,kind=result
        r(kind==UsdShade.AttributeType.Output and (expected is None or str(name)==expected),
          "unsupported shader connection output")
        shader=UsdShade.Shader(source.GetPrim())
        r(shader and shader.GetIdAttr().Get() is not None,"unsupported shader source")
        return shader,str(name)

    def inputs(self,shader,allowed):
        r=self.require
        result={}
        for inp in shader.GetInputs():
            name=inp.GetBaseName()
            r(name in allowed,"unsupported shader parameter: "+str(name))
            r(not inp.GetAttr().GetTimeSamples(),"animated texture parameter unsupported")
            result[str(name)]=inp
        return result

    def coordinate_graph(self,inp,UsdShade,time,seen=()):
        """Resolve a bounded static affine chart, in USD's bottom-left space."""
        r=self.require
        shader,port=self.connection(inp,UsdShade,"result")
        path=str(shader.GetPath())
        r(path not in seen and len(seen)<=MAX_UV_TRANSFORMS,"cyclic/overdeep UV transform graph")
        kind=str(shader.GetIdAttr().Get())
        if kind=="UsdPrimvarReader_float2":
            params=self.inputs(shader,{"varname","fallback"})
            r("varname" in params and all(not x.GetRawConnectedSourcePaths() for x in params.values()),
              "only literal UV set names supported")
            uv_name=str(params["varname"].Get(time))
            r(re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]{0,127}",uv_name) is not None,"unsupported UV set name")
            return uv_name,IDENTITY_UV
        r(kind=="UsdTransform2d","texture coordinates must originate in a float2 primvar reader")
        r(len(seen)<MAX_UV_TRANSFORMS,"cyclic/overdeep UV transform graph")
        params=self.inputs(shader,{"in","scale","rotation","translation"})
        r("in" in params and all(not x.GetRawConnectedSourcePaths() for k,x in params.items() if k!="in"),
          "UV transform requires literal scale/rotation/translation and one connected input")
        def pair(key,default):
            v=params[key].Get(time) if key in params else default
            r(v is not None and len(v)==2,"invalid UV transform "+key)
            v=tuple(float(x) for x in v)
            r(all(math.isfinite(x) and abs(x)<=1e6 for x in v),"invalid UV transform "+key)
            return v
        sx,sy=pair("scale",(1.,1.));tx,ty=pair("translation",(0.,0.))
        angle=float(params["rotation"].Get(time)) if "rotation" in params else 0.
        r(math.isfinite(angle) and abs(angle)<=360000 and abs(sx)>1e-8 and abs(sy)>1e-8,
          "invalid or singular UV transform")
        # Use exact quarter-turn values to avoid cross-platform near-zero
        # floating residue; otherwise the specification uses CCW degrees.
        angle=angle%360
        if angle%90==0:
            co,si=((1.,0.),(0.,1.),(-1.,0.),(0.,-1.))[int(angle//90)]
        else:
            co,si=math.cos(math.radians(angle)),math.sin(math.radians(angle))
        name,(a,b,c,d,e,f)=self.coordinate_graph(params["in"],UsdShade,time,seen+(path,))
        aa,bb,cc,dd=co*sx,-si*sy,si*sx,co*sy
        transform=(aa*a+bb*c,aa*b+bb*d,cc*a+dd*c,cc*b+dd*d,aa*e+bb*f+tx,cc*e+dd*f+ty)
        r(all(math.isfinite(x) and abs(x)<=1e6 for x in transform) and
          abs(transform[0]*transform[3]-transform[1]*transform[2])>1e-12,
          "UV transform composition exceeds finite nonsingular budget")
        return name,transform

    def texture(self,inp,semantic,UsdShade,time):
        r=self.require
        shader,channel=self.connection(inp,UsdShade,None)
        r(shader.GetIdAttr().Get()=="UsdUVTexture","only UsdUVTexture direct sampled input is supported")
        params=self.inputs(shader,{"file","st","sourceColorSpace","wrapS","wrapT","scale","bias","fallback"})
        r(all(k in params for k in ("file","st","sourceColorSpace","wrapS","wrapT")),"texture requires explicit file/st/colorspace/wrap")
        r(all(not v.GetRawConnectedSourcePaths() for k,v in params.items() if k!="st"),"unsupported nested UV texture input graph")
        uv_name,transform=self.coordinate_graph(params["st"],UsdShade,time)
        if semantic=="normal":
            # The current runtime owns one tangent chart. Translation and
            # positive axis-aligned scaling preserve its tangent directions
            # and handedness; rotation, shear, reflection are deliberately
            # excluded until transformed normal-map tangent parity is proven.
            a,b,c,d,_,_=transform
            r(a>0 and d>0 and b==0 and c==0,"normal-map UV transform must preserve tangent axes")
        file=params["file"].Get(time)
        r(file is not None and hasattr(file,"resolvedPath"),"invalid USD file input")
        width,height,rgba=self.image(file.resolvedPath)
        wrap=tuple(str(params[k].Get(time)) for k in ("wrapS","wrapT"))
        r(all(x in {"repeat","clamp"} for x in wrap),"texture wrap mode must be repeat or clamp")
        space=str(params["sourceColorSpace"].Get(time))
        color=semantic in {"diffuseColor","emissiveColor"}
        r(space==("sRGB" if color else "raw"),"incompatible explicit texture color space for "+semantic)
        r(channel=="rgb" if color or semantic=="normal" else channel in {"r","g","b","a"},"invalid texture channel")
        def param(k,default):
            value=params[k].Get(time) if k in params else default
            r(value is not None and len(value)==4,"invalid texture scale/bias")
            n=tuple(float(v) for v in value)
            r(all(math.isfinite(v) for v in n),"nonfinite texture scale/bias")
            return n
        scale=param("scale",(1,1,1,1));bias=param("bias",(0,0,0,0))
        if semantic=="normal":
            r(scale[:3]==(2,2,2) and bias[:3]==(-1,-1,-1),
              "normal texture requires explicit USD RGB scale/bias decode")
        else:
            r(scale==(1,1,1,1) and bias==(0,0,0,0),"nonidentity texture scale/bias unsupported")
        return Map(width,height,rgba,wrap,channel,uv_name,transform)

    def encode(self,rgba,w,h,wrap):
        key=(hashlib.sha256(rgba).digest(),w,h,wrap)
        if key not in self.generated:
            self.generated_pixels+=w*h
            self.require(self.generated_pixels<=16*1024*1024,"generated texture pixel-work budget exceeded")
            encoded=png(w,h,rgba)
            self.generated_size+=len(encoded)
            self.require(self.generated_size<=MAX_GENERATED_BYTES,"generated texture budget exceeded")
            self.generated[key]=(encoded,wrap)
        return self.generated[key]

    def make_maps(self,maps,values):
        r=self.require
        textures={}
        r(len({(m.uv,m.transform) for m in maps.values()})<=1,"multiple effective UV charts/transforms in one material unsupported")
        def common(keys):
            selected=[maps[k] for k in keys if k in maps]
            if not selected:return None
            first=selected[0]
            r(all((x.width,x.height,x.wrap)==(first.width,first.height,first.wrap) for x in selected),
              "packed texture maps require matching dimensions and wrap")
            return first
        def scalar(key,pixel,default=255):
            if key not in maps:return default
            m=maps[key]
            return m.rgba[pixel+"rgba".index(m.channel)]
        pair=common(("diffuseColor","opacity"))
        if pair:
            out=bytearray(pair.width*pair.height*4)
            for i in range(0,len(out),4):
                out[i:i+3]=maps["diffuseColor"].rgba[i:i+3] if "diffuseColor" in maps else b"\xff\xff\xff"
                out[i+3]=scalar("opacity",i)
            textures["baseColorTexture"]=self.encode(bytes(out),pair.width,pair.height,pair.wrap)
            if "diffuseColor" in maps:values["diffuseColor"]=(1.,1.,1.)
            if "opacity" in maps:values["opacity"]=1.
        pair=common(("metallic","roughness"))
        if pair:
            out=bytearray(pair.width*pair.height*4)
            for i in range(0,len(out),4):
                out[i:i+4]=bytes((255,scalar("roughness",i),scalar("metallic",i),255))
            textures["metallicRoughnessTexture"]=self.encode(bytes(out),pair.width,pair.height,pair.wrap)
            for name in ("metallic","roughness"):
                if name in maps:values[name]=1.
        if "normal" in maps:
            m=maps["normal"]; out=bytearray(m.rgba)
            for i in range(0,len(out),4):
                out[i+1]=255-out[i+1]
                out[i+3]=255
            textures["normalTexture"]=self.encode(bytes(out),m.width,m.height,m.wrap)
        if "emissiveColor" in maps:
            m=maps["emissiveColor"]; out=bytearray(m.rgba)
            out[3::4]=b"\xff"*(len(out)//4)
            textures["emissiveTexture"]=self.encode(bytes(out),m.width,m.height,m.wrap)
            values["emissiveColor"]=(1.,1.,1.)
        return textures
