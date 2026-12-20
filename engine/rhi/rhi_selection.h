#pragma once
#include "rhi_types.h"
#include "platform/platform.h"

namespace black::rhi {
enum class D3DImplementation : std::uint8_t { Unsupported, D3D9, D3D11, D3D12 };
constexpr D3DImplementation SelectD3DImplementation(ApiVersion version) noexcept {
    switch (version.major) {
    case 9: return D3DImplementation::D3D9;
    case 11: return D3DImplementation::D3D11;
    case 12: return D3DImplementation::D3D12;
    default: return D3DImplementation::Unsupported;
    }
}
// The legacy field is Win32-only. Reject conflicting or malformed descriptors.
constexpr bool ValidWindowSelection(void* legacy, platform::NativeWindow window) noexcept {
    return window.Valid() && (!legacy || window.system == platform::WindowSystem::None ||
        (window.system == platform::WindowSystem::Win32 && window.surface == legacy));
}
constexpr bool NativeWindowsBackendAccepts(platform::NativeWindow window) noexcept {
    return window.Valid() && (window.system == platform::WindowSystem::None ||
        window.system == platform::WindowSystem::Win32);
}
constexpr bool HasRequiredFeatures(FeatureSet available, FeatureSet required) noexcept {
    return (available & required) == required;
}
} // namespace black::rhi
