#pragma once

// WebGL 1.0 backend constructor hook (implementation detail of the RHI
// factory). Compiled ONLY in the WASM target (BLACK_RHI_WEBGL1_ONLY). The
// Minimal tier: indexed triangles and present — no VAO, no UBO, no uint
// indices, ESSL 100 shaders (normative registry).

#include "rhi_device.h"

#include <memory>
#include <string>

namespace black::rhi {

std::unique_ptr<IDevice> CreateWebGL1Device(const DeviceDesc& desc, std::string& outError);
// Harness-only real pixel regression on the current borrowed context.
int VerifyWebGL1BufferUpdates(const DeviceDesc& desc);

} // namespace black::rhi
