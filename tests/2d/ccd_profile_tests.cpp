#include "rigid_world2d.h"

#include <chrono>
#include <iomanip>
#include <random>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace r=black::two_d::rigid;
using Clock=std::chrono::steady_clock;

struct Trial {
    std::vector<r::Box> boxes;
    std::vector<r::Contact> contacts;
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
static bool same(const r::Contact& a,const r::Contact& b) {
    return a.a==b.a&&a.b==b.b&&a.feature==b.feature&&same(a.point,b.point)&&same(a.normal,b.normal)&&
           a.impulse==b.impulse&&a.tangent_impulse==b.tangent_impulse&&a.separation==b.separation;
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
    const auto contacts=world.contacts();
    result.contacts.assign(contacts.begin(),contacts.end());
    return result;
}
static void same_result(const Trial& plain,const Trial& profiled) {
    check(plain.step.advanced&&same(plain.step,profiled.step),"step result changed");
    check(plain.boxes.size()==profiled.boxes.size(),"body count changed");
    for(std::size_t i=0;i<plain.boxes.size();++i)
        check(same(plain.boxes[i],profiled.boxes[i]),"body state changed");
    check(plain.contacts.size()==profiled.contacts.size(),"contact count changed");
    for(std::size_t i=0;i<plain.contacts.size();++i)
        check(same(plain.contacts[i],profiled.contacts[i]),"contact order or state changed");
}
static void parity(const Trial& plain,const Trial& profiled) {
    same_result(plain,profiled);
    const auto& w=plain.step.moving_ccd_work;
    check(w.plans==0&&w.pair_visits==0&&w.sweep_queries==0&&w.indexed_plans==0&&w.dense_fallbacks==0,
          "disabled profile emitted work");
}
static void index_parity(const Trial& baseline,const Trial& indexed) {
    same_result(baseline,indexed);
    const auto& a=baseline.step.moving_ccd_work;
    const auto& b=indexed.step.moving_ccd_work;
    check(a.plans==b.plans&&a.sweep_queries==b.sweep_queries&&
          a.pair_visits>=b.pair_visits,"index changed original sweep workload");
}
static r::Config config() {
    r::Config cfg;cfg.gravity={};cfg.substeps=1;cfg.moving_ccd=true;
    cfg.continuation_budget=8;cfg.initial_contact_pass=true;
    cfg.sorted_contact_gather=true;cfg.contact_gather_axis=r::ContactGatherAxis::adaptive;
    return cfg;
}
static void run_benchmark(std::size_t bodies,unsigned lanes,bool compare_index=false) {
    const auto boxes=scene(bodies,lanes);
    const auto cfg=config();
    auto fast=cfg;fast.index_moving_ccd=compare_index;
    for(int i=0;i<50;++i) {
        (void)trial(boxes,cfg);
        if(compare_index) (void)trial(boxes,fast);
    }
    std::vector<double> samples,fast_samples;
    samples.reserve(600);fast_samples.reserve(600);
    for(int i=0;i<600;++i) {
        if(compare_index&&i%2!=0) fast_samples.push_back(trial(boxes,fast,true).us);
        samples.push_back(trial(boxes,cfg,true).us);
        if(compare_index&&i%2==0) fast_samples.push_back(trial(boxes,fast,true).us);
    }
    std::sort(samples.begin(),samples.end());
    std::sort(fast_samples.begin(),fast_samples.end());
    auto prof=cfg;prof.profile_moving_ccd=true;
    const auto result=trial(boxes,prof);
    parity(trial(boxes,cfg),result);
    const auto& step=result.step;
    check(step.ccd_hits==lanes&&step.ccd_unspent_fraction==0,"benchmark did not complete expected impacts");
    const auto& w=step.moving_ccd_work;
    if(compare_index) {
        prof.index_moving_ccd=true;
        const auto indexed=trial(boxes,prof);
        index_parity(result,indexed);
        const auto& iw=indexed.step.moving_ccd_work;
        std::cout<<bodies<<','<<lanes<<','<<w.pair_visits<<','<<iw.pair_visits<<','
                 <<w.sweep_queries<<','<<samples[299]<<','<<samples[593]<<','
                 <<fast_samples[299]<<','<<fast_samples[593]<<'\n';
    } else {
        std::cout<<bodies<<','<<lanes<<','<<step.ccd_hits<<','<<w.plans<<','<<w.pair_visits<<','
                 <<w.sweep_queries<<','<<step.pair_checks<<','<<samples[299]<<','<<samples[593]<<'\n';
    }
}
static void verify_index() {
    auto cfg=config();cfg.profile_moving_ccd=true;cfg.static_ccd=true;
    const auto compare=[](const std::vector<r::Box>& boxes,r::Config base) {
        const auto baseline=trial(boxes,base);base.index_moving_ccd=true;
        const auto indexed=trial(boxes,base);
        index_parity(baseline,indexed);
        return indexed.step;
    };
    for(bool reverse:{false,true}) {
        for(auto substeps:{1u,2u,4u}) {
            cfg.substeps=substeps;
            const auto sparse=compare(scene(96,4,false,reverse),cfg);
            check(sparse.ccd_hits==4&&sparse.moving_ccd_work.indexed_plans==substeps+4&&
                  sparse.moving_ccd_work.pair_visits<50,"sparse index did not prune");
        }
        cfg.substeps=1;
        auto tie=scene(64,4,false);
        tie[2].center.x=tie[0].center.x;tie[3].center.x=tie[1].center.x;
        tie[4]={{0,8},{2.5,.035},{},0};
        tie[5]={{0,7.36},{.92,.14},{},1,0,188.4};
        if(reverse) std::reverse(tie.begin(),tie.end());
        check(compare(tie,cfg).ccd_hits>=3,"tied and rotating impacts not exercised");
        cfg.sweep_budget=1;
        check(compare(tie,cfg).ccd_limited==1,"indexed sweep cap control");
        cfg.sweep_budget=48;cfg.continuation_budget=1;
        check(compare(tie,cfg).ccd_event_limited==1,"indexed event cap control");
        cfg.continuation_budget=0;cfg.initial_contact_pass=false;
        check(compare(tie,cfg).ccd_hits==1,"indexed first-hit control");
        cfg.continuation_budget=8;cfg.initial_contact_pass=true;
        const auto small=compare(scene(8,1,false,reverse),cfg);
        check(small.moving_ccd_work.indexed_plans==0&&small.moving_ccd_work.dense_fallbacks==0,
              "small-world fast path did not bypass indexing");
        auto dense=scene(32,0,false);
        for(std::size_t i=0;i<dense.size();++i)
            dense[i]={{.001*double(i),0},{.5,.5},{},0};
        const auto fallback=compare(dense,cfg);
        check(fallback.moving_ccd_work.dense_fallbacks==1&&fallback.moving_ccd_work.pair_visits==496,
              "dense candidate cap did not fall back");
    }
    std::mt19937 gen(7413);
    const auto unit=[&] {return double(gen()>>8)/16777216.;};
    for(unsigned n=0;n<160;++n) {
        auto bodies=scene(16,0);
        const double origin=n%2==0?999800.:-999800.;
        for(auto& b:bodies)
            b={{origin+40*unit()-20,16*unit()-8},{.2+unit(),.2+unit()},
               {850*unit()-425,850*unit()-425},1,3*unit()-1.5,160*unit()-80};
        (void)compare(bodies,cfg);
    }
}
int main(int argc,char** argv) try {
    if(argc==2&&(std::string_view(argv[1])=="--benchmark"||std::string_view(argv[1])=="--benchmark-index")) {
        const bool compare_index=std::string_view(argv[1])=="--benchmark-index";
        if(compare_index) std::cout<<"bodies,lanes,all_pairs,indexed_pairs,sweep_queries,old_p50_us,old_p99_us,new_p50_us,new_p99_us\n";
        else
        std::cout<<"bodies,lanes,hits,plans,planner_pair_visits,sweep_queries,contact_pair_checks,p50_us,p99_us\n";
        std::cout<<std::fixed<<std::setprecision(3);
        for(std::size_t bodies:{16,64,96})
            for(unsigned lanes:{0u,1u,4u}) run_benchmark(bodies,lanes,compare_index);
        return 0;
    }
    check(argc==1,"usage: ccd_profile_tests [--benchmark|--benchmark-index]");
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
    verify_index();
    std::cout<<"Indexed CCD parity: active, tied, spinning, limits, fallback and 160 seeded scenes\n";
    std::cout<<"Moving CCD work profiling: active, miss, bounded, and legacy paths; both insertion orders\n";
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
