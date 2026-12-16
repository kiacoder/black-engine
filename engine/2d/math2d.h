#pragma once
#include <cmath>
#include <optional>

namespace black::two_d {
struct Vec2 {
    float x = 0, y = 0;
    constexpr Vec2 operator+(Vec2 b) const noexcept { return {x+b.x,y+b.y}; }
    constexpr Vec2 operator-(Vec2 b) const noexcept { return {x-b.x,y-b.y}; }
    constexpr Vec2 operator*(float s) const noexcept { return {x*s,y*s}; }
};
inline bool finite(Vec2 p) noexcept { return std::isfinite(p.x) && std::isfinite(p.y); }

// Column-vector affine transform: x' = a*x + c*y + tx.
struct Affine2 {
    float a=1,b=0,c=0,d=1,tx=0,ty=0;
    constexpr Vec2 point(Vec2 p) const noexcept {
        return {a*p.x+c*p.y+tx,b*p.x+d*p.y+ty};
    }
    constexpr Affine2 operator*(const Affine2& r) const noexcept {
        return {a*r.a+c*r.b,b*r.a+d*r.b,a*r.c+c*r.d,b*r.c+d*r.d,
                a*r.tx+c*r.ty+tx,b*r.tx+d*r.ty+ty};
    }
    bool valid() const noexcept {
        return finite({a,b}) && finite({c,d}) && finite({tx,ty});
    }
    static Affine2 trs(Vec2 position,float radians,Vec2 scale={1,1}) noexcept {
        const float co=std::cos(radians),si=std::sin(radians);
        return {co*scale.x,si*scale.x,-si*scale.y,co*scale.y,position.x,position.y};
    }
    std::optional<Affine2> inverse() const noexcept {
        if (!valid()) return std::nullopt;
        const double det=double(a)*d-double(b)*c;
        if (det==0 || !std::isfinite(det)) return std::nullopt;
        Affine2 r{float(d/det),float(-b/det),float(-c/det),float(a/det),0,0};
        r.tx=float((double(c)*ty-double(d)*tx)/det);
        r.ty=float((double(b)*tx-double(a)*ty)/det);
        if (!r.valid()) return std::nullopt;
        return r;
    }
};
} // namespace black::two_d
