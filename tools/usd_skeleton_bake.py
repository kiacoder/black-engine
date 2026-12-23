"""Explicit bounded UsdSkel LBS/DQS snapshot lane with mapped influences and source morphs."""
from __future__ import annotations
import math
from pxr import Gf, Usd, UsdGeom, UsdSkel, Vt

TYPES={"SkelRoot","Skeleton","SkelAnimation"}
RELATIONSHIPS={"skel:skeleton","skel:animationSource"}
SKIN_ATTRS={"primvars:skel:geomBindTransform","primvars:skel:jointIndices",
            "primvars:skel:jointWeights","primvars:skel:skinningMethod","skel:joints"}
SKIN_INDEX_ATTRS={"primvars:skel:jointIndices:indices","primvars:skel:jointWeights:indices"}
ATTRS={
    "SkelRoot":SKIN_ATTRS|SKIN_INDEX_ATTRS,
    "Xform":SKIN_ATTRS|SKIN_INDEX_ATTRS,
    "Skeleton":{"joints","bindTransforms","restTransforms"},
    "SkelAnimation":{"joints","translations","rotations","scales"},
    "Mesh":SKIN_ATTRS|SKIN_INDEX_ATTRS,
}
ANIM_ATTRS={"translations","rotations","scales"}
MAX_JOINTS=256
MAX_INFLUENCES=8
MAX_POINTS=500000

def checked_matrix(m,require,label):
    values=[float(m[r][c]) for r in range(4) for c in range(4)]
    require(all(math.isfinite(x) and abs(x)<=1e8 for x in values) and
            all(abs(values[r*4+3])<=1e-10 for r in range(3)) and abs(values[15]-1)<1e-10 and
            math.isfinite(m.GetDeterminant()) and m.GetDeterminant()>1e-12,
            f"unsupported singular/mirrored/nonaffine skeletal matrix: {label}")
    return m

def normal_matrix(m):
    return Gf.Matrix3d(*[float(m[r][c]) for r in range(3) for c in range(3)]).GetInverse().GetTranspose()

def checked_target(prim,name,kind,require):
    rel=prim.GetRelationship(name)
    targets=rel.GetTargets() if rel else []
    require(len(targets)==1 and targets[0].IsAbsolutePath() and targets[0].IsPrimPath(),
            f"{name} requires one local prim target: {prim.GetPath()}")
    target=prim.GetStage().GetPrimAtPath(targets[0])
    require(target and target.IsA(kind) and not target.IsInstance(),f"invalid {name} target: {targets[0]}")
    return target

def inherited_target(prim,name,kind,require,used):
    # Resolve nearest authored relationship; an explicit empty/malformed binding
    # must not silently fall through to an ancestor. Cross-check SDK resolution.
    owner=prim
    while owner and not owner.IsPseudoRoot():
        rel=owner.GetRelationship(name)
        if rel and rel.IsAuthored():
            require(owner.GetTypeName() in {"Mesh","Skeleton","SkelRoot","Xform"} and
                    "SkelBindingAPI" in owner.GetAppliedSchemas(),
                    f"invalid ancestral binding owner: {owner.GetPath()}")
            target=checked_target(owner,name,kind,require)
            api=UsdSkel.BindingAPI(prim)
            resolved=api.GetInheritedSkeleton().GetPrim() if kind==UsdSkel.Skeleton else api.GetInheritedAnimationSource()
            require(resolved==target,f"SDK inherited binding mismatch: {prim.GetPath()}")
            used.add((str(owner.GetPath()),name))
            return target
        owner=owner.GetParent()
    require(False,f"{name} requires one local prim target: {prim.GetPath()}")

def effective_skin_attr(prim,name,require,used,required=False,sdk_attr=None):
    """Validate the nearest composed authored provider and the SDK query owner."""
    owner=prim
    while owner and not owner.IsPseudoRoot():
        attr=owner.GetAttribute(name)
        if attr and attr.IsAuthored():
            require(owner.GetTypeName() in {"Mesh","SkelRoot","Xform"} and
                    "SkelBindingAPI" in owner.GetAppliedSchemas(),
                    f"invalid skin attribute owner: {attr.GetPath()}")
            require(attr.HasAuthoredValueOpinion() and attr.Get() is not None and not attr.GetTimeSamples(),
                    f"blocked, missing or animated skin attribute: {attr.GetPath()}")
            if sdk_attr is not None:
                require(sdk_attr and sdk_attr.GetPath()==attr.GetPath(),f"SDK skin attribute owner mismatch: {attr.GetPath()}")
            used.add(str(attr.GetPath()))
            return attr
        owner=owner.GetParent()
    require(not required and (sdk_attr is None or not sdk_attr or not sdk_attr.HasAuthoredValueOpinion()),
            f"missing explicit skin attribute: {prim.GetPath()}.{name}")
    return None

def validate_influence_table(pv,attr,width,row_count,require,used):
    """Bound and validate an indexed primvar as rows of elementSize values."""
    vals=attr.Get()
    require(vals is not None and 0<len(vals)<=MAX_POINTS*width and len(vals)%width==0,
            f"invalid effective skeletal influence table: {attr.GetPath()}")
    index_attr=pv.GetIndicesAttr()
    if index_attr and index_attr.IsAuthored():
        index=index_attr.Get()
        require(index_attr.GetPrim()==attr.GetPrim() and not index_attr.GetTimeSamples()
                and index is not None and pv.IsIndexed() and len(index)==row_count,
                f"invalid effective skeletal influence index cardinality: {attr.GetPath()}")
        unauthored=pv.GetUnauthoredValuesIndex()
        require(all(0<=i<len(vals)//width and i!=unauthored for i in index),
                f"invalid effective skeletal influence table index: {attr.GetPath()}")
        used.add(str(index_attr.GetPath()))
    else:
        require(not pv.IsIndexed() and len(vals)==row_count*width,
                f"invalid effective skeletal influence cardinality: {attr.GetPath()}")
    return vals

class SkeletonBake:
    def __init__(self,stage,require,native_mappings=False):
        self.require=require
        self.cache=UsdSkel.Cache()
        self.meshes={}
        self.joint_orders={}
        self.methods={}
        self.morph_meshes={}
        self.baked_shapes={}
        roots=[p for p in stage.Traverse() if p.IsA(UsdSkel.Root)]
        all_skeletons={str(p.GetPath()) for p in stage.Traverse() if p.IsA(UsdSkel.Skeleton)}
        all_animations={str(p.GetPath()) for p in stage.Traverse() if p.IsA(UsdSkel.Animation)}
        require((0<len(roots)<=32 and len(all_skeletons)<=32 and 0<len(all_animations)<=32) if native_mappings else
                (0<len(roots)<=32 and 0<len(all_skeletons)<=32 and 0<len(all_animations)<=32),"bounded skeletal root/skeleton/animation count")
        used_skeletons=set();used_animations=set();used_relationships=set();used_attributes=set()
        for root in roots:
            require(not any(root.GetPath().HasPrefix(other.GetPath()) for other in roots if other!=root),
                    "nested skeletal roots unsupported")
            require(self.cache.Populate(UsdSkel.Root(root),Usd.PrimDefaultPredicate),"skeletal cache populate failed")
            bindings=self.cache.ComputeSkelBindings(UsdSkel.Root(root),Usd.PrimDefaultPredicate)
            require(bindings or native_mappings,"skeletal root has no valid bindings")
            for binding in bindings:
                skel=binding.GetSkeleton();sp=skel.GetPrim();skelpath=str(sp.GetPath())
                require(skelpath not in used_skeletons,"duplicate skeleton binding")
                used_skeletons.add(skelpath)
                joints=skel.GetJointsAttr().Get()
                require(joints and len(joints)<=MAX_JOINTS and len(set(joints))==len(joints),"invalid skeletal joint budget/order")
                valid,why=UsdSkel.Topology(joints).Validate()
                require(valid,f"invalid skeletal topology: {why}")
                for attr in (skel.GetBindTransformsAttr(),skel.GetRestTransformsAttr()):
                    matrices=attr.Get()
                    require(matrices is not None and len(matrices)==len(joints),"invalid rest/bind matrix cardinality")
                    for m in matrices:checked_matrix(m,require,skelpath)
                ap=inherited_target(sp,"skel:animationSource",UsdSkel.Animation,require,used_relationships)
                used_animations.add(str(ap.GetPath()))
                anim=UsdSkel.Animation(ap)
                animated=list(anim.GetJointsAttr().Get() or [])
                require((bool(animated) and len(animated)==len(set(animated)) and set(animated)<=set(joints)) if native_mappings else animated==list(joints),
                        "invalid/custom animation joint order")
                attrs=[anim.GetTranslationsAttr(),anim.GetRotationsAttr(),anim.GetScalesAttr()]
                clocks=set().union(*(set(a.GetTimeSamples()) for a in attrs))
                require(clocks,"skeletal animation requires authored samples")
                for t in sorted(clocks):
                    self.check_animation(anim,Usd.TimeCode(t),len(animated))
                sq=self.cache.GetSkelQuery(skel)
                require(bool(sq) and list(sq.GetJointOrder())==list(joints) and sq.GetAnimQuery() and sq.GetAnimQuery().GetPrim()==ap,"invalid skeleton query or animation binding")
                targets=binding.GetSkinningTargets()
                require(targets,"skeleton has no skinned mesh")
                for target in targets:
                    mp=target if hasattr(target,"IsA") else target.GetPrim()
                    path=str(mp.GetPath())
                    require(mp.IsA(UsdGeom.Mesh) and path not in self.meshes,"invalid/duplicate skeletal mesh")
                    q=self.cache.GetSkinningQuery(mp)
                    require(bool(q) and q.HasJointInfluences() and (native_mappings or not q.GetJointMapper()) and
                            str(q.GetSkinningMethod()) in {"classicLinear","dualQuaternion"} and str(q.GetInterpolation()) in {"vertex","constant"},
                            f"unsupported skeletal influence mapping/method: {path}")
                    require(inherited_target(mp,"skel:skeleton",UsdSkel.Skeleton,require,used_relationships)==sp,
                            "skeletal binding mismatch")
                    ip=q.GetJointIndicesPrimvar();wp=q.GetJointWeightsPrimvar()
                    ia=effective_skin_attr(mp,"primvars:skel:jointIndices",require,used_attributes,True,ip.GetAttr())
                    wa=effective_skin_attr(mp,"primvars:skel:jointWeights",require,used_attributes,True,wp.GetAttr())
                    bind=effective_skin_attr(mp,"primvars:skel:geomBindTransform",require,used_attributes,True,q.GetGeomBindTransformAttr())
                    method=effective_skin_attr(mp,"primvars:skel:skinningMethod",require,used_attributes,False,q.GetSkinningMethodAttr())
                    palette=effective_skin_attr(mp,"skel:joints",require,used_attributes)
                    local=list(palette.Get()) if palette else []
                    if palette:
                        require(native_mappings and local and len(local)==len(set(local)) and set(local)<=set(joints)
                                and list(q.GetJointOrder())==local,"invalid effective joint order")
                    else:
                        require(not q.GetJointMapper(),"unexpected joint mapper without explicit effective palette")
                    width=q.GetNumInfluencesPerComponent()
                    require(1<=width<=MAX_INFLUENCES and ip.GetElementSize()==wp.GetElementSize()==width and
                            ip.GetInterpolation()==wp.GetInterpolation()==q.GetInterpolation(),
                            "invalid effective skeletal influence metadata")
                    # Validate actual effective rows before asking the SDK to expand/deform.
                    points=UsdGeom.Mesh(mp).GetPointsAttr().Get(Usd.TimeCode.EarliestTime())
                    require(points is not None and 0<len(points)<=MAX_POINTS,"invalid bound point count")
                    row_count=1 if str(q.GetInterpolation())=="constant" else len(points)
                    raw_ids=validate_influence_table(ip,ia,width,row_count,require,used_attributes)
                    raw_weights=validate_influence_table(wp,wa,width,row_count,require,used_attributes)
                    palette_size=len(local) if local else len(joints)
                    require(all(0<=j<palette_size for j in raw_ids) and
                            all(math.isfinite(float(w)) and 0<=w<=1 for w in raw_weights),
                            "invalid skeletal joint index/weight table")
                    require(all(abs(sum(raw_weights[i:i+width])-1)<1e-4 for i in range(0,len(raw_weights),width)),
                            "skeletal weight table rows not normalized")
                    require(method is None or str(method.Get())==str(q.GetSkinningMethod()),"unsupported effective skinning method")
                    self.methods[path]=str(q.GetSkinningMethod())
                    checked_matrix(bind.Get(),require,path)
                    self.joint_orders[path]=local
                    self.meshes[path]=(q,sq,anim,len(joints))
        if native_mappings:
            skeletal_animations=set(used_animations)
            for mp in stage.Traverse():
                path=str(mp.GetPath())
                if not mp.IsA(UsdGeom.Mesh) or path in self.meshes:continue
                api=UsdSkel.BindingAPI(mp)
                names=api.GetBlendShapesAttr();targets=api.GetBlendShapeTargetsRel()
                if not (names.HasAuthoredValueOpinion() or targets.IsAuthored()):continue
                require(names.HasAuthoredValueOpinion() and targets.IsAuthored() and
                        any(mp.GetPath().HasPrefix(root.GetPath()) for root in roots),"morph-only mesh requires explicit binding inside SkelRoot")
                q=self.cache.GetSkinningQuery(mp)
                require(q and not q.HasJointInfluences() and not api.GetSkeletonRel().IsAuthored() and not api.GetInheritedSkeleton() and
                        all(not a.IsAuthored() or a.GetName()=="skel:blendShapes" or "skel:" not in a.GetName() for a in mp.GetAttributes()),
                        "invalid joint binding on morph-only mesh")
                ap=inherited_target(mp,"skel:animationSource",UsdSkel.Animation,require,used_relationships)
                anim=UsdSkel.Animation(ap)
                if str(ap.GetPath()) not in skeletal_animations:
                    require(not any(a.HasAuthoredValueOpinion() for a in (anim.GetJointsAttr(),anim.GetTranslationsAttr(),anim.GetRotationsAttr(),anim.GetScalesAttr())),
                            "orphan skeletal tracks on morph-only animation")
                used_animations.add(str(ap.GetPath()))
                self.morph_meshes[path]=(mp,anim)
            for root in roots:
                require(any(stage.GetPrimAtPath(path).GetPath().HasPrefix(root.GetPath()) for path in set(self.meshes)|set(self.morph_meshes)),
                        "skeletal root has no valid bindings")
        require(used_skeletons==all_skeletons and used_animations==all_animations,"unresolved/orphan skeletal prim")
        require(0<len(self.meshes)+len(self.morph_meshes)<=128,"skeletal/morph mesh budget")
        for prim in stage.Traverse():
            path=str(prim.GetPath())
            has="SkelBindingAPI" in prim.GetAppliedSchemas()
            skeletal_attrs=any(a.IsAuthored() and ("skel:" in a.GetName()) for a in prim.GetAttributes())
            if prim.IsA(UsdGeom.Mesh) and (has or skeletal_attrs):
                require(path in self.meshes or path in self.morph_meshes,"unresolved authored skeletal mesh binding")
            for attr in prim.GetAttributes():
                if attr.GetName() in SKIN_ATTRS|SKIN_INDEX_ATTRS and attr.IsAuthored():
                    require(str(attr.GetPath()) in used_attributes,f"unresolved authored skin attribute: {attr.GetPath()}")
            for rel in prim.GetRelationships():
                if not rel.IsAuthored():continue
                if rel.GetName() in RELATIONSHIPS:
                    require((path,rel.GetName()) in used_relationships,
                            f"unresolved authored skeletal relationship: {path}.{rel.GetName()}")
    def check_animation(self,anim,time,n):
        req=self.require
        t=anim.GetTranslationsAttr().Get(time);r=anim.GetRotationsAttr().Get(time);s=anim.GetScalesAttr().Get(time)
        req(all(x is not None and len(x)==n for x in (t,r,s)),"invalid skeletal TRS cardinality")
        for p,q,v in zip(t,r,s):
            req(all(math.isfinite(float(x)) and abs(float(x))<=1e8 for x in p),"nonfinite animation translation")
            quat=[float(q.GetReal()),*map(float,q.GetImaginary())]
            req(all(math.isfinite(x) for x in quat) and abs(sum(x*x for x in quat)-1)<1e-3,"invalid animation quaternion")
            req(all(math.isfinite(float(x)) and 1e-5<=float(x)<=1e5 for x in v),"unsupported mirrored/singular animation scale")
    def evaluate(self,prim,source_points,time,cache,counts):
        req=self.require
        path=str(prim.GetPath())
        entry=self.meshes.get(path)
        shapes=self.baked_shapes.get(path)
        if entry is None and shapes is None:return None
        req(len(source_points)<=MAX_POINTS and all(x==3 for x in counts),"skeletal lane requires bounded triangles")
        req(all(len(p)==3 and all(math.isfinite(float(x)) and abs(float(x))<=1e8 for x in p) for p in source_points),"invalid skeletal point")
        mesh=UsdGeom.Mesh(prim);pv=UsdGeom.PrimvarsAPI(prim).GetPrimvar("normals")
        raw=None;face_varying=False
        corners=mesh.GetFaceVertexIndicesAttr().Get(time)
        if pv and pv.GetAttr().HasAuthoredValueOpinion():
            req(not mesh.GetNormalsAttr().HasAuthoredValueOpinion(),"duplicate skeletal normal stream")
            req(str(pv.GetInterpolation()) in {"vertex","varying","faceVarying"},"unsupported skeletal normal interpolation")
            face_varying=str(pv.GetInterpolation())=="faceVarying"
            req(pv.GetElementSize()==1,"unsupported skeletal normal element size")
            if pv.IsIndexed():
                table=pv.Get(time);index=pv.GetIndices(time)
                req(table is not None and index is not None and
                    all(0<=i<len(table) and i!=pv.GetUnauthoredValuesIndex() for i in index),
                    "invalid indexed skeletal normals")
            raw=pv.ComputeFlattened(time)
            req(raw is not None,"invalid indexed skeletal normals")
        elif mesh.GetNormalsAttr().HasAuthoredValueOpinion():
            req(str(mesh.GetNormalsInterpolation()) in {"vertex","varying","faceVarying"},"unsupported skeletal normal interpolation")
            face_varying=str(mesh.GetNormalsInterpolation())=="faceVarying"
            raw=mesh.GetNormalsAttr().Get(time)
            req(raw is not None,"invalid skeletal normal stream")
        points=Vt.Vec3fArray(source_points)
        normals=None
        if raw is not None:
            req(len(raw)==(len(corners) if face_varying else len(points)) and all(all(math.isfinite(float(c)) for c in v) and sum(float(c)**2 for c in v)>1e-14 for v in raw),"invalid skeletal normals")
            normals=Vt.Vec3fArray(raw)
        if shapes:
            streams,rows=shapes
            req(not mesh.GetPointsAttr().GetTimeSamples(),"baked morph requires static source points")
            req(normals is not None,"baked morph requires authored normals")
            req(time.GetValue() in rows,"missing baked morph clock")
            for coefficient,(offsets,normal_offsets) in zip(rows[time.GetValue()],streams):
                if coefficient==0:continue
                for i,offset in offsets.items():points[i]=points[i]+offset*coefficient
                if face_varying:
                    for c,i in enumerate(corners):
                        if i in normal_offsets:normals[c]=normals[c]+normal_offsets[i]*coefficient
                else:
                    for i,offset in normal_offsets.items():normals[i]=normals[i]+offset*coefficient
        if entry is None:
            return points,normals,face_varying,cache.GetLocalToWorldTransform(prim)
        q,sq,anim,n=entry
        self.check_animation(anim,time,len(anim.GetJointsAttr().Get()))
        ids,weights=q.ComputeVaryingJointInfluences(len(points),time)
        width=q.GetNumInfluencesPerComponent()
        local=self.joint_orders[path]
        full=list(sq.GetJointOrder())
        remap=[full.index(j) for j in local] if local else list(range(n))
        req(len(ids)==len(weights)==len(points)*width and
            all(0<=j<len(remap) for j in ids) and all(math.isfinite(float(w)) and 0<=w<=1 for w in weights),"invalid skeletal joint index/weight stream")
        req(all(abs(sum(weights[i:i+width])-1)<1e-4 for i in range(0,len(weights),width)),"skeletal weights not normalized")
        xforms=sq.ComputeSkinningTransforms(time)
        req(len(xforms)==n,"invalid skeletal transform count")
        for m in xforms:checked_matrix(m,req,str(sq.GetPrim().GetPath()))
        bind=checked_matrix(q.GetGeomBindTransform(time),req,path)
        req(q.ComputeSkinnedPoints(xforms,points,time),"SDK skin point deformation failed")
        if normals is not None:
            # ComputeSkinnedPoints applies the query's mesh-local joint mapper.
            # The low-level normal API does not, so map its matrix palette explicitly.
            mapped_normals=Vt.Matrix3dArray([normal_matrix(xforms[j]) for j in remap])
            # Python SDK exposes SkinNormals but not SkinFaceVaryingNormals.
            # Expand the validated point influence rows in original corner order.
            # This is bounded by the existing polygon corner and influence caps.
            if face_varying:
                ids=Vt.IntArray([ids[i*width+j] for i in corners for j in range(width)])
                weights=Vt.FloatArray([weights[i*width+j] for i in corners for j in range(width)])
            req(UsdSkel.SkinNormals(self.methods[path],normal_matrix(bind),mapped_normals,ids,weights,width,normals,True),"SDK skin normal deformation failed")
        return points,normals,face_varying,cache.GetLocalToWorldTransform(sq.GetPrim())
