#pragma once

// Canonical HLSL and GLSL sources; generated SPIR-V/DXBC are source matched.
namespace black::shaders {
inline constexpr char kCertifiedFrontierHlsl[] = R"SH(// Exact integer-key certified frontier selection from CPU-projected errors.
StructuredBuffer<uint4> nodes : register(t0);
StructuredBuffer<uint2> clusters : register(t1);
StructuredBuffer<uint> params : register(t2);
RWStructuredBuffer<uint> output : register(u0);
bool Less(uint2 a,uint2 b){return a.y<b.y||(a.y==b.y&&a.x<b.x);}
bool Coarse(uint4 n){
    uint2 e=n.zw;
    uint2 limit=(n.y&2u)!=0u?uint2(params[2],params[3]):uint2(params[4],params[5]);
    return (n.y&1u)!=0u&&(Less(e,limit)||((n.y&2u)!=0u&&all(e==limit)));
}
[numthreads(64,1,1)]
void main(uint3 tid:SV_DispatchThreadID){
    uint id=tid.x;
    if(id>=params[1])return;
    uint2 record=clusters[id];
    uint n=record.x;
    if(record.y>1u||n>=params[0]){output[id]=2u;return;}
    bool selected=false;
    [loop] for(uint depth=0u;depth<64u;++depth){
        if(n>=params[0]){output[id]=2u;return;}
        uint4 node=nodes[n];
        if(node.y>3u||node.w>0x7fefffffu){output[id]=2u;return;}
        bool choose=Coarse(node);
        selected=depth==0u?(choose==(record.y!=0u)):selected&&!choose;
        n=node.x;
        if(n==0xffffffffu){output[id]=selected?1u:0u;return;}
    }
    output[id]=2u;
}
)SH";
inline constexpr char kCertifiedFrontierGlsl[] = R"SH(#version 450
// Exact integer-key certified frontier selection from CPU-projected errors.
layout(local_size_x=64,local_size_y=1,local_size_z=1) in;
layout(std430,set=0,binding=0) readonly buffer Nodes {uvec4 nodes[];};
layout(std430,set=0,binding=1) readonly buffer Clusters {uvec2 clusters[];};
layout(std430,set=0,binding=2) readonly buffer Params {uint params[];};
layout(std430,set=0,binding=3) writeonly buffer Output {uint outputFlags[];};
bool lessKey(uvec2 a,uvec2 b){return a.y<b.y||(a.y==b.y&&a.x<b.x);}
bool coarse(uvec4 n){
    uvec2 e=n.zw;
    uvec2 limit=(n.y&2u)!=0u?uvec2(params[2],params[3]):uvec2(params[4],params[5]);
    return (n.y&1u)!=0u&&(lessKey(e,limit)||((n.y&2u)!=0u&&all(equal(e,limit))));
}
void main(){
    uint id=gl_GlobalInvocationID.x;
    if(id>=params[1])return;
    uvec2 record=clusters[id];
    uint n=record.x;
    if(record.y>1u||n>=params[0]){outputFlags[id]=2u;return;}
    bool selected=false;
    for(uint depth=0u;depth<64u;++depth){
        if(n>=params[0]){outputFlags[id]=2u;return;}
        uvec4 node=nodes[n];
        if(node.y>3u||node.w>0x7fefffffu){outputFlags[id]=2u;return;}
        bool choose=coarse(node);
        selected=depth==0u?(choose==(record.y!=0u)):selected&&!choose;
        n=node.x;
        if(n==0xffffffffu){outputFlags[id]=selected?1u:0u;return;}
    }
    outputFlags[id]=2u;
}
)SH";
}
