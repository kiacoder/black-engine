"""Bounded editable USD LBS and rigid DQS rig conversion. No baked vertex animation."""
from pxr import Gf, Usd, UsdGeom, UsdSkel, Vt
import math,struct
from usd_skeleton_bake import checked_matrix,MAX_POINTS

def matrix_values(m):
    return [float(m[r][c]) for r in range(4) for c in range(4)]

def rigid_matrix(m,require,label):
    checked_matrix(m,require,label)
    axes=[Gf.Vec3d(*[float(m[r][c]) for c in range(3)]) for r in range(3)]
    require(all(abs(Gf.Dot(axes[r],axes[c])-(1 if r==c else 0))<1e-5 for r in range(3) for c in range(3)),
            f"native DQS requires rigid joint and skeleton transforms; use explicit bake: {label}")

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
        self.rigid_chain_keys=0
        self.animated_rig_roots={}
        self.rigid_meshes={}
        animated_xforms=set()
        for prim in stage.Traverse():
            for a in prim.GetAttributes():
                if a.GetTimeSamples():
                    if prim.GetTypeName() in {"Xform","Mesh","SkelRoot","Skeleton"} and a.GetName().startswith("xformOp:"):
                        animated_xforms.add(str(prim.GetPath()))
                    else:
                        require(str(prim.GetTypeName())=="SkelAnimation" and a.GetName() in {"translations","rotations","scales","blendShapeWeights"},"native rig requires static non-TRS scene attributes")
        from usd_morph_source import prepare_shapes
        self.shapes,self.shape_event_times,_=prepare_shapes(stage,skeleton,times,tcps,require)
        time=Usd.TimeCode(times[0])
        xcache=UsdGeom.XformCache(time)
        entries=[(path,q.GetPrim(),sq,anim,n) for path,(q,sq,anim,n) in skeleton.meshes.items()]
        entries.extend((path,mp,None,anim,0) for path,(mp,anim) in skeleton.morph_meshes.items())
        dqs_rigs={str(sq.GetPrim().GetPath()) for path,q,sq,anim,n in entries if sq is not None and skeleton.methods[path]=="dualQuaternion"}
        for mesh_path,mp,sq,anim,n in entries:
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
            if path in dqs_rigs:
                for m in list(rests)+list(skel.GetBindTransformsAttr().Get()):rigid_matrix(m,require,path)
                require(all(all(abs(float(x)-1)<1e-6 for x in v) for v in sc),"native DQS requires unit rest scale")
                scale_attr=anim.GetScalesAttr()
                for t in scale_attr.GetTimeSamples():
                    require(all(all(abs(float(x)-1)<1e-6 for x in v) for v in scale_attr.Get(Usd.TimeCode(t))),
                            "native DQS requires unit animated joint scale; use explicit bake")
                owner=sq.GetPrim()
                while owner and not owner.IsPseudoRoot():
                    xf=UsdGeom.Xformable(owner)
                    if xf:
                        for op in xf.GetOrderedXformOps():
                            if op.GetAttr().GetTimeSamples():
                                require("scale" not in str(op.GetOpType()).lower() and "transform" not in str(op.GetOpType()).lower(),
                                        "native DQS does not support animated ancestral scale/matrix; use explicit bake")
                        for t in times:rigid_matrix(xf.GetLocalTransformation(Usd.TimeCode(t)),require,str(owner.GetPath()))
                        if xf.GetResetXformStack():break
                    owner=owner.GetParent()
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
        self.prepare_rigid(stage,animated_xforms,tcps)
    def prepare_rigid(self,stage,animated,tcps):
        req=self.require
        if not animated:return
        used=set()
        def lineage(prim):
            paths=[]
            while prim and not prim.IsPseudoRoot():
                x=UsdGeom.Xformable(prim)
                if x:
                    paths.append(prim)
                    if x.GetResetXformStack():break
                prim=prim.GetParent()
            return list(reversed(paths))
        def register(prim,parent):
            path=str(prim.GetPath())
            if path in self.rigid_nodes:return path
            x=UsdGeom.Xformable(prim)
            if x.GetResetXformStack():parent=None
            if path not in animated:
                m=checked_matrix(x.GetLocalTransformation(Usd.TimeCode(self.times[0])),req,path)
                self.rigid_nodes[path]=(parent,self.convert_matrix(m),None)
            else:
                ops=x.GetOrderedXformOps()
                order={UsdGeom.XformOp.TypeTranslate:0,UsdGeom.XformOp.TypeOrient:1,UsdGeom.XformOp.TypeScale:2}
                req(ops and {a.GetName() for a in prim.GetAttributes() if a.GetTimeSamples()}<={op.GetAttr().GetName() for op in ops},
                    "unrepresented animated transform op")
                canonical=all(op.GetOpType() in order and not op.IsInverseOp() and op.GetPrecision()!=UsdGeom.XformOp.PrecisionHalf for op in ops)
                keys=[order[op.GetOpType()] for op in ops] if canonical else []
                if not canonical or keys!=sorted(set(keys)):
                    from usd_rigid_stack import encode_stack
                    for t in self.times:checked_matrix(x.GetLocalTransformation(Usd.TimeCode(t)),req,path)
                    encode_stack(self,prim,parent,ops,tcps)
                    used.add(path)
                    return path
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
        # UsdSkel deformation is in skeleton space. Move the entire joint
        # palette with the skeleton's effective world lineage, not the mesh's
        # ordinary world transform (which would apply shared ancestry twice).
        # Extra animated mesh-only xforms still fail closed.
        for path,(_,sq,_,_) in self.skeleton.meshes.items():
            skeleton_prim=sq.GetPrim()
            skeleton_path=str(skeleton_prim.GetPath())
            chain=lineage(skeleton_prim)
            skeleton_chain={str(node.GetPath()) for node in chain}
            mesh_chain={str(node.GetPath()) for node in lineage(stage.GetPrimAtPath(path))}
            req(not (animated & (mesh_chain-skeleton_chain)),
                "animated skinned mesh-only ancestry unsupported")
            if not (animated & skeleton_chain) or skeleton_path in self.animated_rig_roots:continue
            parent=None
            for node in chain:parent=register(node,parent)
            self.animated_rig_roots[skeleton_path]=parent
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
        local=self.skeleton.joint_orders[str(prim.GetPath())]
        full=list(sq.GetJointOrder())
        remap=[full.index(j) for j in local] if local else list(range(n))
        req(len(ids)==len(weights)==len(points)*width and all(0<=j<len(remap) for j in ids) and all(math.isfinite(float(w)) and 0<=w<=1 for w in weights),"invalid native joint index/weight stream")
        req(all(abs(sum(weights[i:i+width])-1)<1e-4 for i in range(0,len(weights),width)),"native skeletal weights not normalized")
        ids=[remap[j] for j in ids]
        # A geometry's bind transform is applied just once before skinning.
        return checked_matrix(q.GetGeomBindTransform(time),req,str(prim.GetPath())),str(sq.GetPrim().GetPath()),ids,weights,width,self.skeleton.methods[str(prim.GetPath())]

    def attach(self,doc,parts,pack):
        nodes=doc["nodes"];roots=doc["scenes"][0]["nodes"]
        skins=[];channels=[];samplers=[];index={};pending_rig_roots={}
        clock=pack(self.seconds,"SCALAR",1,None,5126)
        doc["accessors"][clock].update(min=[self.seconds[0]],max=[self.seconds[-1]])
        for path,(joints,parents,tr,ro,sc,root,bind,values,animated,scale_clock,scale_values) in sorted(self.rigs.items()):
            root_id=len(nodes)
            if path in self.animated_rig_roots:
                # Skin root is an identity child of the source skeleton anchor.
                # Preserve the static rig layout and allocation for all old assets.
                nodes.append({"name":path+"#skin-root","matrix":self.convert_matrix(Gf.Matrix4d(1.)),"children":[]})
                pending_rig_roots[path]=root_id
            else:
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
        for path,root_id in pending_rig_roots.items():
            nodes[rigid_index[self.animated_rig_roots[path]]]["children"].append(root_id)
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
