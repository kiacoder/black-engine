#pragma once
#include "black_mesh_asset.h"
#include "black_mesh_page_residency.h"
#include "rhi/rhi_device.h"

#include <cstdint>
#include <array>
#include <span>
#include <string>
#include <vector>

namespace black::mesh {

struct BlackMeshGpuClusterDraw {
    std::uint32_t clusterId = 0;
    std::uint32_t indexCount = 0;
    std::uint32_t firstIndex = 0;
    std::int32_t vertexOffset = 0;
};

// Streams: vertex, R32 index, normal, tangent, UV0, joints, weights,
// triangle material. Empty streams reserve no space. Physical bytes include
// 256-byte alignment padding for portable storage-view offsets.
struct BlackMeshPageStreamRangeV1 {std::uint64_t offset=0,bytes=0;};
struct BlackMeshPackedPageLayoutV1 {
    std::array<BlackMeshPageStreamRangeV1,8> streams{};
    std::uint64_t bytes=0;
};
bool BuildBlackMeshPackedPageLayoutV1(const std::array<std::uint64_t,8>& sizes,
                                    BlackMeshPackedPageLayoutV1& output) noexcept;
// v2 keeps the original eight stream slots and appends secondary joints and
// weights. Legacy packed views cannot interpret v2; callers must opt in.
struct BlackMeshPackedPageLayoutV2 {
    std::array<BlackMeshPageStreamRangeV1,10> streams{};
    std::uint64_t bytes=0;
};
bool BuildBlackMeshPackedPageLayoutV2(const std::array<std::uint64_t,10>& sizes,
                                    BlackMeshPackedPageLayoutV2& output) noexcept;
struct BlackMeshGpuPageView {
    rhi::BufferHandle vertices{};
    rhi::BufferHandle indices{};
    rhi::BufferHandle normals{};
    rhi::BufferHandle tangents{};
    rhi::BufferHandle texcoords0{};
    rhi::BufferHandle jointIndices{};
    rhi::BufferHandle jointWeights{};
    rhi::BufferHandle triangleMaterialIds{};
    const BlackMeshGpuClusterDraw* draws = nullptr;
    std::uint32_t drawCount = 0;
    std::uint64_t gpuBytes = 0;
    bool pinned = false;
    // Opt-in packed mode: nonempty stream handles alias this single resource;
    // consumers must honor the corresponding logical offset/size.
    rhi::BufferHandle packedBuffer{};
    BlackMeshPackedPageLayoutV1 packedLayout{};
    rhi::BufferHandle jointIndices1{};
    rhi::BufferHandle jointWeights1{};
    bool extendedSkinning=false;
    bool jointInverseTransposeNormals=false;
    bool dualQuaternionSkinning=false;
    BlackMeshPackedPageLayoutV2 packedLayoutV2{};
    // Logical byte extents are available even when buffers are separate.
    std::array<std::uint64_t,10> streamBytes{};
    std::array<float,3> bindMin{},bindMax{};
};

enum class BlackMeshGpuPageError : std::uint8_t {
    none,
    notInitialized,
    invalidPage,
    invalidPayload,
    unsupportedBackend,
    budgetExceeded,
    allocationFailed,
    submissionFailed,
};

struct BlackMeshGpuPageResult {
    BlackMeshGpuPageError error = BlackMeshGpuPageError::none;
    explicit operator bool() const noexcept {
        return error == BlackMeshGpuPageError::none;
    }
};

// DeviceLocal page cache for Black-Mesh draw geometry and optional production
// attribute sidecars. Page-local uint16 indices are expanded to the RHI's
// R32_UINT index contract; normals/tangents/UV/skinning/material streams are
// uploaded as read-only storage buffers when present so later material/deform
// stages can consume the same fence-resident virtual page.
class BlackMeshGpuPageCache {
public:
    BlackMeshGpuPageCache() = default;
    ~BlackMeshGpuPageCache();
    BlackMeshGpuPageCache(const BlackMeshGpuPageCache&) = delete;
    BlackMeshGpuPageCache& operator=(const BlackMeshGpuPageCache&) = delete;

    BlackMeshGpuPageResult Initialize(
        rhi::IDevice& device,
        BlackMeshPageLayout layout,
        std::uint64_t budgetBytes,bool packStreams=false,
        bool allowExtendedPageUpload=false);
    void Reset();

    BlackMeshGpuPageResult UploadPage(
        const BlackMeshPagePayload& payload,
        std::uint64_t frameSerial,
        std::span<const std::uint32_t> protectedPages = {});
    // Queue at most maxPages without publishing or evicting any resident
    // entry. Finish commits all prepared pages on one successful submission.
    bool BeginUploadBatch(std::uint32_t maxPages);
    BlackMeshGpuPageResult QueueUploadPage(const BlackMeshPagePayload& payload,
        std::uint64_t frameSerial,std::span<const std::uint32_t> protectedPages={});
    BlackMeshGpuPageResult FinishUploadBatch();
    void CancelUploadBatch();
    std::uint64_t UploadSubmissionCount() const noexcept {return uploadSubmissionCount_;}
    bool TouchPage(std::uint32_t pageId, std::uint64_t frameSerial);
    bool EvictPage(std::uint32_t pageId);
    // Uploads are submitted immediately but become consumable only after the
    // returned backend fence completes. Poll is non-blocking; Wait is for
    // explicit synchronization/tests, not the normal render loop.
    void PollCompleted() noexcept;
    bool WaitPageReady(std::uint32_t pageId);

    bool IsPageResident(std::uint32_t pageId) const noexcept;
    bool IsClusterResident(std::uint32_t clusterId) const noexcept;
    BlackMeshGpuPageView PageView(std::uint32_t pageId) const noexcept;
    const BlackMeshGpuClusterDraw* ClusterDraw(
        std::uint32_t clusterId) const noexcept;

    std::uint64_t BudgetBytes() const noexcept { return budgetBytes_; }
    std::uint64_t ResidentBytes() const noexcept { return residentBytes_; }
    std::uint64_t PinnedBytes() const noexcept { return pinnedBytes_; }
    std::uint32_t ResidentPageCount() const noexcept;
    std::uint32_t EvictionCount() const noexcept { return evictionCount_; }

private:
    struct Entry {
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
        rhi::BufferHandle jointIndices1{};
        rhi::BufferHandle jointWeights1{};
        bool extendedSkinning=false;
        bool jointInverseTransposeNormals=false;
        bool dualQuaternionSkinning=false;
        BlackMeshPackedPageLayoutV2 packedLayoutV2{};
        std::array<std::uint64_t,10> streamBytes{};
        std::array<float,3> bindMin{},bindMax{};
        std::vector<BlackMeshGpuClusterDraw> draws;
        std::uint64_t gpuBytes = 0;
        std::uint64_t lastTouch = 0;
        std::uint64_t uploadSerial = 0;
        bool pinned = false;
        bool ready = false;
    };

    struct PendingPage {std::uint32_t id=0;Entry entry;};
    void DestroyHandles(Entry& entry);
    void DestroyEntry(std::uint32_t pageId);
    std::vector<PendingPage> batchPages_;
    std::vector<std::uint32_t> batchEvictions_;
    std::vector<bool> batchEvictionMask_;
    std::uint64_t batchProjectedBytes_=0,uploadSubmissionCount_=0;
    std::uint32_t batchLimit_=0;
    bool batchActive_=false,packStreams_=false;

    rhi::IDevice* device_ = nullptr;
    BlackMeshPageLayout layout_;
    std::vector<Entry> entries_;
    std::uint64_t budgetBytes_ = 0;
    std::uint64_t residentBytes_ = 0;
    std::uint64_t pinnedBytes_ = 0;
    std::uint32_t evictionCount_ = 0;
};

const char* BlackMeshGpuPageErrorMessage(BlackMeshGpuPageError error) noexcept;

} // namespace black::mesh
