#pragma once

// Direct3D 11 backend constructor hook (implementation detail of the RHI
// factory). Not part of the public engine API. The fallback tier: the same
// Api::Direct3D family at generation {11,0} — Modern, or Advanced at 11.1+,
// Classic at feature level 10_x (reported from the feature level actually
// obtained, never claimed).

#include "rhi_device.h"

#include <memory>
#include <string>

namespace black::rhi {

// Internal cache allocation diagnostic, used by native regression tests.
namespace detail {
std::uint64_t D3D11BackBufferViewCreationCount(const IDevice& device) noexcept;
}

// Creates and initializes a Direct3D 11 device. gpuHint flows through
// DeviceDesc (v1.4); the Direct3D generation comes from
// DeviceDesc::direct3DGeneration (v1.5). outError carries the backend's own
// diagnostic when creation fails.
std::unique_ptr<IDevice> CreateD3D11Device(const DeviceDesc& desc, std::string& outError);

} // namespace black::rhi
