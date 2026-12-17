
#include "ccd_fixture.h"
#include <iostream>
#include <random>
#include <stdexcept>

namespace r=black::two_d::rigid;
namespace s=r::sample;
static void check(bool passed,const char* why) { if(!passed) throw std::runtime_error(why); }
static bool near(double a,double b,double e=1e-5) {return std::abs(a-b)<=e;}
static void analytic() {
    const r::Box a{{-4,0},{.5,.3}}, b{{0,0},{.05,3},{},0};
    const auto h=r::sweep_rotating_boxes(a,{{8,0},0},b,{});
    check(h.status==r::SweepStatus::impact&&near(h.fraction,(4-.55)/8)&&near(h.normal.x,1),
          "linear analytic time of impact");
    const auto reverse=r::sweep_rotating_boxes(b,{},a,{{8,0},0});
    check(reverse.status==h.status&&near(reverse.fraction,h.fraction)&&near(reverse.normal.x,-1),
          "A/B ordering changed linear impact");
    const auto parallel=r::sweep_rotating_boxes(a,{{0,60},0},b,{});
    check(parallel.status==r::SweepStatus::miss,"parallel side motion false hit");
    const auto relative=r::sweep_rotating_boxes(a,{{2,0},0},b,{{-6,0},0});
    check(relative.status==h.status&&near(relative.fraction,h.fraction),"relative translation not used");
}
static void pure_spin() {
    const auto a=s::ccd_actor(s::ThrowCase::spin), b=s::ccd_wall(s::ThrowCase::spin);
    const r::SpinMotion m{{},std::numbers::pi_v<double>};
    check(!r::box_manifold(a,b,0).count&&!r::box_manifold(r::pose_at(a,m,1),b,0).count,
          "pure spin endpoints weren't separated");
    const auto h=r::sweep_rotating_boxes(a,m,b,{});
    const double contact=std::asin((.64-.035)/std::hypot(.92,.14))-std::atan2(.14,.92);
    check(h.status==r::SweepStatus::impact&&near(h.fraction,contact/std::numbers::pi_v<double>,.0001),
          "pure angular sweep missed analytic root");
    check(near(h.normal.y,1),"floor normal not pointing into wall");
}
static void fixture_worlds() {
    for(const auto scenario:{s::ThrowCase::toss,s::ThrowCase::spin}) {
        const auto result=s::compare_ccd(scenario);
        const auto wall=s::ccd_wall(scenario);
        check(result.before.advanced&&result.after.advanced&&result.before.ccd_hits==0&&
              result.after.ccd_hits==1&&result.after.ccd_limited==0&&result.after.first_impact,
              "world opt-in did not catch impact");
        check(r::box_manifold(result.discrete,wall,0).count==0,"legacy test did not jump clean across time window");
        const auto stop=r::box_manifold(result.continuous,wall,.001);
        check(stop.count>0,"continuous body is not on the near side");
        for(std::size_t n=0;n<stop.count;++n)
            check(stop.points[n].separation>-.0002,"continuous body leaked into wall");
        if(scenario==s::ThrowCase::toss)
            check(result.discrete.center.x>4&&result.continuous.center.x<-.3&&
                  result.continuous.velocity.x<450,"fast toss didn't hit and change velocity");
        else
            check(std::abs(result.discrete.angle)>3&&std::abs(result.continuous.angle)<1&&
                  result.continuous.spin<180,"spin did not stop at first strike");
    }
}
static void guards_and_budget() {
    const auto a=s::ccd_actor(s::ThrowCase::spin), b=s::ccd_wall(s::ThrowCase::spin);
    const r::SpinMotion m{{},std::numbers::pi_v<double>};
    const auto short_=r::sweep_rotating_boxes(a,m,b,{},1);
    check(short_.status==r::SweepStatus::limited&&short_.fraction>0&&short_.fraction<.2,
          "budget did not preserve safe partial advance");
    for(unsigned n=0;n<=100;++n)
        check(!r::box_manifold(r::pose_at(a,m,short_.fraction*n/100),b,0).count,"unsafe budget advance");
    check(r::sweep_rotating_boxes(a,m,b,{},0).status==r::SweepStatus::invalid,"zero budget");
    auto overlap=a; overlap.center=b.center;
    check(r::sweep_rotating_boxes(overlap,m,b,{}).status==r::SweepStatus::start_contact,
          "initial overlap wasn't distinguished");
    check(r::sweep_rotating_boxes(a,{{},std::numeric_limits<double>::quiet_NaN()},b,{}).status==
          r::SweepStatus::invalid,"NaN accepted");
    r::Config cfg; cfg.gravity={};cfg.substeps=1;cfg.static_ccd=true;cfg.sweep_budget=1;
    r::World w(cfg); (void)w.create(b).value(); const auto id=w.create(a).value();
    const auto limited=w.tick();
    check(limited.advanced&&limited.ccd_limited==1&&!limited.first_impact&&
          near(w.read(id)->angle,short_.fraction*m.radians),"world did not clip unproven motion");
}
static void sampled_oracle() {
    std::mt19937 rng(84943);
    unsigned crossings=0;
    const auto unit=[&](){return double(rng()%1001)/1000;};
    for(unsigned sample=0;sample<160;++sample) {
        const r::Box a{{-2,.9*(unit()-.5)},{.2+unit(),.15+unit()*.55},{},1,(unit()-.5)*2};
        const r::Box b{{0,0},{.03+unit()*.13,1.3},{},0,unit()-.5};
        const r::SpinMotion ma{{4.1,(unit()-.5)*2},(unit()-.5)*17},mb{{0,(unit()-.5)*.8},(unit()-.5)*4};
        if(r::box_manifold(a,b).count) continue;
        const auto h=r::sweep_rotating_boxes(a,ma,b,mb);
        for(unsigned n=1;n<=400;++n) {
            const double t=double(n)/400;
            if(r::box_manifold(r::pose_at(a,ma,t),r::pose_at(b,mb,t),0).count) {
                ++crossings;
                check((h.status==r::SweepStatus::impact||h.status==r::SweepStatus::limited)&&
                      h.fraction<=t+1e-7,"sampled overlap occurred before CCD stop");
                break;
            }
        }
    }
    check(crossings>110,"oracle did not cover enough crossing paths");
    std::cout<<crossings<<" seeded overlapping trajectories checked; ";
}
static void nearer_wall_wins() {
    const auto run=[](bool reverse) {
        r::Config cfg; cfg.static_ccd=true; cfg.substeps=1; cfg.gravity={};
        r::World w(cfg);
        auto near_=s::ccd_wall(s::ThrowCase::toss),far_=near_;
        near_.center.x=-1; far_.center.x=1;
        (void)w.create(reverse?far_:near_).value(); (void)w.create(reverse?near_:far_).value();
        const auto id=w.create(s::ccd_actor(s::ThrowCase::toss)).value();
        const auto result=w.tick();
        check(result.advanced&&result.ccd_hits==1&&result.first_impact&&
              w.read(id)->center.x<-1.35,"earlier wall was skipped");
        return *result.first_impact;
    };
    check(run(false)==run(true),"earliest hit depended on wall insertion order");
}
int main() {
    using Test=void(*)();
    const std::array<Test,6> tests{analytic,pure_spin,fixture_worlds,guards_and_budget,sampled_oracle,nearer_wall_wins};
    for(std::size_t i=0;i<tests.size();++i)
        try{tests[i]();} catch(const std::exception& e){std::cerr<<"case "<<i+1<<": "<<e.what()<<'\n'; return 1;}
    std::cout<<"rotating CCD "<<tests.size()<<"/"<<tests.size()<<'\n';
}
