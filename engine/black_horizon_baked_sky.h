#pragma once
#include "material_asset.h"
#include <memory>

namespace black::horizon {

// Display-referred clear RGB and signed, 128-biased cloud RGB in two
// vertically stacked 3x2 cube atlases. Not an illumination or shadow map.
struct BakedSkyLayerV1 {
    bool enabled=false;
    float cloudYawRadians=0.f;
    float windRadiansPerSecond=.0016f;
    float cloudContrast=1.f;
    float shapeStrength=1.f;
    std::shared_ptr<const MaterialImageRgba8V1> atlas;
};

inline bool ValidateBakedSkyLayerV1(const BakedSkyLayerV1& sky) noexcept {
    const auto range=[](float v,float lo,float hi){return std::isfinite(v)&&v>=lo&&v<=hi;};
    if(!range(sky.cloudYawRadians,-6.283186f,6.283186f)||
       !range(sky.windRadiansPerSecond,-.05f,.05f)||
       !range(sky.cloudContrast,0.f,2.f)||!range(sky.shapeStrength,0.f,2.f))return false;
    return sky.atlas
        ? sky.atlas->width==3072u && sky.atlas->height==4096u &&
          sky.atlas->encoding==ColorEncodingV1::Linear && ValidateMaterialImageRgba8V1(*sky.atlas)
        : !sky.enabled;
}

inline std::array<float,8> PackBakedSkyViewV1(
    const BakedSkyLayerV1& sky,float seconds,float exposure) noexcept {
    const double wind=std::remainder(double(sky.windRadiansPerSecond)*seconds,6.283185307179586);
    const double yaw=wind+sky.cloudYawRadians;
    return {float(std::cos(yaw)),float(std::sin(yaw)),float(wind*16.),
            sky.shapeStrength,sky.cloudContrast,exposure,0.f,0.f};
}
}
