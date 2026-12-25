#pragma once

// OpenGL backend constructor hook (implementation detail of the RHI factory).
// Not part of the public engine API.

#include "rhi_device.h"

#include <cstdint>
#include <limits>
#include <memory>
#include <string>

namespace black::rhi {

// Internal bootstrap policy exposed for focused regression tests.
namespace detail {
constexpr bool IsUsableWglAddress(std::uintptr_t address) noexcept {
    return address > 3 && address != (std::numeric_limits<std::uintptr_t>::max)();
}
enum class WglBootstrapProbe { None, LegacyOnly, MissingRequiredProc };
std::unique_ptr<IDevice> CreateOpenGLDeviceForBootstrapTest(
    const DeviceDesc& desc, std::string& outError, WglBootstrapProbe probe);
} // namespace detail

// Creates and initializes an OpenGL device (WGL context bootstrap happens on
// the target window — GL's swap chain IS the window surface). Returns null
// and fills outError on any failure.
std::unique_ptr<IDevice> CreateOpenGLDevice(const DeviceDesc& desc, std::string& outError);

} // namespace black::rhi
