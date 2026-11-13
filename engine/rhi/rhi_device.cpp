#include "rhi_device.h"

#include "rhi/rhi_capabilities.h"
#include "rhi/rhi_d3d12.h"
#include "rhi/rhi_opengl.h"
#include "rhi/rhi_vulkan.h"

namespace black::rhi {

// Backends #1 (Direct3D) and #2 (Vulkan) are migrated; the remaining families
// report their absence honestly until their migration increments.
std::unique_ptr<IDevice> CreateDevice(Api api, const DeviceDesc& desc, std::string& outError) {
    if (api == Api::Direct3D) {
        std::unique_ptr<IDevice> device = CreateD3D12Device();
        if (!device) outError = "Direct3D 12 device creation failed on this machine";
        return device;
    }
    if (api == Api::Vulkan) {
        // The Vulkan backend reports its own detailed failure reason.
        return CreateVulkanDevice(desc, outError);
    }
    if (api == Api::OpenGL) {
        return CreateOpenGLDevice(desc, outError);
    }
    outError = "backend not yet migrated behind the RHI contract: " + std::string(NameOf(api));
    return nullptr;
}

std::vector<BackendInfo> CompiledBackends() {
    // Shipping truth: only the migrated backends are listed.
    std::vector<BackendInfo> compiled;
    for (const BackendInfo& backend : AllBackends()) {
        if (backend.api == Api::Direct3D || backend.api == Api::Vulkan || backend.api == Api::OpenGL)
            compiled.push_back(backend);
    }
    return compiled;
}

} // namespace black::rhi
