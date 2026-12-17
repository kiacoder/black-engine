#include "ccd_fixture.h"
#include <iostream>
#include <stdexcept>

namespace r=black::two_d::rigid;
static void check(bool passed,const char* why) {if(!passed) throw std::runtime_error(why);}
static bool near(double a,double b,double e=1e-4) {return std::abs(a-b)<=e;}
using Trial=r::sample::MovingComparisonState;
using r::sample::run_moving_comparison;
static void crossing() {
    // At 60 Hz the centers swap without endpoint overlap. A 2-unit surface
    // gap at 300 units/s closes at 6.666... ms, or fraction .4.
    const auto off=run_moving_comparison(false);
    check(off.step.advanced&&!off.step.first_impact&&off.left.center.x>off.right.center.x,"discrete control did not miss");
    for(unsigned n:{1u,2u,4u}) for(bool reversed:{false,true}) {
        const auto on=run_moving_comparison(true,n,reversed);
        check(on.step.advanced&&on.step.ccd_hits==1&&on.step.ccd_limited==0&&on.step.first_impact&&
              near(*on.step.first_impact,.4,1e-5),"moving contact timing");
        check(on.left.center.x<on.right.center.x&&on.left.velocity.x< -149&&on.right.velocity.x>149,
              "moving pair did not exchange momentum");
        check(near(on.left.velocity.x+on.right.velocity.x,0),"linear momentum changed");
    }
    const auto on=run_moving_comparison(true);
    check(near(on.witness.center.x,.4,1e-5),"distant dynamic body advanced on a different clock");
    std::cout<<"Head-on before: x="<<off.left.center.x<<","<<off.right.center.x
             <<"; after: x="<<on.left.center.x<<","<<on.right.center.x
             <<"; impact="<<*on.step.first_impact*1000/60<<" ms\n";
}
static void miss_and_limit() {
    const auto miss=run_moving_comparison(true,1,false,1.1);
    check(miss.step.advanced&&!miss.step.first_impact&&!miss.step.ccd_limited&&near(miss.witness.center.x,1)&&
          near(miss.left.center.x,1)&&near(miss.right.center.x,-1),"lateral near miss clipped");
    const auto limit=run_moving_comparison(true,1,false,0,1);
    check(limit.step.advanced&&!limit.step.first_impact&&limit.step.ccd_limited==1&&
          limit.right.center.x-limit.left.center.x>1&&near(limit.witness.center.x,.4,1e-5),
          "exhaustion did not retain safe shared pose");
}
static void rotation() {
    using namespace r::sample;
    const auto trial=[](bool enabled) {
        r::Config cfg; cfg.gravity={};cfg.substeps=1;cfg.moving_ccd=enabled;
        r::World world(cfg);
        auto b=ccd_wall(ThrowCase::spin); b.mass=1;
        const auto id=world.create(ccd_actor(ThrowCase::spin)).value();
        const auto other=world.create(b).value();
        const auto step=world.tick();
        return Trial{world.read(id).value(),world.read(other).value(),{},step};
    };
    const auto off=trial(false), on=trial(true);
    check(off.step.advanced&&off.right.velocity.y==0&&on.step.advanced&&on.step.ccd_hits==1&&
          on.step.first_impact&&near(*on.step.first_impact,.1772004,1e-4)&&
          on.right.velocity.y>0&&on.left.spin<off.left.spin,"pure spin moving-body contact");
}
static void earlier_static() {
    r::Config cfg; cfg.gravity={};cfg.substeps=1;cfg.moving_ccd=true;cfg.static_ccd=true;
    r::World world(cfg);
    // An unrelated lane strikes a thin wall before the two crates can meet.
    (void)world.create({{0,6},{.05,.8},{},0}).value();
    const auto wall_actor=world.create({{-1,6},{.2,.2},{240,0}}).value();
    const auto left=world.create({{-1.5,0},{.5,.5},{150,0}}).value();
    (void)world.create({{1.5,0},{.5,.5},{-150,0}}).value();
    const auto step=world.tick();
    check(step.advanced&&step.ccd_hits==1&&step.first_impact&&near(*step.first_impact,.1875,1e-5)&&
          world.read(wall_actor)->center.x<-.25&&near(world.read(left)->center.x,-1.03126,1e-4),
          "earlier wall hit lost to later moving pair");
}
int main() try {
    crossing(); miss_and_limit(); rotation(); earlier_static();
    std::cout<<"Moving CCD 4/4 scenario groups passed\n";
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n'; return 1;}
