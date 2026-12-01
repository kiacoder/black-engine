"""GI005D: cached depth confidence with exact segment fallback."""
import argparse,re
from pathlib import Path
root=Path(__file__).resolve().parents[1]/"engine/shaders"
p=argparse.ArgumentParser();p.add_argument("--check",action="store_true");args=p.parse_args()
receiver=(root/"black_horizon_gi_receiver_sources.h").read_text()
visibility=(root/"black_horizon_gi_visibility_sources.h").read_text()
out="#pragma once\nnamespace black::horizon::shaders {\n"
for lang in ("Hlsl","Glsl"):
    h=lang=="Hlsl"
    src=re.search(r'kGiReceiverCompute'+lang+r'\[\]\s*=\s*R"BH\((.*?)\)BH"',receiver,re.S).group(1)
    vs=re.search(r'kGiVisibilitySampleCompute'+lang+r'\[\]\s*=\s*R"BH\((.*?)\)BH"',visibility,re.S).group(1)
    prefix=src[:src.index("void receiver")]
    if h:
        prefix=prefix.replace("RWStructuredBuffer<uint> results:register(u0);","StructuredBuffer<uint> depths:register(t3);\nRWStructuredBuffer<uint> results:register(u0);")
    else:
        prefix=prefix.replace("layout(std430,set=0,binding=3) writeonly","layout(std430,set=0,binding=4) readonly buffer Depths {uint depths[];};\nlayout(std430,set=0,binding=3) writeonly")
    helper=vs[vs.index("#define I2"):vs.index("void receiver")]
    helper=helper[:helper.index("    float depth=F(scene[")]
    helper=helper.replace("bool cacheVisible(uint probe,V3 delta,float bias)","uint cacheClass(uint probe,V3 delta,float bias)")
    helper=helper.replace("if(z<=bias)return true;","if(z<=bias)return 2u;")
    helper+=r"""
    // 3x3 footprint; seams, invalid depths, and ambiguous depth intervals
    // use the original exact segment oracle. This is a heuristic, not
    // a proof that an occluder cannot fit between sampled directions.
    if(nearest.x<=0||nearest.y<=0||nearest.x>=int(res)-1||nearest.y>=int(res)-1)return 2u;
    float lo=1.e20,hi=0.0;
    for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
        I2 t=nearest+I2(x,y);
        float value=F(depths[base+uint(t.y)*res+uint(t.x)]);
        if(value<=0.0)return 2u;
        lo=min(lo,value);hi=max(hi,value);
    }
    float margin=F(params[16u+params[0]*12u+2u])+2.0*z/float(res);
    if(z<lo-margin)return 0u;
    if(z>hi+margin)return 1u;
    return 2u;
}
"""
    body=src[src.index("void receiver"):]
    body=body.replace("float coverage=0.0;uint accepted=0u","float coverage=0.0;uint fallback=0u,fast=0u,accepted=0u")
    old="""                    uint id,off;float t;
                    trace(rayOrigin,delta/dist,0.0,dist,0xffffffffu,id,off,t,nt,tt,status);
                    if(status!=0u)break;
                    if(id!=0xffffffffu){++blocked;continue;}"""
    new="""                    uint probeIndex=(corner.z*dims.y+corner.y)*dims.x+corner.x;
                    uint kind=cacheClass(probeIndex,-delta,bias);
                    if(kind==2u){
                        ++fallback;
                        uint id,off;float t;
                        trace(rayOrigin,delta/dist,0.0,dist,0xffffffffu,id,off,t,nt,tt,status);
                        if(status!=0u)break;
                        if(id!=0xffffffffu){++blocked;continue;}
                    }else{
                        ++fast;
                        if(kind==1u){++blocked;continue;}
                    }"""
    assert body.count(old)==1
    body=body.replace(old,new).replace("for(uint a=18u;a<24u;++a)results[q+a]=0u;","results[q+18u]=fallback;results[q+19u]=fast;\n    for(uint a=20u;a<24u;++a)results[q+a]=0u;")
    out+=f'inline constexpr char kGiHybridCompute{lang}[] = R"BH({prefix}{helper}{body})BH";\n'
out+="}\n"
path=root/"black_horizon_gi_hybrid_sources.h"
if args.check:
    if not path.exists() or path.read_text()!=out:raise SystemExit("GI hybrid stale")
else:path.write_text(out,encoding="utf-8",newline="\n")
print("GI hybrid sources synchronized")
