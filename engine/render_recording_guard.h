#pragma once
#include "rhi/rhi_device.h"

namespace black::render {
// Every successful Begin owns an unsubmitted encoder until its queue
// serial is proven. Early exits discard, never execute partial commands.
// Main-render CPU caches may have been mutated, so conservatively require
// renderer recreation on an aborted main frame, even when RHI recovered.
struct RecordingGuardV1 {
    rhi::IDevice* device;
    rhi::CommandListHandle command;
    bool& recoveryRequired;
    bool fullFrame = false;
    void Submitted(std::uint64_t serial) noexcept {
        if (serial != 0) command = {};
    }
    bool AbortNow() noexcept {
        if (!command) return true;
        const auto abandoned = command;
        command = {};
        bool recovered = false;
        try { recovered = device && device->AbortCommandList(abandoned); }
        catch (...) { recovered = false; }
        if (!recovered || fullFrame) recoveryRequired = true;
        return recovered;
    }
    ~RecordingGuardV1() { (void)AbortNow(); }
};
} // namespace black::render
