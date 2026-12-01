#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <vector>
namespace black::horizon {
// GI001: bounded deterministic CPU transport oracle. Linear RGB, metres,
// point intensity in candela-like radiometric units. No hidden ambient term.
// The receiving surface's BRDF is not applied: result is irradiance.
using GiVec3V1=std::array<double,3>;
struct GiTriangleV1 {
    GiVec3V1 a{},b{},c{},albedo{},emission{};
};
struct GiPointLightV1 {
    GiVec3V1 position{},intensity{};
    double radius=0; // zero: legacy unbounded inverse-square; positive: native finite falloff
};
struct GiReferenceDescV1 {
    GiVec3V1 position{},normal{0,1,0},environmentRadiance{};
    double rayBias=1e-5,maxDistance=100;
    std::uint32_t samples=1024;
    std::uint64_t maxTriangleTests=32ull*1024*1024;
    bool useBvh=false;
    std::uint64_t maxNodeTests=64ull*1024*1024;
    unsigned diffuseBounces=1; // CPU reference only, 1..4 surface interactions
};
struct GiReferenceResultV1 {
    GiVec3V1 reflectedIrradiance{},emissiveIrradiance{},environmentIrradiance{};
    std::uint64_t triangleTests=0,primaryHits=0,visibleLightSamples=0,blockedLightSamples=0;
    std::uint64_t nodeTests=0;
    // Orders 2..4, including secondary environment and emissive transport.
    std::array<GiVec3V1,3> additionalIrradiance{};
    std::array<std::uint64_t,3> additionalHits{};
};
// GI002 immutable owning acceleration structure. Original IDs are stable.
// Equal-distance hits choose the lowest original ID. A ray interval is [min,max).
struct GiRayV1 {
    GiVec3V1 origin{},direction{0,1,0};
    double minT=1e-5,maxT=100;
    std::uint32_t skip=UINT32_MAX;
};
struct GiRayHitV1 {std::uint32_t triangle=UINT32_MAX;double distance=0;};
struct GiRayWorkV1 {std::uint64_t triangles=0,nodes=0;};
class GiBvhV1 {
public:
    bool Build(std::span<const GiTriangleV1>) noexcept;
    // Identical median split and original-ID tie ordering, with per-triangle
    // bounds and centroids cached for the duration of a full construction.
    bool BuildPrecomputedV1(std::span<const GiTriangleV1>) noexcept;
    // Transactional O(N) refit of existing leaf order and topology. If the
    // surface-area heuristic exceeds the original build cost by maxRatio,
    // the caller must rebuild instead. Original triangle IDs are unchanged.
    bool Refit(std::span<const GiTriangleV1>,double maxRatio=1.5) noexcept;
    double RefitCostRatio()const noexcept{return refitCostRatio_;}
    bool Trace(const GiRayV1&,std::uint64_t maxTriangles,std::uint64_t maxNodes,
        GiRayWorkV1&,GiRayHitV1&) const noexcept;
    std::size_t TriangleCount()const noexcept{return triangles_.size();}
    std::size_t NodeCount()const noexcept{return nodes_.size();}
    std::span<const GiTriangleV1> Triangles()const noexcept{return triangles_;}
    // GI004: immutable packed FP32 geometry, preorder escape-index BVH.
    // Header4 words, node12 words, triangle12 words, original IDs preserved.
    // Output unchanged on failure; GPU inputs originate only from this packer.
    bool PackGpuTraceV1(std::vector<std::uint32_t>&) const noexcept;
private:
    struct Node {GiVec3V1 lo{},hi{};std::uint32_t first=0,count=0,left=0,right=0;};
    std::vector<GiTriangleV1> triangles_;
    std::vector<std::uint32_t> order_;
    std::vector<Node> nodes_;
    double buildCost_=0,refitCostRatio_=1;
    static double SurfaceCost(std::span<const Node>) noexcept;
    std::uint32_t BuildNode(std::uint32_t,std::uint32_t);
    struct BuildPrimitive {GiVec3V1 lo,hi,center;};
    bool BuildImpl(std::span<const GiTriangleV1>,bool) noexcept;
    std::uint32_t BuildNodePrecomputed(std::uint32_t,std::uint32_t,std::span<const BuildPrimitive>);
};
// One diffuse bounce at first hit. One-sided Lambert material, two-sided
// blockers. Misses contribute only to the separately reported environment.
// Fails transactionally on invalid data or budget exhaustion.
bool EvaluateGiReferenceV1(const GiReferenceDescV1&,std::span<const GiTriangleV1>,
    std::span<const GiPointLightV1>,GiReferenceResultV1&) noexcept;
// GI004 phase B: packed material/light/query data paired with the same BVH.
struct GiGpuTransportDescV1 {
    std::uint32_t samples=512,maxNodesPerSample=8192,maxTrianglesPerSample=8192;
};
bool PackGiGpuTransportV1(const GiBvhV1&,std::span<const GiPointLightV1>,
    std::span<const GiReferenceDescV1>,const GiGpuTransportDescV1&,
    std::vector<std::uint32_t>&) noexcept;
// Reuse an already validated, owning BVH across receiver evaluations.
bool EvaluateGiReferenceWithBvhV1(const GiReferenceDescV1&,const GiBvhV1&,
    std::span<const GiPointLightV1>,GiReferenceResultV1&) noexcept;
}
