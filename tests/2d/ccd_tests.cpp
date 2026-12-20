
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
        const auto tight=r::sweep_rotating_boxes(a,ma,b,mb,48,r::SweepBound::local_projection);
        for(unsigned n=1;n<=400;++n) {
            const double t=double(n)/400;
            if(r::box_manifold(r::pose_at(a,ma,t),r::pose_at(b,mb,t),0).count) {
                ++crossings;
                check((h.status==r::SweepStatus::impact||h.status==r::SweepStatus::limited)&&
                      h.fraction<=t+1e-7,"sampled overlap occurred before CCD stop");
                check((tight.status==r::SweepStatus::impact||tight.status==r::SweepStatus::limited)&&
                      tight.fraction<=t+1e-7,"sampled overlap occurred before tight CCD stop");
                break;
            }
        }
    }
    check(crossings>110,"oracle did not cover enough crossing paths");
    std::cout<<crossings<<" seeded overlapping trajectories checked; ";
}
static void captured_floor_pair() {
    // Captured at the start of the selected sweep in the 88-body pile:
    // dynamic crate 11 and stationary floor 85, before its 48-evaluation stop.
    const r::Box crate{{5.272477843099785,-.63403972901350214},{.48,.48},{},1.4,-.4197473744860043};
    const r::Box floor{{0,.15},{7.4,.15},{},0};
    const r::SpinMotion m{{.0076506904545903254,.011089959280686568},.046305986382747279};
    const auto old=r::sweep_rotating_boxes(crate,m,floor,{});
    const auto tight=r::sweep_rotating_boxes(crate,m,floor,{},48,r::SweepBound::local_projection);
    const auto swapped=r::sweep_rotating_boxes(floor,{},crate,m,48,r::SweepBound::local_projection);
    check(old.status==r::SweepStatus::limited&&old.evaluations==48&&near(old.fraction,.088812774284339,1e-8),
          "reference did not reproduce the captured sweep cap");
    check(tight.status==swapped.status&&near(tight.fraction,swapped.fraction,1e-8),
          "captured pair depends on sweep argument order");
    const auto gap=[&](double t) {
        const double angle=crate.angle+m.radians*t;
        return -(crate.center.y+m.translation.y*t)-.48*(std::abs(std::sin(angle))+std::abs(std::cos(angle)));
    };
    for(unsigned n=0;n<=2000;++n)
        check(gap(tight.fraction*double(n)/2000)>0,"tight sweep passed through floor");
    std::cout<<"Captured floor sweep: "<<old.fraction<<" ("<<old.evaluations<<") -> "
             <<tight.fraction<<" ("<<tight.evaluations<<"), status "<<static_cast<int>(tight.status)
             <<", end clearance "<<gap(tight.fraction)<<'\n';
    check(tight.status==r::SweepStatus::miss&&tight.fraction==1&&tight.evaluations<48,
          "local projection did not certify the captured near miss");
    auto closing=m;closing.translation.y+=.003;
    const auto hit=r::sweep_rotating_boxes(crate,closing,floor,{},48,r::SweepBound::local_projection);
    check(hit.status==r::SweepStatus::impact&&hit.fraction>0&&hit.fraction<1&&
          gap(hit.fraction)-.003*hit.fraction>0&&
          gap(hit.fraction)-.003*hit.fraction<=r::rotating_sweep_skin,
          "local projection missed or tunneled through the perturbed floor impact");
    std::mt19937 rng(11485);
    unsigned crossings=0;
    for(unsigned i=0;i<128;++i) {
        auto body=crate;
        const double offset=double(rng()%1000)*.000002;
        body.center.y-=offset;
        auto move=m;
        move.translation.y+=(double(rng()%1000)-500)*.000012;
        move.radians+=(double(rng()%1000)-500)*.000026;
        const auto candidate=r::sweep_rotating_boxes(body,move,floor,{},48,r::SweepBound::local_projection);
        for(unsigned n=1;n<=400;++n) {
            const double t=double(n)/400;
            if(r::box_manifold(r::pose_at(body,move,t),floor,0).count) {
                ++crossings;
                check((candidate.status==r::SweepStatus::impact||candidate.status==r::SweepStatus::limited)&&
                      candidate.fraction<=t+1e-7,"near-grazing sampled crossing escaped tightened sweep");
                break;
            }
        }
    }
    check(crossings>24,"near-grazing test lacks real crossings");
    for(bool enabled:{false,true}) {
        r::Config cfg;cfg.gravity={};cfg.substeps=1;cfg.moving_ccd=true;cfg.static_ccd=true;
        cfg.continuation_budget=4;cfg.initial_contact_pass=true;cfg.tight_moving_ccd=enabled;
        r::World world(cfg);
        (void)world.create(floor).value();
        auto body=crate;body.velocity=m.translation*60;body.spin=m.radians*60;
        const auto id=world.create(body).value();
        const auto step=world.tick();
        check(step.advanced&&step.ccd_hits==0&&step.ccd_limited==(enabled?0u:1u)&&
              near(step.ccd_unspent_fraction,enabled?0:1-old.fraction,1e-8)&&
              near(world.read(id).value().center.x,body.center.x+m.translation.x*(enabled?1:old.fraction)),
              "world did not use the requested moving sweep bound");
    }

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
static void released_reentry() {
    constexpr double pi=std::numbers::pi_v<double>;
    constexpr double initial_angle=.4,initial_gap=.000035;
    const auto support=[](double t) {return .92*std::abs(std::cos(t))+.14*std::abs(std::sin(t));};
    const double center=-support(initial_angle)-initial_gap;
    const r::Box wall{{.05,0},{.05,3},{},0};
    r::Box crate{{center,0},{.92,.14},{},1,initial_angle};
    const r::SpinMotion swing{{},pi+.12};
    const auto gap=[&](double t){return -center-support(initial_angle+swing.radians*t);};
    const double root=(pi-std::atan2(.14,.92)-std::acos(-center/std::hypot(.92,.14))-initial_angle)/
                      swing.radians;
    check(gap(0)>0&&gap(.4)>.1&&gap(.83)<0&&gap(1)>0&&near(gap(root),0,1e-10),
          "fixture did not separate, overlap, and clear before its endpoint");
    const auto old=r::sweep_rotating_boxes(crate,swing,wall,{});
    check(old.status==r::SweepStatus::start_contact&&old.fraction==0,"baseline lost initial classification");
    const auto compare=[&](r::SweepBound bound) {
        const auto h=r::sweep_rotating_boxes(crate,swing,wall,{},48,bound,true);
        const auto reversed=r::sweep_rotating_boxes(wall,{},crate,swing,48,bound,true);
        check(h.status==r::SweepStatus::impact&&reversed.status==h.status&&
              near(h.fraction,reversed.fraction,1e-9)&&h.fraction<root&&near(h.fraction,root,.00015)&&
              gap(h.fraction)>0&&gap(h.fraction)<=r::rotating_sweep_skin,
              "certified retry missed the first return");
        const auto capped=r::sweep_rotating_boxes(crate,swing,wall,{},1,bound,true);
        check(capped.status==r::SweepStatus::limited&&capped.fraction>0&&capped.fraction<h.fraction,
              "retry exceeded the evaluation budget");
        for(unsigned n=0;n<=10000;++n)
            check(gap(h.fraction*double(n)/10000)>0,"retry drifted through the wall before its stop");
        return h;
    };
    const auto h=compare(r::SweepBound::global_radius);
    (void)compare(r::SweepBound::local_projection);
    const auto clear=r::sweep_rotating_boxes(crate,{{},.8},wall,{},48,r::SweepBound::global_radius,true);
    const auto closing=r::sweep_rotating_boxes(crate,{{},-.3},wall,{},48,r::SweepBound::global_radius,true);
    crate.center.x+=2*initial_gap;
    const auto overlap=r::sweep_rotating_boxes(crate,swing,wall,{},48,r::SweepBound::global_radius,true);
    check(clear.status==r::SweepStatus::miss&&closing.status==r::SweepStatus::start_contact&&
          overlap.status==r::SweepStatus::start_contact,"retry changed clear, approaching or overlap control");
    // Mirror both orientations across x=0: the extreme vertices
    // have the same y, so the horizontal support gap is exact.
    auto left=crate;left.center.x=center+initial_gap*.5;
    auto right=left;right.center.x=-center;right.angle=-initial_angle;
    const r::SpinMotion opposite{{},-swing.radians};
    const auto both=r::sweep_rotating_boxes(left,swing,right,opposite,96,r::SweepBound::global_radius,true);
    const auto both_old=r::sweep_rotating_boxes(left,swing,right,opposite);
    check(both_old.status==r::SweepStatus::start_contact&&both.status==r::SweepStatus::impact&&
          both.fraction<root&&near(both.fraction,root,.00015),
          "two spinning rectangles did not detect separation and return");
    crate.center.x=center;crate.spin=swing.radians*60;
    for(bool reverse:{false,true}) for(bool enabled:{false,true}) {
        r::Config cfg;cfg.gravity={};cfg.substeps=1;cfg.moving_ccd=true;cfg.static_ccd=true;
        cfg.continuation_budget=4;cfg.initial_contact_pass=true;cfg.retry_released_sweeps=enabled;
        r::World world(cfg);
        const auto first=world.create(reverse?wall:crate,{0,0}).value();
        const auto last=world.create(reverse?crate:wall,{0,0}).value();
        const auto step=world.tick();
        const auto after=world.read(reverse?last:first).value();
        check(step.advanced&&step.ccd_unspent_fraction==0,"retry world did not finish tick");
        if(enabled)
            check(step.first_impact&&near(*step.first_impact,h.fraction)&&step.ccd_hits>=1&&
                  after.velocity.x<0&&std::abs(after.spin)<crate.spin,
                  "world did not respond to the returned sweep impact");
        else
            check(!step.first_impact&&after.spin==crate.spin&&after.velocity.x==0,
                  "legacy world did not reproduce missed impact");
    }
    std::cout<<"Near contact re-entry: old start-contact only; new fraction "<<h.fraction
             <<", analytic physical overlap "<<root<<", evaluations "<<h.evaluations<<'\n';
}
static void exact_touch_release() {
    constexpr double pi=std::numbers::pi_v<double>;
    const r::Box wall{{.0625,0},{.0625,3},{},0};
    const auto support=[](double t) {return .92*std::abs(std::cos(t))+.14*std::abs(std::sin(t));};
    const r::SpinMotion swing{{},pi+.12};
    for(unsigned i=0;i<24;++i) {
        const double angle=.39+double(i)*.005;
        const double face=support(angle);
        const r::Box crate{{-face,0},{.92,.14},{},1,angle,swing.radians*60};
        const auto gap=[&](double t) {return face-support(angle+swing.radians*t);};
        // Independent formula for the first return to the same horizontal support.
        const double root=(pi-2*angle)/swing.radians;
        const auto old=r::sweep_rotating_boxes(crate,swing,wall,{},48,r::SweepBound::global_radius,true);
        const auto rev=r::sweep_rotating_boxes(wall,{},crate,swing,48,r::SweepBound::global_radius,true);
        const auto legacy=r::sweep_rotating_boxes(crate,swing,wall,{});
        const r::detail::Frame a(crate),b(wall);
        const r::Vector axis{1,0};
        check(gap(0)==0&&gap(.4)>.1&&gap(1)>0&&near(gap(root),0,1e-10)&&
              r::dot(b.center-a.center,axis)-a.radius(axis)-b.radius(axis)==0,
              "fixture did not start at exact SAT contact");
        check(legacy.status==r::SweepStatus::start_contact&&old.status==r::SweepStatus::impact&&
              rev.status==old.status&&near(old.fraction,rev.fraction,1e-9)&&
              old.fraction<root&&near(old.fraction,root,.00015)&&gap(old.fraction)>0&&
              gap(old.fraction)<=r::rotating_sweep_skin,"exact-touch retry missed or overran return");
        for(unsigned n=1;n<=2000;++n)
            check(gap(old.fraction*double(n)/2000)>0,"exact-touch retry advanced through overlap");
        auto overlap=crate;overlap.center.x+=.000001;
        check(r::sweep_rotating_boxes(overlap,swing,wall,{},48,r::SweepBound::global_radius,true).status==
                  r::SweepStatus::start_contact&&
              r::sweep_rotating_boxes(crate,{{},-.3},wall,{},48,r::SweepBound::global_radius,true).status==
                  r::SweepStatus::start_contact&&
              r::sweep_rotating_boxes(crate,{{0,1},0},wall,{},48,r::SweepBound::global_radius,true).status==
                  r::SweepStatus::start_contact,
              "initial overlap, closing rotation or sliding touch was skipped");
        if(i!=0) continue;
        for(bool enabled:{false,true}) for(bool reverse:{false,true}) {
            r::Config cfg;cfg.gravity={};cfg.substeps=1;cfg.moving_ccd=true;cfg.static_ccd=true;
            cfg.continuation_budget=4;cfg.initial_contact_pass=true;cfg.retry_released_sweeps=enabled;
            r::World world(cfg);
            const auto first=world.create(reverse?wall:crate,{0,0}).value();
            const auto last=world.create(reverse?crate:wall,{0,0}).value();
            const auto step=world.tick();
            const auto after=world.read(reverse?last:first).value();
            check(step.advanced&&step.ccd_unspent_fraction==0&&step.ccd_initial_pairs==1,
                  "time-zero manifold was not processed normally");
            if(enabled) check(step.first_impact&&near(*step.first_impact,old.fraction,1e-7)&&
                               step.ccd_hits>=1&&after.velocity.x<0&&std::abs(after.spin)<crate.spin,
                               "world did not respond at exact-touch re-entry");
            else check(!step.first_impact&&after.velocity.x==0&&after.spin==crate.spin,
                       "legacy path did not reproduce missed return");
        }
        std::cout<<"Exact-touch re-entry: old start-contact only; new fraction "<<old.fraction
                 <<", analytic overlap "<<root<<", evaluations "<<old.evaluations<<'\n';
    }
}
int main() {
    using Test=void(*)();
    const std::array<Test,9> tests{analytic,pure_spin,fixture_worlds,guards_and_budget,sampled_oracle,nearer_wall_wins,captured_floor_pair,released_reentry,exact_touch_release};
    for(std::size_t i=0;i<tests.size();++i)
        try{tests[i]();} catch(const std::exception& e){std::cerr<<"case "<<i+1<<": "<<e.what()<<'\n'; return 1;}
    std::cout<<"rotating CCD "<<tests.size()<<"/"<<tests.size()<<'\n';
}
