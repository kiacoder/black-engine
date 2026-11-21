#pragma once
#include "black_mesh_asset.h"
#include "black_mesh_page_residency.h"
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

namespace black::mesh {

// CPU-only asynchronous BSX page reader. Completions must be applied by the
// owning runtime thread; this class never commits residency or touches GPU.
class BlackMeshPageReader {
public:
    struct Limits {
        std::uint32_t maxPending = 32;
        std::uint64_t maxBufferedBytes = 16ull * 1024 * 1024;
    };
    struct Completion {
        std::uint64_t generation = 0;
        std::uint32_t pageId = 0;
        bool success = false;
        BlackMeshPagePayload payload;
        std::string error;
    };
    enum class RequestResult { accepted, duplicate, invalidPage, saturated, stopped };

    BlackMeshPageReader() = default;
    ~BlackMeshPageReader();
    BlackMeshPageReader(const BlackMeshPageReader&) = delete;
    BlackMeshPageReader& operator=(const BlackMeshPageReader&) = delete;

    // Caller supplies file ranges obtained from validated BSX directory.
    // Start replaces any prior generation after its worker is joined.
    bool Start(std::wstring path, BlackMeshPageLayout layout,
               std::vector<BlackMeshPageFileRange> ranges,
               Limits limits, std::string& error);
    RequestResult Request(std::uint32_t pageId);
    // Discards outstanding work and results; queued stale work cannot publish.
    void Cancel();
    bool Poll(Completion& completion);
    void Stop();
    std::uint64_t Generation() const;
private:
    void Run(std::stop_token stop);
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::jthread worker_;
    std::wstring path_;
    BlackMeshPageLayout layout_;
    std::vector<BlackMeshPageFileRange> ranges_;
    Limits limits_;
    std::deque<std::uint32_t> pending_;
    std::deque<Completion> completed_;
    std::unordered_set<std::uint32_t> active_;
    std::optional<std::uint32_t> inFlightId_;
    std::uint64_t generation_ = 1;
    std::uint64_t reservedBytes_ = 0;
    bool running_ = false;
};
} // namespace black::mesh
