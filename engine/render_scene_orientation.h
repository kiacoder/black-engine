#pragma once
#include "black_math.h"
#include "rhi/rhi_types.h"
#include <cmath>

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

// Conservative homogeneous clip rejection: only reject if all eight box
// corners are strictly outside the same plane. Use the wider [-w,w] near
// plane (also safe for the native [0,w] convention) and a term-magnitude
// guard for raster float rounding. Nonfinite/uncertain bounds stay visible.
inline bool OutsideSceneClipBoundsV1(math::Vec3 lo,math::Vec3 hi,const math::Mat4& wvp) noexcept {
    if(!(lo.x<=hi.x&&lo.y<=hi.y&&lo.z<=hi.z))return false;
    unsigned common=63u;
    for(unsigned corner=0;corner<8;++corner){
        const double point[]{corner&1?hi.x:lo.x,corner&2?hi.y:lo.y,corner&4?hi.z:lo.z,1.0};
        double clip[4]{},magnitude=1.0;
        for(int c=0;c<4;++c)for(int r=0;r<4;++r){
            const double term=point[r]*wvp.at(r,c);
            if(!std::isfinite(term))return false;
            clip[c]+=term;magnitude+=std::abs(term);
        }
        if(!std::isfinite(magnitude)||!std::isfinite(clip[3]))return false;
        const double margin=magnitude*1.e-5;
        unsigned sides=0;
        for(unsigned c=0;c<3;++c){
            if(clip[c]+clip[3]<-margin)sides|=1u<<(2*c);
            if(clip[c]-clip[3]>margin)sides|=1u<<(2*c+1);
        }
        common&=sides;
        if(!common)return false;
    }
    return common!=0;
}

} // namespace black::render
