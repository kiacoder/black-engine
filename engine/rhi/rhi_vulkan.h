#pragma once

// Vulkan backend constructor hook (implementation detail of the RHI factory).
// Not part of the public engine API.

#include "rhi_device.h"

#include <memory>
#include <string>

namespace black::rhi {

// Creates and initializes a Vulkan 1.3 device (instance, physical device,
// logical device, frame resources). Returns null and fills outError on any
// failure — missing loader, no capable device, no swap-chain support.
std::unique_ptr<IDevice> CreateVulkanDevice(const DeviceDesc& desc, std::string& outError);

} // namespace black::rhi
