"""Bounded editable USD LBS rig conversion. No baked vertex animation."""
from pxr import Gf, Usd, UsdGeom, UsdSkel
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
        self.seconds=[(t-times[0])/tcps for t in times]
        require(len(times)>=2 and all(a<b for a,b in zip(self.seconds,self.seconds[1:])),"native rig needs distinct animation times")
        packed=[struct.unpack("<f",struct.pack("<f",t))[0] for t in self.seconds]
        require(all(a<b for a,b in zip(packed,packed[1:])),"native animation float timeline collision")
        self.seconds=packed
        self.interpolation="STEP" if stage.GetInterpolationType()==Usd.InterpolationTypeHeld else "LINEAR"
        self.rigs={}
        for prim in stage.Traverse():
            for a in prim.GetAttributes():
                if a.GetTimeSamples():
                    require(str(prim.GetTypeName())=="SkelAnimation" and a.GetName() in {"translations","rotations","scales"},"native rig requires static non-skeletal scene attributes")
        time=Usd.TimeCode(times[0])
        xcache=UsdGeom.XformCache(time)
        for q,sq,anim,n in skeleton.meshes.values():
            path=str(sq.GetPrim().GetPath())
            if path in self.rigs:continue
            skel=UsdSkel.Skeleton(sq.GetPrim())
            joints=skel.GetJointsAttr().Get()
            parents=list(UsdSkel.Topology(joints).GetParentIndices())
            rests=skel.GetRestTransformsAttr().Get()
            tr,ro,sc=UsdSkel.DecomposeTransforms(rests)
            rebuild=UsdSkel.MakeTransforms(tr,ro,sc)
            require(all(max(abs(a-b) for a,b in zip(matrix_values(x),matrix_values(y)))<2e-5 for x,y in zip(rests,rebuild)),"native rig rest shear or nonrepresentable scale")
            root=checked_matrix(xcache.GetLocalToWorldTransform(sq.GetPrim()),require,path)
            values=[]
            for t in times:
                tc=Usd.TimeCode(t);skeleton.check_animation(anim,tc,n)
                values.append((anim.GetTranslationsAttr().Get(tc),anim.GetRotationsAttr().Get(tc),anim.GetScalesAttr().Get(tc)))
            self.rigs[path]=(joints,parents,tr,ro,sc,root,skel.GetBindTransformsAttr().Get(),values)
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
        req(len(ids)==len(weights)==len(points)*width and all(0<=j<n for j in ids) and all(math.isfinite(float(w)) and 0<=w<=1 for w in weights),"invalid native joint index/weight stream")
        req(all(abs(sum(weights[i:i+width])-1)<1e-4 for i in range(0,len(weights),width)),"native skeletal weights not normalized")
        # A geometry's bind transform is applied just once before skinning.
        return checked_matrix(q.GetGeomBindTransform(time),req,str(prim.GetPath())),str(sq.GetPrim().GetPath()),ids,weights,width

    def attach(self,doc,parts,pack):
        nodes=doc["nodes"];roots=doc["scenes"][0]["nodes"]
        skins=[];channels=[];samplers=[];index={}
        clock=pack(self.seconds,"SCALAR",1,None,5126)
        doc["accessors"][clock].update(min=[self.seconds[0]],max=[self.seconds[-1]])
        for path,(joints,parents,tr,ro,sc,root,bind,values) in sorted(self.rigs.items()):
            root_id=len(nodes)
            nodes.append({"name":path,"matrix":self.convert_matrix(root),"children":[]});roots.append(root_id)
            palette=[]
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
                    samplers.append({"input":clock,"output":pack(stream,"VEC"+str(width),width,None,5126),"interpolation":self.interpolation})
                    channels.append({"sampler":sampler,"target":{"node":i,"path":prop}})
            inverse=pack([v for m in bind for v in self.convert_matrix(m.GetInverse())],"MAT4",16,None,5126)
            index[path]=len(skins)
            skins.append({"name":path,"joints":palette,"skeleton":root_id,"inverseBindMatrices":inverse})
        for i,(_,part) in enumerate(parts):
            if "rig" in part:nodes[i]["skin"]=index[part["rig"]]
        doc["skins"]=skins
        doc["animations"]=[{"name":"USD animation","channels":channels,"samplers":samplers}]
