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
static void deferred() {
    for(bool reverse:{false,true}) for(bool enabled:{false,true}) {
        r::Config cfg;cfg.gravity={};cfg.substeps=1;cfg.moving_ccd=true;cfg.static_ccd=true;
        cfg.continuation_budget=1;cfg.initial_contact_pass=true;cfg.profile_moving_ccd=true;
        cfg.advance_to_deferred_impact=enabled;
        r::World world(cfg);
        const r::Material elastic{0,1};
        const auto first=world.create({{reverse?2.:-2.,0},{.05,3},{},0},elastic).value();
        const auto second=world.create({{reverse?-2.:2.,0},{.05,3},{},0},elastic).value();
        const auto left=reverse?second:first;
        const auto actor=world.create({{0,0},{.25,.25},{600,0}},elastic).value();
        const auto witness=world.create({{0,8},{.25,.25},{60,0}}).value();
        const auto step=world.tick();
        const auto stop=step.ccd_caps[0];
        check(step.advanced&&step.ccd_event_limited==1&&step.ccd_hits==1&&
              stop.kind==r::CcdCap::event&&stop.a==left&&stop.b==actor&&stop.evaluations>0&&
              near(stop.from,.17,1e-5)&&near(stop.boundary,.51,1e-5),
              "wrong deferred collision telemetry");
        const auto pose=world.read(actor).value();
        check(near(stop.committed,enabled?.51:.17,1e-5)&&
              near(step.ccd_unspent_fraction,enabled?.49:.83,1e-5)&&near(pose.center.x,enabled?-1.7:1.7)&&
              pose.velocity.x< -599&&near(world.read(witness).value().center.x,enabled?.51:.17,1e-5),
              "deferred collision advanced through a wall or applied an extra impulse");
        if(enabled) {
            check(world.contacts().empty(),"deferred pose published contacts from an older pose");
            const auto follow=world.tick();
            check(follow.advanced&&follow.ccd_initial_pairs>0&&follow.ccd_hits==1&&
                  follow.first_impact&&near(*follow.first_impact,.34,1e-5),
                  "next tick did not solve the deferred impact before drifting");
        }
    }
    r::Config cfg;cfg.gravity={};cfg.substeps=1;cfg.moving_ccd=true;cfg.static_ccd=true;
    cfg.continuation_budget=1;cfg.initial_contact_pass=true;cfg.profile_moving_ccd=true;
    cfg.advance_to_deferred_impact=true;cfg.sweep_budget=1;
    r::World world(cfg);
    const auto wall=world.create({{2,0},{.05,3},{},0}).value();
    const auto actor=world.create({{0,0},{.25,.25},{600,0}}).value();
    const auto step=world.tick();const auto cap=step.ccd_caps[0];
    check(step.advanced&&step.ccd_limited==1&&step.ccd_event_limited==0&&step.ccd_hits==0&&
          cap.kind==r::CcdCap::sweep&&cap.a==wall&&cap.b==actor&&cap.from==0&&
          cap.committed==cap.boundary&&cap.boundary>0&&cap.evaluations==1&&
          world.read(actor).value().velocity.x==600,"sweep limit became an unchecked impact");
    bool rejected=false;
    try{r::Config c;c.advance_to_deferred_impact=true;r::World invalid(c);}
    catch(const std::invalid_argument&){rejected=true;}
    check(rejected,"deferred advancement accepted without initial contacts");
}
int main() try {
    moving_pair();multiple_hits();bounds();deferred();
    std::cout<<"CCD continuation 4/4 scenario groups passed\n";
    return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
