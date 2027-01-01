// Bounded all-resident page-local indirect argument mask.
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
