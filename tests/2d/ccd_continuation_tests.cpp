#include "ccd_fixture.h"
#include <iostream>
#include <stdexcept>

namespace r=black::two_d::rigid;
static void check(bool passed,const char* why) {if(!passed) throw std::runtime_error(why);}
static bool near(double a,double b,double e=.001) {return std::abs(a-b)<=e;}
static void moving_pair() {
    const auto clipped=r::sample::run_moving_comparison(true);
    for(unsigned n:{1u,2u,4u}) for(bool reversed:{false,true}) {
        const auto completed=r::sample::run_moving_comparison(true,n,reversed,0,48,1);
        check(completed.step.advanced&&completed.step.ccd_hits==1&&completed.step.first_impact&&
              near(*completed.step.first_impact,.4,1e-5)&&!completed.step.ccd_event_limited&&
              !completed.step.ccd_limited&&completed.step.ccd_unspent_fraction==0,"head-on did not finish its tick");
        check(near(completed.left.center.x,-2)&&near(completed.right.center.x,2)&&
              near(completed.witness.center.x,1),"remaining drift omitted or ran twice");
        check(near(completed.left.velocity.x,-150,.03)&&near(completed.right.velocity.x,150,.03),
              "equal-mass response changed");
    }
    const auto continued=r::sample::run_moving_comparison(true,1,false,0,48,1);
    std::cout<<"After one tick: first-hit clip "<<clipped.left.center.x<<","<<clipped.right.center.x
             <<"; continued "<<continued.left.center.x<<","<<continued.right.center.x<<"\n";
}
struct Result {r::Box body,witness; r::Step step;};
static Result ricochet(unsigned events,unsigned sweep=48,unsigned substeps=1) {
    r::Config cfg; cfg.gravity={0,6}; cfg.substeps=substeps;
    cfg.moving_ccd=true;cfg.static_ccd=true;cfg.continuation_budget=events;cfg.sweep_budget=sweep;
    r::World world(cfg);
    const r::Material elastic{0,1};
    (void)world.create({{-2,0},{.05,3},{},0},elastic).value();
    (void)world.create({{2,0},{.05,3},{},0},elastic).value();
    const auto id=world.create({{0,0},{.25,.25},{600,0}},elastic).value();
    const auto witness=world.create({{0,8},{.25,.25},{60,0}}).value();
    const auto step=world.tick();
    return {world.read(id).value(),world.read(witness).value(),step};
}
static void multiple_hits() {
    // At 600 units/s, the first wall is 1.7 away and later hits
    // are 3.4 apart. End x = +1.7 - (10 - 1.7 - 3.4 - 3.4) = +.2.
    for(unsigned n:{1u,2u,4u}) {
        const auto done=ricochet(3,48,n);
        check(done.step.advanced&&done.step.ccd_hits==3&&done.step.first_impact&&
              near(*done.step.first_impact,.17,1e-5)&&!done.step.ccd_event_limited&&
              done.step.ccd_unspent_fraction==0,"three impacts must fit in one tick");
        check(near(done.body.center.x,.2,.004)&&near(done.body.velocity.x,-600,.04),"three-bounce end state");
        check(near(done.witness.center.x,1)&&near(done.witness.velocity.y,.1,1e-9),
              "gravity applied more than once or witness drift clipped");
    }
}
static void bounds() {
    const auto capped=ricochet(1);
    check(capped.step.advanced&&capped.step.ccd_hits==1&&capped.step.ccd_event_limited==1&&
          capped.step.ccd_limited==0&&near(capped.step.ccd_unspent_fraction,.83,1e-5)&&
          near(capped.body.center.x,1.7)&&capped.body.velocity.x<0&&near(capped.witness.center.x,.17),
          "event cap must stop at last resolved pose");
    const auto short_=ricochet(3,1);
    check(short_.step.advanced&&short_.step.ccd_hits==0&&short_.step.ccd_limited==1&&
          short_.step.ccd_event_limited==0&&short_.step.ccd_unspent_fraction>.82&&
          short_.body.center.x<1.7&&short_.body.velocity.x>0,
          "sweep cap must stop at the certified pre-contact pose");
    bool rejected=false;
    try{r::Config c; c.moving_ccd=true;c.continuation_budget=9;r::World world(c);}
    catch(const std::invalid_argument&){rejected=true;}
    check(rejected,"unbounded event budget accepted");
}
int main() try {
    moving_pair();multiple_hits();bounds();
    std::cout<<"CCD continuation 3/3 scenario groups passed\n";
    return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
