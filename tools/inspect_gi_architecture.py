from pathlib import Path
import struct,json,numpy as np
root=Path(__file__).resolve().parents[1]/"artifacts/project-horizon"
for name in ("floor","liner","shell","frame"):
    version={"shell":"v34_material_final","frame":"v53_lighting_fixture"}.get(name,"v54_contact_refresh")
    b=(root/f"architecture/{version}/{name}.glb").read_bytes()
    n=struct.unpack_from("<I",b,12)[0];j=json.loads(b[20:20+n]);data=b[28+n:]
    def read(a):
        a=j["accessors"][a];v=j["bufferViews"][a["bufferView"]];typ={"SCALAR":1,"VEC2":2,"VEC3":3,"VEC4":4}[a["type"]];dt={5126:"<f4",5125:"<u4",5123:"<u2"}[a["componentType"]]
        return np.frombuffer(data,dtype=dt,count=a["count"]*typ,offset=v.get("byteOffset",0)+a.get("byteOffset",0)).reshape(-1,typ)
    for p in j["meshes"][0]["primitives"]:
        pos=read(p["attributes"]["POSITION"]);pos[:,1] if False else None
        normals=read(p["attributes"]["NORMAL"]);inds=read(p["indices"]).ravel().reshape(-1,3)
        for ax in range(3):
            for sign in (-1,1):
                chosen=inds[np.all(normals[inds,ax]*sign>.99,axis=1)]
                if not len(chosen):continue
                planes=np.round(pos[chosen[:,0],ax],3)
                for plane in np.unique(planes):
                    c=chosen[planes==plane];verts=pos[c].reshape(-1,3)
                    if len(c)<5:continue
                    print(name,ax,sign,plane,len(c),verts.min(axis=0),verts.max(axis=0))
