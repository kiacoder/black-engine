#include "ccd_fixture.h"

#include <algorithm>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace r=black::two_d::rigid;
using Clock=std::chrono::steady_clock;

struct Actor { r::Box box; r::Material material{}; };
using Scene=std::vector<Actor>;

static void check(bool passed,const char* why) {
    if(!passed) throw std::runtime_error(why);
}
static bool same(r::Vector a,r::Vector b) {return a.x==b.x&&a.y==b.y;}
static bool same(const r::Box& a,const r::Box& b) {
    return same(a.center,b.center)&&same(a.half,b.half)&&same(a.velocity,b.velocity)&&
           a.mass==b.mass&&a.angle==b.angle&&a.spin==b.spin;
}
static bool same(const r::Contact& a,const r::Contact& b) {
    return a.a==b.a&&a.b==b.b&&a.feature==b.feature&&same(a.point,b.point)&&
           same(a.normal,b.normal)&&a.impulse==b.impulse&&
           a.tangent_impulse==b.tangent_impulse&&a.separation==b.separation;
}
static bool same(const r::Step& a,const r::Step& b) {
    return a.advanced==b.advanced&&a.warm_points==b.warm_points&&
           a.ccd_hits==b.ccd_hits&&a.ccd_limited==b.ccd_limited&&a.first_impact==b.first_impact&&
           a.ccd_event_limited==b.ccd_event_limited&&a.ccd_unspent_fraction==b.ccd_unspent_fraction&&
           a.ccd_initial_pairs==b.ccd_initial_pairs;
}
static Scene warehouse() {
    Scene scene;
    for(int y=0;y<8;++y)
        for(int x=0;x<8;++x)
            scene.push_back({{{8.0*x,8.0*y},{.45,.3},{.05*x,.02*y},1,.02*x,.08*y}});
    return scene;
}
static Scene aisle() {
    Scene scene;
    for(int y=0;y<64;++y) scene.push_back({{{0,4.0*y},{.5,.4},{0,.08},1}});
    return scene;
}
static Scene stacks() {
    Scene scene{{{{0,.2},{12,.2},{},0}}};
    for(int y=0;y<6;++y)
        for(int x=0;x<6;++x)
            scene.push_back({{{2.4*(x-3)+.02*y,-.51-y*1.03},{.5,.5},{},1,.01*(x-y)}});
    return scene;
}
static Scene impacts(double origin=0) {
    const auto offset=[&](r::Box b) {b.center.x+=origin;return b;};
    const r::Material elastic{0,1};
    return {{offset(r::sample::touching_wall()),elastic},
            {offset(r::sample::touching_crate()),elastic},
            {offset({{-1.5,0},{.025,1.4},{},0}),elastic},
            {offset({{-1.5,5},{.5,.5},{150,0}}),elastic},
            {offset({{1.5,5},{.5,.5},{-150,0}}),elastic},
            {offset({{0,10},{2.5,.035},{},0})},
            {offset({{0,9.36},{.92,.14},{},1,0,188.4})},
            {offset({{-2,15},{.5,.5},{120,0}}),elastic},
            {offset({{2,15},{.5,.5},{-120,0}}),elastic}};
}
struct Result {
    std::size_t old_checks=0,new_checks=0,hits=0,initial=0,contacts=0,sweep_limits=0,event_limits=0;
    std::vector<double> old_us,new_us;
};
static Result compare(Scene scene,r::Config cfg,unsigned ticks,bool reversed,bool timing,
                      r::ContactGatherAxis baseline,r::ContactGatherAxis candidate,
                      bool baseline_sorted=false) {
    if(reversed) std::reverse(scene.begin(),scene.end());
    cfg.capacity=scene.size();
    cfg.sorted_contact_gather=baseline_sorted;cfg.contact_gather_axis=baseline;
    r::World old(cfg);
    cfg.sorted_contact_gather=true;cfg.contact_gather_axis=candidate;r::World optimized(cfg);
    std::vector<r::Id> ids;
    for(auto& actor:scene) {
        const auto id=old.create(actor.box,actor.material).value();
        check(optimized.create(actor.box,actor.material).value()==id,"identity differs");
        ids.push_back(id);
    }
    Result result;result.old_us.reserve(ticks);result.new_us.reserve(ticks);
    for(unsigned tick=0;tick<ticks;++tick) {
        const auto measure=[timing](r::World& world,std::vector<double>& samples) {
            if(!timing) return world.tick();
            const auto start=Clock::now();
            const auto step=world.tick();
            const auto end=Clock::now();
            samples.push_back(std::chrono::duration<double,std::micro>(end-start).count());
            return step;
        };
        r::Step a,b;
        if(tick%2==0) {a=measure(old,result.old_us);b=measure(optimized,result.new_us);}
        else {b=measure(optimized,result.new_us);a=measure(old,result.old_us);}
        check(a.advanced&&same(a,b),"step mismatch");
        for(auto id:ids) check(same(old.read(id).value(),optimized.read(id).value()),"body mismatch");
        const auto ac=old.contacts(),bc=optimized.contacts();
        check(ac.size()==bc.size(),"contact count mismatch");
        for(std::size_t i=0;i<ac.size();++i) check(same(ac[i],bc[i]),"ordered contact mismatch");
        result.old_checks+=a.pair_checks;result.new_checks+=b.pair_checks;
        result.hits+=a.ccd_hits;result.initial+=a.ccd_initial_pairs;
        result.contacts+=ac.size();result.sweep_limits+=a.ccd_limited;
        result.event_limits+=a.ccd_event_limited;
    }
    return result;
}
static void run_benchmark(std::string_view name,Scene scene,r::Config cfg,bool fixed_x) {
    const auto bodies=scene.size();
    auto result=compare(std::move(scene),cfg,600,false,true,r::ContactGatherAxis::x,
                        r::ContactGatherAxis::adaptive,fixed_x);
    const auto print=[](std::vector<double>& us) {
        std::sort(us.begin(),us.end());
        std::cout<<us[299]<<','<<us[593];
    };
    std::cout<<name<<','<<bodies<<','<<result.old_checks<<','<<result.new_checks<<',';
    print(result.old_us);std::cout<<',';print(result.new_us);
    std::cout<<','<<result.hits<<','<<result.initial<<','<<result.contacts<<','<<(result.sweep_limits+result.event_limits)<<'\n';
}
int main(int argc,char** argv) try {
    r::Config resting;resting.substeps=1;
    auto free=resting;free.gravity={};
    auto continuous=free;continuous.moving_ccd=true;continuous.static_ccd=true;
    continuous.initial_contact_pass=true;continuous.continuation_budget=4;
    const auto x=r::ContactGatherAxis::x;
    if(argc==2&&(std::string_view(argv[1])=="--benchmark"||std::string_view(argv[1])=="--benchmark-vs-x")) {
        const bool fixed_x=std::string_view(argv[1])=="--benchmark-vs-x";
        std::cout<<"scene,bodies,old_checks,new_checks,old_p50_us,old_p99_us,new_p50_us,new_p99_us,hits,initial,contacts,limits\n";
        std::cout<<std::fixed<<std::setprecision(3);
        run_benchmark("warehouse_discrete",warehouse(),free,fixed_x);
        run_benchmark("warehouse_ccd",warehouse(),continuous,fixed_x);
        run_benchmark("vertical_aisle_discrete",aisle(),free,fixed_x);
        run_benchmark("stacks_discrete",stacks(),resting,fixed_x);
        return 0;
    }
    check(argc==1,"usage: contact_gather_tests [--benchmark|--benchmark-vs-x]");
    const auto run=[&](Scene scene,r::Config cfg,unsigned ticks,bool reverse,r::ContactGatherAxis axis=r::ContactGatherAxis::adaptive) {
        return compare(std::move(scene),cfg,ticks,reverse,false,x,axis);
    };
    // Exercise the real defaults (not a manually toggled optimization).
    r::Config defaults;
    check(defaults.sorted_contact_gather&&defaults.contact_gather_axis==r::ContactGatherAxis::adaptive,
          "default contact gathering is not the qualified adaptive sweep");
    auto reference=defaults;reference.sorted_contact_gather=false;
    r::World default_world(defaults),reference_world(reference);
    for(int i=0;i<96;++i) {
        const r::Box body{{0,4.0*i},{.5,.4},{0,.08},1};
        check(default_world.create(body)==reference_world.create(body),"default world identity mismatch");
    }
    std::size_t default_checks=0,reference_checks=0;
    for(unsigned tick=0;tick<120;++tick) {
        const auto a=default_world.tick(),b=reference_world.tick();
        check(a.advanced&&same(a,b),"default gather step mismatch");
        check(default_world.contacts().empty()&&reference_world.contacts().empty(),"sparse control contacted");
        for(r::Id id=1;id<=96;++id)
            check(same(default_world.read(id).value(),reference_world.read(id).value()),"default gather pose mismatch");
        default_checks+=a.pair_checks;reference_checks+=b.pair_checks;
    }
    check(default_checks==0&&reference_checks==120u*4u*96u*95u/2u,
          "default sweep did not eliminate sparse vertical-world pair visits");
    std::cout<<"96-body default/reference pair visits: "<<default_checks<<"/"<<reference_checks<<'\n';
    Scene horizontal=aisle();
    for(auto& actor:horizontal) {
        std::swap(actor.box.center.x,actor.box.center.y);
        std::swap(actor.box.velocity.x,actor.box.velocity.y);
    }
    Scene tiny(horizontal.begin(),horizontal.begin()+8),nine(horizontal.begin(),horizontal.begin()+9);
    for(bool reverse:{false,true}) {
        const auto wide=run(warehouse(),free,120,reverse);
        check(wide.new_checks<wide.old_checks/5&&wide.contacts==0,"sparse culling negative control");
        const auto fixed=run(aisle(),free,60,reverse,x);
        const auto tall=run(aisle(),free,60,reverse);
        const auto wide_row=run(horizontal,free,60,reverse);
        check(fixed.new_checks==fixed.old_checks&&fixed.contacts==0,"fixed-x negative control");
        check(tall.new_checks==0&&tall.contacts==0,"adaptive failed to choose y");
        check(wide_row.new_checks==0&&wide_row.contacts==0,"adaptive failed to choose x");
        const auto small=run(tiny,free,30,reverse);
        check(small.new_checks==small.old_checks&&small.old_checks==840,"small-world fallback did not run");
        const auto boundary=run(nine,free,30,reverse);
        check(boundary.new_checks==0&&boundary.old_checks==1080,"culling did not resume above the fallback threshold");
        Scene locked(24,Actor{r::Box{{0,0},{.5,.5},{},0}});
        (void)run(locked,free,10,reverse); // static-only, exactly tied centers
        const auto pile=run(stacks(),resting,240,reverse);
        check(pile.contacts>1000&&pile.new_checks<pile.old_checks,"settling stack control");
        for(auto substeps:{1u,2u,4u}) {
            continuous.substeps=substeps;
            for(double origin:{0.,999900.}) {
                const auto hit=run(impacts(origin),continuous,20,reverse);
                check(hit.hits>=2&&hit.initial>0,"continuous fixture did not exercise impacts");
            }
        }
        continuous.substeps=1;
        continuous.sweep_budget=1;
        const auto limited=run(impacts(),continuous,8,reverse);
        check(limited.sweep_limits>0,"sweep limit control");
        continuous.sweep_budget=48;
        continuous.continuation_budget=1;
        const auto capped=run(impacts(),continuous,8,reverse);
        check(capped.event_limits>0,"event limit control");
        continuous.continuation_budget=4;
    }
    std::cout<<"Contact gather parity: both axes, small-world fallback, stacks, CCD, both work caps; both insertion orders\n";
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
