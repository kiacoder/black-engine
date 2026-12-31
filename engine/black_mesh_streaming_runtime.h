#pragma once
#include "black_mesh_page_reader.h"
#include "black_mesh_page_residency.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace black::mesh {

// Owner-thread coordinator for out-of-core Black-Mesh CPU pages.
// It couples async exact-range reads to the deterministic residency policy,
// but deliberately does not own GPU resources.
class BlackMeshStreamingRuntime {
public:
    enum class RequestResult : std::uint8_t {
        ready,
        queued,
        duplicate,
        saturated,
        invalidPage,
        failed,
    };

    bool Initialize(
        std::wstring path,
        BlackMeshPageLayout layout,
        std::vector<BlackMeshPageFileRange> ranges,
        std::uint64_t residencyBudgetBytes,
        BlackMeshPageReader::Limits readerLimits,
        std::string& error);

    void Stop();
    RequestResult RequestPage(std::uint32_t pageId, std::uint64_t frameSerial);
    RequestResult RequestCluster(std::uint32_t clusterId, std::uint64_t frameSerial);

    struct StagedRequestV1 { std::uint32_t pageId; std::uint64_t frameSerial; };
    // All IDs are preflighted before changing any owner-thread intent.
    // No allocation or reader admission here; Pump performs bounded I/O
    // admission later. True means logical intent accepted, not read complete.
    bool StageRequestsV1(std::span<const StagedRequestV1> requests) noexcept;

    // Drains reader completions, publishes only successfully decoded pages,
    // commits non-pinned residency transactionally, and drops payloads evicted
    // by the deterministic LRU policy. Returns number of completions consumed.
    std::uint32_t Pump(std::uint64_t frameSerial);

    bool SetBudget(std::uint64_t budgetBytes);
    bool FallbackReady() const noexcept;
    bool IsPageReady(std::uint32_t pageId) const noexcept;
    bool IsClusterReady(std::uint32_t clusterId) const noexcept;
    const BlackMeshPagePayload* PagePayload(std::uint32_t pageId) const noexcept;

    std::uint32_t ReadyPageCount() const noexcept;
    std::uint64_t ReadyPayloadBytes() const noexcept { return readyPayloadBytes_; }
    std::uint64_t FailureCount() const noexcept { return failureCount_; }
    const std::string& LastError() const noexcept { return lastError_; }
    const BlackMeshPageResidency& Residency() const noexcept { return residency_; }

private:
    void ScheduleWanted();
    void ReconcileEvictions();

    BlackMeshPageLayout layout_;
    std::vector<BlackMeshPageFileRange> ranges_;
    BlackMeshPageResidency residency_;
    BlackMeshPageReader reader_;
    std::vector<std::optional<BlackMeshPagePayload>> payloads_;
    std::vector<bool> wanted_;
    // One scheduler backfill pass per first byte-blocked page, then give
    // that page priority until its reservation can be admitted.
    std::optional<std::uint32_t> byteDeferredPage_;
    std::uint64_t readyPayloadBytes_ = 0;
    std::uint64_t failureCount_ = 0;
    std::string lastError_;
    bool initialized_ = false;
};

} // namespace black::mesh
