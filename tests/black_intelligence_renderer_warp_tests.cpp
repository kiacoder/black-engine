#include "black_intelligence.h"
#include "renderer.h"
#include "rhi_test_common.h"
#include <windows.h>
#include <iostream>
#include <memory>

int main(){
    using namespace black;
    using namespace black::intelligence;
    _putenv_s("BLACK_ENGINE_CPU_PROFILE","1");
    _putenv_s("BLACK_ENGINE_FRAME_GRAPH","1");
    _putenv_s("BLACK_ENGINE_GPU_CULLING","0");
    _putenv_s("BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS","1");
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackIntelligenceRendererMetrics");
    if(!hwnd)return 1;
    struct Window{HWND h;~Window(){DestroyWindow(h);}} window{hwnd};
    Renderer renderer;renderer.SetDirect3DGeneration({12,0});renderer.SetGpuHint("warp");renderer.SetVsync(false);
    if(!renderer.Initialize(hwnd,127,93,rhi::Api::Direct3D)||!renderer.IsVerifiedSoftwareAdapterV1()){
        std::cerr<<"WARP renderer startup: "<<renderer.LastError()<<'\n';return 1;
    }
    Scene scene;auto mesh=std::make_shared<MeshData>();
    mesh->vertices={{{0.f,.6f,0.f},{1.f,.2f,.1f}},{{.6f,-.4f,0.f},{.1f,.8f,.3f}},{{-.6f,-.4f,0.f},{.2f,.4f,1.f}}};
    mesh->indices={0,1,2};
    auto entity=scene.Add(MeshInstance{mesh});if(!entity)return 1;
    renderer.SetView(math::LookAtRH({0,0,3},{0,0,0},{0,1,0}));
    renderer.SetProjection(math::PerspectiveFovRH(.8f,127.f/93.f,.1f,100.f));
    SessionV1 session;std::uint64_t id=0;
    if(session.Open(scene,{true,false},id)!=ErrorV1::ok)return 1;
    RendererMetricsV1 sample;
    if(session.ReadRendererDiagnostics({kProtocolV1,id,1},scene,sample)!=ErrorV1::unsupported)return 1;
    if(!renderer.Render(scene)){
        std::cerr<<"render: "<<renderer.LastError()<<'\n';return 1;
    }
    const auto native=renderer.Diagnostics();
    if(session.PublishRendererDiagnostics(scene,native)!=ErrorV1::ok||
       session.ReadRendererDiagnostics({kProtocolV1,id,2},scene,sample)!=ErrorV1::ok||
       !sample.frameSerial||sample.frameSerial!=native.frameSerial||
       sample.submissionSerial!=native.lastSubmittedSerial||
       sample.directDrawCalls!=native.directDrawCalls||sample.instancedDrawCalls!=native.instancedDrawCalls||
       sample.indirectDrawCalls!=native.gpuIndirectDrawCalls||sample.horizonLitDrawCalls!=native.blackHorizonLitDrawCalls||
       sample.backendApi!=static_cast<std::uint32_t>(native.runtimeCapabilities.api)||
       sample.backendTier!=static_cast<std::uint32_t>(native.runtimeCapabilities.tier)||
       sample.runtimeFeatures!=native.runtimeCapabilities.features||
       sample.offlineShaderHits!=native.shaderStartup.offlineShaderHits||
       sample.onlineShaderCompileCalls!=native.shaderStartup.onlineCompileCalls||
       sample.offlineShadersVerified!=native.shaderStartup.offlineVerified||
       sample.blackMeshStreamingFailures!=native.blackMeshStreamingFailureCount||
       sample.sceneRevision!=scene.Revision()||
       sample.frameGraphEnabled!=native.frameGraphEnabled||
       !sample.cpuRenderNanoseconds||*sample.cpuRenderNanoseconds!=native.cpuRenderTotalNanoseconds||
       (native.gpuTimingAvailable&&native.gpuTimestampSerial&&
        (!sample.gpuTimestampSerial||*sample.gpuTimestampSerial!=native.gpuTimestampSerial||!sample.gpuFrameNanoseconds||
         *sample.gpuFrameNanoseconds!=native.gpuTimeNanoseconds)))
        return 1;
    std::wcout<<L"Black Intelligence diagnostics adapter: "<<native.adapterName<<L" verified software=yes\n";
    std::cout<<"Frame "<<sample.frameSerial<<" submission "<<sample.submissionSerial
             <<" direct "<<sample.directDrawCalls<<" CPU ns "<<*sample.cpuRenderNanoseconds<<"\n";
    auto moved=math::Identity();moved.at(3,0)=.125f;
    if(!scene.UpdateTransform(entity,moved)||
       session.ReadRendererDiagnostics({kProtocolV1,id,3},scene,sample)!=ErrorV1::stale||
       !renderer.Render(scene)||session.PublishRendererDiagnostics(scene,renderer.Diagnostics())!=ErrorV1::ok||
       session.ReadRendererDiagnostics({kProtocolV1,id,4},scene,sample)!=ErrorV1::ok||
       sample.sceneRevision!=scene.Revision()||session.Revoke()!=ErrorV1::ok)return 1;
    std::cout<<"PASS: actual Renderer diagnostics, exact counters, revision-bound refresh and revoke\n";
    return 0;
}
