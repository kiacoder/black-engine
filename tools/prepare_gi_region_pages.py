"""Export two trusted regional page assets without altering their transport."""
from pathlib import Path
import numpy as np
root=Path(__file__).resolve().parents[1]/"artifacts/project-horizon/analysis"
p=root/"v99_gi_page_assets";p.mkdir(exist_ok=True)
snapshot=np.fromfile(root/"v90_gi_coherent/combined.gip",dtype="<u4")
table=np.fromfile(root/"v87_gi_furniture/vulkan.charts",dtype="<u4")
assert table[0]==16 and snapshot[3]==16+112640*12
q=4+int(snapshot[1])+int(snapshot[2])
for name,first,charts,receiver,count,groupbase in [("room",0,6,0,65536,0),("furniture",6,10,65536,47104,3)]:
    records=table[1+first*12:1+(first+charts)*12].copy().reshape(-1,12)
    records[:,0]-=groupbase
    records[:,10]=(records[:,10].astype(np.int64)+1+charts*12-193-receiver*4).astype(np.uint32)
    local=np.concatenate((np.array([charts],dtype="<u4"),records.ravel(),table[193+receiver*4:193+(receiver+count)*4]))
    prefix=snapshot[:q+16].copy();prefix[3]=16+count*12;prefix[q]=count
    snap=np.concatenate((prefix,snapshot[q+16+receiver*12:q+16+(receiver+count)*12]))
    for suffix,data in [(".gip",snap),(".charts",local)]:
        path=p/(name+suffix)
        if path.exists():assert np.array_equal(np.fromfile(path,dtype="<u4"),data)
        else:data.tofile(path)
    print(name,len(snap)*4,len(local)*4)
