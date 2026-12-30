#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace black {

// SDR normalized display RGB, after the selected tone-map/transfer path.
// Neutral is exact; alpha is never adjusted.
struct DisplayAdjustmentV1 {
    float brightness=1.f;
    float contrast=1.f;
    float saturation=1.f;
    friend bool operator==(const DisplayAdjustmentV1&,const DisplayAdjustmentV1&)=default;
};

enum class DisplayAdjustmentResultV1 : std::uint8_t {
    applied, invalidProfile, unsupported, resourceFailure
};

inline bool ValidDisplayAdjustmentV1(const DisplayAdjustmentV1& p) noexcept {
    const auto valid=[](float x){return std::isfinite(x)&&x>=0.f&&x<=2.f;};
    return valid(p.brightness)&&valid(p.contrast)&&valid(p.saturation);
}
inline bool NeutralDisplayAdjustmentV1(const DisplayAdjustmentV1& p) noexcept {
    return p==DisplayAdjustmentV1{};
}

// Portable CPU fallback/reference for already encoded RGBA8_UNORM pixels.
// Invalid profiles never modify the destination. No implicit sRGB decode.
inline bool ApplyDisplayAdjustmentRgba8V1(const DisplayAdjustmentV1& p,
    const std::array<std::uint8_t,4>& source,std::array<std::uint8_t,4>& output) noexcept {
    if(!ValidDisplayAdjustmentV1(p))return false;
    auto adjusted=source;
    if(!NeutralDisplayAdjustmentV1(p)){
        const double r=source[0]/255.,g=source[1]/255.,b=source[2]/255.;
        const double luma=.2126*r+.7152*g+.0722*b;
        for(unsigned i=0;i<3;++i){
            const double c=luma+(source[i]/255.-luma)*p.saturation;
            const double v=((c-.5)*p.contrast+.5)*p.brightness;
            adjusted[i]=static_cast<std::uint8_t>(std::floor(std::clamp(v,0.,1.)*255.+.5));
        }
    }
    output=adjusted;
    return true;
}
} // namespace black
