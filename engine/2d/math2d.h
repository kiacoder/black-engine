#pragma once
#include <cmath>
#include <optional>
#include <limits>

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
        const double values[]={d/det,-b/det,-c/det,a/det,
            (double(c)*ty-double(d)*tx)/det,(double(b)*tx-double(a)*ty)/det};
        for(double v:values)
            if(!std::isfinite(v)||std::abs(v)>std::numeric_limits<float>::max()) return std::nullopt;
        Affine2 r{float(values[0]),float(values[1]),float(values[2]),float(values[3]),
                  float(values[4]),float(values[5])};
        // Reject inverse matrices that become singular after narrowing.
        if(double(r.a)*r.d-double(r.b)*r.c==0) return std::nullopt;
        return r;
    }
};
} // namespace black::two_d
