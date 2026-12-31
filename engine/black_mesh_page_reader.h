#pragma once
#include "black_mesh_asset.h"
#include "black_mesh_page_residency.h"
#if !defined(BLACK_PLATFORM_WASM) && !defined(__EMSCRIPTEN__)
#include <condition_variable>
#include <thread>
#endif
#include <cstdint>
#include <atomic>
#include <list>
#include <fstream>
#include <mutex>
#include <string>
#include <unordered_set>
#include <vector>

namespace black::mesh {

// CPU-only BSX page reader. Native builds use an asynchronous worker; the
// single-threaded browser loads one budgeted pending page per owner Poll.
// This class never commits residency or touches GPU.
class BlackMeshPageReader {
public:
#if defined(BLACK_PLATFORM_WASM) || defined(__EMSCRIPTEN__)
    static constexpr bool kCooperative = true;
#else
    static constexpr bool kCooperative = false;
#endif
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
    enum class RequestResult { accepted, duplicate, invalidPage, saturated, stopped, allocationFailed };
    enum class Saturation { none, slotLimit, byteLimit };

    BlackMeshPageReader() = default;
    ~BlackMeshPageReader();
    BlackMeshPageReader(const BlackMeshPageReader&) = delete;
    BlackMeshPageReader& operator=(const BlackMeshPageReader&) = delete;

    // Caller supplies file ranges obtained from validated BSX directory.
    // Start replaces any prior generation after its native worker is joined.
    bool Start(std::wstring path, BlackMeshPageLayout layout,
               std::vector<BlackMeshPageFileRange> ranges,
               Limits limits, std::string& error);
    RequestResult Request(std::uint32_t pageId);
    // Detail is captured under the same lock as the admission decision.
    RequestResult Request(std::uint32_t pageId, Saturation& reason);
    // Discards outstanding work and results; queued stale work cannot publish.
    void Cancel();
    bool Poll(Completion& completion);
    void Stop();
    std::uint64_t Generation() const;
    std::uint64_t FileOpenCount() const noexcept {return fileOpenCount_.load(std::memory_order_relaxed);}
private:
    void ReadPage(Completion& completion, std::uint64_t generation,
                  const BlackMeshPageFileRange& range) noexcept;
    mutable std::mutex mutex_;
#if !defined(BLACK_PLATFORM_WASM) && !defined(__EMSCRIPTEN__)
    void Run(std::stop_token stop);
    std::condition_variable cv_;
    std::jthread worker_;
#else
    // Serializes cooperative I/O and Stop without holding the admission
    // mutex through a synchronous read. If both are needed, acquire I/O first.
    std::mutex cooperativeIoMutex_;
#endif
    // Used only by the native worker or by cooperative Poll under its I/O
    // lock. Stop joins/serializes the reader before closing the stream.
    std::ifstream file_;
    std::atomic<std::uint64_t> fileOpenCount_{0};
    std::wstring path_;
    BlackMeshPageLayout layout_;
    std::vector<BlackMeshPageFileRange> ranges_;
    Limits limits_;
    // Each accepted request owns its completion node from admission onward.
    // Native worker transitions splice the node without allocating.
    std::list<Completion> pending_;
    std::list<Completion> inFlight_;
    std::list<Completion> completed_;
    std::unordered_set<std::uint32_t> active_;
    std::uint64_t generation_ = 1;
    std::uint64_t reservedBytes_ = 0;
    bool running_ = false;
};
} // namespace black::mesh
