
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
                                                        SweepBound bound=SweepBound::global_radius) noexcept {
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
        if(max_gap<=rotating_sweep_skin)
            return {fraction==0?SweepStatus::start_contact:SweepStatus::impact,fraction,last_normal,iteration+1};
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
            const auto axis=last_normal;
            const auto lx=dot(left.x,axis),ly=dot(left.y,axis);
            const auto rx=dot(right.x,axis),ry=dot(right.y,axis);
            const auto position=dot(delta,axis),velocity=dot(relative,axis);
            const auto acceleration=spin_radius_a*std::abs(move_a.radians)+
                                    spin_radius_b*std::abs(move_b.radians);
            const auto reaches=[&](double t) {
                const auto ls=move_a.radians*t,rs=move_b.radians*t;
                const auto left_support=left.half.x*std::abs(lx+ly*ls)+left.half.y*std::abs(ly-lx*ls);
                const auto right_support=right.half.x*std::abs(rx+ry*rs)+right.half.y*std::abs(ry-rx*rs);
                return position+velocity*t-left_support-right_support-.5*acceleration*t*t>margin;
            };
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
