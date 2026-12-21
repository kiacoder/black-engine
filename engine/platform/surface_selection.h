#pragma once
#include <algorithm>
#include <cstdint>
#include <limits>
namespace black::platform {
struct SurfaceExtent { uint32_t width=0,height=0; };
constexpr SurfaceExtent ChooseExtent(SurfaceExtent requested, SurfaceExtent current,
                                    SurfaceExtent minimum, SurfaceExtent maximum) noexcept {
    if (minimum.width>maximum.width || minimum.height>maximum.height) return {};
    constexpr uint32_t variable=std::numeric_limits<uint32_t>::max();
    if (current.width!=variable && current.height!=variable)
        return current.width && current.height ? current : SurfaceExtent{};
    return {std::clamp(requested.width,minimum.width,maximum.width),
            std::clamp(requested.height,minimum.height,maximum.height)};
}
constexpr uint32_t ChooseImageCount(uint32_t minimum,uint32_t maximum) noexcept {
    if (!minimum || (maximum && maximum<minimum)) return 0;
    return minimum<std::numeric_limits<uint32_t>::max() && (!maximum || minimum<maximum)
        ? minimum+1 : minimum;
}
constexpr bool ContainsFlags(uint32_t available,uint32_t required) noexcept {
    return (available & required)==required;
}
// A deterministic single-frame probe color; keep expected readback and GPU clear in sync.
inline constexpr float SmokeClearRed=0.08f;
inline constexpr float SmokeClearGreen=0.24f;
inline constexpr float SmokeClearBlue=0.45f;
inline constexpr float SmokeClearAlpha=1.0f;
constexpr std::uint8_t SmokeUnorm8(float v) noexcept {
    if (v<=0.0f) return 0;
    if (v>=1.0f) return 255;
    return static_cast<std::uint8_t>(v*255.0f+0.5f);
}
constexpr bool CloseUnorm8(std::uint8_t actual,std::uint8_t expected) noexcept {
    return static_cast<unsigned>(actual)+2u>=expected && actual<=static_cast<unsigned>(expected)+2u;
}
constexpr bool MatchesSmokeClearRGBA(std::uint8_t r,std::uint8_t g,
                                      std::uint8_t b,std::uint8_t a) noexcept {
    return CloseUnorm8(r,SmokeUnorm8(SmokeClearRed)) &&
           CloseUnorm8(g,SmokeUnorm8(SmokeClearGreen)) &&
           CloseUnorm8(b,SmokeUnorm8(SmokeClearBlue)) &&
           a==SmokeUnorm8(SmokeClearAlpha);
}
}
