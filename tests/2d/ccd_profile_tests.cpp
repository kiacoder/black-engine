#include "rigid_world2d.h"

#include <chrono>
#include <iomanip>
#include <random>
#include <iostream>
#include <map>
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
           a.ccd_initial_pairs==b.ccd_initial_pairs&&a.ccd_initial_corners==b.ccd_initial_corners;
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
struct LoadStats {
    std::size_t hits{},sweep_caps{},event_caps{},contact_points{},initial_pairs{};
    std::size_t plans{},pair_visits{},sweep_queries{},indexed_plans{},dense_fallbacks{};
    double unspent{},certified_unused{};
    std::size_t near_sweep{},near_event{};
    std::map<std::pair<r::Id,r::Id>,std::size_t> cap_pairs[2];
    std::vector<double> us;
};
static void accumulate(LoadStats& total,const r::Step& step,std::size_t contacts) {
    total.hits+=step.ccd_hits;total.sweep_caps+=step.ccd_limited;total.event_caps+=step.ccd_event_limited;
    total.contact_points+=contacts;total.initial_pairs+=step.ccd_initial_pairs;
    total.unspent+=step.ccd_unspent_fraction;
    const auto& w=step.moving_ccd_work;
    total.plans+=w.plans;total.pair_visits+=w.pair_visits;total.sweep_queries+=w.sweep_queries;
    total.indexed_plans+=w.indexed_plans;total.dense_fallbacks+=w.dense_fallbacks;
    for(const auto& cap:step.ccd_caps) {
        if(!cap.a) continue;
        check(cap.a<cap.b&&cap.evaluations>0&&cap.from<=cap.committed&&
              cap.committed<=cap.boundary&&cap.boundary<=1,"invalid cap trace");
        const auto kind=cap.kind==r::CcdCap::sweep?0:1;
        ++total.cap_pairs[kind][{cap.a,cap.b}];
        if(cap.boundary-cap.from<.0001)
            ++(kind==0?total.near_sweep:total.near_event);
        if(kind==1) total.certified_unused+=cap.boundary-cap.committed;
    }
}
static std::vector<r::Box> pile() {
    std::vector<r::Box> boxes;
    for(int y=0;y<7;++y)
        for(int x=0;x<12;++x)
            boxes.push_back({{1.04*(x-5.5),-1.6-y*1.03},{.48,.48},{},
                             1+.2*((x+2*y)%4),.011*(x-y)});
    boxes.push_back({{0,.15},{7.4,.15},{},0});
    boxes.push_back({{-7,-6},{.15,6.2},{},0});
    boxes.push_back({{7,-6},{.15,6.2},{},0});
    boxes.push_back({{0,-12.1},{7.4,.15},{},0});
    return boxes;
}
static std::vector<r::Box> converging() {
    std::vector<r::Box> boxes;
    for(int y=0;y<8;++y)
        for(int x=0;x<8;++x) {
            const r::Vector center{2.1*(x-3.5),2.1*(y-3.5)};
            boxes.push_back({center,{.36,.41},center*(-60),
                             1+.1*((x+y)%3),.015*(x-y),.1*y});
        }
    return boxes;
}
static void verify_tied_contacts() {
    auto cfg=config();cfg.continuation_budget=1;cfg.profile_moving_ccd=true;
    const auto tied=[](double offset) {
        auto boxes=scene(4,2);
        // Equalize arrival times in two independent lanes. The offset
        // control moves both bodies in lane 2, well outside contact skin.
        boxes[2].center.x=boxes[0].center.x-offset;
        boxes[3].center.x=boxes[1].center.x+offset;
        return boxes;
    };
    for(bool reverse:{false,true}) {
        for(double offset:{0.,.03}) {
            auto boxes=tied(offset);
            if(reverse) std::reverse(boxes.begin(),boxes.end());
            const auto measured=trial(boxes,cfg);
            auto plain=cfg;plain.profile_moving_ccd=false;
            const auto raw=trial(boxes,plain);
            parity(raw,measured);
            check(raw.step.ccd_contact_work.timed_solves==0&&
                  !raw.step.ccd_contact_work.min_advance_fraction,"disabled contact trace active");
            const auto& step=measured.step;const auto& w=step.ccd_contact_work;
            check(w.timed_solves==1&&step.ccd_hits==1&&w.selected_missing==0&&
                  w.repeated_selections==0&&w.zero_advance_solves==0&&w.min_advance_fraction&&
                  *w.min_advance_fraction>0,"incorrect timed contact counts");
            if(offset==0) {
                check(w.gathered_pairs==2&&w.multi_pair_solves==1&&
                      step.ccd_event_limited==0&&step.ccd_unspent_fraction==0,"tied impacts not bundled");
            } else {
                check(w.gathered_pairs==1&&w.multi_pair_solves==0&&
                      step.ccd_event_limited==1&&step.ccd_unspent_fraction>0,"offset impacts wrongly bundled");
            }
        }
    }
}
static void contact_diagnostic(std::string_view name,std::vector<r::Box> boxes,r::Config cfg,
                               unsigned ticks,bool reverse,bool use_pokes=false) {
    cfg.capacity=boxes.size();cfg.profile_moving_ccd=true;
    std::vector<r::Id> ids(boxes.size());
    r::World world(cfg);
    for(std::size_t n=0;n<boxes.size();++n) {
        const auto i=reverse?boxes.size()-1-n:n;
        ids[i]=world.create(boxes[i],{.48,.1}).value();
    }
    for(unsigned tick=1;tick<=ticks;++tick) {
        const auto frame=tick-1;
        if(use_pokes&&frame%12==4) {
            const auto id=ids[(frame/12*17+10)%84];
            const r::Vector push{((frame/12)%2==0?1.:-1.)*13.,-2.};
            check(world.impulse(id,world.read(id).value().center+r::Vector{0,.31},push),
                  "diagnostic pile impulse rejected");
        }
        const auto s=world.tick();
        const auto& c=s.ccd_contact_work;
        check(s.advanced&&s.ccd_hits==c.timed_solves,"incomplete diagnostic step");
        std::cout<<name<<','<<cfg.substeps<<','<<reverse<<','<<tick<<','<<c.timed_solves<<','
                 <<c.gathered_pairs<<','<<c.multi_pair_solves<<','<<c.selected_missing<<','
                 <<c.repeated_selections<<','<<c.zero_advance_solves<<','
                 <<c.min_advance_fraction.value_or(-1)<<','<<s.ccd_limited<<','
                 <<s.ccd_event_limited<<','<<s.ccd_unspent_fraction<<','
                 <<c.recovered_corners<<','<<s.ccd_initial_corners<<','<<c.first_missing_a<<','<<c.first_missing_b;
        if(boxes.size()==3) {
            for(auto id:ids) std::cout<<','<<world.read(id).value().velocity.x;
        }
        else std::cout<<",,,";
        std::cout<<'\n';
    }
}
static int diagnose_contacts(bool recover,bool start_corners=false,bool reentry=false) {
    std::cout<<"scene,substeps,reversed,tick,timed_solves,gathered_pairs,multi_pair_solves,selected_missing,"
             <<"repeated_selections,zero_advance,min_advance_fraction,sweep_caps,event_caps,"
             <<"unspent,recovered_corners,initial_corners,first_missing_a,first_missing_b,crush_left_vx,crush_center_vx,crush_right_vx\n";
    std::cout<<std::setprecision(9);
    auto cfg=config();cfg.static_ccd=true;cfg.continuation_budget=4;cfg.tight_moving_ccd=true;
    cfg.recover_timed_corners=recover;cfg.recover_initial_corners=start_corners;cfg.retry_released_sweeps=reentry;
    for(auto count:{1u,4u}) {
        cfg.substeps=count;
        for(bool reverse:{false,true}) {
            for(double offset:{0.,.03}) {
                const std::vector<r::Box> crush{
                    {{-1.6,0},{.5,.5},{150,0}},
                    {{0,0},{.5,.5},{}},
                    {{1.6+offset,0},{.5,.5},{-150,0}}};
                contact_diagnostic(offset==0?"symmetric_three":"offset_three",crush,cfg,1,reverse);
            }
            contact_diagnostic("converging_burst",converging(),cfg,12,reverse);
            if(count==1) {
                auto with_gravity=cfg;with_gravity.gravity={0,9.81};
                contact_diagnostic("jostled_pile",pile(),with_gravity,180,reverse,true);
            }
        }
    }
    return 0;
}
static void paired_load(const std::vector<r::Box>& boxes,unsigned ticks,bool use_pokes,bool reverse,
                        r::Config cfg,LoadStats& a,LoadStats& b,bool timed=false,
                        unsigned run_index=0,bool experiment=false,bool tight=false) {
    cfg.capacity=boxes.size();cfg.profile_moving_ccd=!timed;
    r::World old(cfg);
    cfg.index_moving_ccd=!experiment&&!tight;cfg.advance_to_deferred_impact=experiment;
    cfg.tight_moving_ccd=tight;
    r::World indexed(cfg);
    std::vector<r::Id> ids(boxes.size());
    for(std::size_t i=0;i<boxes.size();++i) {
        const auto j=reverse?boxes.size()-1-i:i;
        ids[j]=old.create(boxes[j],{.48,.1}).value();
        check(ids[j]==indexed.create(boxes[j],{.48,.1}).value(),"different scene ID");
    }
    const auto measure=[timed](r::World& world,LoadStats& stats) {
        if(!timed) return world.tick();
        const auto start=Clock::now();
        const auto step=world.tick();
        const auto end=Clock::now();
        stats.us.push_back(std::chrono::duration<double,std::micro>(end-start).count());
        return step;
    };
    for(unsigned tick=0;tick<ticks;++tick) {
        if(use_pokes&&tick%12==4) {
            const auto idx=(tick/12*17+10)%84;
            const r::Vector arm{0,.31};
            const r::Vector push{((tick/12)%2==0?1.:-1.)*13.,-2.};
            check(old.impulse(ids[idx],old.read(ids[idx]).value().center+arm,push)&&
                  indexed.impulse(ids[idx],indexed.read(ids[idx]).value().center+arm,push),"pile impulse rejected");
        }
        r::Step left,right;
        if((tick+run_index)%2==0) {left=measure(old,a);right=measure(indexed,b);}
        else {right=measure(indexed,b);left=measure(old,a);}
        check(left.advanced&&right.advanced,"sustained load tick failed");
        if(!experiment&&!tight) check(same(left,right),"sustained load step mismatch");
        if(!timed&&!experiment&&!tight) {
            for(std::size_t i=0;i<left.ccd_caps.size();++i) {
                const auto& x=left.ccd_caps[i];const auto& y=right.ccd_caps[i];
                check(x.a==y.a&&x.b==y.b&&x.kind==y.kind&&x.evaluations==y.evaluations&&
                      x.from==y.from&&x.boundary==y.boundary&&x.committed==y.committed,"cap trace mismatch");
            }
            check(left.moving_ccd_work.plans==right.moving_ccd_work.plans&&
                  left.moving_ccd_work.sweep_queries==right.moving_ccd_work.sweep_queries&&
                  left.moving_ccd_work.pair_visits>=right.moving_ccd_work.pair_visits,
                  "sustained load sweep workload mismatch");
        }
        const auto x=old.contacts(),y=indexed.contacts();
        if(!experiment&&!tight) {
            for(const auto id:ids)
                check(same(old.read(id).value(),indexed.read(id).value()),"sustained body mismatch");
            check(x.size()==y.size(),"sustained load contact count mismatch");
            for(std::size_t i=0;i<x.size();++i)
                check(same(x[i],y[i]),"sustained load contact data mismatch");
        }
        accumulate(a,left,x.size());accumulate(b,right,y.size());
    }
}
static void verify_loads() {
    auto cfg=config();cfg.static_ccd=true;
    for(bool reverse:{false,true}) {
        LoadStats a,b;cfg.gravity={0,9.81};cfg.continuation_budget=4;
        paired_load(pile(),180,true,reverse,cfg,a,b);
        check(a.hits>=10&&a.contact_points>1500&&a.initial_pairs>150&&(a.sweep_caps+a.event_caps)>0,
              "jostled pile did not exercise sustained contact and work limits");
        check(b.indexed_plans>0&&b.pair_visits<a.pair_visits,"pile index was not exercised");
        a={};b={};cfg.gravity={};
        paired_load(converging(),12,false,reverse,cfg,a,b);
        check(a.hits>0&&a.contact_points>0&&b.dense_fallbacks>0&&a.unspent>0,
              "converging load did not exercise real dense fallback and limits");
    }
}
static void benchmark_load(std::string_view name,const std::vector<r::Box>& boxes,unsigned ticks,
                           unsigned runs,bool pokes,r::Config cfg) {
    LoadStats warm_a,warm_b,measure_a,measure_b,a,b;
    paired_load(boxes,ticks,pokes,false,cfg,warm_a,warm_b,true);
    for(unsigned sample=0;sample<runs;++sample)
        paired_load(boxes,ticks,pokes,false,cfg,measure_a,measure_b,true,sample);
    paired_load(boxes,ticks,pokes,false,cfg,a,b);
    const auto percentile=[](std::vector<double>& values,unsigned percent) {
        std::sort(values.begin(),values.end());
        return values[(values.size()*percent+99)/100-1];
    };
    std::cout<<name<<','<<boxes.size()<<','<<ticks*runs<<','<<a.hits<<','<<a.sweep_caps<<','<<a.event_caps<<','
             <<a.contact_points<<','<<a.initial_pairs<<','<<a.unspent<<','<<a.plans<<','<<b.indexed_plans<<','
             <<b.dense_fallbacks<<','<<a.pair_visits<<','<<b.pair_visits<<','<<a.sweep_queries<<','
             <<percentile(measure_a.us,50)<<','<<percentile(measure_a.us,99)<<','
             <<percentile(measure_b.us,50)<<','<<percentile(measure_b.us,99)<<'\n';
}
static void verify_progress_load() {
    auto cfg=config();cfg.static_ccd=true;cfg.continuation_budget=4;cfg.gravity={0,9.81};
    LoadStats a,b;
    paired_load(pile(),180,true,false,cfg,a,b,false,0,true);
    check(a.certified_unused>0&&a.cap_pairs[0].size()>1&&
          a.cap_pairs[1].size()>1&&b.certified_unused==0,"pile did not exercise cap recovery");
    check(b.unspent>0&&b.unspent<a.unspent,"pile no longer exercises partial recovery");
    a={};b={};cfg.gravity={};
    paired_load(converging(),12,false,false,cfg,a,b,false,0,true);
    check(a.certified_unused>0&&b.certified_unused==0&&b.unspent>10,
          "burst no longer exercises the unresolved high-load limit");
}
static void benchmark_progress(std::string_view name,const std::vector<r::Box>& boxes,unsigned ticks,
                               unsigned runs,bool pokes,r::Config cfg,bool tight=false) {
    LoadStats warm_a,warm_b,measure_a,measure_b,a,b;
    paired_load(boxes,ticks,pokes,false,cfg,warm_a,warm_b,true,0,!tight,tight);
    for(unsigned sample=0;sample<runs;++sample)
        paired_load(boxes,ticks,pokes,false,cfg,measure_a,measure_b,true,sample,!tight,tight);
    paired_load(boxes,ticks,pokes,false,cfg,a,b,false,0,!tight,tight);
    const auto print=[&](std::string_view mode,const LoadStats& work,std::vector<double>& us) {
        std::sort(us.begin(),us.end());
        const auto peak=[&](int kind) {
            std::size_t result=0;
            for(const auto& entry:work.cap_pairs[kind]) result=std::max(result,entry.second);
            return result;
        };
        std::cout<<name<<','<<mode<<','<<ticks<<','<<work.hits<<','<<work.sweep_caps<<','<<work.event_caps
                 <<','<<work.unspent<<','<<work.certified_unused<<','<<work.near_sweep<<','<<work.near_event
                 <<','<<work.cap_pairs[0].size()<<','<<work.cap_pairs[1].size()<<','<<peak(0)<<','<<peak(1)
                 <<','<<us[(us.size()+1)/2-1]<<','<<us[(99*us.size()+99)/100-1]<<'\n';
    };
    print("reference",a,measure_a.us);print(tight?"local_projection":"deferred_boundary",b,measure_b.us);
}
int main(int argc,char** argv) try {
    if(argc==2&&(std::string_view(argv[1])=="--benchmark-progress"||std::string_view(argv[1])=="--benchmark-tight")) {
        const bool tight=std::string_view(argv[1])=="--benchmark-tight";
        auto cfg=config();cfg.static_ccd=true;cfg.continuation_budget=4;
        std::cout<<"scene,mode,ticks,hits,sweep_caps,event_caps,unspent,certified_unused,near_sweep,near_event,"
                 <<"unique_sweep_pairs,unique_event_pairs,peak_sweep_pair,peak_event_pair,p50_us,p99_us\n";
        std::cout<<std::fixed<<std::setprecision(3);
        cfg.gravity={0,9.81};benchmark_progress("jostled_pile",pile(),180,4,true,cfg,tight);
        cfg.gravity={};benchmark_progress("converging_burst",converging(),12,24,false,cfg,tight);
        return 0;
    }
    if(argc==2&&std::string_view(argv[1])=="--benchmark-load") {
        auto cfg=config();cfg.static_ccd=true;cfg.continuation_budget=4;
        std::cout<<"scene,bodies,timed_ticks,hits,sweep_caps,event_caps,contact_points,initial_pairs,"
                 <<"unspent_tick_equivalents,plans,indexed_plans,dense_fallbacks,all_pairs,indexed_pairs,"
                 <<"sweep_queries,old_p50_us,old_p99_us,new_p50_us,new_p99_us\n";
        std::cout<<std::fixed<<std::setprecision(3);
        cfg.gravity={0,9.81};benchmark_load("jostled_pile",pile(),180,4,true,cfg);
        cfg.gravity={};benchmark_load("converging_burst",converging(),12,24,false,cfg);
        return 0;
    }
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
    if(argc==2&&std::string_view(argv[1])=="--diagnose-contacts") return diagnose_contacts(false);
    if(argc==2&&std::string_view(argv[1])=="--diagnose-corner-recovery") return diagnose_contacts(true);
    if(argc==2&&std::string_view(argv[1])=="--diagnose-initial-corners") return diagnose_contacts(true,true);
    if(argc==2&&std::string_view(argv[1])=="--diagnose-release") return diagnose_contacts(true,true,true);
    check(argc==1,"usage: ccd_profile_tests [--benchmark|--benchmark-index|--benchmark-load|--benchmark-progress|--benchmark-tight|--diagnose-contacts|--diagnose-corner-recovery|--diagnose-initial-corners|--diagnose-release]");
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
    verify_tied_contacts();
    verify_loads();
    verify_progress_load();
    verify_index();
    std::cout<<"Indexed CCD parity: active, tied, spinning, limits, fallback and 160 seeded scenes\n";
    std::cout<<"Moving CCD work profiling: active, miss, bounded, and legacy paths; both insertion orders\n";
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
