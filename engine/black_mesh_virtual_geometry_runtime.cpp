#include "black_mesh_virtual_geometry_runtime.h"
#include "black_mesh_page_skin.h"

#include <algorithm>
#include <limits>
#include <new>
#include <utility>

namespace black::mesh {

bool BlackMeshVirtualGeometryRuntime::Initialize(
    rhi::IDevice& device,
    std::wstring path,
    BlackMeshPageLayout layout,
    std::vector<BlackMeshPageFileRange> ranges,
    Options options,
    std::string& error) {
    Stop();
    if (layout.pages.empty() || ranges.size() != layout.pages.size() ||
        options.cpuBudgetBytes == 0u || options.gpuBudgetBytes == 0u ||
        options.maxUploadsPerPump == 0u) {
        error = "invalid virtual-geometry runtime configuration";
        return false;
    }

    try {
        if(options.expectedHierarchy){
            const auto& expected=*options.expectedHierarchy;
            if(!ValidateGpuLodHierarchy(expected,options.allowExtendedPageUpload)||
               layout.clusterToPage.size()!=expected.geometry.clusters.size()||
               layout.extendedSkinning!=expected.geometry.RequiresExtendedSkinning()||
               layout.jointInverseTransposeNormals!=expected.geometry.jointInverseTransposeNormals||
               layout.dualQuaternionSkinning!=expected.geometry.dualQuaternionSkinning){
                error="virtual-geometry expected atlas/layout mismatch";return false;
            }
            pageIdentityRejected_.assign(layout.pages.size(),false);
        }
        gpuWanted_.assign(layout.pages.size(), false);
        demandSerial_.assign(layout.pages.size(), 0u);
        warmUntilFrame_.assign(layout.pages.size(), 0u);

        // The two by-value layout handoffs may allocate before entering
        // their callees; keep both inside the initialization transaction.
        auto gpuResult = gpu_.Initialize(device, layout, options.gpuBudgetBytes,
            options.packGpuPageStreams,options.allowExtendedPageUpload);
        if (!gpuResult) {
            error = BlackMeshGpuPageErrorMessage(gpuResult.error);
            Stop();
            return false;
        }

        if (!cpu_.Initialize(
                std::move(path), layout, std::move(ranges),
                options.cpuBudgetBytes, options.readerLimits, error)) {
            Stop();
            return false;
        }

        layout_ = std::move(layout);
        options_ = options;
        failureCount_ = 0u;
        temporalWarmHitCount_ = 0u;
        refinementPrefetchRequestCount_ = 0u;
        lastError_.clear();
        initialized_ = true;

        // Pinned fallback is always the highest-priority GPU working set.
        for (std::uint32_t page = 0; page < layout_.pages.size(); ++page) {
            if (!layout_.pages[page].pinned) continue;
            gpuWanted_[page] = true;
            demandSerial_[page] = 1u;
        }
        error.clear();
        return true;
    } catch (const std::bad_alloc&) {
        Stop();
        try { error = "virtual-geometry runtime allocation failed"; }
        catch (const std::bad_alloc&) { error.clear(); }
        return false;
    }
}

void BlackMeshVirtualGeometryRuntime::Stop() {
    gpu_.Reset();
    cpu_.Stop();
    layout_ = {};
    gpuWanted_.clear();
    pageIdentityRejected_.clear();
    demandSerial_.clear();
    activePages_.clear();
    warmUntilFrame_.clear();
    options_ = {};
    temporalWarmHitCount_ = 0u;
    refinementPrefetchRequestCount_ = 0u;
    failureCount_ = 0u;
    lastError_.clear();
    initialized_ = false;
}

void BlackMeshVirtualGeometryRuntime::QueueGpuWanted(std::uint32_t pageId) {
    if (pageId < gpuWanted_.size() &&
        (pageIdentityRejected_.empty()||!pageIdentityRejected_[pageId]))
        gpuWanted_[pageId] = true;
}

BlackMeshVirtualGeometryRuntime::RequestResult
BlackMeshVirtualGeometryRuntime::RequestPage(
    std::uint32_t pageId,
    std::uint64_t frameSerial,
    bool prefetch) {
    if (!initialized_ || pageId >= layout_.pages.size())
        return RequestResult::invalidPage;

    if(!pageIdentityRejected_.empty()&&pageIdentityRejected_[pageId])
        return RequestResult::failed;

    // Older explicit observations or speculative neighbors must never demote
    // pending demand (or rewind the CPU/GPU touch serial).
    const auto priority=(std::max)(demandSerial_[pageId],frameSerial);
    demandSerial_[pageId]=priority;
    if (gpu_.IsPageResident(pageId)) {
        gpu_.TouchPage(pageId, priority);
        (void)cpu_.RequestPage(pageId, priority);
        return RequestResult::ready;
    }

    QueueGpuWanted(pageId);
    const auto cpuResult = cpu_.RequestPage(pageId, priority);
    if (prefetch)
        QueuePrefetch(pageId, frameSerial);

    switch (cpuResult) {
    case BlackMeshStreamingRuntime::RequestResult::ready:
    case BlackMeshStreamingRuntime::RequestResult::queued:
    case BlackMeshStreamingRuntime::RequestResult::duplicate:
        return RequestResult::queued;
    case BlackMeshStreamingRuntime::RequestResult::saturated:
        return RequestResult::saturated;
    case BlackMeshStreamingRuntime::RequestResult::invalidPage:
        return RequestResult::invalidPage;
    case BlackMeshStreamingRuntime::RequestResult::failed:
        lastError_ = cpu_.LastError();
        ++failureCount_;
        return RequestResult::failed;
    }
    lastError_ = "unknown CPU streaming request result";
    ++failureCount_;
    return RequestResult::failed;
}

BlackMeshVirtualGeometryRuntime::RequestResult
BlackMeshVirtualGeometryRuntime::RequestCluster(
    std::uint32_t clusterId,
    std::uint64_t frameSerial,
    bool prefetch) {
    if (!initialized_ || clusterId >= layout_.clusterToPage.size())
        return RequestResult::invalidPage;
    return RequestPage(
        layout_.clusterToPage[clusterId], frameSerial, prefetch);
}

bool BlackMeshVirtualGeometryRuntime::SetActivePages(
    std::span<const std::uint32_t> pageIds,
    std::uint64_t frameSerial) {
    if (!initialized_) return false;

    std::vector<std::uint32_t> next;
    try {
        next.assign(pageIds.begin(), pageIds.end());
        for (const auto pageId : next)
            if (pageId >= layout_.pages.size())
                return false;
        std::sort(next.begin(), next.end());
        next.erase(std::unique(next.begin(), next.end()), next.end());
    } catch (const std::bad_alloc&) {
        ++failureCount_;
        lastError_ = "active page working-set allocation failed";
        return false;
    }

    if (options_.temporalWarmFrames != 0u) {
        const auto warmFrames =
            static_cast<std::uint64_t>(options_.temporalWarmFrames);
        const auto maxFrame =
            (std::numeric_limits<std::uint64_t>::max)();
        const auto expiry = frameSerial > maxFrame - warmFrames
            ? maxFrame : frameSerial + warmFrames;

        for (const auto oldPage : activePages_) {
            if (!std::binary_search(next.begin(), next.end(), oldPage))
                warmUntilFrame_[oldPage] =
                    (std::max)(warmUntilFrame_[oldPage], expiry);
        }
        for (const auto pageId : next) {
            const bool entering =
                !std::binary_search(
                    activePages_.begin(), activePages_.end(), pageId);
            if (entering &&
                warmUntilFrame_[pageId] >= frameSerial &&
                gpu_.IsPageResident(pageId))
                ++temporalWarmHitCount_;
            warmUntilFrame_[pageId] = 0u;
        }
    } else {
        std::fill(warmUntilFrame_.begin(), warmUntilFrame_.end(), 0u);
    }

    activePages_ = std::move(next);
    for (const auto pageId : activePages_)
        (void)RequestPage(pageId, frameSerial, false);

    // Warm pages remain ordinary eviction candidates. Touch them only while
    // they are already resident; temporal locality must never cause a reload
    // or displace current protected demand.
    for (std::uint32_t page = 0; page < warmUntilFrame_.size(); ++page) {
        if (warmUntilFrame_[page] == 0u) continue;
        if (warmUntilFrame_[page] < frameSerial) {
            warmUntilFrame_[page] = 0u;
            continue;
        }
        if (std::binary_search(
                activePages_.begin(), activePages_.end(), page)) {
            warmUntilFrame_[page] = 0u;
            continue;
        }
        if (!gpu_.IsPageResident(page)) continue;
        (void)gpu_.TouchPage(page, frameSerial);
        if (cpu_.PagePayload(page))
            (void)cpu_.RequestPage(page, frameSerial);
    }
    return true;
}


bool BlackMeshVirtualGeometryRuntime::PrefetchPages(
    std::span<const std::uint32_t> pageIds,
    std::uint64_t frameSerial) {
    if (!initialized_) return false;
    for (const auto pageId : pageIds)
        if (pageId >= layout_.pages.size())
            return false;

    const auto priority = frameSerial > 0u ? frameSerial - 1u : 0u;
    std::vector<BlackMeshStreamingRuntime::StagedRequestV1> staged;
    try {

        for (const auto pageId : pageIds) {
            if (layout_.pages[pageId].pinned ||
                (!pageIdentityRejected_.empty()&&pageIdentityRejected_[pageId])||
                std::binary_search(activePages_.begin(), activePages_.end(), pageId) ||
                gpu_.IsPageResident(pageId)) continue;
            if (staged.empty()) staged.reserve((std::min)(pageIds.size(), layout_.pages.size()));
            staged.push_back({pageId, (std::max)(demandSerial_[pageId], priority)});
        }
    } catch (const std::exception&) {
        ++failureCount_;
        lastError_ = "refinement prefetch staging allocation failed";
        return false;
    }
    if (!cpu_.StageRequestsV1(staged)) {
        ++failureCount_;
        lastError_ = "refinement prefetch staging rejected";
        return false;
    }
    // No further fallible work: CPU and GPU owner intents now publish as
    // one logical batch; the reader has not admitted any I/O yet.
    for (const auto pageId : pageIds) {
        if (layout_.pages[pageId].pinned ||
            (!pageIdentityRejected_.empty()&&pageIdentityRejected_[pageId])||
            std::binary_search(activePages_.begin(), activePages_.end(), pageId))
            continue;
        ++refinementPrefetchRequestCount_;
        if (gpu_.IsPageResident(pageId))
            continue;
        QueueGpuWanted(pageId);
        demandSerial_[pageId] =
            (std::max)(demandSerial_[pageId], priority);

    }
    return true;
}

void BlackMeshVirtualGeometryRuntime::QueuePrefetch(
    std::uint32_t pageId,
    std::uint64_t frameSerial) {
    if (!initialized_ || options_.prefetchRadiusPages == 0u) return;
    const std::uint32_t radius = options_.prefetchRadiusPages;
    const std::uint32_t first = pageId > radius ? pageId - radius : 0u;
    const auto lastPage=static_cast<std::uint32_t>(layout_.pages.size()-1u);
    const auto last=pageId+(std::min)(radius,lastPage-pageId);
    const auto priority=frameSerial>0u?frameSerial-1u:0u;
    for (std::uint64_t cursor=first;cursor<=last;++cursor) {
        const auto page=static_cast<std::uint32_t>(cursor);
        if (page==pageId || layout_.pages[page].pinned ||
            (!pageIdentityRejected_.empty()&&pageIdentityRejected_[page])||
            std::binary_search(activePages_.begin(),activePages_.end(),page) ||
            gpu_.IsPageResident(page)) continue;
        QueueGpuWanted(page);
        // Speculation may raise a priority but cannot lower direct demand.
        demandSerial_[page]=(std::max)(demandSerial_[page],priority);
        (void)cpu_.RequestPage(page,demandSerial_[page]);
    }
}

bool BlackMeshVirtualGeometryRuntime::UploadOne(
    std::uint32_t pageId,
    std::uint64_t frameSerial) {
    if (!gpuWanted_[pageId] || gpu_.IsPageResident(pageId))
        return false;

    const auto* payload = cpu_.PagePayload(pageId);
    if (!payload) {
        // A retry preserves the recorded demand rather than granting an
        // older speculative page a new priority from the pump's serial.
        const auto request = cpu_.RequestPage(pageId, demandSerial_[pageId]);
        if (request == BlackMeshStreamingRuntime::RequestResult::failed) {
            ++failureCount_;
            lastError_ = cpu_.LastError();
            gpuWanted_[pageId] = false;
        }
        return false;
    }

    if(options_.expectedHierarchy&&
       !ValidateBlackMeshPageAgainstHierarchy(*payload,layout_,*options_.expectedHierarchy)){
        // A different immutable atlas cannot become correct by retrying the
        // same file. Preserve other resident pages and require re-registration.
        pageIdentityRejected_[pageId]=true;
        gpuWanted_[pageId]=false;
        ++failureCount_;
        try{lastError_="decoded Black-Mesh page does not match registered atlas";}
        catch(const std::bad_alloc&){lastError_.clear();}
        return false;
    }
    const auto uploaded = gpu_.QueueUploadPage(
        *payload, frameSerial, activePages_);
    if (!uploaded) {
        // A transient budget conflict may clear after an older upload fence
        // completes; keep the request wanted in that case.
        if (uploaded.error != BlackMeshGpuPageError::budgetExceeded) {
            ++failureCount_;
            lastError_ = BlackMeshGpuPageErrorMessage(uploaded.error);
            gpuWanted_[pageId] = false;
        }
        return false;
    }
    return true;
}

void BlackMeshVirtualGeometryRuntime::Pump(std::uint64_t frameSerial) {
    if (!initialized_) return;

    (void)cpu_.Pump(frameSerial);
    gpu_.PollCompleted();

    for (std::uint32_t page = 0; page < gpuWanted_.size(); ++page)
        if (gpu_.IsPageResident(page))
            gpuWanted_[page] = false;

    if(!gpu_.BeginUploadBatch(options_.maxUploadsPerPump)){
        ++failureCount_;lastError_="virtual-geometry upload batch allocation failed";return;
    }
    std::uint32_t uploads = 0u;

    // Pinned pages first: fallback must become GPU-usable before speculative
    // or demand pages can consume the bounded upload budget.
    for (std::uint32_t page = 0;
         page < layout_.pages.size() && uploads < options_.maxUploadsPerPump;
         ++page) {
        if (!layout_.pages[page].pinned || !gpuWanted_[page]) continue;
        if (UploadOne(page, frameSerial))
            ++uploads;
    }

    if (uploads < options_.maxUploadsPerPump) {
        std::vector<std::uint32_t> candidates;
        try {
            for (std::uint32_t page = 0; page < layout_.pages.size(); ++page)
                if (!layout_.pages[page].pinned && gpuWanted_[page])
                    candidates.push_back(page);
            std::sort(candidates.begin(), candidates.end(), [&](auto a, auto b) {
                if (demandSerial_[a] != demandSerial_[b])
                    return demandSerial_[a] > demandSerial_[b];
                return a < b;
            });
        } catch (const std::bad_alloc&) {
            ++failureCount_;
            lastError_ = "virtual-geometry upload scheduling allocation failed";
            gpu_.CancelUploadBatch();
            return;
        }

        for (const auto page : candidates) {
            if (uploads >= options_.maxUploadsPerPump) break;
            if (UploadOne(page, frameSerial))
                ++uploads;
        }
    }

    const auto committed=gpu_.FinishUploadBatch();
    if(!committed){++failureCount_;lastError_=BlackMeshGpuPageErrorMessage(committed.error);}
    gpu_.PollCompleted();
    for (std::uint32_t page = 0; page < gpuWanted_.size(); ++page)
        if (gpu_.IsPageResident(page))
            gpuWanted_[page] = false;
}

bool BlackMeshVirtualGeometryRuntime::FallbackReady() const noexcept {
    if (!initialized_ || !cpu_.FallbackReady()) return false;
    bool sawPinned = false;
    for (std::uint32_t page = 0; page < layout_.pages.size(); ++page) {
        if (!layout_.pages[page].pinned) continue;
        sawPinned = true;
        if (!gpu_.IsPageResident(page)) return false;
    }
    return sawPinned;
}

bool BlackMeshVirtualGeometryRuntime::IsPageReady(
    std::uint32_t pageId) const noexcept {
    return initialized_ && gpu_.IsPageResident(pageId);
}

bool BlackMeshVirtualGeometryRuntime::IsClusterReady(
    std::uint32_t clusterId) const noexcept {
    return initialized_ && gpu_.IsClusterResident(clusterId);
}

BlackMeshGpuPageView BlackMeshVirtualGeometryRuntime::PageView(
    std::uint32_t pageId) const noexcept {
    return initialized_ ? gpu_.PageView(pageId) : BlackMeshGpuPageView{};
}

const BlackMeshGpuClusterDraw*
BlackMeshVirtualGeometryRuntime::ClusterDraw(
    std::uint32_t clusterId) const noexcept {
    return initialized_ ? gpu_.ClusterDraw(clusterId) : nullptr;
}


std::uint32_t BlackMeshVirtualGeometryRuntime::TemporalWarmResidentPages() const noexcept {
    if (!initialized_) return 0u;
    std::uint32_t count = 0u;
    for (std::uint32_t page = 0; page < warmUntilFrame_.size(); ++page)
        if (warmUntilFrame_[page] != 0u &&
            gpu_.IsPageResident(page) &&
            !std::binary_search(activePages_.begin(), activePages_.end(), page))
            ++count;
    return count;
}

BlackMeshDrawPlanResult BlackMeshVirtualGeometryRuntime::BuildResidentDrawPlan(
    std::span<const std::uint32_t> clusterIds,
    std::uint64_t frameSerial,
    std::vector<BlackMeshResidentDrawBatch>& output,bool allowExtendedDrawPlan) {
    output.clear();
    if (!initialized_)
        return BlackMeshDrawPlanResult::missingResidency;
    if(layout_.extendedSkinning && !allowExtendedDrawPlan)
        return BlackMeshDrawPlanResult::unsupportedSkinning;

    struct Requested {
        std::uint32_t pageId = 0;
        std::uint32_t clusterId = 0;
    };
    std::vector<Requested> requested;
    try {
        requested.reserve(clusterIds.size());
        for (const auto clusterId : clusterIds) {
            if (clusterId >= layout_.clusterToPage.size()) {
                output.clear();
                return BlackMeshDrawPlanResult::invalidCluster;
            }
            const auto pageId = layout_.clusterToPage[clusterId];
            if (!gpu_.IsPageResident(pageId) ||
                !gpu_.IsClusterResident(clusterId)) {
                output.clear();
                return BlackMeshDrawPlanResult::missingResidency;
            }
            requested.push_back({pageId, clusterId});
        }

        std::sort(requested.begin(), requested.end(),
                  [](const Requested& a, const Requested& b) {
                      if (a.pageId != b.pageId) return a.pageId < b.pageId;
                      return a.clusterId < b.clusterId;
                  });
        requested.erase(
            std::unique(requested.begin(), requested.end(),
                        [](const Requested& a, const Requested& b) {
                            return a.clusterId == b.clusterId;
                        }),
            requested.end());

        for (const auto& item : requested) {
            if (output.empty() || output.back().pageId != item.pageId) {
                const auto view = gpu_.PageView(item.pageId);
                if (!view.vertices || !view.indices ||
                    view.extendedSkinning!=layout_.extendedSkinning ||
                    (layout_.extendedSkinning &&
                     (!view.jointIndices || !view.jointWeights || !view.jointIndices1 || !view.jointWeights1 ||
                      !view.streamBytes[8] || !view.streamBytes[9] ||
                      view.jointInverseTransposeNormals!=layout_.jointInverseTransposeNormals ||
                      view.dualQuaternionSkinning!=layout_.dualQuaternionSkinning ||
                      (view.packedBuffer && !view.packedLayoutV2.bytes)))) {
                    output.clear();
                    return BlackMeshDrawPlanResult::missingResidency;
                }
                BlackMeshResidentDrawBatch batch;
                batch.pageId = item.pageId;
                batch.vertices = view.vertices;
                batch.indices = view.indices;
                batch.normals = view.normals;
                batch.tangents = view.tangents;
                batch.texcoords0 = view.texcoords0;
                batch.jointIndices = view.jointIndices;
                batch.jointWeights = view.jointWeights;
                batch.triangleMaterialIds = view.triangleMaterialIds;
                batch.packedBuffer=view.packedBuffer;batch.packedLayout=view.packedLayout;
                batch.jointIndices1=view.jointIndices1;batch.jointWeights1=view.jointWeights1;
                batch.extendedSkinning=view.extendedSkinning;
                batch.jointInverseTransposeNormals=view.jointInverseTransposeNormals;
                batch.dualQuaternionSkinning=view.dualQuaternionSkinning;
                batch.packedLayoutV2=view.packedLayoutV2;
                batch.streamBytes=view.streamBytes;batch.bindMin=view.bindMin;batch.bindMax=view.bindMax;
                output.push_back(std::move(batch));
            }

            const auto* draw = gpu_.ClusterDraw(item.clusterId);
            if (!draw) {
                output.clear();
                return BlackMeshDrawPlanResult::missingResidency;
            }
            output.back().clusterIds.push_back(item.clusterId);
            output.back().arguments.push_back({
                draw->indexCount,
                1u,
                draw->firstIndex,
                draw->vertexOffset,
                0u
            });
        }
    } catch (const std::bad_alloc&) {
        output.clear();
        return BlackMeshDrawPlanResult::allocationFailed;
    }

    for (const auto& batch : output)
        (void)gpu_.TouchPage(batch.pageId, frameSerial);
    return BlackMeshDrawPlanResult::ready;
}

bool BlackMeshVirtualGeometryRuntime::BuildDeformedResidentDrawPlan(
    std::span<const std::uint32_t> clusterIds,std::uint64_t frameSerial,
    std::span<const math::Mat4> palette,BlackMeshPageSkinDeformerV1& deformer,
    std::vector<std::unique_ptr<BlackMeshDeformedResidentBatch>>& output,std::string& error) {
    if(!initialized_||!layout_.extendedSkinning||clusterIds.empty()) {
        error="Animated resident plan requires extended source pages";return false;
    }
    try {
        std::vector<BlackMeshResidentDrawBatch> source;
        if(BuildResidentDrawPlan(clusterIds,frameSerial,source,true)!=BlackMeshDrawPlanResult::ready) {
            error="Animated resident plan missing ready source pages";return false;
        }
        // Keep all selected source handles alive after the synchronous
        // deformation and until the caller replaces the active working set.
        std::vector<std::uint32_t> pages;
        pages.reserve(source.size());
        for(const auto& batch:source)pages.push_back(batch.pageId);
        std::vector<std::unique_ptr<BlackMeshDeformedResidentBatch>> candidate;
        if(!deformer.DeformMany(source,palette,candidate,error))return false;
        if(!SetActivePages(pages,frameSerial)){error="Animated page protection failed";return false;}
        output=std::move(candidate);error.clear();return true;
    } catch(const std::bad_alloc&) {
        error="Animated resident plan allocation failed";return false;
    }
}
} // namespace black::mesh
