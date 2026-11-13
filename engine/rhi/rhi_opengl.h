#pragma once

// OpenGL backend constructor hook (implementation detail of the RHI factory).
// Not part of the public engine API.

#include "rhi_device.h"

#include <memory>
#include <string>

namespace black::rhi {

// Creates and initializes an OpenGL device (WGL context bootstrap happens on
// the target window — GL's swap chain IS the window surface). Returns null
// and fills outError on any failure.
std::unique_ptr<IDevice> CreateOpenGLDevice(const DeviceDesc& desc, std::string& outError);

} // namespace black::rhi
