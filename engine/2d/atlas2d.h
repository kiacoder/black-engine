#pragma once
#include "sprite2d.h"

namespace black::two_d {
struct AtlasRegion2D {
    std::uint32_t x=0,y=0,width=0,height=0;
};
inline Sprite2D with_atlas_region(Sprite2D sprite,AtlasRegion2D r,
                                 std::uint32_t width,std::uint32_t height,
                                 bool inset_half_texel=false) {
    if (!width || !height || !r.width || !r.height ||
        r.x>width || r.y>height || r.width>width-r.x || r.height>height-r.y)
        throw std::invalid_argument("invalid atlas region");
    const double inset=inset_half_texel?0.5:0.0;
    sprite.uv_min={float((double(r.x)+inset)/width),float((double(r.y)+inset)/height)};
    sprite.uv_max={float((double(r.x)+r.width-inset)/width),
                   float((double(r.y)+r.height-inset)/height)};
    return sprite;
}
} // namespace black::two_d
