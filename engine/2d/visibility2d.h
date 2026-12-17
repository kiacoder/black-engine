#pragma once
#include "camera2d.h"
#include "sprite2d.h"
#include "clip2d.h"
#include <algorithm>

namespace black::two_d {
// Conservative projected AABB: false positives allowed; no false-negative edge clipping.
namespace detail {
// Internal helper for collectors that already validated the camera.
inline bool sprite_visible_projected(const std::array<Vertex2D,4>& vertices,const Affine2& transform,
                                     Vec2 viewport,OptionalClip2D clip) {
    float left=0,right=0,top=0,bottom=0;
    bool first=true;
    for (const auto& v:vertices) {
        const auto p=transform.point(v.position);
        if (!finite(p)) throw std::invalid_argument("nonfinite projected vertex");
        if (first) { left=right=p.x; top=bottom=p.y; first=false; }
        else { left=std::min(left,p.x); right=std::max(right,p.x);
               top=std::min(top,p.y); bottom=std::max(bottom,p.y); }
    }
    double l=0,t=0,r=viewport.x,b=viewport.y;
    if (clip) {
        if (!clip->valid()) throw std::invalid_argument("invalid clip");
        l=std::max(l,double(clip->left)); t=std::max(t,double(clip->top));
        r=std::min(r,double(clip->right)); b=std::min(b,double(clip->bottom));
    }
    return l<r && t<b && double(right)>=l && double(left)<=r &&
           double(bottom)>=t && double(top)<=b;
}
} // namespace detail
inline bool sprite_visible(const std::array<Vertex2D,4>& vertices,const Camera2D& camera,
                           OptionalClip2D clip=std::nullopt) {
    return detail::sprite_visible_projected(vertices,camera.world_to_screen(),camera.viewport,clip);
}
} // namespace black::two_d
