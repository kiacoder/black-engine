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
}
