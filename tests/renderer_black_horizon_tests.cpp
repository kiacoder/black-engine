// BH-001D: production Renderer opt-in classic mesh smoke + pixel truth.
// Tests authored normals and graceful unlit fallback for meshes without normals.
#include "mesh.h"
#include "renderer.h"
#include "scene.h"
#include "rhi_test_common.h"
#include <windows.h>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <vector>
#include <string>

static std::shared_ptr<black::MeshData> MakeTriangle(int normalMode) {
    auto mesh = std::make_shared<black::MeshData>();
    mesh->vertices = {
        {{0.0f,0.6f,0.0f},{1.0f,0.2f,0.1f}},
        {{0.6f,-0.4f,0.0f},{0.1f,0.8f,0.3f}},
        {{-0.6f,-0.4f,0.0f},{0.2f,0.4f,1.0f}},
    };
    mesh->indices = {0,1,2};
    if(normalMode != 0) {
        for(auto& vertex:mesh->vertices) {
            vertex.color[0]=0.95f;
            vertex.color[1]=0.12f;
            vertex.color[2]=0.07f;
        }
    }
    if(normalMode != 0)
        mesh->normals.assign(3, {0.0f,0.0f,normalMode>0?1.0f:-1.0f});
    return mesh;
}

int main() {
    int failures=0;
    auto check=[&](bool yes,const char* label){
        if(!yes){std::cerr<<"FAIL: "<<label<<'\n';++failures;}
    };
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackHorizonRendererTest");
    if(!hwnd) return EXIT_FAILURE;
    RECT rect{};
    GetClientRect(hwnd,&rect);
    const auto width=static_cast<std::uint32_t>(rect.right);
    const auto height=static_cast<std::uint32_t>(rect.bottom);
    auto backend=[]{
        char* value=nullptr;
        std::size_t length=0;
        _dupenv_s(&value,&length,"BLACK_ENGINE_BACKEND");
        std::string result=value?value:"";
        std::free(value);
        return result;
    }();
    const auto api=backend=="vulkan"?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D;
    {
        black::Renderer renderer;
        renderer.SetVsync(false);
        renderer.SetVerificationReadbackEnabled(true);
        const bool initialized=renderer.Initialize(hwnd,width,height,api);
        check(initialized,"lit production renderer initializes");
        if(!initialized){
            std::cerr<<"init: "<<renderer.LastError()<<'\n';
            DestroyWindow(hwnd);
            return EXIT_FAILURE;
        }
        renderer.SetView(black::math::Identity());
        renderer.SetProjection(black::math::Identity());
        black::Scene frontScene;
        black::Scene backScene;
        black::Scene fallbackScene;
        check(static_cast<bool>(frontScene.Add({MakeTriangle(1)})), "front mesh accepted");
        check(static_cast<bool>(backScene.Add({MakeTriangle(-1)})), "back mesh accepted");
        check(static_cast<bool>(fallbackScene.Add({MakeTriangle(0)})), "fallback mesh accepted");
        auto draw=[&](int mode)->int {
            const black::Scene& scene = mode>0?frontScene:(mode<0?backScene:fallbackScene);
            if(!renderer.Render(scene)){
                std::cerr<<"render: "<<renderer.LastError()<<'\n';
                check(false,"lit production frame rendered");
                return -1;
            }
            auto diagnostics=renderer.Diagnostics();
            check(diagnostics.directDrawCalls==1,"classic direct draw used");
            check(diagnostics.blackHorizonClassicEnabled,"Black-Horizon preview enabled");
            std::cout << "mode=" << mode << " litDraws=" << diagnostics.blackHorizonLitDrawCalls << '\n';
            check(diagnostics.blackHorizonLitDrawCalls==(mode==0?0u:1u),
                  "lit pipeline selected only for authored normals");
            std::vector<std::uint8_t> pixels;
            if(!renderer.LastVerificationFramePixels(pixels) ||
               pixels.size()<static_cast<std::size_t>(width)*height*4){
                check(false,"readback available");
                return -1;
            }
            const auto offset=(static_cast<std::size_t>(height/2)*width+width/2)*4;
            if(mode==1)
                check(pixels[offset]>pixels[offset+1]+40 &&
                      pixels[offset]>pixels[offset+2]+40,
                      "lit renderer preserves authored red vertex color");
            return static_cast<int>(pixels[offset])+
                   static_cast<int>(pixels[offset+1])+
                   static_cast<int>(pixels[offset+2]);
        };
        const int bright=draw(1);
        const int dark=draw(-1);
        const int fallback=draw(0);
        std::cout<<"BH classic preview pixels: front="<<bright
                 <<" back="<<dark<<" unlit="<<fallback<<'\n';
        check(bright>180 && dark>30 && bright-dark>55,
              "authored normals produce visible directional contrast with ambient fill");
        check(fallback>180,"mesh missing normals uses unlit fallback");
        check(renderer.LastError().empty(),"renderer reports no errors");
    }
    DestroyWindow(hwnd);
    return failures?EXIT_FAILURE:EXIT_SUCCESS;
}
