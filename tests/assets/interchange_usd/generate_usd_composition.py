"""Authored bounded multi-layer USD regression stages. Original CC0."""
from pathlib import Path
import argparse
from pxr import Sdf, Usd, UsdGeom, UsdUtils, Gf

def build(out):
    out.mkdir(parents=True,exist_ok=True)
    (out/"models").mkdir(exist_ok=True)
    child=Usd.Stage.CreateNew(str(out/"models/triangle.usda"))
    mesh=UsdGeom.Mesh.Define(child,"/Model")
    mesh.CreateSubdivisionSchemeAttr("none")
    mesh.CreatePointsAttr([(0.,0.,0.),(1.,0.,0.),(0.,0.,1.)])
    mesh.CreateFaceVertexCountsAttr([3])
    mesh.CreateFaceVertexIndicesAttr([0,2,1])
    child.GetRootLayer().Save()

    base=Usd.Stage.CreateNew(str(out/"base.usda"))
    root=UsdGeom.Xform.Define(base,"/Root")
    tr=root.AddTranslateOp()
    tr.Set(Gf.Vec3d(1,0,0))
    copied=base.DefinePrim("/Root/Copy")
    copied.GetReferences().AddReference("./models/triangle.usda","/Model")
    vs=root.GetPrim().GetVariantSets().AddVariantSet("size")
    for choice,scale in (("small",1.),("large",2.)):
        vs.AddVariant(choice)
        vs.SetVariantSelection(choice)
        with vs.GetVariantEditContext():
            t=UsdGeom.Xformable(copied).AddScaleOp()
            t.Set(Gf.Vec3f(scale,scale,scale))
    vs.SetVariantSelection("small")
    base.GetRootLayer().Save()

    rootstage=Usd.Stage.CreateNew(str(out/"composed.usda"))
    rootstage.GetRootLayer().subLayerPaths=["./base.usda"]
    UsdGeom.SetStageUpAxis(rootstage,UsdGeom.Tokens.y)
    UsdGeom.SetStageMetersPerUnit(rootstage,1.)
    r=rootstage.OverridePrim("/Root")
    UsdGeom.Xformable(r).GetOrderedXformOps()[0].Set(Gf.Vec3d(10,0,0))
    r.GetVariantSets().GetVariantSet("size").SetVariantSelection("large")
    rootstage.GetRootLayer().Save()
    if not UsdUtils.CreateNewUsdzPackage(Sdf.AssetPath(str(out.resolve()/"composed.usda")),str(out.resolve()/"composed.usdz")):
        raise RuntimeError("SDK package creation failed")
    return rootstage

if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--out",type=Path,required=True)
    build(p.parse_args().out)
