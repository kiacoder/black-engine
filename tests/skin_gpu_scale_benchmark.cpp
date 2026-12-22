#include "skin_scale_fixture.h"
#include "skin_gpu.h"
#include "rhi/rhi_device.h"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <iomanip>
#include <string_view>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace {
using namespace black;
using namespace black::test::skin_scale;
using Clock=std::chrono::steady_clock;

bool visible(const std::vector<std::uint8_t>& p) {
    if(p.size()<8||p.size()%4)return false;
    for(std::size_t i=4;i<p.size();i+=4)
        if(p[i]!=p[0]||p[i+1]!=p[1]||p[i+2]!=p[2])return true;
    return false;
}
std::uint64_t hash(const std::vector<std::uint8_t>& p) {
    std::uint64_t h=14695981039346656037ull;
    for(auto b:p){h^=b;h*=1099511628211ull;}
    return h;
}
bool run(HWND wnd,rhi::Api api,const Scenario& s) {
    const auto mesh=makeMesh(s);
    std::vector<std::vector<math::Mat4>> palettes(s.characters,std::vector<math::Mat4>(s.joints));
    SkinGpuResidentRendererV1 renderer;
    std::string error;
    if(!renderer.Open(wnd,640,480,api,false,error)){std::cerr<<error<<'\n';return false;}
    for(std::uint32_t c=0;c<s.characters;++c){
        fillPalette(palettes[c],c,0);
        if(!renderer.AddMesh(mesh,palettes[c],error)){std::cerr<<error<<'\n';return false;}
    }
    const auto columns=(std::min)(s.characters,8u);
    const auto rows=(s.characters+7u)/8u;
    const auto cx=static_cast<float>(columns-1u)*1.5f, cy=static_cast<float>(rows-1u)*1.5f+1.f;
    const auto spanX=static_cast<float>(columns)*3.2f,spanY=static_cast<float>(rows)*3.2f;
    math::Mat4 vp{};
    vp.at(0,0)=1.8f/spanX;vp.at(1,1)=1.8f/spanY;vp.at(2,2)=.1f;
    vp.at(3,0)=-cx*vp.at(0,0);vp.at(3,1)=-cy*vp.at(1,1);vp.at(3,2)=.5f;vp.at(3,3)=1.f;
    std::vector<double> times;
    std::vector<std::uint8_t> pixels;
    std::uint64_t h0=0,hEnd=0;
    const auto whole=Clock::now();
    for(std::uint32_t frame=0;frame<=s.frames;++frame){
        const auto start=Clock::now();
        for(std::uint32_t c=0;c<s.characters;++c)fillPalette(palettes[c],c,frame);
        const bool verify=frame==0u||frame==s.frames;
        if(!renderer.Render(palettes,vp,error,verify?&pixels:nullptr)){
            std::cerr<<s.name<<" GPU render failed: "<<error<<'\n';return false;
        }
        if(verify){
            if(!visible(pixels)){std::cerr<<"No visible GPU geometry\n";return false;}
            if(frame==0)h0=hash(pixels);else hEnd=hash(pixels);
        }else times.push_back(std::chrono::duration<double,std::milli>(Clock::now()-start).count());
    }
    if(h0==hEnd){std::cerr<<s.name<<" GPU frame unchanged\n";return false;}
    const double wholeMs=std::chrono::duration<double,std::milli>(Clock::now()-whole).count();
    std::sort(times.begin(),times.end());
    const auto i95=(times.size()*95u+99u)/100u-1u;
    std::cout<<std::fixed<<std::setprecision(3)<<s.name
        <<" vertices_per_character="<<mesh.vertices.size()<<" joints="<<s.joints<<" characters="<<s.characters
        <<" frames="<<s.frames<<" submit_ms_p50="<<times[times.size()/2u]
        <<" submit_ms_p95="<<times[i95]<<" batch_wall_ms="<<wholeMs<<" including_checkpoints="<<(s.frames+1u)
        <<" hash_start="<<h0<<" hash_end="<<hEnd<<'\n';
    return true;
}
}
int main(int argc,char** argv){
    if(argc<2||argc>3){std::cerr<<"usage: skin_gpu_scale_benchmark <d3d12|vulkan> [--full]\n";return 2;}
    const std::string_view mode=argv[1];
    if(mode!="d3d12"&&mode!="vulkan")return 2;
    const bool full=argc==3&&std::string_view(argv[2])=="--full";
    if(argc==3&&!full)return 2;
    HWND wnd=CreateWindowExW(0,L"STATIC",L"Skin scale benchmark",WS_POPUP,0,0,640,480,
        nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!wnd)return 3;
    const auto backend=mode=="d3d12"?black::rhi::Api::Direct3D:black::rhi::Api::Vulkan;
    for(const auto& s:Cases(full))if(!run(wnd,backend,s)){DestroyWindow(wnd);return 1;}
    DestroyWindow(wnd);return 0;
}
