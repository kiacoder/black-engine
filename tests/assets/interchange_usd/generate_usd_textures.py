"""Original CC0 asymmetric PBR texture fixture authored with official SDK."""
from pathlib import Path
import argparse
from pxr import Sdf, Usd, UsdGeom, UsdShade, UsdUtils, Gf
from PIL import Image

BASE=[(32,64,96,12),(128,160,192,34),(224,96,32,56),(10,240,100,78)]
MR=[(11,22,33,44),(55,66,77,88),(99,111,123,135),(147,159,171,183)]
NORMAL=[(130,190,230,255),(90,80,240,255),(210,110,220,255),(80,210,210,255)]

def build(out):
    out.mkdir(parents=True,exist_ok=True)
    imgs=out/"lib/images"
    imgs.mkdir(parents=True,exist_ok=True)
    for name,pixels in (("base",BASE),("mr",MR),("normal",NORMAL)):
        image=Image.new("RGBA",(2,2))
        image.putdata(pixels)
        image.save(imgs/(name+".png"))
    look=Usd.Stage.CreateNew(str(out/"lib/look.usda"))
    mat=UsdShade.Material.Define(look,"/Look")
    surface=UsdShade.Shader.Define(look,"/Look/Surface")
    surface.CreateIdAttr("UsdPreviewSurface")
    mat.CreateSurfaceOutput().ConnectToSource(surface.ConnectableAPI(),"surface")
    surface.CreateInput("opacityThreshold",Sdf.ValueTypeNames.Float).Set(.5)
    reader=UsdShade.Shader.Define(look,"/Look/Reader")
    reader.CreateIdAttr("UsdPrimvarReader_float2")
    reader.CreateInput("varname",Sdf.ValueTypeNames.Token).Set("st")
    reader.CreateOutput("result",Sdf.ValueTypeNames.Float2)
    def texture(name,space,wrap,normal=False):
        tex=UsdShade.Shader.Define(look,"/Look/"+name)
        tex.CreateIdAttr("UsdUVTexture")
        tex.CreateInput("file",Sdf.ValueTypeNames.Asset).Set(Sdf.AssetPath("./images/"+name+".png"))
        tex.CreateInput("sourceColorSpace",Sdf.ValueTypeNames.Token).Set(space)
        tex.CreateInput("wrapS",Sdf.ValueTypeNames.Token).Set(wrap[0])
        tex.CreateInput("wrapT",Sdf.ValueTypeNames.Token).Set(wrap[1])
        tex.CreateInput("st",Sdf.ValueTypeNames.Float2).ConnectToSource(reader.ConnectableAPI(),"result")
        if normal:
            tex.CreateInput("scale",Sdf.ValueTypeNames.Float4).Set(Gf.Vec4f(2,2,2,1))
            tex.CreateInput("bias",Sdf.ValueTypeNames.Float4).Set(Gf.Vec4f(-1,-1,-1,0))
        tex.CreateOutput("rgb",Sdf.ValueTypeNames.Float3)
        for channel in "rgba":
            tex.CreateOutput(channel,Sdf.ValueTypeNames.Float)
        return tex
    base=texture("base","sRGB",("repeat","clamp"))
    mr=texture("mr","raw",("repeat","clamp"))
    normal=texture("normal","raw",("clamp","repeat"),True)
    for attr,node,port,typ in (("diffuseColor",base,"rgb",Sdf.ValueTypeNames.Color3f),
                              ("emissiveColor",base,"rgb",Sdf.ValueTypeNames.Color3f),
                              ("roughness",mr,"g",Sdf.ValueTypeNames.Float),
                              ("metallic",mr,"b",Sdf.ValueTypeNames.Float),
                              ("opacity",mr,"a",Sdf.ValueTypeNames.Float),
                              ("normal",normal,"rgb",Sdf.ValueTypeNames.Normal3f)):
        surface.CreateInput(attr,typ).ConnectToSource(node.ConnectableAPI(),port)
    look.GetRootLayer().Save()

    stage=Usd.Stage.CreateNew(str(out/"stage_textured.usda"))
    stage.GetRootLayer().subLayerPaths=["./lib/look.usda"]
    UsdGeom.SetStageUpAxis(stage,UsdGeom.Tokens.y)
    UsdGeom.SetStageMetersPerUnit(stage,1.)
    mesh=UsdGeom.Mesh.Define(stage,"/Panel")
    mesh.CreateSubdivisionSchemeAttr("none")
    mesh.CreatePointsAttr([(0.,0.,0.),(1.,0.,0.),(1.,0.,-1.),(0.,0.,-1.)])
    mesh.CreateFaceVertexCountsAttr([4])
    mesh.CreateFaceVertexIndicesAttr([0,1,2,3])
    uv=UsdGeom.PrimvarsAPI(mesh).CreatePrimvar("st",Sdf.ValueTypeNames.TexCoord2fArray,"faceVarying")
    uv.Set([(0.,0.),(1.,0.),(1.,1.),(0.,1.)])
    UsdShade.MaterialBindingAPI.Apply(mesh.GetPrim()).Bind(UsdShade.Material.Get(stage,"/Look"))
    stage.GetRootLayer().Save()
    if not UsdUtils.CreateNewUsdzPackage(Sdf.AssetPath(str(out.resolve()/"stage_textured.usda")),str(out.resolve()/"stage_textured.usdz")):
        raise RuntimeError("USDZ SDK packaging failed")
    return stage

if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--out",type=Path,required=True)
    build(p.parse_args().out)
