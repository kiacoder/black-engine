#include "black_mesh_streaming_runtime.h"

#include <algorithm>
#include <new>
#include <utility>

namespace black::mesh {

bool BlackMeshStreamingRuntime::Initialize(
    std::wstring path,
    BlackMeshPageLayout layout,
    std::vector<BlackMeshPageFileRange> ranges,
    std::uint64_t residencyBudgetBytes,
    BlackMeshPageReader::Limits readerLimits,
    std::string& error) {
    Stop();
    if (layout.pages.empty() || ranges.size() != layout.pages.size()) {
        error = "streaming runtime layout/range mismatch";
        return false;
    }

    try {
        BlackMeshPageResidency nextResidency;
        const auto residentInit =
            nextResidency.Initialize(layout, residencyBudgetBytes);
        if (!residentInit) {
            error = BlackMeshPageResidencyErrorMessage(residentInit.error);
            return false;
        }

        payloads_.assign(layout.pages.size(), std::nullopt);
        wanted_.assign(layout.pages.size(), false);
        // Prepare both owned views within the allocation-failure boundary.
        // Passing layout to Start by value also copies its vector storage.
        layout_ = std::move(layout);
        ranges_ = ranges;
        residency_ = std::move(nextResidency);
        readyPayloadBytes_ = 0;
        failureCount_ = 0;
        lastError_.clear();

        if (!reader_.Start(std::move(path), layout_, std::move(ranges),
                           readerLimits, error)) {
            Stop();
            return false;
        }

        initialized_ = true;
        for (std::uint32_t page = 0; page < layout_.pages.size(); ++page)
            if (layout_.pages[page].pinned)
                wanted_[page] = true;
        ScheduleWanted();
        error.clear();
        return true;
    } catch (const std::bad_alloc&) {
        // Includes copies at the reader call boundary and any late setup
        // allocation. Never leave a partly initialized runtime or worker.
        Stop();
        try { error = "streaming runtime allocation failed"; }
        catch (const std::bad_alloc&) { error.clear(); }
        return false;
    }
}

void BlackMeshStreamingRuntime::Stop() {
    reader_.Stop();
    layout_ = {};
    ranges_.clear();
    payloads_.clear();
    wanted_.clear();
    byteDeferredPage_.reset();
    residency_ = {};
    readyPayloadBytes_ = 0;
    initialized_ = false;
}

BlackMeshStreamingRuntime::RequestResult
BlackMeshStreamingRuntime::RequestPage(
    std::uint32_t pageId, std::uint64_t frameSerial) {
    if (!initialized_ || pageId >= layout_.pages.size())
        return RequestResult::invalidPage;

    if (IsPageReady(pageId)) {
        (void)residency_.TouchPage(pageId, frameSerial);
        return RequestResult::ready;
    }

    const bool wasWanted = wanted_[pageId];
    const bool newRequest = !layout_.pages[pageId].pinned &&
        residency_.PageState(pageId) == BlackMeshPageState::nonResident;
    if (newRequest) {
        const auto requested = residency_.RequestPage(pageId, frameSerial);
        if (!requested) {
            lastError_ = BlackMeshPageResidencyErrorMessage(requested.error);
            return RequestResult::failed;
        }
    }
    wanted_[pageId] = true;
    const auto reject = [&](const char* error) {
        if (newRequest) (void)residency_.AbandonPage(pageId);
        wanted_[pageId] = wasWanted;
        lastError_ = error;
        return RequestResult::failed;
    };

    switch (reader_.Request(pageId)) {
    case BlackMeshPageReader::RequestResult::accepted:
        return RequestResult::queued;
    case BlackMeshPageReader::RequestResult::duplicate:
        return RequestResult::duplicate;
    case BlackMeshPageReader::RequestResult::saturated:
        return RequestResult::saturated;
    case BlackMeshPageReader::RequestResult::invalidPage:
        return reject("page reader rejected valid runtime page");
    case BlackMeshPageReader::RequestResult::stopped:
        return reject("page reader is stopped");
    case BlackMeshPageReader::RequestResult::allocationFailed:
        return reject("page reader admission allocation failed");
    }
    return reject("unknown page reader request result");
}

BlackMeshStreamingRuntime::RequestResult
BlackMeshStreamingRuntime::RequestCluster(
    std::uint32_t clusterId, std::uint64_t frameSerial) {
    if (!initialized_ || clusterId >= layout_.clusterToPage.size())
        return RequestResult::invalidPage;
    return RequestPage(layout_.clusterToPage[clusterId], frameSerial);
}

bool BlackMeshStreamingRuntime::StageRequestsV1(std::span<const StagedRequestV1> requests) noexcept {
    if (!initialized_) return false;
    for (const auto& request : requests)
        if (request.pageId >= layout_.pages.size()) return false;
    // Valid page requests/touches are allocation-free in CPU residency.
    // No asynchronous queue mutation is performed during this transaction.
    for (const auto& request : requests) {
        const auto page = request.pageId;
        if (IsPageReady(page)) {
            (void)residency_.TouchPage(page, request.frameSerial);
            continue;
        }
        if (!layout_.pages[page].pinned &&
            residency_.PageState(page) == BlackMeshPageState::nonResident)
            (void)residency_.RequestPage(page, request.frameSerial);
        wanted_[page] = true;
    }
    return true;
}

void BlackMeshStreamingRuntime::ScheduleWanted() {
    if (!initialized_) return;
    if (byteDeferredPage_ && (!wanted_[*byteDeferredPage_] || payloads_[*byteDeferredPage_]))
        byteDeferredPage_.reset();
    bool sawByteBlock = false;
    for (std::uint32_t page = 0; page < wanted_.size(); ++page) {
        if (!wanted_[page] || payloads_[page].has_value()) continue;
        BlackMeshPageReader::Saturation reason;
        const auto queued = reader_.Request(page, reason);
        if (queued == BlackMeshPageReader::RequestResult::saturated) {
            // Slot saturation is global. Byte saturation is page-size
            // dependent: smaller later pages may still fit. Permit one
            // backfill pass, then let the first deferred page accumulate
            // capacity instead of repeatedly bypassing it.
            if (reason != BlackMeshPageReader::Saturation::byteLimit)
                break;
            if (!sawByteBlock) {
                if (byteDeferredPage_ == page) break;
                byteDeferredPage_ = page;
                sawByteBlock = true;
            }
            continue;
        }
        if (queued == BlackMeshPageReader::RequestResult::allocationFailed) {
            ++failureCount_;
            lastError_ = "page reader admission allocation failed";
            // Preserve staged intent; retry on a later owner Pump.
            break;
        }
        if (byteDeferredPage_ == page) byteDeferredPage_.reset();
        if (queued == BlackMeshPageReader::RequestResult::stopped ||
            queued == BlackMeshPageReader::RequestResult::invalidPage) {
            lastError_ = "page reader refused a scheduled page";
            ++failureCount_;
            wanted_[page] = false;
            if (!layout_.pages[page].pinned &&
                residency_.PageState(page) == BlackMeshPageState::requested)
                (void)residency_.AbandonPage(page);
        }
    }
}

std::uint32_t BlackMeshStreamingRuntime::Pump(std::uint64_t frameSerial) {
    if (!initialized_) return 0;
    std::uint32_t consumed = 0;
    BlackMeshPageReader::Completion completion;
    // A cooperative browser poll performs actual I/O/decode. Bound each
    // frame to one page; the native worker still drains all ready completions.
    while ((!BlackMeshPageReader::kCooperative || consumed < 1u) &&
           reader_.Poll(completion)) {
        ++consumed;
        const auto page = completion.pageId;
        if (page >= payloads_.size()) {
            ++failureCount_;
            lastError_ = "page reader returned out-of-range completion";
            continue;
        }

        if (!completion.success) {
            ++failureCount_;
            lastError_ = completion.error.empty()
                ? "asynchronous page read/decode failed"
                : completion.error;
            wanted_[page] = false;
            if (!layout_.pages[page].pinned &&
                residency_.PageState(page) == BlackMeshPageState::requested)
                (void)residency_.AbandonPage(page);
            continue;
        }

        if (!layout_.pages[page].pinned) {
            const auto committed = residency_.CommitPage(page, frameSerial);
            if (!committed) {
                ++failureCount_;
                lastError_ = BlackMeshPageResidencyErrorMessage(committed.error);
                wanted_[page] = false;
                if (residency_.PageState(page) == BlackMeshPageState::requested)
                    (void)residency_.AbandonPage(page);
                continue;
            }
        }

        if (payloads_[page])
            readyPayloadBytes_ -= payloads_[page]->residentBytes;
        readyPayloadBytes_ += completion.payload.residentBytes;
        payloads_[page] = std::move(completion.payload);
        wanted_[page] = false;
        ReconcileEvictions();
    }
    ScheduleWanted();
    return consumed;
}

void BlackMeshStreamingRuntime::ReconcileEvictions() {
    for (std::uint32_t page = 0; page < payloads_.size(); ++page) {
        if (!payloads_[page] || residency_.IsPageResident(page)) continue;
        readyPayloadBytes_ -= payloads_[page]->residentBytes;
        payloads_[page].reset();
    }
}

bool BlackMeshStreamingRuntime::SetBudget(std::uint64_t budgetBytes) {
    if (!initialized_) return false;
    const auto result = residency_.SetBudget(budgetBytes);
    if (!result) {
        lastError_ = BlackMeshPageResidencyErrorMessage(result.error);
        return false;
    }
    ReconcileEvictions();
    return true;
}

bool BlackMeshStreamingRuntime::FallbackReady() const noexcept {
    if (!initialized_) return false;
    bool sawPinned = false;
    for (std::uint32_t page = 0; page < layout_.pages.size(); ++page) {
        if (!layout_.pages[page].pinned) continue;
        sawPinned = true;
        if (!payloads_[page].has_value()) return false;
    }
    return sawPinned;
}

bool BlackMeshStreamingRuntime::IsPageReady(std::uint32_t pageId) const noexcept {
    return initialized_ && pageId < payloads_.size() &&
           residency_.IsPageResident(pageId) && payloads_[pageId].has_value();
}

bool BlackMeshStreamingRuntime::IsClusterReady(
    std::uint32_t clusterId) const noexcept {
    return initialized_ && clusterId < layout_.clusterToPage.size() &&
           IsPageReady(layout_.clusterToPage[clusterId]);
}

const BlackMeshPagePayload* BlackMeshStreamingRuntime::PagePayload(
    std::uint32_t pageId) const noexcept {
    return IsPageReady(pageId) ? &*payloads_[pageId] : nullptr;
}

std::uint32_t BlackMeshStreamingRuntime::ReadyPageCount() const noexcept {
    return static_cast<std::uint32_t>(std::count_if(
        payloads_.begin(), payloads_.end(),
        [](const auto& page) { return page.has_value(); }));
}

} // namespace black::mesh
