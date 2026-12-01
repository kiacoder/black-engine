"""Static-geometry visibility mask plus fused compact receiver; preserve arithmetic order."""
from pathlib import Path
import argparse,re
root=Path(__file__).resolve().parents[1]/"engine/shaders"
p=argparse.ArgumentParser();p.add_argument("--check",action="store_true");args=p.parse_args()
src=(root/"black_horizon_gi_receiver_sources.h").read_text()
out="#pragma once\nnamespace black::horizon::shaders {\n"
for lang in ("Hlsl","Glsl"):
    h=lang=="Hlsl"
    s=re.search(r'kGiReceiverCompute'+lang+r'\[\]\s*=\s*R"BH\((.*?)\)BH"',src,re.S).group(1)
    # Visibility-only kernel: exact same origin, corner weights and traversal.
    vis=s
    if h:
        vis=vis.replace("StructuredBuffer<uint> lobes:register(t2);\n","").replace("RWStructuredBuffer<uint> results:register(u0);","RWStructuredBuffer<uint> mask:register(u0);")
    else:
        vis=vis.replace("layout(std430,set=0,binding=2) readonly buffer Lobes {uint lobes[];};\n","").replace("layout(std430,set=0,binding=3) writeonly buffer Results {uint results[];};","layout(std430,set=0,binding=2) writeonly buffer Mask {uint mask[];};")
    a=vis.index("V3 readLobe(");b=vis.index("void receiver(",a);vis=vis[:a]+vis[b:]
    vis=vis.replace("float coverage=0.0;uint accepted=0u,blocked=0u,nt=0u,tt=0u,status=0u;","uint bits=0u,blocked=0u,nt=0u,tt=0u,status=0u;")
    a=vis.index("            uint probe=");b=vis.index("    if(status!=0u||coverage<=0.0)",a)
    vis=vis[:a]+"""            bits|=1u<<k;
        }
    }
    mask[i]=status!=0u?0x80000000u:bits;
"""+vis[vis.index("}\n",vis.index("for(uint a=18u",b)):]
    out+=f'inline constexpr char kGiVisibilityCompute{lang}[] = R"BH({vis})BH";\n'
    # Fast kernel: read cached visibility and preserve original interpolation.
    fast=s
    if h:
        fast=fast.replace("StructuredBuffer<uint> scene:register(t0);","StructuredBuffer<uint> mask:register(t0);\nStructuredBuffer<uint> rangeCfg:register(t3);")
    else:
        fast=fast.replace("layout(std430,set=0,binding=0) readonly buffer Scene {uint scene[];};","layout(std430,set=0,binding=0) readonly buffer Mask {uint mask[];};\nlayout(std430,set=0,binding=4) readonly buffer RangeCfg {uint rangeCfg[];};")
    a=fast.index("V3 load3(");b=fast.index("V3 read3(",a);fast=fast[:a]+fast[b:]
    fast=fast.replace("if(any(u<V3(0,0,0))","if((mask[i]&0x80000000u)!=0u||any(u<V3(0,0,0))")
    a=fast.index("            if(params[p+3u]!=0u)");b=fast.index("            uint probe=",a)
    fast=fast[:a]+"            if((mask[i]&(1u<<k))==0u){++blocked;continue;}\n"+fast[b:]
    a=fast.index("    // Only reflected+emissive");b=fast.index("}\n",fast.index("for(uint a=18u",a))
    fast=fast[:a]+"""    uint q=rangeCfg[2]+i*4u;
    if(q+3u>=rangeCfg[3])return;
    V3 energy=r+e;
    bool bad=status!=0u||!(coverage>=0.0&&coverage<=1.00001)||accepted>8u||((coverage>0.0)!=(accepted>0u));
    for(uint c=0u;c<3u;++c)if(!(r[c]>=0.0&&e[c]>=0.0&&energy[c]<=1.e6))bad=true;
    if(bad||coverage==0.0)energy=V3(0,0,0);
    for(uint c=0u;c<3u;++c)results[q+c]=U(energy[c]);
    results[q+3u]=bad?0x80000000u:(coverage>0.0?(256u|accepted):0u);
"""+fast[b:]
    a="receiver(id.x);" if h else "receiver(gl_GlobalInvocationID.x);"
    b="if(id.x<rangeCfg[1])receiver(rangeCfg[0]+id.x);" if h else "if(gl_GlobalInvocationID.x<rangeCfg[1])receiver(rangeCfg[0]+gl_GlobalInvocationID.x);"
    assert fast.count(a)==1;fast=fast.replace(a,b)
    out+=f'inline constexpr char kGiFastReceiverCompute{lang}[] = R"BH({fast})BH";\n'
for lang in ("Hlsl","Glsl"):
    h=lang=="Hlsl"
    src=(root/"black_horizon_gi_update_sources.h").read_text()
    s=re.search(r'kGiUpdateTransportCompute'+lang+r'\[\]\s*=\s*R"BH\((.*?)\)BH"',src,re.S).group(1)
    if h:s="StructuredBuffer<uint> lightEnergy:register(t3);\n"+s
    else:s=s.replace("#version 450","#version 450\nlayout(std430,set=0,binding=4) readonly buffer LightEnergy {uint lightEnergy[];};",1)
    assert s.count("read3(light+4u)")==1
    s=s.replace("read3(light+4u)","V3(F(lightEnergy[l*3u]),F(lightEnergy[l*3u+1u]),F(lightEnergy[l*3u+2u]))")
    out+=f'inline constexpr char kGiFastTransportCompute{lang}[] = R"BH({s})BH";\n'
out+="}\n";path=root/"black_horizon_gi_fast_receiver_sources.h"
if args.check:
    if not path.exists() or path.read_text()!=out:raise SystemExit("fast receiver stale")
else:path.write_text(out,encoding="utf-8",newline="\n")
print("GI visibility and fused receiver sources synchronized")
