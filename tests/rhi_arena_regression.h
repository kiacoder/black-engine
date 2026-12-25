#pragma once

#include "rhi/rhi_device.h"
#include "rhi/rhi_arena_allocator.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <array>
#include <iostream>

namespace rhi_arena_test {
using namespace black::rhi;

// Direct CPU test of the exact native allocator, no GPU or timing assumptions.
inline bool VerifyPolicy() {
    ArenaAllocator a;
    auto first = a.Reserve(1024, 4096, 0);
    if (!first || first.offset != 0) return false;
    a.Rollback(first);
    for (std::uint64_t offset = 0; offset < 4096; offset += 1024) {
        auto r = a.Reserve(1024, 4096, 0);
        if (!r || r.offset != offset) return false;
        a.Commit(r);
    }
    a.Free(1024, 1024);
    a.TagPending(3);
    a.Free(2048, 1024);
    if (a.Reserve(2048, 4096, 3)) return false;
    a.TagPending(5);
    if (a.Reserve(2048, 4096, 4)) return false;
    auto split = a.Reserve(1536, 4096, 5);
    if (!split || split.offset != 1024) return false;
    a.Rollback(split);
    split = a.Reserve(1536, 4096, 5);
    if (!split || split.offset != 1024) return false;
    a.Commit(split);
    auto tail = a.Reserve(512, 4096, 5);
    if (!tail || tail.offset != 2560) return false;
    a.Commit(tail);
    a.Free(1024, 1536);
    a.Free(2560, 512);
    a.TagPending(6);
    auto whole = a.Reserve(2048, 4096, 6);
    if (!whole || whole.offset != 1024) return false;
    a.Rollback(whole); // exact-fit rollback is allocation-free
    whole = a.Reserve(2048, 4096, 6);
    if (!whole || whole.offset != 1024) return false;
    a.Commit(whole);
    return !a.Reserve(256, 4096, 6);
}

// Native test uses the same public CreateBuffer/Destroy/Begin/Submit path as
// the renderer and caps the logical arena at one 4 KiB test slab.
inline bool VerifyNative(IDevice& device) {
    auto verify = [&](bool ok, const char* message) {
        if (!ok) std::cerr << "Arena FAIL: " << message << " | " << device.LastError() << '\n';
        return ok;
    };
    struct EnvCleanup {
        ~EnvCleanup() {
            SetEnvironmentVariableA("BLACK_ENGINE_TEST_ARENA_SMALL", nullptr);
            SetEnvironmentVariableA("BLACK_ENGINE_TEST_ARENA_UPLOAD_FAIL", nullptr);
        }
    } cleanup;
    if (!SetEnvironmentVariableA("BLACK_ENGINE_TEST_ARENA_SMALL", "1")) return false;
    std::array<std::uint32_t, 256> data{};
    data[0] = 0x1234abcdu;
    auto alloc = [&](std::uint64_t bytes, const void* initial = nullptr) {
        BufferDesc desc{};
        desc.sizeBytes = bytes;
        desc.usage = static_cast<std::uint16_t>(BufferUsage::CopySource) |
                     static_cast<std::uint16_t>(BufferUsage::CopyDestination);
        desc.residency = MemoryResidency::DeviceLocal;
        desc.initialData = initial;
        return device.CreateBuffer(desc);
    };
    auto refusedUpload = [&]() {
        if (!SetEnvironmentVariableA("BLACK_ENGINE_TEST_ARENA_UPLOAD_FAIL", "1")) return false;
        const auto failed = alloc(1024, data.data());
        SetEnvironmentVariableA("BLACK_ENGINE_TEST_ARENA_UPLOAD_FAIL", nullptr);
        return !failed && device.LastError().find("injected arena upload refusal") != std::string::npos;
    };
    auto finish = [&](CommandListHandle command) {
        if (!command) return false;
        device.EndCommandList(command);
        const auto serial = device.Submit(command);
        return serial && device.WaitForValue(serial);
    };
    if (!verify(refusedUpload(), "bump reservation rollback")) return false;
    const std::uint32_t baseValue = data[0];
    auto a = alloc(1024, data.data()), b = alloc(1024), c = alloc(1024), d = alloc(1024);
    if (!verify(a && b && c && d && !alloc(256), "four ranges fill one slab")) return false;
    device.Destroy(b); device.Destroy(c);
    if (!verify(!alloc(256) && finish(device.BeginCommandList()),
                "pending ranges cannot be reused until submission completes")) return false;
    if (!verify(refusedUpload(), "free-block reservation rollback")) return false;
    b = alloc(1536); c = alloc(512);
    if (!verify(b && c && !alloc(256), "adjacent proven ranges coalesce and split remainder survives")) return false;
    device.Destroy(b); device.Destroy(c);
    if (!verify(finish(device.BeginCommandList()), "split ranges retired")) return false;
    b = alloc(2048);
    if (!verify(b && !alloc(256), "split ranges coalesce again")) return false;
    device.Destroy(b);
    if (!verify(finish(device.BeginCommandList()), "merged range retired")) return false;

    // A copy queued after Begin references the freed allocation until a later
    // real submission records and executes it. Abort must not tag the range.
    auto open = device.BeginCommandList();
    b = alloc(1024, data.data());
    c = alloc(1024);
    if (!verify(open && b && c, "late queued upload occupies remaining arena")) return false;
    device.Destroy(b);
    if (!verify(finish(open) && !alloc(256), "late queued destination not reused after earlier submit")) return false;
    auto abandoned = device.BeginCommandList();
    if (!verify(abandoned && device.AbortCommandList(abandoned) && !alloc(256),
                "aborted copy remains queued and destination stays protected")) return false;
    if (!verify(finish(device.BeginCommandList()), "actual late copy submitted")) return false;
    data[0] = 0x5678fedcu;
    b = alloc(1024, data.data());
    if (!verify(b && !alloc(256), "completed late destination can be reused")) return false;
    BufferDesc readDesc{};
    readDesc.sizeBytes = 4;
    readDesc.usage = static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    readDesc.residency = MemoryResidency::Readback;
    const auto readback = device.CreateBuffer(readDesc);
    const auto command = device.BeginCommandList();
    if (!verify(readback && command &&
                device.TransitionBuffer(command, b, BufferState::CopySource) &&
                device.TransitionBuffer(command, readback, BufferState::CopyDestination) &&
                device.CopyBuffer(command, b, 0, readback, 0, 4) &&
                device.TransitionBuffer(command, readback, BufferState::HostRead) &&
                finish(command), "replacement upload and copy complete")) return false;
    std::uint32_t value = 0;
    auto readExpected = [&](std::uint32_t expected, const char* message) {
        const bool ok = device.ReadBuffer(readback, 0, &value, sizeof(value));
        if (!ok || value != expected)
            std::cerr << "Arena readback expected 0x" << std::hex << expected
                      << " actual 0x" << value << std::dec << '\n';
        return verify(ok && value == expected, message);
    };
    if (!readExpected(data[0], "actual reused-range readback has replacement bytes")) return false;

    // Exercise the nonzero destination base as well, and ensure the first
    // logical allocation at slab offset zero was not overwritten.
    const std::uint32_t destinationValue = 0xa5bcde19u;
    BufferDesc hostDesc{};
    hostDesc.sizeBytes = sizeof(destinationValue);
    hostDesc.usage = static_cast<std::uint16_t>(BufferUsage::CopySource);
    hostDesc.residency = MemoryResidency::HostVisible;
    hostDesc.initialData = &destinationValue;
    const auto host = device.CreateBuffer(hostDesc);
    const auto destinationCopy = device.BeginCommandList();
    if (!verify(host && destinationCopy &&
                device.TransitionBuffer(destinationCopy, host, BufferState::CopySource) &&
                device.TransitionBuffer(destinationCopy, c, BufferState::CopyDestination) &&
                device.CopyBuffer(destinationCopy, host, 0, c, 0, 4) &&
                device.TransitionBuffer(destinationCopy, c, BufferState::CopySource) &&
                device.TransitionBuffer(destinationCopy, readback, BufferState::CopyDestination) &&
                device.CopyBuffer(destinationCopy, c, 0, readback, 0, 4) &&
                device.TransitionBuffer(destinationCopy, readback, BufferState::HostRead) &&
                finish(destinationCopy), "nonzero arena destination copy and readback complete")) return false;
    if (!readExpected(destinationValue, "nonzero arena destination has copied bytes")) return false;
    const auto baseCopy = device.BeginCommandList();
    if (!verify(baseCopy &&
                device.TransitionBuffer(baseCopy, a, BufferState::CopySource) &&
                device.TransitionBuffer(baseCopy, readback, BufferState::CopyDestination) &&
                device.CopyBuffer(baseCopy, a, 0, readback, 0, 4) &&
                device.TransitionBuffer(baseCopy, readback, BufferState::HostRead) &&
                finish(baseCopy), "base neighbor copy complete")) return false;
    if (!readExpected(baseValue, "base allocation remains unchanged")) return false;
    device.Destroy(host);
    device.Destroy(readback); device.Destroy(a); device.Destroy(b);
    device.Destroy(c); device.Destroy(d);
    return true;
}
} // namespace rhi_arena_test
