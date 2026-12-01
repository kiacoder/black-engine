"""GI005A: derive receiver traversal from the validated transport shader."""
import argparse,re
from pathlib import Path
root=Path(__file__).resolve().parents[1]/"engine/shaders"
p=argparse.ArgumentParser();p.add_argument("--check",action="store_true");args=p.parse_args()
source=(root/"black_horizon_gi_transport_sources.h").read_text()
output="#pragma once\nnamespace black::horizon::shaders {\n"
for lang in ("Hlsl","Glsl"):
    h=lang=="Hlsl"
    src=re.search(r'kGiTransportCompute'+lang+r'\[\]\s*=\s*R"BH\((.*?)\)BH"',source,re.S).group(1)
    prefix=src[:src.index("float radical")]
    # Visibility only: conservative barycentric edge slack prevents
    # FP32 cracks at adjacent blocker triangles. Do not modify primary
    # transport intersection semantics. Deliberately biases grazing edges
    # toward occlusion; exact watertight arithmetic remains future work.
    assert prefix.count("if(u<0.0||u>1.0)")==1
    assert prefix.count("if(w<0.0||u+w>1.0)")==1
    prefix=prefix.replace("if(u<0.0||u>1.0)","if(u< -8.e-6||u>1.0+8.e-6)")
    prefix=prefix.replace("if(w<0.0||u+w>1.0)","if(w< -8.e-6||u+w>1.0+8.e-6)")
    if h:prefix=prefix.replace("RWStructuredBuffer<uint> results:register(u0);","StructuredBuffer<uint> lobes:register(t2);\nRWStructuredBuffer<uint> results:register(u0);")
    else:prefix=prefix.replace("layout(std430,set=0,binding=2) writeonly buffer Results","layout(std430,set=0,binding=2) readonly buffer Lobes {uint lobes[];};\nlayout(std430,set=0,binding=3) writeonly buffer Results")
    prefix+="#define U3 "+("uint3" if h else "uvec3")+"\n"
    body=r"""
V3 readLobe(uint p){return V3(F(lobes[p]),F(lobes[p+1u]),F(lobes[p+2u]));}
void receiver(uint i){
    if(i>=params[0])return;
    uint p=16u+i*12u;
    V3 pos=read3(p),normal=normalize(read3(p+4u)),origin=read3(4u),spacing=read3(8u);
    float bias=F(params[7]),metal=F(params[p+7u]);
    U3 dims=U3(params[12],params[13],params[14]);
    V3 u=(pos-origin)/spacing;
    V3 r=V3(0,0,0),e=r,v=r;
    float coverage=0.0;uint accepted=0u,blocked=0u,nt=0u,tt=0u,status=0u;
    if(any(u<V3(0,0,0))||any(u>V3(dims-U3(1,1,1))))status=4u;
    else{
        U3 base=min(U3(u),dims-U3(2,2,2));
        V3 f=u-V3(base),rayOrigin=pos+normal*bias;
        for(uint k=0u;k<8u;++k){
            U3 corner=base+U3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
            float w=((k&1u)!=0u?f.x:1.0-f.x)*((k&2u)!=0u?f.y:1.0-f.y)*((k&4u)!=0u?f.z:1.0-f.z);
            if(w<=0.0)continue;
            if(params[p+3u]!=0u){
                V3 delta=origin+spacing*V3(corner)-rayOrigin;float dist=length(delta);
                if(dist>bias){
                    uint id,off;float t;
                    trace(rayOrigin,delta/dist,0.0,dist,0xffffffffu,id,off,t,nt,tt,status);
                    if(status!=0u)break;
                    if(id!=0xffffffffu){++blocked;continue;}
                }
            }
            uint probe=(corner.z*dims.y+corner.y)*dims.x+corner.x;
            for(uint a=0u;a<3u;++a){
                float weight=w*normal[a]*normal[a];if(weight==0.0)continue;
                uint l=(probe*6u+a*2u+(normal[a]<0.0?1u:0u))*16u;
                if(lobes[l+3u]!=0u){status=8u;break;}
                r+=readLobe(l)*weight;e+=readLobe(l+4u)*weight;v+=readLobe(l+8u)*weight;
            }
            if(status!=0u)break;
            coverage+=w;++accepted;
        }
    }
    if(status!=0u||coverage<=0.0){r=V3(0,0,0);e=r;v=r;coverage=0.0;}
    else{r/=coverage;e/=coverage;v/=coverage;}
    // Only reflected+emissive indirect energy. Environment is separate
    // to avoid counting existing sky lighting twice. Lambert diffuse
    // reference, no specular or Fresnel term.
    V3 diffuse=(r+e)*read3(p+8u)*((1.0-metal)/3.14159265358979323846);
    uint q=i*24u;
    for(uint a=0u;a<3u;++a){results[q+a]=U(r[a]);results[q+4u+a]=U(e[a]);results[q+8u+a]=U(v[a]);results[q+12u+a]=U(diffuse[a]);}
    results[q+3u]=status;results[q+7u]=U(coverage);results[q+11u]=accepted;results[q+15u]=blocked;
    results[q+16u]=nt;results[q+17u]=tt;
    for(uint a=18u;a<24u;++a)results[q+a]=0u;
}
"""
    # GLSL vector comparisons use relational builtins.
    if not h:body=body.replace("any(u<V3(0,0,0))||any(u>V3(dims-U3(1,1,1)))","any(lessThan(u,V3(0,0,0)))||any(greaterThan(u,V3(dims-U3(1,1,1))))")
    entry="[numthreads(64,1,1)] void main(uint3 id:SV_DispatchThreadID){receiver(id.x);}" if h else "void main(){receiver(gl_GlobalInvocationID.x);}"
    output+=f'inline constexpr char kGiReceiverCompute{lang}[] = R"BH({prefix}{body}{entry}\n)BH";\n'
output+="}\n"
path=root/"black_horizon_gi_receiver_sources.h"
if args.check:
    if not path.exists() or path.read_text()!=output:raise SystemExit("GI receiver stale")
else:path.write_text(output,encoding="utf-8",newline="\n")
print("GI receiver sources synchronized")
