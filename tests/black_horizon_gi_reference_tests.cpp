#include "black_horizon_gi_reference.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>
#include <vector>
#include <random>
#include <chrono>
#include <limits>
#include "black_horizon_gi_diagnostics.h"
#include <cstdlib>
#include <new>

// Test-only deterministic next-allocation failure; no engine/global config
// changes, no actual system memory exhaustion.
namespace { thread_local bool failNextAllocation = false; }
void* operator new(std::size_t n) {
    if (failNextAllocation) {
        failNextAllocation = false;
        throw std::bad_alloc{};
    }
    if (auto* p = std::malloc(n ? n : 1)) return p;
    throw std::bad_alloc{};
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

static unsigned exceptionOracle() {
    using namespace black::horizon;
    const GiTriangleV1 triangle{{0,0,0},{1,0,0},{0,1,0},{.5,.5,.5},{}};
    GiBvhV1 bvh;
    if (!bvh.Build(std::span(&triangle,1))) return 1;
    const std::array<GiTriangleV1,2> replacement{triangle,triangle};
    failNextAllocation = true;
    const bool rejected = !bvh.Build(replacement);
    const bool consumed = !failNextAllocation;
    failNextAllocation = false;
    if (!rejected || !consumed || bvh.TriangleCount() != 1 || bvh.NodeCount() != 1) return 1;
    std::vector<std::uint32_t> words{0xdeadbeefu};
    failNextAllocation = true;
    const bool packRejected = !bvh.PackGpuTraceV1(words);
    const bool packConsumed = !failNextAllocation;
    failNextAllocation = false;
    if (!packRejected || !packConsumed || words.size()!=1 || words.front()!=0xdeadbeefu) return 1;
    try { throw 7; } catch (...) { ReportGiCaughtExceptionV1("test", "unknown exception oracle"); }
    if (!bvh.Build(replacement) || !bvh.PackGpuTraceV1(words)) return 1;
    std::cout << "GI exception oracle: allocation rejection, preserved state, recovery passed" << std::endl;
    return 0;
}
using namespace black::horizon;
static unsigned bvhOracle(){
    unsigned errors=0;auto check=[&](bool v,const char* label){if(!v){++errors;std::cerr<<"FAIL "<<label<<"\n";}};
    std::vector<GiTriangleV1> tris;
    for(int z=-16;z<16;++z)for(int x=-16;x<16;++x){
        GiVec3V1 a{double(x),1,double(z)},b{double(x+1),1,double(z)},c{double(x+1),1,double(z+1)},d{double(x),1,double(z+1)};
        tris.push_back({a,b,c,{.8,.2,.1},{}});tris.push_back({a,c,d,{.8,.2,.1},{}});
    }
    GiBvhV1 bvh;check(bvh.Build(tris),"BVH build");
    check(bvh.TriangleCount()==2048&&bvh.NodeCount()==1023,"balanced four-triangle leaves");
    std::mt19937 rng(75);std::uniform_real_distribution<double> p(-22,22),dir(-1,1);
    GiRayWorkV1 work{};unsigned hits=0;
    // Independent analytic plane intersection and tile/triangle selection.
    for(unsigned i=0;i<24000;++i){
        GiRayV1 ray{{p(rng),0,p(rng)},{dir(rng),dir(rng),dir(rng)},.001,100,UINT32_MAX};
        if(i%7==0)ray.direction={0,1,0};
        if(i%11==0)ray.origin[1]=2;
        if(i%13==0)ray.maxT=.5;
        std::uint32_t expected=UINT32_MAX;double distance=ray.maxT;
        if(ray.direction[1]!=0){
            const double t=(1-ray.origin[1])/ray.direction[1];
            const double x=ray.origin[0]+t*ray.direction[0],z=ray.origin[2]+t*ray.direction[2];
            if(t>=ray.minT&&t<ray.maxT&&x>=-16&&x<16&&z>=-16&&z<16){
                const double ix=std::floor(x),iz=std::floor(z);
                expected=2u*(unsigned(iz+16)*32+unsigned(ix+16))+(z-iz>x-ix?1u:0u);
                distance=t;++hits;
            }
        }
        GiRayHitV1 h;check(bvh.Trace(ray,100000000,100000000,work,h),"trace");
        check(h.triangle==expected&&std::abs(h.distance-distance)<1e-10,"analytic tile hit");
    }
    const auto rayWork=work;
    GiRayHitV1 h;GiRayWorkV1 w{};
    GiRayV1 tie{{.5,0,.5},{0,1,0},.001,2,UINT32_MAX};
    const unsigned id=2*(16*32+16);
    check(bvh.Trace(tie,1000,1000,w,h)&&h.triangle==id,"tie chooses original ID");
    tie.skip=id;check(bvh.Trace(tie,1000,1000,w,h)&&h.triangle==id+1,"skip exact ID");
    tie.maxT=1;check(bvh.Trace(tie,1000,1000,w,h)&&h.triangle==UINT32_MAX,"exclusive upper bound");
    auto saved=h;auto oldWork=w;
    check(!bvh.Trace(tie,w.triangles,w.nodes,w,h)&&h.triangle==saved.triangle&&h.distance==saved.distance&&w.nodes==oldWork.nodes&&w.triangles==oldWork.triangles,"trace budget transactional");
    auto bad=tris[0];bad.a[0]=std::numeric_limits<double>::quiet_NaN();
    check(!bvh.Build(std::span(&bad,1))&&bvh.TriangleCount()==2048,"build transactional");
    GiReferenceDescV1 d;d.samples=4096;d.environmentRadiance={.2,.4,.8};
    std::vector<GiPointLightV1> lights{{{0,.5,0},{10,10,10}}};
    GiReferenceResultV1 brute,fast;
    auto start=std::chrono::steady_clock::now();
    check(EvaluateGiReferenceV1(d,tris,lights,brute),"brute transport");
    auto middle=std::chrono::steady_clock::now();d.useBvh=true;
    check(EvaluateGiReferenceV1(d,tris,lights,fast),"BVH transport");
    auto finish=std::chrono::steady_clock::now();
    check(brute.reflectedIrradiance==fast.reflectedIrradiance&&brute.environmentIrradiance==fast.environmentIrradiance&&brute.emissiveIrradiance==fast.emissiveIrradiance&&brute.primaryHits==fast.primaryHits&&brute.visibleLightSamples==fast.visibleLightSamples&&brute.blockedLightSamples==fast.blockedLightSamples,"transport bit exact");
    check(fast.triangleTests<brute.triangleTests/10,"triangle reduction");
    const auto before=fast;d.maxNodeTests=1;
    check(!EvaluateGiReferenceV1(d,tris,lights,fast)&&fast.nodeTests==before.nodeTests&&fast.reflectedIrradiance==before.reflectedIrradiance,"transport node budget transactional");
    std::cout<<"GI002 rays=24000 hits="<<hits<<" ray_triangle_tests="<<rayWork.triangles<<" ray_nodes="<<rayWork.nodes
        <<" transport_brute="<<brute.triangleTests<<" transport_bvh="<<before.triangleTests<<" transport_nodes="<<before.nodeTests
        <<" brute_ms="<<std::chrono::duration<double,std::milli>(middle-start).count()
        <<" bvh_ms="<<std::chrono::duration<double,std::milli>(finish-middle).count()<<" errors="<<errors<<"\n";
    return errors;
}
static unsigned spatialOracle(){
    unsigned errors=0;auto check=[&](bool v,const char* label){if(!v){++errors;std::cerr<<"FAIL "<<label<<"\n";}};
    using V=GiVec3V1;
    auto sub=[](V a,V b){return V{a[0]-b[0],a[1]-b[1],a[2]-b[2]};};
    auto dot=[](V a,V b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];};
    auto cross=[](V a,V b){return V{a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};};
    std::mt19937 rng(7502);std::uniform_real_distribution<double> pos(-10,10),unit(-1,1);
    std::vector<GiTriangleV1> tris;
    while(tris.size()<512){
        V a{pos(rng),pos(rng),pos(rng)},b=a,c=a;
        for(unsigned j=0;j<3;++j){b[j]+=unit(rng);c[j]+=unit(rng);}
        const auto n=cross(sub(b,a),sub(c,a));if(dot(n,n)<.01)continue;
        tris.push_back({a,b,c,{.4,.7,.2},{}});
    }
    GiBvhV1 bvh;check(bvh.Build(tris),"spatial build");
    GiRayWorkV1 work{};unsigned hits=0;double maxError=0;
    for(unsigned i=0;i<4000;++i){
        GiRayV1 ray{{pos(rng),pos(rng),pos(rng)},{unit(rng),unit(rng),unit(rng)},.001,100,UINT32_MAX};
        if(i%2==0){
            const auto& t=tris[i%tris.size()];
            for(unsigned j=0;j<3;++j)ray.direction[j]=(t.a[j]+t.b[j]+t.c[j])/3-ray.origin[j];
        }
        if(i%11==0)ray.skip=i%tris.size();
        GiRayHitV1 expected{UINT32_MAX,ray.maxT};
        // Independent plane intersection followed by dot-product barycentrics.
        for(unsigned j=0;j<tris.size();++j){
            if(j==ray.skip)continue;
            const auto& t=tris[j];const auto a=sub(t.b,t.a),b=sub(t.c,t.a),n=cross(a,b);
            const double dn=dot(n,ray.direction);if(std::abs(dn)<1e-13)continue;
            const double dist=dot(n,sub(t.a,ray.origin))/dn;
            if(dist<ray.minT||dist>=expected.distance)continue;
            V p{};for(unsigned k=0;k<3;++k)p[k]=ray.origin[k]+dist*ray.direction[k]-t.a[k];
            const double aa=dot(a,a),bb=dot(b,b),ab=dot(a,b),ap=dot(a,p),bp=dot(b,p),den=aa*bb-ab*ab;
            const double u=(bb*ap-ab*bp)/den,v=(aa*bp-ab*ap)/den;
            if(u>=0&&v>=0&&u+v<=1)expected={j,dist};
        }
        GiRayHitV1 h;check(bvh.Trace(ray,100000000,100000000,work,h),"spatial trace");
        check(h.triangle==expected.triangle,"independent spatial nearest hit");
        const double err=std::abs(h.distance-expected.distance);if(err>maxError)maxError=err;
        check(err<1e-9,"independent spatial hit distance");
        if(h.triangle!=UINT32_MAX)++hits;
    }
    check(bvh.Build({}),"empty build");GiRayHitV1 h;GiRayWorkV1 w{};
    check(bvh.Trace({},0,0,w,h)&&h.triangle==UINT32_MAX&&w.triangles==0&&w.nodes==0,"empty trace");
    std::cout<<"GI002 spatial rays=4000 hits="<<hits<<" max_distance_error="<<maxError<<" triangle_tests="<<work.triangles<<" node_tests="<<work.nodes<<" errors="<<errors<<"\n";
    return errors;
}
static unsigned refitOracle(){
    unsigned errors=0;auto check=[&](bool v,const char* label){if(!v){++errors;std::cerr<<"FAIL "<<label<<"\\n";}};
    std::vector<GiTriangleV1> tris;
    for(unsigned i=0;i<32;++i)for(unsigned j=0;j<32;++j){
        const double x=i*.5,y=j*.5;
        tris.push_back({{x,y,1},{x+.3,y,1},{x,y+.3,1},{.2,.3,.4},{}});
    }
    GiBvhV1 refit,fresh;
    check(refit.Build(tris),"refit initial build");
    const auto nodes=refit.NodeCount();
    std::mt19937 rng(19397);std::uniform_real_distribution<double> pos(-.5,16.);
    std::uint64_t total=0;double worst=0;
    for(unsigned step=0;step<12;++step){
        for(unsigned i=0;i<tris.size();++i)if(i%13==0){
            const auto dz=.0075*(step+1);
            tris[i].a[2]=tris[i].b[2]=tris[i].c[2]=1+dz;
        }
        check(refit.Refit(tris)&&refit.NodeCount()==nodes,"refit preserves topology");
        check(fresh.Build(tris),"refit fresh oracle");
        worst=(std::max)(worst,refit.RefitCostRatio());
        for(unsigned k=0;k<400;++k){
            GiRayV1 ray{{pos(rng),pos(rng),0},{.01,-.02,1},.001,10,UINT32_MAX};
            if(k%7==0)ray.skip=k;
            GiRayWorkV1 a{},b{};GiRayHitV1 x{},y{};
            check(refit.Trace(ray,100000,100000,a,x)&&fresh.Trace(ray,100000,100000,b,y)&&x.triangle==y.triangle&&std::abs(x.distance-y.distance)<1e-10,"refit vs fresh nearest hit");
            ++total;
        }
    }
    std::vector<std::uint32_t> old,after;
    check(refit.PackGpuTraceV1(old),"refit packed");
    auto invalid=tris;invalid[0].a[0]=std::numeric_limits<double>::infinity();
    check(!refit.Refit(invalid)&&!refit.Refit(std::span(tris).first(4)),"refit rejects invalid/count change");
    invalid=tris;for(auto* p:{&invalid[0].a,&invalid[0].b,&invalid[0].c})(*p)[0]+=10000;
    check(!refit.Refit(invalid,1.1)&&refit.PackGpuTraceV1(after)&&after==old,"refit quality rejection transactional");
    std::cout<<"GI BVH refit rays="<<total<<" max_cost_ratio="<<worst<<" errors="<<errors<<std::endl;
    return errors;
}
static unsigned precomputedOracle(){
    unsigned errors=0;auto check=[&](bool v,const char* label){if(!v){++errors;std::cerr<<"FAIL "<<label<<"\\n";}};
    std::mt19937 rng(83291);std::uniform_real_distribution<double> pos(-100.,100.);
    std::vector<GiTriangleV1> tris;tris.reserve(100000);
    for(unsigned i=0;i<100000;++i){
        const double x=i%7==0?0:pos(rng),y=i%7==0?0:pos(rng),z=i%7==0?0:pos(rng);
        tris.push_back({{x,y,z},{x+.12,y,z+.03},{x,y+.14,z-.02},{.4,.3,.2},{}});
    }
    double sums[2]{};
    for(unsigned pass=0;pass<4;++pass){
        GiBvhV1 old,fast;
        auto measure=[&](bool optimized){
            const auto begin=std::chrono::steady_clock::now();
            check(optimized?fast.BuildPrecomputedV1(tris):old.Build(tris),"precomputed build");
            sums[optimized?1:0]+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
        };
        measure(pass%2!=0);measure(pass%2==0);
        std::vector<std::uint32_t> a,b;
        check(old.PackGpuTraceV1(a)&&fast.PackGpuTraceV1(b)&&a==b,"precomputed packed exact");
        const auto before=b;
        auto invalid=tris.front();invalid.a[0]=std::numeric_limits<double>::infinity();
        check(!fast.BuildPrecomputedV1(std::span(&invalid,1))&&fast.PackGpuTraceV1(b)&&b==before,"precomputed invalid transactional");
        std::rotate(tris.begin(),tris.begin()+37,tris.end());
    }
    std::cout<<"GI BVH precomputed triangles=100000 exact_builds=4 baseline_ms="<<sums[0]/4<<" precomputed_ms="<<sums[1]/4<<" errors="<<errors<<std::endl;
    return errors;
}
static unsigned multiBounceOracle(){
    unsigned errors=0;auto check=[&](bool v,const char* label){if(!v){++errors;std::cerr<<"FAIL "<<label<<"\\n";}};
    // Wide parallel diffuse planes; the lower plane emits 1, upper has
    // albedo .5. In the infinite-plane limit each further hit multiplies
    // throughput by .5, with emission on alternating orders.
    const double R=10000;
    const GiVec3V1 a{-R,1,-R},b{R,1,-R},c{R,1,R},e{-R,1,R};
    const GiVec3V1 f{-R,-1,-R},g{R,-1,-R},h{R,-1,R},j{-R,-1,R};
    std::vector<GiTriangleV1> tris{{a,b,c,{.5,.25,.125},{}},{a,c,e,{.5,.25,.125},{}},
        {f,h,g,{.5,.25,.125},{1,1,1}},{f,j,h,{.5,.25,.125},{1,1,1}}};
    GiReferenceDescV1 d;d.samples=4096;d.maxDistance=1e6;
    GiReferenceResultV1 one,multi,accelerated;
    check(EvaluateGiReferenceV1(d,tris,{},one),"multi one bounce");
    d.diffuseBounces=4;
    check(EvaluateGiReferenceV1(d,tris,{},multi),"multi four bounce");
    check(multi.reflectedIrradiance==one.reflectedIrradiance&&multi.emissiveIrradiance==one.emissiveIrradiance&&multi.environmentIrradiance==one.environmentIrradiance,"legacy first order unchanged");
    for(unsigned c=0;c<3;++c){
        const double a=tris[0].albedo[c];
        check(std::abs(multi.additionalIrradiance[0][c]-std::numbers::pi*a)<1e-10,"second order emitter integral");
        check(multi.additionalIrradiance[1][c]==0,"third order dark surface");
        check(std::abs(multi.additionalIrradiance[2][c]-std::numbers::pi*a*a*a)<1e-10,"fourth order attenuation");
    }
    d.useBvh=true;
    check(EvaluateGiReferenceV1(d,tris,{},accelerated)&&accelerated.additionalIrradiance==multi.additionalIrradiance&&accelerated.additionalHits==multi.additionalHits,"multi BVH vs brute");
    auto saved=accelerated;d.maxTriangleTests=1;
    check(!EvaluateGiReferenceV1(d,tris,{},accelerated)&&accelerated.additionalIrradiance==saved.additionalIrradiance,"multi budget transactional");
    d.maxTriangleTests=1000000;d.diffuseBounces=5;
    check(!EvaluateGiReferenceV1(d,tris,{},accelerated),"multi invalid depth");
    for(auto& t:tris){t.albedo={};}
    d.diffuseBounces=4;
    check(EvaluateGiReferenceV1(d,tris,{},accelerated)&&accelerated.additionalIrradiance==decltype(accelerated.additionalIrradiance){},"black surfaces stop propagation");
    std::cout<<"GI multi-bounce orders=4 paths="<<multi.additionalHits[0]+multi.additionalHits[1]+multi.additionalHits[2]<<" errors="<<errors<<std::endl;
    return errors;
}
int main(){
    unsigned errors=exceptionOracle()+bvhOracle()+spatialOracle()+refitOracle()+precomputedOracle()+multiBounceOracle();
    auto check=[&](bool b,const char* label){if(!b){++errors;std::cerr<<"FAIL "<<label<<"\n";}};
    auto near=[](double a,double b,double tol=1e-10){return std::abs(a-b)<=tol;};
    GiReferenceDescV1 d;d.samples=4096;d.maxDistance=1000;d.environmentRadiance={.2,.4,.8};
    GiReferenceResultV1 r{};
    check(EvaluateGiReferenceV1(d,{},{},r),"empty environment");
    for(unsigned i=0;i<3;++i)check(near(r.environmentIrradiance[i],std::numbers::pi*d.environmentRadiance[i]),"constant environment integral");
    // Large downward-facing ceiling covers every deterministic cosine ray.
    const GiVec3V1 a{-100,1,-100},b{100,1,-100},c{100,1,100},e{-100,1,100};
    std::vector<GiTriangleV1> tris{{a,b,c,{.8,.2,.1},{1,2,3}},{a,c,e,{.8,.2,.1},{1,2,3}}};
    check(EvaluateGiReferenceV1(d,tris,{},r),"emissive ceiling");
    check(r.primaryHits==d.samples&&r.environmentIrradiance==GiVec3V1{},"no sky leaks through ceiling");
    for(unsigned i=0;i<3;++i)check(near(r.emissiveIrradiance[i],std::numbers::pi*(i+1)),"constant emitter integral");
    for(auto& t:tris)t.emission={};
    std::vector<GiPointLightV1> lights{{{0,.5,0},{10,10,10}}};
    check(EvaluateGiReferenceV1(d,tris,lights,r),"diffuse indirect bounce");
    const auto bounce=r;
    check(r.reflectedIrradiance[0]>0&&near(r.reflectedIrradiance[0],4*r.reflectedIrradiance[1])&&near(r.reflectedIrradiance[0],8*r.reflectedIrradiance[2]),"color bleeding");
    // Independent numerical quadrature for an infinite planar bounce.
    // E = integral_0^inf 2*pi*r * (1/(1+r^2)^2) * (albedo/pi)
    //      * intensity * h/(r^2+h^2)^(3/2) dr.
    double expected=0;constexpr unsigned N=100000;constexpr double step=30.0/N;
    for(unsigned i=0;i<N;++i){const double x=(i+.5)*step;expected+=2*x*.8*10*.5/(std::pow(1+x*x,2)*std::pow(.25+x*x,1.5))*step;}
    check(near(r.reflectedIrradiance[0],expected,.002),"independent planar bounce quadrature");
    auto repeated=r;check(EvaluateGiReferenceV1(d,tris,lights,r)&&r.reflectedIrradiance==repeated.reflectedIrradiance,"deterministic");
    for(auto& l:lights)for(auto& v:l.intensity)v*=2;
    check(EvaluateGiReferenceV1(d,tris,lights,r)&&near(r.reflectedIrradiance[0],2*bounce.reflectedIrradiance[0]),"linear light scaling");
    // Point light behind opaque ceiling: no one-bounce illumination.
    lights[0].position={0,1.5,0};
    check(EvaluateGiReferenceV1(d,tris,lights,r)&&r.reflectedIrradiance==GiVec3V1{},"backface illumination rejected");
    // Small opaque square shields the light; primary paths and shadow
    // paths are both tested, and black blocker cannot generate energy.
    lights[0].position={0,.5,0};
    const GiVec3V1 q0{-.35,.75,-.35},q1{.35,.75,-.35},q2{.35,.75,.35},q3{-.35,.75,.35};
    tris.push_back({q0,q1,q2,{},{}});tris.push_back({q0,q2,q3,{},{}});
    check(EvaluateGiReferenceV1(d,tris,lights,r)&&r.blockedLightSamples>0&&r.reflectedIrradiance[0]<2*bounce.reflectedIrradiance[0],"visibility reduces bounced energy");
    auto old=r;d.maxTriangleTests=1;
    check(!EvaluateGiReferenceV1(d,tris,lights,r)&&r.triangleTests==old.triangleTests&&r.reflectedIrradiance==old.reflectedIrradiance,"budget transactional");
    d.maxTriangleTests=1000000;tris[0].albedo[0]=1.1;
    check(!EvaluateGiReferenceV1(d,tris,lights,r)&&r.reflectedIrradiance==old.reflectedIrradiance,"invalid energy input transactional");
    std::cout<<"GI001 one-bounce reference: samples="<<d.samples<<" red irradiance="<<bounce.reflectedIrradiance[0]<<" analytic="<<expected<<" blocked="<<old.blockedLightSamples<<" errors="<<errors<<"\n";
    return errors?1:0;
}
