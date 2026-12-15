#include "deferred_light_lists_v1.h"
#include <chrono>
#include <iostream>
#include <random>
using namespace black::horizon;
using Table=DeferredLightListsV1;
using Clock=std::chrono::steady_clock;
int main(){
    std::mt19937 rng(20261202);
    auto rand=[&](float a,float b){return std::uniform_real_distribution<float>(a,b)(rng);};
    LightClusterDescV1 d;d.tilesX=40;d.tilesY=23;d.slices=24;
    d.nearZ=.1f;d.farZ=200;d.tanHalfX=1.1f;d.tanHalfY=.61875f;
    std::vector<LocalLightV1> lights(2048);
    for(auto& l:lights){l.position={rand(-35,35),rand(-25,25),rand(-4,120)};
        l.radius=rand(.2f,9);l.intensityCandela=rand(.1f,5);}
    lights[0].position={0,0,0};lights[0].radius=2;
    lights[1].position={0,0,-100};lights[1].radius=1;
    Table t;
    uint64_t checks=0,contributing=0,candidates=0,full=0;
    double buildMs=0;
    for(unsigned frame=0;frame<4;++frame){
        for(unsigned i=2;i<lights.size();++i)lights[i].position[0]+=frame==2?5.f:-.5f;
        const auto start=Clock::now();
        if(!t.Build(d,lights)||t.words[1]!=0)return 1;
        buildMs+=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
        Table repeat;if(!repeat.Build(d,lights)||repeat.words!=t.words)return 2;
        for(unsigned j=0;j<8000;++j){
            const float z=std::exp(rand(std::log(d.nearZ),std::log(d.farZ)));
            Float3 p{rand(-.999f,.999f)*d.tanHalfX*z,rand(-.999f,.999f)*d.tanHalfY*z,z};
            // Exercise exact encoded depth and angular boundaries.
            if(j<d.slices+1){p[2]=std::bit_cast<float>(t.words[Table::headerWords+d.tilesX+d.tilesY+2+j]);p[0]=p[1]=0;}
            const auto s=t.Select(p);
            if(s.allLights)return 3;
            candidates+=s.indices.size();full+=lights.size();
            for(unsigned i=0;i<lights.size();++i){
                const auto& l=lights[i];double dist=0;
                for(int k=0;k<3;++k){const double a=double(p[k])-l.position[k];dist+=a*a;}
                ++checks;
                if(dist<double(l.radius)*l.radius){
                    ++contributing;
                    if(!std::binary_search(s.indices.begin(),s.indices.end(),i)){
                        std::cerr<<"missing "<<frame<<" "<<j<<" "<<i<<"\n";return 4;}
                }
            }
        }
    }
    const auto saved=t.words;
    // Exact shading-order comparison using the existing scalar BRDF.
    const Surface surface{{.6f,.4f,.2f},.35f,.55f};
    const Float3 normal{0,0,1};
    for(unsigned j=0;j<512;++j){
        const float z=rand(d.nearZ,d.farZ);
        const Float3 p{rand(-.99f,.99f)*d.tanHalfX*z,
            rand(-.99f,.99f)*d.tanHalfY*z,z};
        const auto s=t.Select(p);if(s.allLights)return 14;
        Float3 brute{},indexed{};
        const auto accumulate=[&](Float3& dst,unsigned i){
            const auto v=EvaluateLocalLightV1(lights[i],surface,p,normal,normal);
            for(unsigned k=0;k<3;++k)dst[k]+=v[k];
        };
        for(unsigned i=0;i<lights.size();++i)accumulate(brute,i);
        for(unsigned i:s.indices)accumulate(indexed,i);
        if(brute!=indexed)return 15;
    }
    // Exercise the full indexed capacity, including IDs above 2047.
    std::vector<LocalLightV1> sparse(Table::maxLights);
    for(auto& l:sparse){l.position={300,0,1};l.radius=.2f;}
    sparse.back().position={0,0,20};sparse.back().radius=1;
    Table capacity;if(!capacity.Build(d,sparse)||capacity.words[1]!=0)return 16;
    const auto last=capacity.Select({0,0,20});
    if(last.allLights||last.indices.size()!=1||last.indices[0]!=4095)return 17;
    auto bad=d;bad.nearZ=0;
    if(t.Build(bad,lights)||t.words!=saved)return 5;
    bad=d;bad.maxReferences=0;
    if(t.Build(bad,lights)||t.words!=saved)return 6;
    if(!t.Select({0,0,-1}).allLights||!t.Select({0,0,201}).allLights||
       !t.Select({1000,0,1}).allLights)return 7;
    // Dense overlap exceeds both storage budgets. Fallback must preserve all 4096 IDs.
    std::vector<LocalLightV1> dense(Table::maxLights);
    for(auto& l:dense){l.position={0,0,1};l.radius=500;}
    if(!t.Build(d,dense,100000)||t.words[1]!=1||t.words[2]!=dense.size()||
       t.words.size()!=Table::headerWords||!t.Select({0,0,1}).allLights)return 8;
    bad=d;bad.maxReferences=1;
    if(!t.Build(bad,dense)||t.words[1]!=1||!t.Select({0,0,1}).allLights)return 9;
    if(!t.Build(d,{},100000)||t.Select({0,0,1}).allLights||
       !t.Select({0,0,1}).indices.empty())return 10;
    t.words=saved;t.words[7]=0;if(!t.Select({0,0,1}).allLights)return 11;
    t.words=saved;t.words[9]=0;if(!t.Select({0,0,1}).allLights)return 12;
    t.words=saved;dense.push_back({});if(t.Build(d,dense)||t.words!=saved)return 13;
    std::cout<<"PASS checks="<<checks<<" contributing="<<contributing
             <<" candidates="<<candidates<<" all_light_candidates="<<full
             <<" mean_build_ms="<<buildMs/4<<" packed_words="<<saved.size()
             <<" 512 exact BRDF sums, 4096 indexed capacity, deterministic, empty, invalid, dense overflow, out-of-domain fallback\n";
}
