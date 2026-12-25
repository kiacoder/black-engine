#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace black::rhi {

// CPU-side ranges of one native device-local buffer. A zero tag is pending,
// never reusable until a successful submission tags it and completion is
// proven. Reservation is synchronous: commit or rollback before another
// operation mutates this allocator.
class ArenaAllocator {
public:
    struct Reservation {
        std::uint64_t offset = 0, bytes = 0;
        std::size_t freeIndex = static_cast<std::size_t>(-1);
        explicit operator bool() const noexcept { return bytes != 0; }
    };

    Reservation Reserve(std::uint64_t bytes, std::uint64_t capacity,
                        std::uint64_t completed) {
        if (!bytes || bytes > capacity) return {};
        Coalesce(completed);
        for (std::size_t i = 0; i < free_.size(); ++i) {
            Block& block = free_[i];
            if (!Ready(block, completed) || block.bytes < bytes) continue;
            const auto offset = block.offset;
            block.offset += bytes;
            block.bytes -= bytes;
            // Keep even an empty block until commit to permit allocation-free
            // rollback to the exact original range and completion tag.
            return {offset, bytes, i};
        }
        if (head_ > capacity || bytes > capacity - head_) return {};
        const auto offset = head_;
        head_ += bytes;
        return {offset, bytes};
    }

    void Commit(Reservation r) noexcept {
        if (r && r.freeIndex != kHead && free_[r.freeIndex].bytes == 0)
            free_.erase(free_.begin() + r.freeIndex);
    }

    void Rollback(Reservation r) noexcept {
        if (!r) return;
        if (r.freeIndex == kHead) {
            head_ = r.offset;
        } else {
            auto& block = free_[r.freeIndex];
            block.offset = r.offset;
            block.bytes += r.bytes;
        }
    }

    void Free(std::uint64_t offset, std::uint64_t bytes) {
        free_.push_back({offset, bytes, 0});
    }

    void TagPending(std::uint64_t tag) noexcept {
        if (!tag) return;
        for (auto& block : free_)
            if (!block.tag) block.tag = tag;
    }

private:
    struct Block { std::uint64_t offset, bytes, tag; };
    static constexpr std::size_t kHead = static_cast<std::size_t>(-1);
    static bool Ready(const Block& b, std::uint64_t completed) noexcept {
        return b.tag != 0 && b.tag <= completed;
    }

    void Coalesce(std::uint64_t completed) noexcept {
        std::sort(free_.begin(), free_.end(),
                  [](const Block& a, const Block& b) { return a.offset < b.offset; });
        std::size_t used = 0;
        for (const Block block : free_) {
            if (used && Ready(block, completed) && Ready(free_[used - 1], completed) &&
                free_[used - 1].offset + free_[used - 1].bytes == block.offset) {
                auto& prior = free_[used - 1];
                prior.bytes += block.bytes;
                prior.tag = (std::max)(prior.tag, block.tag);
            } else {
                free_[used++] = block;
            }
        }
        free_.resize(used);
        // A proven-free tail can join never-allocated space without a tag.
        if (!free_.empty() && Ready(free_.back(), completed) &&
            free_.back().offset + free_.back().bytes == head_) {
            head_ = free_.back().offset;
            free_.pop_back();
        }
    }

    std::uint64_t head_ = 0;
    std::vector<Block> free_;
};

} // namespace black::rhi
