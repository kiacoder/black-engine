
#include "physics_sandbox.h"
#include "fixed_step2d.h"
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>

namespace p=black::two_d::physics;
using namespace black::two_d;
static void check(bool passed,const char* why) { if (!passed) throw std::runtime_error(why); }
static bool near(double a,double b,double tol=1e-6) { return std::abs(a-b)<=tol; }
static p::Config still() { p::Config c; c.gravity={}; return c; }
static p::BodyId add(p::World& w,p::Body body) {
    auto id=w.create(body);
    check(id.has_value(),"body creation");
    return id.value();
}
static p::Step step(p::World& w) {
    const auto r=w.tick(); check(r.status==p::Status::advanced,"step did not advance"); return r;
}
static void lifecycle() {
    auto cfg=still(); cfg.body_capacity=2;
    p::World w(cfg);
    const auto wall=add(w,{{2,0}});
    const auto ball=add(w,{{0,0},{.5,.5},{},1});
    check(!w.create({{4,0}}),"capacity ignored");
    check(!w.teleport(ball,{2,0})&&!w.impulse(wall,{1,0}),"invalid write accepted");
    check(!w.impulse(ball,{std::numeric_limits<double>::quiet_NaN(),0}),"nonfinite impulse accepted");
    check(w.destroy(ball)&&!w.destroy(ball)&&!w.read(ball),"stale handle accepted");
    check(add(w,{{0,0},{.5,.5},{},1})>ball,"handle reused");
    check(!w.create({{}, {1,0}}),"invalid shape accepted");
    bool threw=false;
    try { auto bad=still(); bad.seconds_per_tick=0; const p::World invalid(bad); }
    catch (const std::invalid_argument&) { threw=true; }
    check(threw,"invalid timestep accepted");
}
static void integration() {
    p::World w;
    const auto id=add(w,{{0,0},{.5,.5},{},2});
    check(w.impulse(id,{8,0}),"valid impulse refused");
    for(int i=0;i<60;++i) step(w);
    const auto b=w.read(id).value();
    check(near(b.center.x,4)&&near(b.velocity.y,9.81)&&near(b.center.y,9.81*61/120),
          "incorrect semi-implicit integration");
}
static void tunnel_and_bounce() {
    p::World w(still());
    const auto wall=add(w,{{5,0},{.01,2},{},0,1});
    const auto b=add(w,{{0,0},{.1,.1},{1200,0},1,1});
    check(step(w).contacts==1,"fast body tunneled");
    const auto snapshot=w.read(b).value();
    const auto c=w.contacts().front();
    check(snapshot.velocity.x==-1200&&near(snapshot.center.x,-10.22),"bad reflected trajectory");
    check(c.a==wall&&c.b==b&&c.normal.x==1&&near(c.normal_impulse,2400)&&
          near(c.tick_fraction,4.89/20),"bad impact evidence");
}
static void equal_mass() {
    p::World w(still());
    const auto a=add(w,{{-1,0},{.25,.25},{60,0},2,1});
    const auto b=add(w,{{1,0},{.25,.25},{-60,0},2,1});
    check(step(w).contacts==1,"dynamic pair missed");
    check(near(w.read(a)->velocity.x,-60)&&near(w.read(b)->velocity.x,60),
          "elastic response did not conserve momentum/energy");
}
static void unequal_mass() {
    p::World w(still());
    const auto a=add(w,{{-1,0},{.25,.25},{120,0},1});
    const auto b=add(w,{{1,0},{.25,.25},{0,0},3});
    check(step(w).contacts==1,"inelastic pair missed");
    check(near(w.read(a)->velocity.x,30)&&near(w.read(b)->velocity.x,30),
          "inelastic response did not conserve momentum");
}
static void filtering() {
    p::World w(still());
    add(w,{{2,0},{.2,1},{},0,0,.4,{2,1}});
    const auto b=add(w,{{0,0},{.1,.1},{300,0},1,0,.4,{1,1}});
    check(step(w).contacts==0&&near(w.read(b)->center.x,5),"filter was not bilateral");
}
static void resting_and_friction() {
    p::World w;
    add(w,{{0,3},{20,1},{},0,0,1});
    const auto body=add(w,{{0,1.5},{.5,.5},{2,0},1,1,1});
    for (int i=0;i<600;++i) step(w);
    const auto b=w.read(body).value();
    check(near(b.center.y,1.5)&&near(b.velocity.y,0)&&near(b.velocity.x,0)&&b.center.x>0,
          "resting contact or friction unstable");
}
static void tangent_and_separation() {
    p::World w(still());
    add(w,{{0,2},{2,1}});
    const auto a=add(w,{{0,.5},{.5,.5},{30,0},1});
    check(step(w).contacts==0&&near(w.read(a)->center.x,.5),"tangent sticks");
    check(w.impulse(a,{0,-30}),"separation impulse failed");
    check(step(w).contacts==0&&near(w.read(a)->center.y,0),"separating contact sticks");
}
static void corner() {
    p::World w(still());
    add(w,{{2,0},{.1,4},{},0,0,0});
    add(w,{{0,2},{4,.1},{},0,0,0});
    const auto b=add(w,{{0,0},{.2,.2},{300,300},1,0,0});
    check(step(w).contacts==2,"corner needs two normals");
    check(near(w.read(b)->center.x,1.7)&&near(w.read(b)->center.y,1.7)&&
          near(w.read(b)->velocity.x,0)&&near(w.read(b)->velocity.y,0),"corner penetrated");
}
static void rollback() {
    auto c=still(); c.contact_budget=1;
    p::World w(c);
    add(w,{{2,0},{.1,5},{},0,1,0});
    add(w,{{-2,0},{.1,5},{},0,1,0});
    const auto b=add(w,{{0,0},{.1,.1},{900,0},1,1,0});
    const auto before=w.read(b).value();
    const auto r=w.tick();
    check(r.status==p::Status::contact_budget&&r.contacts==0&&w.contacts().empty(),
          "contact budget not reported");
    check(w.read(b)->center.x==before.center.x&&w.read(b)->velocity.x==before.velocity.x,
          "partial budget-failed state escaped");
    // A failed tick must retain previously published contacts, not just an
    // initially empty event list. At 300 units/s the first tick hits one
    // wall, while the next would hit both walls within the same tick.
    p::World published(c);
    const auto right=add(published,{{2,0},{.1,5},{},0,1,0});
    const auto left=add(published,{{-2,0},{.1,5},{},0,1,0});
    const auto moving=add(published,{{0,0},{.1,.1},{300,0},1,1,0});
    check(step(published).contacts==1,"rollback fixture needs a published contact");
    const auto last=published.contacts();
    const auto event=last.front();
    const std::array ids{right,left,moving};
    std::array<p::Body,3> snapshot{};
    for(std::size_t i=0;i<ids.size();++i) snapshot[i]=published.read(ids[i]).value();
    const auto same_vector=[](p::Vector a,p::Vector b) {
        return a.x==b.x&&a.y==b.y;
    };
    for(int attempt=0;attempt<2;++attempt) {
        const auto fail=published.tick();
        check(fail.status==p::Status::contact_budget&&fail.contacts==0&&
              fail.resting_bodies==0,"expected repeated budget failure");
        for(std::size_t i=0;i<ids.size();++i) {
            const auto actual=published.read(ids[i]).value();
            const auto& prior=snapshot[i];
            check(same_vector(actual.center,prior.center)&&same_vector(actual.half,prior.half)&&
                  same_vector(actual.velocity,prior.velocity)&&actual.mass==prior.mass&&
                  actual.bounce==prior.bounce&&actual.friction==prior.friction&&
                  actual.filter.category==prior.filter.category&&actual.filter.mask==prior.filter.mask,
                  "failed tick changed a published body");
        }
        const auto retained=published.contacts();
        check(retained.size()==1&&retained.data()==last.data(),"failed tick replaced published contact view");
        const auto& e=retained.front();
        check(e.a==event.a&&e.b==event.b&&same_vector(e.normal,event.normal)&&
              e.tick_fraction==event.tick_fraction&&e.normal_impulse==event.normal_impulse,
              "failed tick changed a published contact");
    }
    check(published.impulse(moving,{300,0}),"rollback recovery impulse");
    check(step(published).contacts==0&&published.contacts().empty(),
          "successful tick after failure did not publish fresh contacts");

    p::World limited(still());
    const auto fast=add(limited,{{999999,0},{.1,.1},{800,0},1});
    check(limited.tick().status==p::Status::numeric_limit&&limited.read(fast)->center.x==999999,
          "numeric overflow was committed");
}
static void replay_fixed_ticks() {
    p::World a,b;
    add(a,{{0,8},{100,1}}); add(b,{{0,8},{100,1}});
    const auto x=add(a,{{0,0},{.5,.5},{1,0},1,.7,.1});
    const auto y=add(b,{{0,0},{.5,.5},{1,0},1,.7,.1});
    FixedStep2D clock_a(a.seconds_per_tick()),clock_b(b.seconds_per_tick());
    for (int frame=0;frame<300;++frame) {
        const auto run=[](p::World& w,FixedStep2D& clock,double dt) {
            for (std::uint32_t i=clock.advance(dt).steps;i>0;--i) step(w);
        };
        run(a,clock_a,a.seconds_per_tick());
        run(a,clock_a,a.seconds_per_tick());
        run(b,clock_b,b.seconds_per_tick()*2);
        const auto l=a.read(x).value(),r=b.read(y).value();
        check(l.center.x==r.center.x&&l.center.y==r.center.y&&l.velocity.y==r.velocity.y,
              "frame batching affected simulation");
    }
}
static void randomized_conservation() {
    std::mt19937 rng(39225);
    for (int i=0;i<300;++i) {
        const double a_mass=1+double(rng()%30),b_mass=1+double(rng()%30);
        const double a_speed=120+double(rng()%1000),b_speed=-120-double(rng()%1000);
        const double momentum=a_mass*a_speed+b_mass*b_speed;
        const double energy=a_mass*a_speed*a_speed+b_mass*b_speed*b_speed;
        p::World w(still());
        const auto a=add(w,{{-1,0},{.2,.2},{a_speed,0},a_mass,1,0});
        const auto b=add(w,{{1,0},{.2,.2},{b_speed,0},b_mass,1,0});
        check(step(w).contacts==1,"random impact missed");
        const auto x=w.read(a)->velocity.x,y=w.read(b)->velocity.x;
        check(near(a_mass*x+b_mass*y,momentum)&&near(a_mass*x*x+b_mass*y*y,energy,1e-5),
              "random impact failed invariants");
    }
}
static void workbench_rooms() {
    namespace sample=p::sample;
    sample::Sandbox sandbox;
    for(const auto room:{sample::Room::material,sample::Room::impact,sample::Room::thin_wall,sample::Room::stacks}) {
        sandbox.reset(room);
        for(int i=0;i<1200;++i) sandbox.tick();
        check(sandbox.last()==p::Status::advanced&&sandbox.hits()>0,"workbench scene failed endurance");
    }
}
static void small_world_budget() {
    p::World world(still());
    for (int i=0;i<64;++i) add(world,{{double(i)*4,0},{.5,.5},{1,0},1});
    for (int i=0;i<300;++i) {
        const auto report=step(world);
        check(report.pair_checks==2016&&report.contacts==0,"unexpected pair work");
    }
}
static p::Config stacks() { p::Config c; c.grounded_stacks=true; return c; }
static void tower_comparison() {
    auto c=stacks(); c.contact_budget=24;
    p::World revised(c);
    c.grounded_stacks=false;
    p::World original(c);
    std::array<p::BodyId,12> crates{};
    add(original,{{0,1},{5,.5}});
    add(revised,{{0,1},{5,.5}});
    for(std::size_t n=0;n<crates.size();++n) {
        const p::Body crate{{0,-static_cast<double>(n)},{.5,.5},{},1};
        add(original,crate);
        crates[n]=add(revised,crate);
    }
    const auto baseline=original.tick();
    check(baseline.status==p::Status::contact_budget,"baseline comparison fixture changed");
    for(int tick=0;tick<6000;++tick) {
        const auto r=step(revised);
        check(r.resting_bodies==crates.size()&&r.contacts==0,"resting tower did solver work");
    }
    for(std::size_t n=0;n<crates.size();++n) {
        const auto b=revised.read(crates[n]).value();
        check(b.center.y==-static_cast<double>(n)&&b.velocity.y==0,"tower drifted");
    }
}
static void loaded_tower() {
    auto c=stacks(); c.contact_budget=16;
    p::World w(c);
    // Reverse insert order: support must derive from geometry, not body ID.
    const auto drop=add(w,{{0,-8},{.5,.5},{},3});
    for(int y=-4;y<=0;++y) add(w,{{0,double(y)},{.5,.5},{},1});
    add(w,{{0,1},{5,.5}});
    std::size_t impacts=0;
    for(int i=0;i<600;++i) impacts+=step(w).contacts;
    check(impacts==1&&near(w.read(drop)->center.y,-5)&&w.read(drop)->velocity.y==0,
          "falling load did not settle on an anchored tower");
    check(w.impulse(drop,{0,-6}),"wake impulse rejected");
    step(w);
    check(w.read(drop)->velocity.y<0&&w.read(drop)->center.y<-5,"impulse did not wake crate");
}
static void removed_support_and_masks() {
    p::World w(stacks());
    const auto floor=add(w,{{0,1},{5,.5}});
    const auto lower=add(w,{{0,0},{.5,.5},{},1});
    const auto upper=add(w,{{0,-1},{.5,.5},{},1});
    const auto filtered=add(w,{{3,0},{.5,.5},{},1,0,.4,{2,2}});
    check(step(w).resting_bodies==2&&w.read(filtered)->center.y>0,"invalid filtered support");
    check(w.destroy(floor),"floor remove failed");
    check(step(w).resting_bodies==0&&w.read(upper)->center.y>-1&&w.read(lower)->center.y>0,
          "sleep persisted after floor removal");
}
static void axis_and_ledge() {
    auto c=stacks(); c.gravity={-9.81,0};
    p::World w(c);
    add(w,{{-1,0},{.5,2}});
    const auto held=add(w,{{0,0},{.5,.5},{},1});
    const auto ledge=add(w,{{0,2.5},{.5,.5},{},1});
    check(step(w).resting_bodies==1&&w.read(held)->center.x==0&&w.read(ledge)->center.x<0,
          "horizontal or edge-only support was misclassified");
    c.gravity={1,1};
    p::World diagonal(c);
    add(diagonal,{{0,1},{2,.5}});
    const auto moving=add(diagonal,{{0,0},{.5,.5},{},1});
    check(step(diagonal).resting_bodies==0&&diagonal.read(moving)->center.x>0,
          "diagonal gravity incorrectly slept");
}
static void ungrounded_impacts_keep_mass_response() {
    p::World falling(stacks());
    const auto a=add(falling,{{0,0},{.5,.5},{0,120},1,0,0});
    const auto b=add(falling,{{0,2},{.5,.5},{},1,0,0});
    check(step(falling).contacts==1&&near(falling.read(a)->velocity.y,60+9.81/60)&&
          near(falling.read(b)->velocity.y,60+9.81/60),"unanchored pair lost momentum");
    p::World side(stacks());
    add(side,{{0,1},{5,.5},{},0,0,0});
    const auto box=add(side,{{0,0},{.5,.5},{},1,0,0});
    add(side,{{-2,.0},{.5,.5},{120,0},1,0,0});
    step(side);
    check(near(side.read(box)->velocity.x,60),"side impact did not wake supported crate");
}
static void static_anchors_are_not_resting_bodies() {
    for(const p::Vector axis : std::array<p::Vector,4>{{{0,1},{0,-1},{1,0},{-1,0}}}) {
        auto c=stacks(); c.gravity=axis*9.81;
        p::World w(c);
        const p::Vector side{-axis.y,axis.x};
        const auto anchor=add(w,{axis,{.5,.5}});
        add(w,{side*4+axis,{.5,.5}});
        add(w,{side*8-axis,{.5,.5}});
        check(!w.create({side*12,{.5,.5},axis,0}),"moving static accepted");
        check(!w.impulse(anchor,axis),"static impulse accepted");
        check(step(w).resting_bodies==0,"static-only world counted resting bodies");
        const auto held=add(w,{{},{.5,.5},{},1});
        const auto edge=add(w,{side*5,{.5,.5},{},1});
        const auto wrong_side=add(w,{side*8,{.5,.5},{},1});
        const auto air=add(w,{side*12,{.5,.5},{},1});
        const auto r=step(w);
        check(r.resting_bodies==1&&r.contacts==0,"static anchor counted or unsupported body held");
        check(p::dot(w.read(held)->center,axis)==0,"supported body moved");
        for(const auto id : {edge,wrong_side,air}) {
            check(near(p::dot(w.read(id)->velocity,axis),9.81*c.seconds_per_tick),
                  "unsupported body did not accelerate");
            check(p::dot(w.read(id)->center,axis)>0,"unsupported body did not move");
        }
        check(p::dot(w.read(anchor)->center,axis)==1&&p::dot(w.read(anchor)->velocity,axis)==0,
              "static anchor was moved");
    }
}
static void contact_view_mutation_contract() {
    auto c=still(); c.body_capacity=4;
    p::World w(c);
    const auto wall=add(w,{{2,0},{.5,2}});
    const auto ball=add(w,{{0,0},{.5,.5},{120,0},1});
    check(step(w).contacts==1&&w.contacts().size()==1,"expected committed impact");
    const auto saved=w.contacts().front();
    check(!w.create({{}, {0,1}}),"invalid creation accepted");
    check(!w.create({w.read(ball)->center,{.5,.5},{},1}),"overlap accepted");
    check(!w.destroy({999})&&!w.impulse(wall,{1,0})&&!w.teleport(ball,{2,0}),
          "invalid mutation accepted");
    check(w.contacts().size()==1&&w.contacts().front().a==saved.a&&
          w.contacts().front().b==saved.b&&w.contacts().front().normal.x==saved.normal.x&&
          w.contacts().front().normal.y==saved.normal.y&&
          w.contacts().front().tick_fraction==saved.tick_fraction&&
          w.contacts().front().normal_impulse==saved.normal_impulse,
          "rejected mutation erased or changed committed contact");
    add(w,{{10,10}});
    check(w.contacts().empty(),"successful creation did not invalidate contact view");
    check(step(w).contacts==0&&w.contacts().empty(),"new tick returned stale contacts");
}
int main() {
    using Test=void(*)();
    const std::array<Test,21> cases{lifecycle,integration,tunnel_and_bounce,equal_mass,unequal_mass,
        filtering,resting_and_friction,tangent_and_separation,corner,rollback,replay_fixed_ticks,
        randomized_conservation,workbench_rooms,small_world_budget,tower_comparison,loaded_tower,removed_support_and_masks,axis_and_ledge,ungrounded_impacts_keep_mass_response,static_anchors_are_not_resting_bodies,contact_view_mutation_contract};
    for (std::size_t n=0;n<cases.size();++n) {
        try { cases[n](); }
        catch(const std::exception& e){ std::cerr<<"case "<<n+1<<": "<<e.what()<<'\n'; return 1; }
    }
    std::cout<<"Physics: "<<cases.size()<<"/"<<cases.size()<<"; 300 seeded elastic impacts\n";
}
