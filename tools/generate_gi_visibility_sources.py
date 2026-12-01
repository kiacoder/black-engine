"""Experimental cubemap visibility depth cache, shared receiver/traversal math."""
import argparse,re
from pathlib import Path
root=Path(__file__).resolve().parents[1]/"engine/shaders"
p=argparse.ArgumentParser();p.add_argument("--check",action="store_true");args=p.parse_args()
source=(root/"black_horizon_gi_receiver_sources.h").read_text()
out="#pragma once\nnamespace black::horizon::shaders {\n"
for lang in ("Hlsl","Glsl"):
    h=lang=="Hlsl"
    src=re.search(r'kGiReceiverCompute'+lang+r'\[\]\s*=\s*R"BH\((.*?)\)BH"',source,re.S).group(1)
    prefix=src[:src.index("V3 readLobe")]
    if h:prefix=prefix.replace("StructuredBuffer<uint> lobes:register(t2);\n","")
    else:prefix=prefix.replace("layout(std430,set=0,binding=2) readonly buffer Lobes {uint lobes[];};\n","").replace("binding=3) writeonly","binding=2) writeonly")
    body=r"""
// Face order +X,-X,+Y,-Y,+Z,-Z. Unnormalized rays store axis depth.
V3 faceRay(uint f,float x,float y){
    if(f==0u)return V3(1,y,-x);if(f==1u)return V3(-1,y,x);
    if(f==2u)return V3(x,1,-y);if(f==3u)return V3(x,-1,y);
    if(f==4u)return V3(x,y,1);return V3(-x,y,-1);
}
void cacheDepth(uint i){
    uint res=params[9],faceSize=res*res;
    if(i>=params[3]*6u*faceSize)return;
    uint probe=i/(6u*faceSize),f=(i/faceSize)%6u,pixel=i%faceSize;
    U3 dims=U3(params[12],params[13],params[14]);
    U3 cell=U3(probe%dims.x,(probe/dims.x)%dims.y,probe/(dims.x*dims.y));
    V3 origin=read3(4u)+read3(8u)*V3(cell);
    float x=2.0*(float(pixel%res)+.5)/float(res)-1.0;
    float y=1.0-2.0*(float(pixel/res)+.5)/float(res);
    uint id,off,nt=0u,tt=0u,status=0u;float depth;
    trace(origin,faceRay(f,x,y),F(params[7]),F(params[10]),0xffffffffu,id,off,depth,nt,tt,status);
    results[i]=status==0u?U(depth):0u;
}
"""
    entry="[numthreads(64,1,1)] void main(uint3 id:SV_DispatchThreadID){cacheDepth(id.x);}" if h else "void main(){cacheDepth(gl_GlobalInvocationID.x);}"
    out+=f'inline constexpr char kGiVisibilityBakeCompute{lang}[] = R"BH({prefix}{body}{entry}\n)BH";\n'
    # Keep material sampling/reduction byte-for-byte; replace only visibility.
    prefix=src[:src.index("V3 load3")]+src[src.index("V3 read3"):src.index("void receiver")]
    helper=r"""
#define I2 IVEC2
bool cacheVisible(uint probe,V3 delta,float bias){
    V3 a=abs(delta);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];if(z<=bias)return true;
    uint f=2u*axis+(delta[axis]<0.0?1u:0u);
    V2 p;
    if(f==0u)p=V2(-delta.z,delta.y);else if(f==1u)p=V2(delta.z,delta.y);
    else if(f==2u)p=V2(delta.x,-delta.z);else if(f==3u)p=V2(delta.x,delta.z);
    else if(f==4u)p=delta.xy;else p=V2(-delta.x,delta.y);
    uint res=params[9],base=(probe*6u+f)*res*res;
    V2 uv=(V2(p.x,-p.y)/z*.5+.5)*float(res);
    I2 nearest=clamp(I2(floor(uv)),I2(0,0),I2(int(res)-1,int(res)-1));
    float depth=F(scene[base+uint(nearest.y)*res+uint(nearest.x)]);
    if(params[15]!=0u){
        I2 start=I2(floor(uv-.5));
        for(int y=0;y<2;++y)for(int x=0;x<2;++x){
            I2 t=clamp(start+I2(x,y),I2(0,0),I2(int(res)-1,int(res)-1));
            depth=min(depth,F(scene[base+uint(t.y)*res+uint(t.x)]));
        }
    }
    // Zero means invalid ray; fail closed. Finite-range misses store max depth.
    return depth>0.0&&z<=depth+F(params[11]);
}
"""
    helper=helper.replace("IVEC2","int2" if h else "ivec2").replace("V2","float2" if h else "vec2")
    body=src[src.index("void receiver"):]
    a=body.index("            if(params[p+3u]!=0u)")
    b=body.index("            for(uint a=0u;",a)
    body=body[:a]+"""            uint probe=(corner.z*dims.y+corner.y)*dims.x+corner.x;
            if(params[p+3u]!=0u&&!cacheVisible(probe,rayOrigin-(origin+spacing*V3(corner)),bias)){++blocked;continue;}
"""+body[b:]
    out+=f'inline constexpr char kGiVisibilitySampleCompute{lang}[] = R"BH({prefix}{helper}{body})BH";\n'
out+="}\n"
# Append cache options after the receiver records. Existing grid header is immutable.
for old,new in [(9,0),(10,1),(11,2),(15,3)]:
    out=out.replace(f"params[{old}]",f"params[16u+params[0]*12u+{new}u]")
path=root/"black_horizon_gi_visibility_sources.h"
if args.check:
    if not path.exists() or path.read_text()!=out:raise SystemExit("GI visibility stale")
else:path.write_text(out,encoding="utf-8",newline="\n")
print("GI visibility sources synchronized")
