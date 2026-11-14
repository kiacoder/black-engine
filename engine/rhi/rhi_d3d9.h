#pragma once

// Direct3D 9 backend constructor hook (implementation detail of the RHI
// factory). Not part of the public engine API. The ancient Minimal tier:
// indexed triangles and present, nothing more (normative registry).

#include "rhi_device.h"

#include <memory>
#include <string>

namespace black::rhi {

// Creates and initializes a Direct3D 9 device. gpuHint flows through
// DeviceDesc (v1.4); the Direct3D generation comes from
// DeviceDesc::direct3DGeneration (v1.5). outError carries the backend's own
// diagnostic when creation fails.
std::unique_ptr<IDevice> CreateD3D9Device(const DeviceDesc& desc, std::string& outError);

} // namespace black::rhi
