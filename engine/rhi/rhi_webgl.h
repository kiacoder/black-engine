#pragma once

// WebGL backend constructor hook (implementation detail of the RHI factory).
// Compiled ONLY in the WASM target (BLACK_RHI_WEBGL_ONLY).

#include "rhi_device.h"

#include <memory>
#include <string>

namespace black::rhi {

// Creates a WebGL 2.0 (GLES 3.0-class) device behind IDevice. The browser
// owns the canvas/context (created by Emscripten from Module.canvas); the
// backend addresses the default framebuffer directly.
std::unique_ptr<IDevice> CreateWebGLDevice(const DeviceDesc& desc, std::string& outError);
// Harness-only real pixel regression on the current borrowed context.
int VerifyWebGL2BufferUpdates(const DeviceDesc& desc);
std::uint32_t WebGL2ExplicitFinishCount() noexcept;

} // namespace black::rhi
