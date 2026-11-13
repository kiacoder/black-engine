#include "rhi_device.h"

#include "rhi_capabilities.h"

namespace black::rhi {

// No backend is migrated behind the frozen contract yet (honesty rule). The
// verified D3D12 renderer becomes backend #1 in the next increment; each
// family then fills this factory in one at a time, verified per backend.
std::unique_ptr<IDevice> CreateDevice(Api, const DeviceDesc&, std::string& outError) {
    outError = "backend not yet migrated behind the RHI contract";
    return nullptr;
}

std::vector<BackendInfo> CompiledBackends() {
    return {}; // becomes truthful as backends are migrated
}

} // namespace black::rhi
