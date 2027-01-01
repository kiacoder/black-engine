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
inline constexpr char kCertifiedResidentArgsHlsl[] = R"SH(// Bounded all-resident page-local indirect argument mask.
// One workgroup validates every membership flag before writing any draw.
// Invalid membership selects the entire lossless base; immutable slot map
// must be a complete host-validated cluster permutation.
struct ResidentSlot { uint clusterId; uint indexCount; uint firstIndex; int vertexOffset; };
StructuredBuffer<uint> flags : register(t0);
StructuredBuffer<ResidentSlot> slots : register(t1);
StructuredBuffer<uint> params : register(t2); // clusterCount, baseCount, slotCount, expectedGuard
RWStructuredBuffer<uint> args : register(u0);
RWStructuredBuffer<uint> resultStatus : register(u1);
groupshared uint invalid;
[numthreads(64,1,1)]
void main(uint3 groupId : SV_GroupID, uint3 laneId : SV_GroupThreadID) {
    if (groupId.x != 0u || groupId.y != 0u || groupId.z != 0u) return;
    uint lane=laneId.x, count=params[0], base=params[1], slotCount=params[2];
    // Host contract: buffers have exactly these bounded logical extents.
    if(count==0u || count>16384u || base==0u || base>count || slotCount!=count) {
        if(lane==0u)resultStatus[0]=2u;
        return;
    }
    if(lane==0u)invalid=flags[count]==params[3]?0u:1u;
    GroupMemoryBarrierWithGroupSync();
    for(uint i=lane;i<count;i+=64u){
        if(flags[i]>1u){uint ignored;InterlockedOr(invalid,1u,ignored);}
        ResidentSlot r=slots[i];
        if(r.clusterId>=count||r.indexCount==0u||r.indexCount%3u!=0u){uint ignored;InterlockedOr(invalid,2u,ignored);}
    }
    GroupMemoryBarrierWithGroupSync();
    if(lane==0u)resultStatus[0]=invalid;
    for(uint i=lane;i<slotCount;i+=64u){
        ResidentSlot r=slots[i];
        bool selected=false;
        if((invalid&2u)==0u){
            selected=(invalid&1u)!=0u?r.clusterId<base:flags[r.clusterId]==1u;
        }
        uint offset=i*5u;
        args[offset]=selected?r.indexCount:0u;
        args[offset+1u]=selected?1u:0u;
        args[offset+2u]=r.firstIndex;
        args[offset+3u]=asuint(r.vertexOffset);
        args[offset+4u]=0u;
    }
}
)SH";
inline constexpr char kCertifiedResidentArgsGlsl[] = R"SH(#version 450
// Bounded all-resident page-local indirect argument mask.
layout(local_size_x=64,local_size_y=1,local_size_z=1) in;
struct ResidentSlot { uint clusterId; uint indexCount; uint firstIndex; int vertexOffset; };
layout(std430,set=0,binding=0) readonly buffer Flags {uint flags[];};
layout(std430,set=0,binding=1) readonly buffer Slots {ResidentSlot slots[];};
layout(std430,set=0,binding=2) readonly buffer Params {uint params[];};
layout(std430,set=0,binding=3) writeonly buffer Args {uint args[];};
layout(std430,set=0,binding=4) writeonly buffer Status {uint resultStatus[];};
shared uint invalid;
void main(){
    if(any(notEqual(gl_WorkGroupID,uvec3(0u))))return;
    uint lane=gl_LocalInvocationID.x,count=params[0],base=params[1],slotCount=params[2];
    if(count==0u||count>16384u||base==0u||base>count||slotCount!=count){
        if(lane==0u)resultStatus[0]=2u;
        return;
    }
    if(lane==0u)invalid=flags[count]==params[3]?0u:1u;
    barrier();
    for(uint i=lane;i<count;i+=64u){
        if(flags[i]>1u)atomicOr(invalid,1u);
        ResidentSlot r=slots[i];
        if(r.clusterId>=count||r.indexCount==0u||r.indexCount%3u!=0u)atomicOr(invalid,2u);
    }
    barrier();
    if(lane==0u)resultStatus[0]=invalid;
    for(uint i=lane;i<slotCount;i+=64u){
        ResidentSlot r=slots[i];
        bool selected=false;
        if((invalid&2u)==0u) selected=(invalid&1u)!=0u?r.clusterId<base:flags[r.clusterId]==1u;
        uint offset=i*5u;
        args[offset]=selected?r.indexCount:0u;
        args[offset+1u]=selected?1u:0u;
        args[offset+2u]=r.firstIndex;
        args[offset+3u]=uint(r.vertexOffset);
        args[offset+4u]=0u;
    }
}
)SH";
}
