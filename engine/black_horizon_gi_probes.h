#pragma once
#include "black_horizon_gi_reference.h"
namespace black::horizon {
// GI003 CPU probe field. X fastest, then Y, then Z. Each probe stores
// irradiance for +/- X,Y,Z (ambient-cube approximation), separate channels.
struct GiProbeGridDescV1 {
    GiVec3V1 origin{},spacing{1,1,1},environmentRadiance{};
    std::array<std::uint32_t,3> dimensions{2,2,2};
    std::uint32_t samplesPerLobe=256;
    double rayBias=1e-5,maxDistance=100;
    std::uint64_t maxTriangleTests=128ull*1024*1024,maxNodeTests=256ull*1024*1024;
};
struct GiProbeLobeV1 {
    GiVec3V1 reflected{},emissive{},environment{};
};
struct GiProbeV1 {std::array<GiProbeLobeV1,6> lobes{};};
struct GiProbeBakeStatsV1 {std::uint64_t primarySamples=0,triangleTests=0,nodeTests=0;};
struct GiProbeQueryV1 {
    GiVec3V1 position{},normal{0,1,0};
    bool visibility=true; // false only for diagnostic unoccluded comparison
    std::uint64_t maxTriangleTests=65536,maxNodeTests=65536;
};
struct GiProbeSampleV1 {
    GiProbeLobeV1 irradiance{};
    double coverage=0; // sum of surviving trilinear weights, before renormalization
    std::uint32_t accepted=0,blocked=0;
    GiRayWorkV1 work{};
};
// GI005A: GPU receiver input. Same grid order as transport lobe output.
struct GiGpuProbeReceiverV1 {
    GiProbeQueryV1 query{};
    GiVec3V1 baseColor{1,1,1};
    double metallic=0;
};
bool PackGiGpuProbeReceiversV1(const GiProbeGridDescV1&,
    std::span<const GiGpuProbeReceiverV1>,std::uint32_t maxNodes,
    std::uint32_t maxTriangles,std::vector<std::uint32_t>&) noexcept;
class GiProbeFieldV1 {
public:
    bool Bake(const GiProbeGridDescV1&,std::span<const GiTriangleV1>,
        std::span<const GiPointLightV1>,GiProbeBakeStatsV1&) noexcept;
    bool Sample(const GiProbeQueryV1&,GiProbeSampleV1&) const noexcept;
    std::span<const GiProbeV1> Probes()const noexcept{return probes_;}
private:
    GiProbeGridDescV1 desc_{};
    GiBvhV1 bvh_;
    std::vector<GiProbeV1> probes_;
};
}
