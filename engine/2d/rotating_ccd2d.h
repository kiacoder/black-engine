
#pragma once
#include "box_manifold2d.h"
#include <numbers>

namespace black::two_d::rigid {
struct SpinMotion { Vector translation{}; double radians{}; };
enum class SweepBound { global_radius, local_projection };
enum class SweepStatus { invalid, miss, start_contact, impact, limited };
struct RotatingSweep {
    SweepStatus status=SweepStatus::invalid;
    double fraction{};  // 0..1; last certified advance if limited
    Vector normal{};    // A toward B at returned pose
    unsigned evaluations{};
};
inline constexpr double rotating_sweep_skin=.00005;

namespace detail {
// SAT near-touch is an axis bound, not a Euclidean distance. Edge clipping
// can legitimately be empty at a separated corner. Recover one closest
// feature within an explicit distance bound, without fabricating penetration.
[[nodiscard]] inline Manifold separated_corner_contact(const Box& a,const Box& b,
                                                        double max_axis_gap) noexcept {
    const Frame frames[]{Frame(a),Frame(b)};
    const auto delta=b.center-a.center;
    bool separated=false;
    for(const auto axis:{frames[0].x,frames[0].y,frames[1].x,frames[1].y}) {
        const auto axis_gap=std::abs(dot(delta,axis))-frames[0].radius(axis)-frames[1].radius(axis);
        if(axis_gap>max_axis_gap) return {};
        if(axis_gap>0) separated=true;
    }
    if(!separated) return {};
    constexpr auto reach=2*rotating_sweep_skin;
    double best=reach*reach;
    Vector point_a{},point_b{};
    bool found=false;
    for(unsigned side=0;side<2;++side) {
        const auto& from=frames[side];const auto& to=frames[1-side];
        for(double x:{-from.half.x,from.half.x}) for(double y:{-from.half.y,from.half.y}) {
            const auto corner=from.center+from.x*x+from.y*y;
            const auto offset=corner-to.center;
            const auto closest=to.center+to.x*std::clamp(dot(offset,to.x),-to.half.x,to.half.x)
                                        +to.y*std::clamp(dot(offset,to.y),-to.half.y,to.half.y);
            const auto gap=corner-closest;
            const auto d2=dot(gap,gap);
            if(!(d2>0&&(d2<best||(!found&&d2==best)))) continue;
            best=d2;found=true;
            point_a=side==0?corner:closest;point_b=side==0?closest:corner;
        }
    }
    if(!found) return {};
    const auto distance=std::sqrt(best);
    // Feature indices [0,63] belong to clipped face contacts.
    return {(point_b-point_a)*(1/distance),{{{(point_a+point_b)*.5,distance,64}}},1};
}
[[nodiscard]] inline Manifold timed_corner_contact(const Box& a,const Box& b) noexcept {
    // At a selected timed impact the sweep already checked the SAT axes.
    return separated_corner_contact(a,b,std::numeric_limits<double>::infinity());
}
[[nodiscard]] inline Manifold initial_corner_contact(const Box& a,const Box& b) noexcept {
    // Only the sweep's time-zero near-touch box is eligible.
    return separated_corner_contact(a,b,rotating_sweep_skin);
}
// The max of linearized vertex projections is convex. Subtracting both
// supports and a quadratic Taylor error gives a concave lower gap bound.
inline auto projection_lower_bound(const Frame& left,const Frame& right,Vector axis,
                                   Vector relative,double wa,double wb,double acceleration) noexcept {
    const auto lx=dot(left.x,axis),ly=dot(left.y,axis);
    const auto rx=dot(right.x,axis),ry=dot(right.y,axis);
    const auto position=dot(right.center-left.center,axis),velocity=dot(relative,axis);
    return [=](double t) {
        const auto ls=wa*t,rs=wb*t;
        const auto l=left.half.x*std::abs(lx+ly*ls)+left.half.y*std::abs(ly-lx*ls);
        const auto r=right.half.x*std::abs(rx+ry*rs)+right.half.y*std::abs(ry-rx*rs);
        return position+velocity*t-l-r-.5*acceleration*t*t;
    };
}
} // namespace detail

[[nodiscard]] inline Box pose_at(Box original,SpinMotion motion,double fraction) noexcept {
    original.center=original.center+motion.translation*fraction;
    original.angle=std::remainder(original.angle+motion.radians*fraction,
                                  2*std::numbers::pi_v<double>);
    return original;
}

// Conservative advancement of two rectangles under linear center motion and
// constant angular rates. A fixed separating axis certifies a time interval:
// support along that axis can change by at most angle travelled times radius.
// This finds near contact rather than promising a root at exactly zero gap.
[[nodiscard]] inline RotatingSweep sweep_rotating_boxes(const Box& a,SpinMotion move_a,
                                                        const Box& b,SpinMotion move_b,
                                                        unsigned budget=48,
                                                        SweepBound bound=SweepBound::global_radius,
                                                        bool retry_after_release=false) noexcept {
    const auto motion_ok=[](SpinMotion m) {
        return angular::bounded(m.translation,2e6)&&std::abs(m.radians)<=256;
    };
    if(!angular::valid(a)||!angular::valid(b)||!motion_ok(move_a)||!motion_ok(move_b)||
       budget==0||budget>128||!angular::valid(pose_at(a,move_a,1))||
       !angular::valid(pose_at(b,move_b,1))) return {};
    const auto relative=move_b.translation-move_a.translation;
    const auto spin_radius_a=std::abs(move_a.radians)*std::hypot(a.half.x,a.half.y);
    const auto spin_radius_b=std::abs(move_b.radians)*std::hypot(b.half.x,b.half.y);
    const auto angular_bound=spin_radius_a+spin_radius_b;
    const auto lower_gap=[&](const detail::Frame& left,const detail::Frame& right,Vector n) {
        return detail::projection_lower_bound(left,right,n,relative,move_a.radians,move_b.radians,
            spin_radius_a*std::abs(move_a.radians)+spin_radius_b*std::abs(move_b.radians));
    };
    // Keep an explicit gap margin to avoid over-advancing on a nearly tied axis.
    constexpr double margin=rotating_sweep_skin*.45;
    double fraction=0;
    Vector last_normal{};
    for(unsigned iteration=0;iteration<budget;++iteration) {
        const detail::Frame left(pose_at(a,move_a,fraction)),right(pose_at(b,move_b,fraction));
        const auto delta=right.center-left.center;
        double max_gap=-std::numeric_limits<double>::infinity(),safe=0;
        bool certifies_remaining=false;
        for(auto axis:{left.x,left.y,right.x,right.y}) {
            if(dot(delta,axis)<0) axis=axis*(-1);
            const auto gap=dot(delta,axis)-left.radius(axis)-right.radius(axis);
            if(gap>max_gap) {max_gap=gap;last_normal=axis;}
            if(gap<=rotating_sweep_skin) continue;
            const auto rate=angular_bound-dot(relative,axis);
            if(rate<=0) certifies_remaining=true;
            else {
                const auto advance=(gap-margin)/rate;
                if(advance>1-fraction) certifies_remaining=true;
                else safe=std::max(safe,advance);
            }
        }
        if(max_gap<=rotating_sweep_skin) {
            // A nonnegative start and strictly positive end of the
            // concave lower bound prove positive clearance at every t>0
            // in the prefix, including a separating exact touch at t=0.
            // Do not tolerate a negative start or skip a closing touch.
            if(fraction==0&&retry_after_release&&angular_bound>0&&max_gap>=0) {
                const auto lower=lower_gap(left,right,last_normal);
                const auto start=lower(0);
                double probe=.25;
                for(unsigned n=0;start>=0&&n<12;++n,probe*=.5) {
                    if(lower(probe)>2*rotating_sweep_skin) {
                        fraction=probe;
                        break;
                    }
                }
                if(fraction>0) continue;
            }
            return {fraction==0?SweepStatus::start_contact:SweepStatus::impact,fraction,last_normal,iteration+1};
        }
        if(certifies_remaining||fraction==1)
            return {SweepStatus::miss,1,last_normal,iteration+1};
        // A Taylor remainder bounds each rotating vertex's projected
        // acceleration by radius * omega^2. The max of the linearized
        // vertex supports is convex, so the resulting lower bound on
        // separation is concave in time. Positive endpoints certify the
        // whole interval on this fixed axis, not just its end pose.
        if(bound==SweepBound::local_projection&&iteration>=8&&iteration%4==0&&
           angular_bound>0&&safe<(1-fraction)*.5&&
           (std::abs(move_a.radians)+std::abs(move_b.radians))*(1-fraction)<=.125) {
            const auto lower=lower_gap(left,right,last_normal);
            const auto reaches=[&](double t) {return lower(t)>margin;};
            auto hi=1-fraction;
            if(reaches(hi)) return {SweepStatus::miss,1,last_normal,iteration+1};
            // Estimate a longer certified prefix without another SAT
            // evaluation. Never shorten the original certified advance.
            for(unsigned k=0;k<8;++k) {
                const auto mid=(safe+hi)*.5;
                if(reaches(mid)) safe=mid;
                else hi=mid;
            }
        }
        const auto next=std::min(1.0,fraction+safe);
        if(next<=fraction) return {SweepStatus::limited,fraction,last_normal,iteration+1};
        fraction=next;
    }
    return {SweepStatus::limited,fraction,last_normal,budget};
}
} // namespace black::two_d::rigid
