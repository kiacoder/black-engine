#pragma once
#include "math2d.h"
#include <stdexcept>

namespace black::two_d {
// World and screen use +X right, +Y down; screen coordinates are pixels.
struct Camera2D {
    Vec2 center{};
    Vec2 viewport{1,1};
    float zoom=1;
    float rotation=0; // clockwise camera rotation in radians

    Affine2 world_to_screen() const {
        if (!finite(center) || !finite(viewport) || viewport.x<=0 || viewport.y<=0 ||
            !std::isfinite(zoom) || zoom<=0 || !std::isfinite(rotation))
            throw std::invalid_argument("invalid 2D camera");
        const auto result=Affine2::trs(viewport*0.5f,-rotation,{zoom,zoom}) *
            Affine2::trs(center*-1.f,0);
        if (!result.valid() || !result.inverse())
            throw std::invalid_argument("unrepresentable 2D camera");
        return result;
    }
    Vec2 project(Vec2 world) const { return world_to_screen().point(world); }
    Vec2 unproject(Vec2 screen) const { return world_to_screen().inverse()->point(screen); }
};
} // namespace black::two_d
