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

MAX_PIXELS=4*1024*1024
MAX_TOTAL_PIXELS=8*1024*1024
MAX_IMAGE_BYTES=8*1024*1024
MAX_GENERATED_BYTES=64*1024*1024

@dataclass(frozen=True)
class Map:
    width:int
    height:int
    rgba:bytes
    wrap:tuple
    channel:str
    uv:str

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
        r(target.suffix.lower() in {".png",".jpg",".jpeg"} and receipt["bytes"]<=MAX_IMAGE_BYTES,
          "unsupported image payload")
        blob=target.read_bytes()
        r(len(blob)==receipt["bytes"] and hashlib.sha256(blob).hexdigest()==receipt["sha256"],
          "image snapshot identity changed")
        try:
            from PIL import Image, __version__
        except ImportError as e:
            raise ValueError("textured USD requires optional pinned Pillow dependency") from e
        r(__version__=="13.0.0","Pillow version mismatch, require 13.0.0")
        expected="PNG" if target.suffix.lower()==".png" else "JPEG"
        with Image.open(io.BytesIO(blob),formats=[expected]) as img:
            width,height=img.size
            r(img.format==expected and img.mode in {"L","RGB","RGBA"} and
              getattr(img,"n_frames",1)==1 and 0<width*height<=MAX_PIXELS and max(width,height)<=4096,
              "unsupported image precision/mode/dimensions")
            r(not img.info.get("icc_profile") and not img.getexif(),"embedded ICC/EXIF image transforms unsupported")
            if expected=="PNG":
                r(blob[24]==8,"non-8-bit PNG unsupported")
                r("transparency" not in img.info,"PNG tRNS color-key transparency unsupported; use explicit RGBA")
            self.total_pixels+=width*height
            r(self.total_pixels<=MAX_TOTAL_PIXELS,"decoded texture aggregate budget exceeded")
            raw=img.convert("RGBA").tobytes()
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

    def texture(self,inp,semantic,UsdShade,time):
        r=self.require
        shader,channel=self.connection(inp,UsdShade,None)
        r(shader.GetIdAttr().Get()=="UsdUVTexture","only UsdUVTexture direct sampled input is supported")
        params=self.inputs(shader,{"file","st","sourceColorSpace","wrapS","wrapT","scale","bias","fallback"})
        r(all(k in params for k in ("file","st","sourceColorSpace","wrapS","wrapT")),"texture requires explicit file/st/colorspace/wrap")
        r(all(not v.HasConnectedSource() for k,v in params.items() if k!="st"),"unsupported nested UV texture input graph")
        # No approximation of arbitrary UV transformations or named UV sets.
        reader,port=self.connection(params["st"],UsdShade,"result")
        r(reader.GetIdAttr().Get()=="UsdPrimvarReader_float2","texture coordinates must come directly from st primvar reader")
        reader_params=self.inputs(reader,{"varname","fallback"})
        r("varname" in reader_params and all(not x.HasConnectedSource() for x in reader_params.values()),
          "only literal UV set names supported")
        uv_name=str(reader_params["varname"].Get(time))
        r(re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]{0,127}",uv_name) is not None,"unsupported UV set name")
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
        return Map(width,height,rgba,wrap,channel,uv_name)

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
        r(len({m.uv for m in maps.values()})<=1,"multiple UV set names in a material unsupported")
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
