#include "rigid_world2d.h"

#include <chrono>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace r=black::two_d::rigid;
using Clock=std::chrono::steady_clock;

struct Trial {
    std::vector<r::Box> boxes;
    r::Step step;
    double us{};
};
static void check(bool passed,const char* why) {
    if(!passed) throw std::runtime_error(why);
}
static bool same(r::Vector a,r::Vector b) {return a.x==b.x&&a.y==b.y;}
static bool same(const r::Box& a,const r::Box& b) {
    return same(a.center,b.center)&&same(a.velocity,b.velocity)&&same(a.half,b.half)&&
           a.angle==b.angle&&a.spin==b.spin&&a.mass==b.mass;
}
static bool same(const r::Step& a,const r::Step& b) {
    return a.advanced==b.advanced&&a.warm_points==b.warm_points&&a.pair_checks==b.pair_checks&&
           a.ccd_hits==b.ccd_hits&&a.ccd_limited==b.ccd_limited&&a.first_impact==b.first_impact&&
           a.ccd_event_limited==b.ccd_event_limited&&a.ccd_unspent_fraction==b.ccd_unspent_fraction&&
           a.ccd_initial_pairs==b.ccd_initial_pairs;
}
static std::vector<r::Box> scene(std::size_t bodies,unsigned lanes,bool miss=false,bool reverse=false) {
    std::vector<r::Box> boxes;
    for(unsigned lane=0;lane<lanes;++lane) {
        const double x=1.1+.2*lane, y=4.0*lane;
        boxes.push_back({{-x,y},{.5,.5},{150,0}});
        boxes.push_back({{x,y+(miss?1.51:0)},{.5,.5},{-150,0}});
    }
    for(std::size_t i=boxes.size();i<bodies;++i) {
        const auto n=static_cast<int>(i);
        boxes.push_back({{100.+8.*(n%8),8.*(n/8)},{.45,.3},{0,.08},1,.2});
    }
    if(reverse) std::reverse(boxes.begin(),boxes.end());
    return boxes;
}
static Trial trial(const std::vector<r::Box>& boxes,r::Config cfg,bool timing=false) {
    cfg.capacity=boxes.size();
    r::World world(cfg);
    std::vector<r::Id> ids;
    for(const auto& box:boxes) ids.push_back(world.create(box,{0,1}).value());
    Trial result;
    const auto start=timing?Clock::now():Clock::time_point{};
    result.step=world.tick();
    if(timing) result.us=std::chrono::duration<double,std::micro>(Clock::now()-start).count();
    for(auto id:ids) result.boxes.push_back(world.read(id).value());
    return result;
}
static void parity(const Trial& plain,const Trial& profiled) {
    check(plain.step.advanced&&same(plain.step,profiled.step),"profile changed step results");
    check(plain.boxes.size()==profiled.boxes.size(),"profile changed body count");
    for(std::size_t i=0;i<plain.boxes.size();++i)
        check(same(plain.boxes[i],profiled.boxes[i]),"profile changed body state");
    const auto& w=plain.step.moving_ccd_work;
    check(w.plans==0&&w.pair_visits==0&&w.sweep_queries==0,"disabled profile emitted work");
}
static r::Config config() {
    r::Config cfg;cfg.gravity={};cfg.substeps=1;cfg.moving_ccd=true;
    cfg.continuation_budget=8;cfg.initial_contact_pass=true;
    cfg.sorted_contact_gather=true;cfg.contact_gather_axis=r::ContactGatherAxis::adaptive;
    return cfg;
}
static void run_benchmark(std::size_t bodies,unsigned lanes) {
    const auto boxes=scene(bodies,lanes);
    const auto cfg=config();
    auto prof=cfg;prof.profile_moving_ccd=true;
    for(int i=0;i<50;++i) (void)trial(boxes,cfg);
    std::vector<double> samples; samples.reserve(600);
    for(int i=0;i<600;++i) samples.push_back(trial(boxes,cfg,true).us);
    std::sort(samples.begin(),samples.end());
    const auto result=trial(boxes,prof);
    parity(trial(boxes,cfg),result);
    const auto& step=result.step;
    check(step.ccd_hits==lanes&&step.ccd_unspent_fraction==0,"benchmark did not complete expected impacts");
    const auto& w=step.moving_ccd_work;
    std::cout<<bodies<<','<<lanes<<','<<step.ccd_hits<<','<<w.plans<<','<<w.pair_visits<<','
             <<w.sweep_queries<<','<<step.pair_checks<<','<<samples[299]<<','<<samples[593]<<'\n';
}
int main(int argc,char** argv) try {
    if(argc==2&&std::string_view(argv[1])=="--benchmark") {
        std::cout<<"bodies,lanes,hits,plans,planner_pair_visits,sweep_queries,contact_pair_checks,p50_us,p99_us\n";
        std::cout<<std::fixed<<std::setprecision(3);
        for(std::size_t bodies:{16,64,96})
            for(unsigned lanes:{0u,1u,4u}) run_benchmark(bodies,lanes);
        return 0;
    }
    check(argc==1,"usage: ccd_profile_tests [--benchmark]");
    for(bool reverse:{false,true}) {
        for(auto substeps:{1u,2u,4u}) {
            auto plain=config();plain.substeps=substeps;
            auto prof=plain;prof.profile_moving_ccd=true;
            const auto boxes=scene(64,4,false,reverse);
            const auto measured=trial(boxes,prof);
            parity(trial(boxes,plain),measured);
            const auto& step=measured.step;const auto& w=step.moving_ccd_work;
            check(step.ccd_hits==4&&step.ccd_unspent_fraction==0,"active impacts not exercised");
            check(w.plans==substeps+4&&w.pair_visits==2016*w.plans&&w.sweep_queries>=4,"wrong active workload");
        }
        auto cfg=config();cfg.profile_moving_ccd=true;
        const auto miss=trial(scene(64,1,true,reverse),cfg).step;
        check(miss.advanced&&miss.ccd_hits==0&&miss.moving_ccd_work.plans==1&&
              miss.moving_ccd_work.pair_visits==2016&&miss.moving_ccd_work.sweep_queries==0,"lateral culling control");
        cfg.sweep_budget=1;
        const auto sweep_cap=trial(scene(64,4,false,reverse),cfg).step;
        check(sweep_cap.advanced&&sweep_cap.ccd_limited==1&&sweep_cap.moving_ccd_work.plans==1&&
              sweep_cap.moving_ccd_work.sweep_queries>0 && sweep_cap.ccd_unspent_fraction>0,"sweep cap workload");
        cfg.sweep_budget=48;
        cfg.continuation_budget=1;
        const auto capped=trial(scene(64,4,false,reverse),cfg).step;
        check(capped.advanced&&capped.ccd_hits==1&&capped.ccd_event_limited==1&&
              capped.moving_ccd_work.plans==2&&capped.moving_ccd_work.pair_visits==4032,"event cap workload");
        cfg.continuation_budget=0;cfg.initial_contact_pass=false;
        const auto clip=trial(scene(64,1,false,reverse),cfg).step;
        check(clip.advanced&&clip.ccd_hits==1&&clip.moving_ccd_work.plans==1,"legacy clip workload");
        cfg.moving_ccd=false;cfg.static_ccd=true;
        const auto discrete=trial(scene(64,1,false,reverse),cfg).step;
        check(discrete.advanced&&discrete.moving_ccd_work.plans==0&&
              discrete.moving_ccd_work.pair_visits==0&&discrete.moving_ccd_work.sweep_queries==0,
              "profile counted a path without moving CCD");
    }
    std::cout<<"Moving CCD work profiling: active, miss, bounded, and legacy paths; both insertion orders\n";
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
