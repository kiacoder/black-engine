#pragma once

#include <array>
#include <cstdint>
#include <limits>
#include "engine_limits.h"

namespace black::render {

// A renderer safety ceiling, not a claim that every device can create a
// texture this large. Native/browser APIs may enforce smaller device limits.
// Keep 8K and normal 16K viewports representable, but reject invalid extents
// before allocation, graph arithmetic, or command recording.
inline constexpr std::uint32_t kMaxSurfaceDimension = static_cast<std::uint32_t>(limits::Maximum(limits::Kind::SurfaceDimension));
inline constexpr std::uint32_t kAerialCacheMaxBaseWidth = 4096;
inline constexpr std::uint64_t kAerialCacheMaxBasePixels = 1920ull * 1080ull;
static_assert(kAerialCacheMaxBaseWidth <= kMaxSurfaceDimension / 2);
static_assert(kMaxSurfaceDimension <= (std::numeric_limits<std::uint32_t>::max)() / 2);

struct Extent {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

constexpr bool IsValidExtent(Extent extent) noexcept {
    return extent.width > 0 && extent.height > 0 &&
           limits::Within(limits::Kind::SurfaceDimension, extent.width>extent.height?extent.width:extent.height);
}

// Optional FP32 aerial cache packs two transports horizontally. Use the
// identical checked extent for allocation, frame graph and draw viewport.
// An ineligible cache retains the exact uncached renderer path.
constexpr bool TryAerialCacheExtent(Extent base, Extent& output) noexcept {
    if (!IsValidExtent(base) || base.width > kAerialCacheMaxBaseWidth ||
        std::uint64_t(base.width) * base.height > kAerialCacheMaxBasePixels ||
        base.width > kMaxSurfaceDimension / 2) return false;
    output = {base.width * 2u, base.height};
    return true;
}

// Shadow/lighting pixel-to-NDC factors are valid only for a live extent.
constexpr bool TryViewportFactors(Extent extent, std::array<float,2>& output) noexcept {
    if (!IsValidExtent(extent)) return false;
    output = {2.0f / float(extent.width), 2.0f / float(extent.height)};
    return true;
}

} // namespace black::render
