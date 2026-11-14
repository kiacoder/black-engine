#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>
#include <type_traits>
#include <vector>

namespace black {

// Linear per-frame bump allocator (open tasks §4.6a).
// Eliminates steady-state heap allocations inside Renderer::Render by bumping
// a 64-byte-aligned offset across a reusable backing block and resetting to
// zero in one instruction at the start of each frame.
class FrameArena {
public:
    explicit FrameArena(std::size_t initialCapacityBytes = 256 * 1024) {
        storage_.resize(initialCapacityBytes);
    }

    void Reset() noexcept { offset_ = 0; }

    std::size_t UsedBytes() const noexcept { return offset_; }
    std::size_t CapacityBytes() const noexcept { return storage_.size(); }

    void* AllocateBytes(std::size_t bytes, std::size_t alignment = 64) {
        if (bytes == 0) return nullptr;
        const std::size_t mask = alignment - 1;
        const std::size_t alignedOffset = (offset_ + mask) & ~mask;
        const std::size_t nextOffset = alignedOffset + bytes;
        if (nextOffset > storage_.size()) {
            std::size_t newCapacity = storage_.empty() ? 65536 : storage_.size() * 2;
            while (newCapacity < nextOffset) newCapacity *= 2;
            storage_.resize(newCapacity);
        }
        offset_ = nextOffset;
        return storage_.data() + alignedOffset;
    }

    template <typename T>
    T* AllocateArray(std::size_t count) {
        static_assert(std::is_trivially_destructible_v<T>,
                      "FrameArena only hosts trivially destructible POD types");
        if (count == 0) return nullptr;
        void* ptr = AllocateBytes(sizeof(T) * count, alignof(T) > 64 ? alignof(T) : 64);
        return static_cast<T*>(ptr);
    }

private:
    alignas(64) std::vector<std::uint8_t> storage_;
    std::size_t offset_ = 0;
};

} // namespace black
