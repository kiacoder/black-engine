#include "black_horizon_gi_probes.h"
#include <cmath>
#include <iostream>
#include <numbers>
#include <limits>
#include <vector>
using namespace black::horizon;
int main(){
    unsigned errors=0;
    auto check=[&](bool ok,const char* label){if(!ok){++errors;std::cerr<<"FAIL "<<label<<"\n";}};
    auto near=[](double a,double b){return std::abs(a-b)<1e-10;};
    GiProbeGridDescV1 d;d.origin={-1,.25,-1};d.spacing={2,.5,2};d.samplesPerLobe=512;
    d.environmentRadiance={.1,.2,.3};
    GiProbeFieldV1 field;GiProbeBakeStatsV1 stats{};
    check(field.Bake(d,{},{},stats),"empty bake");
    check(field.Probes().size()==8&&stats.primarySamples==24576,"probe sample count");
    unsigned constant=0;
    for(unsigned i=0;i<1000;++i){
        const double x=(i%17)/16.,y=(i%23)/22.,z=(i%29)/28.;
        GiProbeQueryV1 q{{-1+2*x,.25+.5*y,-1+2*z},{1+x,1-y,z-.5}};
        GiProbeSampleV1 a;
        check(field.Sample(q,a),"constant sample");
        bool ok=near(a.coverage,1)&&a.irradiance.reflected==GiVec3V1{}&&a.irradiance.emissive==GiVec3V1{};
        for(unsigned j=0;j<3;++j)ok=ok&&near(a.irradiance.environment[j],std::numbers::pi*d.environmentRadiance[j]);
        check(ok,"constant environment invariant");if(ok)++constant;
    }
    // Two rooms separated by a solid wall. Red and blue emitters on opposite sides.
    std::vector<GiTriangleV1> tris;
    auto quad=[&](GiVec3V1 a,GiVec3V1 b,GiVec3V1 c,GiVec3V1 e,GiVec3V1 emit){
        tris.push_back({a,b,c,{},emit});tris.push_back({a,c,e,{},emit});
    };
    quad({0,-100,-100},{0,100,-100},{0,100,100},{0,-100,100},{});
    quad({-50,2,-50},{0,2,-50},{0,2,50},{-50,2,50},{4,0,0});
    quad({0,2,-50},{50,2,-50},{50,2,50},{0,2,50},{0,0,2});
    d.environmentRadiance={};
    check(field.Bake(d,tris,{},stats),"two room bake");
    const auto roomStats=stats;
    GiProbeQueryV1 q{{.1,.5,0},{0,1,0}};
    GiProbeSampleV1 guarded,unguarded;
    check(field.Sample(q,guarded),"visible interpolation");
    q.visibility=false;check(field.Sample(q,unguarded),"unoccluded diagnostic");
    check(guarded.accepted==4&&guarded.blocked==4&&near(guarded.coverage,.55),"wall rejects far-side corners");
    check(guarded.irradiance.emissive[0]==0&&guarded.irradiance.emissive[2]>0,"no red through wall");
    check(unguarded.irradiance.emissive[0]>0,"unoccluded control leaks red");
    q.position[0]=-.1;q.visibility=true;GiProbeSampleV1 left;
    check(field.Sample(q,left)&&left.accepted==4&&left.blocked==4&&left.irradiance.emissive[0]>0&&left.irradiance.emissive[2]==0,"reverse wall visibility");
    // Directional lobes must reproduce the shared BVH reference at grid vertices.
    GiBvhV1 bvh;check(bvh.Build(tris),"shared tree");
    constexpr GiVec3V1 axes[]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    unsigned exact=0;
    for(unsigned z=0;z<2;++z)for(unsigned y=0;y<2;++y)for(unsigned x=0;x<2;++x)for(const auto& n:axes){
        GiReferenceDescV1 ref;ref.position={-1.+2*x,.25+.5*y,-1.+2*z};ref.normal=n;ref.samples=d.samplesPerLobe;
        GiReferenceResultV1 a;
        check(EvaluateGiReferenceWithBvhV1(ref,bvh,{},a),"shared evaluation");
        GiProbeSampleV1 b;check(field.Sample({ref.position,n},b),"axis sample");
        bool ok=a.reflectedIrradiance==b.irradiance.reflected&&a.emissiveIrradiance==b.irradiance.emissive&&a.environmentIrradiance==b.irradiance.environment;
        check(ok,"axis lobe exact");if(ok)++exact;
    }
    // Query surrounded by a tiny opaque box, all grid corners outside.
    const double a=.05,b=.15,c=.45,e=.55,f=-.05,g=.05;
    quad({a,c,f},{a,e,f},{a,e,g},{a,c,g},{});
    quad({b,c,f},{b,e,f},{b,e,g},{b,c,g},{});
    quad({a,c,f},{b,c,f},{b,c,g},{a,c,g},{});
    quad({a,e,f},{b,e,f},{b,e,g},{a,e,g},{});
    quad({a,c,f},{b,c,f},{b,e,f},{a,e,f},{});
    quad({a,c,g},{b,c,g},{b,e,g},{a,e,g},{});
    check(field.Bake(d,tris,{},stats),"enclosed query bake");
    GiProbeSampleV1 dark;
    check(field.Sample({{.1,.5,0},{0,1,0}},dark)&&dark.accepted==0&&dark.blocked==8&&dark.coverage==0&&dark.irradiance.emissive==GiVec3V1{},"all blocked no fallback");
    auto previous=dark;
    GiProbeQueryV1 invalid{{.1,.5,0},{0,1,0}};invalid.maxNodeTests=0;
    check(!field.Sample(invalid,dark)&&dark.blocked==previous.blocked&&dark.coverage==previous.coverage,"query budget transactional");
    invalid.position={5,.5,0};check(!field.Sample(invalid,dark),"outside grid rejected");
    auto oldStats=stats;d.maxNodeTests=1;
    check(!field.Bake(d,tris,{},stats)&&stats.nodeTests==oldStats.nodeTests&&field.Probes().size()==8,"bake budget transactional");
    check(field.Sample({{.1,.5,0},{0,1,0}},dark)&&dark.blocked==8,"failed bake preserves old geometry");
    // Independent actual diffuse point-light bounce in the two rooms.
    tris.resize(6);d.maxNodeTests=256ull*1024*1024;
    for(auto& t:tris)t.emission={};
    tris[2].albedo=tris[3].albedo={.8,0,0};
    tris[4].albedo=tris[5].albedo={0,0,.6};
    const std::vector<GiPointLightV1> lights{{{-1,1,0},{10,10,10}},{{1,1,0},{10,10,10}}};
    check(field.Bake(d,tris,lights,stats),"diffuse point light probe bake");
    GiProbeSampleV1 reflected,control;
    q={{.1,.5,0},{0,1,0}};
    check(field.Sample(q,reflected),"diffuse guarded interpolation");
    q.visibility=false;check(field.Sample(q,control),"diffuse diagnostic");
    check(reflected.irradiance.reflected[0]==0&&reflected.irradiance.reflected[2]>0&&
        reflected.irradiance.emissive==GiVec3V1{}&&control.irradiance.reflected[0]>0,"diffuse bounce leakage suppressed");
    std::cout<<"GI003 diffuse leaked_red="<<control.irradiance.reflected[0]<<" guarded_red="<<reflected.irradiance.reflected[0]
        <<" guarded_blue="<<reflected.irradiance.reflected[2]<<"\n";
    std::cout<<"GI003 constant_queries="<<constant<<" exact_lobes="<<exact<<" primary_samples="<<roomStats.primarySamples
        <<" triangle_tests="<<roomStats.triangleTests<<" node_tests="<<roomStats.nodeTests
        <<" leaked_red="<<unguarded.irradiance.emissive[0]<<" guarded_red="<<guarded.irradiance.emissive[0]
        <<" guarded_blue="<<guarded.irradiance.emissive[2]<<" coverage="<<guarded.coverage<<" blocked="<<guarded.blocked
        <<" all_blocked="<<dark.blocked<<" errors="<<errors<<"\n";
    return errors?1:0;
}
