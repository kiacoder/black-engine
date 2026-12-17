
#pragma once
#include "angular2d.h"
#include <algorithm>
#include <limits>

namespace black::two_d::rigid {
using angular::Box;
using angular::Vector;
using angular::cross;
using angular::dot;

struct ContactPoint {
    Vector position{};
    double separation{}; // positive means separated
    unsigned feature{}; // stable while the same face/endpoint pair persists
};
struct Manifold {
    Vector normal{}; // A toward B
    std::array<ContactPoint,2> points{};
    std::size_t count{};
};
namespace detail {
struct Frame {
    Vector center{},x{},y{},half{};
    explicit Frame(const Box& b) : center(b.center),x{std::cos(b.angle),std::sin(b.angle)},
        y{-x.y,x.x},half(b.half) {}
    Vector normal(unsigned face) const noexcept {
        return (face<2?x:y)*(face%2==0?1.0:-1.0);
    }
    double radius(Vector n) const noexcept {
        return std::abs(dot(n,x))*half.x+std::abs(dot(n,y))*half.y;
    }
    Vector face_point(unsigned face) const noexcept {
        return center+normal(face)*(face<2?half.x:half.y);
    }
};
inline bool clip_max(double lo_value,double hi_value,double limit,double& lo,double& hi) noexcept {
    if(lo_value<=limit&&hi_value<=limit) return true;
    if(lo_value>limit&&hi_value>limit) return false;
    const auto t=std::clamp((limit-lo_value)/(hi_value-lo_value),0.0,1.0);
    if(lo_value>limit) lo=std::max(lo,t);
    else hi=std::min(hi,t);
    return lo<=hi;
}
} // namespace detail

// SAT on both rectangles' axes, then clip the incident edge against the
// reference edge. Workbench numerical tolerances are expressed in world units.
[[nodiscard]] inline Manifold box_manifold(const Box& a,const Box& b,double skin=.002) noexcept {
    if(!angular::valid(a)||!angular::valid(b)||!(skin>=0&&skin<=.1)) return {};
    const detail::Frame shapes[]{detail::Frame(a),detail::Frame(b)};
    double best=-std::numeric_limits<double>::infinity();
    unsigned ref=0,face=0;
    for(unsigned side=0;side<2;++side) {
        const auto& reference=shapes[side]; const auto& incident=shapes[1-side];
        const auto delta=incident.center-reference.center;
        for(unsigned axis=0;axis<2;++axis) {
            const auto n=reference.normal(axis*2);
            const double along=dot(delta,n);
            const double separation=std::abs(along)-reference.radius(n)-incident.radius(n);
            if(separation>skin) return {};
            // Deterministic reference tie-break, with small bias against face flips.
            if(separation>best+1e-5) {
                best=separation; ref=side; face=axis*2+(along<0?1u:0u);
            }
        }
    }
    const auto& r=shapes[ref]; const auto& u=shapes[1-ref];
    const auto outward=r.normal(face), tangent=face<2?r.y:r.x;
    const auto plane=r.face_point(face);
    const double extent=face<2?r.half.y:r.half.x;
    unsigned inc=0;
    for(unsigned i=1;i<4;++i)
        if(dot(u.normal(i),outward)<dot(u.normal(inc),outward)) inc=i;
    const auto mid=u.face_point(inc);
    const auto arm=(inc<2?u.y:u.x)*(inc<2?u.half.y:u.half.x);
    const auto edge_a=mid-arm,edge_b=mid+arm;
    const double s0=dot(edge_a-plane,tangent),s1=dot(edge_b-plane,tangent);
    const double n0=dot(edge_a-plane,outward),n1=dot(edge_b-plane,outward);
    double lo=0,hi=1;
    if(!detail::clip_max(s0,s1,extent,lo,hi)||
       !detail::clip_max(-s0,-s1,extent,lo,hi)||
       !detail::clip_max(n0,n1,skin,lo,hi)) return {};
    Manifold result;
    result.normal=outward*(ref==0?1.0:-1.0);
    const unsigned key=((ref*4+face)*4+inc)*2;
    const auto append=[&](double t,unsigned end) {
        const auto p=edge_a+(edge_b-edge_a)*t;
        const double separation=dot(p-plane,outward);
        result.points[result.count++]={p-outward*(separation*.5),separation,key+end};
    };
    append(lo,0);
    if(hi-lo>1e-6) append(hi,1);
    return result;
}
} // namespace black::two_d::rigid
