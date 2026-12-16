#include "rhi_device.h"

#include "rhi/rhi_capabilities.h"
#if defined(BLACK_RHI_WEBGPU_ONLY)
#include "rhi/rhi_webgpu.h"
#elif defined(BLACK_RHI_WEBGL1_ONLY)
#include "rhi/rhi_webgl1.h"
#elif defined(BLACK_RHI_WEBGL_ONLY)
#include "rhi/rhi_webgl.h"
#else
#include "rhi/rhi_d3d9.h"
#include "rhi/rhi_d3d11.h"
#include "rhi/rhi_d3d12.h"
#include "rhi/rhi_opengl.h"
#include "rhi/rhi_vulkan.h"
#endif

namespace black::rhi {

// Dispatch only to compiled implementations; unsupported generations fail explicitly.
std::unique_ptr<IDevice> CreateDevice(Api api, const DeviceDesc& desc, std::string& outError) {
#if defined(BLACK_RHI_WEBGPU_ONLY)
    if (api == Api::WebGPU) return CreateWebGPUDevice(desc, outError);
    outError = "backend not compiled into the WASM target: " + std::string(NameOf(api));
    return nullptr;
#elif defined(BLACK_RHI_WEBGL1_ONLY)
    if (api == Api::WebGL) return CreateWebGL1Device(desc, outError);
    outError = "backend not compiled into the WASM target: " + std::string(NameOf(api));
    return nullptr;
#elif defined(BLACK_RHI_WEBGL_ONLY)
    if (api == Api::WebGL) return CreateWebGLDevice(desc, outError);
    outError = "backend not compiled into the WASM target: " + std::string(NameOf(api));
    return nullptr;
#else
    if (api == Api::WebGL) {
        outError = "WebGL backend is compiled only in the WASM target (tools/browser/build_wasm.ps1)";
        return nullptr;
    }
    if (api == Api::WebGPU) {
        outError = "WebGPU backend is compiled only in the WASM target (tools/browser/build_wasm_webgpu.ps1)";
        return nullptr;
    }
    if (api == Api::Direct3D) {
        // Generation dispatch (v1.5): explicit selection, never silent
        // fallback — each backend reports its own failure reason.
        if (desc.direct3DGeneration.major == 11) return CreateD3D11Device(desc, outError);
        if (desc.direct3DGeneration.major == 9) return CreateD3D9Device(desc, outError);
        // The backend reports its own failure reason (adapter hint, feature
        // level, driver) — the factory no longer invents a generic message.
        if (desc.direct3DGeneration.major == 12) return CreateD3D12Device(desc, outError);
        outError = "Direct3D generation not implemented: " +
            std::to_string(desc.direct3DGeneration.major);
        return nullptr;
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
#endif
}

std::vector<BackendInfo> CompiledBackends() {
    // Shipping truth: only the migrated backends are listed.
    std::vector<BackendInfo> compiled;
    for (const BackendInfo& backend : AllBackends()) {
#if defined(BLACK_RHI_WEBGPU_ONLY)
        if (backend.api == Api::WebGPU) compiled.push_back(backend);
#elif defined(BLACK_RHI_WEBGL1_ONLY)
        if (backend.api == Api::WebGL) compiled.push_back(backend);
#elif defined(BLACK_RHI_WEBGL_ONLY)
        if (backend.api == Api::WebGL) compiled.push_back(backend);
#else
        if (backend.api == Api::Direct3D || backend.api == Api::Vulkan || backend.api == Api::OpenGL)
            compiled.push_back(backend);
#endif
    }
    return compiled;
}

} // namespace black::rhi
