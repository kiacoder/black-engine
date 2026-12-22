#include "skin_gpu.h"
#include "rhi/rhi_device.h"
#include <windows.h>
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <string_view>

namespace {
using namespace black;
struct Window {
    HWND h{};
    ~Window() {if(h)DestroyWindow(h);}
};
MeshData triangle() {
    MeshData m;
    m.vertices={{{-.18f,-.2f,.5f},{1,1,1}},{{.18f,-.2f,.5f},{1,1,1}},{{0,.2f,.5f},{1,1,1}}};
    m.indices={0,1,2};
    for(unsigned i=0;i<3;++i) {
        m.normals.push_back({0,0,1});
        m.tangents.push_back({1,0,0,1});
        m.jointIndices.push_back({0,0,0,0});
        m.jointWeights.push_back({1,0,0,0});
    }
    return m;
}
struct Centers {
    std::array<double,2> x{},y{};
    std::array<unsigned,2> count{};
    std::array<double,2> green{};
};
bool centers(const std::vector<std::uint8_t>& pixels,unsigned w,unsigned h,Centers& result) {
    if(pixels.size()!=std::size_t(w)*h*4u)return false;
    result={};
    for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x) {
        const auto i=(std::size_t(y)*w+x)*4u;
        if(int(pixels[i+1])-pixels[i]>25&&int(pixels[i+2])-pixels[i]>40) {
            const unsigned side=x<w/2?0u:1u;
            result.x[side]+=x;result.y[side]+=y;
            result.green[side]+=pixels[i+1];
            ++result.count[side];
        }
    }
    for(unsigned i=0;i<2;++i) {
        if(result.count[i]<64u)return false;
        result.x[i]/=result.count[i];result.y[i]/=result.count[i];
        result.green[i]/=result.count[i];
    }
    return true;
}
}
int main(int argc,char** argv) {
    using namespace black;
    constexpr unsigned width=256,height=192;
    std::cout<<std::unitbuf;
    if(argc!=2)return 2;
    const auto api=std::string_view(argv[1])=="vulkan"?rhi::Api::Vulkan:rhi::Api::Direct3D;
    if(std::string_view(argv[1])!="vulkan"&&std::string_view(argv[1])!="d3d12")return 2;
    WNDCLASSW cls{};cls.hInstance=GetModuleHandleW(nullptr);cls.lpfnWndProc=DefWindowProcW;
    cls.lpszClassName=L"BlackEngineGpuResidentTest";
    if(!RegisterClassW(&cls))return 1;
    RECT rect{0,0,width,height};AdjustWindowRect(&rect,WS_OVERLAPPEDWINDOW,FALSE);
    Window window{CreateWindowW(cls.lpszClassName,L"Resident skin qualification",WS_OVERLAPPEDWINDOW,
        0,0,rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,cls.hInstance,nullptr)};
    if(!window.h)return 1;
    SkinGpuResidentRendererV1 resident;
    std::string error;
    if(!resident.Open(window.h,width,height,api,false,error)) {
        std::cerr<<"Resident open: "<<error<<'\n';return 1;
    }
    const auto mesh=triangle();
    std::vector<std::vector<math::Mat4>> palettes(2,std::vector<math::Mat4>(1,math::Identity()));
    palettes[0][0].at(3,0)=-.55f;palettes[1][0].at(3,0)=.55f;
    // Immutable deltas, signed animated weights, normal/tangent updates
    // prior to skinning. Left rig has one morph, right rig has none.
    const std::vector<MeshNormal> pos(3,MeshNormal{.1f,0,0});
    const std::vector<MeshNormal> nor(3,MeshNormal{0,.5f,-.5f});
    const std::vector<MeshNormal> tan(3,MeshNormal{-1.f,0,0});
    const std::array<SkinGpuMorphTargetViewV1,1> morph={SkinGpuMorphTargetViewV1{pos,nor,tan}};
    // Left also consumes a second influence stream; the right remains a
    // normal four-influence mesh to exercise mixed packed strides.
    auto extended=mesh;
    extended.jointIndices1.assign(mesh.vertices.size(),MeshJointIndices{1,1,1,1});
    extended.jointWeights1.assign(mesh.vertices.size(),MeshJointWeights{.5f,0,0,0});
    for(auto& weights:extended.jointWeights)weights={.5f,0,0,0};
    palettes[0].push_back(palettes[0][0]);
    auto invalid=morph;invalid[0].position=std::span<const MeshNormal>(pos.data(),2);
    if(resident.AddMesh(extended,palettes[0],invalid,error)||error.empty())return 1;
    if(!resident.AddMesh(extended,palettes[0],morph,error)||!resident.AddMesh(mesh,palettes[1],error)) {
        std::cerr<<"Resident mesh: "<<error<<'\n';return 1;
    }
    std::vector<std::vector<float>> weights={{0.f},{}};
    std::vector<std::uint8_t> pixels;
    if(!resident.Render(palettes,weights,math::Identity(),error,&pixels)) {
        std::cerr<<"Resident initial: "<<error<<'\n';return 1;
    }
    Centers initial{},final{};
    if(!centers(pixels,width,height,initial)){std::cerr<<"No two rendered triangles\n";return 1;}
    // No status/pixel readback on intermediate frames; exercise resource
    // reuse, queue ordering, command-list dispatch descriptor snapshots.
    for(unsigned i=1;i<=12;++i) {
        palettes[0][0].at(3,0)=-.55f+.22f*float(i)/12.f;
        palettes[0][1].at(3,0)=-.55f+.32f*float(i)/12.f;
        palettes[0][1].at(3,1)=.10f*float(i)/12.f;
        palettes[1][0].at(3,0)= .55f-.12f*float(i)/12.f;
        palettes[0][0].at(3,1)= .10f*float(i)/12.f;
        palettes[1][0].at(3,1)=-.07f*float(i)/12.f;
        weights[0][0]=.5f*float(i)/12.f;
        if(!resident.Render(palettes,weights,math::Identity(),error)) {
            std::cerr<<"Resident reuse: "<<error<<'\n';return 1;
        }
    }
    if(!resident.Render(palettes,weights,math::Identity(),error,&pixels)||!centers(pixels,width,height,final)) {
        std::cerr<<"Resident final: "<<error<<'\n';return 1;
    }
    const auto left=final.x[0]-initial.x[0],right=final.x[1]-initial.x[1];
    if(std::abs(left-.32*width*.5)>1.5||std::abs(right+.12*width*.5)>1.5||
       std::abs((final.y[0]-initial.y[0])+.10*height*.5)>1.5||
       std::abs((final.y[1]-initial.y[1])-.07*height*.5)>1.5||
       final.green[0]<initial.green[0]+10.0||std::abs(final.green[1]-initial.green[1])>1.0) {
        std::cerr<<"Independent triangle translation mismatch: "<<left<<" "<<right<<'\n';return 1;
    }
    // CPU-side invalid input is rejected before recording; old capture and
    // renderer remain usable. GPU-singular input gets a status failure even
    // if some/whole triangle would not be visible in the final framebuffer.
    const auto snapshot=pixels;
    auto bad=palettes;
    bad[1].clear();
    if(resident.Render(bad,weights,math::Identity(),error,&pixels)||pixels!=snapshot||error.empty())return 1;
    bad=palettes;bad[1][0].at(0,0)=0;
    if(resident.Render(bad,weights,math::Identity(),error,&pixels)||pixels!=snapshot||error.empty())return 1;
    auto badWeights=weights;badWeights[0][0]=std::numeric_limits<float>::quiet_NaN();
    if(resident.Render(palettes,badWeights,math::Identity(),error,&pixels)||pixels!=snapshot||error.empty())return 1;
    badWeights=weights;badWeights[0].clear();
    if(resident.Render(palettes,badWeights,math::Identity(),error,&pixels)||pixels!=snapshot||error.empty())return 1;
    // At weight one the authored tangent collapses to zero. Shader status
    // tail must reject the frame even though invalid vertices draw magenta.
    badWeights=weights;badWeights[0][0]=1.f;
    if(resident.Render(palettes,badWeights,math::Identity(),error,&pixels)||pixels!=snapshot||error.empty())return 1;
    // Signed weights: compare translation and shading to the +.5 frame while
    // keeping bone matrices fixed. Then return to the exact previous capture.
    auto signedWeights=weights;signedWeights[0][0]=-.5f;
    Centers negative{};
    if(!resident.Render(palettes,signedWeights,math::Identity(),error,&pixels)||
       !centers(pixels,width,height,negative)||
       std::abs(final.x[0]-negative.x[0]-.1*width*.5)>1.5||negative.green[0]>=final.green[0]) {
        std::cerr<<"Signed resident morph mismatch: "<<error<<'\n';return 1;
    }
    if(!resident.Render(palettes,weights,math::Identity(),error,&pixels)||pixels!=snapshot) {
        std::cerr<<"Resident recovery mismatch: "<<error<<'\n';return 1;
    }
    std::cout<<"Resident skin PASS: two independently moved triangles, 12 no-readback frames, centroid shifts "
             <<left<<", "<<right<<" px; signed morphs alter geometry and normal shade, bad weights and degenerate tangent status preserve capture and recover\n";
    return 0;
}
