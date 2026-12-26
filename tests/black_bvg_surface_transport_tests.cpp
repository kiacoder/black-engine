#include "black_bvg_surface_transport.h"
#include "black_horizon_bvg_boundary_field.h"
#include <iostream>
#include <vector>
#include <algorithm>
using namespace black::horizon;
int main(){
    std::array<float,4> sd{1,0,0,16},sc{1,1,1,20};
    std::array<std::array<float,4>,32> lights{};
    auto build=[&](unsigned n){
        unsigned head=4+10*n,texels=4*n,meta=head+4*texels;
        std::vector<unsigned> t(meta+141);
        t[0]=n==6?0x42534732u:0x42534733u;t[1]=unsigned(t.size());t[2]=n;t[3]=texels;
        auto f=[](float x){return std::bit_cast<unsigned>(x);};
        for(unsigned i=0;i<n;++i){
            unsigned p=4+10*i;t[p]=i<6?i:0;t[p+1]=t[p+2]=2;t[p+3]=head+16*i;
            t[p+4]=f(i<6?float(i):float(i-4));t[p+5]=t[p+6]=f(0);t[p+7]=t[p+8]=f(1);
        }
        for(unsigned i=head;i<meta;i+=4){t[i]=f(.25f);t[i+3]=f(1);}
        t[meta]=7;t[meta+2]=8;unsigned p=meta+4;
        for(float x:sd)t[p++]=f(x);
        for(float x:sc)t[p++]=f(x);
        t[p++]=f(.55f);
        return t;
    };
    auto valid=[&](const std::vector<unsigned>& t){return ValidateBvgSurfaceTransportV1(t,7,8,sd.data(),sc.data(),.55f,lights);};
    auto v2=build(6),v3=build(8);
    if(!valid(v2)||!valid(v3)){std::cerr<<"valid table rejected";return 1;}
    unsigned tested=0;
    auto bad=[&](std::vector<unsigned> t,unsigned p,unsigned x){t[p]=x;++tested;return !valid(t);};
    if(!bad(v3,0,0)||!bad(v3,1,0)||!bad(v3,2,193)||!bad(v3,3,UINT32_MAX)||
       !bad(v3,4+10*6,7)||!bad(v3,4+10*6+1,0)||!bad(v3,4+10*6+2,513)||
       !bad(v3,4+10*6+3,0)||!bad(v3,4+10*6+4,0x7f800000u)||
       !bad(v3,4+10*7+4,v3[4+10*6+4])||!bad(v3,4+10*7+4,std::bit_cast<unsigned>(1.f))||
       !bad(v3,4+10*7+8,0)||!bad(v3,4+10*7+9,1)||
       !bad(v3,84,0x7fc00000u)||!bad(v3,85,std::bit_cast<unsigned>(-1.f))||
       !bad(v3,87,0)||!bad(v3,unsigned(v3.size()-141),9)||!bad(v3,unsigned(v3.size()-1),1)){
        std::cerr<<"invalid chart accepted";return 2;
    }
    v3.pop_back();if(valid(v3)){std::cerr<<"truncated accepted";return 3;}
    auto bits=[](float x){return std::bit_cast<unsigned>(x);};
    std::vector<unsigned> orient(16+16+18*4);
    orient[0]=0x424f4731u;orient[1]=unsigned(orient.size());orient[2]=1;orient[3]=4;orient[4]=7;orient[6]=8;
    orient[11]=bits(1.f);orient[12]=bits(0.f);orient[13]=bits(1.f);
    orient[19]=bits(1.f);orient[24]=bits(1.f);orient[26]=bits(1.f);
    orient[28]=2;orient[29]=2;orient[30]=32;
    std::fill(orient.begin()+32,orient.end(),bits(.5f));
    auto ovalid=[](const auto& t){return ValidateBvgOrientedTransportV1(t,7,8);};
    if(!ovalid(orient)){std::cerr<<"valid oriented table rejected";return 4;}
    unsigned rejected=0;
    auto obad=[&](unsigned p,unsigned x){auto v=orient;v[p]=x;++rejected;return !ovalid(v);};
    if(!obad(0,0)||!obad(1,0)||!obad(2,65)||!obad(3,32769)||!obad(4,9)||!obad(6,9)||
       !obad(11,bits(.5f))||!obad(19,bits(0.f))||!obad(20,bits(.5f))||!obad(26,bits(.5f))||
       !obad(28,1)||!obad(29,257)||!obad(30,0)||!obad(31,1)||!obad(32,0x7fc00000u)||!obad(33,bits(-1.f))){
        std::cerr<<"invalid oriented table accepted";return 5;
    }
    auto grid=BuildBvgOrientedGridV1(orient);
    if(grid.empty()||grid[0]!=0x4f474931u||grid[1]!=grid.size())return 7;
    // Corner and center inclusion, negative cell origin, zero mask far from patch.
    auto cellMask=[&](float x,float y,float z){
        int ix=int(std::floor(x*4))-std::bit_cast<int>(grid[2]);
        int iy=int(std::floor(y*4))-std::bit_cast<int>(grid[3]);
        int iz=int(std::floor(z*4))-std::bit_cast<int>(grid[4]);
        return grid[8+2*(ix+grid[5]*(iy+grid[6]*iz))];
    };
    if(!(cellMask(0,0,0)&1)||!(cellMask(.5f,0,.5f)&1)||!(cellMask(1.f,0,1.f)&1)||
       !(cellMask(-.0001f,-.00015f,0)&1))return 8;
    auto wrong=orient;wrong[4]=0;wrong[30]=0;
    if(!BuildBvgOrientedGridV1(wrong).empty())return 9;
    std::cout<<"PASS conservative oriented grid cells\n";
    std::vector<unsigned> tri(32+18*6);
    tri[0]=0x42544731u;tri[1]=unsigned(tri.size());tri[2]=1;tri[3]=6;tri[4]=7;tri[6]=8;
    tri[11]=bits(1.f);tri[12]=bits(1.f);
    tri[19]=bits(1.f);tri[22]=bits(.2f);tri[23]=bits(1.f);tri[27]=bits(1.f);
    tri[28]=2;tri[29]=32;
    std::fill(tri.begin()+32,tri.end(),bits(.5f));
    auto tvalid=[](const auto& t){return ValidateBvgTriangleTransportV1(t,7,8);};
    if(!tvalid(tri)){std::cerr<<"valid triangle rejected";return 10;}
    unsigned rejectedTri=0;
    auto tbad=[&](unsigned p,unsigned x){auto v=tri;v[p]=x;++rejectedTri;return !tvalid(v);};
    if(!tbad(0,0)||!tbad(1,0)||!tbad(2,65)||!tbad(3,32769)||!tbad(4,9)||!tbad(6,9)||
       !tbad(11,bits(.5f))||!tbad(19,0)||!tbad(27,bits(-1.f))||!tbad(28,0)||!tbad(28,129)||
       !tbad(29,0)||!tbad(30,1)||!tbad(32,0x7fc00000u)||!tbad(33,bits(-1.f)))return 11;
    auto warped=tri;warped[0]=0x42544732u;warped[30]=1;
    auto wvalid=[](const auto& t){return ValidateBvgTriangleTransportV1(t,7,8,true);};
    if(!wvalid(warped)||tvalid(warped)||wvalid(tri))return 13;
    warped[30]=2;if(!wvalid(warped))return 14;
    warped[30]=0;if(wvalid(warped))return 15;
    warped[30]=3;if(wvalid(warped))return 16;
    std::cout<<"PASS warped triangle ABI modes and version isolation\n";
    tri.pop_back();if(tvalid(tri))return 12;
    std::cout<<"PASS triangle ABI and "<<rejectedTri+1<<" malformed triangle tables\n";
    orient.pop_back();if(ovalid(orient)){std::cerr<<"truncated oriented table accepted";return 6;}
    std::cout<<"PASS oriented ABI and "<<rejected+1<<" malformed oriented tables\n";
    // Minimal validated GIW8 with one leaf and one cached ray.
    constexpr unsigned cells=512,rays=cells*8,mask=44+96*8,table=mask+cells,data=table+2*rays;
    std::vector<unsigned> world(data+1);
    world[0]=kGiWorldMagicV5;world[1]=unsigned(world.size());world[2]=16;world[3]=28;world[4]=44;world[5]=8;world[6]=world[7]=8192;
    world[11]=bits(.002f);world[12]=world[13]=world[14]=bits(1.f);world[15]=0x020202u;
    world[16]=world[17]=1;world[18]=16;world[19]=1;
    world[24]=world[25]=world[26]=bits(1.f);world[27]=world[28]=1;
    world[36]=bits(1.f);world[41]=bits(1.f);
    world[table+1]=1;for(unsigned i=1;i<rays;++i)world[table+2*i]=1;
    if(!ValidateGiWorldFieldV1(world))return 17;
    std::vector<unsigned> fine(8+rays+16+1);
    fine[0]=0x42465231u;fine[1]=unsigned(fine.size());fine[2]=rays;fine[3]=1;
    auto hash=BvgSurfaceFingerprintV1(world);fine[4]=unsigned(hash);fine[5]=unsigned(hash>>32);
    fine[8]=1;fine[8+rays+1]=1;
    for(unsigned i=1;i<8;++i)fine[8+rays+2*i]=1;
    if(!ValidateBvgFallbackRefinementV1(world,fine))return 18;
    auto badFine=[&](unsigned p,unsigned x){auto v=fine;v[p]=x;return !ValidateBvgFallbackRefinementV1(world,v);};
    if(!badFine(0,0)||!badFine(4,0)||!badFine(8,2)||!badFine(9,1)||!badFine(8+rays+1,2)||!badFine(unsigned(fine.size()-1),1))return 19;
    auto unbounded=world;unbounded[table+3]=0xffffffffu;
    hash=BvgSurfaceFingerprintV1(unbounded);auto invalid=fine;invalid[4]=unsigned(hash);invalid[5]=unsigned(hash>>32);
    if(ValidateBvgFallbackRefinementV1(unbounded,invalid))return 20;
    constexpr unsigned faces=384,shellRays=faces*8;
    auto shell=world;unsigned start=unsigned(shell.size());shell.resize(start+4+2*shellRays);
    shell[start]=0x42475631u;shell[start+1]=4+2*shellRays;shell[start+2]=shellRays;shell[start+3]=8800;
    auto appendix=BuildBvgFallbackShellV1(world,shell);
    if(appendix.empty()||appendix[4+2*shellRays]!=0x5554u||appendix[4+2*shellRays+cells]!=0x15555u)return 21;
    std::copy(unbounded.begin(),unbounded.end(),shell.begin());
    appendix=BuildBvgFallbackShellV1(unbounded,shell);
    // Mark shell entries for unbounded old ray as fallback rather than empty.
    if(!appendix.empty())return 22;
    auto sentinelWorld=world;sentinelWorld.pop_back();sentinelWorld[1]=unsigned(sentinelWorld.size());
    sentinelWorld[table+1]=0xffffffffu;
    for(unsigned i=1;i<rays;++i)sentinelWorld[table+2*i]=0;
    std::vector<unsigned> bfs(8+rays+4+1);
    bfs[0]=0x42465331u;bfs[1]=unsigned(bfs.size());bfs[2]=rays;bfs[3]=1;
    hash=BvgSurfaceFingerprintV1(sentinelWorld);bfs[4]=unsigned(hash);bfs[5]=unsigned(hash>>32);
    bfs[8]=1;bfs[8+rays+1]=1;bfs[8+rays+2]=1;bfs[8+rays+3]=1;
    if(!ValidateBvgSentinelCacheV1(sentinelWorld,bfs))return 23;
    auto badSentinel=[&](unsigned p,unsigned x){auto v=bfs;v[p]=x;return !ValidateBvgSentinelCacheV1(sentinelWorld,v);};
    if(!badSentinel(4,0)||!badSentinel(9,1)||!badSentinel(8+rays+2,8193)||!badSentinel(8+rays+3,0)||!badSentinel(unsigned(bfs.size()-1),1))return 24;
    auto partial=sentinelWorld;partial[table+3]=0xffffffffu;
    auto invalidBfs=bfs;hash=BvgSurfaceFingerprintV1(partial);invalidBfs[4]=unsigned(hash);invalidBfs[5]=unsigned(hash>>32);
    if(ValidateBvgSentinelCacheV1(partial,invalidBfs))return 25;
    std::cout<<"PASS sentinel cache provenance and whole-cell budget constraints\n";
    std::cout<<"PASS GI fallback refinement provenance, subset and budget constraints\n";
    std::cout<<"PASS chart ABI v2/v3 and "<<tested+1<<" malformed table cases\n";
}
