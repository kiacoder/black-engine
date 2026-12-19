#include "physics3d/crate_lab.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <limits>
#include <stdexcept>
#include <string>
using namespace black::crate_lab;
namespace {
constexpr int duration=420, orders=8, quiet_window=30;
float norm(Vec a) { return std::sqrt(a.x*a.x+a.y*a.y+a.z*a.z); }
void check(bool pass,const char* why) { if(!pass) throw std::runtime_error(why); }
bool finite(Vec a) { return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z); }
struct Fixture { const char* name; Scene scene; int push; };
constexpr Fixture fixtures[]={{"center",Scene::impact,1},{"corner",Scene::impact,2},
    {"ramp",Scene::ramp,0},{"stack",Scene::stack,0},{"collapse",Scene::collapse,0}};
constexpr Backend backends[]={Backend::jolt,
#ifdef BLACK_CRATE_HAS_BULLET
    Backend::bullet
#endif
};
const char* name(Backend b) { return b==Backend::jolt?"Jolt":"Bullet"; }
void advance(Lab& lab,int ticks) {
    for(int i=0;i<ticks;++i) check(lab.tick(),"physics capacity exceeded");
}
struct Result {
    float spin{}, start_x{}, start_y{}, end_x{}, end_y{}, peak_v{}, min_y{};
    int quiet_at{}, active_at_end{};
    std::vector<double> times;
};
Result run(Backend b,const Fixture& f,std::ostream* trace=nullptr) {
    Lab lab(b);lab.reset(f.scene);
    if(f.scene==Scene::collapse) {
        advance(lab,480); // Give both backends the same pre-pull time.
        const auto settled=lab.poses();
        check(settled.size()==6 && settled.back().position.y>4.35f &&
            norm(settled.back().velocity)<.04f,"crooked stack unstable before pull");
        check(lab.pull_support()&&!lab.pull_support(),"pull did not remove exactly one support");
        check(lab.poses().size()==5,"incorrect body count after pull");
    } else {
        check(!lab.pull_support(),"unexpected removable support");
    }
    const auto start=lab.poses().back();
    if(f.push) lab.shove(f.push==2);
    const auto impulse=lab.poses().back();
    if(f.push) check(std::abs(impulse.velocity.x-4.f)<.01f,"effective mass or input mismatch");
    Result result;result.times.reserve(duration);
    result.spin=norm(impulse.spin);result.start_x=start.position.x;result.start_y=start.position.y;
    result.min_y=std::numeric_limits<float>::max();
    int quiet=0;
    for(int i=1;i<=duration;++i) {
        const auto time=std::chrono::steady_clock::now();
        const bool ok=lab.tick();
        const auto elapsed=std::chrono::steady_clock::now()-time;
        check(ok,"physics capacity exceeded");
        result.times.push_back(std::chrono::duration<double,std::micro>(elapsed).count());
        const auto poses=lab.poses();
        float speed=0,spin=0;
        int awake=0;
        for(const auto& p:poses) {
            if(p.fixed) continue;
            const auto q=p.rotation;
            check(finite(p.position)&&finite(p.velocity)&&finite(p.spin)&&std::isfinite(q.w)&&
                std::abs(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w-1.f)<.005f,"non-finite or invalid body pose");
            speed=std::max(speed,norm(p.velocity));spin=std::max(spin,norm(p.spin));
            result.min_y=std::min(result.min_y,p.position.y);
            awake+=p.active?1:0;
        }
        result.peak_v=std::max(result.peak_v,speed);
        if(speed<.04f && spin<.06f) ++quiet;
        else { quiet=0;result.quiet_at=0; }
        if(quiet==quiet_window) result.quiet_at=i-quiet_window+1;
        const auto& p=poses.back();
        result.end_x=p.position.x;result.end_y=p.position.y;result.active_at_end=awake;
        if(trace) *trace<<name(b)<<','<<f.name<<','<<i<<','<<p.position.x<<','<<p.position.y<<','
            <<p.position.z<<','<<speed<<','<<spin<<','<<awake<<'\n';
    }
    check(result.min_y>=.36f,"a crate fell through or left the test floor");
    if(f.push==1) check(result.spin<.001f&&result.end_x>result.start_x+.4f,"center shove failed");
    if(f.push==2) check(result.spin>8.f,"corner shove failed to spin");
    if(f.scene==Scene::ramp)
        check(result.end_x>result.start_x+1.5f&&result.end_y<.71f,"ramp crate did not reach the floor");
    if(f.scene==Scene::stack)
        check(std::abs(result.end_y-4.5f)<.12f&&result.active_at_end==0,"straight stack did not settle");
    if(f.scene==Scene::collapse)
        check(result.end_y<result.start_y-.75f&&result.quiet_at>0,"support fall did not settle");
    return result;
}
double percentile(std::vector<double>& values,unsigned percent) {
    return values[(values.size()*percent+99)/100-1];
}
}
int main(int argc,char** argv) try {
    std::ofstream trace,metrics;
    if(argc==3) {
        trace.open(argv[1]);metrics.open(argv[2]);
        check(trace.is_open()&&metrics.is_open(),"could not open output files");
        trace<<"backend,scene,tick,top_x_m,top_y_m,top_z_m,max_speed_ms,max_spin_rads,awake\n";
        metrics<<"backend,scene,initial_spin_rads,top_end_x_m,top_end_y_m,peak_speed_ms,quiet_from_tick,awake_at_end,median_us,p99_us,max_us,samples\n";
    } else check(argc==1,"usage: black_crate_lab_check [trajectory.csv metrics.csv]");
    constexpr auto count=sizeof(backends)/sizeof(*backends);
    for(const auto& f:fixtures) {
        Result baseline[count];
        std::vector<double> timings[count];
        for(unsigned trial=0;trial<orders;++trial) {
            for(unsigned pos=0;pos<count;++pos) {
                const auto n=(pos+trial)%count;
                auto result=run(backends[n],f,trial==0 && trace.is_open()?&trace:nullptr);
                timings[n].insert(timings[n].end(),result.times.begin(),result.times.end());
                if(!trial) baseline[n]=std::move(result);
                else check(std::abs(result.end_x-baseline[n].end_x)<.015f&&
                    std::abs(result.end_y-baseline[n].end_y)<.015f,"same-backend trials did not repeat");
            }
        }
        for(unsigned n=0;n<count;++n) {
            auto& t=timings[n];std::sort(t.begin(),t.end());
            const auto& r=baseline[n];const auto b=name(backends[n]);
            const double med=percentile(t,50),p99=percentile(t,99);
            std::printf("%-6s %-8s spin=%6.2f  x=%6.2f  y=%5.2f  peak_v=%5.2f  quiet=%3d  awake=%d  median=%6.2f  p99=%6.2f  max=%8.2f us (%zu)\n",
                b,f.name,r.spin,r.end_x,r.end_y,r.peak_v,r.quiet_at,r.active_at_end,med,p99,t.back(),t.size());
            if(metrics.is_open()) metrics<<b<<','<<f.name<<','<<std::setprecision(7)<<r.spin<<','
                <<r.end_x<<','<<r.end_y<<','<<r.peak_v<<','<<r.quiet_at<<','<<r.active_at_end<<','
                <<med<<','<<p99<<','<<t.back()<<','<<t.size()<<'\n';
        }
    }
    if(trace.is_open()) {
        trace.close();metrics.close();
        check(!trace.fail()&&!metrics.fail(),"writing comparison output failed");
    }
    return 0;
} catch(const std::exception& e) {std::fprintf(stderr,"%s\n",e.what());return 1;}
