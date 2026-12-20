
#pragma once

#include <array>
#include <cmath>
#include <numbers>

namespace black::two_d::angular {
struct Vector {
    double x{},y{};
    constexpr Vector operator+(Vector r) const noexcept { return {x+r.x,y+r.y}; }
    constexpr Vector operator-(Vector r) const noexcept { return {x-r.x,y-r.y}; }
    constexpr Vector operator*(double s) const noexcept { return {x*s,y*s}; }
};
constexpr double dot(Vector a,Vector b) noexcept { return a.x*b.x+a.y*b.y; }
constexpr double cross(Vector a,Vector b) noexcept { return a.x*b.y-a.y*b.x; }
struct Box {
    Vector center{},half{.5,.5},velocity{};
    double mass=1,angle=0,spin=0; // zero mass is static; angle/spin are radians and rad/s
};
inline constexpr bool bounded(Vector v,double m) noexcept {
    return v.x>=-m&&v.x<=m&&v.y>=-m&&v.y<=m;
}
[[nodiscard]] inline bool valid(const Box& b) noexcept {
    constexpr double pi=std::numbers::pi_v<double>;
    return bounded(b.center,1e6)&&bounded(b.velocity,1e5)&&b.half.x>=.001&&b.half.x<=1e5&&
           b.half.y>=.001&&b.half.y<=1e5&&b.angle>=-pi&&b.angle<=pi&&
           b.spin>=-1e4&&b.spin<=1e4&&
           (b.mass==0?(b.velocity.x==0&&b.velocity.y==0&&b.spin==0):
            b.mass>=.001&&b.mass<=1e6);
}
[[nodiscard]] constexpr double inertia(const Box& b) noexcept {
    return b.mass*(b.half.x*b.half.x+b.half.y*b.half.y)/3.0;
}
[[nodiscard]] inline Vector world_point(const Box& b,Vector local) noexcept {
    const double c=std::cos(b.angle),s=std::sin(b.angle);
    return b.center+Vector{c*local.x-s*local.y,s*local.x+c*local.y};
}
[[nodiscard]] inline std::array<Vector,4> corners(const Box& b) noexcept {
    const auto h=b.half;
    return {world_point(b,{-h.x,-h.y}), world_point(b,{h.x,-h.y}),
            world_point(b,{h.x,h.y}), world_point(b,{-h.x,h.y})};
}
[[nodiscard]] constexpr Vector velocity_at(const Box& b,Vector point) noexcept {
    const auto arm=point-b.center;
    return b.velocity+Vector{-arm.y*b.spin,arm.x*b.spin};
}
namespace detail {
inline bool point_valid(Vector p) noexcept { return bounded(p,2e6); }
// Local copy only. Callers must validate the candidate after applying.
inline void change(Box& b,Vector point,Vector impulse) noexcept {
    if(b.mass==0) return;
    b.velocity=b.velocity+impulse*(1/b.mass);
    b.spin+=cross(point-b.center,impulse)/inertia(b);
}
} // namespace detail

// Author an impulse at any world-space point (such as a contact or thruster).
// Invalid inputs or an out-of-range result never partially change the body.
[[nodiscard]] inline bool impulse_at(Box& b,Vector point,Vector impulse) noexcept {
    if(!valid(b)||b.mass==0||!detail::point_valid(point)||!bounded(impulse,1e12)) return false;
    auto next=b;
    detail::change(next,point,impulse);
    if(!valid(next)) return false;
    b=next;
    return true;
}
[[nodiscard]] inline bool advance(Box& b,double dt,Vector gravity={}) noexcept {
    if(!valid(b)||!(dt>=0&&dt<=.1)||!bounded(gravity,1e5)) return false;
    if(b.mass==0||dt==0) return true;
    auto next=b;
    next.velocity=b.velocity+gravity*dt;
    next.center=b.center+next.velocity*dt;
    next.angle=std::remainder(b.angle+b.spin*dt,2*std::numbers::pi_v<double>);
    if(!valid(next)) return false;
    b=next;
    return true;
}
enum class ImpactStatus { invalid, separating, applied };
struct Impact { ImpactStatus status=ImpactStatus::invalid; double normal_impulse{}; };

// Resolve a frictionless impact at one supplied world-space contact.
// The unit normal must point from A toward B. This is not collision discovery,
// contact persistence, or positional correction. Both bodies commit or neither.
[[nodiscard]] inline Impact contact(Box& a,Box& b,Vector point,Vector normal,
                                     double restitution=0) noexcept {
    if(&a==&b||!valid(a)||!valid(b)||(a.mass==0&&b.mass==0)||
       !detail::point_valid(point)||!bounded(normal,1.001)||
       !(restitution>=0&&restitution<=1)) return {};
    const double squared=dot(normal,normal);
    if(std::abs(squared-1)>1e-8) return {};
    normal=normal*(1/std::sqrt(squared));
    const double approach=-dot(velocity_at(b,point)-velocity_at(a,point),normal);
    if(approach<=0) return {ImpactStatus::separating,0};
    const auto inverse_at=[&](const Box& body){
        if(body.mass==0) return 0.0;
        const double arm=cross(point-body.center,normal);
        return 1/body.mass+arm*arm/inertia(body);
    };
    const double j=(1+restitution)*approach/(inverse_at(a)+inverse_at(b));
    auto left=a,right=b;
    detail::change(left,point,normal*(-j)); detail::change(right,point,normal*j);
    if(!std::isfinite(j)||!valid(left)||!valid(right)) return {};
    a=left; b=right;
    return {ImpactStatus::applied,j};
}
} // namespace black::two_d::angular
