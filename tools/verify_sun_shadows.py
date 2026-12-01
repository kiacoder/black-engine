import math
import os
import struct
from pathlib import Path
import subprocess
import tempfile
import sys
exe=Path(sys.argv[1]).resolve()
api=sys.argv[2]
preset=sys.argv[3] if len(sys.argv)>3 else "smoke"
w,h=(641,361) if preset=="smoke" else (1920,1080)
clipmap=len(sys.argv)>4 and sys.argv[4]=="clipmap"
env=dict(os.environ,BLACK_ENGINE_SUN_SHADOW_CLIPMAP="1" if clipmap else "0")
with tempfile.TemporaryDirectory(prefix="black-sun-shadows-") as tmp:
    dirs=[]
    for mode in (0,1,2):
        cwd=Path(tmp)/str(mode);cwd.mkdir()
        subprocess.run([str(exe),api,preset,str(mode)],cwd=cwd,check=True,timeout=180,env=env)
        dirs.append(cwd/"Testing/LiveSunShadows")
    sunoff=(dirs[0]/"5.rgba16f").read_bytes()
    tan=math.tan(.78/2)
    for track in range(6):
        a,b,c=[(d/f"{track}.rgba16f").read_bytes() for d in dirs]
        if any(len(v)!=w*h*8 for v in (a,b,c)):raise RuntimeError("Bad HDR size")
        if track>=3:
            if a!=b or a!=c:
                for mode,buf in enumerate((b,c),1):
                    bad=[(i//8,struct.unpack_from("<eeee",a,i),struct.unpack_from("<eeee",buf,i)) for i in range(0,len(a),8) if a[i:i+8]!=buf[i:i+8]]
                    print("BEP025 mismatch",track,mode,len(bad),bad[:8],flush=True)
                raise RuntimeError(f"Unshadowed parity failed track={track}")
            print("BEP025 exact unshadowed HDR",track,flush=True)
            continue
        dark=0;partial=0;unchanged=0;quad=[0]*4
        for i,(x,y,z) in enumerate(zip(struct.iter_unpack("<eeee",a),struct.iter_unpack("<eeee",b),struct.iter_unpack("<eeee",c))):
            if not all(math.isfinite(v) for pixel in (x,y,z) for v in pixel):raise RuntimeError("Nonfinite HDR")
            if any(y[k]>x[k]+.001 or z[k]>x[k]+.001 for k in range(3)):raise RuntimeError(f"Shadow increased radiance {track} {i}")
            if any(x[k]-y[k]>.005 for k in range(3)):
                dark+=1;quad[2*(i//w>=h//2)+(i%w>=w//2)]+=1
            if y!=z:partial+=1
            if x==y==z:unchanged+=1
        if not dark or not partial or not unchanged:raise RuntimeError(f"Nontrivial shadow failed {track}")
        if track==0 and min(quad)<100:raise RuntimeError(f"Missing material shadow {quad}")
        print("BEP025 HDR track",track,"dark",dark,"PCF difference",partial,"unchanged",unchanged,"quadrants",quad,flush=True)
        if track==0:
            blocked=visible=0
            for row in range(h):
                wy=(1-2*(row+.5)/h)*4*tan
                if abs(wy)<.025 or abs(wy)> .8+1.64*.48-.025:continue
                for col in range(w):
                    wx=(2*(col+.5)/w-1)*4*tan*w/h
                    if abs(wx)<.025 or abs(wx)>1.4+2.9*.48-.025:continue
                    if abs(abs(wx)-2.4*.48)<.05 or abs(abs(wy)-2.7*.48)<.05:continue
                    i=(row*w+col)*8
                    expected=sunoff[i:i+8] if abs(wx)<2.4*.48 and abs(wy)<2.7*.48 else a[i:i+8]
                    if b[i:i+8]!=expected or c[i:i+8]!=expected:
                        raise RuntimeError(f"Analytic shadow footprint mismatch {row},{col} world {wx},{wy}")
                    if expected==sunoff[i:i+8]:blocked+=1
                    else:visible+=1
            if not blocked or not visible:raise RuntimeError("Empty analytic reference")
            print("BEP025 analytic exact interior",blocked,"shadowed",visible,"lit",flush=True)
