#include "renderer.h"
#include "rhi_test_common.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string_view>
#include <vector>

using namespace black;
namespace {
constexpr std::uint32_t width=127u,height=93u;
struct Frame {
    std::vector<std::uint8_t> color;
    std::vector<float> depth;
};
bool Capture(Renderer& renderer,const Scene& scene,Frame& frame) {
    for(int i=0;i<2;++i)if(!renderer.Render(scene)) {
        std::cerr<<"opaque order render: "<<renderer.LastError()<<'\n';return false;
    }
    if(!renderer.LastVerificationFramePixels(frame.color)||
       frame.color.size()!=std::size_t(width)*height*4u)return false;
    const auto snapshot=renderer.LastEditorDepthFrameV1();
    if(!snapshot.pixels||snapshot.width!=width||snapshot.height!=height||
       snapshot.rowFloats<width||!snapshot.serial||
       snapshot.pixels->size()<std::size_t(snapshot.rowFloats)*height)return false;
    frame.depth.clear();frame.depth.reserve(std::size_t(width)*height);
    for(std::uint32_t y=0;y<height;++y) {
        auto row=snapshot.pixels->begin()+std::size_t(y)*snapshot.rowFloats;
        frame.depth.insert(frame.depth.end(),row,row+width);
    }
    return std::all_of(frame.depth.begin(),frame.depth.end(),[](float z){
        return std::isfinite(z)&&z>=0.f&&z<=1.f;
    });
}
std::shared_ptr<const MeshData> Triangle(float z,bool red) {
    auto mesh=std::make_shared<MeshData>();
    const std::array<float,3> color=red?std::array<float,3>{.9f,.15f,.1f}:
                                        std::array<float,3>{.1f,.75f,.95f};
    mesh->vertices={{{0.f,.6f,z},{color[0],color[1],color[2]}},
                    {{.6f,-.5f,z},{color[0],color[1],color[2]}},
                    {{-.6f,-.5f,z},{color[0],color[1],color[2]}}};
    mesh->indices={0,1,2};
    return mesh;
}
bool Equal(const Frame& a,const Frame& b){return a.color==b.color&&a.depth==b.depth;}
bool Run(Renderer& renderer,float separation,bool assertNearest) {
    const auto a=Triangle(.4f,true),b=Triangle(.4f+separation,false);
    Scene empty,frontOnly,backOnly,combined;
    if(!frontOnly.Add(MeshInstance{a})||!backOnly.Add(MeshInstance{b}))return false;
    Frame blank,front,back,before,after;
    if(!Capture(renderer,empty,blank)||!Capture(renderer,frontOnly,front)||
       !Capture(renderer,backOnly,back))return false;
    const auto covered=std::count_if(front.depth.begin(),front.depth.end(),[](float d){return d<1.f;});
    if(covered<100||front.color==blank.color||back.color==blank.color||
       front.color==back.color||front.depth==blank.depth)return false;
    if(assertNearest&&front.depth==back.depth)return false;
    const auto oldA=combined.Add(MeshInstance{a}),oldB=combined.Add(MeshInstance{b});
    if(!oldA||!oldB||!Capture(renderer,combined,before))return false;
    if(!combined.Remove(oldA)||!combined.Remove(oldB))return false;
    const auto newA=combined.Add(MeshInstance{a}),newB=combined.Add(MeshInstance{b});
    if(!newA||!newB||newA.index!=oldB.index||newB.index!=oldA.index||
       newA.generation==oldB.generation||newB.generation==oldA.generation||
       combined.IsAlive(oldA)||combined.IsAlive(oldB)||!Capture(renderer,combined,after))return false;
    const auto colorEqual=before.color==after.color,depthEqual=before.depth==after.depth;
    std::cout<<"Opaque recycle offset="<<separation<<" color_equal="<<colorEqual
             <<" depth_equal="<<depthEqual<<" covered="<<covered
             <<" recycled_order=reverse\n";
    // Coincident primitives have no specified color winner. Record color
    // equality as diagnostic only, not as a stable ordering requirement.
    if(!assertNearest)
        return depthEqual&&before.depth==front.depth&&before.color!=blank.color&&after.color!=blank.color;
    // The near-only rendering is an independent reference: equality must
    // not merely compare two identical but empty or wrong combined frames.
    return Equal(before,front)&&Equal(after,front)&&depthEqual&&colorEqual;
}
}
int main(int argc,char** argv) {
    const std::string_view mode=argc==1?"warp":argc==2?argv[1]:"";
    if(mode!="warp"&&mode!="d3d12"&&mode!="vulkan")return 2;
    const bool warp=mode=="warp";
    const auto api=mode=="vulkan"?rhi::Api::Vulkan:rhi::Api::Direct3D;
    _putenv_s("BLACK_ENGINE_FRAME_GRAPH","1");
    _putenv_s("BLACK_ENGINE_HDR_SCENE","0");
    _putenv_s("BLACK_ENGINE_GPU_CULLING","0");
    _putenv_s("BLACK_ENGINE_BLACK_HORIZON","0");
    _putenv_s("BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS","1");
    HWND window=rhi_test::CreateHiddenWindow(L"BlackEngineOpaqueDepthOrder");
    if(!window)return 1;
    bool passed=false;
    {
        Renderer renderer;
        renderer.SetGpuHint(warp?"warp":"nvidia");
        renderer.SetVsync(false);
        renderer.SetEditorFrameCompletionV1(true);
        renderer.SetEditorDepthCaptureV1(true);
        renderer.SetVerificationReadbackEnabled(true);
        if(renderer.Initialize(window,width,height,api)) {
            const auto diag=renderer.Diagnostics();
            const bool software=renderer.IsVerifiedSoftwareAdapterV1();
            std::cout<<"Opaque order adapter: "<<std::string(diag.adapterName.begin(),diag.adapterName.end())
                     <<" backend="<<diag.backendName<<" software verified="<<(software?"yes":"no")<<'\n';
            if(software==warp&&(warp||diag.adapterName.find(L"NVIDIA")!=std::wstring::npos)&&
               diag.backendName==(api==rhi::Api::Vulkan?"Vulkan":"Direct3D 12")) {
                renderer.SetView(math::Identity());
                renderer.SetProjection(math::Identity());
                passed=Run(renderer,0.f,false)&&Run(renderer,.02f,true);
            }
        } else std::cerr<<"opaque order initialization: "<<renderer.LastError()<<'\n';
    }
    DestroyWindow(window);
    if(passed)std::cout<<"PASS: opaque depth-separated slot recycling matches nearest-only color and depth; coplanar color winner unspecified\n";
    return passed?0:1;
}
