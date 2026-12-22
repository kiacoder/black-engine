#include "gltf_skin_import.h"
#include "fbx_skin_import.h"
#include <variant>
#include "skin_playback.h"
#include "skin_gpu.h"
#include "rhi/rhi_device.h"
#include "renderer.h"
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <memory>
#include <string_view>

namespace {
struct State {
    bool quit=false,minimized=false,resized=false,paused=false,loop=true;
    bool toggle=false,restart=false;
    int seek=0,rate=0,clip=0;
};
LRESULT CALLBACK WindowProc(HWND hwnd,UINT message,WPARAM wp,LPARAM lp) {
    auto* state=reinterpret_cast<State*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if(message==WM_NCCREATE) {
        const auto* cs=reinterpret_cast<const CREATESTRUCTW*>(lp);
        state=static_cast<State*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(state));
    }
    if(!state) return DefWindowProcW(hwnd,message,wp,lp);
    switch(message) {
    case WM_CLOSE: state->quit=true;return 0;
    case WM_DESTROY: PostQuitMessage(0);return 0;
    case WM_SIZE:state->minimized=wp==SIZE_MINIMIZED;state->resized=true;return 0;
    case WM_KEYDOWN:
        if(lp&(1ll<<30))return 0;
        if(wp==VK_ESCAPE)state->quit=true;
        else if(wp==VK_SPACE)state->toggle=true;
        else if(wp=='R')state->restart=true;
        else if(wp=='L')state->loop=!state->loop;
        else if(wp=='N')++state->clip;
        else if(wp==VK_RIGHT)++state->seek;
        else if(wp==VK_LEFT)--state->seek;
        else if(wp==VK_UP)++state->rate;
        else if(wp==VK_DOWN)--state->rate;
        return 0;
    default:return DefWindowProcW(hwnd,message,wp,lp);
    }
}
struct Rig {
    std::variant<black::GltfSkinSourceV1,black::FbxSkinSourceV1> value;
    bool Load(const std::wstring& path,std::string& error) {
        auto ext=std::filesystem::path(path).extension().wstring();
        for(auto& c:ext) if(c>=L'A'&&c<=L'Z') c=static_cast<wchar_t>(c-L'A'+L'a');
        if(ext==L".fbx") value.emplace<black::FbxSkinSourceV1>();
        else value.emplace<black::GltfSkinSourceV1>();
        return std::visit([&](auto& source){return source.Load(path,error);},value);
    }
    const std::vector<black::ImportedMotionClipV1>& Clips() const {
        return std::visit([](const auto& source)->const std::vector<black::ImportedMotionClipV1>& {return source.Clips();},value);
    }
    bool SampleDeformed(std::size_t clip,double seconds,std::vector<black::DeformedSkinPartV1>& out,std::string& error,
                        black::SkinGpuDeformerV1* gpu=nullptr) const {
        return std::visit([&](const auto& source) {
            if(!gpu)return source.SampleDeformed(clip,seconds,out,error);
            std::vector<black::ImportedMotionNodeV1> pose;
            if(!source.SamplePose(clip,seconds,pose,error))return false;
            std::vector<std::vector<black::math::Mat4>> palettes(source.Skins().size());
            for(std::size_t i=0;i<source.Skins().size();++i) {
                const auto& skin=source.Skins()[i];
                if(!black::BuildSkinPaletteWorldV1(pose,skin.joints,skin.inverseBind,palettes[i],error))return false;
            }
            std::vector<black::DeformedSkinPartV1> frame;
            frame.reserve(source.Parts().size());
            for(const auto& part:source.Parts()) {
                black::DeformedSkinPartV1 dst;
                dst.nodeIndex=part.nodeIndex;dst.meshIndex=part.meshIndex;
                dst.primitiveIndex=part.primitiveIndex;dst.skinIndex=part.skinIndex;
                if(part.skinIndex>=palettes.size()||
                   !gpu->Deform(part.bindMesh,palettes[part.skinIndex],dst.worldMesh,error))return false;
                frame.push_back(std::move(dst));
            }
            out=std::move(frame);error.clear();return true;
        },value);
    }
};
struct ComputeDevice {
    HWND window{};
    std::unique_ptr<black::rhi::IDevice> device;
    std::unique_ptr<black::SkinGpuDeformerV1> deformer;
    ~ComputeDevice(){deformer.reset();device.reset();if(window)DestroyWindow(window);}
    bool Open(black::rhi::Api backend,std::string& error) {
        window=CreateWindowExW(0,L"STATIC",L"Black skin compute",WS_POPUP,0,0,64,64,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        if(!window){error="Cannot create hidden compute window";return false;}
        black::rhi::DeviceDesc desc{};
        desc.nativeWindow=window;desc.surfaceWidth=64;desc.surfaceHeight=64;desc.vsync=false;
        device=black::rhi::CreateDevice(backend,desc,error);
        if(!device||!device->SupportsCompute())return false;
        deformer=std::make_unique<black::SkinGpuDeformerV1>(*device);return true;
    }
};
// Compare actual imported-rig GPU frames, not only synthetic compute tests.
bool ComparePose(const std::vector<black::DeformedSkinPartV1>& a,const std::vector<black::DeformedSkinPartV1>& b,double& worst) {
    if(a.size()!=b.size())return false;
    for(std::size_t i=0;i<a.size();++i) {
        const auto& x=a[i].worldMesh;const auto& y=b[i].worldMesh;
        if(a[i].nodeIndex!=b[i].nodeIndex||a[i].primitiveIndex!=b[i].primitiveIndex||
           x.vertices.size()!=y.vertices.size()||x.normals.size()!=y.normals.size()||
           x.tangents.size()!=y.tangents.size()||x.indices!=y.indices)return false;
        for(std::size_t j=0;j<x.vertices.size();++j)
            for(int k=0;k<3;++k)worst=(std::max)(worst,std::abs(double(x.vertices[j].position[k])-y.vertices[j].position[k]));
        for(std::size_t j=0;j<x.normals.size();++j)
            for(int k=0;k<3;++k)worst=(std::max)(worst,std::abs(double(x.normals[j][k])-y.normals[j][k]));
        for(std::size_t j=0;j<x.tangents.size();++j)
            for(int k=0;k<4;++k)worst=(std::max)(worst,std::abs(double(x.tangents[j][k])-y.tangents[j][k]));
    }
    return worst<=5e-5;
}
struct MeshBinding {
    std::vector<black::EntityHandle> handles;
    std::vector<std::array<std::uint32_t,4>> ids;
    bool Apply(black::Scene& scene,std::vector<black::DeformedSkinPartV1>& frame,std::string& error) {
        std::vector<std::shared_ptr<const black::MeshData>> staged;
        staged.reserve(frame.size());
        for(std::size_t i=0;i<frame.size();++i) {
            auto& part=frame[i];
            const std::array<std::uint32_t,4> id{part.nodeIndex,part.meshIndex,part.primitiveIndex,part.skinIndex};
            if(!black::Scene::ValidateMeshData(part.worldMesh)||
               (!handles.empty()&&(i>=ids.size()||ids[i]!=id||!scene.IsAlive(handles[i])))) {
                error="Skin snapshot failed scene validation or binding";return false;
            }
            // Geometry-focused flat raster diagnostic. Retain the imported
            // material in source/CPU-GPU comparison, not in this preview
            // snapshot: PBR/GI animation equivalence is a separate gate.
            auto& mesh=part.worldMesh;
            for(std::size_t v=0;v<mesh.vertices.size();++v) {
                float shade=.82f;
                if(!mesh.normals.empty()) {
                    const auto& n=mesh.normals[v];
                    shade=.45f+.55f*std::abs(.3f*n[0]+.85f*n[1]+.43f*n[2]);
                }
                mesh.vertices[v].color[0]=.48f*shade;
                mesh.vertices[v].color[1]=.78f*shade;
                mesh.vertices[v].color[2]=.91f*shade;
            }
            mesh.material.reset();
            staged.push_back(std::make_shared<const black::MeshData>(std::move(mesh)));
        }
        if(handles.empty()) {
            for(std::size_t i=0;i<frame.size();++i) {
                const auto& part=frame[i];
                auto handle=scene.Add({staged[i],black::math::Identity()});
                if(!handle){error="Scene skin Add failed";return false;}
                handles.push_back(handle);ids.push_back({part.nodeIndex,part.meshIndex,part.primitiveIndex,part.skinIndex});
            }
        } else {
            if(handles.size()!=staged.size()){error="Skin part count changed";return false;}
            for(std::size_t i=0;i<handles.size();++i)
                if(!scene.Update(handles[i],{staged[i],black::math::Identity()})) {
                    error="Scene skin Update failed";return false;
                }
        }
        return true;
    }
};
bool WritePpm(const std::filesystem::path& path,unsigned width,unsigned height,
    const std::vector<std::uint8_t>& pixels) {
    if(pixels.size()!=std::size_t(width)*height*4) return false;
    std::ofstream out(path,std::ios::binary);
    out<<"P6\n"<<width<<" "<<height<<"\n255\n";
    for(std::size_t i=0;i<pixels.size();i+=4)
        out.write(reinterpret_cast<const char*>(pixels.data()+i),3);
    return bool(out);
}
std::uint64_t HashPixels(const std::vector<std::uint8_t>& pixels) {
    std::uint64_t hash=14695981039346656037ull;
    for(auto byte:pixels){hash^=byte;hash*=1099511628211ull;}
    return hash;
}
}
int wmain(int argc,wchar_t** argv) {
    try {
        namespace fs=std::filesystem;
        fs::path file=fs::path(BLACK_ENGINE_SOURCE_DIR)/"tests/assets/interchange_skin/blender_walker.glb";
        fs::path capture;
        auto backend=black::rhi::Api::Vulkan;
        bool gpuSkin=false;
        for(int i=1;i<argc;++i) {
            const std::wstring_view arg=argv[i];
            if(arg==L"--asset"&&i+1<argc) file=argv[++i];
            else if(arg==L"--verify"&&i+1<argc) capture=argv[++i];
            else if(arg==L"--d3d12")backend=black::rhi::Api::Direct3D;
            else if(arg==L"--vulkan")backend=black::rhi::Api::Vulkan;
            else if(arg==L"--gpu-skin")gpuSkin=true;
            else if(arg==L"--cpu-skin")gpuSkin=false;
            else {std::cerr<<"Usage: black_skin_preview [--asset <gltf/glb/fbx>] [--vulkan|--d3d12] [--gpu-skin|--cpu-skin] [--verify <folder>]\n";return 2;}
        }
        Rig source;
        std::string error;
        if(!source.Load(file.wstring(),error)||source.Clips().empty()) {std::cerr<<error<<"\n";return 1;}
        black::SkinPlaybackClockV1 clock;
        if(!clock.Select(source.Clips(),0))return 1;
        clock.SetPlaying(true);
        black::Scene scene;MeshBinding binding;
        std::vector<black::DeformedSkinPartV1> frame;
        if(!source.SampleDeformed(0,0,frame,error)) {std::cerr<<error<<'\n';return 1;}
        // Fixed camera from union of clip start/mid/end so the limb remains
        // inside the viewport through the pose sequence.
        std::array<float,3> low{},high{};
        low.fill(std::numeric_limits<float>::max());
        high.fill(-std::numeric_limits<float>::max());
        auto expand=[&](const auto& parts) {
            for(const auto& part:parts)for(const auto& v:part.worldMesh.vertices)
                for(std::size_t i=0;i<3;++i) {
                    low[i]=(std::min)(low[i],v.position[i]);
                    high[i]=(std::max)(high[i],v.position[i]);
                }
        };
        expand(frame);
        for(double seconds:{clock.Duration()*.5,clock.Duration()}) {
            if(!source.SampleDeformed(0,seconds,frame,error)){std::cerr<<error<<'\n';return 1;}
            expand(frame);
        }
        const black::math::Vec3 center{(low[0]+high[0])*.5f,(low[1]+high[1])*.5f,(low[2]+high[2])*.5f};
        const auto extent=(std::max)({high[0]-low[0],high[1]-low[1],high[2]-low[2],.01f});
        const bool horizontal=(high[2]-low[2])>2*(high[1]-low[1]);
        const black::math::Vec3 eye=horizontal?black::math::Vec3{center.x+.12f*extent,center.y+2.4f*extent,center.z+.18f*extent}:
            black::math::Vec3{center.x+1.4f*extent,center.y+.55f*extent,center.z+2.3f*extent};
        const black::math::Vec3 up=horizontal?black::math::Vec3{0,0,-1}:black::math::Vec3{0,1,0};
        if(!source.SampleDeformed(0,0,frame,error)||!binding.Apply(scene,frame,error)){std::cerr<<error<<'\n';return 1;}
        State state;
        const wchar_t* name=L"BlackEngineSkinPreview";
        WNDCLASSW wc{};
        wc.lpfnWndProc=WindowProc;wc.hInstance=GetModuleHandleW(nullptr);wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.lpszClassName=name;
        if(!RegisterClassW(&wc)) return 1;
        RECT rect{0,0,960,640};AdjustWindowRect(&rect,WS_OVERLAPPEDWINDOW,FALSE);
        HWND hwnd=CreateWindowExW(0,name,L"Black Engine | Skeletal preview",WS_OVERLAPPEDWINDOW,
            CW_USEDEFAULT,CW_USEDEFAULT,rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,wc.hInstance,&state);
        if(!hwnd)return 1;
        if(capture.empty()){ShowWindow(hwnd,SW_SHOW);UpdateWindow(hwnd);}
        int status=0;
        {
            black::Renderer renderer;
            renderer.SetDirect3DGeneration({12,0});
            renderer.SetVsync(capture.empty());
            RECT client{};GetClientRect(hwnd,&client);
            unsigned width=static_cast<unsigned>(client.right),height=static_cast<unsigned>(client.bottom);
            if(!renderer.Initialize(hwnd,width,height,backend)) {
                std::cerr<<renderer.LastError()<<'\n';return 3;
            }
            auto view=[&](){renderer.SetView(black::math::LookAtRH(eye,center,up));
                renderer.SetProjection(black::math::PerspectiveFovRH(.75f,float(width)/float(height),extent*.01f,extent*20.f));};
            view();
            state.resized=false;
            ComputeDevice compute;
            if(gpuSkin&&!compute.Open(backend,error)) {std::cerr<<"GPU skin device failed: "<<error<<'\n';return 11;}
            auto* gpu=compute.deformer.get();
            if(gpu)std::cout<<"Explicit GPU compute skin mode, readback/reupload: "<<compute.device->AdapterName()<<'\n';
            else std::cout<<"CPU skin mode\n";
            if(!capture.empty()) {
                fs::create_directories(capture);
                renderer.SetVerificationReadbackEnabled(true);
                std::vector<std::uint8_t> pixels;
                std::array<std::uint64_t,3> hashes{};
                // Bounded continuous pose playback, with three readback
                // checkpoints. GPU mode independently compares each checkpoint
                // against the same CPU source pose before rendering.
                constexpr unsigned ticks=30;
                double maxError=0;
                const auto begin=std::chrono::steady_clock::now();
                for(unsigned i=0;i<=ticks;++i) {
                    const double time=clock.Duration()*double(i)/ticks;
                    if(!source.SampleDeformed(0,time,frame,error,gpu)) {std::cerr<<error<<'\n';return 4;}
                    const bool snapshot=(i==0||i==ticks/2||i==ticks);
                    if(gpu&&snapshot) {
                        std::vector<black::DeformedSkinPartV1> cpu;
                        if(!source.SampleDeformed(0,time,cpu,error)||!ComparePose(cpu,frame,maxError)) {
                            std::cerr<<"Imported rig GPU parity failed: "<<maxError<<'\n';return 12;
                        }
                    }
                    if(!binding.Apply(scene,frame,error))return 4;
                    renderer.SetVerificationReadbackEnabled(snapshot);
                    if(!renderer.Render(scene)){std::cerr<<renderer.LastError()<<'\n';return 5;}
                    if(snapshot) {
                        const unsigned index=i/(ticks/2);
                        if(!renderer.Render(scene)||!renderer.LastVerificationFramePixels(pixels)||
                           !WritePpm(capture/(L"pose-"+std::to_wstring(index)+L".ppm"),width,height,pixels)) {
                            std::cerr<<renderer.LastError()<<'\n';return 5;
                        }
                        hashes[index]=HashPixels(pixels);
                        std::cout<<"t="<<time<<" frame_hash="<<hashes[index]<<" scene_revision="<<scene.MeshRevision()<<'\n';
                    }
                }
                std::cout<<"31 sampled poses rendered in "<<std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count()
                         <<" seconds (includes capture overhead)\n";
                if(gpu)std::cout<<"Imported CPU/GPU max_abs="<<maxError<<'\n';
                if(hashes[0]==hashes[1]&&hashes[1]==hashes[2]) return 6; // loop endpoints may match
                std::cout<<"Native pose render readbacks demonstrate changing geometry\n";
            } else {
                using Timer=std::chrono::steady_clock;
                auto previous=Timer::now();
                while(!state.quit) {
                    MSG msg{};
                    while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
                        if(msg.message==WM_QUIT){state.quit=true;break;}
                        TranslateMessage(&msg);DispatchMessageW(&msg);
                    }
                    if(state.quit)break;
                    const auto now=Timer::now();
                    const double elapsed=(std::min)(.25,std::chrono::duration<double>(now-previous).count());
                    previous=now;
                    if(state.minimized){Sleep(40);continue;}
                    if(state.resized) {
                        GetClientRect(hwnd,&client);state.resized=false;
                        if(client.right<=0||client.bottom<=0)continue;
                        width=static_cast<unsigned>(client.right);height=static_cast<unsigned>(client.bottom);
                        if(!renderer.Resize(width,height)){status=7;break;}view();
                    }
                    auto proposed=clock;
                    proposed.SetLoop(state.loop);
                    if(state.toggle){proposed.SetPlaying(!clock.Playing());state.toggle=false;}
                    if(state.restart){proposed.Seek(0);state.restart=false;}
                    if(state.seek){proposed.Seek(std::clamp(clock.Seconds()+double(state.seek)*.1,0.,clock.Duration()));state.seek=0;}
                    if(state.clip){proposed.Select(source.Clips(),(clock.Clip()+static_cast<std::size_t>(state.clip))%source.Clips().size());state.clip=0;}
                    if(state.rate){proposed.SetRate(std::clamp(clock.Rate()*std::pow(2.,double(state.rate)),.125,8.));state.rate=0;}
                    if(!proposed.Advance(elapsed)){status=8;break;}
                    if(proposed.Seconds()!=clock.Seconds()||proposed.Clip()!=clock.Clip()) {
                        if(!source.SampleDeformed(proposed.Clip(),proposed.Seconds(),frame,error,gpu)||!binding.Apply(scene,frame,error)) {
                            std::cerr<<error<<'\n';status=9;break;
                        }
                    }
                    clock=proposed;
                    if(!renderer.Render(scene)){std::cerr<<renderer.LastError()<<'\n';status=10;break;}
                    const auto title=(gpuSkin?L"Black Engine | GPU skin readback | ":L"Black Engine | CPU skin | ")+std::to_wstring(clock.Seconds())+L" s | "+
                        (clock.Playing()?L"Playing":L"Paused")+L" | Space pause, R restart, N clip, arrows seek/rate, L loop";
                    SetWindowTextW(hwnd,title.c_str());
                    Sleep(1);
                }
            }
        }
        DestroyWindow(hwnd);
        return status;
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
