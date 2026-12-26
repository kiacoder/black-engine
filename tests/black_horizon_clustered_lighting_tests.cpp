#include "black_horizon_clustered_lighting.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>
#include <random>
#include <vector>
using namespace black::horizon;
using Clock=std::chrono::steady_clock;
int main(){

    {
        black::horizon::LightClusterDescV1 d;
        d.nearZ=.1f;d.farZ=100.f;d.tanHalfX=1.f;d.tanHalfY=.75f;
        std::vector<std::uint32_t> baseline,hdr,scratch;
        std::uint32_t words=0,expected=0;
        using black::horizon::BuildLightAxisLayoutV1;
        if(!BuildLightAxisLayoutV1(d,64,1,baseline,expected)||
           !BuildLightAxisLayoutV1(d,64,1,hdr,words,scratch)||
           !BuildLightAxisLayoutV1(d,64,1,hdr,words,scratch))return 1;
        auto* a=hdr.data();auto* b=scratch.data();
        for(unsigned i=0;i<64;++i)
            if(!BuildLightAxisLayoutV1(d,64,1,hdr,words,scratch)||hdr!=baseline||words!=expected||
               (hdr.data()!=a&&hdr.data()!=b)||(scratch.data()!=a&&scratch.data()!=b))return 1;
        if(BuildLightAxisLayoutV1(d,0,1,hdr,words,scratch)||hdr!=baseline||words!=expected||
           BuildLightAxisLayoutV1(d,64,1,hdr,words,hdr))return 1;
        std::cout<<"Warm light axis layout: 64 exact calls, reused allocations\n";
    }

    int failures=0;
    const auto check=[&](bool b,const char* why){if(!b){++failures;std::cerr<<"FAIL "<<why<<"\n";}};
    Surface s{{.6f,.4f,.2f},.35f,.55f};
    LocalLightV1 l; l.position={0,0,2};l.radius=4;
    const Float3 p{0,0,1},n{0,0,1};
    auto lit=EvaluateLocalLightV1(l,s,p,n,n);
    check(lit[0]>0&&std::isfinite(lit[0]),"point light positive");
    check(EvaluateLocalLightV1(l,s,{0,0,6},n,n)==Float3{},"exact range boundary zero");
    check(EvaluateLocalLightV1(l,s,l.position,n,n)==Float3{},"singular point zero");
    l.spot=true;l.direction={0,0,-1};
    check(EvaluateLocalLightV1(l,s,p,n,n)==lit,"spot axis equals point");
    l.direction={0,0,1};
    check(EvaluateLocalLightV1(l,s,p,n,n)==Float3{},"outside spot cone");
    l.innerCos=l.outerCos;check(!Validate(l),"invalid cone rejected");

    LightClusterDescV1 d;d.nearZ=.5f;d.farZ=100;d.tanHalfX=1;d.tanHalfY=.5625f;
    std::mt19937 rng(0xb12012);
    auto uniform=[&](float a,float b){return std::uniform_real_distribution<float>(a,b)(rng);};
    std::vector<LocalLightV1> lights;
    for(unsigned i=0;i<2048;++i){
        LocalLightV1 a;
        a.position={uniform(-85,85),uniform(-50,50),uniform(-5,110)};
        a.radius=uniform(.25f,7);a.intensityCandela=uniform(1,30);
        a.color={uniform(.1f,1),uniform(.1f,1),uniform(.1f,1)};
        a.spot=i%3==0;a.direction={uniform(-1,1),uniform(-1,1),uniform(-1,1)};
        lights.push_back(a);
    }
    // Near-plane crossing, camera inside sphere, outside frustum, zero energy.
    for(auto pos:{Float3{0,0,0},Float3{0,0,.5f},Float3{100,0,100},Float3{0,0,100},Float3{300,0,5}}){
        LocalLightV1 a;a.position=pos;a.radius=2;lights.push_back(a);
    }
    LocalLightV1 zero;zero.intensityCandela=0;lights.push_back(zero);
    zero.intensityCandela=10;zero.color={};lights.push_back(zero);
    LightClusterGridV1 g;
    auto start=Clock::now();
    check(BuildLightClusterGridV1(d,lights,g),"cluster construction");
    const auto buildMs=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    if(failures)return 1;
    auto baselineDesc=d;baselineDesc.separableAssignment=false;
    LightClusterGridV1 baseline;
    start=Clock::now();
    check(BuildLightClusterGridV1(baselineDesc,lights,baseline),"six-plane reference grid");
    const double baselineMs=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    check(baseline.indices==g.indices&&baseline.offsets==g.offsets,"separable sparse lists exact");
    std::cout<<"BEP012 sparse grid reference_ms="<<baselineMs<<" separable_ms="<<buildMs<<"\n";
    check(g.offsets.size()==std::size_t(d.tilesX)*d.tilesY*d.slices+1,"CSR shape");
    check(g.offsets.back()==g.indices.size(),"CSR final offset");
    std::size_t maxCount=0;
    for(unsigned c=0;c+1<g.offsets.size();++c){
        const auto ids=ClusterLightsV1(g,c);
        check(std::is_sorted(ids.begin(),ids.end())&&std::adjacent_find(ids.begin(),ids.end())==ids.end(),"ordered unique references");
        maxCount=std::max(maxCount,ids.size());
    }
    std::vector<Float3> points;
    for(unsigned i=0;i<8192;++i){
        float z=std::exp(uniform(std::log(d.nearZ),std::log(d.farZ)));
        z=std::clamp(z,d.nearZ,d.farZ);
        points.push_back({uniform(-.999f,.999f)*d.tanHalfX*z,uniform(-.999f,.999f)*d.tanHalfY*z,z});
    }
    // Exact tile and depth boundaries plus adjacent representable floats.
    for(double z:g.zEdges)for(double x:{-1.,-.5,0.,.5,1.})
        for(float v:{float(z),std::nextafter(float(z),0.f),std::nextafter(float(z),1000.f)}){
            if(v>=d.nearZ&&v<=d.farZ)points.push_back({float(x*v),0,v});
        }
    std::vector<std::uint32_t> clusterIds;
    std::uint64_t candidates=0,contributing=0;
    for(auto& q:points){
        unsigned c=0;check(FindLightClusterV1(g,q,c),"point in cluster");
        clusterIds.push_back(c);auto ids=ClusterLightsV1(g,c);candidates+=ids.size();
        // Independent sphere-membership oracle: no false negatives even
        // when a light would be back-facing or outside its spot cone.
        for(unsigned i=0;i<lights.size();++i){
            const auto& a=lights[i];
            if(a.intensityCandela==0||a.color==Float3{})continue;
            double dist=0;
            for(int j=0;j<3;++j){const double v=double(q[j])-a.position[j];dist+=v*v;}
            if(dist<double(a.radius)*a.radius){
                ++contributing;
                check(std::binary_search(ids.begin(),ids.end(),i),"sphere contribution retained");
            }
        }
    }
    std::vector<Float3> brute(points.size()),clustered(points.size());
    const auto add=[&](Float3& dst,unsigned i,const Float3& q){
        const auto e=EvaluateLocalLightV1(lights[i],s,q,n,n);
        for(int k=0;k<3;++k)dst[k]+=e[k];
    };
    double bruteMs=0,clusterMs=0;
    for(int run=0;run<4;++run){
        const bool fast=run==1||run==2;
        auto& dest=fast?clustered:brute;
        std::fill(dest.begin(),dest.end(),Float3{});
        start=Clock::now();
        for(std::size_t j=0;j<points.size();++j){
            if(fast)for(auto i:ClusterLightsV1(g,clusterIds[j]))add(dest[j],i,points[j]);
            else for(unsigned i=0;i<lights.size();++i)add(dest[j],i,points[j]);
        }
        auto elapsed=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
        (fast?clusterMs:bruteMs)+=elapsed;
        if(run)check(brute==clustered,"exact accumulated direct lighting");
    }
    // Dense indoor/camera-cut stress: all lights overlap the visible room.
    // Unlike the broad sparse-world fixture, this exercises nontrivial lists.
    std::vector<LocalLightV1> dense;
    for(unsigned i=0;i<1024;++i){
        LocalLightV1 a;
        a.position={uniform(-15,15),uniform(-8,8),uniform(.5f,35)};
        a.radius=uniform(2,9);a.intensityCandela=uniform(.2f,10);
        a.spot=i%2==0;a.direction={uniform(-1,1),uniform(-1,1),uniform(-1,1)};
        dense.push_back(a);
    }
    LightClusterDescV1 room=d;room.farZ=40;
    for(unsigned frame=0;frame<3;++frame){
        // Rebuild after translating camera/light coordinate frame and moving
        // a subset of authored lights. Keep the brute-force oracle independent.
        for(unsigned i=0;i<dense.size();++i){
            dense[i].position[0]-=frame==1?6.f:-.25f;
            if(i%16==0)dense[i].position[2]+=.5f;
        }
        LightClusterGridV1 roomGrid;
        start=Clock::now();
        check(BuildLightClusterGridV1(room,dense,roomGrid),"dense moving light grid");
        const double build=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
        auto baselineRoom=room;baselineRoom.separableAssignment=false;
        LightClusterGridV1 referenceGrid;
        start=Clock::now();
        check(BuildLightClusterGridV1(baselineRoom,dense,referenceGrid),"dense six-plane reference");
        const double referenceBuild=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
        check(referenceGrid.indices==roomGrid.indices&&referenceGrid.offsets==roomGrid.offsets,"separable dense lists exact");
        std::vector<Float3> qs;
        for(unsigned i=0;i<2048;++i){
            const float z=uniform(room.nearZ,room.farZ);
            qs.push_back({uniform(-.99f,.99f)*z,uniform(-.99f,.99f)*z*room.tanHalfY,z});
        }
        std::vector<Float3> ref(qs.size()),fast(qs.size());
        const auto accumulate=[&](Float3& dst,const LocalLightV1& a,const Float3& q){
            auto value=EvaluateLocalLightV1(a,s,q,n,n);
            for(unsigned k=0;k<3;++k)dst[k]+=value[k];
        };
        start=Clock::now();
        for(unsigned i=0;i<qs.size();++i)for(auto& a:dense)accumulate(ref[i],a,qs[i]);
        const double full=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
        std::uint64_t evals=0;unsigned peak=0;
        start=Clock::now();
        for(unsigned i=0;i<qs.size();++i){
            unsigned cell;
            if(!FindLightClusterV1(roomGrid,qs[i],cell)){check(false,"dense lookup");continue;}
            auto list=ClusterLightsV1(roomGrid,cell);evals+=list.size();peak=std::max(peak,unsigned(list.size()));
            for(auto j:list)accumulate(fast[i],dense[j],qs[i]);
        }
        const double filtered=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
        check(ref==fast,"dense moving light exact radiance");
        // Independent geometric oracle for a subset, including noncontributing spots.
        for(unsigned i=0;i<256;++i){
            unsigned cell;if(!FindLightClusterV1(roomGrid,qs[i],cell))continue;
            auto ids=ClusterLightsV1(roomGrid,cell);
            for(unsigned j=0;j<dense.size();++j){
                double dist=0;for(unsigned k=0;k<3;++k){double delta=double(qs[i][k])-dense[j].position[k];dist+=delta*delta;}
                if(dist<double(dense[j].radius)*dense[j].radius)
                    check(std::binary_search(ids.begin(),ids.end(),j),"dense sphere retained");
            }
        }
        std::cout<<"BEP012 dense frame="<<frame<<" lights="<<dense.size()<<" probes="<<qs.size()
            <<" references="<<roomGrid.indices.size()<<" evals="<<evals<<" peak="<<peak
            <<" reference_build_ms="<<referenceBuild<<" build_ms="<<build<<" brute_ms="<<full<<" clustered_lookup_eval_ms="<<filtered<<"\n";
    }
    // Fully overlapping lights must not be silently capped or truncated.
    LightClusterDescV1 tiny=d;tiny.tilesX=4;tiny.tilesY=4;tiny.slices=4;
    LocalLightV1 all;all.position={0,0,0};all.radius=1000;
    std::vector<LocalLightV1> crowded(2048,all);
    LightClusterGridV1 crowd;
    check(BuildLightClusterGridV1(tiny,crowded,crowd),"fully overlapping grid");
    for(unsigned c=0;c<64;++c)check(ClusterLightsV1(crowd,c).size()==crowded.size(),"no per-cluster truncation");
    tiny.maxReferences=131071;
    check(!BuildLightClusterGridV1(tiny,crowded,crowd)&&crowd.indices.size()==131072,"capacity rejection no partial publish");
    auto saved=g.indices;auto savedOffsets=g.offsets;
    auto limited=d;limited.maxReferences=1;
    check(!BuildLightClusterGridV1(limited,lights,g)&&g.indices==saved&&g.offsets==savedOffsets,"overflow transactional");
    auto bad=d;bad.nearZ=0;
    check(!BuildLightClusterGridV1(bad,lights,g)&&g.indices==saved,"invalid frustum transactional");
    auto invalid=lights;invalid[0].radius=std::numeric_limits<float>::quiet_NaN();
    check(!BuildLightClusterGridV1(d,invalid,g)&&g.indices==saved,"invalid light transactional");
    unsigned c=123;
    check(!FindLightClusterV1(g,{0,0,0},c)&&c==123,"outside domain no result");
    LightClusterGridV1 empty;
    check(BuildLightClusterGridV1(d,{},empty)&&empty.indices.empty(),"empty light set");
    std::cout<<"BEP012 lights="<<lights.size()<<" clusters="<<g.offsets.size()-1
        <<" references="<<g.indices.size()<<" candidate_refs="<<g.candidateReferences<<" max_cluster="<<maxCount
        <<" probes="<<points.size()<<" true_sphere_hits="<<contributing
        <<" brute_evals="<<points.size()*lights.size()<<" clustered_evals="<<candidates
        <<" build_ms="<<buildMs<<" brute_ms="<<bruteMs/2<<" clustered_ms="<<clusterMs/2<<"\n";
    return failures?1:0;
}
