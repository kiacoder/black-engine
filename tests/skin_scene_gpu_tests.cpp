#include "renderer.h"
#include "gltf_skin_import.h"
#include <windows.h>
#include <algorithm>
#include <array>
#include <cmath>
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
}
int main(int argc,char** argv){
    using namespace black;
    constexpr unsigned width=320,height=240;
    std::cout<<std::unitbuf;
    if(argc!=2)return 2;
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
    const auto fail=[&](const char* why){std::cerr<<why<<": "<<renderer.LastError()<<'\n';return 1;};
    if(!renderer.Initialize(window.h,width,height,mode=="vulkan"?rhi::Api::Vulkan:rhi::Api::Direct3D,config))
        return fail("PBR open");
    renderer.SetView(math::LookAtRH({2.1f,2.1f,4.0f},{0,.6f,0},{0,1,0}));
    renderer.SetProjection(math::PerspectiveFovRH(.75f,float(width)/height,.1f,20.f));
    Scene scene;
    if(!scene.Add({Floor(),math::Identity()}))return 1;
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
           diag.gpuSkinScenePaletteBytesV1!=(8u*12u+1u)*4u||!diag.gpuSkinSceneStatusVerifiedV1||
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
    if(!renderer.Render(scene)||renderer.Diagnostics().gpuSkinSceneMeshesV1!=0)
        return fail("GPU binding retirement/static fallback");
    if(!renderer.BindGpuSkinMeshV1(scene,entity,8,views))return fail("GPU binding recreation");
    auto p=Palette(0);std::array<float,1> w={0};
    const std::array<SceneGpuSkinPoseV1,1> poses={SceneGpuSkinPoseV1{entity,p,w}};
    if(!renderer.RenderGpuSkinV1(scene,poses,true))return fail("Recreated GPU binding");
    std::cout<<"NATIVE PBR SKIN PASS: real shadow and normal-mapped draws, 8 weights+morph, immutable Scene revision, six no-readback frames, invalid input and clear/rebind\n";
    return 0;
}
