#include "renderer.h"
#include "gltf_skin_import.h"
#include "skin_scene_gpu.h"
#include "skin_scale_fixture.h"
#include <windows.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <chrono>
#include <iostream>
#include <limits>
#include <string_view>

namespace {
using namespace black;
struct Window {HWND h{};~Window(){if(h)DestroyWindow(h);}};
std::shared_ptr<MeshData> Floor(){
    auto m=std::make_shared<MeshData>();
    m->vertices={{{-3,0,-3},{.7f,.7f,.7f}},{{-3,0,3},{.7f,.7f,.7f}},
                 {{3,0,3},{.7f,.7f,.7f}},{{3,0,-3},{.7f,.7f,.7f}}};
    m->indices={0,1,2,0,2,3};m->normals.assign(4,{0,1,0});m->texcoords0={{0,0},{0,1},{1,1},{1,0}};
    auto mat=std::make_shared<horizon::MaterialAssetV1>();mat->baseColorFactor={.65f,.68f,.71f,1};
    mat->roughnessFactor=.88f;mat->doubleSided=true;m->material=mat;return m;
}
ImportedSkinnedPartV1 Actor(){
    ImportedSkinnedPartV1 part;auto& m=part.bindMesh;
    m.vertices={{{-.38f,.06f,0},{.9f,.62f,.35f}},{{.38f,.06f,0},{.9f,.62f,.35f}},
                {{.38f,1.35f,0},{.9f,.62f,.35f}},{{-.38f,1.35f,0},{.9f,.62f,.35f}}};
    m.indices={0,1,2,0,2,3};m.normals.assign(4,{0,0,1});m.tangents.assign(4,{1,0,0,1});
    m.texcoords0={{0,0},{1,0},{1,1},{0,1}};
    m.jointIndices.assign(4,{0,1,2,3});m.jointWeights.assign(4,{.125f,.125f,.125f,.125f});
    m.jointIndices1.assign(4,{4,5,6,7});m.jointWeights1.assign(4,{.125f,.125f,.125f,.125f});
    auto mat=std::make_shared<horizon::MaterialAssetV1>();mat->baseColorFactor={.72f,.42f,.19f,1};
    mat->metallicFactor=.15f;mat->roughnessFactor=.38f;mat->doubleSided=true;
    mat->baseColor={1,1,horizon::ColorEncodingV1::SRGB,{213,171,123,255}};
    mat->normalMap={1,1,horizon::ColorEncodingV1::Linear,{158,143,246,255}};
    m.material=mat;
    ImportedMorphTargetV1 target;
    target.position.assign(4,{.16f,0,.03f});
    target.normal.assign(4,{0,.2f,-.1f});
    target.tangent.assign(4,{0,.05f,0});
    part.morphTargets.push_back(std::move(target));return part;
}
std::vector<math::Mat4> Palette(float t){
    std::vector<math::Mat4> p(8,math::Identity());
    for(auto& joint:p){joint.at(3,0)=t*.55f;joint.at(3,2)=-t*.1f;}
    // The second influence set moves the final joint independently.
    p[7].at(3,0)+=t*.8f;p[6].at(1,1)=1.f+.25f*t;
    return p;
}
bool BoundFaultProbe(rhi::Api api,const ImportedSkinnedPartV1& actor,
                     const std::shared_ptr<const MeshData>& owner,
                     std::span<const SkinGpuMorphTargetViewV1> views){
    // Isolated diagnostic device, no swapchain or render pass. This does not
    // alter the production renderer's bounds or introduce a public fault hook.
    Window hidden{CreateWindowW(L"STATIC",L"Skin bound diagnostic",WS_POPUP,
        0,0,64,64,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr)};
    if(!hidden.h)return false;
    rhi::DeviceDesc desc{};desc.nativeWindow=hidden.h;desc.surfaceWidth=64;desc.surfaceHeight=64;desc.vsync=false;
    std::string error;auto dev=rhi::CreateDevice(api,desc,error);
    if(!dev){std::cerr<<error<<'\n';return false;}
    skin_scene_gpu::Pipeline pipeline(*dev);
    skin_scene_gpu::Binding binding(*dev);
    if(!pipeline.Create(error)||!binding.Create(owner,8,views,error)||!binding.EnsureVerification(error)){
        std::cerr<<error<<'\n';return false;
    }
    const auto palette=Palette(.8f);const std::array<float,1> weights={-.5f};
    skin_scene_gpu::Prepared prepared;
    if(!binding.Prepare(palette,weights,prepared,error)){std::cerr<<error<<'\n';return false;}
    MeshData morphed,deformed;
    if(!MorphBindMeshV1(actor,weights,morphed,error)||!DeformSkinMeshWorldV1(morphed,palette,deformed,error))
        return false;
    for(const auto& v:deformed.vertices)for(unsigned k=0;k<3;++k)
        if(v.position[k]<prepared.bounds.lo[k]||v.position[k]>prepared.bounds.hi[k]){
            std::cerr<<"CPU oracle escapes conservative interval\n";return false;
        }
    using Result=skin_scene_gpu::Binding::VerifyResult;
    const auto dispatch=[&](const std::vector<std::uint32_t>& words)->Result {
        const rhi::IDevice::OrderedBufferUpdateV1 update{binding.palette,0,words.data(),binding.paletteBytes};
        if(!dev->QueueOrderedBufferUpdatesV1(&update,1))return Result::BackendError;
        const auto cmd=dev->BeginCommandList();
        if(!cmd)return Result::BackendError;
        const bool ok=binding.Record(cmd,pipeline.pipe,true,error);
        dev->EndCommandList(cmd);
        if(!ok)return Result::BackendError;
        const auto fence=dev->Submit(cmd);
        if(!fence||!dev->WaitForValue(fence))return Result::BackendError;
        return binding.Verify(error);
    };
    if(dispatch(prepared.palette)!=Result::Valid){std::cerr<<error<<'\n';return false;}
    auto corrupted=prepared.palette;
    // Keep every matrix and morph weight identical, change only GPU bound
    // interval words to a tiny box not containing the known deformed vertices.
    const std::size_t boundWord=8u*12u+weights.size();
    for(unsigned k=0;k<3;++k){corrupted[boundWord+k]=skin_scene_gpu::bits(-.01f);
        corrupted[boundWord+3u+k]=skin_scene_gpu::bits(.01f);}
    if(dispatch(corrupted)!=Result::InvalidPose){std::cerr<<"GPU accepted deliberately incorrect bound\n";return false;}
    if(dispatch(prepared.palette)!=Result::Valid){std::cerr<<"GPU bound verification recovery failed: "<<error<<'\n';return false;}
    std::cout<<"GPU BOUND FAULT PASS: CPU oracle contained, deliberately corrupted bound rejected, same buffers recovered\n";
    return true;
}
bool Compare(const std::vector<std::uint8_t>& a,const std::vector<std::uint8_t>& b){
    if(a.size()!=b.size()||a.empty()||a.size()%4)return false;
    double sum=0;std::size_t changed=0,large=0;int worst=0;
    for(std::size_t i=0;i<a.size();i+=4) {
        int pixel=0;
        for(unsigned k=0;k<3;++k){const int d=std::abs(int(a[i+k])-int(b[i+k]));sum+=d;pixel=std::max(pixel,d);}
        changed+=pixel!=0;large+=pixel>12;worst=std::max(worst,pixel);
    }
    const double mean=sum/(double(a.size()/4)*3);
    const double frac=double(large)/double(a.size()/4);
    std::cout<<"PBR_CPU_GPU compare mean_abs="<<mean<<" changed_pixels="<<changed<<" large_fraction="<<frac<<" worst="<<worst<<'\n';
    // Conservative bounds may change native shadow coverage at a small
    // number of raster edges; strict image-level tolerance is retained.
    return mean<1.0&&frac<.02;
}
// Dense synthetic crowd through the real Scene/PBR renderer. This is not
// a game benchmark or a GPU timestamp: measured host time includes submission.
bool CrowdProbe(Renderer& renderer) {
    constexpr unsigned count=32, side=64, joints=128, frames=30;
    auto fixture=Actor();
    auto& m=fixture.bindMesh;
    const auto material=m.material;
    m=black::test::skin_scale::makeMesh({"pbr-crowd-32",side,side,joints,count,frames});
    m.material=material;
    auto& morph=fixture.morphTargets[0];
    morph.position.clear();morph.normal.clear();morph.tangent.clear();
    for(unsigned y=0;y<side;++y)for(unsigned x=0;x<side;++x) {
        const auto i=y*side+x;
        const float u=float(x)/float(side-1),v=float(y)/float(side-1);
        m.vertices[i].position[0]*=.32f;m.vertices[i].position[1]*=.65f;
        m.vertices[i].position[1]+=.06f;
        m.texcoords0.push_back({u,v});
        auto& a=m.jointWeights[i];for(auto& w:a)w*=.5f;
        const auto j=m.jointIndices[i][0];
        m.jointIndices1.push_back({static_cast<std::uint16_t>((j+4u)%joints),
          static_cast<std::uint16_t>((j+5u)%joints),static_cast<std::uint16_t>((j+6u)%joints),
          static_cast<std::uint16_t>((j+7u)%joints)});
        m.jointWeights1.push_back({.2f,.15f,.1f,.05f});
        morph.position.push_back({.04f*v,0,.03f*std::sin(u*6.f)});
        morph.normal.push_back({0,.03f*v,0});morph.tangent.push_back({0,.01f*v,0});
    }
    const auto owner=std::make_shared<const MeshData>(m);
    const std::array<SkinGpuMorphTargetViewV1,1> views={SkinGpuMorphTargetViewV1{morph.position,morph.normal,morph.tangent}};
    Scene scene;
    auto floor=Floor();for(auto& v:floor->vertices) {v.position[0]*=3;v.position[2]*=3;}
    if(!scene.Add({floor,math::Identity()}))return false;
    renderer.SetView(math::LookAtRH({4.f,10.f,15.f},{0,.8f,0},{0,1,0}));
    renderer.SetProjection(math::PerspectiveFovRH(.80f,320.f/240.f,.1f,40.f));
    std::array<EntityHandle,count> handles;
    std::array<std::vector<math::Mat4>,count> palettes;
    std::array<std::array<float,1>,count> weights;
    std::array<SceneGpuSkinPoseV1,count> poses;
    for(unsigned i=0;i<count;++i) {
        handles[i]=scene.Add({owner,math::Identity()});
        if(!handles[i])return false;
        palettes[i].resize(joints);
    }
    const auto fill=[&](unsigned frame) {
        for(unsigned i=0;i<count;++i) {
            black::test::skin_scale::fillPalette(palettes[i],i,frame);
            for(auto& joint:palettes[i]) {
                joint.at(3,0)-=float(i%8u)*3.f;
                joint.at(3,0)+=(float(i%8u)-3.5f)*1.65f;
                joint.at(3,1)-=float(i/8u)*3.f;
                joint.at(3,2)+=(float(i/8u)-1.5f)*2.5f;
            }
            weights[i][0]=.6f*std::sin(float(frame)*.13f+float(i)*.45f);
            poses[count-1u-i]={handles[i],palettes[i],weights[i]};
        }
    };
    const std::array<unsigned,2> samples={0,frames-1};
    std::array<std::vector<std::uint8_t>,2> cpu,gpu;
    std::string error;
    renderer.SetVerificationReadbackEnabled(true);
    for(unsigned k=0;k<samples.size();++k) {
        fill(samples[k]);
        for(unsigned i=0;i<count;++i) {
            MeshData morphed,deformed;
            if(!MorphBindMeshV1(fixture,weights[i],morphed,error)||
               !DeformSkinMeshWorldV1(morphed,palettes[i],deformed,error)) {
                std::cerr<<error<<'\n';return false;
            }
            if(!scene.Update(handles[i],{std::make_shared<const MeshData>(std::move(deformed)),math::Identity()}))
                return false;
        }
        if(!renderer.Render(scene)||!renderer.LastVerificationFramePixels(cpu[k]))return false;
    }
    if(cpu[0]==cpu[1])return false;
    for(auto h:handles)if(!scene.Update(h,{owner,math::Identity()})||!renderer.BindGpuSkinMeshV1(scene,h,joints,views))return false;
    const auto revision=scene.MeshRevision();
    fill(0);
    if(!renderer.RenderGpuSkinV1(scene,poses,true)||!renderer.LastVerificationFramePixels(gpu[0])||!Compare(cpu[0],gpu[0]))
        return false;
    const auto bytes=renderer.GpuSkinResidentBytesV1();
    if(bytes==0)return false;
    const auto validSerial=renderer.Diagnostics().frameSerial;
    // Missing pose is a true crowd-scale failure; no partial frame accepted.
    if(renderer.RenderGpuSkinV1(scene,std::span<const SceneGpuSkinPoseV1>(poses).first(count-1),true)||
       renderer.Diagnostics().frameSerial!=validSerial||renderer.GpuSkinResidentBytesV1()!=bytes)return false;
    std::vector<std::uint8_t> preserved;
    if(!renderer.LastVerificationFramePixels(preserved)||preserved!=gpu[0])return false;
    renderer.SetVerificationReadbackEnabled(false);
    std::vector<double> elapsed;
    for(unsigned f=0;f<frames;++f) {
        fill(f);
        const auto begin=std::chrono::steady_clock::now();
        if(!renderer.RenderGpuSkinV1(scene,poses,false))return false;
        elapsed.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count());
        const auto d=renderer.Diagnostics();
        if(d.gpuSkinSceneMeshesV1!=count||d.gpuSkinSceneVerticesV1!=count*side*side||
           d.gpuSkinScenePaletteBytesV1!=count*(joints*12u+1u+6u)*4u||
           d.gpuSkinSceneStatusVerifiedV1||d.gpuSkinSceneStatusRejectedV1||
           d.blackHorizonLitDrawCalls<count+1||!d.sunShadowDraws||
           renderer.GpuSkinResidentBytesV1()!=bytes||scene.MeshRevision()!=revision)return false;
    }
    renderer.SetVerificationReadbackEnabled(true);
    if(!renderer.RenderGpuSkinV1(scene,poses,true)||!renderer.LastVerificationFramePixels(gpu[1])||
       !Compare(cpu[1],gpu[1])||gpu[0]==gpu[1])return false;
    for(auto h:handles)if(scene.GetMesh(h)!=owner)return false;
    std::sort(elapsed.begin(),elapsed.end());
    std::cout<<"PBR CROWD PASS actors="<<count<<" vertices="<<count*side*side
             <<" triangles="<<count*2u*(side-1u)*(side-1u)<<" joints="<<count*joints
             <<" frames="<<frames<<" logical_resident_bytes="<<bytes
             <<" host_submit_ms_p50="<<elapsed[elapsed.size()/2]
             <<" host_submit_ms_max="<<elapsed.back()<<'\n';
    renderer.ClearGpuSkinBindingsV1();
    return renderer.GpuSkinBindingCountV1()==0&&renderer.GpuSkinResidentBytesV1()==0;
}

}
int main(int argc,char** argv){
    using namespace black;
    constexpr unsigned width=320,height=240;
    std::cout<<std::unitbuf;
    if(argc!=2&&argc!=3)return 2;
    const bool point=argc==3&&std::string_view(argv[2])=="point";
    const bool crowd=argc==3&&std::string_view(argv[2])=="crowd";
    if(argc==3&&!point&&!crowd)return 2;
    const auto mode=std::string_view(argv[1]);
    if(mode!="vulkan"&&mode!="d3d12")return 2;
    WNDCLASSW cls{};cls.hInstance=GetModuleHandleW(nullptr);cls.lpfnWndProc=DefWindowProcW;
    cls.lpszClassName=L"BlackEngineGpuSceneSkinTest";
    if(!RegisterClassW(&cls))return 1;
    RECT rect{0,0,width,height};AdjustWindowRect(&rect,WS_OVERLAPPEDWINDOW,FALSE);
    Window window{CreateWindowW(cls.lpszClassName,L"Native PBR skin qualification",WS_OVERLAPPEDWINDOW,
        0,0,rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,cls.hInstance,nullptr)};
    if(!window.h)return 1;
    Renderer renderer;renderer.SetVsync(false);
    RendererOptionsV1 config{};config.profile=RendererProfileV1::NativeHorizonV1;
    config.nativeDiffuseEnvironmentV1={.12f,.15f,.19f};
    if(point)config.nativePointShadowLightIndexV1=0;
    const auto fail=[&](const char* why){std::cerr<<why<<": "<<renderer.LastError()<<'\n';return 1;};
    if(!renderer.Initialize(window.h,width,height,mode=="vulkan"?rhi::Api::Vulkan:rhi::Api::Direct3D,config))
        return fail("PBR open");
    if(crowd)return CrowdProbe(renderer)?0:fail("Native dense crowd acceptance");
    renderer.SetView(math::LookAtRH({2.1f,2.1f,4.0f},{0,.6f,0},{0,1,0}));
    renderer.SetProjection(math::PerspectiveFovRH(.75f,float(width)/height,.1f,20.f));
    Scene scene;
    if(!scene.Add({Floor(),math::Identity()}))return 1;
    if(point){
        horizon::LocalLightV1 light;light.position={1.4f,1.8f,1.7f};
        light.intensityCandela=16.f;light.radius=6.f;
        const std::array<horizon::LocalLightV1,1> lights={light};
        if(!scene.SetLocalLightsV1(lights))return 1;
    }
    const auto actor=Actor();
    const auto owner=std::make_shared<const MeshData>(actor.bindMesh);
    const auto entity=scene.Add({owner,math::Identity()});
    if(!entity)return 1;
    std::array<std::vector<std::uint8_t>,2> cpu,gpu;
    std::array<float,2> times={0,.8f};
    std::string error;
    renderer.SetVerificationReadbackEnabled(true);
    for(unsigned i=0;i<times.size();++i){
        auto p=Palette(times[i]);std::array<float,1> w={times[i]*.5f};
        MeshData morphed,deformed;
        if(!MorphBindMeshV1(actor,w,morphed,error)||!DeformSkinMeshWorldV1(morphed,p,deformed,error)) {
            std::cerr<<error<<'\n';return 1;
        }
        if(!scene.Update(entity,{std::make_shared<const MeshData>(std::move(deformed)),math::Identity()})||!renderer.Render(scene))
            return fail("CPU PBR frame");
        const auto diag=renderer.Diagnostics();
        if(diag.blackHorizonLitDrawCalls<2||!diag.sunShadowDraws)return fail("CPU PBR lit and shadow counts");
        if(!renderer.LastVerificationFramePixels(cpu[i]))return fail("CPU PBR capture");
    }
    if(cpu[0]==cpu[1])return fail("CPU pose did not change image");
    if(!scene.Update(entity,{owner,math::Identity()}))return 1;
    const auto& t=actor.morphTargets[0];
    const std::array<SkinGpuMorphTargetViewV1,1> views={SkinGpuMorphTargetViewV1{t.position,t.normal,t.tangent}};
    if(renderer.BindGpuSkinMeshV1(scene,entity,7,views))return fail("Accepted out-of-palette second influence");
    if(!renderer.BindGpuSkinMeshV1(scene,entity,8,views))return fail("GPU PBR bind");
    const auto presentTangentBytes=renderer.GpuSkinResidentBytesV1();
    if(renderer.BindGpuSkinMeshV1(scene,entity,8,views))return fail("Accepted duplicate GPU binding");
    if(renderer.Render(scene))return fail("Ordinary render accepted active GPU animation");
    const auto revision=scene.MeshRevision();
    for(unsigned i=0;i<times.size();++i){
        auto p=Palette(times[i]);std::array<float,1> w={times[i]*.5f};
        const std::array<SceneGpuSkinPoseV1,1> poses={SceneGpuSkinPoseV1{entity,p,w}};
        if(i==0){
            auto bad=p;bad.resize(7);
            std::array<SceneGpuSkinPoseV1,1> invalid={SceneGpuSkinPoseV1{entity,bad,w}};
            if(renderer.RenderGpuSkinV1(scene,invalid,true))return fail("Accepted invalid GPU palette");
            auto transform=math::Identity();transform.at(3,0)=.1f;
            if(!scene.UpdateTransform(entity,transform)||renderer.RenderGpuSkinV1(scene,poses,true)||
               !scene.UpdateTransform(entity,math::Identity()))return fail("Accepted nonidentity Scene transform");
        }
        if(!renderer.RenderGpuSkinV1(scene,poses,true))return fail("GPU PBR frame");
        const auto diag=renderer.Diagnostics();
        if(diag.gpuSkinSceneMeshesV1!=1||diag.gpuSkinSceneVerticesV1!=4||
           diag.gpuSkinScenePaletteBytesV1!=(8u*12u+1u+6u)*4u||!diag.gpuSkinSceneStatusVerifiedV1||
           diag.blackHorizonLitDrawCalls<2||!diag.sunShadowDraws||
           scene.MeshRevision()!=revision||scene.GetMesh(entity)!=owner)return fail("GPU PBR geometry/lighting diagnostics");
        if(!renderer.LastVerificationFramePixels(gpu[i])||!Compare(cpu[i],gpu[i]))return fail("GPU/CPU PBR image mismatch");
        renderer.SetVerificationReadbackEnabled(false);
        for(unsigned frame=0;frame<3;++frame)
            if(!renderer.RenderGpuSkinV1(scene,poses,false)||renderer.Diagnostics().gpuSkinSceneStatusVerifiedV1)
                return fail("GPU PBR repeated non-readback frame");
        renderer.SetVerificationReadbackEnabled(true);
    }
    if(gpu[0]==gpu[1])return fail("GPU pose did not change image");
    renderer.ClearGpuSkinBindingsV1();
    if(renderer.GpuSkinBindingCountV1()!=0||renderer.GpuSkinResidentBytesV1()!=0||
       !renderer.Render(scene)||renderer.Diagnostics().gpuSkinSceneMeshesV1!=0)
        return fail("GPU binding retirement/static fallback");

    // A material without a normal map needs no tangent stream. Exercise the
    // real PBR binding, its memory accounting, and both animated image oracles.
    {
        auto noTangent=actor;
        noTangent.bindMesh.tangents.clear();
        noTangent.morphTargets[0].tangent.clear();
        auto mat=std::make_shared<horizon::MaterialAssetV1>(*noTangent.bindMesh.material);
        mat->normalMap={};noTangent.bindMesh.material=mat;
        const auto plainOwner=std::make_shared<const MeshData>(noTangent.bindMesh);
        const auto& target=noTangent.morphTargets[0];
        const std::array<SkinGpuMorphTargetViewV1,1> plainViews={SkinGpuMorphTargetViewV1{target.position,target.normal,target.tangent}};
        std::array<std::vector<std::uint8_t>,2> plainCpu,plainGpu;
        for(unsigned i=0;i<times.size();++i) {
            const auto p=Palette(times[i]);const std::array<float,1> w={times[i]*.5f};
            MeshData morphed,deformed;
            if(!MorphBindMeshV1(noTangent,w,morphed,error)||!DeformSkinMeshWorldV1(morphed,p,deformed,error)||
               !deformed.tangents.empty()||!scene.Update(entity,{std::make_shared<const MeshData>(std::move(deformed)),math::Identity()})||
               !renderer.Render(scene)||!renderer.LastVerificationFramePixels(plainCpu[i]))
                return fail("No-tangent CPU PBR reference");
        }
        if(!scene.Update(entity,{plainOwner,math::Identity()})||!renderer.BindGpuSkinMeshV1(scene,entity,8,plainViews))
            return fail("No-tangent PBR bind");
        const auto absentTangentBytes=renderer.GpuSkinResidentBytesV1();
        if(presentTangentBytes!=absentTangentBytes+3u*sizeof(MeshTangent))
            return fail("No-tangent PBR resident allocation");
        for(unsigned i=0;i<times.size();++i) {
            const auto p=Palette(times[i]);const std::array<float,1> w={times[i]*.5f};
            const std::array<SceneGpuSkinPoseV1,1> poses={SceneGpuSkinPoseV1{entity,p,w}};
            if(!renderer.RenderGpuSkinV1(scene,poses,true)||!renderer.Diagnostics().gpuSkinSceneStatusVerifiedV1||
               !renderer.LastVerificationFramePixels(plainGpu[i])||!Compare(plainCpu[i],plainGpu[i]))
                return fail("No-tangent PBR image parity");
        }
        if(plainCpu[0]==plainCpu[1]||plainGpu[0]==plainGpu[1])return fail("No-tangent animation unchanged");
        renderer.ClearGpuSkinBindingsV1();
        if(!scene.Update(entity,{owner,math::Identity()})||renderer.GpuSkinResidentBytesV1()!=0)
            return fail("No-tangent PBR retirement");
        if(!BoundFaultProbe(mode=="vulkan"?rhi::Api::Vulkan:rhi::Api::Direct3D,noTangent,plainOwner,plainViews))return fail("No-tangent GPU bound recovery");
        std::cout<<"Absent tangent PBR allocation: "<<presentTangentBytes<<" -> "<<absentTangentBytes<<" bytes; CPU images PASS\n";
    }

    // Explicit advanced-mode and material rejection occurs at bind time,
    // before allocating resources or mutating valid Scene state.
    if(!renderer.SetAtmosphericAerialTransportCacheV1(true)||
       renderer.BindGpuSkinMeshV1(scene,entity,8,views)||
       !renderer.SetAtmosphericAerialTransportCacheV1(false))
        return fail("Depth-history cache incompatibility");
    auto translucent=std::make_shared<MeshData>(actor.bindMesh);
    auto blendMaterial=std::make_shared<horizon::MaterialAssetV1>(*translucent->material);
    blendMaterial->alphaMode=horizon::AlphaModeV1::Blend;
    blendMaterial->baseColorFactor[3]=.5f;translucent->material=blendMaterial;
    const auto unsupported=scene.Add({translucent,math::Identity()});
    if(!unsupported||renderer.BindGpuSkinMeshV1(scene,unsupported,8,views)||
       !scene.Remove(unsupported)||renderer.GpuSkinBindingCountV1()!=0)
        return fail("Transparent GPU skin lane must fail closed");

    // Two instances share the exact same immutable MeshData owner and material
    // but independent GPU deformer outputs, not one shared animated buffer.
    const auto right=scene.Add({owner,math::Identity()});
    if(!right||scene.GetMesh(entity)!=scene.GetMesh(right))return fail("Shared owner setup");
    auto leftPalette=Palette(.3f),rightPalette=Palette(.7f);
    for(auto& joint:leftPalette)joint.at(3,0)-=1.0f;
    for(auto& joint:rightPalette)joint.at(3,0)+=.9f;
    std::array<float,1> leftWeights={-.25f},rightWeights={.45f};
    const auto cpuOwner=[&](const std::vector<math::Mat4>& p,const std::array<float,1>& w)
            ->std::shared_ptr<const MeshData>{
        MeshData morphed,deformed;
        if(!MorphBindMeshV1(actor,w,morphed,error)||!DeformSkinMeshWorldV1(morphed,p,deformed,error))
            return {};
        return std::make_shared<const MeshData>(std::move(deformed));
    };
    const auto cpuLeft=cpuOwner(leftPalette,leftWeights),cpuRight=cpuOwner(rightPalette,rightWeights);
    if(!cpuLeft||!cpuRight||!scene.Update(entity,{cpuLeft,math::Identity()})||
       !scene.Update(right,{cpuRight,math::Identity()})||!renderer.Render(scene))
        return fail("Two-instance CPU fallback reference");
    std::vector<std::uint8_t> sharedCpu,sharedGpu;
    if(!renderer.LastVerificationFramePixels(sharedCpu)||
       !scene.Update(entity,{owner,math::Identity()})||!scene.Update(right,{owner,math::Identity()}))
        return fail("Restore original shared owner");
    // Retire unsubmitted staging resources and recreate without drawing. This
    // exercises the native deferred-release path before the next submission.
    for(unsigned cycle=0;cycle<3;++cycle){
        if(!renderer.BindGpuSkinMeshV1(scene,entity,8,views)||
           renderer.GpuSkinBindingCountV1()!=1||renderer.GpuSkinResidentBytesV1()==0||
           !renderer.UnbindGpuSkinMeshV1(scene,entity)||
           renderer.GpuSkinBindingCountV1()!=0||renderer.GpuSkinResidentBytesV1()!=0)
            return fail("Unsubmitted bind/unbind cycle");
    }
    if(!renderer.BindGpuSkinMeshV1(scene,entity,8,views)||
       !renderer.BindGpuSkinMeshV1(scene,right,8,views))
        return fail("Bind independent outputs for shared owner");
    const auto bytesBeforeVerification=renderer.GpuSkinResidentBytesV1();
    const auto sharedRevision=scene.MeshRevision();
    std::array<SceneGpuSkinPoseV1,2> pair={
        SceneGpuSkinPoseV1{right,rightPalette,rightWeights},
        SceneGpuSkinPoseV1{entity,leftPalette,leftWeights}}; // deliberately reversed input order
    if(!renderer.RenderGpuSkinV1(scene,pair,true)||
       !renderer.LastVerificationFramePixels(sharedGpu)||!Compare(sharedCpu,sharedGpu))
        return fail("Independent shared-owner GPU/CPU parity");
    const auto sharedBytes=renderer.GpuSkinResidentBytesV1();
    auto sharedDiag=renderer.Diagnostics();
    if(renderer.GpuSkinBindingCountV1()!=2||sharedDiag.gpuSkinSceneMeshesV1!=2||
       sharedDiag.gpuSkinSceneVerticesV1!=8||!sharedDiag.gpuSkinSceneStatusVerifiedV1||
       sharedDiag.gpuSkinSceneStatusRejectedV1||
       sharedBytes!=bytesBeforeVerification+2*4u*sizeof(std::uint32_t)||
       sharedDiag.gpuSkinSceneResidentBytesV1!=sharedBytes||
       sharedDiag.gpuSkinScenePaletteBytesV1!=2*(8u*12u+1u+6u)*4u||
       sharedDiag.blackHorizonLitDrawCalls<3||!sharedDiag.sunShadowDraws||
       (point&&(!sharedDiag.localLightCount||!sharedDiag.localLightDraws))||
       scene.MeshRevision()!=sharedRevision||scene.GetMesh(entity)!=owner||scene.GetMesh(right)!=owner)
        return fail("Shared-owner resource and shadow diagnostics");

    // Pre-record rejects: duplicate pose handles, nonfinite weights and
    // conservative bounds outside native shadow range. No GPU frame advances.
    const auto beforeRejected=renderer.Diagnostics().frameSerial;
    auto duplicate=pair;duplicate[1]=duplicate[0];
    auto outsidePalette=leftPalette;for(auto& joint:outsidePalette)joint.at(3,0)=100001.f;
    auto outside=pair;outside[1].palette=outsidePalette;
    std::array<float,1> badWeight={std::numeric_limits<float>::quiet_NaN()};
    auto invalidWeight=pair;invalidWeight[1].morphWeights=badWeight;
    std::vector<std::uint8_t> afterRejected;
    if(renderer.RenderGpuSkinV1(scene,duplicate,true)||renderer.RenderGpuSkinV1(scene,outside,true)||
       renderer.RenderGpuSkinV1(scene,invalidWeight,true)||renderer.Diagnostics().frameSerial!=beforeRejected||
       !renderer.LastVerificationFramePixels(afterRejected)||afterRejected!=sharedGpu)
        return fail("Pre-record invalid pose capture transaction");

    // Shader-side singular blended transform is invalid. The submitted frame
    // must finish resource bookkeeping and present, but not publish capture.
    auto singular=leftPalette;for(auto& joint:singular)joint.at(0,0)=0;
    auto rejected=pair;rejected[1].palette=singular;
    if(renderer.RenderGpuSkinV1(scene,rejected,true)||
       !renderer.Diagnostics().gpuSkinSceneStatusRejectedV1||
       renderer.Diagnostics().gpuSkinSceneStatusVerifiedV1||
       !renderer.LastVerificationFramePixels(afterRejected)||afterRejected!=sharedGpu)
        return fail("GPU invalid pose must preserve last valid capture");
    if(!renderer.RenderGpuSkinV1(scene,pair,true)||
       !renderer.LastVerificationFramePixels(afterRejected)||!Compare(sharedGpu,afterRejected))
        return fail("Recovery after GPU-invalid submitted frame");

    // Stale immutable owner detection and partial unbind. Foreign Scene
    // identity is not authorization to unbind the live registration.
    auto replacement=std::make_shared<const MeshData>(actor.bindMesh);
    Scene foreign;
    if(!scene.Update(entity,{replacement,math::Identity()})||
       renderer.RenderGpuSkinV1(scene,pair,true)||
       renderer.UnbindGpuSkinMeshV1(foreign,entity)||
       !renderer.UnbindGpuSkinMeshV1(scene,entity)||
       renderer.GpuSkinBindingCountV1()!=1||renderer.GpuSkinResidentBytesV1()*2u!=sharedBytes)
        return fail("Stale owner and selective retirement");
    const std::array<SceneGpuSkinPoseV1,1> rightOnly={pair[0]};
    if(!renderer.RenderGpuSkinV1(scene,rightOnly,true)||renderer.Diagnostics().gpuSkinSceneMeshesV1!=1||
       !renderer.BindGpuSkinMeshV1(scene,entity,8,views)||!renderer.RenderGpuSkinV1(scene,pair,true))
        return fail("Remaining shared instance survives rebind");
    // Generational handle reuse cannot accidentally control the retired rig.
    if(!scene.Remove(entity))return 1;
    const auto reused=scene.Add({owner,math::Identity()});
    if(!reused||reused.index!=entity.index||reused.generation==entity.generation||
       renderer.BindGpuSkinMeshV1(scene,reused,8,views)||
       renderer.RenderGpuSkinV1(scene,pair,true)||
       renderer.UnbindGpuSkinMeshV1(scene,reused)||
       !renderer.UnbindGpuSkinMeshV1(scene,entity)||
       !renderer.BindGpuSkinMeshV1(scene,reused,8,views))
        return fail("Stale generation retirement and new slot binding");
    pair[1].entity=reused;
    if(!renderer.RenderGpuSkinV1(scene,pair,true))return fail("Generation-reused actor frame");

    // Exercise same-device held-resource resize with both registrations alive.
    constexpr unsigned resizedW=384,resizedH=256;
    RECT resizedRect{0,0,resizedW,resizedH};AdjustWindowRect(&resizedRect,WS_OVERLAPPEDWINDOW,FALSE);
    if(!SetWindowPos(window.h,nullptr,0,0,resizedRect.right-resizedRect.left,
                    resizedRect.bottom-resizedRect.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE)||
       !renderer.Resize(resizedW,resizedH))
        return fail("Resident PBR resize");
    renderer.SetProjection(math::PerspectiveFovRH(.75f,float(resizedW)/resizedH,.1f,20.f));
    std::vector<std::uint8_t> resizedGpu,resizedCpu;
    if(!renderer.RenderGpuSkinV1(scene,pair,true)||!renderer.LastVerificationFramePixels(resizedGpu)||
       resizedGpu.size()!=std::size_t(resizedW)*resizedH*4u||
       renderer.GpuSkinBindingCountV1()!=2||renderer.GpuSkinResidentBytesV1()!=sharedBytes||
       !renderer.Diagnostics().sunShadowDraws)return fail("Resized GPU shadow/frame");

    // Clear all once, repeat harmlessly, then exercise CPU skin fallback on
    // the same renderer, resized swapchain and authored materials.
    renderer.ClearGpuSkinBindingsV1();renderer.ClearGpuSkinBindingsV1();
    if(renderer.GpuSkinBindingCountV1()!=0||renderer.GpuSkinResidentBytesV1()!=0||
       !scene.Update(reused,{cpuLeft,math::Identity()})||!scene.Update(right,{cpuRight,math::Identity()})||
       !renderer.Render(scene)||!renderer.LastVerificationFramePixels(resizedCpu)||
       !Compare(resizedGpu,resizedCpu)||renderer.Diagnostics().gpuSkinSceneMeshesV1!=0)
        return fail("Resized CPU skin fallback parity after clear");
    if(!scene.Update(reused,{owner,math::Identity()})||!scene.Update(right,{owner,math::Identity()})||
       !renderer.BindGpuSkinMeshV1(scene,reused,8,views)||!renderer.BindGpuSkinMeshV1(scene,right,8,views)||
       !renderer.RenderGpuSkinV1(scene,pair,true)||renderer.GpuSkinResidentBytesV1()!=sharedBytes)
        return fail("Repeated full rebind after CPU fallback");
    renderer.ClearGpuSkinBindingsV1();
    if(renderer.GpuSkinBindingCountV1()!=0||renderer.GpuSkinResidentBytesV1()!=0)
        return fail("Final GPU binding retirement");
    if(!BoundFaultProbe(mode=="vulkan"?rhi::Api::Vulkan:rhi::Api::Direct3D,actor,owner,views))
        return fail("Deliberately corrupted GPU bound test");
    std::cout<<"NATIVE PBR SKIN PASS: real sun"<<(point?" + point":"")
             <<" shadows, normal-mapped 8 weights+morph, two independent shared-owner actors, GPU bounds/status recovery, resize, stale owner/generation and repeated clear/rebind CPU fallback\n";
    return 0;
}
