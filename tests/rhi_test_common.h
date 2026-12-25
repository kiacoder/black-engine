#pragma once

// Shared helpers for the native backend test suites (verification hardening,
// contract v1.4): hidden-window creation, the reference triangle, and the
// pixel-readback assertions that prove rendering produced actual pixels —
// "execution + sync" was never pixel truth.

#include "rhi/rhi_device.h"
#include "transient_texture_allocator.h"
#include "frame_graph.h"

#include <windows.h>

#include <cstdint>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <string>
#include <string_view>
#include <chrono>
#include <iostream>
#include <vector>

namespace rhi_test {

// Select one independently timed phase without skipping assertions within it.
// The no-argument executable remains the complete ordered compatibility suite.
inline std::string_view ParseShard(std::string_view arg) {
    constexpr std::string_view prefix = "--shard=";
    if (!arg.starts_with(prefix)) return {};
    arg.remove_prefix(prefix.size());
    for (const auto name : {"surface", "sampling", "environment", "material", "compute", "lifecycle"})
        if (arg == name) return arg;
    return {};
}

class PhaseTimer {
public:
    PhaseTimer(const char* name, const int& failures)
        : name_(name), failures_(failures), before_(failures), start_(std::chrono::steady_clock::now()) {
        std::cout << "[rhi-phase] begin " << name_ << std::endl;
    }
    ~PhaseTimer() {
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start_).count();
        std::cout << "[rhi-phase] end " << name_ << " duration_ms=" << ms
                  << " failures=" << failures_ - before_ << std::endl;
    }
    PhaseTimer(const PhaseTimer&) = delete;
    PhaseTimer& operator=(const PhaseTimer&) = delete;
private:
    const char* name_;
    const int& failures_;
    int before_;
    std::chrono::steady_clock::time_point start_;
};

// The reference triangle: NDC coordinates, top-left-origin pixel mapping
// shared by D3D12/Vulkan viewports and by the GL readback (rows flipped to
// top-left at read time). Centroid color = average of the three vertex
// colors — exact under perspective-correct interpolation at equal weights.
struct ReferenceTriangle {
    struct Vertex {
        float position[3];
        float color[3];
    };
    static constexpr Vertex vertices[3] = {
        {{0.0f, 0.6f, 0.0f}, {1.0f, 0.2f, 0.1f}},
        {{0.6f, -0.4f, 0.0f}, {0.1f, 0.8f, 0.3f}},
        {{-0.6f, -0.4f, 0.0f}, {0.2f, 0.4f, 1.0f}},
    };
    static constexpr float clearColor[4] = {0.02f, 0.03f, 0.05f, 1.0f};

    static constexpr float kCentroidNdcX = 0.0f; // (0 + 0.6 - 0.6) / 3
    static constexpr float kCentroidNdcY = -0.0666667f; // (0.6 - 0.4 - 0.4) / 3
    static constexpr int kCentroidRgb[3] = {110, 119, 119}; // (0.4333, 0.4667, 0.4667) * 255
    static constexpr int kClearRgb[3] = {5, 8, 13}; // (0.02, 0.03, 0.05) * 255

    // NDC -> top-left-origin pixel coordinates at the given surface size.
    static void CentroidPixel(std::uint32_t width, std::uint32_t height, bool flipY,
                              std::uint32_t& outX, std::uint32_t& outY) {
        outX = static_cast<std::uint32_t>((kCentroidNdcX * 0.5f + 0.5f) * static_cast<float>(width));
        const float ndcRow = flipY ? (1.0f - (kCentroidNdcY * 0.5f + 0.5f))
                                   : (kCentroidNdcY * 0.5f + 0.5f);
        outY = static_cast<std::uint32_t>(ndcRow * static_cast<float>(height));
    }
};

inline HWND CreateHiddenWindow(const wchar_t* className) {
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = className;
    if (!RegisterClassExW(&wc)) return nullptr;
    return CreateWindowExW(0, wc.lpszClassName, L"Black Engine RHI Test", WS_OVERLAPPEDWINDOW,
                           0, 0, 640, 480, nullptr, nullptr, wc.hInstance, nullptr);
}

// Reads one pixel through the contract's verification readback (must be
// called between Submit's fence wait and Present where the backend demands
// it) and asserts two falsifiable facts: the triangle centroid shows the
// interpolated vertex color, and a far corner shows the clear color.
inline bool CheckRenderedPixels(black::rhi::IDevice& device, black::rhi::SwapChainHandle swapChain,
                                std::uint32_t width, std::uint32_t height, bool flipY,
                                std::string& report) {
    bool ok = true;
    std::uint32_t cx = 0;
    std::uint32_t cy = 0;
    // Framebuffer row order: D3D12/GL viewports flip the NDC y (top-left
    // origin); Vulkan clip space is already y-down (direct mapping).
    ReferenceTriangle::CentroidPixel(width, height, flipY, cx, cy);
    const auto readPixel = [&](std::uint32_t x, std::uint32_t y, int outRgb[3]) {
        std::vector<std::uint8_t> rgba;
        if (!device.ReadSwapChainPixels(swapChain, x, y, 1, 1, rgba) || rgba.size() < 3) {
            report += "readback failed: " + device.LastError();
            return false;
        }
        outRgb[0] = rgba[0];
        outRgb[1] = rgba[1];
        outRgb[2] = rgba[2];
        return true;
    };
    int centroid[3] = {0, 0, 0};
    if (!readPixel(cx, cy, centroid)) return false;
    int centroidDelta = 0;
    for (int channel = 0; channel < 3; ++channel)
        centroidDelta += std::abs(centroid[channel] - ReferenceTriangle::kCentroidRgb[channel]);
    if (centroidDelta > 48) {
        report += "centroid pixel(" + std::to_string(cx) + "," + std::to_string(cy) + ")=" +
                  std::to_string(centroid[0]) + "," + std::to_string(centroid[1]) + "," +
                  std::to_string(centroid[2]) + " expected ~" +
                  std::to_string(ReferenceTriangle::kCentroidRgb[0]) + "," +
                  std::to_string(ReferenceTriangle::kCentroidRgb[1]) + "," +
                  std::to_string(ReferenceTriangle::kCentroidRgb[2]);
        ok = false;
    }
    int corner[3] = {0, 0, 0};
    if (!readPixel(4, 4, corner)) return false;
    int cornerDelta = 0;
    for (int channel = 0; channel < 3; ++channel)
        cornerDelta += std::abs(corner[channel] - ReferenceTriangle::kClearRgb[channel]);
    if (cornerDelta > 9) {
        report += "corner pixel=" + std::to_string(corner[0]) + "," + std::to_string(corner[1]) + "," +
                  std::to_string(corner[2]) + " expected ~" +
                  std::to_string(ReferenceTriangle::kClearRgb[0]) + "," +
                  std::to_string(ReferenceTriangle::kClearRgb[1]) + "," +
                  std::to_string(ReferenceTriangle::kClearRgb[2]);
        ok = false;
    }
    if (ok) {
        report += "pixel(" + std::to_string(cx) + "," + std::to_string(cy) + ")=" +
                  std::to_string(centroid[0]) + "," + std::to_string(centroid[1]) + "," +
                  std::to_string(centroid[2]) + " corner=" +
                  std::to_string(corner[0]) + "," + std::to_string(corner[1]) + "," +
                  std::to_string(corner[2]);
    }
    return ok;
}

inline bool CheckDepthTextureCopyToBuffer(
    black::rhi::IDevice& device,
    black::rhi::TextureHandle color,
    black::rhi::TextureHandle depth,
    black::rhi::PipelineHandle pipeline,
    black::rhi::BufferHandle vertexBuffer,
    black::rhi::BufferHandle indexBuffer,
    std::uint32_t width,
    std::uint32_t height,
    std::string& report) {
    using namespace black::rhi;
    if (!color || !depth || !pipeline || !vertexBuffer || !indexBuffer ||
        !width || !height) {
        report = "invalid depth-copy fixture";
        return false;
    }

    const std::uint32_t rowPitch =
        static_cast<std::uint32_t>(((static_cast<std::uint64_t>(width) * 4u + 255u) / 256u) * 256u);
    const std::uint64_t bytes =
        static_cast<std::uint64_t>(rowPitch) * height;
    BufferDesc readbackDesc;
    readbackDesc.sizeBytes = bytes;
    readbackDesc.usage =
        static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    readbackDesc.residency = MemoryResidency::Readback;
    const BufferHandle readback = device.CreateBuffer(readbackDesc);
    if (!readback) {
        report = "depth readback buffer creation failed: " + device.LastError();
        return false;
    }

    bool ok = true;
    const float identity[16] = {
        1.0f, 0, 0, 0,  0, 1.0f, 0, 0,
        0, 0, 1.0f, 0,  0, 0, 0, 1.0f};
    const CommandListHandle command = device.BeginCommandList();
    ok = static_cast<bool>(command);
    if (ok) ok = device.TransitionTexture(command, color, TextureState::ColorAttachment);
    if (ok) ok = device.TransitionTexture(command, depth, TextureState::DepthAttachment);
    if (ok) ok = device.BeginTextureRenderPass(
        command, color, depth, ReferenceTriangle::clearColor);
    if (ok) {
        device.SetViewport(command, width, height);
        device.SetPipeline(command, pipeline);
        device.SetPushConstants(command, identity, sizeof(identity));
        device.BindVertexBuffer(command, vertexBuffer, sizeof(ReferenceTriangle::Vertex));
        device.BindIndexBuffer(command, indexBuffer);
        device.DrawIndexed(command, 3);
        device.EndRenderPass(command);
        ok = device.TransitionTexture(command, depth, TextureState::CopySource);
    }
    if (ok) ok = device.TransitionBuffer(
        command, readback, BufferState::CopyDestination);
    if (ok) ok = device.CopyTextureToBuffer(
        command, depth, readback, 0u, rowPitch);
    if (ok) ok = device.TransitionBuffer(
        command, readback, BufferState::HostRead);
    if (command) {
        device.EndCommandList(command);
        const std::uint64_t fence = ok ? device.Submit(command) : 0u;
        ok = fence != 0u && device.WaitForValue(fence);
    }

    std::vector<std::uint8_t> raw;
    if (ok) {
        try {
            raw.resize(static_cast<std::size_t>(bytes));
        } catch (...) {
            ok = false;
        }
    }
    if (ok)
        ok = device.ReadBuffer(readback, 0u, raw.data(), bytes);

    std::uint64_t written = 0u;
    std::uint64_t clear = 0u;
    if (ok) {
        for (std::uint32_t y = 0; y < height; ++y) {
            const auto* row = raw.data() +
                static_cast<std::size_t>(y) * rowPitch;
            for (std::uint32_t x = 0; x < width; ++x) {
                float depthValue = 1.0f;
                std::memcpy(&depthValue, row + x * sizeof(float),
                            sizeof(float));
                if (!std::isfinite(depthValue) ||
                    depthValue < 0.0f || depthValue > 1.0f) {
                    ok = false;
                    break;
                }
                if (depthValue < 0.999f) ++written;
                if (std::fabs(depthValue - 1.0f) <= 1.0e-6f) ++clear;
            }
            if (!ok) break;
        }
        ok = ok && written > 0u && clear > 0u;
    }

    report = "rowPitch=" + std::to_string(rowPitch) +
             " written=" + std::to_string(written) +
             " clear=" + std::to_string(clear);
    if (!ok && !device.LastError().empty())
        report += " error=" + device.LastError();
    device.Destroy(readback);
    return ok;
}

inline bool CheckGpuTimestamps(black::rhi::IDevice& device, std::string& report) {
    if (!device.SupportsGpuTimestamps()) {
        report = "backend does not expose native GPU timestamp queries";
        return false;
    }
    const std::uint64_t orderedSignal = device.Signal();
    if (!orderedSignal || !device.WaitForValue(orderedSignal)) {
        report = "queue-ordered wait before timestamp harvest failed: " + device.LastError();
        return false;
    }
    const std::uint64_t nanoseconds = device.LastGpuTimeNanoseconds();
    const std::uint64_t serial = device.LastGpuTimestampSerial();
    if (!nanoseconds || !serial || serial > orderedSignal) {
        report = "no completed nonzero timestamp pair was harvested (ns=" +
                 std::to_string(nanoseconds) + ", serial=" + std::to_string(serial) + ")";
        return false;
    }
    report = std::to_string(nanoseconds) + " ns at submission serial " + std::to_string(serial);
    return true;
}

// Direct allocator regression: three distinct frame slots, native size
// accounting, fence-protected wraparound reuse, resize/reinitialize, and
// deterministic cleanup after a failed initialization.
inline bool CheckTransientTextureAllocator(
    black::rhi::IDevice& device, std::uint32_t width, std::uint32_t height,
    std::string& report) {
    using namespace black::rhi;
    black::TransientTextureAllocator allocator;
    TextureDesc desc;
    desc.width = width;
    desc.height = height;
    desc.format = TextureFormat::RGBA8_Unorm;
    desc.usage = static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
                 static_cast<std::uint16_t>(TextureUsage::CopySource);
    TextureMemoryRequirements requirements{};
    if (!device.GetTextureMemoryRequirements(desc, requirements)) {
        report = "allocator requirements failed: " + device.LastError();
        return false;
    }
    std::string error;
    if (!allocator.Initialize(device, desc, 3, error)) {
        report = "three-slot native heap initialization failed: " + error;
        return false;
    }
    if (allocator.SlotCount() != 3 ||
        allocator.PerTextureBytes() != requirements.sizeBytes ||
        allocator.AllocatedBytes() != requirements.sizeBytes * 3) {
        report = "three-slot native allocation accounting mismatch";
        allocator.Reset();
        return false;
    }
    TextureHandle first{}, second{}, third{}, wrapped{};
    if (!allocator.Acquire(first, error) || first == second || first == third) {
        report = "first slot acquire failed: " + error;
        allocator.Reset();
        return false;
    }
    // A caller can recover a known unsubmitted lease explicitly. Rejected
    // submissions and mismatched cancellation never release a live lease.
    TextureHandle attempted{};
    if (allocator.MarkSubmitted(first, 0) || allocator.MarkSubmitted({}, 1) ||
        allocator.CancelAcquire({}) || allocator.Acquire(attempted, error) ||
        !allocator.CancelAcquire(first) || !allocator.Acquire(first, error)) {
        report = "unsubmitted lease rejection/cancellation recovery failed";
        allocator.Reset();
        return false;
    }
    const std::uint64_t firstFence = device.Signal();
    if (!allocator.MarkSubmitted(first, firstFence) ||
        !allocator.Acquire(second, error) || second == first) {
        report = "second slot acquire failed: " + error;
        allocator.Reset();
        return false;
    }
    const std::uint64_t secondFence = device.Signal();
    if (!allocator.MarkSubmitted(second, secondFence) ||
        !allocator.Acquire(third, error) || third == first || third == second) {
        report = "third slot acquire failed: " + error;
        allocator.Reset();
        return false;
    }
    const std::uint64_t thirdFence = device.Signal();
    if (!allocator.MarkSubmitted(third, thirdFence) ||
        !allocator.Acquire(wrapped, error) || wrapped != first ||
        device.CompletedValue() < firstFence) {
        report = "ring wrap did not wait for the first slot fence: " + error;
        allocator.Reset();
        return false;
    }
    if (allocator.MarkSubmitted(wrapped, firstFence) || !allocator.CancelAcquire(wrapped)) {
        report = "stale submission fence must not release a lease";
        allocator.Reset();
        return false;
    }
    allocator.Reset();
    if (allocator.SlotCount() != 0 || allocator.AllocatedBytes() != 0) {
        report = "allocator Reset did not clear all slots/accounting";
        return false;
    }

    error.clear();
    desc.width = width * 2;
    desc.height = height * 2;
    if (!allocator.Initialize(device, desc, 3, error) ||
        allocator.PerTextureBytes() <= requirements.sizeBytes) {
        report = "allocator resize/reinitialize failed: " + error;
        allocator.Reset();
        return false;
    }
    allocator.Reset();
    desc.width = 0;
    if (allocator.Initialize(device, desc, 3, error) ||
        allocator.SlotCount() != 0 || allocator.AllocatedBytes() != 0) {
        report = "invalid initialization did not fail cleanly";
        allocator.Reset();
        return false;
    }
    report = "3 slots; " + std::to_string(requirements.sizeBytes) +
             " bytes/slot; lease rejection/recovery; fence-protected wrap; resize; failed-init cleanup PASS";
    return true;
}

// Creates two distinct native images at the same heap offset, renders into
// the first, performs the backend alias handoff, renders into the second, and
// verifies the resulting pixels. This proves physical memory sharing plus the
// required native alias barrier; a CPU-only alias-slot plan cannot pass it.
inline bool CheckPhysicalTextureAliasing(
    black::rhi::IDevice& device, black::rhi::SwapChainHandle swapChain,
    black::rhi::TextureHandle depth, black::rhi::PipelineHandle pipeline,
    black::rhi::BufferHandle vertexBuffer, black::rhi::BufferHandle indexBuffer,
    std::uint32_t width, std::uint32_t height, bool flipY, std::string& report) {
    using namespace black;
    using namespace black::rhi;
    TextureDesc desc;
    desc.width = width;
    desc.height = height;
    desc.format = TextureFormat::RGBA8_Unorm;
    desc.usage = static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
                 static_cast<std::uint16_t>(TextureUsage::CopySource);
    TextureMemoryRequirements requirements{};
    if (!device.GetTextureMemoryRequirements(desc, requirements) ||
        !requirements.sizeBytes || !requirements.alignmentBytes ||
        requirements.dedicatedAllocationRequired) {
        report = "alias requirements unavailable: " + device.LastError();
        return false;
    }
    TextureHeapDesc heapDesc{requirements.sizeBytes, requirements.alignmentBytes,
                             requirements.memoryTypeBits};
    const TextureHeapHandle heap = device.CreateTextureHeap(heapDesc);
    if (!heap) {
        report = "shared texture heap creation failed: " + device.LastError();
        return false;
    }
    const TextureHandle first = device.CreatePlacedTexture(desc, heap, 0);
    const TextureHandle second = device.CreatePlacedTexture(desc, heap, 0);
    if (!first || !second) {
        report = "placed texture creation failed: " + device.LastError();
        if (first) device.Destroy(first);
        if (second) device.Destroy(second);
        device.Destroy(heap);
        return false;
    }

    // Compile two non-overlapping lifetimes and let FrameGraphExecution issue
    // both the native alias barrier and the new occupant's first-use transition.
    FrameGraph graph;
    FrameGraphResourceDesc resourceDesc;
    resourceDesc.texture = desc;
    const FrameGraphResource a = graph.CreateResource("alias-a", resourceDesc);
    const FrameGraphResource b = graph.CreateResource("alias-b", resourceDesc);
    const FrameGraphPass writeA = graph.AddPass("write-a", {{a, FrameGraphUsage::ColorAttachmentWrite}});
    const FrameGraphPass readA = graph.AddPass("read-a", {{a, FrameGraphUsage::CopySource}}, {writeA});
    const FrameGraphPass writeB = graph.AddPass("write-b", {{b, FrameGraphUsage::ColorAttachmentWrite}}, {readA});
    const FrameGraphPass readB = graph.AddPass("read-b", {{b, FrameGraphUsage::CopySource}}, {writeB});
    CompiledFrameGraph compiled;
    std::string graphError;
    if (!a || !b || !writeA || !readA || !writeB || !readB ||
        !graph.Compile(compiled, graphError) ||
        compiled.resources[a.index].aliasSlot != compiled.resources[b.index].aliasSlot) {
        report = "alias lifetime graph failed to compile: " + graphError;
        device.Destroy(first);
        device.Destroy(second);
        device.Destroy(heap);
        return false;
    }

    const float identity[16] = {
        1.0f, 0, 0, 0,  0, 1.0f, 0, 0,
        0, 0, 1.0f, 0,  0, 0, 0, 1.0f};
    const CommandListHandle command = device.BeginCommandList();
    bool ok = static_cast<bool>(command);
    if (!ok) report = "BeginCommandList failed: " + device.LastError();
    if (ok) ok = device.BeginGpuTimestamp(command);
    if (ok) ok = device.TransitionTexture(command, depth, TextureState::DepthAttachment);
    std::vector<TextureHandle> graphResources(graph.ResourceCount());
    graphResources[a.index] = first;
    graphResources[b.index] = second;
    FrameGraphExecution execution(device, command, compiled, std::move(graphResources));
    const auto draw = [&](TextureHandle target, FrameGraphPass pass) {
        if (!execution.BeginPass(pass, graphError)) return false;
        if (!device.BeginTextureRenderPass(command, target, depth, ReferenceTriangle::clearColor))
            return false;
        device.SetViewport(command, width, height);
        device.SetPipeline(command, pipeline);
        device.SetPushConstants(command, identity, sizeof(identity));
        device.BindVertexBuffer(command, vertexBuffer, sizeof(ReferenceTriangle::Vertex));
        device.BindIndexBuffer(command, indexBuffer);
        device.DrawIndexed(command, 3);
        device.EndRenderPass(command);
        return execution.EndPass(pass, graphError);
    };
    if (ok) ok = draw(first, writeA);
    if (ok) ok = execution.BeginPass(readA, graphError) && execution.EndPass(readA, graphError);
    if (ok) ok = draw(second, writeB); // compiled alias barrier executes here
    if (ok) ok = execution.BeginPass(readB, graphError);
    if (ok) ok = device.CopyTextureToSwapChain(command, second, swapChain);
    if (ok) ok = execution.EndPass(readB, graphError);
    if (ok) ok = execution.Complete(graphError);
    if (ok) ok = device.EndGpuTimestamp(command);
    if (command) {
        device.EndCommandList(command);
        const std::uint64_t fence = ok ? device.Submit(command) : 0;
        if (!fence || !device.WaitForValue(fence)) {
            ok = false;
            report = "alias graph submission/wait failed: " + device.LastError();
        } else {
            ok = CheckRenderedPixels(device, swapChain, width, height, flipY, report);
            if (!ok) report = "aliased image pixel verification failed: " + report;
            if (!device.Present(swapChain)) {
                ok = false;
                report += " present failed: " + device.LastError();
            }
        }
    }
    device.Destroy(first);
    device.Destroy(second);
    device.Destroy(heap);
    if (!ok && report.empty())
        report = "physical texture aliasing/frame-graph execution failed: " +
                 (graphError.empty() ? device.LastError() : graphError);
    return ok;
}

} // namespace rhi_test
