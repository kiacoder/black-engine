#include "asset_import.h"
#include "renderer.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string_view>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace {
bool writePpm(const std::filesystem::path& path,unsigned w,unsigned h,const std::vector<std::uint8_t>& pixels) {
    if(pixels.size()!=std::size_t(w)*h*4u)return false;
    std::ofstream out(path,std::ios::binary);
    out<<"P6\n"<<w<<" "<<h<<"\n255\n";
    for(std::size_t i=0;i<pixels.size();i+=4)out.write(reinterpret_cast<const char*>(pixels.data()+i),3);
    return bool(out);
}
std::size_t changed(const std::vector<std::uint8_t>& a,const std::vector<std::uint8_t>& b) {
    if(a.size()!=b.size()||a.size()%4)return 0;
    std::size_t result=0;
    for(std::size_t i=0;i<a.size();i+=4)
        if(std::abs(int(a[i])-b[i])>3||std::abs(int(a[i+1])-b[i+1])>3||std::abs(int(a[i+2])-b[i+2])>3)++result;
    return result;
}
}

int main(int argc,char** argv){
    using namespace black;
    constexpr unsigned width=480,height=360;
    if(argc<2||argc>3)return 2;
    const std::string_view mode=argv[1];
    if(mode!="vulkan"&&mode!="d3d12")return 2;
    const auto backend=mode=="vulkan"?rhi::Api::Vulkan:rhi::Api::Direct3D;
    const auto directory=std::filesystem::path(BLACK_ENGINE_SOURCE_DIR)/"tests/assets/interchange_obj_mtl";
    // The alpha fixture is still preserved by import; the renderer proof uses
    // the authored opaque variant because this shadow lane excludes Blend.
    const auto path=directory/"mirrored_opaque.obj";
    std::vector<ImportedStaticPart> parts;std::string error;
    if(!ImportStaticAssetParts(path.wstring(),parts,error)||parts.size()!=1u){
        std::cerr<<"OBJ part import: "<<error<<'\n';return 1;
    }
    const auto& original=parts.front().mesh;
    auto mesh=std::make_shared<const MeshData>(original);
    if(!mesh->material||!mesh->material->normalMap.width||mesh->normals.size()!=mesh->vertices.size()||
       mesh->tangents.size()!=mesh->vertices.size())return 1;
    auto disabled=std::make_shared<MeshData>(original);
    auto disabledMaterial=std::make_shared<horizon::MaterialAssetV1>(*mesh->material);
    disabledMaterial->normalMap={0,0,horizon::ColorEncodingV1::Linear,{}};
    disabled->material=std::move(disabledMaterial);
    Scene scene;
    const auto handle=scene.Add({mesh,math::Identity()});
    if(!handle)return 1;
    WNDCLASSW cls{};cls.hInstance=GetModuleHandleW(nullptr);cls.lpfnWndProc=DefWindowProcW;
    cls.lpszClassName=L"BlackObjPBRFixture";
    if(!RegisterClassW(&cls))return 1;
    HWND hwnd=CreateWindowW(cls.lpszClassName,L"Black OBJ PBR qualification",WS_POPUP,0,0,width,height,
        nullptr,nullptr,cls.hInstance,nullptr);
    if(!hwnd)return 1;
    struct Window{HWND h;~Window(){DestroyWindow(h);}} guard{hwnd};
    Renderer renderer;renderer.SetVsync(false);renderer.SetDirect3DGeneration({12,0});
    RendererOptionsV1 config{};config.profile=RendererProfileV1::NativeHorizonV1;config.nativeDiffuseEnvironmentV1={.12f,.15f,.19f};
    if(!renderer.Initialize(hwnd,width,height,backend,config)){std::cerr<<renderer.LastError()<<'\n';return 1;}
    renderer.SetView(math::LookAtRH({.15f,.9f,3.0f},{0,.5f,0},{0,1,0}));
    renderer.SetProjection(math::PerspectiveFovRH(.75f,float(width)/float(height),.02f,25.f));
    renderer.SetVerificationReadbackEnabled(true);
    auto capture=[&](std::vector<std::uint8_t>& pixels){
        if(!renderer.Render(scene)){std::cerr<<renderer.LastError()<<'\n';return false;}
        const auto first=renderer.Diagnostics();
        if(!renderer.Render(scene)||!renderer.LastVerificationFramePixels(pixels)){
            std::cerr<<renderer.LastError()<<'\n';return false;
        }
        const auto diag=renderer.Diagnostics();
        return diag.blackHorizonLitDrawCalls>0&&(first.sunShadowDraws>0||diag.sunShadowDraws>0||
            diag.sunClipmapPagesReused>0||diag.sunClipmapPlanHit);
    };
    std::vector<std::uint8_t> on,off,restored;
    if(!capture(on)||!scene.Update(handle,{disabled,math::Identity()})||!capture(off)||
       !scene.Update(handle,{mesh,math::Identity()})||!capture(restored))return 1;
    const auto delta=changed(on,off),restoreDelta=changed(on,restored);
    if(delta<32||restoreDelta>delta/20u){
        std::cerr<<"OBJ normal mapping proof mismatch: changed="<<delta<<" restored="<<restoreDelta<<'\n';return 1;
    }
    if(argc==3){
        const std::filesystem::path output=argv[2];
        if(!std::filesystem::create_directories(output)||
           !writePpm(output/"normal-on.ppm",width,height,on)||!writePpm(output/"normal-off.ppm",width,height,off))return 1;
    }
    std::cout<<"OBJ mirrored normal map PBR PASS: "<<delta<<" pixels changed, restored mismatch "<<restoreDelta<<'\n';return 0;
}
