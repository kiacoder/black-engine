#pragma once
#include "black_horizon.h"
#include <cstdint>
#include <span>
#include <vector>

namespace black::horizon {
// CPU directional shadow page reference. Coordinates are world metres.
// The light basis is anchored at the world origin, with +Z along the
// direction of light travel. Page IDs are signed world-grid coordinates.
struct ShadowBoundsV1 {
    Float3 min{},max{};
    bool operator==(const ShadowBoundsV1&) const noexcept=default;
};
struct ShadowCasterV1 {
    std::uint64_t id=0,contentRevision=0;
    ShadowBoundsV1 bounds{};
    bool operator==(const ShadowCasterV1&) const noexcept=default;
};
struct DirectionalShadowDescV1 {
    Float3 cameraPosition{},directionToLight{0,1,0};
    ShadowBoundsV1 receiverBounds{};
    double finestTexelWorld=.025;
    std::uint32_t pageTexels=128,pagesPerAxis=16,levels=4,guardTexels=2;
    std::uint32_t maxReferences=8u*1024u*1024u;
    bool fastAssignment=true;
    // Texel scale doubles per level by default; optional quadrupling.
    std::uint32_t levelExponentStep=1;
};
struct ShadowPageKeyV1 {
    std::uint32_t level=0;
    std::int64_t x=0,y=0;
    bool operator==(const ShadowPageKeyV1&) const noexcept=default;
};
struct DirectionalShadowPageV1 {
    ShadowPageKeyV1 key{};
    double minX=0,minY=0,maxX=0,maxY=0,guardWorld=0,texelWorld=0;
};
struct ShadowProjectedBoundsV1 {std::array<double,3> lo{},hi{};};
struct DirectionalShadowPlanV1 {
    std::array<double,3> right{},up{},forward{};
    double minDepth=0,maxDepth=0;
    std::uint32_t pageTexels=0,guardTexels=0;
    std::vector<DirectionalShadowPageV1> pages;
    std::vector<ShadowCasterV1> casters;
    std::vector<std::uint32_t> offsets,indices;
    std::uint64_t overlapTests=0;
    // Immutable input snapshot for camera-only replanning.
    ShadowBoundsV1 receiverBounds{};
    Float3 directionToLight{};
    std::vector<ShadowProjectedBoundsV1> projectedCasters;
    std::uint32_t reusedAssignments=0;
};
// Full clipmap windows, not receiver demand or physical residency.
// Includes off-camera upstream casters; no depth/caster count truncation.
// Failure leaves output unchanged (caller must rebuild/fallback).
bool BuildDirectionalShadowPlanV1(const DirectionalShadowDescV1&,
    std::span<const ShadowCasterV1>,DirectionalShadowPlanV1&);
// Camera-only pan of a trusted plan produced by Build/ Pan. Caster order,
// content, bounds, receiver domain and light direction must be unchanged.
// Copies existing CSR lists for overlapping identical pages, evaluates
// incoming pages only. UINT32_MAX in oldPages denotes an incoming page.
// Failure leaves both outputs unchanged.
bool PanDirectionalShadowPlanV1(const DirectionalShadowDescV1&,const DirectionalShadowPlanV1& previous,
    DirectionalShadowPlanV1&,std::vector<std::uint32_t>& oldPages);
// Row-vector, row-major double precision world-to-shadow clip matrix.
// XY maps guarded page to [-1,1], Z maps shared depth domain to [0,1].
// GPU conversion/rebasing and API-specific raster Y convention are separate.
bool DirectionalShadowPageMatrixV1(const DirectionalShadowPlanV1&,std::uint32_t page,
    std::array<double,16>& output) noexcept;
// Bounded native receiver reference ABI: up to 4 levels, 4x4 pages/level.
// World coordinates must be representable in float; large-world rebasing is separate.
// UINT32_MAX denotes a missing page. A missing finest page falls back to
// the next resident covering level, never to another physical slot.
struct alignas(16) ShadowClipmapTableV1 {
    std::array<float,4> params{}; // mode, normalized depth bias, interior, guard
    std::array<std::uint32_t,4> layout{}; // levels, pagesPerAxis, atlas columns, capacity
    std::array<float,4> right{},up{},depth{}; // depth includes translation
    std::array<std::array<float,4>,4> levels{}; // signed page origin XY, texel size, reserved
    std::array<std::array<std::uint32_t,4>,16> slots{};
    std::array<std::uint32_t,28> padding{};
};
static_assert(sizeof(ShadowClipmapTableV1)==512);
// Optional sharedEmptySlot may alias only empty CSR pages. Caller must
// initialize the entire tile to clear depth and keep it immutable while used.
// Missing slots retain their ordinary coarser-level fallback semantics.
bool PackShadowClipmapTableV1(const DirectionalShadowPlanV1&,std::span<const std::uint32_t> slots,
    std::uint32_t atlasColumns,std::uint32_t atlasRows,std::uint32_t mode,float bias,ShadowClipmapTableV1&,
    std::uint32_t sharedEmptySlot=UINT32_MAX);
// Marks logical pages that can be selected by a finest-first receiver.
// Conservative: only fully covered coarse pages are removed. No camera
// frustum, occlusion or caster visibility assumptions. Failure is transactional.
bool SelectDirectionalShadowHierarchyDemandV1(const DirectionalShadowPlanV1&,
    std::vector<std::uint8_t>& demanded);
std::span<const std::uint32_t> ShadowPageCastersV1(const DirectionalShadowPlanV1&,std::uint32_t page) noexcept;
// Exact page reuse eligibility. Caller must increment contentRevision for
// ANY change to depth-producing geometry, transforms, alpha or raster state.
// A true bit is not a GPU residency/fence guarantee.
bool MatchDirectionalShadowPagesV1(const DirectionalShadowPlanV1& previous,
    const DirectionalShadowPlanV1& next,std::vector<std::uint8_t>& reusable);
}
