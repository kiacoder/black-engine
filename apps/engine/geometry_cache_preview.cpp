#include "geometry_cache.h"
#include "frame_benchmark.h"
#include "app_runtime_policy.h"
#include "renderer.h"
#include "scene.h"
#include <windows.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <limits>
#include <memory>
#include <numeric>
#include <iomanip>
#include <set>
#include <string_view>
namespace {
using namespace black;
namespace fs=std::filesystem;
struct WindowState {bool quit=false,paused=false,resized=false,minimized=false;};
LRESULT CALLBACK Wnd(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
    auto* s=reinterpret_cast<WindowState*>(GetWindowLongPtrW(w,GWLP_USERDATA));
    if(msg==WM_NCCREATE){s=static_cast<WindowState*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(s));}
    if(s){
        if(msg==WM_CLOSE||msg==WM_DESTROY||(msg==WM_KEYDOWN&&wp==VK_ESCAPE)){s->quit=true;return 0;}
        if(msg==WM_KEYDOWN&&wp==VK_SPACE){s->paused=!s->paused;return 0;}
        if(msg==WM_SIZE){s->minimized=wp==SIZE_MINIMIZED;s->resized=true;return 0;}
    }
    return DefWindowProcW(w,msg,wp,lp);
}
bool PrepareMesh(MeshData& mesh,std::string& err){
    if(mesh.normals.empty()){
        if(!mesh.tangents.empty()||mesh.indices.size()>2'000'000){err="Missing normal stream outside preview generation profile";return false;}
        MeshData m=mesh;m.vertices.clear();m.indices.clear();m.normals.clear();m.texcoords0.clear();
        for(std::size_t k=0;k<mesh.indices.size();k+=3){
            const auto ia=mesh.indices[k],ib=mesh.indices[k+1],ic=mesh.indices[k+2];
            const auto& a=mesh.vertices[ia].position;const auto& b=mesh.vertices[ib].position;const auto& c=mesh.vertices[ic].position;
            const double ux=double(b[0])-a[0],uy=double(b[1])-a[1],uz=double(b[2])-a[2];
            const double vx=double(c[0])-a[0],vy=double(c[1])-a[1],vz=double(c[2])-a[2];
            const double x=uy*vz-uz*vy,y=uz*vx-ux*vz,z=ux*vy-uy*vx;
            const auto len=std::hypot(x,y,z);
            if(!std::isfinite(len)||len<=0){err="Degenerate preview triangle";return false;}
            const MeshNormal n{float(x/len),float(y/len),float(z/len)};
            for(auto i:{ia,ib,ic}){
                m.indices.push_back(static_cast<std::uint32_t>(m.vertices.size()));
                m.vertices.push_back(mesh.vertices[i]);m.normals.push_back(n);
                if(!mesh.texcoords0.empty())m.texcoords0.push_back(mesh.texcoords0[i]);
            }
        }
        mesh=std::move(m);
    }
    if(mesh.texcoords0.empty())mesh.texcoords0.assign(mesh.vertices.size(),MeshTexcoord{0,0});
    if(!mesh.material){auto mat=std::make_shared<horizon::MaterialAssetV1>();mat->baseColorFactor={.60f,.70f,.77f,1.f};
        mat->metallicFactor=mesh.pbrMetallic;mat->roughnessFactor=mesh.pbrRoughness;mesh.material=std::move(mat);}
    if(!Scene::ValidateMeshData(mesh)){err="Native cache render mesh validation failed";return false;}
    return true;
}
bool StageParts(Scene& scene,std::vector<ImportedStaticPart> parts,
    std::vector<EntityHandle>& live,std::string& error) {
    std::vector<std::shared_ptr<const MeshData>> meshes;
    meshes.reserve(parts.size());
    for(auto& part:parts){
        if(!PrepareMesh(part.mesh,error))return false;
        meshes.push_back(std::make_shared<const MeshData>(std::move(part.mesh)));
    }
    // Stage all new immutable owners before retiring old entities; dynamic
    // topology/part count is allowed. No silent partial-scene publication.
    std::vector<EntityHandle> fresh;
    for(const auto& m:meshes){
        auto h=scene.Add({m,math::Identity()});
        if(!h){for(auto x:fresh)scene.Remove(x);error="Cannot stage cache frame";return false;}
        fresh.push_back(h);
    }
    for(auto h:live)if(!scene.Remove(h)){error="Cannot retire previous cache frame";return false;}
    live=std::move(fresh);return true;
}
bool StageFrame(Scene& scene,const GeometryCacheSourceV1& source,std::size_t index,
    std::vector<EntityHandle>& live,std::string& error) {
    std::vector<ImportedStaticPart> parts;
    if(!source.SampleFrame(index,parts,error))return false;
    return StageParts(scene,std::move(parts),live,error);
}
bool WritePpm(const fs::path& path,unsigned w,unsigned h,const std::vector<std::uint8_t>& pixels) {
    if(pixels.size()!=std::size_t(w)*h*4u)return false;
    std::ofstream out(path,std::ios::binary);out<<"P6\n"<<w<<" "<<h<<"\n255\n";
    for(std::size_t i=0;i<pixels.size();i+=4)out.write(reinterpret_cast<const char*>(pixels.data()+i),3);
    return bool(out);
}
std::uint64_t Hash(std::span<const std::uint8_t> pixels){
    std::uint64_t value=14695981039346656037ull;
    for(auto b:pixels){value^=b;value*=1099511628211ull;}return value;
}
int run(const fs::path& file,rhi::Api backend,const fs::path& proof,bool expectMotion,bool verifyInterpolation,bool stream,bool verifyVisibility,bool verifyAll,unsigned benchmark,bool restage){
    GeometryCacheSourceV1 src;std::string err;
    if(!(stream?src.LoadStreaming(file,err):src.Load(file,err))){std::cerr<<err<<'\n';return 1;}
    const auto& samples=src.Samples();
    if(samples.empty()|| ((expectMotion||verifyInterpolation)&&samples.size()<2)){std::cerr<<"No animated samples\n";return 1;}
    if(verifyAll&&samples.size()>32u){std::cerr<<"All-frame capture is limited to 32 authored frames\n";return 1;}
    double midpoint=0.;
    std::vector<ImportedStaticPart> interpolated;
    if(verifyInterpolation){
        // The flag is the caller's explicit declaration of stable authored
        // vertex slots. Equality of visible topology alone cannot prove this.
        midpoint=std::midpoint(samples[0].seconds,samples[1].seconds);
        GeometryCacheInterpolationV1 mode=GeometryCacheInterpolationV1::ExactAuthored;
        if(midpoint<=samples[0].seconds||midpoint>=samples[1].seconds||
           !src.SampleInterpolated(midpoint,interpolated,mode,err)||
           mode!=GeometryCacheInterpolationV1::Linear){
            std::cerr<<"First interval does not permit linear midpoint proof: "<<err<<'\n';return 1;
        }
    }
    const auto visible=std::find_if(samples.begin(),samples.end(),[](const auto& s){return s.partCount>0;});
    if(visible==samples.end()){std::cerr<<"No visible authored geometry for preview\n";return 1;}
    std::array<float,3> lo=visible->low,hi=visible->high;
    for(const auto& s:samples)if(s.partCount)for(std::size_t k=0;k<3;++k){lo[k]=(std::min)(lo[k],s.low[k]);hi[k]=(std::max)(hi[k],s.high[k]);}
    std::array<std::size_t,3> visibilitySequence{};
    if(verifyVisibility){
        const auto empty=std::find_if(visible+1,samples.end(),[](const auto& s){return s.partCount==0;});
        const auto reappear=empty==samples.end()?samples.end():
            std::find_if(empty+1,samples.end(),[](const auto& s){return s.partCount>0;});
        if(empty==samples.end()||reappear==samples.end()){
            std::cerr<<"Visibility proof requires visible, empty, visible authored samples\n";return 1;
        }
        visibilitySequence={static_cast<std::size_t>(visible-samples.begin()),
                           static_cast<std::size_t>(empty-samples.begin()),
                           static_cast<std::size_t>(reappear-samples.begin())};
    }
    const auto extent=(std::max)({hi[0]-lo[0],hi[1]-lo[1],hi[2]-lo[2],.01f});
    if(!std::isfinite(extent)||extent>1e6f){std::cerr<<"Preview bounds outside profile\n";return 1;}
    const math::Vec3 center{(lo[0]+hi[0])*.5f,(lo[1]+hi[1])*.5f,(lo[2]+hi[2])*.5f};
    const math::Vec3 eye{center.x+1.25f*extent,center.y+1.05f*extent,center.z+2.35f*extent};
    if(proof.empty()==false&&!fs::create_directories(proof)){std::cerr<<"Proof folder must be new\n";return 1;}
    if(backend==rhi::Api::Direct3D&&GetEnvironmentVariableW(L"BLACK_ENGINE_D3D12_OFFLINE_SHADERS",nullptr,0)==0)
        SetEnvironmentVariableW(L"BLACK_ENGINE_D3D12_OFFLINE_SHADERS",L"1");
    WindowState state;
    WNDCLASSW cls{};cls.hInstance=GetModuleHandleW(nullptr);cls.lpfnWndProc=Wnd;cls.lpszClassName=L"BlackGeometryCachePreview";
    cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    if(!RegisterClassW(&cls)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return 1;
    RECT rect{0,0,960,640};AdjustWindowRect(&rect,WS_OVERLAPPEDWINDOW,FALSE);
    auto hwnd=CreateWindowExW(0,cls.lpszClassName,L"Black Engine | Geometry cache | Space pause",WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,cls.hInstance,&state);
    if(!hwnd)return 1;
    struct Guard{HWND hwnd;~Guard(){DestroyWindow(hwnd);}} guard{hwnd};
    if(proof.empty()&&!benchmark){ShowWindow(hwnd,SW_SHOW);UpdateWindow(hwnd);}
    RECT client{};GetClientRect(hwnd,&client);
    unsigned width=static_cast<unsigned>(client.right),height=static_cast<unsigned>(client.bottom);
    Renderer renderer;Scene scene;renderer.SetDirect3DGeneration({12,0});renderer.SetVsync(proof.empty()&&!benchmark);
    RendererOptionsV1 config{};config.profile=RendererProfileV1::NativeHorizonV1;config.nativeDiffuseEnvironmentV1={.4f,.45f,.5f};
    horizon::SceneLightingV1 lighting{};lighting.sun.directional.illuminanceLux=14.f;lighting.environment.ambientRadiance={.35f,.4f,.45f};
    if(!scene.SetLightingV1(lighting)||!renderer.Initialize(hwnd,width,height,backend,config)){std::cerr<<renderer.LastError()<<'\n';return 1;}
    auto floor=std::make_shared<MeshData>();const float y=lo[1]-.06f*extent,h=extent*.9f;
    floor->vertices={{{center.x-h,y,center.z-h},{.42f,.44f,.48f}},{{center.x-h,y,center.z+h},{.42f,.44f,.48f}},
        {{center.x+h,y,center.z+h},{.42f,.44f,.48f}},{{center.x+h,y,center.z-h},{.42f,.44f,.48f}}};
    floor->indices={0,1,2,0,2,3};floor->normals.assign(4,MeshNormal{0,1,0});floor->texcoords0={{0,0},{0,1},{1,1},{1,0}};
    auto material=std::make_shared<horizon::MaterialAssetV1>();material->baseColorFactor={.36f,.42f,.48f,1.f};material->roughnessFactor=.86f;
    floor->material=material;if(!scene.Add({floor,math::Identity()}))return 1;
    auto camera=[&](){renderer.SetView(math::LookAtRH(eye,center,{0,1,0}));renderer.SetProjection(math::PerspectiveFovRH(.75f,float(width)/float(height),extent*.01f,extent*20.f));};
    camera();
    std::vector<EntityHandle> entities;
    const auto renderStaged=[&](bool capture,const fs::path& name,std::uint64_t* hash)->bool{
        renderer.SetVerificationReadbackEnabled(capture);
        if(!renderer.Render(scene)){err=renderer.LastError();return false;}
        const auto first=renderer.Diagnostics();
        if(capture){
            std::vector<std::uint8_t> pixels;
            if(!renderer.Render(scene)||!renderer.LastVerificationFramePixels(pixels)||
               !WritePpm(proof/name,width,height,pixels)){
                err="Cache renderer readback failed";return false;
            }
            if(hash)*hash=Hash(pixels);
            const auto diag=renderer.Diagnostics();
            if(diag.blackHorizonLitDrawCalls<entities.size()+1u||
               (!entities.empty()&&!first.sunShadowDraws&&!diag.sunShadowDraws&&!diag.sunClipmapPagesReused&&!diag.sunClipmapPlanHit)){
                err="Cache draw or shadow proof failed";return false;
            }
        }
        return true;
    };
    const auto draw=[&](std::size_t i,bool capture,std::uint64_t* hash)->bool{
        if(!StageFrame(scene,src,i,entities,err))return false;
        if(!renderStaged(capture,"sample-"+std::to_string(i)+".ppm",hash))return false;
        if(capture&&hash)std::cout<<"CAPTURE sample="<<i<<" vertices="<<samples[i].vertexCount<<" tris="<<samples[i].triangleCount
                <<" parts="<<entities.size()<<" lit_draws="<<renderer.Diagnostics().blackHorizonLitDrawCalls<<" image_hash="<<*hash<<'\n';
        return true;
    };
    if(benchmark){
        using namespace frame_benchmark;
        std::vector<double> stage,submit,total,gpu;
        stage.reserve(benchmark);submit.reserve(benchmark);total.reserve(benchmark);gpu.reserve(benchmark);
        std::set<std::uint64_t> measured,observed;
        const auto collectGpu=[&](){
            const auto d=renderer.Diagnostics();
            for(std::uint32_t j=0;j<d.gpuTimestampCount;++j){
                const auto& timing=d.gpuTimestampResults[j];
                if(timing.scope==rhi::GpuTimestampScope::Frame&&timing.durationNanoseconds&&
                   measured.contains(timing.submissionSerial)&&observed.insert(timing.submissionSerial).second)
                    gpu.push_back(double(timing.durationNanoseconds)/1e6);
            }
        };
        std::size_t active=std::numeric_limits<std::size_t>::max();unsigned staged=0;
        for(unsigned i=0;i<30+benchmark;++i){
            const auto index=std::size_t(i)%samples.size();
            const auto a=Clock::now();
            if(restage||index!=active){
                if(!StageFrame(scene,src,index,entities,err)){std::cerr<<err<<'\n';return 1;}
                active=index;if(i>=30)++staged;
            }
            const auto b=Clock::now();
            if(!renderStaged(false,{},nullptr)){std::cerr<<err<<'\n';return 1;}
            const auto c=Clock::now();
            if(i>=30){
                stage.push_back(Ms(a,b));submit.push_back(Ms(b,c));total.push_back(Ms(a,c));
                const auto serial=renderer.Diagnostics().lastSubmittedSerial;
                if(serial)measured.insert(serial);
            }
            collectGpu();
        }
        // Drain delayed hardware timestamps without adding CPU observations.
        for(unsigned i=0;i<8&&gpu.size()<measured.size();++i){
            if(!renderStaged(false,{},nullptr)){std::cerr<<err<<'\n';return 1;}
            collectGpu();
        }
        Report("cpu_stage",stage);Report("cpu_render_call",submit);Report("cpu_total",total);Report("gpu_timestamp",gpu);
        if(gpu.size()!=benchmark||measured.size()!=benchmark){std::cerr<<"Incomplete GPU frame timestamp coverage\n";return 1;}
        std::cout<<"NATIVE_CACHE_BENCHMARK PASS frames="<<benchmark<<" warmup=30 width="<<width<<" height="<<height
            <<" stream="<<stream<<" authored_frames="<<samples.size()<<" forced_restage="<<restage<<" staged_frames="<<staged
            <<" gpu_samples="<<gpu.size()<<" measured_serials="<<measured.size()<<'\n';
        return 0;
    }
    if(!proof.empty()){
        std::set<std::size_t> checkpoints{0,samples.size()/2u,samples.size()-1u};
        if(verifyInterpolation)checkpoints.insert(1u);
        if(verifyAll)for(std::size_t i=0;i<samples.size();++i)checkpoints.insert(i);
        if(verifyVisibility)checkpoints.insert(visibilitySequence.begin(),visibilitySequence.end());
        std::set<std::uint64_t> hashes;const auto start=std::chrono::steady_clock::now();
        std::uint64_t firstHash=0,secondHash=0,emptyReference=0;std::array<std::uint64_t,3> visibilityHashes{};
        if(verifyVisibility&&!renderStaged(true,"empty-reference.ppm",&emptyReference)){std::cerr<<err<<'\n';return 1;}
        for(auto i:checkpoints){
            std::uint64_t hash=0;if(!draw(i,true,&hash)){std::cerr<<err<<'\n';return 1;}
            hashes.insert(hash);if(i==0)firstHash=hash;else if(i==1)secondHash=hash;
            if(verifyVisibility)for(std::size_t k=0;k<visibilitySequence.size();++k)if(i==visibilitySequence[k])visibilityHashes[k]=hash;
        }
        if(verifyVisibility){
            if(visibilityHashes[0]==visibilityHashes[1]||visibilityHashes[1]==visibilityHashes[2]||visibilityHashes[1]!=emptyReference){
                std::cerr<<"Expected empty cache frame equal to independently staged floor-only reference, and distinct visible frames\n";return 1;
            }
            std::cout<<"NATIVE_CACHE_VISIBILITY_RENDER PASS visible0="<<visibilitySequence[0]<<" empty="<<visibilitySequence[1]
                <<" visible1="<<visibilitySequence[2]<<" floor_only_ref="<<emptyReference<<" hashes="<<visibilityHashes[0]<<','<<visibilityHashes[1]<<','<<visibilityHashes[2]<<'\n';
        }
        if(expectMotion&&hashes.size()<2u){std::cerr<<"No visible cache motion\n";return 1;}
        if(verifyInterpolation){
            std::uint64_t midpointHash=0;
            if(!StageParts(scene,std::move(interpolated),entities,err)||
               !renderStaged(true,"interpolated-midpoint.ppm",&midpointHash)){
                std::cerr<<err<<'\n';return 1;
            }
            if(midpointHash==firstHash||midpointHash==secondHash||firstHash==secondHash){
                std::cerr<<"Expected three distinct first-interval render hashes\n";return 1;
            }
            std::cout<<std::setprecision(17)<<"NATIVE_CACHE_INTERPOLATION_RENDER PASS stable_slots_asserted=1"
                <<" interval_start="<<samples[0].seconds<<" interval_end="<<samples[1].seconds
                <<" midpoint="<<midpoint<<" interpolation=linear-index-correspondence"
                <<" parts="<<entities.size()<<" lit_draws="<<renderer.Diagnostics().blackHorizonLitDrawCalls
                <<" endpoint0_hash="<<firstHash<<" endpoint1_hash="<<secondHash<<" midpoint_hash="<<midpointHash
                <<" CPU_sample_GPU_raster=1\n";
        }
        if(stream){
            const auto stats=src.StreamingStats();
            if(!src.IsStreaming()||stats.peakFrameBufferBytes>stats.maxFrameBytes||(!stats.rangeReads&&samples.size()>1u)){
                std::cerr<<"Streaming buffer/range verification failed\n";return 1;
            }
            std::cout<<"NATIVE_CACHE_STREAM_RENDER PASS wire="<<src.WireVersion()<<" file_bytes="<<stats.fileBytes
                <<" max_frame_bytes="<<stats.maxFrameBytes<<" peak_frame_buffer_bytes="<<stats.peakFrameBufferBytes
                <<" retained_frame_bytes="<<stats.retainedFrameBufferBytes<<" range_reads="<<stats.rangeReads
                <<" range_bytes="<<stats.rangeBytesRead<<" cache_hits="<<stats.encodedFrameCacheHits<<'\n';
        }
        std::cout<<"NATIVE_CACHE_RENDER PASS checkpoints="<<checkpoints.size()<<" distinct_images="<<hashes.size()
            <<" streaming="<<(stream?1:0)<<" wall_ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<'\n';
        return 0;
    }
    auto now=std::chrono::steady_clock::now();double t=samples.front().seconds;
    std::size_t active=std::numeric_limits<std::size_t>::max();
    app::PreviewTitleCadence caption;
    std::wstring lastCaption;
    while(!state.quit){
        MSG msg{};while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){if(msg.message==WM_QUIT){state.quit=true;break;}TranslateMessage(&msg);DispatchMessageW(&msg);}
        if(state.quit)break;
        const auto update=std::chrono::steady_clock::now();const auto elapsed=(std::min)(.25,std::chrono::duration<double>(update-now).count());now=update;
        if(state.minimized){if(MsgWaitForMultipleObjectsEx(0,nullptr,100,QS_ALLINPUT,MWMO_INPUTAVAILABLE)==WAIT_FAILED)return 1;continue;}
        if(state.resized){state.resized=false;GetClientRect(hwnd,&client);if(client.right<=0||client.bottom<=0)continue;
            width=static_cast<unsigned>(client.right);height=static_cast<unsigned>(client.bottom);if(!renderer.Resize(width,height))return 1;camera();}
        if(!state.paused&&samples.size()>1u){t+=elapsed;const auto duration=samples.back().seconds-samples.front().seconds;if(t>samples.back().seconds)t=samples.front().seconds+std::fmod(t-samples.front().seconds,duration);}
        const auto it=std::upper_bound(samples.begin(),samples.end(),t,[](double v,const GeometryCacheSampleV1& s){return v<s.seconds;});
        const auto index=static_cast<std::size_t>((it-samples.begin())-1);
        if(index!=active){if(!draw(index,false,nullptr)){std::cerr<<err<<'\n';return 1;}active=index;}
        else if(!renderer.Render(scene)){std::cerr<<renderer.LastError()<<'\n';return 1;}
        if(caption.Due(std::chrono::steady_clock::now())) {
            const auto title=L"Black Engine | Geometry cache | sample "+std::to_wstring(active)+L" | Space pause | Escape exit";
            if(title!=lastCaption){SetWindowTextW(hwnd,title.c_str());lastCaption=title;}
        }
        const unsigned wait=app::PreviewFrameWaitMs(update,std::chrono::steady_clock::now());
        if(wait&&MsgWaitForMultipleObjectsEx(0,nullptr,wait,QS_ALLINPUT,MWMO_INPUTAVAILABLE)==WAIT_FAILED)return 1;
    }
    return 0;
}
}
int wmain(int argc,wchar_t** argv){
    try{
        if(argc<2){std::cerr<<"Usage: black_geometry_cache_preview asset.bgcache [--vulkan|--d3d12] [--stream] [--benchmark 100..2000] [--benchmark-restage] [--verify new-folder] [--expect-motion] [--verify-all (max 32; requires --verify)] [--verify-visibility (requires --verify)] [--verify-interpolation (asserts stable vertex slots; requires --verify)]\n";return 2;}
        fs::path proof;auto backend=rhi::Api::Vulkan;bool motion=false,interpolation=false,stream=false,visibility=false,all=false;unsigned benchmark=0;bool restage=false;
        for(int i=2;i<argc;++i){const std::wstring_view arg=argv[i];
            if(arg==L"--vulkan")backend=rhi::Api::Vulkan;
            else if(arg==L"--d3d12")backend=rhi::Api::Direct3D;
            else if(arg==L"--verify"&&i+1<argc)proof=argv[++i];
            else if(arg==L"--expect-motion")motion=true;
            else if(arg==L"--stream")stream=true;
            else if(arg==L"--benchmark-restage")restage=true;
            else if(arg==L"--benchmark"&&i+1<argc&&!benchmark){if(!frame_benchmark::ParseCount(std::wstring_view(argv[++i]),benchmark))return 2;}
            else if(arg==L"--verify-visibility")visibility=true;
            else if(arg==L"--verify-all")all=true;
            else if(arg==L"--verify-interpolation")interpolation=true;else return 2;}
        if(restage&&!benchmark)return 2;
        if(benchmark&&(!proof.empty()||motion||interpolation||visibility||all))return 2;
        if((interpolation||visibility||all)&&proof.empty()){
            std::cerr<<"--verify-all/--verify-interpolation/--verify-visibility requires --verify with a new folder; interpolation caller asserts stable authored vertex slots\n";return 2;
        }
        return run(argv[1],backend,proof,motion,interpolation,stream,visibility,all,benchmark,restage);
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
