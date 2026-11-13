#pragma once

// Direct3D 12 backend constructor hook (implementation detail of the RHI
// factory). Not part of the public engine API.

#include "rhi_device.h"

#include <memory>

namespace black::rhi {

// Creates and initializes a Direct3D 12 device (device, queue, fence, command
// allocators). Returns null on failure; the factory surfaces LastError().
// gpuHint flows through DeviceDesc (v1.4); outError carries the backend's
// own diagnostic when creation fails.
std::unique_ptr<IDevice> CreateD3D12Device(const DeviceDesc& desc, std::string& outError);

} // namespace black::rhi
