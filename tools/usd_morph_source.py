"""Shared bounded UsdSkel shape validation and SDK weight resolution."""
import math,struct
from pxr import Usd,UsdGeom,UsdSkel,Vt

def prepare_shapes(stage,skeleton,times,tcps,require,*,include_events=True,native_clock=True):
    times=list(times)
    interpolation="STEP" if stage.GetInterpolationType()==Usd.InterpolationTypeHeld else "LINEAR"
    time=Usd.TimeCode(times[0])
    shape_event_times=set(times)
    shapes={};baked_rows={}
    used_shapes=set();used_anim_shapes={};total_shape_points=0
    meshes=[(path,q.GetPrim(),anim) for path,(q,sq,anim,n) in skeleton.meshes.items()]
    meshes.extend((path,mp,anim) for path,(mp,anim) in skeleton.morph_meshes.items())
    for mesh_path,mp,anim in meshes:
        api=UsdSkel.BindingAPI(mp)
        names=list(api.GetBlendShapesAttr().Get() or [])
        targets=api.GetBlendShapeTargetsRel().GetTargets()
        anim_names=list(anim.GetBlendShapesAttr().Get() or [])
        if names or targets:
            require(0<len(names)<=64 and len(names)==len(targets)==len(set(names)) and len(set(targets))==len(targets),
                    "invalid blend shape name/target cardinality")
            require(0<len(anim_names)<=64 and len(set(anim_names))==len(anim_names) and set(names)<=set(anim_names),
                    "unmapped or duplicate animation blend shape")
            used_anim_shapes.setdefault(str(anim.GetPath()),set()).update(names)
            points=UsdGeom.Mesh(mp).GetPointsAttr().Get(time)
            require(points is not None,"missing blend shape source points")
            streams=[];expanded_names=[];drivers=[];knots=[];subshape_map={};subshape_base=0
            for name,target in zip(names,targets):
                require(target.IsAbsolutePath() and target.IsPrimPath(),"nonlocal blend shape target")
                prim=stage.GetPrimAtPath(target)
                require(prim and prim.IsA(UsdSkel.BlendShape) and not prim.IsInstance(),"invalid blend shape target")
                used_shapes.add(str(target))
                shape=UsdSkel.BlendShape(prim)
                inbetweens=list(shape.GetAuthoredInbetweens())
                authored_attrs={a.GetName() for a in prim.GetAttributes() if a.IsAuthored() and a.GetName().startswith("inbetweens:")}
                expected_attrs=set()
                entries=[(0.,None,None,None),(1.,str(name),shape.GetOffsetsAttr().Get(),shape.GetNormalOffsetsAttr().Get())]
                for ib in inbetweens:
                    attr=ib.GetAttr()
                    require(ib.HasAuthoredWeight(),"missing inbetween weight metadata")
                    weight=float(ib.GetWeight())
                    require(math.isfinite(weight) and abs(weight)<=100 and weight not in {0.,1.},"invalid inbetween weight")
                    expected_attrs.add(attr.GetName())
                    normals_attr=ib.GetNormalOffsetsAttr()
                    if normals_attr and normals_attr.IsAuthored():expected_attrs.add(normals_attr.GetName())
                    entries.append((weight,str(name)+"@"+attr.GetName(),ib.GetOffsets(),ib.GetNormalOffsets()))
                require(authored_attrs==expected_attrs,"unrecognized authored inbetween attribute")
                entries.sort(key=lambda row:row[0])
                require(len({row[0] for row in entries})==len(entries),"duplicate inbetween weight")
                require(len(expanded_names)+len(entries)-1<=64,"expanded blend shape target budget")
                total_shape_points+=len(points)*(len(entries)-1)
                require(total_shape_points<=1_000_000,"blend shape point budget")
                ids=shape.GetPointIndicesAttr().Get()
                ids=list(ids) if ids is not None and len(ids) else list(range(len(points)))
                require(len(ids)==len(set(ids)) and all(0<=i<len(points) for i in ids),"invalid sparse blend shape indices")
                knots.append([row[0] for row in entries])
                for j,(weight,label,offsets,normal_offsets) in enumerate(entries):
                    if label is None:continue
                    require(offsets is not None and len(offsets)==len(ids),"invalid blend shape offsets")
                    require(normal_offsets is None or len(normal_offsets) in {0,len(ids)},"invalid blend shape normal offset count")
                    for stream in (offsets,normal_offsets or []):
                        require(all(all(math.isfinite(float(x)) and abs(float(x))<=1e8 for x in v) for v in stream),"nonfinite blend shape delta")
                    subshape_map[subshape_base+j]=len(streams)
                    streams.append((dict(zip(ids,offsets)),dict(zip(ids,normal_offsets or []))))
                    expanded_names.append(label)
                    drivers.append({"name":str(name),"knot":weight})
                subshape_base+=len(entries)
            require(len(set(expanded_names))==len(expanded_names),"duplicate expanded morph names")
            def source_weights(t):
                weights=anim.GetBlendShapeWeightsAttr().Get(Usd.TimeCode(t))
                require(weights is not None and len(weights)==len(anim_names) and all(math.isfinite(float(w)) and abs(float(w))<=100 for w in weights),"invalid authored blend shape weights")
                return [float(weights[anim_names.index(name)]) for name in names]
            shape_times=set(times)
            if include_events and interpolation=="LINEAR":
                for left,right in zip(times,times[1:]):
                    a,b=source_weights(left),source_weights(right)
                    for x,y,levels in zip(a,b,knots):
                        if x!=y and len(levels)>2:
                            for level in levels:
                                if min(x,y)<level<max(x,y):
                                    shape_times.add(left+(right-left)*(level-x)/(y-x))
                                    require(len(shape_times)<=256,"inbetween event budget")
            shape_times=sorted(shape_times)
            shape_event_times.update(shape_times)
            require(len(shape_event_times)<=256,"aggregate inbetween event budget")
            clock=[struct.unpack("<f",struct.pack("<f",(t-times[0])/tcps))[0] for t in shape_times] if native_clock else []
            require(all(x<y for x,y in zip(clock,clock[1:])),"inbetween float timeline collision")
            query=UsdSkel.BlendShapeQuery(api)
            require(query.GetNumSubShapes()==subshape_base,"SDK subshape cardinality mismatch")
            values=[]
            for t in shape_times:
                weights=source_weights(t)
                resolved,blend_ids,subids=query.ComputeSubShapeWeights(Vt.FloatArray(weights))
                row=[0.]*len(streams)
                for w,parent,sub in zip(resolved,blend_ids,subids):
                    require(sub in subshape_map and query.GetBlendShapeIndex(sub)==parent and math.isfinite(float(w)) and abs(float(w))<=1e4,"invalid resolved inbetween coefficient")
                    row[subshape_map[sub]]=float(w)
                values.append(row)
            shapes[mesh_path]=(expanded_names,values,streams,clock,drivers)
            baked_rows[mesh_path]=(streams,dict(zip(shape_times,values)))

    require(used_shapes=={str(p.GetPath()) for p in stage.Traverse() if p.IsA(UsdSkel.BlendShape)},"orphan blend shape")
    for prim in stage.Traverse():
        rel=prim.GetRelationship("skel:blendShapeTargets")
        if rel and rel.IsAuthored():
            require(str(prim.GetPath()) in shapes,"unrepresented blend shape target relationship")
        if prim.IsA(UsdSkel.Animation):
            anim=UsdSkel.Animation(prim)
            names=set(anim.GetBlendShapesAttr().Get() or [])
            require(names==used_anim_shapes.get(str(prim.GetPath()),set()),"unrepresented animation blend shape")
            require(bool(names) or not anim.GetBlendShapeWeightsAttr().HasAuthoredValueOpinion(),"unmapped blend shape weights")
    return shapes,shape_event_times,baked_rows
