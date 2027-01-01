#pragma once

// Fence-aware ring allocator for transient render targets.
// Each slot is backed by a native texture heap and a placed image; allocation
// size/alignment come from the backend API, never pixel-count estimates.
// A slot is not returned until its last submission fence completes. Multiple
// non-overlapping graph resources can occupy the same heap offset with an
// explicit backend aliasing barrier.

#include "rhi/rhi_device.h"

#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace black {

class TransientTextureAllocator {
public:
    TransientTextureAllocator() = default;
    ~TransientTextureAllocator() { Reset(); }
    TransientTextureAllocator(const TransientTextureAllocator&) = delete;
    TransientTextureAllocator& operator=(const TransientTextureAllocator&) = delete;

    void Swap(TransientTextureAllocator& other) noexcept {
        using std::swap;
        swap(device_, other.device_);
        swap(desc_, other.desc_);
        swap(requirements_, other.requirements_);
        swap(slots_, other.slots_);
        swap(cursor_, other.cursor_);
        swap(activeSlot_, other.activeSlot_);
    }

    bool Initialize(rhi::IDevice& device, const rhi::TextureDesc& desc,
                    std::uint32_t slotCount, std::string& error) {
        Reset();
        if (!device.SupportsCompletionWait()) {error="TransientTextureAllocator: completion wait required";return false;}
        if (slotCount == 0) {
            error = "TransientTextureAllocator: slot count must be nonzero";
            return false;
        }
        rhi::TextureMemoryRequirements requirements{};
        if (!device.GetTextureMemoryRequirements(desc, requirements) ||
            requirements.sizeBytes == 0 || requirements.alignmentBytes == 0 || requirements.dedicatedAllocationRequired) {
            error = "TransientTextureAllocator: native texture memory requirements unavailable: " +
                    device.LastError();
            return false;
        }
        if (requirements.sizeBytes > std::numeric_limits<std::uint64_t>::max() / slotCount) {
            error = "TransientTextureAllocator: allocation size overflow";
            return false;
        }

        device_ = &device;
        desc_ = desc;
        requirements_ = requirements;
        slots_.reserve(slotCount);
        for (std::uint32_t i = 0; i < slotCount; ++i) {
            rhi::TextureHeapDesc heapDesc;
            heapDesc.sizeBytes = requirements.sizeBytes;
            heapDesc.alignmentBytes = requirements.alignmentBytes;
            heapDesc.memoryTypeBits = requirements.memoryTypeBits;
            const rhi::TextureHeapHandle heap = device.CreateTextureHeap(heapDesc);
            if (!heap) {
                error = "TransientTextureAllocator: native texture heap creation failed: " + device.LastError();
                Reset();
                return false;
            }
            const rhi::TextureHandle texture = device.CreatePlacedTexture(desc, heap, 0);
            if (!texture) {
                device.Destroy(heap);
                error = "TransientTextureAllocator: placed texture creation failed: " + device.LastError();
                Reset();
                return false;
            }
            slots_.push_back({heap, texture, 0});
        }
        cursor_ = 0;
        return true;
    }

    bool Acquire(rhi::TextureHandle& out, std::string& error) {
        out = {};
        if (!device_ || slots_.empty()) {
            error = "TransientTextureAllocator: allocator is not initialized";
            return false;
        }
        if (activeSlot_ != kNoActiveSlot) {
            error = "TransientTextureAllocator: previous acquired slot was not submitted or cancelled";
            return false;
        }
        Slot& slot = slots_[cursor_];
        const std::uint64_t completed = device_->CompletedValue();
        if (slot.lastFence > completed && !device_->WaitForValue(slot.lastFence)) {
            error = "TransientTextureAllocator: waiting for slot fence failed: " + device_->LastError();
            return false;
        }
        out = slot.texture;
        activeSlot_ = cursor_;
        cursor_ = (cursor_ + 1) % slots_.size();
        return true;
    }

    // Validate without mutation so a composite lease can commit all planes
    // together. A rejection is visible and does not make uncertain GPU work
    // reusable; the caller must explicitly cancel only known unsubmitted work.
    bool CanMarkSubmitted(rhi::TextureHandle texture, std::uint64_t fence) const noexcept {
        return activeSlot_ < slots_.size() && slots_[activeSlot_].texture == texture &&
               fence > slots_[activeSlot_].lastFence;
    }

    [[nodiscard]] bool MarkSubmitted(rhi::TextureHandle texture, std::uint64_t fence) noexcept {
        if (!CanMarkSubmitted(texture, fence)) return false;
        slots_[activeSlot_].lastFence = fence;
        activeSlot_ = kNoActiveSlot;
        return true;
    }

    bool CancelAcquire(rhi::TextureHandle texture) noexcept {
        if (activeSlot_ >= slots_.size() || slots_[activeSlot_].texture != texture)
            return false;
        activeSlot_ = kNoActiveSlot;
        return true;
    }

    void Reset() noexcept {
        if (!device_) return;
        for (Slot& slot : slots_) {
            if (slot.texture) device_->Destroy(slot.texture);
            if (slot.heap) device_->Destroy(slot.heap);
        }
        slots_.clear();
        device_ = nullptr;
        cursor_ = 0;
        activeSlot_ = kNoActiveSlot;
        requirements_ = {};
    }

    std::uint64_t AllocatedBytes() const noexcept {
        return requirements_.sizeBytes * static_cast<std::uint64_t>(slots_.size());
    }
    std::uint64_t PerTextureBytes() const noexcept { return requirements_.sizeBytes; }
    std::uint64_t AlignmentBytes() const noexcept { return requirements_.alignmentBytes; }
    std::uint32_t SlotCount() const noexcept { return static_cast<std::uint32_t>(slots_.size()); }

private:
    static constexpr std::size_t kNoActiveSlot = std::numeric_limits<std::size_t>::max();
    struct Slot {
        rhi::TextureHeapHandle heap{};
        rhi::TextureHandle texture{};
        std::uint64_t lastFence = 0;
    };

    rhi::IDevice* device_ = nullptr;
    rhi::TextureDesc desc_{};
    rhi::TextureMemoryRequirements requirements_{};
    std::vector<Slot> slots_;
    std::size_t cursor_ = 0;
    std::size_t activeSlot_ = kNoActiveSlot;
};

} // namespace black
