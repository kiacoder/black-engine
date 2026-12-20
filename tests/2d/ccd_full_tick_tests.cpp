// Agent C (dot), independent BC-002\ccd_full_tick.cpp fixture; promoted unchanged except this provenance note.
#include "rigid_world2d.h"
#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>

namespace r=black::two_d::rigid;
constexpr double distance_per_tick=8.0, start=-5.3, half_box=.25, half_wall=.05;
constexpr double hit_fraction=(-half_box-half_wall-start)/distance_per_tick;

bool fixture(unsigned substeps, bool vertical, bool enabled) {
    r::Config cfg; cfg.gravity={}; cfg.substeps=substeps; cfg.static_ccd=enabled; cfg.capacity=2;
    const auto reflect=[vertical](double along,double across) -> r::Vector {
        return vertical?r::Vector{across,along}:r::Vector{along,across};
    };
    r::World world(cfg);
    const auto wall=world.create(r::Box{{},reflect(half_wall,2.4),{},0});
    const auto actor=world.create(r::Box{reflect(start,.25),{half_box,half_box},
                                       reflect(distance_per_tick*60,0),1});
    if(!wall || !actor) return false;
    const auto step=world.tick();
    const auto body=world.read(*actor);
    if(!step.advanced || !body) return false;
    const double center=vertical?body->center.y:body->center.x;
    const double velocity=vertical?body->velocity.y:body->velocity.x;
    const double t=step.first_impact.value_or(-1);
    // Each legacy sample falls on a clear pose even though the continuous path crosses.
    // The enabled case reports time over the full tick, not this substep.
    const bool clear=!r::box_manifold(*body,*world.read(*wall),0).count;
    const bool passed=enabled
        ? step.ccd_hits==1 && step.ccd_limited==0 && step.first_impact
          && std::abs(t-hit_fraction)<=1.0e-5 && center<=-half_box-half_wall+1.0e-4
          && std::abs(velocity)<1.0
        : step.ccd_hits==0 && step.ccd_limited==0 && !step.first_impact
          && std::abs(center-(start+distance_per_tick))<1e-8 && clear;
    std::cout << std::setprecision(9) << "substeps=" << substeps << " axis=" << (vertical?'y':'x')
              << " ccd=" << enabled << " first=" << t << " center=" << center
              << " normal_velocity=" << velocity << " " << (passed?"PASS":"FAIL") << '\n';
    return passed;
}
int main() {
    unsigned cases=0,passed=0;
    for(const auto steps:std::array{1u,2u,4u})
        for(bool vertical:{false,true})
            for(bool enabled:{false,true}) {
                ++cases;
                if(fixture(steps,vertical,enabled)) ++passed;
            }
    std::cout << passed << "/" << cases << " analytic full-tick CCD cases" << '\n';
    return passed==cases?0:1;
}
