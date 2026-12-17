#include "ccd_fixture.h"
#include <iostream>
#include <stdexcept>

namespace r=black::two_d::rigid;
namespace s=r::sample;
static void check(bool passed,const char* why){if(!passed)throw std::runtime_error(why);}
static bool near(double a,double b,double e=.001){return std::abs(a-b)<=e;}
static void touching_wall() {
    const auto before=s::run_initial_contact(false);
    check(before.step.advanced&&near(before.crate.center.x,1.725)&&before.crate.velocity.x>119,
          "previous already-touching path did not tunnel");
    for(unsigned n:{1u,2u,4u}) {
        const auto after=s::run_initial_contact(true,0,120,false,n);
        check(after.step.advanced&&after.step.ccd_initial_pairs==1&&after.step.ccd_hits==0&&
              !after.step.first_impact&&after.step.ccd_unspent_fraction==0&&
              near(after.crate.center.x,-2.275)&&after.crate.velocity.x< -119,
              "pre-drift solve did not stop already-touching crate");
    }
    const auto after=s::run_initial_contact(true);
    std::cout<<"Touching crate: old x="<<before.crate.center.x
             <<"; pre-drift x="<<after.crate.center.x<<"\n";
}
static void separating_and_gap() {
    const auto separating=s::run_initial_contact(true,0,-120);
    check(separating.step.advanced&&separating.step.ccd_initial_pairs==1&&
          separating.step.ccd_hits==0&&near(separating.crate.center.x,-2.275)&&
          near(separating.crate.velocity.x,-120,1e-10),"separating contact added an impulse");
    const auto gap=s::run_initial_contact(true,.0002);
    check(gap.step.advanced&&gap.step.ccd_initial_pairs==0&&gap.step.ccd_hits==1&&
          gap.step.first_impact&&*gap.step.first_impact>0&&gap.crate.velocity.x< -119,
          "small positive gap was solved before its actual sweep");
}
static void same_pair_reentry() {
    const auto rentry=s::run_initial_contact(true,0,120,true);
    check(rentry.step.advanced&&rentry.step.ccd_initial_pairs==1&&rentry.step.ccd_hits==2&&
          rentry.step.first_impact&&near(*rentry.step.first_impact,.475,1e-4)&&
          rentry.step.ccd_unspent_fraction==0&&near(rentry.crate.center.x,-.375)&&
          rentry.crate.velocity.x< -119,"initial pair could not become a later sweep hit");
}
static void dynamic_pair() {
    for(bool reverse:{false,true}) {
        r::Config cfg;cfg.gravity={};cfg.substeps=1;cfg.moving_ccd=true;
        cfg.continuation_budget=3;cfg.initial_contact_pass=true;
        r::World world(cfg);
        const r::Box a{{-.5,0},{.5,.5},{150,0}},b{{.5,0},{.5,.5},{-150,0}};
        const r::Material elastic{0,1};
        const auto i=world.create(reverse?b:a,elastic).value();
        const auto j=world.create(reverse?a:b,elastic).value();
        const auto step=world.tick();
        const auto left=world.read(reverse?j:i).value(),right=world.read(reverse?i:j).value();
        check(step.advanced&&step.ccd_initial_pairs==1&&step.ccd_hits==0&&
              near(left.center.x,-3)&&near(right.center.x,3)&&near(left.velocity.x+right.velocity.x,0),
              "dynamic pair failed or depended on insertion order");
    }
}
static void resting() {
    r::Config cfg;cfg.substeps=1;cfg.moving_ccd=true;cfg.static_ccd=true;
    cfg.continuation_budget=3;cfg.initial_contact_pass=true;
    r::World world(cfg);
    (void)world.create({{0,.05},{4,.05},{},0}).value();
    const auto id=world.create({{0,-.5},{.5,.5}}).value();
    double drift=0,spin=0,speed=0,angle=0;
    for(int tick=0;tick<6000;++tick) {
        const auto step=world.tick();const auto b=world.read(id).value();
        drift=std::max(drift,std::abs(b.center.y+.5));
        spin=std::max(spin,std::abs(b.spin));
        angle=std::max(angle,std::abs(b.angle));
        speed=std::max(speed,std::abs(b.velocity.y));
        check(step.advanced&&step.ccd_unspent_fraction==0,"resting contact stalled");
    }
    std::cout<<"Resting fixture: 6000 ticks, peak center drift "<<drift
             <<", spin "<<spin<<", angle "<<angle<<", vertical speed "<<speed<<'\n';
    check(drift<.001&&angle<.005&&spin<.06&&speed<.03,"resting body drifted or jittered");
}
int main() try {
    touching_wall();separating_and_gap();same_pair_reentry();dynamic_pair();resting();
    std::cout<<"CCD initial contacts 5/5 scenario groups passed\n";
    return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
