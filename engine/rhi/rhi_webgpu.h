#pragma once

// WebGPU backend constructor hook (implementation detail of the RHI factory).
// Compiled ONLY in the WASM target (BLACK_RHI_WEBGPU_ONLY). The browser
// platform surface is the first-party C ABI (rhi_webgpu_abi.h) implemented by
// tools/browser/webgpu_shim.js — no Dawn-derived runtime (Article Zero).

#include "rhi_device.h"

#include <memory>
#include <string>

namespace black::rhi {

// Creates a WebGPU (Modern tier, honestly reduced) device behind IDevice.
// The browser owns the canvas/context; the backend addresses the configured
// canvas texture as the swap chain and drives navigator.gpu via the shim.
std::unique_ptr<IDevice> CreateWebGPUDevice(const DeviceDesc& desc, std::string& outError);
// Isolated 64x64 offscreen verification surface on the same browser device.
// Does not configure, resize or take ownership of the normal canvas.
std::unique_ptr<IDevice> CreateWebGPUInstanceProbeDevice(const DeviceDesc& desc, std::string& outError);

} // namespace black::rhi
