#include "../apps/engine/black_horizon_showcase.h"
#include "renderer.h"
#include "rhi_test_common.h"
#include "black_math.h"
#include <windows.h>
#include <cstdlib>
#include <iostream>
#include <fstream>
#include <vector>
#include <string>

int main(){
    HWND window=rhi_test::CreateHiddenWindow(L"BlackHorizonShowcaseTest");
    if(!window) return EXIT_FAILURE;
    char* captureMode=nullptr;
    std::size_t captureModeLength=0;
    _dupenv_s(&captureMode,&captureModeLength,"BH_SHOWCASE_CAPTURE");
    const bool widescreenCapture=captureMode && captureMode[0]=='1';
    std::free(captureMode);
    if(widescreenCapture) SetWindowPos(window,nullptr,0,0,1280,720,
        SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
    RECT rect{};
    GetClientRect(window,&rect);
    const auto width=static_cast<std::uint32_t>(rect.right);
    const auto height=static_cast<std::uint32_t>(rect.bottom);
    int failures=0;
    auto check=[&](bool ok,const char* label){
        if(!ok){std::cerr<<"FAIL: "<<label<<'\n';++failures;}
    };
    black::Scene scene;
    black::EntityHandle primary{};
    check(black::showcase::Create(scene,primary),"showcase created");
    check(scene.Size()==14 && primary,"14 showcase objects and primary selection");
    std::size_t texturedMaterials=0;
    for(const auto& entity:scene.Enumerate()){
        check(entity.instance.mesh->normals.size()==entity.instance.mesh->vertices.size(),
              "all showcase objects have vertex normals");
        if(entity.instance.mesh->pbrMetallic>0.5f)++texturedMaterials;
        const auto& mesh=*entity.instance.mesh;
        for(std::size_t i=0;i+2<mesh.indices.size();i+=3) {
            const auto a=mesh.indices[i],b=mesh.indices[i+1],c=mesh.indices[i+2];
            const auto& pa=mesh.vertices[a].position;
            const auto& pb=mesh.vertices[b].position;
            const auto& pc=mesh.vertices[c].position;
            const float ux=pb[0]-pa[0],uy=pb[1]-pa[1],uz=pb[2]-pa[2];
            const float vx=pc[0]-pa[0],vy=pc[1]-pa[1],vz=pc[2]-pa[2];
            const float nx=uy*vz-uz*vy,ny=uz*vx-ux*vz,nz=ux*vy-uy*vx;
            const float len2=nx*nx+ny*ny+nz*nz;
            if(len2<1.0e-10f)continue; // UV-sphere pole degeneracy
            const auto& vn=mesh.normals[a];
            if(nx*vn[0]+ny*vn[1]+nz*vn[2]<-1.0e-5f){
                check(false,"showcase triangles wind outward");
                break;
            }
        }
    }
    check(texturedMaterials>=2,"different metallic materials");
    {
        black::Renderer renderer;
        renderer.SetVsync(false);
        renderer.SetVerificationReadbackEnabled(true);
        char* raw=nullptr;
        std::size_t length=0;
        _dupenv_s(&raw,&length,"BLACK_ENGINE_BACKEND");
        const std::string backend=raw?raw:"";
        std::free(raw);
        const auto api=backend=="vulkan"?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D;
        const bool initialized=renderer.Initialize(window,width,height,api);
        check(initialized,"showcase renderer initialized");
        if(initialized){
            renderer.SetView(black::math::LookAtRH(
                {0.0f,1.36f,7.75f},{0.0f,0.03f,0.0f},{0.0f,1.0f,0.0f}));
            renderer.SetProjection(black::math::PerspectiveFovRH(
                0.872664626f,static_cast<float>(width)/height,.1f,100.0f));
            const bool rendered=renderer.Render(scene);
            if(!rendered)std::cerr<<"Renderer error: "<<renderer.LastError()<<'\n';
            check(rendered,"showcase renderer produced a frame");
            if(rendered){
                auto d=renderer.Diagnostics();
                check(d.blackHorizonClassicEnabled && d.blackHorizonLitDrawCalls==14,
                      "every showcase entity submitted via opt-in GGX lighting");
                check(d.directDrawCalls==14,"showcase uses 14 classic draws");
                std::vector<std::uint8_t> pixels;
                check(renderer.LastVerificationFramePixels(pixels) && pixels.size()>=width*height*4,
                      "showcase swapchain readback");
                if(pixels.size()>=width*height*4){
                    int colored=0;
                    int nonblack=0;
                    for(std::size_t i=0;i+3<pixels.size();i+=4){
                        const int r=pixels[i],g=pixels[i+1],b=pixels[i+2];
                        if(r+g+b>75)++nonblack;
                        if(r+g+b>115 && (std::abs(r-g)>25 || std::abs(g-b)>25))++colored;
                    }
                    std::cout<<"Showcase pixels: nonblack="<<nonblack
                             <<" colored="<<colored<<" total="<<width*height<<'\n';
                    check(nonblack>20 && colored>8,"showcase has visible colorful lighting");
                    // Optional developer review capture. Not enabled by CTest.
                    char* capture=nullptr;
                    std::size_t captureLength=0;
                    _dupenv_s(&capture,&captureLength,"BH_SHOWCASE_CAPTURE");
                    const bool saveImage=capture && capture[0]=='1';
                    std::free(capture);
                    if(saveImage){
                        std::ofstream file("bh-showcase-capture.bmp",std::ios::binary);
                        const std::uint32_t stride=(width*3+3)&~3u;
                        auto put16=[&](std::uint16_t v){file.put(static_cast<char>(v&255));
                            file.put(static_cast<char>((v>>8)&255));};
                        auto put32=[&](std::uint32_t v){for(int n=0;n<4;++n)
                            file.put(static_cast<char>((v>>(8*n))&255));};
                        file.put('B');file.put('M');
                        put32(54+stride*height);put16(0);put16(0);put32(54);
                        put32(40);put32(width);put32(height);put16(1);put16(24);
                        put32(0);put32(stride*height);put32(2835);put32(2835);
                        put32(0);put32(0);
                        for(std::uint32_t y=height;y>0;--y){
                            for(std::uint32_t x=0;x<width;++x){
                                const auto offset=(static_cast<std::size_t>(y-1)*width+x)*4;
                                file.put(static_cast<char>(pixels[offset+2]));
                                file.put(static_cast<char>(pixels[offset+1]));
                                file.put(static_cast<char>(pixels[offset]));
                            }
                            for(std::uint32_t pad=width*3;pad<stride;++pad)file.put(0);
                        }
                        check(file.good(),"optional BMP capture saved");
                    }
                }
            }
        }
    }
    DestroyWindow(window);
    return failures?EXIT_FAILURE:EXIT_SUCCESS;
}
