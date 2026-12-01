"""Range-dispatch variants of existing exact transport and receiver; status scan."""
import argparse,re
from pathlib import Path
root=Path(__file__).resolve().parents[1]/"engine/shaders"
p=argparse.ArgumentParser();p.add_argument("--check",action="store_true");args=p.parse_args()
out="#pragma once\nnamespace black::horizon::shaders {\n"
for kind in ("Transport","Receiver"):
    src=(root/("black_horizon_gi_"+kind.lower()+"_sources.h")).read_text()
    for lang in ("Hlsl","Glsl"):
        h=lang=="Hlsl";s=re.search(r'kGi'+kind+'Compute'+lang+r'\[\]\s*=\s*R"BH\((.*?)\)BH"',src,re.S).group(1)
        if h:s="StructuredBuffer<uint> rangeCfg:register(t"+("2" if kind=="Transport" else "3")+");\n"+s
        else:s=s.replace("#version 450","#version 450\nlayout(std430,set=0,binding="+("3" if kind=="Transport" else "4")+") readonly buffer RangeCfg {uint rangeCfg[];};",1)
        if kind=="Transport":
            a="transport(group.x,local.x);" if h else "transport(gl_WorkGroupID.x,gl_LocalInvocationID.x);"
            b="if(group.x<rangeCfg[1])transport(rangeCfg[0]+group.x,local.x);" if h else "if(gl_WorkGroupID.x<rangeCfg[1])transport(rangeCfg[0]+gl_WorkGroupID.x,gl_LocalInvocationID.x);"
        else:
            a="receiver(id.x);" if h else "receiver(gl_GlobalInvocationID.x);"
            b="if(id.x<rangeCfg[1])receiver(rangeCfg[0]+id.x);" if h else "if(gl_GlobalInvocationID.x<rangeCfg[1])receiver(rangeCfg[0]+gl_GlobalInvocationID.x);"
        assert s.count(a)==1;s=s.replace(a,b)
        out+=f'inline constexpr char kGiUpdate{kind}Compute{lang}[] = R"BH({s})BH";\n'
for lang in ("Hlsl","Glsl"):
    h=lang=="Hlsl"
    s=("StructuredBuffer<uint> data:register(t0);\nStructuredBuffer<uint> cfg:register(t1);\nRWStructuredBuffer<uint> result:register(u0);\ngroupshared uint invalid[64];\n" if h else "#version 450\nlayout(local_size_x=64) in;\nlayout(std430,set=0,binding=0) readonly buffer Input {uint data[];};\nlayout(std430,set=0,binding=1) readonly buffer Config {uint cfg[];};\nlayout(std430,set=0,binding=2) writeonly buffer Result {uint result[];};\nshared uint invalid[64];\n")
    s+=r"""
void scan(uint lane){
    uint errors=0u;
    for(uint i=lane;i<cfg[1];i+=64u){
        uint v=data[cfg[0]+i*cfg[2]];
        if(cfg[3]==0u?v!=0u:(v!=0u&&(v<257u||v>264u)))++errors;
    }
    invalid[lane]=errors;
    SYNC;
    for(uint stride=32u;stride>0u;stride>>=1u){
        if(lane<stride)invalid[lane]+=invalid[lane+stride];
        SYNC;
    }
    if(lane==0u)result[0]=invalid[0];
}
""".replace("SYNC","GroupMemoryBarrierWithGroupSync()" if h else "barrier()")
    s+=("[numthreads(64,1,1)] void main(uint3 id:SV_GroupThreadID){scan(id.x);}" if h else "void main(){scan(gl_LocalInvocationID.x);}")
    out+=f'inline constexpr char kGiUpdateStatusCompute{lang}[] = R"BH({s})BH";\n'
out+="}\n";path=root/"black_horizon_gi_update_sources.h"
if args.check:
    if not path.exists() or path.read_text()!=out:raise SystemExit("GI update stale")
else:path.write_text(out,encoding="utf-8",newline="\n")
print("GI update shaders synchronized")
