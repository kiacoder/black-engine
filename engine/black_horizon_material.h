#pragma once
// BH-001C.5: two float4s, packed for fragment-stage material constants.
// No dependency on Black-Mesh or specific graphics APIs.
#include "black_horizon.h"
#include <cmath>
#include <cstddef>
#include <type_traits>
namespace black::horizon {
struct alignas(16) GpuMaterialV1 {
    float colorAndMetallic[4]{};  // rgb linear base color, w metallic
    float roughnessAndView[4]{};  // x roughness, yzw view-to-camera direction
};
static_assert(sizeof(GpuMaterialV1)==32);
static_assert(alignof(GpuMaterialV1)==16);
static_assert(std::is_standard_layout_v<GpuMaterialV1>);
static_assert(std::is_trivially_copyable_v<GpuMaterialV1>);
static_assert(offsetof(GpuMaterialV1,roughnessAndView)==16);

// No output mutation on validation error.
inline bool PackMaterialV1(const Surface& surface, const Float3& view,
                           GpuMaterialV1& output) noexcept {
    if(!Validate(surface)) return false;
    for(float v:view) if(!std::isfinite(v)) return false;
    const double len2=static_cast<double>(view[0])*view[0]+
                      static_cast<double>(view[1])*view[1]+
                      static_cast<double>(view[2])*view[2];
    if(!std::isfinite(len2)||len2<=1.0e-12) return false;
    const double inv=1.0/std::sqrt(len2);
    GpuMaterialV1 packed{};
    for(int i=0;i<3;++i) packed.colorAndMetallic[i]=surface.baseColor[i];
    packed.colorAndMetallic[3]=surface.metallic;
    packed.roughnessAndView[0]=surface.roughness;
    for(int i=0;i<3;++i) packed.roughnessAndView[i+1]=static_cast<float>(view[i]*inv);
    output=packed;
    return true;
}
} // namespace black::horizon
