
#include "rigid_fixture.h"
#include <chrono>
#include <iomanip>
#include <iostream>
#include <random>
#include <string_view>

namespace r=black::two_d::rigid;
namespace a=black::two_d::angular;
static void check(bool yes,const char* why) { if(!yes) throw std::runtime_error(why); }
static bool near(double x,double y,double eps=1e-8) {return std::abs(x-y)<=eps;}
static void geometry() {
    const a::Box x{{0,0},{1,.5}}, y{{1.95,0},{1,.5}};
    const auto m=r::box_manifold(x,y);
    check(m.count==2&&near(m.normal.x,1)&&m.points[0].feature!=m.points[1].feature,"face manifold");
    check(near(m.points[0].separation,-.05)&&near(m.points[1].separation,-.05),"face depth");
    const auto swapped=r::box_manifold(y,x);
    check(swapped.count==2&&near(swapped.normal.x,-1),"orient normal A-to-B");
    auto far=y; far.center.x+=1;
    check(r::box_manifold(x,far).count==0,"separated boxes collide");
    const a::Box floor{{0,.5},{5,.5},{},0};
    a::Box tilt{{0,0},{1,.5},{},1,.4};
    const auto corners=a::corners(tilt);
    double lowest=-1;
    for(const auto& v:corners) lowest=std::max(lowest,v.y);
    tilt.center.y-=lowest;
    const auto single=r::box_manifold(tilt,floor,0.00001);
    check(single.count>0&&single.count<3&&single.normal.y>.999,"corner contact on floor");
}
static void randomized_geometry() {
    std::mt19937 rng(4817);
    for(int i=0;i<2000;++i) {
        const auto value=[&](){return double(rng()%601)/100-3;};
        const a::Box a1{{0,0},{1,.6},{},1,value()},a2{{value(),value()},{.8,1.1},{},1,value()};
        const auto ab=r::box_manifold(a1,a2,0),ba=r::box_manifold(a2,a1,0);
        check((ab.count==0)==(ba.count==0),"order changed overlap");
        for(std::size_t n=0;n<ab.count;++n)
            check(ab.points[n].separation<=1e-8&&near(a::dot(ab.normal,ab.normal),1),
                  "invalid clipped feature");
    }
}
static void corner_landing() {
    r::World w;
    const auto floor=w.create({{0,.5},{12,.5},{},0},{.95,0}).value();
    const auto crate=w.create({{-2,-2.4},{.85,.45},{1.5,0},1,.53}).value();
    double peak_spin=0, deepest=0;
    std::size_t warm=0; bool paired=false;
    for(int n=0;n<720;++n) {
        const auto step=w.tick(); check(step.advanced,"corner tick rejected"); warm+=step.warm_points;
        const auto box=w.read(crate).value();
        peak_spin=std::max(peak_spin,std::abs(box.spin));
        for(const auto p:a::corners(box)) deepest=std::max(deepest,p.y);
        if(w.contacts().size()==2) paired=true;
    }
    const auto body=w.read(crate).value();
    check(peak_spin>.4&&std::abs(std::sin(body.angle))<.015&&std::abs(body.spin)<.02,
          "corner did not pivot and settle flat");
    check(std::abs(body.velocity.x)<.02&&std::abs(body.velocity.y)<.02,"friction did not stop crate");
    check(deepest<.035&&warm>100&&paired,"contact depth, warm start or flat manifold");
    check(w.destroy(floor)&&!w.read(floor)&&!w.destroy(floor),"stale handle after removal");
    check(w.tick().advanced&&w.read(crate)->velocity.y>.1,"crate did not fall after floor removal");
}
static double pile(r::sample::Scene& scene,int ticks,std::size_t& warmth) {
    double deepest=0;
    for(int n=0;n<ticks;++n) {
        const auto step=scene.tick(); check(step.advanced,"pile tick rejected"); warmth+=step.warm_points;
        for(auto id:scene.actors()) {
            const auto body=scene.world().read(id).value();
            for(auto p:a::corners(body)) deepest=std::max(deepest,p.y);
        }
    }
    return deepest;
}
static void stack_and_kick() {
    r::sample::Scene scene;
    std::size_t warm=0;
    const auto deepest=pile(scene,720,warm);
    const auto top=scene.actors().back();
    const auto body=scene.world().read(top).value();
    check(body.center.y<-1.5&&std::abs(body.velocity.y)<.05&&std::abs(body.spin)<.05,
          "crooked stack failed to settle");
    check(warm>1000&&deepest<.05,"crooked stack penetrated ground or did not reuse contacts");
    check(scene.kick()&&scene.tick().advanced,"kick failed");
    check(std::abs(scene.world().read(top)->velocity.x)>1&&
          std::abs(scene.world().read(top)->spin)>.1,"kick did not change linear and angular motion");
    for(int i=0;i<360;++i) check(scene.tick().advanced,"post-kick simulation failed");
    const auto old=scene.world().read(scene.actors()[1])->center.y;
    check(scene.remove_floor(),"stack floor removal failed");
    for(int i=0;i<30;++i) check(scene.tick().advanced,"post-removal tick failed");
    check(scene.world().read(scene.actors()[1])->center.y>old+.5,"removed floor still supported pile");
}
static void repeatability_and_limits() {
    r::sample::Scene a1,b1;
    for(int t=0;t<360;++t) {
        if(t==240) check(a1.kick()&&b1.kick(),"deterministic kick");
        check(a1.tick().advanced&&b1.tick().advanced,"deterministic scene froze");
        for(std::size_t i=0;i<a1.actors().size();++i) {
            const auto a2=a1.world().read(a1.actors()[i]).value(),b2=b1.world().read(b1.actors()[i]).value();
            check(a2.center.x==b2.center.x&&a2.center.y==b2.center.y&&a2.angle==b2.angle&&
                  a2.spin==b2.spin,"same binary replay drift");
        }
    }
    r::Config cfg; cfg.capacity=1; cfg.gravity={};
    r::World edge(cfg);
    const auto id=edge.create({{999999,0},{.5,.5},{1000,0},1}).value();
    check(!edge.create({})&&!edge.tick().advanced&&edge.read(id)->center.x==999999,
          "capacity or invalid tick did not fail atomically");
}
static void creation_diagnostics() {
    r::Config cfg; cfg.capacity=2; cfg.gravity={};
    r::World w(cfg);
    const auto first=w.create_checked({{0,0},{.5,.5}});
    check(first&&first.error==r::CreateError::none&&w.capacity()==2&&w.size()==1,
          "detailed creation succeeds with authored capacity");
    const auto reject=[&](r::Box box,r::Material material,r::CreateError reason) {
        const auto result=w.create_checked(box,material);
        check(!result&&!result.id&&result.error==reason&&w.size()==1&&w.read(*first.id).has_value(),
              "creation failure must diagnose and preserve existing bodies");
    };
    reject({{0,0},{0,.5}},{},r::CreateError::invalid_box);
    reject({{0,0},{.5,.5},{1,0},0},{},r::CreateError::static_body_motion);
    reject({{0,0},{.5,.5},{},0,0,1},{},r::CreateError::static_body_motion);
    reject({}, {-1,0},r::CreateError::invalid_friction);
    reject({}, {0,2},r::CreateError::invalid_restitution);
    reject({}, {std::numeric_limits<double>::quiet_NaN(),0},r::CreateError::invalid_friction);
    reject({}, {0,std::numeric_limits<double>::infinity()},r::CreateError::invalid_restitution);
    check(std::string_view(r::create_error_message(r::CreateError::static_body_motion))
              =="static body must have zero velocity and spin","static error message");
    const auto second=w.create({{2,0}});
    check(second&&*second==*first.id+1&&w.size()==2,"rejections do not consume IDs");
    check(w.create_checked({}).error==r::CreateError::capacity_exhausted&&!w.create({}),
          "capacity failures visible without changing legacy result");
    check(w.destroy(*first.id)&&w.create_checked({{4,0}}).id==*second+1&&w.size()==2,
          "destroy releases capacity without recycling stale ID");
    r::World contact_world;
    (void)contact_world.create({{0,.5},{2,.5},{},0}).value();
    const auto actor=contact_world.create({{0,-.5}}).value();
    check(contact_world.tick().advanced&&!contact_world.contacts().empty(),"creation contact fixture");
    const auto prior=contact_world.contacts().front();
    const auto prior_count=contact_world.contacts().size();
    const auto before=contact_world.read(actor).value();
    check(contact_world.create_checked({{}, {0,.5}}).error==r::CreateError::invalid_box&&
          contact_world.contacts().size()==prior_count&&contact_world.contacts().front().impulse==prior.impulse&&
          contact_world.read(actor)->center.y==before.center.y,"rejected creation preserves published contacts and pose");
    r::World full;
    check(full.capacity()==96,"default is full supported capacity");
    for(int i=0;i<96;++i) {
        const auto created=full.create_checked({{3.0*i,0}});
        check(created&&created.id==static_cast<r::Id>(i+1),"default accepts body through 96");
    }
    check(full.size()==96&&full.create_checked({}).error==r::CreateError::capacity_exhausted,
          "default rejects body 97 explicitly");
}
static void profile() {
    std::cout<<"Four crates; equal configured iteration budget per tick, not equal elapsed cost.\n";
    for(unsigned n:{1u,2u,4u}) {
        r::Config c; c.substeps=n;c.velocity_iterations=16/n;c.position_iterations=8/n;
        r::sample::Scene s(c);
        std::vector<double> timings; timings.reserve(1800);
        double depth=0; std::size_t reused=0;
        for(int i=0;i<1800;++i) {
            if(i%600==0) s.reset(c);
            const auto t=std::chrono::steady_clock::now();
            const auto result=s.tick();
            const auto e=std::chrono::steady_clock::now();
            check(result.advanced,"profile tick rejected"); reused+=result.warm_points;
            timings.push_back(std::chrono::duration<double,std::micro>(e-t).count());
            for(auto id:s.actors()) for(auto p:a::corners(s.world().read(id).value()))
                depth=std::max(depth,p.y);
        }
        std::sort(timings.begin(),timings.end());
        std::cout<<n<<" substeps | median "<<timings[timings.size()/2]
                 <<" us | p99 "<<timings[timings.size()*99/100]<<" us | ground penetration "
                 <<std::setprecision(5)<<depth<<" u | warm points "<<reused<<'\n';
    }
}
int main(int argc,char** argv) try {
    if(argc==2&&std::string_view(argv[1])=="--profile") { profile(); return 0; }
    using Test=void(*)();
    const std::array<Test,6> tests{geometry,randomized_geometry,corner_landing,stack_and_kick,
                                  repeatability_and_limits,creation_diagnostics};
    std::size_t i=0;
    for(const auto test:tests) {
        ++i;
        try {test();} catch(const std::exception& e){ std::cerr<<"case "<<i<<": "<<e.what()<<'\n'; return 1; }
    }
    std::cout<<"Rotating world: "<<tests.size()<<"/"<<tests.size()<<"; 2,000 seeded geometry pairs\n";
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n'; return 1;}
