#include "black_mesh_page_residency.h"

#include <algorithm>
#include <limits>
#include <new>
#include <stdexcept>
#include <utility>

namespace black::mesh {
namespace {

bool CheckedAdd(std::uint64_t a, std::uint64_t b,
                std::uint64_t& output) noexcept {
    if (b > std::numeric_limits<std::uint64_t>::max() - a) return false;
    output = a + b;
    return true;
}

bool ClusterPayloadBytes(const GpuLodHierarchy& hierarchy,
                         const MeshCluster& cluster,
                         std::uint64_t& output) noexcept {
    const auto& geometry = hierarchy.geometry;
    std::uint64_t bytes = sizeof(MeshCluster);
    auto addProduct = [&](std::uint64_t count,
                          std::uint64_t stride) {
        if (count != 0u &&
            stride > std::numeric_limits<std::uint64_t>::max() / count)
            return false;
        std::uint64_t next = 0;
        if (!CheckedAdd(bytes, count * stride, next)) return false;
        bytes = next;
        return true;
    };

    if (!addProduct(cluster.vertexCount, sizeof(MeshVertex)) ||
        !addProduct(cluster.indexCount, sizeof(std::uint16_t)) ||
        !addProduct(cluster.triangleCount, sizeof(std::uint32_t)))
        return false; // sourceTriangleIds

    if (!geometry.normals.empty() &&
        !addProduct(cluster.vertexCount, sizeof(MeshNormal))) return false;
    if (!geometry.tangents.empty() &&
        !addProduct(cluster.vertexCount, sizeof(MeshTangent))) return false;
    if (!geometry.texcoords0.empty() &&
        !addProduct(cluster.vertexCount, sizeof(MeshTexcoord))) return false;
    if (!geometry.jointIndices.empty() &&
        !addProduct(cluster.vertexCount, sizeof(MeshJointIndices))) return false;
    if (!geometry.jointWeights.empty() &&
        !addProduct(cluster.vertexCount, sizeof(MeshJointWeights))) return false;
    if (!geometry.jointIndices1.empty() &&
        !addProduct(cluster.vertexCount, sizeof(MeshJointIndices))) return false;
    if (!geometry.jointWeights1.empty() &&
        !addProduct(cluster.vertexCount, sizeof(MeshJointWeights))) return false;
    if (!geometry.triangleMaterialIds.empty() &&
        !addProduct(cluster.triangleCount, sizeof(std::uint32_t))) return false;

    output = bytes;
    return true;
}

bool ValidLayout(const BlackMeshPageLayout& layout) {
    if ((!layout.extendedSkinning && (layout.jointInverseTransposeNormals || layout.dualQuaternionSkinning)) ||
        (layout.jointInverseTransposeNormals && layout.dualQuaternionSkinning) ||
        layout.pages.empty() ||
        layout.clusterToPage.empty() ||
        layout.clusterPayloadBytes.size() != layout.clusterToPage.size())
        return false;

    std::vector<std::uint8_t> seen(layout.clusterToPage.size(), 0u);
    std::uint64_t total = 0;
    std::uint64_t pinned = 0;
    for (std::uint32_t pageId = 0; pageId < layout.pages.size(); ++pageId) {
        const auto& page = layout.pages[pageId];
        const std::uint64_t end =
            static_cast<std::uint64_t>(page.firstClusterRef) +
            page.clusterRefCount;
        if (page.clusterRefCount == 0u ||
            end > layout.pageClusterIds.size())
            return false;
        std::uint64_t pageBytes = 0;
        for (std::uint32_t i = 0; i < page.clusterRefCount; ++i) {
            const auto cluster =
                layout.pageClusterIds[page.firstClusterRef + i];
            if (cluster >= layout.clusterToPage.size() ||
                seen[cluster] != 0u ||
                layout.clusterToPage[cluster] != pageId)
                return false;
            seen[cluster] = 1u;
            if (!CheckedAdd(pageBytes, layout.clusterPayloadBytes[cluster],
                            pageBytes))
                return false;
        }
        if (pageBytes != page.payloadBytes ||
            !CheckedAdd(total, page.payloadBytes, total))
            return false;
        if (page.pinned &&
            !CheckedAdd(pinned, page.payloadBytes, pinned))
            return false;
    }
    if (std::find(seen.begin(), seen.end(), 0u) != seen.end())
        return false;
    return total == layout.totalPayloadBytes &&
           pinned == layout.pinnedPayloadBytes;
}

} // namespace

BlackMeshPageLayoutResult BuildBlackMeshPinnedFallbackClusterSet(
    const GpuLodHierarchy& hierarchy,
    const BlackMeshPageLayout& layout,
    std::vector<std::uint32_t>& output,bool allowExtendedCpuLayout) {
    BlackMeshPageLayoutResult result;
    if (!ValidateGpuLodHierarchy(hierarchy,allowExtendedCpuLayout) ||
        !ValidLayout(layout) ||
        layout.extendedSkinning!=hierarchy.geometry.RequiresExtendedSkinning() ||
        layout.jointInverseTransposeNormals!=hierarchy.geometry.jointInverseTransposeNormals ||
        layout.dualQuaternionSkinning!=hierarchy.geometry.dualQuaternionSkinning ||
        layout.clusterToPage.size() != hierarchy.geometry.clusters.size()) {
        result.error = BlackMeshPageLayoutError::invalidHierarchy;
        return result;
    }

    try {
        std::vector<std::uint32_t> candidate;
        std::vector<std::uint8_t> clusterSeen(
            hierarchy.geometry.clusters.size(), 0u);
        std::vector<std::uint8_t> triangleSeen(
            hierarchy.sourceTriangleCount, 0u);

        for (const auto root : hierarchy.rootNodes) {
            if (root >= hierarchy.nodes.size()) {
                result.error = BlackMeshPageLayoutError::invalidHierarchy;
                return result;
            }
            const auto& coarse = hierarchy.nodes[root].coarseClusterIds;
            if (coarse.empty()) {
                result.error = BlackMeshPageLayoutError::invalidHierarchy;
                return result;
            }
            for (const auto cluster : coarse) {
                if (cluster >= hierarchy.geometry.clusters.size() ||
                    clusterSeen[cluster] != 0u) {
                    result.error = BlackMeshPageLayoutError::invalidHierarchy;
                    return result;
                }
                const auto pageId = layout.clusterToPage[cluster];
                if (pageId >= layout.pages.size() ||
                    !layout.pages[pageId].pinned) {
                    result.error = BlackMeshPageLayoutError::invalidHierarchy;
                    return result;
                }
                clusterSeen[cluster] = 1u;
                candidate.push_back(cluster);

                const auto first =
                    hierarchy.clusterSourceTriangleOffsets[cluster];
                const auto last =
                    hierarchy.clusterSourceTriangleOffsets[cluster + 1u];
                if (first >= last ||
                    last > hierarchy.clusterSourceTriangleIds.size()) {
                    result.error = BlackMeshPageLayoutError::invalidHierarchy;
                    return result;
                }
                for (std::uint64_t i = first; i < last; ++i) {
                    const auto triangle =
                        hierarchy.clusterSourceTriangleIds[
                            static_cast<std::size_t>(i)];
                    if (triangle >= hierarchy.sourceTriangleCount ||
                        triangleSeen[triangle] != 0u) {
                        result.error = BlackMeshPageLayoutError::invalidHierarchy;
                        return result;
                    }
                    triangleSeen[triangle] = 1u;
                }
            }
        }

        if (candidate.empty() ||
            std::find(triangleSeen.begin(), triangleSeen.end(), 0u) !=
                triangleSeen.end()) {
            result.error = BlackMeshPageLayoutError::invalidHierarchy;
            return result;
        }

        std::sort(candidate.begin(), candidate.end());
        output = std::move(candidate);
    } catch (const std::bad_alloc&) {
        result.error = BlackMeshPageLayoutError::allocationFailed;
    }
    return result;
}


BlackMeshPageLayoutResult BuildBlackMeshRefinementPrefetchMap(
    const GpuLodHierarchy& hierarchy,
    const BlackMeshPageLayout& layout,
    BlackMeshRefinementPrefetchMap& output,bool allowExtendedCpuLayout) {
    BlackMeshPageLayoutResult result;
    if (!ValidateGpuLodHierarchy(hierarchy,allowExtendedCpuLayout) ||
        !ValidLayout(layout) ||
        layout.extendedSkinning!=hierarchy.geometry.RequiresExtendedSkinning() ||
        layout.jointInverseTransposeNormals!=hierarchy.geometry.jointInverseTransposeNormals ||
        layout.dualQuaternionSkinning!=hierarchy.geometry.dualQuaternionSkinning ||
        layout.clusterToPage.size() != hierarchy.geometry.clusters.size()) {
        result.error = BlackMeshPageLayoutError::invalidHierarchy;
        return result;
    }

    try {
        const auto clusterCount = hierarchy.geometry.clusters.size();
        // Every coarse cluster belongs to exactly one node (validated above).
        // Store each sorted child-page list once, then reference its range
        // from all of that node's coarse clusters. Base clusters keep empty ranges.
        struct PageRange { std::size_t first = 0, last = 0; };
        std::vector<PageRange> perCluster(clusterCount);
        std::vector<std::uint32_t> nodePages, childPages;

        for (const auto& node : hierarchy.nodes) {
            if (node.coarseClusterIds.empty() || node.children.empty()) {
                result.error = BlackMeshPageLayoutError::invalidHierarchy;
                return result;
            }

            childPages.clear();
            for (const auto& child : node.children) {
                if (child.kind == HierarchyChildKind::cluster) {
                    if (child.index >= clusterCount) {
                        result.error = BlackMeshPageLayoutError::invalidHierarchy;
                        return result;
                    }
                    childPages.push_back(layout.clusterToPage[child.index]);
                } else {
                    if (child.index >= hierarchy.nodes.size() ||
                        hierarchy.nodes[child.index].coarseClusterIds.empty()) {
                        result.error = BlackMeshPageLayoutError::invalidHierarchy;
                        return result;
                    }
                    for (const auto childCluster :
                         hierarchy.nodes[child.index].coarseClusterIds) {
                        if (childCluster >= clusterCount) {
                            result.error = BlackMeshPageLayoutError::invalidHierarchy;
                            return result;
                        }
                        childPages.push_back(
                            layout.clusterToPage[childCluster]);
                    }
                }
            }

            std::sort(childPages.begin(), childPages.end());
            childPages.erase(
                std::unique(childPages.begin(), childPages.end()),
                childPages.end());

            // Child pages are sorted, so one bounds check covers the whole list.
            if (!childPages.empty() && childPages.back() >= layout.pages.size()) {
                result.error = BlackMeshPageLayoutError::invalidHierarchy;
                return result;
            }
            const auto first = nodePages.size();
            nodePages.insert(nodePages.end(), childPages.begin(), childPages.end());
            const PageRange range{first, nodePages.size()};
            for (const auto coarseCluster : node.coarseClusterIds) {
                if (coarseCluster >= clusterCount) {
                    result.error = BlackMeshPageLayoutError::invalidHierarchy;
                    return result;
                }
                perCluster[coarseCluster] = range;
            }
        }

        BlackMeshRefinementPrefetchMap candidate;
        candidate.clusterOffsets.resize(clusterCount + 1u, 0u);
        for (std::size_t cluster = 0; cluster < clusterCount; ++cluster) {
            candidate.clusterOffsets[cluster] =
                static_cast<std::uint64_t>(candidate.pageIds.size());
            const auto range = perCluster[cluster];
            if (range.first == range.last) continue;
            const auto first = nodePages.begin() + static_cast<std::ptrdiff_t>(range.first);
            const auto last = nodePages.begin() + static_cast<std::ptrdiff_t>(range.last);
            const auto ownPage = layout.clusterToPage[cluster];
            const auto own = std::lower_bound(first, last, ownPage);
            if (own == last || *own != ownPage) {
                candidate.pageIds.insert(candidate.pageIds.end(), first, last);
            } else {
                candidate.pageIds.insert(candidate.pageIds.end(), first, own);
                candidate.pageIds.insert(candidate.pageIds.end(), own + 1, last);
            }
        }
        candidate.clusterOffsets[clusterCount] =
            static_cast<std::uint64_t>(candidate.pageIds.size());
        output = std::move(candidate);
    } catch (const std::bad_alloc&) {
        result.error = BlackMeshPageLayoutError::allocationFailed;
    }
    return result;
}

BlackMeshPageLayoutResult BuildBlackMeshPageLayout(
    const GpuLodHierarchy& hierarchy,
    BlackMeshPageLayout& output,
    const BlackMeshPageLayoutOptions& options) {
    BlackMeshPageLayoutResult result;
    if (options.targetPageBytes == 0u) {
        result.error = BlackMeshPageLayoutError::invalidOptions;
        return result;
    }
    if (!ValidateGpuLodHierarchy(hierarchy,options.preserveSecondarySkinning) ||
        (hierarchy.geometry.RequiresExtendedSkinning() && hierarchy.geometry.jointIndices1.empty())) {
        result.error = BlackMeshPageLayoutError::invalidHierarchy;
        return result;
    }

    try {
        BlackMeshPageLayout candidate;
        candidate.extendedSkinning=hierarchy.geometry.RequiresExtendedSkinning();
        candidate.jointInverseTransposeNormals=hierarchy.geometry.jointInverseTransposeNormals;
        candidate.dualQuaternionSkinning=hierarchy.geometry.dualQuaternionSkinning;
        const auto clusterCount =
            static_cast<std::uint32_t>(hierarchy.geometry.clusters.size());
        candidate.clusterToPage.assign(clusterCount, UINT32_MAX);
        candidate.clusterPayloadBytes.resize(clusterCount);

        std::vector<bool> pinnedCluster(clusterCount, false);
        for (const auto root : hierarchy.rootNodes) {
            if (root >= hierarchy.nodes.size() ||
                hierarchy.nodes[root].coarseClusterIds.empty()) {
                result.error = BlackMeshPageLayoutError::invalidHierarchy;
                return result;
            }
            for (const auto cluster : hierarchy.nodes[root].coarseClusterIds) {
                if (cluster >= clusterCount) {
                    result.error = BlackMeshPageLayoutError::invalidHierarchy;
                    return result;
                }
                pinnedCluster[cluster] = true;
            }
        }

        for (std::uint32_t cluster = 0; cluster < clusterCount; ++cluster) {
            if (!ClusterPayloadBytes(
                    hierarchy, hierarchy.geometry.clusters[cluster],
                    candidate.clusterPayloadBytes[cluster])) {
                result.error = BlackMeshPageLayoutError::numericOverflow;
                return result;
            }
            if (!CheckedAdd(candidate.totalPayloadBytes,
                            candidate.clusterPayloadBytes[cluster],
                            candidate.totalPayloadBytes)) {
                result.error = BlackMeshPageLayoutError::numericOverflow;
                return result;
            }
        }

        const auto packSet = [&](bool pinned) {
            BlackMeshPage page{};
            page.pinned = pinned;
            bool hasPage = false;

            auto flush = [&]() {
                if (!hasPage) return;
                page.firstClusterRef = static_cast<std::uint32_t>(
                    candidate.pageClusterIds.size() - page.clusterRefCount);
                const auto pageId =
                    static_cast<std::uint32_t>(candidate.pages.size());
                for (std::uint32_t i = 0; i < page.clusterRefCount; ++i) {
                    const auto cluster =
                        candidate.pageClusterIds[page.firstClusterRef + i];
                    candidate.clusterToPage[cluster] = pageId;
                }
                if (page.pinned) {
                    if (!CheckedAdd(candidate.pinnedPayloadBytes,
                                    page.payloadBytes,
                                    candidate.pinnedPayloadBytes)) {
                        throw std::overflow_error("pinned payload overflow");
                    }
                }
                candidate.pages.push_back(page);
                page = {};
                page.pinned = pinned;
                hasPage = false;
            };

            for (std::uint32_t cluster = 0; cluster < clusterCount; ++cluster) {
                if (pinnedCluster[cluster] != pinned) continue;
                const auto bytes = candidate.clusterPayloadBytes[cluster];
                if (hasPage &&
                    (page.payloadBytes > options.targetPageBytes ||
                     bytes > options.targetPageBytes - page.payloadBytes))
                    flush();

                candidate.pageClusterIds.push_back(cluster);
                ++page.clusterRefCount;
                if (!CheckedAdd(page.payloadBytes, bytes, page.payloadBytes))
                    throw std::overflow_error("page payload overflow");
                hasPage = true;

                // Oversized clusters get a dedicated page immediately.
                if (page.payloadBytes > options.targetPageBytes)
                    flush();
            }
            flush();
        };

        packSet(true);
        packSet(false);

        if (!ValidLayout(candidate)) {
            result.error = BlackMeshPageLayoutError::invalidHierarchy;
            return result;
        }
        std::vector<std::uint32_t> fallback;
        const auto fallbackResult =
            BuildBlackMeshPinnedFallbackClusterSet(
                hierarchy, candidate, fallback,options.preserveSecondarySkinning);
        if (!fallbackResult) {
            result.error = fallbackResult.error;
            return result;
        }
        output = std::move(candidate);
    } catch (const std::bad_alloc&) {
        result.error = BlackMeshPageLayoutError::allocationFailed;
        return result;
    } catch (const std::overflow_error&) {
        result.error = BlackMeshPageLayoutError::numericOverflow;
        return result;
    }
    return result;
}

BlackMeshPageResidencyResult BlackMeshPageResidency::Initialize(
    const BlackMeshPageLayout& layout,
    std::uint64_t budgetBytes) {
    BlackMeshPageResidencyResult result;
    try {
        if (!ValidLayout(layout)) {
            result.error = BlackMeshPageResidencyError::invalidLayout;
            return result;
        }
    } catch (const std::bad_alloc&) {
        result.error = BlackMeshPageResidencyError::allocationFailed;
        return result;
    }
    if (budgetBytes < layout.pinnedPayloadBytes) {
        result.error =
            BlackMeshPageResidencyError::budgetBelowPinnedBytes;
        return result;
    }

    try {
        std::vector<std::uint64_t> pageBytes;
        std::vector<bool> pinned;
        std::vector<BlackMeshPageState> states;
        std::vector<std::uint64_t> lastTouch(layout.pages.size(), 0u);
        pageBytes.reserve(layout.pages.size());
        pinned.reserve(layout.pages.size());
        states.reserve(layout.pages.size());
        for (const auto& page : layout.pages) {
            pageBytes.push_back(page.payloadBytes);
            pinned.push_back(page.pinned);
            states.push_back(page.pinned
                ? BlackMeshPageState::resident
                : BlackMeshPageState::nonResident);
        }

        pageBytes_ = std::move(pageBytes);
        pinned_ = std::move(pinned);
        states_ = std::move(states);
        lastTouch_ = std::move(lastTouch);
        clusterToPage_ = layout.clusterToPage;
        budgetBytes_ = budgetBytes;
        pinnedBytes_ = layout.pinnedPayloadBytes;
        residentBytes_ = layout.pinnedPayloadBytes;
        evictionCount_ = 0;
    } catch (const std::bad_alloc&) {
        result.error = BlackMeshPageResidencyError::allocationFailed;
        return result;
    }
    return result;
}

BlackMeshPageResidencyResult BlackMeshPageResidency::RequestPage(
    std::uint32_t pageId, std::uint64_t frameSerial) {
    BlackMeshPageResidencyResult result;
    if (!ValidPage(pageId)) {
        result.error = BlackMeshPageResidencyError::invalidPage;
        return result;
    }
    if (states_[pageId] == BlackMeshPageState::resident) {
        lastTouch_[pageId] = frameSerial;
        return result;
    }
    if (states_[pageId] == BlackMeshPageState::nonResident)
        states_[pageId] = BlackMeshPageState::requested;
    lastTouch_[pageId] = frameSerial;
    return result;
}

BlackMeshPageResidencyResult BlackMeshPageResidency::CommitPage(
    std::uint32_t pageId, std::uint64_t frameSerial) {
    BlackMeshPageResidencyResult result;
    if (!ValidPage(pageId)) {
        result.error = BlackMeshPageResidencyError::invalidPage;
        return result;
    }
    if (states_[pageId] == BlackMeshPageState::resident) {
        lastTouch_[pageId] = frameSerial;
        return result;
    }
    if (states_[pageId] != BlackMeshPageState::requested) {
        result.error = BlackMeshPageResidencyError::pageNotRequested;
        return result;
    }
    if (pageBytes_[pageId] > budgetBytes_ - pinnedBytes_) {
        result.error = BlackMeshPageResidencyError::pageExceedsBudget;
        return result;
    }

    std::uint64_t candidateResident = residentBytes_;
    if (!CheckedAdd(candidateResident, pageBytes_[pageId], candidateResident)) {
        result.error = BlackMeshPageResidencyError::pageExceedsBudget;
        return result;
    }

    std::vector<std::uint32_t> evictionCandidates;
    try {
        if (candidateResident > budgetBytes_) {
            evictionCandidates.reserve(pageBytes_.size());
            for (std::uint32_t page = 0; page < pageBytes_.size(); ++page) {
                if (page == pageId || pinned_[page] ||
                    states_[page] != BlackMeshPageState::resident)
                    continue;
                evictionCandidates.push_back(page);
            }
            std::sort(
                evictionCandidates.begin(), evictionCandidates.end(),
                [&](std::uint32_t a, std::uint32_t b) {
                    if (lastTouch_[a] != lastTouch_[b])
                        return lastTouch_[a] < lastTouch_[b];
                    return a < b;
                });
        }
    } catch (const std::bad_alloc&) {
        result.error = BlackMeshPageResidencyError::allocationFailed;
        return result;
    }

    std::size_t evictCount = 0;
    while (candidateResident > budgetBytes_ &&
           evictCount < evictionCandidates.size()) {
        candidateResident -= pageBytes_[evictionCandidates[evictCount]];
        ++evictCount;
    }
    if (candidateResident > budgetBytes_) {
        result.error = BlackMeshPageResidencyError::pageExceedsBudget;
        return result;
    }

    for (std::size_t i = 0; i < evictCount; ++i) {
        const auto evicted = evictionCandidates[i];
        states_[evicted] = BlackMeshPageState::nonResident;
        residentBytes_ -= pageBytes_[evicted];
        ++evictionCount_;
    }
    states_[pageId] = BlackMeshPageState::resident;
    lastTouch_[pageId] = frameSerial;
    residentBytes_ += pageBytes_[pageId];
    return result;
}

BlackMeshPageResidencyResult BlackMeshPageResidency::TouchPage(
    std::uint32_t pageId, std::uint64_t frameSerial) {
    BlackMeshPageResidencyResult result;
    if (!ValidPage(pageId)) {
        result.error = BlackMeshPageResidencyError::invalidPage;
        return result;
    }
    if (states_[pageId] != BlackMeshPageState::resident) {
        result.error = BlackMeshPageResidencyError::pageNotRequested;
        return result;
    }
    lastTouch_[pageId] = frameSerial;
    return result;
}

BlackMeshPageResidencyResult BlackMeshPageResidency::AbandonPage(
    std::uint32_t pageId) {
    BlackMeshPageResidencyResult result;
    if (!ValidPage(pageId)) {
        result.error = BlackMeshPageResidencyError::invalidPage;
        return result;
    }
    if (states_[pageId] != BlackMeshPageState::requested) {
        result.error = BlackMeshPageResidencyError::pageNotRequested;
        return result;
    }
    states_[pageId] = BlackMeshPageState::nonResident;
    lastTouch_[pageId] = 0u;
    return result;
}

BlackMeshPageResidencyResult BlackMeshPageResidency::SetBudget(
    std::uint64_t budgetBytes) {
    BlackMeshPageResidencyResult result;
    if (pageBytes_.empty()) {
        result.error = BlackMeshPageResidencyError::invalidLayout;
        return result;
    }
    if (budgetBytes < pinnedBytes_) {
        result.error =
            BlackMeshPageResidencyError::budgetBelowPinnedBytes;
        return result;
    }
    budgetBytes_ = budgetBytes;
    TrimResidentSet();
    return result;
}

void BlackMeshPageResidency::TrimResidentSet() {
    while (residentBytes_ > budgetBytes_) {
        std::uint32_t oldest = UINT32_MAX;

        for (std::uint32_t page = 0; page < pageBytes_.size(); ++page) {
            if (pinned_[page] ||
                states_[page] != BlackMeshPageState::resident)
                continue;

            if (oldest == UINT32_MAX ||
                lastTouch_[page] < lastTouch_[oldest] ||
                (lastTouch_[page] == lastTouch_[oldest] &&
                 page < oldest)) {
                oldest = page;
            }
        }

        if (oldest == UINT32_MAX)
            break;

        states_[oldest] = BlackMeshPageState::nonResident;
        residentBytes_ -= pageBytes_[oldest];
        ++evictionCount_;
    }
}

bool BlackMeshPageResidency::IsPageResident(
    std::uint32_t pageId) const noexcept {
    return ValidPage(pageId) &&
           states_[pageId] == BlackMeshPageState::resident;
}

bool BlackMeshPageResidency::IsClusterResident(
    std::uint32_t clusterId) const noexcept {
    return clusterId < clusterToPage_.size() &&
           IsPageResident(clusterToPage_[clusterId]);
}

BlackMeshPageState BlackMeshPageResidency::PageState(
    std::uint32_t pageId) const noexcept {
    return ValidPage(pageId)
        ? states_[pageId]
        : BlackMeshPageState::nonResident;
}

std::vector<std::uint32_t> BlackMeshPageResidency::PendingRequests() const {
    std::vector<std::uint32_t> result;
    for (std::uint32_t page = 0; page < states_.size(); ++page)
        if (states_[page] == BlackMeshPageState::requested)
            result.push_back(page);
    return result;
}

std::uint32_t BlackMeshPageResidency::ResidentPageCount() const noexcept {
    return static_cast<std::uint32_t>(
        std::count(states_.begin(), states_.end(),
                   BlackMeshPageState::resident));
}

const char* BlackMeshPageLayoutErrorMessage(
    BlackMeshPageLayoutError error) noexcept {
    switch (error) {
    case BlackMeshPageLayoutError::none: return "no error";
    case BlackMeshPageLayoutError::invalidHierarchy: return "invalid GPU LOD hierarchy";
    case BlackMeshPageLayoutError::invalidOptions: return "invalid page layout options";
    case BlackMeshPageLayoutError::numericOverflow: return "page layout numeric overflow";
    case BlackMeshPageLayoutError::allocationFailed: return "page layout allocation failed";
    }
    return "unknown page layout error";
}

const char* BlackMeshPageResidencyErrorMessage(
    BlackMeshPageResidencyError error) noexcept {
    switch (error) {
    case BlackMeshPageResidencyError::none: return "no error";
    case BlackMeshPageResidencyError::invalidLayout: return "invalid page layout";
    case BlackMeshPageResidencyError::budgetBelowPinnedBytes:
        return "budget is smaller than pinned fallback residency";
    case BlackMeshPageResidencyError::invalidPage: return "invalid page id";
    case BlackMeshPageResidencyError::pageNotRequested:
        return "page is not in the requested state";
    case BlackMeshPageResidencyError::pageExceedsBudget:
        return "page cannot fit within the residency budget";
    case BlackMeshPageResidencyError::allocationFailed:
        return "page residency allocation failed";
    }
    return "unknown page residency error";
}

} // namespace black::mesh
