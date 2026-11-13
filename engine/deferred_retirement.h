#pragma once

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace black {

// Fence-tagged deferred retirement for GPU resources (CPU-side policy only).
//
// The renderer releases GPU resources when a scene reconciliation stops using
// them, but command lists already submitted to the GPU may still reference
// those buffers. This class holds retired items alive until the caller proves
// with a completed fence value that no submitted work references them anymore.
//
// The policy is dependency-free so it can be unit-tested on the CPU; the
// renderer maps `fenceValue` onto a real D3D12 fence.
//
// Typical flow:
//   1. Retire(item)            — item may still be referenced by the GPU.
//   2. TagPendingWith(v)       — right before signaling fence value v from a
//                                 frame that no longer references the item.
//   3. Sweep(completed)        — release every tagged item whose fence value
//                                 is <= completed. Never blocks.
//
// Untagged (pending) items are never released by Sweep; they must survive
// until the caller tags them with a real fence value. Clear() unconditionally
// releases everything and is only valid once the GPU is fully idle.
template <typename T>
class DeferredRetirement {
public:
    // Takes ownership of an item that submitted GPU work may still reference.
    void Retire(T item) { entries_.push_back(Entry{std::move(item), kPendingFence}); }

    // Tags every not-yet-tagged item with `fenceValue`. After the GPU fence
    // reaches this value, the tagged items are safe to release on Sweep.
    void TagPendingWith(std::uint64_t fenceValue) {
        for (auto& entry : entries_) {
            if (entry.fenceValue == kPendingFence) entry.fenceValue = fenceValue;
        }
    }

    // Releases every tagged item whose fence value has completed.
    // Returns the number of items released. Never blocks.
    std::size_t Sweep(std::uint64_t completedFenceValue) {
        std::size_t released = 0;
        std::vector<Entry> kept;
        kept.reserve(entries_.size());
        for (auto& entry : entries_) {
            if (entry.fenceValue != kPendingFence && entry.fenceValue <= completedFenceValue) {
                ++released;
            } else {
                kept.push_back(std::move(entry));
            }
        }
        entries_.swap(kept);
        return released;
    }

    // Callback variant: each released item is passed to `release` (for
    // backends whose items need explicit destruction, e.g. Vulkan handles).
    template <typename F>
    std::size_t Sweep(std::uint64_t completedFenceValue, F&& release) {
        std::size_t released = 0;
        std::vector<Entry> kept;
        kept.reserve(entries_.size());
        for (auto& entry : entries_) {
            if (entry.fenceValue != kPendingFence && entry.fenceValue <= completedFenceValue) {
                release(std::move(entry.item));
                ++released;
            } else {
                kept.push_back(std::move(entry));
            }
        }
        entries_.swap(kept);
        return released;
    }

    // Number of items currently held (pending or awaiting fence completion).
    std::size_t Size() const noexcept { return entries_.size(); }

    bool Empty() const noexcept { return entries_.empty(); }

    // Unconditionally releases every held item. Only call when the GPU is
    // provably idle (for example after a full wait before shutdown).
    void Clear() { entries_.clear(); }

private:
    // Sentinel: a real fence value of UINT64_MAX is treated as pending, which
    // is acceptable because D3D12 fence values in this engine stay far below
    // the sentinel for the lifetime of any session.
    static constexpr std::uint64_t kPendingFence = UINT64_MAX;
    struct Entry {
        T item;
        std::uint64_t fenceValue = kPendingFence;
    };
    std::vector<Entry> entries_;
};

} // namespace black
