
#include "impact_model.h"
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>

namespace p=black::two_d::angular;
using p::Vector;
static void check(bool result,const char* why) { if(!result) throw std::runtime_error(why); }
static bool near(double a,double b,double e=1e-8) { return std::abs(a-b)<=e; }
static double energy(const p::Box& b) {
    return .5*(b.mass*p::dot(b.velocity,b.velocity)+p::inertia(b)*b.spin*b.spin);
}
static double momentum_about_origin(const p::Box& b) {
    return p::cross(b.center,b.velocity*b.mass)+p::inertia(b)*b.spin;
}
static void same_impulse() {
    p::sample::Lab lab;
    check(lab.fire(),"comparison fire refused");
    const auto a=lab.center_hit(),b=lab.corner_hit();
    check(a.velocity.x==100&&a.velocity.x==b.velocity.x,"translation differs");
    check(a.spin==0&&near(b.spin,4800/p::inertia(b)),"wrong torque");
    for(int i=0;i<100;++i) check(lab.tick(),"comparison tick refused");
    check(lab.elapsed()==p::sample::Lab::stop_ticks&&lab.center_hit().angle==0&&
          std::abs(lab.corner_hit().angle)>1&&
          near(lab.corner_hit().center.x-lab.center_hit().center.x,308),"comparison trajectory");
    const auto loop_end=lab.corner_hit();
    check(lab.fire()&&lab.corner_hit().spin==loop_end.spin,"duplicate fire changed impulse");
}
static void torque_sign_and_units() {
    p::Box lo{{0,0},{1,2},{},3},hi=lo;
    check(p::inertia(lo)==5,"rectangle inertia");
    check(p::impulse_at(lo,{-1,-2},{6,0})&&p::impulse_at(hi,{-1,2},{6,0}),"valid impulses refused");
    check(near(lo.spin,2.4)&&lo.spin==-hi.spin&&lo.velocity.x==hi.velocity.x,"lever arm sign");
    check(near(p::velocity_at(lo,{0,1}).x,-.4),"angular surface velocity");
}
static void orientation() {
    p::Box b{{3,-1},{2,1},{},2,std::numbers::pi_v<double>/2,8};
    const auto c=p::corners(b);
    check(near(c[0].x,4)&&near(c[0].y,-3)&&near(c[2].x,2)&&near(c[2].y,1),"oriented geometry");
    for(int i=0;i<600;++i) check(p::advance(b,1.0/60),"angle failed to wrap");
    check(near(std::sin(b.angle),std::sin(std::numbers::pi_v<double>/2+80)), "bad angle integration");
    check(p::advance(b,.1,{0,10})&&near(b.velocity.y,1)&&near(b.center.y,-.9),"gravity integration");
}
static void response_center() {
    p::Box a{{-1,0},{1,1},{5,0},2},b{{1,0},{1,1},{-5,0},2};
    const auto hit=p::contact(a,b,{0,0},{1,0},1);
    check(hit.status==p::ImpactStatus::applied&&near(hit.normal_impulse,20),"center hit magnitude");
    check(near(a.velocity.x,-5)&&near(b.velocity.x,5)&&a.spin==0&&b.spin==0,"elastic center response");
    check(p::contact(a,b,{0,0},{1,0}).status==p::ImpactStatus::separating,"double impact");
}
static void response_rotating_wall() {
    p::Box a{{0,0},{1,1},{0,0},1,0,2};
    p::Box wall{{2,0},{1,1},{},0};
    const Vector point{1,-.8},normal{1,0};
    const double pre=p::dot(p::velocity_at(wall,point)-p::velocity_at(a,point),normal);
    const auto r=p::contact(a,wall,point,normal,.5);
    const double post=p::dot(p::velocity_at(wall,point)-p::velocity_at(a,point),normal);
    check(r.status==p::ImpactStatus::applied&&pre<0&&near(post,-pre*.5),"angular approach ignored");
    check(wall.velocity.x==0&&wall.spin==0,"static wall moved");
}
static void impact_conservation() {
    std::mt19937 rng(39225);
    for(int i=0;i<500;++i) {
        const double mass_a=1+double(rng()%30),mass_b=1+double(rng()%30);
        const double v_a=1+double(rng()%60),v_b=-1-double(rng()%60);
        const double y=double(int(rng()%197)-98)/100;
        p::Box a{{-1,0},{1,1},{v_a,0},mass_a},b{{1,0},{1,1},{v_b,0},mass_b};
        const auto old_p=a.mass*a.velocity.x+b.mass*b.velocity.x;
        const double old_l=momentum_about_origin(a)+momentum_about_origin(b);
        const double old_e=energy(a)+energy(b);
        const auto r=p::contact(a,b,{0,y},{1,0},1);
        check(r.status==p::ImpactStatus::applied&&near(old_p,a.mass*a.velocity.x+b.mass*b.velocity.x)&&
              near(old_l,momentum_about_origin(a)+momentum_about_origin(b))&&
              near(old_e,energy(a)+energy(b),1e-7),"elastic angular invariants");
    }
}
static void invalid_is_atomic() {
    const auto nan=std::numeric_limits<double>::quiet_NaN();
    p::Box a{{-1,0},{1,1},{5,0},1},b{{1,0},{1,1},{},1};
    check(!p::impulse_at(a,{0,nan},{1,0})&&!p::advance(a,nan)&&a.velocity.x==5,"invalid write");
    check(p::contact(a,b,{0,0},{2,0},0).status==p::ImpactStatus::invalid&&
          p::contact(a,a,{0,0},{1,0},0).status==p::ImpactStatus::invalid&&
          p::contact(a,b,{0,0},{1,0},nan).status==p::ImpactStatus::invalid,"invalid contact accepted");
    check(a.velocity.x==5&&b.velocity.x==0,"failed contact committed");
    p::Box edge{{999999,0},{1,1},{1000,0},1};
    check(!p::advance(edge,.1)&&edge.center.x==999999,"out-of-range pose committed");
    p::Box tiny{{0,0},{.001,.001},{},.001};
    check(!p::impulse_at(tiny,{1,0},{0,10000})&&tiny.spin==0&&tiny.velocity.y==0,
          "out-of-range angular speed committed");
}
int main() {
    using Test=void(*)();
    const std::array<Test,7> cases{same_impulse,torque_sign_and_units,orientation,response_center,
                                 response_rotating_wall,impact_conservation,invalid_is_atomic};
    for(std::size_t n=0;n<cases.size();++n) {
        try { cases[n](); } catch(const std::exception& e) {
            std::cerr<<"case "<<n+1<<": "<<e.what()<<'\n'; return 1;
        }
    }
    std::cout<<"Angular: "<<cases.size()<<"/"<<cases.size()<<"; 500 seeded elastic impacts\n";
}
