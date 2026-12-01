from pathlib import Path
import struct,json,numpy as np
root=Path(__file__).resolve().parents[1]/"artifacts/project-horizon"
for name in ("wood","fabric","orange","white","steel","rubber"):
    b=(root/f"architecture/v45_equipment_polished/{name}.glb").read_bytes()
    n=struct.unpack_from("<I",b,12)[0];j=json.loads(b[20:20+n]);data=b[28+n:]
    def read(i):
        a=j["accessors"][i];v=j["bufferViews"][a["bufferView"]];typ={"SCALAR":1,"VEC2":2,"VEC3":3,"VEC4":4}[a["type"]];dt={5126:"<f4",5125:"<u4",5123:"<u2"}[a["componentType"]]
        assert v.get("byteStride",typ*np.dtype(dt).itemsize)==typ*np.dtype(dt).itemsize
        return np.frombuffer(data,dtype=dt,count=a["count"]*typ,offset=v.get("byteOffset",0)+a.get("byteOffset",0)).reshape(-1,typ)
    print(name,"primitives",len(j["meshes"][0]["primitives"]))
    for p in j["meshes"][0]["primitives"]:
        pos=read(p["attributes"]["POSITION"]).copy();pos[:,1]+=32
        normals=read(p["attributes"]["NORMAL"]);inds=read(p["indices"]).ravel().reshape(-1,3)
        centers=pos[inds].mean(axis=1)
        mask=np.all((centers>=[1.56,32.76,-5.42])&(centers<=[9.41,36.62,5.38]),axis=1)
        inds=inds[mask];print(" room tris",len(inds))
        for ax in range(3):
            for sign in (-1,1):
                chosen=inds[np.all(normals[inds,ax]*sign>.99,axis=1)]
                if not len(chosen):continue
                planes=np.round(pos[chosen[:,0],ax],4)
                for plane in np.unique(planes):
                    c=chosen[planes==plane];verts=pos[c].reshape(-1,3)
                    if len(c)<2:continue
                    uv=[k for k in range(3) if k!=ax]
                    area=float(np.linalg.norm(np.cross(pos[c[:,1]]-pos[c[:,0]],pos[c[:,2]]-pos[c[:,0]]),axis=1).sum()/2)
                    if area<.12:continue
                    print(" face",ax*2+(sign<0),"plane",plane,"tris",len(c),"area",round(area,3),"lo",verts.min(axis=0),"hi",verts.max(axis=0))
