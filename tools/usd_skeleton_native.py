"""Bounded editable USD LBS rig conversion. No baked vertex animation."""
from pxr import Gf, Usd, UsdGeom, UsdSkel, Vt
import math,struct
from usd_skeleton_bake import checked_matrix,MAX_POINTS

def matrix_values(m):
    return [float(m[r][c]) for r in range(4) for c in range(4)]

def quat(q):
    v=[*map(float,q.GetImaginary()),float(q.GetReal())]
    n=math.sqrt(sum(x*x for x in v))
    return [x/n for x in v]

class NativeRig:
    def __init__(self,stage,skeleton,times,tcps,up,meters,require):
        self.require=require
        self.skeleton=skeleton
        self.up=up
        self.meters=meters
        # Row-vector source-to-engine basis C. p_engine=p_source*C;
        # M_engine=C^-1*M_source*C. Uniform unit scaling commutes with rotation.
        if up=="Z":
            self.basis=Gf.Matrix4d(meters,0,0,0,0,0,-meters,0,0,meters,0,0,0,0,0,1)
        else:
            self.basis=Gf.Matrix4d(meters,0,0,0,0,meters,0,0,0,0,meters,0,0,0,0,1)
        self.inv_basis=self.basis.GetInverse()
        self.times=list(times)
        self.shape_event_times=set(times)
        self.seconds=[(t-times[0])/tcps for t in times]
        require(len(times)>=2 and all(a<b for a,b in zip(self.seconds,self.seconds[1:])),"native rig needs distinct animation times")
        packed=[struct.unpack("<f",struct.pack("<f",t))[0] for t in self.seconds]
        require(all(a<b for a,b in zip(packed,packed[1:])),"native animation float timeline collision")
        self.seconds=packed
        self.interpolation="STEP" if stage.GetInterpolationType()==Usd.InterpolationTypeHeld else "LINEAR"
        self.rigs={}
        self.shapes={}
        self.rigid_nodes={}
        self.rigid_meshes={}
        animated_xforms=set()
        used_shapes=set();used_anim_shapes={};total_shape_points=0
        for prim in stage.Traverse():
            for a in prim.GetAttributes():
                if a.GetTimeSamples():
                    if prim.GetTypeName() in {"Xform","Mesh"} and a.GetName().startswith("xformOp:"):
                        animated_xforms.add(str(prim.GetPath()))
                    else:
                        require(str(prim.GetTypeName())=="SkelAnimation" and a.GetName() in {"translations","rotations","scales","blendShapeWeights"},"native rig requires static non-TRS scene attributes")
        time=Usd.TimeCode(times[0])
        xcache=UsdGeom.XformCache(time)
        entries=[(path,q.GetPrim(),sq,anim,n) for path,(q,sq,anim,n) in skeleton.meshes.items()]
        entries.extend((path,mp,None,anim,0) for path,(mp,anim) in skeleton.morph_meshes.items())
        for mesh_path,mp,sq,anim,n in entries:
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
                shape_times=set(self.times)
                if self.interpolation=="LINEAR":
                    for left,right in zip(self.times,self.times[1:]):
                        a,b=source_weights(left),source_weights(right)
                        for x,y,levels in zip(a,b,knots):
                            if x!=y and len(levels)>2:
                                for level in levels:
                                    if min(x,y)<level<max(x,y):
                                        shape_times.add(left+(right-left)*(level-x)/(y-x))
                                        require(len(shape_times)<=256,"inbetween event budget")
                shape_times=sorted(shape_times)
                self.shape_event_times.update(shape_times)
                require(len(self.shape_event_times)<=256,"aggregate inbetween event budget")
                clock=[struct.unpack("<f",struct.pack("<f",(t-self.times[0])/tcps))[0] for t in shape_times]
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
                self.shapes[mesh_path]=(expanded_names,values,streams,clock,drivers)
            if sq is None:continue
            path=str(sq.GetPrim().GetPath())
            if path in self.rigs:continue
            skel=UsdSkel.Skeleton(sq.GetPrim())
            joints=list(skel.GetJointsAttr().Get())
            parents=list(UsdSkel.Topology(joints).GetParentIndices())
            rests=skel.GetRestTransformsAttr().Get()
            tr,ro,sc=UsdSkel.DecomposeTransforms(rests)
            rebuild=UsdSkel.MakeTransforms(tr,ro,sc)
            require(all(max(abs(a-b) for a,b in zip(matrix_values(x),matrix_values(y)))<2e-5 for x,y in zip(rests,rebuild)),"native rig rest shear or nonrepresentable scale")
            root=checked_matrix(xcache.GetLocalToWorldTransform(sq.GetPrim()),require,path)
            values=[]
            for t in times:
                tc=Usd.TimeCode(t)
                animated=list(anim.GetJointsAttr().Get());skeleton.check_animation(anim,tc,len(animated))
                sample=(anim.GetTranslationsAttr().Get(tc),anim.GetRotationsAttr().Get(tc),anim.GetScalesAttr().Get(tc))
                if animated!=list(joints):
                    mapped=[list(tr),list(ro),list(sc)]
                    for k in range(3):
                        for src,joint in enumerate(animated):mapped[k][joints.index(joint)]=sample[k][src]
                    sample=tuple(mapped)
                values.append(sample)
            # Keep original authored scale clocks as separate tracks: inserting
            # a shape or unrelated joint event would round the intermediate
            # half value and change subsequent interpolation.
            scale_attr=anim.GetScalesAttr()
            scale_times=scale_attr.GetTimeSamples()
            scale_clock=[struct.unpack("<f",struct.pack("<f",(t-self.times[0])/tcps))[0] for t in scale_times]
            require(all(x<y for x,y in zip(scale_clock,scale_clock[1:])),"scale float timeline collision")
            scale_values=[scale_attr.Get(Usd.TimeCode(t)) for t in scale_times]
            self.rigs[path]=(joints,parents,tr,ro,sc,root,skel.GetBindTransformsAttr().Get(),values,list(anim.GetJointsAttr().Get()),scale_clock,scale_values)
        require(used_shapes=={str(p.GetPath()) for p in stage.Traverse() if p.IsA(UsdSkel.BlendShape)},"orphan blend shape")
        self.prepare_rigid(stage,animated_xforms,tcps)
        for prim in stage.Traverse():
            rel=prim.GetRelationship("skel:blendShapeTargets")
            if rel and rel.IsAuthored():
                require(str(prim.GetPath()) in self.shapes,"unrepresented blend shape target relationship")
            if prim.IsA(UsdSkel.Animation):
                anim=UsdSkel.Animation(prim)
                names=set(anim.GetBlendShapesAttr().Get() or [])
                require(names==used_anim_shapes.get(str(prim.GetPath()),set()),"unrepresented animation blend shape")
                require(bool(names) or not anim.GetBlendShapeWeightsAttr().HasAuthoredValueOpinion(),"unmapped blend shape weights")
    def prepare_rigid(self,stage,animated,tcps):
        req=self.require
        if not animated:return
        used=set()
        def lineage(prim):
            paths=[]
            while prim and not prim.IsPseudoRoot():
                if UsdGeom.Xformable(prim):paths.append(prim)
                prim=prim.GetParent()
            return list(reversed(paths))
        for path,(_,sq,_,_) in self.skeleton.meshes.items():
            for p in (stage.GetPrimAtPath(path),sq.GetPrim()):
                req(not any(str(node.GetPath()) in animated for node in lineage(p)),"animated skinned mesh/skeleton ancestry unsupported")
        def register(prim,parent):
            path=str(prim.GetPath())
            if path in self.rigid_nodes:return path
            x=UsdGeom.Xformable(prim)
            req(not x.GetResetXformStack(),"animated scene resetXformStack unsupported")
            if path not in animated:
                m=checked_matrix(x.GetLocalTransformation(Usd.TimeCode(self.times[0])),req,path)
                self.rigid_nodes[path]=(parent,self.convert_matrix(m),None)
            else:
                ops=x.GetOrderedXformOps()
                order={UsdGeom.XformOp.TypeTranslate:0,UsdGeom.XformOp.TypeOrient:1,UsdGeom.XformOp.TypeScale:2}
                req(ops and all(op.GetOpType() in order and not op.IsInverseOp() and op.GetPrecision()!=UsdGeom.XformOp.PrecisionHalf for op in ops),
                    "animated rigid transform requires float/double ordered translate/orient/scale")
                keys=[order[op.GetOpType()] for op in ops]
                req(keys==sorted(set(keys)),"unsupported animated rigid transform order/pivots")
                req({a.GetName() for a in prim.GetAttributes() if a.GetTimeSamples()}<={op.GetAttr().GetName() for op in ops},
                    "unrepresented animated transform op")
                trs=[([0.,0.,0.],None),([0.,0.,0.,1.],None),([1.,1.,1.],None)]
                for op,k in zip(ops,keys):
                    prop=("translation","rotation","scale")[k]
                    def convert(t):
                        v=op.Get(Usd.TimeCode(t))
                        req(v is not None,"missing rigid transform sample")
                        if k==1:
                            raw=[float(v.GetReal()),*map(float,v.GetImaginary())]
                            req(all(math.isfinite(z) for z in raw) and abs(sum(z*z for z in raw)-1)<1e-3,"invalid rigid orient quaternion")
                            value=self.vector(quat(v),prop)
                        else:
                            value=self.vector(v,prop)
                            if k==2:req(all(1e-5<=z<=1e5 for z in value),"invalid rigid scale")
                        return value
                    initial=convert(self.times[0])
                    samples=op.GetAttr().GetTimeSamples()
                    track=None
                    if samples:
                        times=sorted(set(samples)|{self.times[0],self.times[-1]})
                        clock=[struct.unpack("<f",struct.pack("<f",(t-self.times[0])/tcps))[0] for t in times]
                        req(all(a<b for a,b in zip(clock,clock[1:])),"rigid float timeline collision")
                        values=[convert(t) for t in times]
                        if k==1:
                            for i in range(1,len(values)):
                                if sum(a*b for a,b in zip(values[i-1],values[i]))<0:values[i]=[-a for a in values[i]]
                        track=(clock,[v for row in values for v in row])
                    trs[k]=(initial,track)
                for t in self.times:checked_matrix(x.GetLocalTransformation(Usd.TimeCode(t)),req,path)
                self.rigid_nodes[path]=(parent,None,trs);used.add(path)
            req(len(self.rigid_nodes)<=1024,"native rigid hierarchy budget")
            return path
        for prim in stage.Traverse():
            path=str(prim.GetPath())
            if not prim.IsA(UsdGeom.Mesh) or path in self.skeleton.meshes:continue
            chain=lineage(prim)
            if not any(str(node.GetPath()) in animated for node in chain):continue
            parent=None
            for node in chain:parent=register(node,parent)
            self.rigid_meshes[path]=parent
        req(used==animated,"orphan or unrepresented animated rigid transform")

    def rigid_mesh(self,prim):
        return self.rigid_meshes.get(str(prim.GetPath()))

    def mesh_shapes(self,prim,points):
        return self.shapes.get(str(prim.GetPath()))
    def convert_matrix(self,m):
        result=self.inv_basis*m*self.basis
        checked_matrix(result,self.require,"native coordinate conversion")
        return matrix_values(result)
    def vector(self,v,kind):
        values=list(map(float,v))
        if self.up=="Z":
            values=[values[0],values[2],values[1] if kind=="scale" else -values[1],*values[3:]]
        if kind=="translation":values=[x*self.meters for x in values]
        self.require(all(math.isfinite(x) and abs(x)<=1e8 for x in values),"native coordinate conversion overflow")
        return values

    def mesh_data(self,prim,points,time,counts):
        entry=self.skeleton.meshes.get(str(prim.GetPath()))
        if entry is None:return None
        q,sq,anim,n=entry
        req=self.require
        req(len(points)<=MAX_POINTS and all(c==3 for c in counts),"native rig requires bounded triangles")
        ids,weights=q.ComputeVaryingJointInfluences(len(points),time)
        width=q.GetNumInfluencesPerComponent()
        local=list(UsdSkel.BindingAPI(prim).GetJointsAttr().Get() or [])
        full=list(sq.GetJointOrder())
        remap=[full.index(j) for j in local] if local else list(range(n))
        req(len(ids)==len(weights)==len(points)*width and all(0<=j<len(remap) for j in ids) and all(math.isfinite(float(w)) and 0<=w<=1 for w in weights),"invalid native joint index/weight stream")
        req(all(abs(sum(weights[i:i+width])-1)<1e-4 for i in range(0,len(weights),width)),"native skeletal weights not normalized")
        ids=[remap[j] for j in ids]
        # A geometry's bind transform is applied just once before skinning.
        return checked_matrix(q.GetGeomBindTransform(time),req,str(prim.GetPath())),str(sq.GetPrim().GetPath()),ids,weights,width

    def attach(self,doc,parts,pack):
        nodes=doc["nodes"];roots=doc["scenes"][0]["nodes"]
        skins=[];channels=[];samplers=[];index={}
        clock=pack(self.seconds,"SCALAR",1,None,5126)
        doc["accessors"][clock].update(min=[self.seconds[0]],max=[self.seconds[-1]])
        for path,(joints,parents,tr,ro,sc,root,bind,values,animated,scale_clock,scale_values) in sorted(self.rigs.items()):
            root_id=len(nodes)
            nodes.append({"name":path,"matrix":self.convert_matrix(root),"children":[]});roots.append(root_id)
            palette=[]
            source_scale_clock=clock
            if len(scale_clock)>=2 and scale_clock!=self.seconds:
                source_scale_clock=pack(scale_clock,"SCALAR",1,None,5126)
                doc["accessors"][source_scale_clock].update(min=[scale_clock[0]],max=[scale_clock[-1]])
            for j,name in enumerate(joints):
                i=len(nodes);palette.append(i)
                nodes.append({"name":str(name),"translation":self.vector(tr[j],"translation"),"rotation":self.vector(quat(ro[j]),"rotation"),"scale":self.vector(sc[j],"scale")})
                parent=root_id if parents[j]<0 else palette[parents[j]]
                nodes[parent].setdefault("children",[]).append(i)
                for k,prop,width in ((0,"translation",3),(1,"rotation",4),(2,"scale",3)):
                    stream=[]
                    previous=None
                    for sample in values:
                        v=self.vector(quat(sample[k][j]) if k==1 else sample[k][j],prop)
                        if k==1 and previous is not None and sum(a*b for a,b in zip(v,previous))<0:v=[-x for x in v]
                        previous=v;stream.extend(v)
                    sampler=len(samplers)
                    use_half=k==2 and name in animated and len(scale_clock)>=2 and self.interpolation=="LINEAR"
                    input_clock=source_scale_clock if use_half else clock
                    if use_half:
                        src=animated.index(name)
                        stream=[v for sample in scale_values for v in self.vector(sample[src],"scale")]
                    samplers.append({"input":input_clock,"output":pack(stream,"VEC"+str(width),width,None,5126),"interpolation":self.interpolation})
                    if use_half:samplers[-1]["extras"]={"blackUsdHalfScale":True}
                    channels.append({"sampler":sampler,"target":{"node":i,"path":prop}})
            inverse=pack([v for m in bind for v in self.convert_matrix(m.GetInverse())],"MAT4",16,None,5126)
            index[path]=len(skins)
            skins.append({"name":path,"joints":palette,"skeleton":root_id,"inverseBindMatrices":inverse})
        rigid_index={}
        for path,(parent,matrix,trs) in self.rigid_nodes.items():
            node_id=len(nodes);rigid_index[path]=node_id
            node={"name":path,"children":[]}
            if matrix is not None:node["matrix"]=matrix
            else:
                for k,prop in enumerate(("translation","rotation","scale")):
                    initial,track=trs[k];node[prop]=initial
                    if track:
                        times,values=track
                        width=4 if k==1 else 3
                        tc=clock
                        if times!=self.seconds:
                            tc=pack(times,"SCALAR",1,None,5126)
                            doc["accessors"][tc].update(min=[times[0]],max=[times[-1]])
                        sampler=len(samplers)
                        samplers.append({"input":tc,"output":pack(values,"VEC"+str(width),width,None,5126),"interpolation":self.interpolation})
                        channels.append({"sampler":sampler,"target":{"node":node_id,"path":prop}})
            nodes.append(node)
            if parent is None:roots.append(node_id)
            else:nodes[rigid_index[parent]]["children"].append(node_id)
        for i,(_,part) in enumerate(parts):
            if "rig" in part:nodes[i]["skin"]=index[part["rig"]]
            if "rigid_parent" in part:
                roots.remove(i);nodes[rigid_index[part["rigid_parent"]]]["children"].append(i)
            if "shape_weights" in part:
                values=part["shape_weights"]
                shape_clock=clock
                if part["shape_clock"]!=self.seconds:
                    shape_clock=pack(part["shape_clock"],"SCALAR",1,None,5126)
                    doc["accessors"][shape_clock].update(min=[part["shape_clock"][0]],max=[part["shape_clock"][-1]])
                sampler=len(samplers)
                samplers.append({"input":shape_clock,"output":pack([w for row in values for w in row],"SCALAR",1,None,5126),"interpolation":self.interpolation})
                channels.append({"sampler":sampler,"target":{"node":i,"path":"weights"}})
        if skins:doc["skins"]=skins
        doc["animations"]=[{"name":"USD animation","channels":channels,"samplers":samplers}]
