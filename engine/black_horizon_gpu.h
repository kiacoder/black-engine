#pragma once

// BH-001B: fixed GPU lighting parameter ABI, independent of graphics backend.
// All floats are linear; direction is from shaded surface toward light.
// This is a data contract only. Bindings are NOT yet implemented in RHI.
#include "black_horizon.h"
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace black::horizon {

// 16-byte vector packing, valid for HLSL cbuffer float4 and std140 vec4.
// Whole record is 64 bytes, four float4 slots, intentionally versioned.
struct alignas(16) GpuDirectionalLightingV1 {
    float directionToLight[4];   // xyz unit vector; w reserved = 0
    float colorAndLux[4];        // rgb linear chromaticity; w illuminance lux
    float ambientRadiance[4];   // rgb linear environment test term; w reserved = 0
    float parameters[4];        // x enabled (0 or 1); y/z/w reserved = 0
};
static_assert(std::is_standard_layout_v<GpuDirectionalLightingV1>);
static_assert(std::is_trivially_copyable_v<GpuDirectionalLightingV1>);
static_assert(alignof(GpuDirectionalLightingV1) == 16);
static_assert(sizeof(GpuDirectionalLightingV1) == 64);
static_assert(offsetof(GpuDirectionalLightingV1, directionToLight) == 0);
static_assert(offsetof(GpuDirectionalLightingV1, colorAndLux) == 16);
static_assert(offsetof(GpuDirectionalLightingV1, ambientRadiance) == 32);
static_assert(offsetof(GpuDirectionalLightingV1, parameters) == 48);

// Transactional: invalid inputs must not alter output, including padding.
inline bool PackDirectionalLightingV1(
    const DirectionalLight& light, const LightingEnvironment& environment,
    bool enabled, GpuDirectionalLightingV1& output) noexcept {
    if (!Validate(light) || !Validate(environment)) return false;
    const auto& d=light.directionToLight;
    const float sq=d[0]*d[0]+d[1]*d[1]+d[2]*d[2];
    if (!std::isfinite(sq) || sq<=1.0e-7f) return false;
    const float inv=1.0f/std::sqrt(sq);
    GpuDirectionalLightingV1 packed{};
    for (int i=0;i<3;++i) {
        packed.directionToLight[i]=d[i]*inv;
        packed.colorAndLux[i]=light.color[i];
        packed.ambientRadiance[i]=environment.ambientRadiance[i];
    }
    packed.colorAndLux[3]=light.illuminanceLux;
    packed.parameters[0]=enabled?1.0f:0.0f;
    output=packed;
    return true;
}

// H3.4: Scene-light pack extends the accepted H1.0G block without changing
// its size. parameters.y was reserved and now carries physical Sun angular
// diameter in radians; all existing PBR consumers ignore it.
inline bool PackSceneLightingV1(
    const SceneLightingV1& lighting,
    GpuDirectionalLightingV1& output) noexcept {
    if (!Validate(lighting)) return false;
    GpuDirectionalLightingV1 packed{};
    if (!PackDirectionalLightingV1(
            lighting.sun.directional,lighting.environment,
            lighting.sun.enabled,packed))
        return false;
    packed.parameters[1]=lighting.sun.angularDiameterRadians;
    output=packed;
    return true;
}

} // namespace black::horizon
