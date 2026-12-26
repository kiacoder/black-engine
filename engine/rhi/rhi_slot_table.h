#pragma once
#include "rhi_types.h"
#include <limits>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

namespace black::rhi::detail {

// Failure helpers can return an invalid resource of any handle type, but cannot
// carry or retype a valid resource. This is intentionally backend-internal.
struct InvalidSlotHandle {
    template<class H> requires std::is_base_of_v<Handle, H>
    constexpr operator H() const noexcept { return {}; }
};

// Per-device generation-checked resource table shared by every backend.
// The generation limit is a compile-time test seam; production uses uint32 max.
// On exhaustion a slot is permanently retired, rather than wrapping to a
// generation that an old handle could still carry.
template<class T, class H, std::uint32_t GenerationLimit = (std::numeric_limits<std::uint32_t>::max)()>
class SlotTable {
    static_assert(std::is_base_of_v<Handle, H> && !std::is_same_v<Handle,H>);
    static_assert(GenerationLimit > 0);
public:
    // Preserve native upload rollback: undoing the immediately following Add
    // must not allocate when returning its slot.
    void PrepareRollback() { if (freeList_.empty()) freeList_.reserve(1); }

    H Add(T&& value) {
        std::uint32_t slotIndex;
        if (!freeList_.empty()) {
            slotIndex = freeList_.back();
            freeList_.pop_back();
        } else {
            if (slots_.size() >= (std::numeric_limits<std::uint32_t>::max)())
                throw std::length_error("RHI slot index exhausted");
            slotIndex = static_cast<std::uint32_t>(slots_.size());
            slots_.emplace_back();
        }
        Slot& slot = slots_[slotIndex];
        slot.value = std::move(value);
        slot.occupied = true;
        return H{Handle{slotIndex + 1, slot.generation}};
    }

    T* Get(H handle) {
        if (handle.index == 0 || handle.index > slots_.size()) return nullptr;
        Slot& slot = slots_[handle.index - 1];
        if (!slot.occupied || slot.generation != handle.generation) return nullptr;
        return &slot.value;
    }

    const T* Get(H handle) const {
        if (handle.index == 0 || handle.index > slots_.size()) return nullptr;
        const Slot& slot = slots_[handle.index - 1];
        if (!slot.occupied || slot.generation != handle.generation) return nullptr;
        return &slot.value;
    }

    bool Take(H handle, T& out) {
        T* value = Get(handle);
        if (!value) return false;
        Slot& slot = slots_[handle.index - 1];
        // Ensure free-list growth cannot fail after resource ownership moves.
        if (slot.generation < GenerationLimit && freeList_.size() == freeList_.capacity()) {
            const auto capacity = freeList_.capacity();
            const auto limit = freeList_.max_size();
            freeList_.reserve(capacity > limit / 2 ? limit : capacity ? capacity * 2 : 1);
        }
        out = std::move(*value);
        slot.occupied = false;
        slot.value = T{};
        if (slot.generation < GenerationLimit) {
            ++slot.generation;
            freeList_.push_back(handle.index - 1);
        }
        return true;
    }

    template<class Visitor>
    void ForEachLive(Visitor&& visit) noexcept {
        for (auto& slot : slots_)
            if (slot.occupied) visit(slot.value);
    }

    template<class Visitor>
    void ForEachOccupied(Visitor&& visit) {
        for (auto& slot : slots_)
            if (slot.occupied) visit(slot.value);
    }

    // Terminal device teardown only: no handles may survive into another
    // device lifetime. Ordinary reuse must go through Take.
    void Clear() noexcept {
        slots_.clear();
        freeList_.clear();
    }

private:
    struct Slot {
        T value{};
        std::uint32_t generation = 1;
        bool occupied = false;
    };
    std::vector<Slot> slots_;
    std::vector<std::uint32_t> freeList_;
};

} // namespace black::rhi::detail
