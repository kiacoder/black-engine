#pragma once
#include "black_horizon.h"
#include <cstddef>
#include <span>
#include <vector>

namespace black::horizon {
// View-space convention: +Z forward, +X right, +Y up. All distances in
// metres. Finite radius is part of the authored light, not a culling LOD.
struct LocalLightV1 {
    Float3 position{};
    Float3 color{1,1,1};
    float intensityCandela=100;
    float radius=5;
    bool spot=false;
    Float3 direction{0,0,1}; // from light toward illuminated surface
    float innerCos=.9f,outerCos=.7f;
    bool operator==(const LocalLightV1&) const noexcept=default;
};
bool Validate(const LocalLightV1&) noexcept;
Float3 EvaluateLocalLightV1(const LocalLightV1&,const Surface&,const Float3& position,
    const Float3& normal,const Float3& view) noexcept;

struct LightClusterDescV1 {
    std::uint32_t tilesX=32,tilesY=18,slices=24;
    float nearZ=.1f,farZ=1000,tanHalfX=1.0f,tanHalfY=.5625f;
    std::uint32_t maxReferences=8u*1024u*1024u;
    bool separableAssignment=true; // false: six-plane per-cell reference
};
struct LightClusterGridV1 {
    LightClusterDescV1 desc{};
    std::vector<double> xEdges,yEdges,zEdges;
    std::vector<std::uint32_t> offsets,indices; // CSR, original light order
    std::uint64_t candidateReferences=0;
};
// Transactional. Capacity failure never truncates a cluster: caller must
// use brute force or rebuild with a larger budget. Grid is immutable until
// camera/light changes; it must be paired with the original light array.
bool BuildLightClusterGridV1(const LightClusterDescV1&,std::span<const LocalLightV1>,LightClusterGridV1&);
// BEP014 GPU axis layout. Header/edges only; allocate totalWords on GPU,
// then populate masks with the assignment kernel. No CSR construction.
// False leaves both outputs untouched; caller must choose a safe fallback.
bool BuildLightAxisLayoutV1(const LightClusterDescV1&,std::uint32_t lightCount,
    std::uint32_t sampleCount,std::vector<std::uint32_t>& header,std::uint32_t& totalWords);
// Reuses a separate caller-owned scratch vector, preserving transactionality.
bool BuildLightAxisLayoutV1(const LightClusterDescV1&,std::uint32_t lightCount,
    std::uint32_t sampleCount,std::vector<std::uint32_t>& header,std::uint32_t& totalWords,
    std::vector<std::uint32_t>& scratch);
bool FindLightClusterV1(const LightClusterGridV1&,const Float3&,std::uint32_t& cluster) noexcept;
std::span<const std::uint32_t> ClusterLightsV1(const LightClusterGridV1&,std::uint32_t cluster) noexcept;
}
