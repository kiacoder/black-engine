#include "black_mesh_page_reader.h"
#include <algorithm>
#include <fstream>
#include <filesystem>
#include <limits>
#include <utility>
#include <type_traits>

namespace black::mesh {
namespace {
std::uint64_t Charge(const BlackMeshPageFileRange& range) {
    // Reserve both the encoded bytes and the eventual decoded allocation.
    if (range.sizeBytes > std::numeric_limits<std::uint64_t>::max() -
                              range.residentBytes) return UINT64_MAX;
    return range.sizeBytes + range.residentBytes;
}
}

BlackMeshPageReader::~BlackMeshPageReader() { Stop(); }

bool BlackMeshPageReader::Start(std::wstring path, BlackMeshPageLayout layout,
                              std::vector<BlackMeshPageFileRange> ranges,
                              Limits limits, std::string& error) {
    Stop();
    if (path.empty() || ranges.size() != layout.pages.size() ||
        limits.maxPending == 0 || limits.maxBufferedBytes == 0) {
        error = "invalid page-reader configuration";
        return false;
    }
    for (std::size_t i = 0; i < ranges.size(); ++i) {
        const auto& r = ranges[i];
        if (!r.sizeBytes || !r.residentBytes ||
            r.residentBytes != layout.pages[i].payloadBytes ||
            r.pinned != layout.pages[i].pinned ||
            Charge(r) > limits.maxBufferedBytes ||
            r.offset > UINT64_MAX - r.sizeBytes) {
            error = "invalid or over-budget page range";
            return false;
        }
    }
    {
        std::lock_guard lock(mutex_);
        fileOpenCount_.store(0,std::memory_order_relaxed);
        path_ = std::move(path);
        layout_ = std::move(layout);
        ranges_ = std::move(ranges);
        limits_ = limits;
        ++generation_;
        reservedBytes_ = 0;
        running_ = true;
    }
#if !defined(BLACK_PLATFORM_WASM) && !defined(__EMSCRIPTEN__)
    try {
        worker_ = std::jthread([this](std::stop_token stop) { Run(stop); });
    } catch (...) {
        std::lock_guard lock(mutex_);
        running_ = false;
        error = "could not start page-reader worker";
        return false;
    }
#endif
    error.clear();
    return true;
}

BlackMeshPageReader::RequestResult BlackMeshPageReader::Request(std::uint32_t id) {
    Saturation reason;
    return Request(id, reason);
}

BlackMeshPageReader::RequestResult BlackMeshPageReader::Request(std::uint32_t id, Saturation& reason) {
    std::lock_guard lock(mutex_);
    reason = Saturation::none;
    if (!running_) return RequestResult::stopped;
    if (id >= ranges_.size()) return RequestResult::invalidPage;
    if (active_.contains(id)) return RequestResult::duplicate;
    const auto charge = Charge(ranges_[id]);
    if (active_.size() >= limits_.maxPending) {
        reason = Saturation::slotLimit;
        return RequestResult::saturated;
    }
    if (charge > limits_.maxBufferedBytes - reservedBytes_) {
        reason = Saturation::byteLimit;
        return RequestResult::saturated;
    }
    // Publish the reservation only after both containers accept the request.
    // A failed queue allocation must not leave a phantom active page.
    try {
        const auto [it, inserted] = active_.insert(id);
        if (!inserted) return RequestResult::duplicate;
        try {
            pending_.emplace_back();
            pending_.back().pageId = id;
        } catch (const std::bad_alloc&) {
            active_.erase(it);
            return RequestResult::allocationFailed;
        }
    } catch (const std::bad_alloc&) {
        return RequestResult::allocationFailed;
    }
    reservedBytes_ += charge;
#if !defined(BLACK_PLATFORM_WASM) && !defined(__EMSCRIPTEN__)
    cv_.notify_one();
#endif
    return RequestResult::accepted;
}

void BlackMeshPageReader::Cancel() {
    std::lock_guard lock(mutex_);
    ++generation_;
    for (const auto& item : pending_) {
        reservedBytes_ -= Charge(ranges_[item.pageId]);
        active_.erase(item.pageId);
    }
    for (const auto& item : completed_) {
        reservedBytes_ -= Charge(ranges_[item.pageId]);
        active_.erase(item.pageId);
    }
    pending_.clear();
    completed_.clear();
    // Preserve the in-flight allocation reservation until worker completion.
}

bool BlackMeshPageReader::Poll(Completion& out) {
#if defined(BLACK_PLATFORM_WASM) || defined(__EMSCRIPTEN__)
    // Still one synchronous page per owner poll. Separate stream lifetime
    // from admission/state so Request and Cancel can proceed during I/O on
    // cooperative hosts with more than one caller thread.
    std::lock_guard ioLock(cooperativeIoMutex_);
    std::unique_lock lock(mutex_);
    if (!running_ || pending_.empty()) return false;
    inFlight_.splice(inFlight_.end(), pending_, pending_.begin());
    const auto id = inFlight_.front().pageId;
    const auto gen = generation_;
    const auto range = ranges_[id];
    lock.unlock();
    ReadPage(inFlight_.front(), gen, range);
    lock.lock();
    if (!running_ || generation_ != gen) {
        if (active_.erase(id)) reservedBytes_ -= Charge(range);
        inFlight_.clear();
        return false;
    }
    auto& queue = inFlight_;
#else
    std::lock_guard lock(mutex_);
    if (completed_.empty()) return false;
    auto& queue = completed_;
#endif
    static_assert(std::is_nothrow_move_assignable_v<Completion>);
    auto& item = queue.front();
    reservedBytes_ -= Charge(ranges_[item.pageId]);
    active_.erase(item.pageId);
    out = std::move(item);
    queue.pop_front();
    return true;
}

void BlackMeshPageReader::Stop() {
#if defined(BLACK_PLATFORM_WASM) || defined(__EMSCRIPTEN__)
    // Keep file_, path_ and layout_ stable throughout the in-flight read;
    // Start replaces configuration only after this owner lifecycle stop.
    std::lock_guard ioLock(cooperativeIoMutex_);
#endif
    {
        std::lock_guard lock(mutex_);
        running_ = false;
        ++generation_;
        pending_.clear();
        completed_.clear();
        active_.clear();
    }
#if !defined(BLACK_PLATFORM_WASM) && !defined(__EMSCRIPTEN__)
    if (worker_.joinable()) {
        worker_.request_stop();
        cv_.notify_all();
        worker_.join();
    }
#endif
    std::lock_guard lock(mutex_);
    file_.close();
    file_.clear();
    reservedBytes_ = 0;
}

std::uint64_t BlackMeshPageReader::Generation() const {
    std::lock_guard lock(mutex_);
    return generation_;
}

void BlackMeshPageReader::ReadPage(
    Completion& completion, std::uint64_t gen, const BlackMeshPageFileRange& range) noexcept {
    const auto id = completion.pageId;
    completion.generation = gen;
    try {
        if (range.sizeBytes > static_cast<std::uint64_t>(std::numeric_limits<std::streamsize>::max()) ||
            range.sizeBytes > static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max()) ||
            range.offset > static_cast<std::uint64_t>(std::numeric_limits<std::streamoff>::max())) {
            completion.error = "page range exceeds file stream limits";
        } else {
            file_.clear(); // recover from EOF/short reads before seeking again
            if (!file_.is_open()) {
                file_.open(std::filesystem::path(path_), std::ios::binary);
                if(file_.is_open())fileOpenCount_.fetch_add(1,std::memory_order_relaxed);
            }
            if (!file_ || !file_.seekg(static_cast<std::streamoff>(range.offset))) {
                completion.error = "cannot open or seek BSX file";
            } else {
                std::vector<std::uint8_t> raw(static_cast<std::size_t>(range.sizeBytes));
                file_.read(reinterpret_cast<char*>(raw.data()),
                          static_cast<std::streamsize>(raw.size()));
                if (file_.gcount() != static_cast<std::streamsize>(raw.size())) {
                    completion.error = "short BSX page read";
                } else {
                    const auto result = DecodeBlackMeshPagePayload(
                        raw, layout_, id, completion.payload, completion.error);
                    completion.success = static_cast<bool>(result);
                    if (!completion.success && completion.error.empty())
                        completion.error = "BSX page decode rejected";
                }
            }
        }
    } catch (const std::exception& ex) {
        completion.success = false;
        // An error message is best-effort when the original failure is OOM.
        try { completion.error = ex.what(); }
        catch (...) { completion.error.clear(); }
    } catch (...) {
        completion.success = false;
        try { completion.error = "unexpected page-reader exception"; }
        catch (...) { completion.error.clear(); }
    }
    // Failed results never publish decoded geometry as successful.
}

#if !defined(BLACK_PLATFORM_WASM) && !defined(__EMSCRIPTEN__)
void BlackMeshPageReader::Run(std::stop_token stop) {
    while (!stop.stop_requested()) {
        std::uint32_t id = 0;
        std::uint64_t gen = 0;
        BlackMeshPageFileRange range;
        {
            std::unique_lock lock(mutex_);
            cv_.wait(lock, [&] { return stop.stop_requested() || !pending_.empty(); });
            if (stop.stop_requested()) break;
            id = pending_.front().pageId;
            inFlight_.splice(inFlight_.end(), pending_, pending_.begin());
            gen = generation_;
            range = ranges_[id];
        }
        ReadPage(inFlight_.front(), gen, range);
        {
            std::lock_guard lock(mutex_);
            // Cancellation/restart invalidates results; no stale publication.
            if (!running_ || gen != generation_) {
                if (active_.erase(id)) reservedBytes_ -= Charge(ranges_[id]);
                inFlight_.clear();
                continue;
            }
            completed_.splice(completed_.end(), inFlight_, inFlight_.begin());
        }
    }
}
#endif
} // namespace black::mesh
