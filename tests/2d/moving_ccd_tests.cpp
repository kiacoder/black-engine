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
static void timed_corner_recovery() {
    // Captured at the selected TOI of H-028's four-substep burst, tick 3.
    const r::Box a{{1.0892246500522871,-2.8851889455570245},{.36,.41},{},1.2,-.010995225379593878};
    const r::Box b{{.37659231043222413,-2.0587127042920326},{.36,.41},{},1.2,-.0069982097542987207};
    check(!r::box_manifold(a,b).count,"captured corner no longer reproduces the empty clip");
    const auto contact=r::detail::timed_corner_contact(a,b);
    const auto swapped=r::detail::timed_corner_contact(b,a);
    check(contact.count==1&&swapped.count==1&&near(contact.points[0].separation,.00005227758354,1e-10)&&
          near(r::dot(contact.normal,swapped.normal),-1,1e-10),"incorrect closest corner point");
    auto far=b;far.center=far.center+r::Vector{-.0001,.0001};
    check(!r::detail::timed_corner_contact(a,far).count&&
          !r::detail::timed_corner_contact(a,a).count,"corner accepted a wider gap or overlap");
    for(bool reverse:{false,true}) for(bool enabled:{false,true}) for(bool profiled:{false,true}) {
        r::Config cfg;cfg.gravity={};cfg.substeps=1;cfg.moving_ccd=true;
        cfg.continuation_budget=4;cfg.initial_contact_pass=true;cfg.profile_moving_ccd=profiled;
        cfg.recover_timed_corners=enabled;
        r::World world(cfg);
        const r::Box left{{0,0},{.5,.5},{}}, right{{1.4,1.4},{.5,.5},{-180,-180}};
        const auto first=world.create(reverse?right:left,{0,1}).value();
        const auto second=world.create(reverse?left:right,{0,1}).value();
        const auto step=world.tick();
        const auto l=world.read(reverse?second:first).value();
        const auto r_=world.read(reverse?first:second).value();
        const auto& c=step.ccd_contact_work;
        check(step.advanced&&step.ccd_hits==1&&step.ccd_unspent_fraction==0&&
              c.recovered_corners==(enabled&&profiled?1u:0u)&&c.selected_missing==(!enabled&&profiled?1u:0u),
              "corner recovery accounted for the wrong contacts");
        if(enabled) check(l.center.x<r_.center.x&&l.velocity.x<-179&&near(r_.velocity.x,0),
                          "corner recovery did not exchange momentum");
        else check(l.center.x>r_.center.x&&l.velocity.x==0,"corner control should pass through");
        std::cout<<"Timed corner "<<(reverse?"reversed ":"forward ")<<(enabled?"recovered":"baseline")
                 <<": centers "<<l.center.x<<','<<r_.center.x<<"\n";
    }
}
int main() try {
    crossing(); miss_and_limit(); rotation(); earlier_static(); timed_corner_recovery();
    std::cout<<"Moving CCD 5/5 scenario groups passed\n";
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n'; return 1;}
