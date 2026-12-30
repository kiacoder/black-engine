#pragma once

#include "black_mesh_gpu_lod.h"

#include <cstdint>
#include <vector>

namespace black::mesh {

// Initial virtual-geometry page layout. Pages own complete clusters; a cluster
// is never split across pages. This keeps logical cluster IDs stable while the
// later streaming layer moves whole draw-ready payloads in and out of memory.
struct BlackMeshPageLayoutOptions {
    std::uint64_t targetPageBytes = 64u * 1024u;
    bool preserveSecondarySkinning = false; // CPU layout/codec opt-in only
};

struct BlackMeshPage {
    std::uint32_t firstClusterRef = 0;
    std::uint32_t clusterRefCount = 0;
    std::uint64_t payloadBytes = 0;
    bool pinned = false;
};

struct BlackMeshPageLayout {
    std::vector<BlackMeshPage> pages;
    std::vector<std::uint32_t> pageClusterIds;
    std::vector<std::uint32_t> clusterToPage;
    // Exact bytes charged to each logical cluster by this layout contract.
    std::vector<std::uint64_t> clusterPayloadBytes;
    std::uint64_t totalPayloadBytes = 0;
    std::uint64_t pinnedPayloadBytes = 0;
    bool extendedSkinning = false;
    bool jointInverseTransposeNormals = false;
    bool dualQuaternionSkinning = false;
};

enum class BlackMeshPageLayoutError : std::uint8_t {
    none,
    invalidHierarchy,
    invalidOptions,
    numericOverflow,
    allocationFailed,
};

struct BlackMeshPageLayoutResult {
    BlackMeshPageLayoutError error = BlackMeshPageLayoutError::none;
    explicit operator bool() const noexcept {
        return error == BlackMeshPageLayoutError::none;
    }
};

// Packs root/coarsest fallback clusters first into pinned pages, followed by
// every remaining cluster in stable logical cluster-ID order. A cluster larger
// than targetPageBytes receives one oversized page rather than being split.
BlackMeshPageLayoutResult BuildBlackMeshPageLayout(
    const GpuLodHierarchy& hierarchy,
    BlackMeshPageLayout& output,
    const BlackMeshPageLayoutOptions& options = {});

// Extracts the hierarchy's root/coarsest fallback frontier and proves it is
// page-pinned and covers every original source triangle exactly once. The
// output is stable-sorted logical cluster IDs and is updated transactionally.
BlackMeshPageLayoutResult BuildBlackMeshPinnedFallbackClusterSet(
    const GpuLodHierarchy& hierarchy,
    const BlackMeshPageLayout& layout,
    std::vector<std::uint32_t>& output,
    bool allowExtendedCpuLayout = false);

// Compact CSR map from a selected logical cluster to pages containing its
// immediate finer hierarchy representation. Base clusters have empty ranges.
// Page IDs are sorted/unique and never include the selected cluster's own page.
struct BlackMeshRefinementPrefetchMap {
    std::vector<std::uint64_t> clusterOffsets;
    std::vector<std::uint32_t> pageIds;
};

BlackMeshPageLayoutResult BuildBlackMeshRefinementPrefetchMap(
    const GpuLodHierarchy& hierarchy,
    const BlackMeshPageLayout& layout,
    BlackMeshRefinementPrefetchMap& output,bool allowExtendedCpuLayout=false);

enum class BlackMeshPageState : std::uint8_t {
    nonResident,
    requested,
    resident,
};

enum class BlackMeshPageResidencyError : std::uint8_t {
    none,
    invalidLayout,
    budgetBelowPinnedBytes,
    invalidPage,
    pageNotRequested,
    pageExceedsBudget,
    allocationFailed,
};

struct BlackMeshPageResidencyResult {
    BlackMeshPageResidencyError error = BlackMeshPageResidencyError::none;
    explicit operator bool() const noexcept {
        return error == BlackMeshPageResidencyError::none;
    }
};

// Deterministic CPU residency policy. Pinned fallback pages are resident from
// Initialize onward and can never be evicted. Non-pinned pages transition
// nonResident -> requested -> resident. Successful commits evict least-recently
// used non-pinned pages until the budget is respected; ties evict lower page
// IDs first. This class intentionally performs no file IO or GPU upload yet.
class BlackMeshPageResidency {
public:
    BlackMeshPageResidencyResult Initialize(
        const BlackMeshPageLayout& layout,
        std::uint64_t budgetBytes);

    BlackMeshPageResidencyResult RequestPage(
        std::uint32_t pageId, std::uint64_t frameSerial);
    BlackMeshPageResidencyResult CommitPage(
        std::uint32_t pageId, std::uint64_t frameSerial);
    BlackMeshPageResidencyResult TouchPage(
        std::uint32_t pageId, std::uint64_t frameSerial);
    // Rolls a failed/cancelled non-pinned request back to nonResident.
    // Resident (including pinned) pages are never changed by this call.
    BlackMeshPageResidencyResult AbandonPage(std::uint32_t pageId);
    BlackMeshPageResidencyResult SetBudget(std::uint64_t budgetBytes);

    bool IsPageResident(std::uint32_t pageId) const noexcept;
    bool IsClusterResident(std::uint32_t clusterId) const noexcept;
    BlackMeshPageState PageState(std::uint32_t pageId) const noexcept;

    std::vector<std::uint32_t> PendingRequests() const;

    std::uint64_t BudgetBytes() const noexcept { return budgetBytes_; }
    std::uint64_t ResidentBytes() const noexcept { return residentBytes_; }
    std::uint64_t PinnedBytes() const noexcept { return pinnedBytes_; }
    std::uint32_t ResidentPageCount() const noexcept;
    std::uint32_t EvictionCount() const noexcept { return evictionCount_; }

private:
    bool ValidPage(std::uint32_t pageId) const noexcept {
        return pageId < pageBytes_.size();
    }
    void TrimResidentSet() noexcept;
    bool Older(std::uint32_t a, std::uint32_t b) const noexcept;
    void SwapLru(std::size_t a, std::size_t b) noexcept;
    void RepairLru(std::size_t position) noexcept;
    void TouchResident(std::uint32_t page, std::uint64_t serial) noexcept;
    void InsertLru(std::uint32_t page) noexcept;
    std::uint64_t EvictOldest() noexcept;
    void InsertPending(std::uint32_t page) noexcept;
    void RemovePending(std::uint32_t page) noexcept;

    // Fixed-size storage is allocated transactionally by Initialize. Active
    // prefixes are a min-heap of unpinned residents and an unordered pending
    // list; per-page positions make touches and removals independent of n.
    std::vector<std::uint32_t> lruHeap_, pendingPages_;
    std::vector<std::size_t> lruPositions_, pendingPositions_;
    std::size_t lruCount_ = 0, pendingCount_ = 0;

    std::vector<std::uint64_t> pageBytes_;
    std::vector<bool> pinned_;
    std::vector<BlackMeshPageState> states_;
    std::vector<std::uint64_t> lastTouch_;
    std::vector<std::uint32_t> clusterToPage_;
    std::uint64_t budgetBytes_ = 0;
    std::uint64_t residentBytes_ = 0;
    std::uint64_t pinnedBytes_ = 0;
    std::uint32_t evictionCount_ = 0;
};

const char* BlackMeshPageLayoutErrorMessage(
    BlackMeshPageLayoutError error) noexcept;
const char* BlackMeshPageResidencyErrorMessage(
    BlackMeshPageResidencyError error) noexcept;

} // namespace black::mesh
