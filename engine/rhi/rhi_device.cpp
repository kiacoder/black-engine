#include "rhi_device.h"

#include "rhi/rhi_capabilities.h"
#include "rhi/rhi_d3d12.h"

namespace black::rhi {

// Backend #1 (Direct3D) is migrated behind the frozen contract; the other
// families report their absence honestly until their migration increments.
std::unique_ptr<IDevice> CreateDevice(Api api, const DeviceDesc& desc, std::string& outError) {
    if (api == Api::Direct3D) {
        std::unique_ptr<IDevice> device = CreateD3D12Device();
        if (!device) outError = "Direct3D 12 device creation failed on this machine";
        return device;
    }
    outError = "backend not yet migrated behind the RHI contract: " + std::string(NameOf(api));
    return nullptr;
}

std::vector<BackendInfo> CompiledBackends() {
    // Shipping truth: only the migrated backend is listed.
    std::vector<BackendInfo> compiled;
    for (const BackendInfo& backend : AllBackends()) {
        if (backend.api == Api::Direct3D) compiled.push_back(backend);
    }
    return compiled;
}

} // namespace black::rhi
