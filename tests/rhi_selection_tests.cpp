#include "rhi/rhi_selection.h"
#include "rhi/rhi_capabilities.h"
#include <cstdio>
#define CHECK(...) do { if (!(__VA_ARGS__)) { std::fprintf(stderr, "check failed at line %d\n", __LINE__); return 1; } } while (false)
using namespace black::rhi;
using namespace black::platform;
int main() {
    CHECK(SelectD3DImplementation({9,0}) == D3DImplementation::D3D9);
    CHECK(SelectD3DImplementation({11,1}) == D3DImplementation::D3D11);
    CHECK(SelectD3DImplementation({12,0}) == D3DImplementation::D3D12);
    CHECK(SelectD3DImplementation({10,0}) == D3DImplementation::Unsupported);
    CHECK(SelectD3DImplementation({0,0}) == D3DImplementation::Unsupported);
    CHECK(SelectD3DImplementation({13,0}) == D3DImplementation::Unsupported);
    int a=0,b=0;
    CHECK(ValidWindowSelection(nullptr, {}));
    CHECK(ValidWindowSelection(&a, {}));
    CHECK(ValidWindowSelection(&a, {WindowSystem::Win32,nullptr,&a,0}));
    CHECK(!ValidWindowSelection(&a, {WindowSystem::Win32,nullptr,&b,0}));
    CHECK(!ValidWindowSelection(nullptr, {WindowSystem::Wayland,&a,nullptr,0}));
    CHECK(!NativeWindowsBackendAccepts({WindowSystem::X11,&a,nullptr,1}));
    CHECK(!NativeWindowsBackendAccepts({WindowSystem::Wayland,&a,&b,0}));
    CHECK(NativeWindowsBackendAccepts({WindowSystem::Win32,nullptr,&a,0}));
    const auto basic=WithFeature(0,Feature::IndexedTriangles);
    const auto compute=WithFeature(basic,Feature::ComputeShaders);
    CHECK(HasRequiredFeatures(compute,basic));
    CHECK(!HasRequiredFeatures(basic,compute));
    CHECK(HasRequiredFeatures(0,0));
    CHECK(TierFeatures(Tier::Minimal)==FeaturesForTier(Tier::Minimal));
    CHECK(TierFeatures(Tier::Crown)==FeaturesForTier(Tier::Crown));
    return 0;
}
