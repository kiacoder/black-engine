#pragma once
#include <algorithm>
#include <cstdint>
#include <optional>
#include <stdexcept>

namespace black::two_d {
// Half-open screen-pixel bounds, not x/y/width/height.
struct ClipRect2D {
    std::int32_t left=0,top=0,right=0,bottom=0;
    constexpr bool operator==(const ClipRect2D&) const noexcept = default;
    constexpr bool valid() const noexcept { return left<=right && top<=bottom; }
    constexpr bool empty() const noexcept { return left>=right || top>=bottom; }
};
inline ClipRect2D intersect_clip(ClipRect2D a,ClipRect2D b) {
    if (!a.valid() || !b.valid()) throw std::invalid_argument("invalid clip");
    ClipRect2D r{std::max(a.left,b.left),std::max(a.top,b.top),
                 std::min(a.right,b.right),std::min(a.bottom,b.bottom)};
    r.right=std::max(r.left,r.right);
    r.bottom=std::max(r.top,r.bottom);
    return r;
}
using OptionalClip2D=std::optional<ClipRect2D>;
} // namespace black::two_d
