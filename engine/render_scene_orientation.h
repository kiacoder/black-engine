#pragma once
#include "black_math.h"
#include "rhi/rhi_types.h"

namespace black::render {

// Scene camera policy only. The native Vulkan backend uses positive-height
// viewports, unlike the canonical Direct3D scene convention. Raw RHI passes,
// fullscreen/LUT coordinates, shadow-space matrices and readback bytes are
// deliberately not transformed here.
constexpr bool SceneClipYReflected(rhi::Api api) noexcept {
    return api == rhi::Api::Vulkan;
}

inline math::Mat4 SceneViewProjection(rhi::Api api, const math::Mat4& view,
                                      const math::Mat4& projection) noexcept {
    auto result = math::Multiply(view, projection);
    if (SceneClipYReflected(api))
        for (int row = 0; row < 4; ++row) result.at(row, 1) = -result.at(row, 1);
    return result;
}

// The sky background consumes a world ray in COLOR, not flipped fullscreen
// vertices; LUT UVs remain in their native fragment-coordinate convention.
constexpr float SceneSkyRayClipY(rhi::Api api, float fullscreenY) noexcept {
    return SceneClipYReflected(api) ? -fullscreenY : fullscreenY;
}

// Scene geometry winding must compensate both the camera Y reflection and
// an explicitly reflected world transform. Raw-RHI winding is unchanged.
constexpr rhi::GraphicsFrontFaceV1 SceneFrontFace(rhi::Api api, bool worldReflected = false) noexcept {
    return (SceneClipYReflected(api) != worldReflected)
        ? rhi::GraphicsFrontFaceV1::Clockwise : rhi::GraphicsFrontFaceV1::CounterClockwise;
}

} // namespace black::render
