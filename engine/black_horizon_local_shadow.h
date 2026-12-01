#pragma once
#include "black_horizon_shadow_pages.h"
#include <bit>
namespace black::horizon {
// World-space point-light depth cache. Face order +X,-X,+Y,-Y,+Z,-Z.
// All casters must be supplied, even off camera. Bounds alone never prove visibility.
struct PointShadowDescV1 {
    std::uint64_t lightId=0;
    Float3 position{};
    float radius=5,nearPlane=.02f;
    std::uint32_t faceTexels=256,guardTexels=2,maxReferences=65536;
    // Revision covers depth encoding, cull/bias/raster state and shader changes.
    std::uint64_t rasterRevision=0;
};
struct PointShadowPlanV1 {
    PointShadowDescV1 desc{};
    std::vector<ShadowCasterV1> casters; // sorted by stable ID
    std::array<std::uint32_t,7> offsets{};
    std::vector<std::uint32_t> indices;
};
// Transactional, conservative sphere and guarded face-plane rejection.
bool BuildPointShadowPlanV1(const PointShadowDescV1&,std::span<const ShadowCasterV1>,PointShadowPlanV1&);
std::span<const std::uint32_t> PointShadowFaceCastersV1(const PointShadowPlanV1&,unsigned face) noexcept;
// Projection contract: row-vector, row-major, XY [-1,1], depth [0,1].
// Face basis right/up/forward is right-handed. Guard extends the interior
// 90-degree frustum; API-specific raster Y conversion is separate.
struct PointShadowProjectionV1 {
    unsigned face=0;
    double u=0,v=0,depth=0; // normalized tile UV, V increases downward
    double forwardDistance=0;
};
bool PointShadowFaceMatrixV1(const PointShadowDescV1&,unsigned face,std::array<double,16>&) noexcept;
// Select dominant absolute component, ties X then Y then Z. Reject receivers
// outside spherical range or before selected near plane; no implicit visibility.
bool ProjectPointShadowReceiverV1(const PointShadowDescV1&,const Float3&,PointShadowProjectionV1&) noexcept;
// Explicit face variant for guard/seam validation; same spherical range.
bool ProjectPointShadowFaceV1(const PointShadowDescV1&,unsigned face,const Float3&,PointShadowProjectionV1&) noexcept;
bool DecodePointShadowDepthV1(const PointShadowDescV1&,double depth,double& forwardDistance) noexcept;
// Trusted builder outputs only. Reuse is eligibility, NOT GPU residency or fence safety.
// Caller must increment caster contentRevision on every depth-affecting change.
bool MatchPointShadowFacesV1(const PointShadowPlanV1&,const PointShadowPlanV1&,std::array<bool,6>& reusable) noexcept;

// LS003: fixed-size guarded D32 tiles. Payload bytes exclude native allocation alignment.
struct PointShadowAtlasDescV1 {
    std::uint32_t faceTexels=256,guardTexels=2,columns=8,rows=6,maxExtent=8192;
    std::uint64_t maxPayloadBytes=16u*1024u*1024u;
};
struct PointShadowAtlasLayoutV1 {
    std::uint32_t tileExtent=0,width=0,height=0,capacity=0;
    std::uint64_t payloadBytes=0;
    bool operator==(const PointShadowAtlasLayoutV1&) const noexcept=default;
};
struct PointShadowTileV1 {std::uint32_t x=0,y=0,extent=0;};
bool BuildPointShadowAtlasLayoutV1(const PointShadowAtlasDescV1&,PointShadowAtlasLayoutV1&) noexcept;
bool PointShadowAtlasTileV1(const PointShadowAtlasLayoutV1&,std::uint32_t slot,PointShadowTileV1&) noexcept;
struct PointShadowFaceRequestV1 {
    std::uint64_t lightId=0,depthRevision=0; // unique revision per depth-producing face content
    unsigned face=0;
};
struct PointShadowSlotHandleV1 {
    std::uint64_t atlasEpoch=0,generation=0;
    std::uint32_t slot=UINT32_MAX;
};
struct PointShadowAtlasSlotV1 {
    PointShadowFaceRequestV1 content{};
    std::uint64_t generation=0,lastUseFence=0;
};
struct PointShadowAtlasStateV1 {
    PointShadowAtlasLayoutV1 layout{};
    std::uint64_t atlasEpoch=0,completedFence=0,lastSubmitFence=0;
    std::vector<PointShadowAtlasSlotV1> slots;
};
struct PointShadowAtlasAssignmentV1 {
    PointShadowSlotHandleV1 handle{};
    bool redraw=false;
};
// Epoch must be nonzero and unique for every recreated physical atlas.
bool InitPointShadowAtlasV1(const PointShadowAtlasDescV1&,std::uint64_t epoch,PointShadowAtlasStateV1&);
// Single ordered graphics queue, trusted state, complete set of faces used by
// this submission. Reuse clean faces even in flight; never overwrite a busy
// slot. Failure leaves both outputs unchanged. Publish candidate ONLY after
// successful raster+sampling submission signaling submitFence. Failed or
// abandoned submissions discard it. Resource barriers/lifetime are separate.
bool PlanPointShadowAtlasSubmissionV1(const PointShadowAtlasStateV1& current,
    std::span<const PointShadowFaceRequestV1> requests,std::uint64_t completedFence,
    std::uint64_t submitFence,PointShadowAtlasStateV1& candidate,
    std::vector<PointShadowAtlasAssignmentV1>& assignments);
bool IsPointShadowSlotCurrentV1(const PointShadowAtlasStateV1&,const PointShadowSlotHandleV1&) noexcept;
// 80-byte std140/HLSL receiver ABI. Missing faces use UINT32_MAX.
// Caller must bind the matching atlas and guarantee queue-ordered depth writes.
struct alignas(16) PointShadowReceiverTableV1 {
    std::array<float,4> lightRadius{};
    std::array<float,4> projection{}; // near, guard slope, normalized depth bias, filter mode (0 hard, 1 PCF, 2 plane-corrected PCF)
    std::array<std::uint32_t,4> layout{}; // tile extent, columns, capacity, reserved
    std::array<std::uint32_t,8> slots{}; // six face slots, two padding entries
};
static_assert(sizeof(PointShadowReceiverTableV1)==80);
// Four 20-word records followed by 64 direct authored-index offsets.
// Sentinel UINT32_MAX means no shadow for this light.
using PointShadowLiveTableV1=std::array<std::uint32_t,144>;
inline bool PackPointShadowLiveTableV1(std::span<const PointShadowReceiverTableV1> tables,PointShadowLiveTableV1& out) noexcept{
    if(tables.empty()||tables.size()>4)return false;
    PointShadowLiveTableV1 packed{};
    for(unsigned i=80;i<144;++i)packed[i]=UINT32_MAX;
    const auto& layout=tables.front().layout;
    if(!layout[0]||!layout[1]||layout[2]!=tables.size()*6)return false;
    std::array<bool,24> used{};
    for(unsigned i=0;i<tables.size();++i){
        const auto& t=tables[i];const auto index=t.layout[3];
        if(index>=64||packed[80+index]!=UINT32_MAX||t.layout[0]!=layout[0]||t.layout[1]!=layout[1]||t.layout[2]!=layout[2])return false;
        for(unsigned f=0;f<6;++f){const auto s=t.slots[f];if(s>=layout[2]||used[s])return false;used[s]=true;}
        const auto words=std::bit_cast<std::array<std::uint32_t,20>>(t);
        for(unsigned j=0;j<20;++j)packed[i*20+j]=words[j];
        packed[80+index]=i*20;
    }
    out=packed;return true;
}
bool PackPointShadowReceiverTableV1(const PointShadowDescV1&,const PointShadowAtlasStateV1&,
    std::span<const PointShadowFaceRequestV1>,std::span<const PointShadowAtlasAssignmentV1>,
    float depthBias,PointShadowReceiverTableV1&) noexcept;
}
