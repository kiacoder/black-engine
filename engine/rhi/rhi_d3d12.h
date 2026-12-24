#pragma once

// Direct3D 12 backend constructor hook (implementation detail of the RHI
// factory). Not part of the public engine API.

#include "rhi_device.h"

#include <memory>

namespace black::rhi {

// Internal scheduling policy for the D3D12 upload ring. A removed device
// cannot prove completion; queued (0) and in-flight spans forbid reuse.
namespace d3d12_detail {
enum class StagingChoice { Refuse, Tail, Wrap, Spill };
template<class Spans>
constexpr StagingChoice ChooseStaging(std::uint64_t capacity,
    std::uint64_t head, std::uint64_t bytes, std::uint64_t completed,
    const Spans& spans) noexcept {
    if (completed == UINT64_MAX || bytes == 0 || head > capacity)
        return StagingChoice::Refuse;
    if (bytes > capacity) return StagingChoice::Spill;
    if (bytes <= capacity - head) return StagingChoice::Tail;
    for (const auto& span : spans)
        if (!span.fence || span.fence > completed)
            return StagingChoice::Spill;
    return StagingChoice::Wrap;
}
} // namespace d3d12_detail

// Creates and initializes a Direct3D 12 device (device, queue, fence, command
// allocators). Returns null on failure; the factory surfaces LastError().
// gpuHint flows through DeviceDesc (v1.4); outError carries the backend's
// own diagnostic when creation fails.
std::unique_ptr<IDevice> CreateD3D12Device(const DeviceDesc& desc, std::string& outError);

} // namespace black::rhi
