#pragma once
#include "math2d.h"
#include <algorithm>
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace black::two_d {
struct Bounds2D {
    Vec2 min{},max{};
    bool valid() const noexcept {
        return finite(min)&&finite(max)&&min.x<=max.x&&min.y<=max.y;
    }
    bool has_area() const noexcept { return min.x<max.x&&min.y<max.y; }
};
inline Bounds2D transformed_bounds_2d(Bounds2D bounds,const Affine2& t) {
    if (!bounds.valid()||!t.valid()) throw std::invalid_argument("invalid bounds transform");
    const auto a=t.point(bounds.min),b=t.point({bounds.max.x,bounds.min.y});
    const auto c=t.point(bounds.max),d=t.point({bounds.min.x,bounds.max.y});
    if(!finite(a)||!finite(b)||!finite(c)||!finite(d))
        throw std::overflow_error("bounds transform overflow");
    return {{std::min({a.x,b.x,c.x,d.x}),std::min({a.y,b.y,c.y,d.y})},
            {std::max({a.x,b.x,c.x,d.x}),std::max({a.y,b.y,c.y,d.y})}};
}
inline bool overlaps_2d(Bounds2D a,Bounds2D b) {
    if (!a.valid()||!b.valid()) throw std::invalid_argument("invalid collision bounds");
    return a.has_area()&&b.has_area()&&a.min.x<b.max.x&&a.max.x>b.min.x&&
        a.min.y<b.max.y&&a.max.y>b.min.y;
}
struct CollisionFilter2D {
    std::uint32_t category=1,mask=0xffffffffu;
};
inline constexpr bool can_collide_2d(CollisionFilter2D a,CollisionFilter2D b) noexcept {
    return (a.category&b.mask)!=0&&(b.category&a.mask)!=0;
}
struct SweepHit2D {
    double fraction=0;
    Vec2 normal{};
    bool initial_overlap=false;
};
// Translation-only swept AABB against a stationary AABB; fraction in [0,1].
// An initial positive-area overlap is reported separately (no depenetration).
inline std::optional<SweepHit2D> sweep_aabb_2d(Bounds2D moving,Vec2 delta,Bounds2D target) {
    if (!moving.valid()||!target.valid()||!finite(delta))
        throw std::invalid_argument("invalid AABB sweep");
    if (!moving.has_area()||!target.has_area()) return std::nullopt;
    if (overlaps_2d(moving,target)) return SweepHit2D{0,{},true};
    const double inf=std::numeric_limits<double>::infinity();
    double enter=-inf,exit=inf; Vec2 normal{};
    const auto axis=[&](double lo,double hi,double tlo,double thi,double v,Vec2 n) {
        if (v==0) return lo<thi&&hi>tlo;
        const double a=(tlo-hi)/v,b=(thi-lo)/v;
        const double entry_fraction=std::min(a,b),exit_fraction=std::max(a,b);
        if (entry_fraction>enter) { enter=entry_fraction; normal=v>0?n:n*-1.f; }
        exit=std::min(exit,exit_fraction);
        return enter<=exit;
    };
    if (!axis(moving.min.x,moving.max.x,target.min.x,target.max.x,delta.x,{-1,0})||
        !axis(moving.min.y,moving.max.y,target.min.y,target.max.y,delta.y,{0,-1})||
        enter<0||enter>1||exit<=enter) return std::nullopt;
    return SweepHit2D{enter,normal,false};
}
} // namespace black::two_d
