#include "rhi/rhi_capabilities.h"
#include "rhi/rhi_device.h"
#include <cstdlib>
#include <iostream>

using namespace black::rhi;

int main() {
    int failures = 0;
    auto check = [&](bool v, const char* m) {
        if (!v) { std::cerr << "FAIL: " << m << '\n'; ++failures; }
    };

    // --- deployment priorities (Director's table, Metal dropped, WebGL added)
    check(Priority(Api::Direct3D) == 1, "Direct3D priority 1");
    check(Priority(Api::Vulkan) == 2, "Vulkan priority 2");
    check(Priority(Api::OpenGL) == 3, "OpenGL priority 3");
    check(Priority(Api::OpenGL_ES) == 4, "OpenGL ES priority 4");
    check(Priority(Api::WebGPU) == 5, "WebGPU priority 5");
    check(Priority(Api::WebGL) == 6, "WebGL priority 6");
    check(AllBackends().size() == 6, "exactly six families registered");
    for (const auto& backend : AllBackends()) {
        check(backend.name.size() > 0 && backend.purpose.size() > 0, "every family has name and purpose");
    }

    // --- tier table honesty -------------------------------------------------
    check(HighestTier(Api::Direct3D) == Tier::Crown, "Direct3D 12 reaches Crown");
    check(HighestTier(Api::Vulkan) == Tier::Crown, "Vulkan 1.2+ reaches Crown");
    check(HighestTier(Api::OpenGL) == Tier::Advanced, "OpenGL tops out at Advanced");
    check(HighestTier(Api::OpenGL_ES) == Tier::Advanced, "OpenGL ES 3.2 reaches Advanced");
    check(HighestTier(Api::WebGPU) == Tier::Modern, "WebGPU tops out at Modern");

    check(TierForVersion(Api::Direct3D, {12, 0}) == Tier::Crown, "D3D12 is Crown");
    check(TierForVersion(Api::Direct3D, {11, 0}) == Tier::Modern, "D3D11.0 is Modern");
    check(TierForVersion(Api::Direct3D, {11, 3}) == Tier::Advanced, "D3D11.3 is Advanced");
    check(TierForVersion(Api::Direct3D, {9, 0}) == Tier::Minimal, "D3D9 is Minimal");
    check(TierForVersion(Api::Direct3D, {8, 0}) == Tier::Minimal, "predocument versions floor to Minimal");
    check(TierForVersion(Api::Vulkan, {1, 1}) == Tier::Advanced, "Vulkan 1.1 is Advanced");
    check(TierForVersion(Api::Vulkan, {1, 4}) == Tier::Crown, "Vulkan 1.4 is Crown");
    check(TierForVersion(Api::Vulkan, {2, 0}) == Tier::Crown, "future Vulkan majors ride the open range");
    check(TierForVersion(Api::OpenGL, {4, 6}) == Tier::Advanced, "OpenGL 4.6 is Advanced");
    check(TierForVersion(Api::OpenGL, {3, 2}) == Tier::Modern, "OpenGL 3.2 is Modern");
    check(TierForVersion(Api::OpenGL, {2, 0}) == Tier::Classic, "OpenGL 2.1 is Classic");
    check(TierForVersion(Api::OpenGL_ES, {3, 2}) == Tier::Advanced, "GLES 3.2 is Advanced");
    check(TierForVersion(Api::OpenGL_ES, {2, 0}) == Tier::Minimal, "GLES 2.0 is Minimal");
    check(TierForVersion(Api::WebGPU, {1, 0}) == Tier::Modern, "WebGPU is Modern");
    check(TierForVersion(Api::WebGL, {2, 0}) == Tier::Classic, "WebGL 2.0 is Classic (no compute)");
    check(TierForVersion(Api::WebGL, {1, 0}) == Tier::Minimal, "WebGL 1.0 is Minimal");
    check(!Supports(Api::WebGL, {2, 0}, Feature::ComputeShaders), "WebGL 2.0 supports no compute");
    check(Supports(Api::WebGL, {2, 0}, Feature::OffscreenRenderChains), "WebGL 2.0 has offscreen chains");

    // --- feature mapping ------------------------------------------------------
    check(HasFeature(TierFeatures(Tier::Minimal), Feature::IndexedTriangles), "Minimal has indexed triangles");
    check(!HasFeature(TierFeatures(Tier::Minimal), Feature::ComputeShaders), "Minimal has no compute");
    check(HasFeature(TierFeatures(Tier::Modern), Feature::ComputeShaders), "Modern has compute");
    check(HasFeature(TierFeatures(Tier::Classic), Feature::OffscreenRenderChains),
          "Classic has offscreen render chains (MRT/FBO era)");
    check(!HasFeature(TierFeatures(Tier::Modern), Feature::IndirectDraw), "Modern has no indirect draw");
    check(HasFeature(TierFeatures(Tier::Crown), Feature::VirtualMemory), "Crown has virtual memory");
    check(HasFeature(TierFeatures(Tier::Crown), Feature::BindlessResources), "Crown has bindless");

    // The crown features are exactly what Black-Mesh/Black-Horizon need.
    check(Supports(Api::Direct3D, {12, 0}, Feature::VirtualMemory), "D3D12 supports virtual memory");
    check(Supports(Api::Vulkan, {1, 3}, Feature::BindlessResources), "Vulkan 1.3 supports bindless");
    check(!Supports(Api::Direct3D, {9, 0}, Feature::ComputeShaders), "D3D9 supports no compute");
    check(!Supports(Api::WebGPU, {1, 0}, Feature::VirtualMemory), "WebGPU supports no sparse residency");

    // --- factory honesty -------------------------------------------------------
    // Backends #1 (Direct3D) and #2 (Vulkan) are migrated and may create real
    // devices here; every still-unmigrated family must report its absence
    // honestly.
    std::string error;
    auto unmigrated = CreateDevice(Api::OpenGL, {}, error);
    check(!unmigrated && !error.empty(), "unmigrated backend reports absence honestly, never a fake device");
    unmigrated = CreateDevice(Api::OpenGL_ES, {}, error);
    check(!unmigrated && !error.empty(), "OpenGL ES reports absence honestly");
    unmigrated = CreateDevice(Api::WebGPU, {}, error);
    check(!unmigrated && !error.empty(), "WebGPU reports absence honestly");
    const auto compiled = CompiledBackends();
    check(compiled.size() == 3 && compiled[0].api == Api::Direct3D && compiled[1].api == Api::Vulkan &&
          compiled[2].api == Api::OpenGL, "CompiledBackends lists exactly the migrated backends");

    std::cout << (failures ? "RHI contract tests FAILED\n" : "RHI contract tests passed\n");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
