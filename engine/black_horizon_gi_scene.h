#pragma once
#include "scene.h"
#include "black_horizon_gi_reference.h"
#include <future>
namespace black::horizon {
// Explicit bounded world region. Whole overlapping triangles are retained,
// never silently truncate to fit the capacity. Omitted geometry outside this
// region is not available for bounce or visibility; this is a regional proxy.
struct GiSceneExtractDescV1 {
    GiVec3V1 lo{},hi{};
    std::uint32_t maxTriangles=262144;
    std::uint64_t maxSourceTriangles=4000000;
};
struct GiSceneExtractStatsV1 {
    std::uint64_t sourceTriangles=0,retained=0,outside=0,transparent=0,degenerate=0;
    std::uint32_t entities=0,retainedEntities=0,spotLightsOmitted=0;
};
struct GiSceneExtractV1 {
    std::vector<GiTriangleV1> triangles;
    std::vector<GiPointLightV1> lights;
    GiSceneExtractStatsV1 stats{};
    std::array<std::uint64_t,5> key{};
};
bool ExtractGiSceneV1(const Scene&,const GiSceneExtractDescV1&,GiSceneExtractV1&) noexcept;
// Rebuild only geometry/material records, keeping light slots and receiver
// probe queries verbatim. Source is a previously validated transport template.
struct GiGeometrySnapshotV1 {
    std::vector<std::uint32_t> geometry,params;
    GiSceneExtractStatsV1 stats{};
    unsigned changedEntities=0,reusedEntities=0;
    bool refitted=false,precomputed=false;
    // Conservative union of old/new changed entity triangle bounds, relative
    // to the immediately preceding successful cache snapshot.
    bool visibilityDeltaKnown=false,visibilityChanged=false;
    GiVec3V1 visibilityLo{},visibilityHi{};
    double refitCostRatio=1;
};
bool RebuildGiGeometryV1(const Scene&,const GiSceneExtractDescV1&,
    std::span<const std::uint32_t> transportTemplate,GiGeometrySnapshotV1&) noexcept;
// Cache only the bounded retained triangles per scene entity. Immutable
// mesh identity + transform + scene revisions determine reuse.
class GiGeometryCacheV1 {
    struct Entry {
        EntityHandle handle;
        std::shared_ptr<const MeshData> mesh;
        math::Mat4 world;
        std::shared_ptr<const GiSceneExtractV1> data;
    };
    std::vector<Entry> entries_;
    GiBvhV1 bvh_;
    std::array<std::uint64_t,3> key_{};
    GiSceneExtractDescV1 region_{};
    bool precomputed_=false;
public:
    void EnablePrecomputed(bool enabled) noexcept{precomputed_=enabled;}
    bool Update(const Scene&,const GiSceneExtractDescV1&,
        std::span<const std::uint32_t>,GiGeometrySnapshotV1&) noexcept;
    bool UpdateSnapshot(std::span<const SceneEntity>,std::array<std::uint64_t,3>,
        const GiSceneExtractDescV1&,std::span<const std::uint32_t>,GiGeometrySnapshotV1&) noexcept;
};
// One outstanding CPU build, no scene or GPU object access from the worker.
// Only immutable mesh references, copied transforms and owned template data
// cross the thread boundary. The future is destroyed before the cache.
struct GiGeometryWorkerResultV1 {
    GiGeometrySnapshotV1 snapshot;
    std::uint64_t revision=0;
    double buildMs=0;
    bool ok=false;
};
class GiGeometryWorkerV1 {
    GiGeometryCacheV1 cache_;
    std::future<GiGeometryWorkerResultV1> pending_;
public:
    // The async task captures this; keep the cache at a stable address.
    // pending_ is destroyed first and joins the task before cache_ is destroyed.
    GiGeometryWorkerV1()=default;
    GiGeometryWorkerV1(const GiGeometryWorkerV1&)=delete;
    GiGeometryWorkerV1& operator=(const GiGeometryWorkerV1&)=delete;
    GiGeometryWorkerV1(GiGeometryWorkerV1&&)=delete;
    GiGeometryWorkerV1& operator=(GiGeometryWorkerV1&&)=delete;
    bool Busy()const noexcept{return pending_.valid();}
    bool EnablePrecomputed(bool enabled) noexcept{if(Busy())return false;cache_.EnablePrecomputed(enabled);return true;}
    bool Initialize(const Scene&,const GiSceneExtractDescV1&,
        std::span<const std::uint32_t>,GiGeometrySnapshotV1&) noexcept;
    bool Start(const Scene&,const GiSceneExtractDescV1&,std::span<const std::uint32_t>) noexcept;
    // 0 pending/idle, 1 completed successfully, -1 failed. Never waits.
    int Poll(GiGeometryWorkerResultV1&) noexcept;
};
}
