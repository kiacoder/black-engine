"""Explicit optional OpenUSD SDK bridge, never an implicit/native file parser.

The declared lane imports a confined local-layer polygon stage, with bounded
transforms/mesh samples and bounded UsdPreviewSurface materials. It writes
source-independent GLB snapshots and an integrity manifest for Black Engine's
native static importer/cache cooker. SDK 26.11 is pinned separately.
"""
from __future__ import annotations

import argparse
from cli_diagnostics import parse_cli, report_error, get_logger
import hashlib
import json
import math
import os
from pathlib import Path, PurePosixPath
import shutil
import stat
import struct
import tempfile
import zipfile
from usd_composition import stage_snapshot, validate_offset
from usd_texture_material import TextureBank

USD_VERSION = (0, 26, 11)
MAX_INPUT = 32 * 1024 * 1024
MAX_SPECS = 32768
MAX_PRIMS = 4096
MAX_CORNERS = 500000
MAX_FACE = 128
MAX_TRIANGULATION_WORK = 12000000
MAX_VERTICES = 1000000
MAX_TOTAL_VERTICES = 2000000
MAX_FRAMES = 64
MAX_GLBS = 128 * 1024 * 1024
EPSILON = 1e-10
ALLOWED_SUFFIXES = {".usd", ".usda", ".usdc", ".usdz"}

class BridgeError(ValueError):
    """Invalid or deliberately unsupported OpenUSD asset."""

def require(condition, message):
    if not condition:
        raise BridgeError(message)

def sha(path,max_bytes=MAX_GLBS):
    digest=hashlib.sha256()
    size=0
    with path.open("rb") as f:
        while True:
            data=f.read(min(1024*1024,max_bytes+1-size))
            if not data:break
            size+=len(data)
            require(size<=max_bytes,"file hash byte budget exceeded")
            digest.update(data)
    require(size>0,"empty source/output file")
    return digest.hexdigest()

def is_link(path):
    s = path.lstat()
    return path.is_symlink() or bool(getattr(s, "st_file_attributes", 0) & 0x400)

def recognized_header(header, suffix):
    textual = header.startswith(b"#usda ")
    crate = header.startswith(b"PXR-USDC")
    if suffix == ".usda":
        return textual
    if suffix == ".usdc":
        return crate
    return textual or crate

def preflight_source(path):
    require(path.is_file() and not is_link(path), "source must be an ordinary local file")
    suffix = path.suffix.lower()
    require(suffix in ALLOWED_SUFFIXES, "not a selected OpenUSD extension")
    require(0 < path.stat().st_size <= MAX_INPUT, "source size exceeds bounded SDK profile")
    if suffix != ".usdz":
        with path.open("rb") as f:
            require(recognized_header(f.read(16), suffix), "invalid USD container signature")
        return
    require(zipfile.is_zipfile(path), "invalid USDZ archive signature")

def sdk():
    # Project-local interpreter/SDK chosen explicitly by the caller.
    # Do not enable caller-provided custom resolver or plugin registrations.
    require(not os.environ.get("PXR_PLUGINPATH_NAME"), "custom USD plugin path refused")
    require(not os.environ.get("PXR_AR_DEFAULT_SEARCH_PATH"), "custom USD asset search path refused")
    try:
        from pxr import Sdf, Usd, UsdGeom, UsdShade, Gf
    except ImportError as e:
        raise BridgeError("OpenUSD SDK not available; install pinned usd-core in a private environment") from e
    require(tuple(Usd.GetVersion()) == USD_VERSION, "OpenUSD SDK version mismatch, require 26.11")
    return Sdf, Usd, UsdGeom, UsdShade, Gf

FORBIDDEN_SPEC_FIELDS = {
    "inheritPaths", "specializes",
    "relocates", "clips", "clipSets",
}
ALLOWED_TYPES = {"Xform", "Scope", "Mesh", "Material", "Shader", "GeomSubset", ""}
MESH_ATTRIBUTES = {
    "points", "faceVertexCounts", "faceVertexIndices", "normals", "extent",
    "subdivisionScheme", "orientation", "doubleSided", "visibility", "purpose",
    "primvars:st", "primvars:displayColor", "primvars:displayOpacity", "primvars:normals",
}
XFORM_ATTRIBUTES = {"visibility", "purpose", "xformOpOrder"}
SUBSET_ATTRIBUTES = {"elementType", "indices", "familyName"}

def preflight_layer(layer, Sdf, bake_skeleton=False,native_skeleton=False):
    if bake_skeleton: from usd_skeleton_bake import TYPES, RELATIONSHIPS
    else: TYPES, RELATIONSHIPS = set(), set()
    if native_skeleton:TYPES=TYPES|{"BlendShape"};RELATIONSHIPS=RELATIONSHIPS|{"skel:blendShapeTargets"}
    require(layer, "invalid USD layer")
    dependencies = list(layer.subLayerPaths)
    require(all(Path(x).suffix.lower() in {".usd",".usda",".usdc"} for x in dependencies),"sublayer must be a USD layer")
    for offset in layer.subLayerOffsets:
        validate_offset(offset, require)
    count = 0
    def visit(path):
        nonlocal count
        count += 1
        require(count <= MAX_SPECS, "too many authored layer specs")
        spec = layer.GetObjectAtPath(path)
        if spec is None:
            # Sdf traverses relationship target paths without a concrete spec.
            return
        keys = set(spec.ListInfoKeys())
        if keys & FORBIDDEN_SPEC_FIELDS:
            raise BridgeError(f"composition/external metadata refused at {path}: {sorted(keys & FORBIDDEN_SPEC_FIELDS)}")
        if "customData" in keys:
            meta=spec.GetInfo("customData")
            require(set(meta)=={"Blender"} and isinstance(meta["Blender"],dict) and
                    set(meta["Blender"])=={"generated"} and type(meta["Blender"]["generated"]) is bool,
                    f"unsupported customData metadata: {path}")
        if "customLayerData" in keys:
            meta=spec.GetInfo("customLayerData")
            require(set(meta)<={"creator","Apple"},"unsupported customLayerData keys")
            if "creator" in meta:
                value=meta["creator"]
                require(isinstance(value,str) and 0<len(value)<=256 and all(ord(c)>=32 for c in value),
                        "invalid creator metadata")
            if "Apple" in meta:
                apple=meta["Apple"]
                require(isinstance(apple,dict) and set(apple)=={"preferredIblVersion"} and
                        type(apple["preferredIblVersion"]) is int and apple["preferredIblVersion"] in {1,2},
                        "unsupported Apple environment metadata")
        if "assetInfo" in keys:
            # Display-only asset name does not resolve or read any asset; the
            # original layer hash preserves provenance. All other metadata,
            # including asset identifiers/paths, remains outside this lane.
            info=spec.GetInfo("assetInfo")
            require(set(info)=={"name"} and isinstance(info["name"],str) and
                    0<len(info["name"])<=256 and all(ord(c)>=32 for c in info["name"]),
                    f"unsupported assetInfo metadata: {path}")
        if "instanceable" in keys:
            require(not spec.GetInfo("instanceable"), f"instancing unsupported: {path}")
        if isinstance(spec, Sdf.PrimSpec):
            require(str(spec.typeName) in ALLOWED_TYPES | TYPES, f"unsupported prim type: {path} ({spec.typeName})")
        if "references" in keys:
            op=spec.GetInfo("references")
            for name in ("explicitItems","prependedItems","appendedItems","addedItems","deletedItems","orderedItems"):
                for ref in getattr(op,name):
                    require(ref.assetPath and ref.primPath.IsAbsolutePath() and ref.primPath.IsPrimPath()
                            and not ref.primPath.ContainsPrimVariantSelection(),f"unsupported reference target: {path}")
                    require(not ref.customData, f"reference custom metadata refused: {path}")
                    validate_offset(ref.layerOffset, require)
                    require(Path(ref.assetPath).suffix.lower() in {".usd",".usda",".usdc"},"reference must be a USD layer")
                    dependencies.append(ref.assetPath)

        if "payload" in keys:
            op=spec.GetInfo("payload")
            for name in ("explicitItems","prependedItems","appendedItems","addedItems","deletedItems","orderedItems"):
                for payload in getattr(op,name):
                    require(payload.assetPath and payload.primPath.IsAbsolutePath() and payload.primPath.IsPrimPath()
                            and not payload.primPath.ContainsPrimVariantSelection(),f"unsupported payload target: {path}")
                    validate_offset(payload.layerOffset,require)
                    require(Path(payload.assetPath).suffix.lower() in {".usd",".usda",".usdc"},"payload must be a USD layer")
                    dependencies.append(payload.assetPath)
        if isinstance(spec, Sdf.AttributeSpec):
            kind=str(spec.typeName)
            if kind=="asset":
                require(spec.name=="inputs:file" and not layer.ListTimeSamplesForPath(path),
                        f"external or animated asset attribute refused: {path}")
                if spec.HasInfo("default"):
                    asset=spec.default
                    require(isinstance(asset,Sdf.AssetPath) and asset.path and
                            Path(asset.path).suffix.lower() in {".png",".jpg",".jpeg"},
                            f"nonimage texture asset refused: {path}")
                    dependencies.append(asset.path)
            else:
                require(kind not in {"asset[]","opaque","group"},f"external asset/opaque attribute refused: {path}")
        if isinstance(spec, Sdf.RelationshipSpec):
            # One local material binding per mesh or subset, inherited via Xform.
            require(spec.name in {"material:binding"} | RELATIONSHIPS, f"unsupported relationship: {path}")
    layer.Traverse(Sdf.Path.absoluteRootPath, visit)
    return dependencies,count

def authored_prim_attributes(prim):
    return [a for a in prim.GetAttributes() if a.IsAuthored()]

def mesh_uv_names(prim,UsdGeom):
    names=[]
    for pv in UsdGeom.PrimvarsAPI(prim).GetAuthoredPrimvars():
        name=str(pv.GetPrimvarName());kind=str(pv.GetTypeName())
        if kind=="texCoord2f[]" or (name=="st" and kind=="float2[]"):
            names.append(name)
    require(len(names)<=8,f"UV set budget exceeded: {prim.GetPath()}")
    return names

def validate_stage(stage, UsdGeom, UsdShade, bake_skeleton=False,native_skeleton=False):
    if bake_skeleton: from usd_skeleton_bake import TYPES, ATTRS, ANIM_ATTRS
    else: TYPES, ATTRS, ANIM_ATTRS = set(), {}, set()
    if native_skeleton:
        TYPES=TYPES|{"BlendShape"}
        ATTRS={**ATTRS,"Mesh":ATTRS["Mesh"]|{"skel:blendShapes","skel:joints"},
               "SkelAnimation":ATTRS["SkelAnimation"]|{"blendShapes","blendShapeWeights"},
               "BlendShape":{"offsets","normalOffsets","pointIndices"}}
        ANIM_ATTRS=ANIM_ATTRS|{"blendShapeWeights"}
    samples = set()
    prims = []
    for prim in stage.TraverseAll():
        require(len(prims)<MAX_PRIMS,"stage prim count exceeds bridge budget")
        prims.append(prim)
    mesh_count = 0
    for prim in prims:
        path = str(prim.GetPath())
        kind = str(prim.GetTypeName())
        require(kind in ALLOWED_TYPES | TYPES and prim.IsActive() and prim.IsDefined() and
                not prim.IsAbstract() and not prim.IsInstance(), f"unsupported/inactive/instance prim: {path}")
        variants=prim.GetVariantSets()
        for name in variants.GetNames():
            variant=variants.GetVariantSet(name)
            require(variant.GetVariantSelection() in variant.GetVariantNames(), f"unselected or invalid variant: {path}:{name}")
        applied = set(prim.GetAppliedSchemas())
        require(applied <= (({"MaterialBindingAPI","NodeDefAPI","ColorSpaceAPI"} if kind == "Shader" else {"MaterialBindingAPI","ColorSpaceAPI"}) | ({"SkelBindingAPI"} if bake_skeleton and kind in {"Mesh","Skeleton","SkelRoot","Xform"} else set())), f"unsupported applied APIs: {path}: {sorted(applied)}")
        uv_names=[]
        if kind == "Mesh":
            mesh_count += 1
            uv_names=mesh_uv_names(prim,UsdGeom)
        for attr in authored_prim_attributes(prim):
            name = attr.GetName()
            if name=="colorSpace:name":
                value=str(attr.Get())
                require("ColorSpaceAPI" in applied and not attr.GetTimeSamples(),"unsupported color-space property")
                if kind=="Shader" and UsdShade.Shader(prim).GetIdAttr().Get()=="UsdUVTexture":
                    semantic=str(UsdShade.Shader(prim).GetInput("sourceColorSpace").Get())
                    expected={"sRGB":{"srgb_rec709_display"},"raw":{"lin_rec709_scene","data"}}.get(semantic,set())
                    require(value in expected,"unsupported explicit texture ColorSpaceAPI transform")
                else:
                    require(value=="lin_rec709_scene","unsupported scene/material color space")
                continue
            allowed = (name.startswith("xformOp:") or name in XFORM_ATTRIBUTES)
            if kind == "Mesh":
                allowed |= name in {"primvars:"+n for n in uv_names} or name in {"primvars:"+n+":indices" for n in uv_names}
                allowed |= name in MESH_ATTRIBUTES or name in {
                    "primvars:st:indices", "primvars:displayColor:indices",
                    "primvars:displayOpacity:indices", "primvars:normals:indices",
                    "subsetFamily:materialBind:familyType",
                }
            elif kind == "GeomSubset":
                allowed |= name in SUBSET_ATTRIBUTES
            elif kind == "Shader":
                allowed = name == "info:id" or name.startswith(("inputs:", "outputs:"))
            elif kind == "Material":
                allowed = name == "outputs:surface"
            allowed |= name in ATTRS.get(kind,set())
            if kind=="BlendShape":allowed=name in ATTRS[kind] or (native_skeleton and name.startswith("inbetweens:"))
            require(allowed, f"unrepresented authored attribute: {path}.{name}")
            times = attr.GetTimeSamples()
            if times:
                # The declared animated lane samples xform, points, normals,
                # UV and RGB primvars. Topology changes are a separate contract.
                animation_ok = (name.startswith("xformOp:") or name in {"primvars:"+n for n in uv_names} or name in {
                    "points", "normals", "primvars:st", "primvars:displayColor",
                    "primvars:displayOpacity", "primvars:normals", "extent",
                }) and kind in {"Xform", "Mesh", *({"SkelRoot","Skeleton"} if bake_skeleton else set())}
                animation_ok |= kind=="SkelAnimation" and name in ANIM_ATTRS
                require(animation_ok, f"unsupported animated attribute: {path}.{name}")
                require(len(times) <= MAX_FRAMES, f"too many time samples: {path}.{name}")
                for value in times:
                    require(math.isfinite(value) and abs(value) <= 1e9, "invalid source timeline")
                    samples.add(float(value))
                    require(len(samples) <= MAX_FRAMES, "time-sample union exceeds budget")
        if kind == "Mesh":
            m = UsdGeom.Mesh(prim)
            require(str(m.GetSubdivisionSchemeAttr().Get()) == "none", f"subdivision unsupported: {path}")
            require(str(m.ComputePurpose()) in {"default", "render"}, f"guide/proxy geometry unsupported: {path}")
        elif kind == "GeomSubset":
            require(prim.GetParent().IsA(UsdGeom.Mesh), f"nonmesh geometry subset: {path}")
            sub = UsdGeom.Subset(prim)
            require(sub.GetElementTypeAttr().Get() == "face" and sub.GetFamilyNameAttr().Get() == "materialBind",
                    f"unsupported geometry subset: {path}")
        elif kind == "Shader":
            require(UsdShade.Shader(prim).GetIdAttr().Get() in {"UsdPreviewSurface","UsdUVTexture","UsdPrimvarReader_float2","UsdTransform2d"},
                    f"unsupported shader type: {path}")
    require(mesh_count > 0, "no polygon mesh in stage")
    return samples

def vec(value, n, label, limit=1e8):
    require(value is not None and len(value) == n, f"invalid {label} vector")
    r = tuple(float(x) for x in value)
    require(all(math.isfinite(x) and abs(x) <= limit for x in r), f"invalid {label} numbers")
    return r

def normalized(v):
    magnitude = math.sqrt(sum(x * x for x in v))
    require(math.isfinite(magnitude) and magnitude > 1e-14, "degenerate normal")
    return tuple(x / magnitude for x in v)

def sub(a,b):
    return tuple(a[i]-b[i] for i in range(3))

def cross(a,b):
    return (a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])

def dot(a,b):
    return sum(a[i]*b[i] for i in range(len(a)))

def engine_axis(v, up):
    return (v[0],v[2],-v[1]) if up == "Z" else v

def face_triangles(coords):
    """Deterministic ear clipping for bounded simple planar polygons."""
    n = len(coords)
    require(3 <= n <= MAX_FACE, "unsupported face corner count")
    origin = coords[0]
    points = [sub(p,origin) for p in coords]
    span = max(math.sqrt(dot(p,p)) for p in points)
    require(span > 1e-12, "collapsed polygon")
    # Normalize geometry first, for dimensionless planar/area tolerances.
    points = [tuple(x/span for x in p) for p in points]
    sums = [0.0]*3
    for i in range(n):
        k = cross(points[i],points[(i+1)%n])
        for a in range(3):
            sums[a] += k[a]
    normal = normalized(sums)
    require(all(abs(dot(p,normal)) < 1e-5 for p in points), "nonplanar polygon unsupported")
    axis = max(range(3),key=lambda k:abs(normal[k]))
    plane = [tuple(p[k] for k in range(3) if k != axis) for p in points]
    def orient(a,b,c):
        return (b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0])
    def within(a,b,c):
        return all(min(a[i],b[i])-EPSILON <= c[i] <= max(a[i],b[i])+EPSILON for i in (0,1))
    def intersects(a,b,c,d):
        o,p,q,r = orient(a,b,c),orient(a,b,d),orient(c,d,a),orient(c,d,b)
        return (((o>EPSILON and p< -EPSILON) or (p>EPSILON and o< -EPSILON)) and
                ((q>EPSILON and r< -EPSILON) or (r>EPSILON and q< -EPSILON))) or (
                abs(o)<=EPSILON and within(a,b,c) or abs(p)<=EPSILON and within(a,b,d) or
                abs(q)<=EPSILON and within(c,d,a) or abs(r)<=EPSILON and within(c,d,b))
    for i in range(n):
        a,b = plane[i],plane[(i+1)%n]
        require(math.dist(a,b)>EPSILON, "duplicate polygon corner")
        for j in range(i+1,n):
            if j in {i,(i+1)%n} or (j+1)%n==i:
                continue
            require(not intersects(a,b,plane[j],plane[(j+1)%n]), "self-intersecting polygon")
    area = sum(plane[i][0]*plane[(i+1)%n][1]-plane[(i+1)%n][0]*plane[i][1] for i in range(n))
    require(abs(area)>EPSILON,"zero projected polygon area")
    sign = 1 if area>0 else -1
    rem = list(range(n))
    triangles=[]
    while len(rem)>3:
        for i,b in enumerate(rem):
            a,c = rem[i-1], rem[(i+1)%len(rem)]
            if sign*orient(plane[a],plane[b],plane[c]) <= EPSILON:
                continue
            if any(k not in {a,b,c} and
                   min(sign*orient(plane[a],plane[b],plane[k]), sign*orient(plane[b],plane[c],plane[k]),
                       sign*orient(plane[c],plane[a],plane[k])) >= -EPSILON for k in rem):
                continue
            triangles.append((a,b,c));rem.pop(i);break
        else:
            raise BridgeError("degenerate polygon cannot triangulate")
    require(sign*orient(*(plane[i] for i in rem))>EPSILON, "degenerate final triangle")
    triangles.append(tuple(rem))
    return triangles,normal

def read_stream(prim, name, counts, indices, points, time, UsdGeom, mesh=None):
    pv = UsdGeom.PrimvarsAPI(prim).GetPrimvar(name)
    if pv and pv.GetAttr().HasAuthoredValueOpinion():
        require(pv.GetElementSize()==1,f"unsupported stream {name} element size")
        if pv.IsIndexed():
            table=pv.Get(time);index=pv.GetIndices(time)
            require(table is not None and index is not None and
                    all(0<=i<len(table) and i!=pv.GetUnauthoredValuesIndex() for i in index),
                    f"invalid indexed stream {name}: {prim.GetPath()}")
        vals = pv.ComputeFlattened(time)
        interpolation = str(pv.GetInterpolation())
    elif mesh is not None and name == "normals" and mesh.GetNormalsAttr().HasAuthoredValueOpinion():
        vals = mesh.GetNormalsAttr().Get(time)
        interpolation = str(mesh.GetNormalsInterpolation())
    else:
        return None
    sizes = {"constant":1,"uniform":len(counts),"vertex":len(points),
             "varying":len(points),"faceVarying":len(indices)}
    require(vals is not None and interpolation in sizes and len(vals)==sizes[interpolation],
            f"invalid stream {name} interpolation/cardinality in {prim.GetPath()}")
    def at(face,corner):
        ix = {"constant":0,"uniform":face,"vertex":indices[corner],
              "varying":indices[corner],"faceVarying":corner}[interpolation]
        return vals[ix]
    return at

def material_for(prim, double_sided, UsdShade, time, textures):
    mat, relation = UsdShade.MaterialBindingAPI(prim).ComputeBoundMaterial()
    material_key=(str(mat.GetPath()) if mat else "",double_sided)
    if material_key in textures.materials:
        return textures.materials[material_key]
    values = {"diffuseColor":(.18,.18,.18),"emissiveColor":(0,0,0),
              "metallic":0.0,"roughness":.5,"opacity":1.0,"opacityThreshold":0.0}
    label = "Unbound"
    opacity_mode="transparent"
    maps={}
    if mat:
        label = str(mat.GetPath())
        shader, source_name, source_type = mat.ComputeSurfaceSource()
        require(shader and shader.GetIdAttr().Get()=="UsdPreviewSurface" and source_name=="surface",
                f"unsupported material source: {label}")
        allowed_defaults={"useSpecularWorkflow":0,"clearcoat":0.0,"clearcoatRoughness":.01,
                          "ior":1.5,"occlusion":1.0,"normal":(0,0,1),
                          "specularColor":(0,0,0),"displacement":0.0,"specular":0.5}
        for item in shader.GetInputs():
            name=item.GetBaseName()
            if item.GetRawConnectedSourcePaths():
                require(name in {"diffuseColor","emissiveColor","metallic","roughness","opacity","normal"},
                        f"unsupported connected material semantic: {label}.{name}")
                maps[str(name)]=textures.texture(item,str(name),UsdShade,time)
                continue
            v=item.Get(time)
            if name=="opacityMode":
                opacity_mode=str(v)
                require(opacity_mode in {"transparent","presence"}, f"unsupported opacity mode: {label}")
            elif name in values:
                require(v is not None, f"invalid material input {name}")
                if name in {"diffuseColor","emissiveColor"}:
                    values[name]=vec(v,3,name,1)
                else:
                    values[name]=float(v)
            elif name in allowed_defaults:
                expected=allowed_defaults[name]
                actual=vec(v,len(expected),name) if isinstance(expected,tuple) else float(v)
                # Float32-authored schema defaults (for example 0.01) cannot
                # always equal Python's float64 literals bit for bit.
                if isinstance(expected,tuple):
                    equal=all(math.isclose(a,b,rel_tol=0,abs_tol=1e-7) for a,b in zip(actual,expected))
                elif name=="useSpecularWorkflow":
                    equal=actual==expected
                elif name=="clearcoatRoughness":
                    # Clearcoat itself must be zero; a finite roughness for
                    # that disabled lobe does not alter rendered material.
                    equal=math.isfinite(actual) and 0<=actual<=1
                else:
                    equal=math.isclose(actual,expected,rel_tol=0,abs_tol=1e-7)
                require(equal, f"unsupported material input: {label}.{name}")
            else:
                raise BridgeError(f"unsupported material input: {label}.{name}")
    else:
        values["diffuseColor"]=(1.,1.,1.)
    require(all(math.isfinite(v) and 0<=v<=1 for name,value in values.items()
                for v in (value if isinstance(value,tuple) else (value,))), f"material value outside supported range: {label}")
    require((values["opacity"]==1 and "opacity" not in maps) or values["opacityThreshold"]>0 or opacity_mode=="presence",
            f"physical transparent opacity not in bridge profile: {label}")
    texture_maps=textures.make_maps(maps,values)
    out={"name":label,"doubleSided":double_sided,
         "pbrMetallicRoughness":{"baseColorFactor":[*values["diffuseColor"],values["opacity"]],
                                "metallicFactor":values["metallic"],"roughnessFactor":values["roughness"]},
         "emissiveFactor":list(values["emissiveColor"])}
    if values["opacityThreshold"]>0:
        out["alphaMode"]="MASK"; out["alphaCutoff"]=values["opacityThreshold"]
    elif (values["opacity"]<1 or "opacity" in maps) and opacity_mode=="presence":
        out["alphaMode"]="BLEND"
    if texture_maps:
        out["_textures"]=texture_maps
        out["_uv_name"]=next(iter(maps.values())).uv
        out["_uv_transform"]=next(iter(maps.values())).transform
    textures.materials[material_key]=out
    return out

def export_parts(stage,time,up,meters,UsdGeom,UsdShade,Gf,textures,skeleton=None,native=None):
    parts = []
    total_corners=0
    total_vertices=0
    total_morph_vertices=0
    work=0
    cache=UsdGeom.XformCache(time)
    for prim in stage.Traverse():
        if not prim.IsA(UsdGeom.Mesh):
            continue
        mesh=UsdGeom.Mesh(prim)
        path=str(prim.GetPath())
        require(str(mesh.ComputeVisibility(time))=="inherited", f"invisible geometry unsupported: {path}")
        points=mesh.GetPointsAttr().Get(time)
        counts=mesh.GetFaceVertexCountsAttr().Get(time)
        indices=mesh.GetFaceVertexIndicesAttr().Get(time)
        require(points is not None and 0<len(points)<=MAX_CORNERS and counts is not None and
                0<len(counts)<=MAX_CORNERS and indices is not None and
                0<len(indices)<=MAX_CORNERS and sum(counts)==len(indices) and
                all(3<=n<=MAX_FACE for n in counts) and all(0<=i<len(points) for i in indices),
                f"invalid polygon topology: {path}")
        total_corners+=len(indices)
        work+=sum(n*n for n in counts)
        require(total_corners<=MAX_CORNERS and work<=MAX_TRIANGULATION_WORK,"geometry/triangulation budget exceeded")
        rig=native.mesh_data(prim,points,time,counts) if native is not None else None
        shapes=native.mesh_shapes(prim,points) if native is not None else None
        rigid_parent=native.rigid_mesh(prim) if native is not None else None
        baked=skeleton.evaluate(prim,points,time,cache,counts) if skeleton is not None and native is None else None
        if baked is not None:
            points,baked_normals,baked_face_varying,xform=baked
        elif rig is not None:
            xform=rig[0]
        elif rigid_parent is not None:
            xform=Gf.Matrix4d(1.)
        else:
            xform=cache.GetLocalToWorldTransform(prim)
        matrix=[float(xform[r][c]) for r in range(4) for c in range(4)]
        require(all(math.isfinite(v) and abs(v)<=1e8 for v in matrix) and
                all(abs(matrix[r*4+3])<=1e-12 for r in range(3)) and abs(matrix[15]-1)<1e-12,
                f"invalid affine transform: {path}")
        determinant=xform.GetDeterminant()
        require(math.isfinite(determinant) and abs(determinant)>1e-12, f"singular transform: {path}")
        normal_matrix=xform.GetInverse().GetTranspose()
        transformed=[]
        for point in points:
            world=xform.Transform(Gf.Vec3d(*vec(point,3,"source point")))
            transformed.append(vec(tuple(a*meters for a in engine_axis(vec(world,3,"world point"),up)),3,"meter point"))
        orientation=str(mesh.GetOrientationAttr().Get(time))
        require(orientation in {"rightHanded","leftHanded"},"invalid geometry orientation")
        flip=(orientation=="leftHanded") != (determinant<0)
        uv_names=mesh_uv_names(prim,UsdGeom)
        # Each native material part has one effective chart. Distinct named
        # charts on the same source mesh are representable across partitions.
        uv_streams={name:read_stream(prim,name,counts,indices,points,time,UsdGeom)
                    for name in (uv_names or ["st"])}
        used_uv_names=set()
        color=read_stream(prim,"displayColor",counts,indices,points,time,UsdGeom)
        opacity=read_stream(prim,"displayOpacity",counts,indices,points,time,UsdGeom)
        normals_pv=UsdGeom.PrimvarsAPI(prim).GetPrimvar("normals")
        require(not (normals_pv and normals_pv.GetAttr().HasAuthoredValueOpinion() and
                     mesh.GetNormalsAttr().HasAuthoredValueOpinion()), "ambiguous duplicate authored normals")
        normals=read_stream(prim,"normals",counts,indices,points,time,UsdGeom,mesh=mesh)
        if baked is not None:
            normals=(lambda face,corner: baked_normals[corner if baked_face_varying else indices[corner]]) if baked_normals is not None else None
        if rig is not None or shapes:
            require(normals is not None,"native skeletal/morph mesh requires authored normals")
        assigned={}
        groups={}
        material_api=UsdShade.MaterialBindingAPI(prim)
        subsets=material_api.GetMaterialBindSubsets()
        if subsets:
            valid, reason=UsdGeom.Subset.ValidateFamily(mesh,"face","materialBind")
            require(valid, f"invalid material partition: {reason}")
        for subset in subsets:
            subset_indices=subset.GetIndicesAttr().Get(time)
            key=str(subset.GetPrim().GetPath())
            require(subset_indices and all(0<=v<len(counts) and v not in assigned for v in subset_indices),
                    f"invalid/overlapping material subset: {key}")
            for i in subset_indices:
                assigned[i]=key
            groups[key]={"material":material_for(subset.GetPrim(),bool(mesh.GetDoubleSidedAttr().Get(time)),UsdShade,time,textures),
                         "positions":[],"normals":[],"uv":[],"color":[]}
        begin=0
        for face,n in enumerate(counts):
            key=assigned.get(face,path)
            if key not in groups:
                groups[key]={"material":material_for(prim,bool(mesh.GetDoubleSidedAttr().Get(time)),UsdShade,time,textures),
                             "positions":[],"normals":[],"uv":[],"color":[]}
            g=groups[key]
            if rigid_parent is not None:g["rigid_parent"]=rigid_parent
            if shapes:g["shape_source_mesh"]=path
            material=g["material"]
            if material.get("_textures"):
                uv_name=material["_uv_name"]
                require(uv_streams.get(uv_name) is not None,
                        f"textured mesh requires matching authored UV set: {path}")
            else:
                require(len(uv_streams)==1,f"untextured part cannot select among multiple authored UV sets: {path}")
                uv_name=next(iter(uv_streams))
            uv=uv_streams[uv_name]
            if uv:used_uv_names.add(uv_name)
            uv_transform=material.get("_uv_transform",(1.,0.,0.,1.,0.,0.))
            coords=[transformed[indices[begin+i]] for i in range(n)]
            triangles,flat=face_triangles(coords)
            if flip:flat=tuple(-x for x in flat)
            total_vertices += 3*len(triangles)
            require(total_vertices<=MAX_VERTICES,"frame vertex budget exceeded")
            for tri in triangles:
                ordered=(tri[0],tri[2],tri[1]) if flip else tri
                for c in ordered:
                    g["positions"].extend(coords[c])
                    corner=begin+c
                    if rig is not None:
                        _,rig_path,ids,weights,width,skin_method=rig
                        g["rig"]=rig_path
                        g["skin_method"]=skin_method
                        k=indices[corner]*width
                        padded_ids=list(ids[k:k+width])+[0]*(8-width)
                        padded_weights=list(weights[k:k+width])+[0.]*(8-width)
                        g.setdefault("joints0",[]).extend(padded_ids[:4])
                        g.setdefault("weights0",[]).extend(padded_weights[:4])
                        if width>4:
                            g.setdefault("joints1",[]).extend(padded_ids[4:])
                            g.setdefault("weights1",[]).extend(padded_weights[4:])
                    if normals:
                        source=vec(normals(face,corner),3,"normal")
                        direction=normal_matrix.TransformDir(Gf.Vec3d(*source))
                        normal=normalized(engine_axis(vec(direction,3,"world normal"),up))
                    else:normal=flat
                    g["normals"].extend(normal)
                    if shapes:
                        total_morph_vertices+=len(shapes[0])
                        require(total_morph_vertices<=1_000_000,"native blend shape expansion budget")
                        require("normalTexture" not in g["material"].get("_textures",{}),"native blend shapes with normal maps require authored animated tangents")
                        point_index=indices[corner]
                        g.setdefault("shape_names",shapes[0])
                        g.setdefault("shape_weights",shapes[1])
                        g.setdefault("shape_clock",shapes[3])
                        g.setdefault("shape_drivers",shapes[4])
                        morphs=g.setdefault("morphs",[[[],[]] for _ in shapes[0]])
                        for target,(positions,normal_offsets) in zip(morphs,shapes[2]):
                            offset=positions.get(point_index,(0.,0.,0.))
                            d=xform.TransformDir(Gf.Vec3d(*offset))
                            target[0].extend(vec(tuple(x*meters for x in engine_axis(d,up)),3,"morph position"))
                            delta=normal_matrix.TransformDir(Gf.Vec3d(*normal_offsets.get(point_index,(0.,0.,0.))))
                            # Base normal is normalized when emitted; scale the linear delta
                            # by the same bind-normal length, not by its own length.
                            length=math.sqrt(sum(float(x)**2 for x in direction))
                            require(length>0 and math.isfinite(length),"invalid bind morph normal")
                            target[1].extend(vec(tuple(x/length for x in engine_axis(delta,up)),3,"morph normal"))
                    if uv:
                        u,v=vec(uv(face,corner),2,"UV",1e6)
                        if uv_transform!=(1.,0.,0.,1.,0.,0.):
                            a,b,c,d,e,f=uv_transform
                            u,v=vec((a*u+b*v+e,c*u+d*v+f),2,"transformed UV",1e6)
                        g["uv"].extend((u,1-v))
                    if color:
                        value=vec(color(face,corner),3,"RGB",1)
                        require(min(value)>=0,"negative RGB unsupported")
                        g["color"].extend(value)
                    if opacity:
                        alpha=float(opacity(face,corner))
                        require(alpha==1,"nonopaque vertex alpha unsupported")
                if "normalTexture" in g["material"].get("_textures",{}):
                    # Flat frame: exact tangent/bitangent of emitted position/UV.
                    # Smooth MikkTSpace generation is not claimed by this lane.
                    pos=[g["positions"][i:i+3] for i in range(len(g["positions"])-9,len(g["positions"]),3)]
                    uv3=[g["uv"][i:i+2] for i in range(len(g["uv"])-6,len(g["uv"]),2)]
                    nrm=[g["normals"][i:i+3] for i in range(len(g["normals"])-9,len(g["normals"]),3)]
                    a=sub(pos[1],pos[0]); b=sub(pos[2],pos[0])
                    du1=uv3[1][0]-uv3[0][0]; dv1=uv3[1][1]-uv3[0][1]
                    du2=uv3[2][0]-uv3[0][0]; dv2=uv3[2][1]-uv3[0][1]
                    det=du1*dv2-du2*dv1
                    require(math.isfinite(det) and abs(det)>1e-12,"degenerate normal-map UV triangle")
                    t=tuple((a[i]*dv2-b[i]*dv1)/det for i in range(3))
                    bit=tuple((b[i]*du1-a[i]*du2)/det for i in range(3))
                    for normal in nrm:
                        require(dot(normal,flat)>1-1e-5,"smooth/non-geometric normal-map tangent generation unsupported")
                        tangent=normalized(tuple(t[i]-normal[i]*dot(normal,t) for i in range(3)))
                        handedness=dot(cross(normal,tangent),bit)
                        require(abs(handedness)>1e-12,"degenerate normal-map tangent frame")
                        g.setdefault("tangents",[]).extend((*tangent,1. if handedness>0 else -1.))
            begin+=n
        if len(uv_names)>1:
            require(used_uv_names==set(uv_names),f"unused authored secondary UV charts cannot be preserved: {path}")
        for key in sorted(groups):
            group=groups[key]
            require(group["positions"], f"empty material partition {key}")
            parts.append((key,group))
    require(parts and len(parts)<=MAX_PRIMS,"invalid part count")
    return parts,total_vertices

def glb_write(path,parts,max_bytes=MAX_GLBS,native=None):
    binary=bytearray()
    views=[];accessors=[];materials=[];meshes=[];nodes=[]
    images=[];texture_defs=[];samplers=[];texture_index={};image_index={};sampler_index={}
    def pack(values,typ,width,target,component):
        pad=(-len(binary))%4
        binary.extend(b"\0"*pad)
        start=len(binary)
        fmt={5126:"f",5125:"I",5123:"H"}[component]
        binary.extend(struct.pack(f"<{len(values)}{fmt}",*values))
        index=len(views)
        views.append({"buffer":0,"byteOffset":start,"byteLength":len(binary)-start})
        if target is not None:views[-1]["target"]=target
        entry={"bufferView":index,"componentType":component,"count":len(values)//width,"type":typ}
        accessors.append(entry)
        return len(accessors)-1
    # The editable morph domain is a source mesh, not a material subset.
    # Preserve separate material primitives and corner arrays while assigning
    # one node/mesh and one animation channel to each actual source mesh.
    node_parts=[];shape_nodes={}
    shape_counts={}
    for _,part in parts:
        source=part.get("shape_source_mesh")
        if source is not None:shape_counts[source]=shape_counts.get(source,0)+1
    for name,p in parts:
        source=p.get("shape_source_mesh") if native is not None else None
        if source is not None and source in shape_nodes:
            node_id=shape_nodes[source]
            representative=node_parts[node_id][1]
            require(all(p.get(k)==representative.get(k) for k in ("shape_names","shape_drivers","shape_weights","shape_clock","rig","rigid_parent")),
                    "material partitions disagree on source morph domain")
            mesh=meshes[node_id]
        else:
            node_id=len(nodes)
            node_name=source if source is not None and shape_counts[source]>1 else name
            mesh={"name":node_name,"primitives":[]}
            meshes.append(mesh)
            nodes.append({"name":node_name,"mesh":node_id})
            node_parts.append((node_name,p))
            if source is not None:shape_nodes[source]=node_id
        pos=p["positions"]
        count=len(pos)//3
        attrs={"POSITION":pack(pos,"VEC3",3,34962,5126),
               "NORMAL":pack(p["normals"],"VEC3",3,34962,5126)}
        accessors[attrs["POSITION"]]["min"]=[min(pos[i::3]) for i in range(3)]
        accessors[attrs["POSITION"]]["max"]=[max(pos[i::3]) for i in range(3)]
        if p.get("tangents"):attrs["TANGENT"]=pack(p["tangents"],"VEC4",4,34962,5126)
        if p["uv"]: attrs["TEXCOORD_0"]=pack(p["uv"],"VEC2",2,34962,5126)
        if p["color"]:attrs["COLOR_0"]=pack(p["color"],"VEC3",3,34962,5126)
        if "rig" in p:
            for k in (0,1):
                if f"joints{k}" in p:
                    attrs[f"JOINTS_{k}"]=pack(p[f"joints{k}"],"VEC4",4,34962,5123)
                    attrs[f"WEIGHTS_{k}"]=pack(p[f"weights{k}"],"VEC4",4,34962,5126)
        ix=pack(list(range(count)),"SCALAR",1,34963,5125)
        primitive={"attributes":attrs,"indices":ix,"material":len(materials),"mode":4}
        mesh["primitives"].append(primitive)
        if "rig" in p:primitive["extras"]={("blackDualQuaternionSkinning" if p.get("skin_method")=="dualQuaternion" else "blackJointInverseTransposeNormals"):True}
        if source is not None and shape_counts[source]>1:
            primitive.setdefault("extras",{})["blackUsdPartPath"]=name
        if "morphs" in p:
            mesh["extras"]={"targetNames":p["shape_names"],"blackUsdMorphDrivers":p["shape_drivers"]}
            mesh["weights"]=p["shape_weights"][0]
            primitive["targets"]=[{"POSITION":pack(pos,"VEC3",3,34962,5126),
                                   "NORMAL":pack(norm,"VEC3",3,34962,5126)}
                                  for pos,norm in p["morphs"]]
            for target,(pos,_) in zip(primitive["targets"],p["morphs"]):
                accessors[target["POSITION"]].update(min=[min(pos[i::3]) for i in range(3)],max=[max(pos[i::3]) for i in range(3)])
        material=dict(p["material"])
        material["pbrMetallicRoughness"]=dict(material["pbrMetallicRoughness"])
        material.pop("_uv_name",None)
        material.pop("_uv_transform",None)
        for semantic,(blob,wrap) in material.pop("_textures",{}).items():
            digest=hashlib.sha256(blob).digest()
            key=(digest,wrap)
            if key not in texture_index:
                if digest not in image_index:
                    binary.extend(b"\0"*((-len(binary))%4))
                    start=len(binary)
                    binary.extend(blob)
                    require(len(binary)<=MAX_GLBS,"GLB binary texture budget exceeded")
                    view=len(views)
                    views.append({"buffer":0,"byteOffset":start,"byteLength":len(blob)})
                    image_index[digest]=len(images)
                    images.append({"bufferView":view,"mimeType":"image/png"})
                if wrap not in sampler_index:
                    sampler_index[wrap]=len(samplers)
                    samplers.append({"wrapS":10497 if wrap[0]=="repeat" else 33071,
                                     "wrapT":10497 if wrap[1]=="repeat" else 33071})
                texture_index[key]=len(texture_defs)
                texture_defs.append({"source":image_index[digest],"sampler":sampler_index[wrap]})
            value={"index":texture_index[key],"texCoord":0}
            if semantic in {"baseColorTexture","metallicRoughnessTexture"}:
                material["pbrMetallicRoughness"][semantic]=value
            else:
                material[semantic]=value
        materials.append(material)
    doc={"asset":{"version":"2.0","generator":"Black Engine explicit OpenUSD SDK bridge 26.11"},
         "scene":0,"scenes":[{"nodes":list(range(len(nodes)))}],"nodes":nodes,
         "meshes":meshes,"materials":materials,"accessors":accessors,"bufferViews":views,
         "buffers":[{"byteLength":len(binary)}]}
    if native is not None:native.attach(doc,node_parts,pack)
    doc["buffers"][0]["byteLength"]=len(binary)
    if images:
        doc.update({"images":images,"textures":texture_defs,"samplers":samplers})
    js=json.dumps(doc,ensure_ascii=True,allow_nan=False,sort_keys=True,separators=(",",":")).encode()
    js+=b" "*((-len(js))%4)
    binary.extend(b"\0"*((-len(binary))%4))
    total=12+8+len(js)+8+len(binary)
    require(total<=min(MAX_GLBS,max_bytes),"GLB byte budget exceeded")
    with path.open("xb") as f:
        f.write(struct.pack("<4sII",b"glTF",2,total))
        f.write(struct.pack("<I4s",len(js),b"JSON"));f.write(js)
        f.write(struct.pack("<I4s",len(binary),b"BIN\0"));f.write(binary)

def import_asset(source:Path,output:Path,time=None,all_samples=False,max_artifact_bytes=MAX_GLBS,bake_skeleton=False,bake_step=None,native_skeleton=False):
    require(type(max_artifact_bytes) is int and 0<max_artifact_bytes<=MAX_GLBS,"invalid artifact budget")
    require(not (time is not None and all_samples),"choose --time or --all-samples")
    require(not native_skeleton or (all_samples and not bake_skeleton and bake_step is None and time is None),"--native-skeleton requires --all-samples, mutually exclusive with bake")
    require(bake_step is None or (bake_skeleton and all_samples and type(bake_step) in (float,int) and math.isfinite(bake_step) and 0<bake_step<=1e9),"--bake-step requires --bake-skeleton --all-samples and a positive finite step")
    require(not output.exists() and output.parent.is_dir(),"output must be a new directory in existing parent")
    preflight_source(source)
    source_hash=sha(source,MAX_INPUT)
    Sdf,Usd,UsdGeom,UsdShade,Gf=sdk()
    with stage_snapshot(source, Sdf, require, is_link, recognized_header, lambda layer,Sdf:preflight_layer(layer,Sdf,bake_skeleton or native_skeleton,bake_skeleton or native_skeleton)) as (root, receipts, verify):
        from pxr import Ar
        with Ar.ResolverContextBinder(Ar.DefaultResolverContext([str(root.parent)])):
            return import_snapshot(source,output,time,all_samples,source_hash,root,receipts,verify,Sdf,Usd,UsdGeom,UsdShade,Gf,max_artifact_bytes,bake_skeleton,bake_step,native_skeleton)

def import_snapshot(source,output,time,all_samples,source_hash,root,receipts,verify,Sdf,Usd,UsdGeom,UsdShade,Gf,max_artifact_bytes,bake_skeleton=False,bake_step=None,native_skeleton=False):
    layer=Sdf.Layer.FindOrOpen(str(root))
    stage=Usd.Stage.Open(layer,load=Usd.Stage.LoadAll)
    require(stage and not stage.GetCompositionErrors(),"USD composition errors")
    expected={str((root.parent/Path(r["file"])).resolve()) for r in receipts}
    actual={str(Path(l.realPath).resolve()) for l in stage.GetUsedLayers() if not l.anonymous}
    require(actual<=expected,"unexpected composed layer dependencies")
    samples=validate_stage(stage,UsdGeom,UsdShade,bake_skeleton or native_skeleton,bake_skeleton or native_skeleton)
    skeleton=None
    if bake_skeleton or native_skeleton:
        from usd_skeleton_bake import SkeletonBake
        skeleton=SkeletonBake(stage,require,True)
    textures=TextureBank(root.parent,receipts,require)
    meters=float(UsdGeom.GetStageMetersPerUnit(stage))
    up=str(UsdGeom.GetStageUpAxis(stage))
    tcps=float(stage.GetTimeCodesPerSecond())
    require(math.isfinite(meters) and 0<meters<=1e6 and math.isfinite(tcps) and 0<tcps<=1e6
            and up in {"Y","Z"},"unsupported stage units/timeline")
    require(time is not None or all_samples or not samples,"animated source needs explicit --time or --all-samples")
    default_time=not samples and time is None
    authored_clock=set(samples)
    if time is not None:
        require(math.isfinite(time) and abs(time)<=1e9,"invalid selected time code")
        times=[float(time)]
    elif samples:
        if stage.HasAuthoredTimeCodeRange():
            for value in (stage.GetStartTimeCode(),stage.GetEndTimeCode()):
                require(math.isfinite(value) and abs(value)<=1e9,"invalid authored time range")
                samples.add(float(value))
        authored_clock=set(samples)
        if bake_step is not None:
            lo,hi=min(samples),max(samples)
            require(hi>lo and (hi-lo)/bake_step<=MAX_FRAMES-1,"skeletal resampling exceeds frame budget")
            for i in range(math.floor((hi-lo)/bake_step)+1):
                samples.add(lo+i*bake_step)
        times=sorted(samples)
    else:
        times=[0.]
    require(len(times)<=MAX_FRAMES,"timeline exceeds frame count budget")
    require(all(math.isfinite(t/tcps) for t in times),"invalid seconds")
    native=None
    if bake_skeleton:
        from usd_morph_source import prepare_shapes
        # Knot crossings are derived from original authored clocks, not rounded
        # float values sampled on the chosen bake grid. All meshes then evaluate
        # every time in the union, even a knot belonging to a sibling mesh.
        validation_times=sorted(authored_clock if all_samples else authored_clock|set(times))
        _,events,skeleton.baked_shapes=prepare_shapes(stage,skeleton,validation_times or times,tcps,require,
                                                        include_events=all_samples,native_clock=False)
        if all_samples:
            times=sorted(set(times)|events)
            require(len(times)<=MAX_FRAMES,"skeletal shape event budget")
            if skeleton.baked_shapes:
                _,_,skeleton.baked_shapes=prepare_shapes(stage,skeleton,times,tcps,require,include_events=False,native_clock=False)
    if native_skeleton:
        from usd_skeleton_native import NativeRig
        native=NativeRig(stage,skeleton,times,tcps,up,meters,require)
        times=[times[0]]
    stage_dir=Path(tempfile.mkdtemp(prefix=".black-usd-stage-",dir=output.parent))
    done=False
    try:
        frames=[];total_vertices=0;total_bytes=0
        for i,t in enumerate(times):
            value=Usd.TimeCode.Default() if default_time else Usd.TimeCode(t)
            parts,n=export_parts(stage,value,up,meters,UsdGeom,UsdShade,Gf,textures,skeleton,native)
            filename=f"frame-{i:06d}.glb"
            dst=stage_dir/filename
            glb_write(dst,parts,max_artifact_bytes-total_bytes,native)
            total_vertices+=n;total_bytes+=dst.stat().st_size
            require(total_vertices<=MAX_TOTAL_VERTICES and total_bytes<=max_artifact_bytes,"aggregate export budget exceeded")
            frames.append({"time_code":t,"seconds":t/tcps,"file":filename,"sha256":sha(dst),
                           "bytes":dst.stat().st_size,"parts":[p[0] for p in parts]})
        verify()
        require(sha(source,MAX_INPUT)==source_hash,"source changed during conversion")
        meta={"schema":"black.usd-bridge.v1","route":"optional-openusd-python-sdk",
              "sdk_version":"26.11","source_sha256":source_hash,"source_bytes":source.stat().st_size,
              "layer_dependencies":receipts,
              "up_axis":up,"meters_per_unit":meters,"time_codes_per_second":tcps,
              "interpolation":"discrete-evaluated-samples","default_time":default_time,"frames":frames}
        if bake_skeleton:meta["deformation"]="usdskel-dqs-baked" if "dualQuaternion" in skeleton.methods.values() else "usdskel-lbs-baked"
        if native_skeleton:
            meta["deformation"]="usdskel-native-rig"
            meta["interpolation"]="native-trs-tracks"
            meta["animation_time_codes"]=native.times
            meta["shape_event_time_codes"]=sorted(native.shape_event_times)
            meta["normal_policy"]="rigid-dqs-or-weighted-joint-inverse-transposes" if "dualQuaternion" in skeleton.methods.values() else "weighted-joint-inverse-transposes"
        if bake_step is not None:meta["bake_step_time_codes"]=bake_step
        (stage_dir/"manifest.json").write_text(json.dumps(meta,sort_keys=True,indent=2)+"\n",encoding="utf-8")
        require(not output.exists(),"output appeared during conversion")
        stage_dir.rename(output)
        done=True
        return meta
    finally:
        if not done:
            shutil.rmtree(stage_dir)

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source",type=Path)
    parser.add_argument("--output",type=Path,required=True)
    choice=parser.add_mutually_exclusive_group()
    choice.add_argument("--time",type=float,help="explicit USD time code, not seconds")
    choice.add_argument("--all-samples",action="store_true",help="emit bounded union of authored keys and range endpoints")
    parser.add_argument("--worker-timeout",type=float,default=60.,help="SDK worker wall-clock limit, seconds")
    parser.add_argument("--worker-memory-mib",type=int,default=3072,help="SDK worker process memory ceiling")
    parser.add_argument("--worker-log-kib",type=int,default=256,help="combined stdout/stderr limit")
    parser.add_argument("--worker-artifact-mib",type=int,default=128,help="verified GLB aggregate artifact limit")
    parser.add_argument("--bake-step",type=float,help="optional resample step in USD time codes (max 64 total samples)")
    parser.add_argument("--native-skeleton",action="store_true",help="explicit bounded editable UsdSkel rig and animation")
    parser.add_argument("--bake-skeleton",action="store_true",help="explicit bounded UsdSkel LBS geometry bake; not an editable rig")
    parser.add_argument("--strict-isolation",action="store_true",help="strict Linux OS isolation; never falls back")
    parser.add_argument("--internal-worker",action="store_true",help=argparse.SUPPRESS)
    parser.add_argument("--worker-gate",action="store_true",help=argparse.SUPPRESS)
    args=parse_cli(parser,"usd-bridge")
    try:
        if args.internal_worker:
            # Trust-bound worker script sets deterministic thread budget before
            # first SDK import; no caller-provided plugin/resolver overrides.
            os.environ["PXR_WORK_THREAD_LIMIT"]="2"
            if args.worker_gate:
                require(__import__("sys").stdin.buffer.read(1)==b"1","SDK worker launch gate refused")
            meta=import_asset(args.source,args.output,args.time,args.all_samples,args.worker_artifact_mib*1024*1024,args.bake_skeleton,args.bake_step,args.native_skeleton)
        else:
            require(not args.worker_gate,"invalid SDK worker invocation")
            from usd_worker_supervisor import import_supervised
            meta=import_supervised(args.source,args.output,time_code=args.time,all_samples=args.all_samples,
                timeout=args.worker_timeout,memory_mib=args.worker_memory_mib,log_kib=args.worker_log_kib,
                artifact_mib=args.worker_artifact_mib,strict=args.strict_isolation,bake_skeleton=args.bake_skeleton,bake_step=args.bake_step,native_skeleton=args.native_skeleton)
        kind="editable rig" if args.native_skeleton else "snapshot(s)"
        print(f"OpenUSD SDK bridge: {len(meta['frames'])} verified {kind}, {args.output/'manifest.json'}")
    except Exception as e:
        report_error("usd-bridge","OpenUSD bridge rejected",e)
        return 2
    return 0

if __name__=="__main__":
    raise SystemExit(main())
