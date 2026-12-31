#pragma once
#include "black_mesh_gpu_page_cache.h"
#include "black_mesh_streaming_runtime.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace black::mesh {

class BlackMeshPageSkinDeformerV1;
class BlackMeshDeformedResidentBatch;

struct BlackMeshResidentDrawBatch {
    std::uint32_t pageId = 0;
    rhi::BufferHandle vertices{};
    rhi::BufferHandle indices{};
    rhi::BufferHandle normals{};
    rhi::BufferHandle tangents{};
    rhi::BufferHandle texcoords0{};
    rhi::BufferHandle jointIndices{};
    rhi::BufferHandle jointWeights{};
    rhi::BufferHandle triangleMaterialIds{};
    rhi::BufferHandle packedBuffer{};
    BlackMeshPackedPageLayoutV1 packedLayout{};
    std::vector<std::uint32_t> clusterIds;
    std::vector<rhi::DrawIndexedIndirectArgs> arguments;
    rhi::BufferHandle jointIndices1{};
    rhi::BufferHandle jointWeights1{};
    bool extendedSkinning=false;
    bool jointInverseTransposeNormals=false;
    bool dualQuaternionSkinning=false;
    BlackMeshPackedPageLayoutV2 packedLayoutV2{};
    std::array<std::uint64_t,10> streamBytes{};
    std::array<float,3> bindMin{},bindMax{};
};

enum class BlackMeshDrawPlanResult : std::uint8_t {
    ready,
    missingResidency,
    invalidCluster,
    allocationFailed,
    unsupportedSkinning,
};

class BlackMeshVirtualGeometryRuntime {
public:
    struct Options {
        std::uint64_t cpuBudgetBytes = 64ull * 1024 * 1024;
        std::uint64_t gpuBudgetBytes = 64ull * 1024 * 1024;
        BlackMeshPageReader::Limits readerLimits{};
        std::uint32_t maxUploadsPerPump = 2;
        bool packGpuPageStreams=false;
        std::uint32_t prefetchRadiusPages = 1;
        // Recently visible pages stay warm (but not protected) for a short
        // grace window. They are never reloaded solely for warmth.
        std::uint32_t temporalWarmFrames = 3;
        // Opt-in staging for a consumer that understands all ten streams;
        // does not independently enable animated rasterization.
        bool allowExtendedPageUpload=false;
        // Optional exact decoded-page ownership proof before GPU upload.
        // The caller retains the immutable atlas; no second geometry copy.
        std::shared_ptr<const GpuLodHierarchy> expectedHierarchy;
    };

    enum class RequestResult : std::uint8_t {
        ready,
        queued,
        saturated,
        invalidPage,
        failed,
    };

    bool Initialize(
        rhi::IDevice& device,
        std::wstring path,
        BlackMeshPageLayout layout,
        std::vector<BlackMeshPageFileRange> ranges,
        Options options,
        std::string& error);

    void Stop();

    RequestResult RequestPage(
        std::uint32_t pageId,
        std::uint64_t frameSerial,
        bool prefetch = true);
    RequestResult RequestCluster(
        std::uint32_t clusterId,
        std::uint64_t frameSerial,
        bool prefetch = true);

    // Marks the exact currently visible/requested page working set. Protected
    // pages are touched for LRU freshness and cannot be evicted by speculative
    // uploads until the next call replaces the set.
    bool SetActivePages(
        std::span<const std::uint32_t> pageIds,
        std::uint64_t frameSerial);
    // Low-priority speculative requests. These pages are never protected and
    // cannot evict the current active working set. A valid batch publishes
    // all eligible logical intents together; invalid or unstageable batches
    // leave existing demand unchanged. I/O admission and uploads occur in Pump;
    // later asynchronous failures are reported through FailureCount/LastError.
    bool PrefetchPages(
        std::span<const std::uint32_t> pageIds,
        std::uint64_t frameSerial);

    // Non-blocking owner-thread progress. It drains completed disk work,
    // submits bounded GPU uploads, and polls upload fences.
    void Pump(std::uint64_t frameSerial);

    bool FallbackReady() const noexcept;
    bool IsPageReady(std::uint32_t pageId) const noexcept;
    bool IsClusterReady(std::uint32_t clusterId) const noexcept;
    BlackMeshGpuPageView PageView(std::uint32_t pageId) const noexcept;
    const BlackMeshGpuClusterDraw* ClusterDraw(
        std::uint32_t clusterId) const noexcept;

    // Converts a logical cluster set into deterministic page-grouped RHI
    // indirect batches. This succeeds only when every requested cluster has
    // fence-complete GPU residency, so callers can fall back atomically.
    BlackMeshDrawPlanResult BuildResidentDrawPlan(
        std::span<const std::uint32_t> clusterIds,
        std::uint64_t frameSerial,
        std::vector<BlackMeshResidentDrawBatch>& output,
        bool allowExtendedDrawPlan=false);

    // Explicit animated renderer handoff. The source pages must stay active
    // and protected through the final draw fence. The selected draw plan is
    // published only when every page's deformation and conservative bounds
    // are verified; no partially deformed or bind-pose fallback batches.
    bool BuildDeformedResidentDrawPlan(
        std::span<const std::uint32_t> clusterIds,std::uint64_t frameSerial,
        std::span<const math::Mat4> palette,BlackMeshPageSkinDeformerV1& deformer,
        std::vector<std::unique_ptr<BlackMeshDeformedResidentBatch>>& output,
        std::string& error);

    std::uint32_t CpuReadyPages() const noexcept {
        return cpu_.ReadyPageCount();
    }
    std::uint32_t GpuReadyPages() const noexcept {
        return gpu_.ResidentPageCount();
    }
    std::uint64_t CpuReadyBytes() const noexcept {
        return cpu_.ReadyPayloadBytes();
    }
    std::uint64_t GpuResidentBytes() const noexcept {
        return gpu_.ResidentBytes();
    }
    std::uint64_t FailureCount() const noexcept {
        return failureCount_ + cpu_.FailureCount();
    }
    std::uint64_t TemporalWarmHitCount() const noexcept {
        return temporalWarmHitCount_;
    }
    std::uint64_t RefinementPrefetchRequestCount() const noexcept {
        return refinementPrefetchRequestCount_;
    }
    // Owner-thread diagnostic of recorded demand; nullopt for invalid pages.
    [[nodiscard]] std::optional<std::uint64_t> PageDemandSerialV1(std::uint32_t pageId)const noexcept {
        if(!initialized_||pageId>=demandSerial_.size())return std::nullopt;
        return demandSerial_[pageId];
    }
    std::uint32_t TemporalWarmResidentPages() const noexcept;
    const std::string& LastError() const noexcept { return lastError_; }

private:
    void QueueGpuWanted(std::uint32_t pageId);
    void QueuePrefetch(std::uint32_t pageId, std::uint64_t frameSerial);
    bool UploadOne(std::uint32_t pageId, std::uint64_t frameSerial);

    BlackMeshPageLayout layout_;
    Options options_{};
    BlackMeshStreamingRuntime cpu_;
    BlackMeshGpuPageCache gpu_;
    std::vector<bool> gpuWanted_;
    std::vector<bool> pageIdentityRejected_;
    std::vector<std::uint64_t> demandSerial_;
    std::vector<std::uint32_t> activePages_;
    std::vector<std::uint64_t> warmUntilFrame_;
    std::uint64_t temporalWarmHitCount_ = 0;
    std::uint64_t refinementPrefetchRequestCount_ = 0;
    std::uint64_t failureCount_ = 0;
    std::string lastError_;
    bool initialized_ = false;
};

} // namespace black::mesh
