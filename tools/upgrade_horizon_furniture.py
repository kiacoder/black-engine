from pathlib import Path
import json,struct,math
import numpy as np

ROOT=Path(__file__).resolve().parents[1]/"artifacts/project-horizon"
OLD=ROOT/"architecture/v45_equipment_polished/fabric.glb"
OUT=ROOT/"architecture/v58_furniture_quality"
SCENE=ROOT/"scenes/v58_furniture_quality"
def load(path):
    b=path.read_bytes()
    assert b[:4]==b"glTF" and struct.unpack_from("<I",b,4)[0]==2
    n,kind=struct.unpack_from("<II",b,12);assert kind==0x4e4f534a
    j=json.loads(b[20:20+n]);size,kind=struct.unpack_from("<II",b,20+n);assert kind==0x004e4942
    return j,bytearray(b[28+n:28+n+size])
def save(path,j,data):
    data+=b"\0"*((-len(data))%4);j["buffers"][0]["byteLength"]=len(data)
    s=json.dumps(j,separators=(",",":")).encode();s+=b" "*((-len(s))%4)
    path.write_bytes(struct.pack("<4sII",b"glTF",2,28+len(s)+len(data))+struct.pack("<II",len(s),0x4e4f534a)+s+struct.pack("<II",len(data),0x004e4942)+data)
def append(j,data,a,typ,target):
    a=np.asarray(a,dtype="<u4" if typ=="SCALAR" else "<f4")
    data+=b"\0"*((-len(data))%4);off=len(data);data+=a.tobytes()
    v=len(j["bufferViews"]);j["bufferViews"].append({"buffer":0,"byteOffset":off,"byteLength":a.nbytes,"target":target})
    acc={"bufferView":v,"componentType":5125 if typ=="SCALAR" else 5126,"count":len(a),"type":typ}
    if typ=="VEC3" and target==34962:
        acc.update(min=a.min(0).tolist(),max=a.max(0).tolist())
    i=len(j["accessors"]);j["accessors"].append(acc);return i
def read(j,data,k):
    a=j["accessors"][k];v=j["bufferViews"][a["bufferView"]];d={"VEC2":2,"VEC3":3,"VEC4":4,"SCALAR":1}[a["type"]]
    t={5126:"<f4",5125:"<u4",5123:"<u2"}[a["componentType"]]
    assert v.get("byteStride",np.dtype(t).itemsize*d)==np.dtype(t).itemsize*d
    return np.frombuffer(data,dtype=t,count=a["count"]*d,offset=v.get("byteOffset",0)+a.get("byteOffset",0)).copy().reshape(-1,d)
class Mesh:
    def __init__(self):self.p=[];self.n=[];self.uv=[];self.t=[];self.idx=[]
    def vertex(self,p,n,uv,t):
        i=len(self.p);self.p.append(p);self.n.append(n);self.uv.append(uv);self.t.append(t);return i
    def rounded_box(self,lo,hi,r):
        lo,hi=np.asarray(lo),np.asarray(hi);c=(lo+hi)/2;e=(hi-lo)/2
        assert np.min(e)>r>0
        for axis in range(3):
            for sign in (-1,1):
                u=(axis+1)%3;v=(axis+2)%3
                if sign<0:u,v=v,u
                def grid(k):return [-e[k],-e[k]+r*.25,-e[k]+r*.6,-e[k]+r,e[k]-r,e[k]-r*.6,e[k]-r*.25,e[k]]
                U,V=grid(u),grid(v);start=len(self.p)
                for yy in V:
                    for xx in U:
                        q=np.zeros(3);q[axis]=sign*e[axis];q[u]=xx;q[v]=yy
                        inner=np.clip(q,-e+r,e-r);n=q-inner;n/=np.linalg.norm(n)
                        p=c+inner+r*n;t=np.eye(3)[u];t=t-n*np.dot(t,n);t/=np.linalg.norm(t)
                        self.vertex(p,n,((xx+e[u])*4,(yy+e[v])*4),[*t,1])
                for y in range(len(V)-1):
                    for x in range(len(U)-1):
                        a=start+y*len(U)+x;b=a+1;d=a+len(U);cc=d+1;self.idx.extend((a,b,d,b,cc,d))
    def wheel(self,c,ax,rad,up):
        # Rounded tire profile with flat sidewalls; 20 angular samples.
        profile=[(-.010,0),(-.010,.029),(-.007,.036),(-.003,.039),(.003,.039),(.007,.036),(.010,.029),(.010,0)]
        c=np.asarray(c);ax=np.asarray(ax);rad=np.asarray(rad);up=np.asarray(up);N=20;start=len(self.p)
        for k,(z,r) in enumerate(profile):
            prev=profile[max(0,k-1)];nxt=profile[min(len(profile)-1,k+1)]
            dz=nxt[0]-prev[0];dr=nxt[1]-prev[1]
            for i in range(N):
                angle=2*math.pi*i/N;d=rad*math.cos(angle)+up*math.sin(angle)
                n=dz*d-dr*ax;n/=np.linalg.norm(n)
                tangent=-rad*math.sin(angle)+up*math.cos(angle)
                self.vertex(c+z*ax+r*d,n,(i/N,k/(len(profile)-1)),[*tangent,1])
        for k in range(len(profile)-1):
            for i in range(N):
                a=start+k*N+i;b=start+k*N+(i+1)%N;d=a+N;e=b+N
                if k!=0:self.idx.extend((a,b,d))
                if k!=len(profile)-2:self.idx.extend((b,e,d))
    def arrays(self):return {"POSITION":np.asarray(self.p,dtype=np.float32),"NORMAL":np.asarray(self.n,dtype=np.float32),"TEXCOORD_0":np.asarray(self.uv,dtype=np.float32),"TANGENT":np.asarray(self.t,dtype=np.float32)}
def install(j,data,mesh,pr,old=None,indices=None):
    arrays=mesh.arrays()
    if old is not None:
        offset=len(old["POSITION"]);arrays={k:np.concatenate((old[k],v)) for k,v in arrays.items()}
        idx=np.concatenate((indices,np.asarray(mesh.idx,dtype=np.uint32)+offset))
    else:idx=np.asarray(mesh.idx,dtype=np.uint32)
    assert np.all(np.isfinite(arrays["POSITION"])) and len(idx)%3==0 and idx.max()<len(arrays["POSITION"])
    p=arrays["POSITION"];tri=p[idx.reshape(-1,3)]
    cr=np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0]);assert np.min(np.linalg.norm(cr,axis=1))>1.e-10
    # Fix winding to agree with the explicit outward normals.
    dot=np.sum(cr*arrays["NORMAL"][idx.reshape(-1,3)].mean(1),axis=1)
    flip=dot<0;idx=idx.reshape(-1,3);idx[flip]=idx[flip][:,[0,2,1]];idx=idx.reshape(-1)
    pr["attributes"]={k:append(j,data,v,{"POSITION":"VEC3","NORMAL":"VEC3","TEXCOORD_0":"VEC2","TANGENT":"VEC4"}[k],34962) for k,v in arrays.items()}
    pr["indices"]=append(j,data,idx,"SCALAR",34963)
    return len(idx)//3

def main():
    assert not OUT.exists() and not SCENE.exists()
    j,data=load(OLD);pr=j["meshes"][0]["primitives"][0];old={k:read(j,data,v) for k,v in pr["attributes"].items()};p=old["POSITION"];idx=read(j,data,pr["indices"]).reshape(-1,3)
    unique,inv=np.unique(np.round(p,5),axis=0,return_inverse=True)
    parents=list(range(len(unique)))
    def find(x):
        while x!=parents[x]:parents[x]=parents[parents[x]];x=parents[x]
        return x
    for t in inv[idx]:
        a=find(t[0]);parents[find(t[1])]=a;parents[find(t[2])]=a
    groups={}
    for i,x in enumerate(inv):groups.setdefault(find(x),[]).append(i)
    remove=np.zeros(len(p),dtype=bool);mesh=Mesh();centers=[];seats=backs=0
    for ids in groups.values():
        q=p[ids];lo=q.min(0);hi=q.max(0);size=hi-lo
        if .49<size[0]<.53 and lo[1]>=1.16 and hi[1]<1.81 and min(size[1],size[2])<.11:
            remove[ids]=True
            if size[1]<.11:
                seats+=1;centers.append((float((lo[0]+hi[0])/2),float((lo[2]+hi[2])/2)))
            else:backs+=1
            mesh.rounded_box(lo,hi,.033 if size[1]<.11 else .039)
    assert seats==backs==5
    # Retain the six bed cushions exactly, remap their original indices.
    keep=~remove;keeptri=~np.any(remove[idx],axis=1);remap=np.cumsum(keep)-1
    old={k:v[keep] for k,v in old.items()};remaining=remap[idx[keeptri]].astype(np.uint32).ravel()
    total=install(j,data,mesh,pr,old,remaining)
    OUT.mkdir(parents=True);SCENE.mkdir(parents=True)
    save(OUT/"fabric.glb",j,data)
    tire=Mesh();fork=Mesh()
    for x,z in centers:
        for i in range(5):
            angle=2*math.pi*i/5;rad=np.array([math.cos(angle),0,math.sin(angle)]);up=np.array([0,1,0]);ax=np.cross(rad,up)
            c=np.array([x,.799,z])+.307*rad
            for side in (-1,1):tire.wheel(c+side*.014*ax,ax,rad,up)
            h=c+np.array([0,.034,0]);fork.rounded_box(h-[.017,.026,.017],h+[.017,.026,.017],.005)
    def write_simple(name,mesh,color,rough):
        j={"asset":{"version":"2.0"},"buffers":[{"byteLength":0}],"bufferViews":[],"accessors":[],"materials":[{"pbrMetallicRoughness":{"baseColorFactor":[*color,1],"metallicFactor":0,"roughnessFactor":rough}}],"meshes":[{"primitives":[{"material":0}]}],"nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}],"scene":0}
        data=bytearray();n=install(j,data,mesh,j["meshes"][0]["primitives"][0]);save(OUT/name,j,data);return n
    tires=write_simple("caster_tires.glb",tire,[.025,.032,.035],.86);forks=write_simple("caster_forks.glb",fork,[.09,.1,.11],.48)
    base=(ROOT/"scenes/v57_packed_normal/scene.txt").read_text().splitlines();header,count=base[0].split();count=int(count)
    items=base[2:2+count];assert sum(x.startswith("architecture/v45_equipment_polished/fabric.glb ") for x in items)==1
    items=[x.replace("architecture/v45_equipment_polished/fabric.glb","architecture/v58_furniture_quality/fabric.glb") for x in items]
    items+=["architecture/v58_furniture_quality/caster_tires.glb 0.0 32.0 0.0 1.0 1.0 0","architecture/v58_furniture_quality/caster_forks.glb 0.0 32.0 0.0 1.0 1.0 0"]
    (SCENE/"scene.txt").write_text("\n".join([f"{header} {len(items)}",base[1],*items,*base[2+count:]])+"\n")
    report={"seats":seats,"backs":backs,"casters":25,"tires":50,"fabric_triangles_before":len(idx),"fabric_triangles_after":total,"tire_triangles":tires,"fork_triangles":forks,"scene_entities":len(items),"gi_compatible":False,"note":"New geometry requires a fresh GI snapshot before GI-enabled use."}
    (OUT/"metrics.json").write_text(json.dumps(report,indent=2));print(json.dumps(report,indent=2))
if __name__=="__main__":main()
