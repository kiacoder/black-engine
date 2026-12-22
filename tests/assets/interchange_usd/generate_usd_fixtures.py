"""Original independently authored OpenUSD SDK regression stages, CC0."""
from pathlib import Path
import argparse
from pxr import Sdf, Usd, UsdGeom, UsdShade, UsdUtils, Gf

def build(path, animated):
    stage=Usd.Stage.CreateNew(str(path))
    UsdGeom.SetStageUpAxis(stage,UsdGeom.Tokens.z)
    UsdGeom.SetStageMetersPerUnit(stage,.01)
    stage.SetTimeCodesPerSecond(24)
    root=UsdGeom.Xform.Define(stage,"/World")
    stage.SetDefaultPrim(root.GetPrim())
    translation=root.AddTranslateOp()
    translation.Set(Gf.Vec3d(100,200,300))
    if animated:
        stage.SetStartTimeCode(-2)
        stage.SetEndTimeCode(13)
        translation.Set(Gf.Vec3d(100,200,300),-2)
        translation.Set(Gf.Vec3d(200,200,300),1)
        translation.Set(Gf.Vec3d(400,200,300),13)
    # Concave five-corner mesh, mirrored world transform and indexed corner UV.
    a=UsdGeom.Mesh.Define(stage,"/World/Concave")
    a.CreateSubdivisionSchemeAttr("none")
    a.AddScaleOp().Set(Gf.Vec3f(-1,1,1))
    a.CreatePointsAttr([(0,0,0),(100,0,0),(100,100,0),(50,50,0),(0,100,0)])
    a.CreateFaceVertexCountsAttr([5])
    a.CreateFaceVertexIndicesAttr([0,1,2,3,4])
    uv=UsdGeom.PrimvarsAPI(a).CreatePrimvar("st",Sdf.ValueTypeNames.TexCoord2fArray,"faceVarying")
    uv.Set([(0.,0.),(1.,0.),(1.,1.),(.5,.5),(0.,1.)])
    uv.SetIndices([0,1,2,3,4])
    a.CreateDisplayColorAttr([(0.2,0.3,0.4)])
    a.GetDisplayColorPrimvar().SetInterpolation("constant")
    # Two distinct triangles, one material bound at ancestor and one subset.
    b=UsdGeom.Mesh.Define(stage,"/World/Panel")
    b.AddTranslateOp().Set(Gf.Vec3d(0,200,0))
    b.CreateSubdivisionSchemeAttr("none")
    pts=[(0,0,0),(100,0,0),(100,100,0),(0,100,0)]
    points=b.CreatePointsAttr(pts)
    if animated:
        points.Set(pts,1)
        points.Set([(x,y,50) for x,y,z in pts],13)
    b.CreateFaceVertexCountsAttr([3,3])
    b.CreateFaceVertexIndicesAttr([0,1,2,0,2,3])
    b.CreateNormalsAttr([(0,0,1),(0,0,1)])
    b.SetNormalsInterpolation("uniform")
    stage.DefinePrim("/Looks","Scope")
    def make_mat(name,color,rough):
        mat=UsdShade.Material.Define(stage,f"/Looks/{name}")
        shader=UsdShade.Shader.Define(stage,f"/Looks/{name}/Preview")
        shader.CreateIdAttr("UsdPreviewSurface")
        shader.CreateInput("diffuseColor",Sdf.ValueTypeNames.Color3f).Set(Gf.Vec3f(*color))
        shader.CreateInput("roughness",Sdf.ValueTypeNames.Float).Set(rough)
        shader.CreateInput("metallic",Sdf.ValueTypeNames.Float).Set(.25)
        mat.CreateSurfaceOutput().ConnectToSource(shader.ConnectableAPI(),"surface")
        return mat
    red=make_mat("Red",(.7,.1,.2),.4)
    blue=make_mat("Blue",(.1,.2,.9),.8)
    UsdShade.MaterialBindingAPI.Apply(root.GetPrim()).Bind(red)
    binding=UsdShade.MaterialBindingAPI.Apply(b.GetPrim())
    subset=binding.CreateMaterialBindSubset("BlueFaces",[1])
    UsdShade.MaterialBindingAPI.Apply(subset.GetPrim()).Bind(blue)
    stage.GetRootLayer().Save()
    return stage

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--out",type=Path,default=Path(__file__).parent)
    args=parser.parse_args();d=args.out;d.mkdir(parents=True,exist_ok=True)
    for name,animated in (("stage_static",False),("stage_animated",True)):
        source=d/(name+".usda")
        stage=build(source,animated)
        for suffix in (".usd",".usdc"):
            assert stage.GetRootLayer().Export(str(d/(name+suffix)))
        assert UsdUtils.CreateNewUsdzPackage(Sdf.AssetPath(str(source.resolve())),str(d/(name+".usdz")))
if __name__=="__main__":
    main()
