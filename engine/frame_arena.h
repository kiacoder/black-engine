#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <new>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

namespace black {

// Linear per-frame bump allocator backed by stable, reusable blocks.
// Allocations remain valid until Reset or destruction, even when later
// allocations require another block.
class FrameArena {
public:
    explicit FrameArena(std::size_t initialCapacityBytes = 256 * 1024)
        : initialBlockCapacity_(initialCapacityBytes) {
        if (initialCapacityBytes && !AddBlock(initialCapacityBytes)) throw std::bad_alloc();
    }

    FrameArena(const FrameArena&) = delete;
    FrameArena& operator=(const FrameArena&) = delete;
    // Moving transfers all backing blocks and their live allocations. The
    // source becomes an empty arena with its original growth preference.
    FrameArena(FrameArena&& other) noexcept {
        *this = std::move(other);
    }
    FrameArena& operator=(FrameArena&& other) noexcept {
        if (this == &other) return *this;
        blocks_.clear();
        blocks_.swap(other.blocks_);
        initialBlockCapacity_ = other.initialBlockCapacity_;
        currentBlock_ = std::exchange(other.currentBlock_, 0);
        usedBytes_ = std::exchange(other.usedBytes_, 0);
        capacityBytes_ = std::exchange(other.capacityBytes_, 0);
        return *this;
    }

    void Reset() noexcept {
        for (auto& block : blocks_) block.used = 0;
        currentBlock_ = 0;
        usedBytes_ = 0;
    }

    std::size_t UsedBytes() const noexcept { return usedBytes_; }
    std::size_t CapacityBytes() const noexcept { return capacityBytes_; }

    void* AllocateBytes(std::size_t bytes, std::size_t alignment = 64) {
        if (bytes == 0) return nullptr;
        if (!alignment || (alignment & (alignment - 1)) != 0) return nullptr;

        const std::size_t extra = alignment - 1;
        if (bytes > std::numeric_limits<std::size_t>::max() - extra) return nullptr;
        const std::size_t required = bytes + extra;

        if (required > std::numeric_limits<std::size_t>::max() - usedBytes_) return nullptr;
        for (std::size_t i = currentBlock_; i < blocks_.size(); ++i) {
            std::size_t alignedOffset = 0;
            std::size_t nextOffset = 0;
            if (TryFit(blocks_[i], bytes, alignment, alignedOffset, nextOffset)) {
                currentBlock_ = i;
                const std::size_t consumed = nextOffset - blocks_[i].used;
                blocks_[i].used = nextOffset;
                usedBytes_ += consumed;
                return blocks_[i].data.get() + alignedOffset;
            }
        }

        if (!AddBlock(required)) return nullptr;
        currentBlock_ = blocks_.size() - 1;
        Block& block = blocks_.back();
        std::size_t alignedOffset = 0;
        std::size_t nextOffset = 0;
        if (!TryFit(block, bytes, alignment, alignedOffset, nextOffset)) return nullptr;
        const std::size_t consumed = nextOffset - block.used;
        block.used = nextOffset;
        usedBytes_ += consumed;
        return block.data.get() + alignedOffset;
    }

    template <typename T>
    T* AllocateArray(std::size_t count) {
        static_assert(std::is_trivially_copyable_v<T>,
                      "FrameArena arrays require implicit-lifetime, trivially copyable types");
        if (count == 0 || count > std::numeric_limits<std::size_t>::max() / sizeof(T)) return nullptr;
        return static_cast<T*>(AllocateBytes(sizeof(T) * count, alignof(T) > 64 ? alignof(T) : 64));
    }

private:
    struct Block {
        std::unique_ptr<std::uint8_t[]> data;
        std::size_t capacity = 0;
        std::size_t used = 0;
    };

    static bool TryFit(const Block& block, std::size_t bytes, std::size_t alignment,
                       std::size_t& alignedOffset, std::size_t& nextOffset) noexcept {
        if (!block.data || block.used > block.capacity) return false;
        const auto base = reinterpret_cast<std::uintptr_t>(block.data.get());
        if (base > std::numeric_limits<std::uintptr_t>::max() - block.used) return false;
        const auto current = base + block.used;
        const auto mask = static_cast<std::uintptr_t>(alignment - 1);
        if (current > std::numeric_limits<std::uintptr_t>::max() - mask) return false;
        const auto aligned = (current + mask) & ~mask;
        const auto delta = aligned - base;
        if (delta > std::numeric_limits<std::size_t>::max()) return false;
        alignedOffset = static_cast<std::size_t>(delta);
        if (bytes > std::numeric_limits<std::size_t>::max() - alignedOffset) return false;
        nextOffset = alignedOffset + bytes;
        return nextOffset <= block.capacity;
    }

    bool AddBlock(std::size_t required) {
        std::size_t capacity = initialBlockCapacity_ ? initialBlockCapacity_ : 65536;
        if (!blocks_.empty()) {
            const std::size_t previous = blocks_.back().capacity;
            capacity = previous <= std::numeric_limits<std::size_t>::max() / 2
                ? previous * 2 : previous;
        }
        if (capacity < required) capacity = required;
        if (capacity > std::numeric_limits<std::size_t>::max() - capacityBytes_ ||
            blocks_.size() >= blocks_.max_size()) return false;
        try {
            Block block;
            block.data = std::make_unique<std::uint8_t[]>(capacity);
            block.capacity = capacity;
            blocks_.push_back(std::move(block));
        } catch (const std::bad_alloc&) {
            return false;
        } catch (const std::length_error&) {
            return false;
        }
        capacityBytes_ += capacity;
        return true;
    }

    std::vector<Block> blocks_;
    std::size_t initialBlockCapacity_ = 0;
    std::size_t currentBlock_ = 0;
    std::size_t usedBytes_ = 0;
    std::size_t capacityBytes_ = 0;
};

} // namespace black
