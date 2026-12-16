#pragma once
#include "math2d.h"
#include <array>
#include <cstdint>
#include <stdexcept>

namespace black::two_d {
struct Vertex2D {
    Vec2 position;
    Vec2 uv;
    std::uint32_t rgba=0xffffffffu; // packed R in least significant byte
};
struct Sprite2D {
    Affine2 transform{};
    Vec2 size{1,1};
    Vec2 pivot{0.5f,0.5f}; // normalized; outside values allowed
    Vec2 uv_min{0,0};
    Vec2 uv_max{1,1};
    std::uint32_t rgba=0xffffffffu;
};
// TL, TR, BR, BL; UV endpoints may be reversed for flipping.
inline std::array<Vertex2D,4> sprite_vertices(const Sprite2D& s) {
    if (!s.transform.valid() || !finite(s.size) || s.size.x<0 || s.size.y<0 ||
        !finite(s.pivot) || !finite(s.uv_min) || !finite(s.uv_max))
        throw std::invalid_argument("invalid 2D sprite");
    const Vec2 lo{-s.pivot.x*s.size.x,-s.pivot.y*s.size.y};
    const Vec2 hi=lo+s.size;
    std::array<Vertex2D,4> vertices{{
        {s.transform.point(lo),s.uv_min,s.rgba},
        {s.transform.point({hi.x,lo.y}),{s.uv_max.x,s.uv_min.y},s.rgba},
        {s.transform.point(hi),s.uv_max,s.rgba},
        {s.transform.point({lo.x,hi.y}),{s.uv_min.x,s.uv_max.y},s.rgba}
    }};
    for (const auto& v:vertices)
        if (!finite(v.position)) throw std::invalid_argument("unrepresentable sprite");
    return vertices;
}
inline constexpr std::array<std::uint16_t,6> sprite_indices{0,1,2,0,2,3};
} // namespace black::two_d
