#include "renderer.h"
#include "camera.h"
#include "rhi_test_common.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <memory>
#include <string_view>
#include <vector>

using namespace black;
namespace {
bool ResizeWindow(HWND hwnd,unsigned w,unsigned h){
    RECT r{0,0,static_cast<LONG>(w),static_cast<LONG>(h)};
    return AdjustWindowRect(&r,WS_OVERLAPPEDWINDOW,FALSE)&&
        SetWindowPos(hwnd,nullptr,0,0,r.right-r.left,r.bottom-r.top,
                     SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
}
bool Run(HWND hwnd,rhi::Api api,bool warp,bool filmic,bool sdr){
    using Result=DisplayAdjustmentResultV1;
    Renderer renderer;
    const DisplayAdjustmentV1 profile{1.15f,.85f,.65f};
    if(renderer.SupportsDisplayAdjustmentV1()||
       renderer.SetDisplayAdjustmentV1(profile)!=Result::unsupported||
       renderer.GetDisplayAdjustmentV1()!=DisplayAdjustmentV1{})return false;
    renderer.SetVsync(false);
    renderer.SetDirect3DGeneration({12,0});
    if(warp)renderer.SetGpuHint("warp");
    else renderer.SetGpuHint("nvidia");
    RendererOptionsV1 options;
    options.nativeFilmicCompositeV1=filmic;
    unsigned w=127,h=93;
    if(!ResizeWindow(hwnd,w,h)||!renderer.Initialize(hwnd,w,h,api,options)){
        std::cerr<<"display renderer initialization: "<<renderer.LastError()<<'\n';return false;
    }
    if(!renderer.SupportsDisplayAdjustmentV1()||(warp&&!renderer.IsVerifiedSoftwareAdapterV1())||
       (!warp&&renderer.IsVerifiedSoftwareAdapterV1()))return false;
    const auto identity=renderer.Diagnostics();
    std::wcout<<L"Display fixture adapter: "<<identity.adapterName<<L'\n';
    Scene scene;
    auto mesh=std::make_shared<MeshData>();
    mesh->vertices={{{0.f,.6f,0.f},{1.f,.2f,.1f}},
                    {{.6f,-.4f,0.f},{.1f,.8f,.3f}},
                    {{-.6f,-.4f,0.f},{.2f,.4f,1.f}}};
    mesh->indices={0,1,2};
    if(!scene.Add(MeshInstance{mesh}))return false;
    Camera camera;camera.position={0,0,2};
    auto applyCamera=[&](){
        renderer.SetView(camera.View());
        renderer.SetProjection(math::PerspectiveFovRH(1.04719755f,float(w)/float(h),.1f,100.f));
    };
    applyCamera();
    renderer.SetVerificationReadbackEnabled(true);
    const auto capture=[&](std::vector<std::uint8_t>& bytes){
        for(int i=0;i<2;++i)if(!renderer.Render(scene)){
            std::cerr<<"display render: "<<renderer.LastError()<<'\n';return false;
        }
        return renderer.LastVerificationFramePixels(bytes)&&bytes.size()==std::size_t(w)*h*4;
    };
    std::uint64_t compared=0,changed=0;
    int maxError=0;
    const auto verify=[&](const std::vector<std::uint8_t>& base,const std::vector<std::uint8_t>& adjusted,DisplayAdjustmentV1 p){
        if(base.size()!=adjusted.size())return false;
        for(std::size_t i=0;i<base.size();i+=4){
            std::array<std::uint8_t,4> input{base[i],base[i+1],base[i+2],base[i+3]},expected{};
            if(!ApplyDisplayAdjustmentRgba8V1(p,input,expected)||adjusted[i+3]!=input[3])return false;
            bool difference=false;
            for(unsigned c=0;c<3;++c){
                const int error=std::abs(int(adjusted[i+c])-int(expected[c]));
                maxError=(std::max)(maxError,error);
                if(error>1){
                    std::cerr<<"display byte mismatch at "<<i/4<<" channel "<<c<<" actual "<<int(adjusted[i+c])<<" expected "<<int(expected[c])<<'\n';return false;
                }
                difference|=adjusted[i+c]!=base[i+c];
            }
            changed+=difference; ++compared;
        }
        return true;
    };
    std::vector<std::uint8_t> baseline,actual,restored;
    if(!capture(baseline)||renderer.GetDisplayAdjustmentV1()!=DisplayAdjustmentV1{})return false;
    std::size_t nonBackground=0;
    for(std::size_t i=0;i<baseline.size();i+=4)
        if(!std::equal(baseline.begin(),baseline.begin()+3,baseline.begin()+i))++nonBackground;
    if(!nonBackground){std::cerr<<"Display fixture did not render varied RGB\n";return false;}
    std::cout<<"Display fixture non-background pixels="<<nonBackground<<'\n';
    for(auto p:{profile,DisplayAdjustmentV1{1.f,1.f,0.f},
                DisplayAdjustmentV1{2.f,2.f,2.f},DisplayAdjustmentV1{0.f,1.f,1.f}}){
        if(renderer.SetDisplayAdjustmentV1(p)!=Result::applied||renderer.GetDisplayAdjustmentV1()!=p||
           !capture(actual)||!verify(baseline,actual,p))return false;
    }
    const auto prior=renderer.GetDisplayAdjustmentV1();
    if(renderer.SetDisplayAdjustmentV1({1.f,std::numeric_limits<float>::quiet_NaN(),1.f})!=Result::invalidProfile||
       renderer.SetDisplayAdjustmentV1({1.f,1.f,2.01f})!=Result::invalidProfile||
       renderer.GetDisplayAdjustmentV1()!=prior||renderer.SetReplayToneTargetV1(true,true))return false;
    if(renderer.SetDisplayAdjustmentV1({})!=Result::applied||!capture(restored)||restored!=baseline)return false;
    // Resize while active, render without requesting readback, and then verify
    // the new extent against its own neutral baseline.
    if(renderer.SetDisplayAdjustmentV1(profile)!=Result::applied)return false;
    renderer.SetVerificationReadbackEnabled(false);
    w=139;h=101;
    if(!ResizeWindow(hwnd,w,h)||!renderer.Resize(w,h))return false;
    applyCamera();
    for(int i=0;i<5;++i)if(!renderer.Render(scene))return false;
    if(renderer.LastVerificationFramePixels(actual))return false;
    renderer.SetVerificationReadbackEnabled(true);
    if(!capture(actual)||renderer.SetDisplayAdjustmentV1({})!=Result::applied||
       !capture(baseline)||!verify(baseline,actual,profile))return false;
    if(!capture(restored)||restored!=baseline||changed==0)return false;
    // Small-fixture timing, not a production scene or FPS benchmark.
    // Wait for matching delayed samples by warming each mode, then collect
    // unique GPU frame serials, without enabling verification readback.
    renderer.SetVerificationReadbackEnabled(false);
    std::array<std::vector<std::uint64_t>,2> gpuTimes;
    for(unsigned pair=0;pair<3;++pair)for(unsigned lane=0;lane<2;++lane){
        const unsigned active=(pair+lane)%2;
        if(renderer.SetDisplayAdjustmentV1(active?profile:DisplayAdjustmentV1{})!=Result::applied)return false;
        std::uint64_t lastSerial=0;
        for(int frame=0;frame<24;++frame){
            if(!renderer.Render(scene)||renderer.LastVerificationFramePixels(actual))return false;
            const auto d=renderer.Diagnostics();
            if(frame>=8&&d.gpuTimingAvailable&&d.gpuTimestampSerial!=lastSerial&&d.gpuTimeNanoseconds){
                gpuTimes[active].push_back(d.gpuTimeNanoseconds);
                lastSerial=d.gpuTimestampSerial;
            }
        }
    }
    for(auto& lane:gpuTimes)std::sort(lane.begin(),lane.end());
    if(!gpuTimes[0].empty()&&!gpuTimes[1].empty())
        std::cout<<"Small-fixture GPU frame ns neutral="<<gpuTimes[0][gpuTimes[0].size()/2]
                 <<" adjusted="<<gpuTimes[1][gpuTimes[1].size()/2]
                 <<" samples="<<gpuTimes[0].size()<<"/"<<gpuTimes[1].size()<<'\n';
    else std::cout<<"GPU timestamps unavailable; timing not qualified\n";
    if(renderer.SetDisplayAdjustmentV1({})!=Result::applied)return false;
    std::cout<<"Display adjustment "<<(warp?"verified WARP":api==rhi::Api::Vulkan?"Vulkan":"D3D12")
        <<(sdr?" direct SDR":filmic?" filmic":" Reinhard")<<" pixels="<<compared<<" changed="<<changed<<" max RGB byte error="
        <<maxError<<" exact alpha and neutral, resize and readback-disabled PASS\n";
    return true;
}
}
int main(int argc,char** argv){
    const std::string_view mode=argc>1?argv[1]:"warp";
    const bool warp=mode=="warp",vulkan=mode=="vulkan",filmic=argc>2&&std::string_view(argv[2])=="filmic";
    const bool unsupported=argc>2&&std::string_view(argv[2])=="unsupported";
    const bool sdr=argc>2&&std::string_view(argv[2])=="sdr";
    if(!warp&&!vulkan&&mode!="d3d12")return 2;
    _putenv_s("BLACK_ENGINE_HDR_SCENE",sdr||unsupported?"0":"1");
    _putenv_s("BLACK_ENGINE_FRAME_GRAPH",unsupported?"0":"1");
    _putenv_s("BLACK_ENGINE_GPU_CULLING","0");
    _putenv_s("BLACK_ENGINE_H36B_FOG","0");
    _putenv_s("BLACK_ENGINE_VOLUMETRIC_CLOUDS","0");
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackEngineDisplayAdjustmentTest");
    if(!hwnd)return 1;
    const auto api=vulkan?rhi::Api::Vulkan:rhi::Api::Direct3D;
    bool pass=false;
    if(unsupported){
        // The normal renderer remains functional without its offscreen graph,
        // but nonneutral profiles must use the caller's CPU fallback.
        Renderer renderer;renderer.SetVsync(false);renderer.SetDirect3DGeneration({12,0});
        if(warp)renderer.SetGpuHint("warp");else renderer.SetGpuHint("nvidia");
        Scene scene;
        pass=ResizeWindow(hwnd,127,93)&&renderer.Initialize(hwnd,127,93,api)&&
             (!warp||renderer.IsVerifiedSoftwareAdapterV1())&&!renderer.SupportsDisplayAdjustmentV1()&&
             renderer.SetDisplayAdjustmentV1({1.1f,1.f,1.f})==DisplayAdjustmentResultV1::unsupported&&
             renderer.GetDisplayAdjustmentV1()==DisplayAdjustmentV1{}&&
             renderer.SetDisplayAdjustmentV1({})==DisplayAdjustmentResultV1::applied&&renderer.Render(scene);
        std::cout<<"Disabled offscreen graph: neutral presentation and explicit unsupported profile "<<(pass?"PASS":"FAIL")<<'\n';
    }else pass=Run(hwnd,api,warp,filmic,sdr);
    DestroyWindow(hwnd);
    return pass?0:1;
}
