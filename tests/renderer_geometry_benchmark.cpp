// BEP003: moving-camera geometry-only baseline. No weather, validation
// readback or vsync in timed frames. Main-list GPU timestamps are joined
// by submission serial, not by the CPU frame which harvested them.
#include "renderer.h"
#include "scene.h"
#include "rhi_test_common.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <vector>

using namespace black;
namespace {
using Clock=std::chrono::steady_clock;
double ms(Clock::time_point t){return std::chrono::duration<double,std::milli>(Clock::now()-t).count();}
std::shared_ptr<MeshData> Cubes(unsigned columns,unsigned rows,float cellSpacing=1.5f,float cubeHalfExtent=.425f){
    auto m=std::make_shared<MeshData>();
    constexpr float cube[8][3]={{-.5f,-.5f,-.5f},{.5f,-.5f,-.5f},{.5f,.5f,-.5f},{-.5f,.5f,-.5f},
        {-.5f,-.5f,.5f},{.5f,-.5f,.5f},{.5f,.5f,.5f},{-.5f,.5f,.5f}};
    constexpr unsigned indices[]={0,1,2,0,2,3,4,6,5,4,7,6,0,4,5,0,5,1,3,2,6,3,6,7,1,5,6,1,6,2,0,3,7,0,7,4};
    m->vertices.reserve(std::size_t(columns)*rows*8);m->indices.reserve(std::size_t(columns)*rows*36);
    for(unsigned y=0;y<rows;++y)for(unsigned x=0;x<columns;++x){
        const auto base=static_cast<unsigned>(m->vertices.size());
        for(const auto& p:cube){
            MeshVertex v{};
            v.position[0]=(float(x)-float(columns-1)*.5f)*cellSpacing+p[0]*cubeHalfExtent*2.f;
            v.position[1]=(float(y)-float(rows-1)*.5f)*cellSpacing+p[1]*cubeHalfExtent*2.f;
            v.position[2]=-float((x*3+y*5)%7)*.4f+p[2]*cubeHalfExtent*2.f;
            v.color[0]=.25f+.1f*(x%5);v.color[1]=.3f+.1f*(y%5);v.color[2]=.75f;
            m->vertices.push_back(v);
        }
        for(unsigned i:indices)m->indices.push_back(base+i);
    }
    return m;
}
struct Sample{
    std::uint64_t serial=0;
    double cpu=0;
    RendererDiagnostics d{};
    std::array<double,rhi::kGpuTimestampScopeCount> gpu{};
};
double percentile(std::vector<double> a,double p){
    if(a.empty())return -1;
    std::sort(a.begin(),a.end());return a[std::size_t(std::ceil(p*a.size()))-1];
}
bool Run(rhi::Api api,const char* track,Scene& scene,std::uint64_t triangles,unsigned policy,
    unsigned width,unsigned height,std::ofstream& csv,std::vector<std::uint8_t>& image,bool moving=false){
    // Each device owns its own native window. Do not recreate a Vulkan
    // swap chain on a window previously owned by a different device.
    static unsigned windowId=0;
    const auto className=L"BlackEngineGeometryBenchmark_"+std::to_wstring(++windowId);
    HWND hwnd=rhi_test::CreateHiddenWindow(className.c_str());
    if(!hwnd)return false;
    struct WindowGuard{HWND hwnd;~WindowGuard(){DestroyWindow(hwnd);}} windowGuard{hwnd};
    const bool gpu=policy!=0,adaptive=policy==2,shared=policy==3;
    const bool adaptiveSweep=adaptive&&std::getenv("BLACK_ENGINE_BENCHMARK_ADAPTIVE_VIEW_SWEEP")&&
        std::string(std::getenv("BLACK_ENGINE_BENCHMARK_ADAPTIVE_VIEW_SWEEP"))=="1";
    _putenv_s("BLACK_ENGINE_SHARED_INSTANCE_GEOMETRY",shared?"1":"0");
    _putenv_s("BLACK_ENGINE_GPU_CULLING",gpu?"1":"0");
    _putenv_s("BLACK_ENGINE_ADAPTIVE_GEOMETRY_SUBMISSION",adaptive?"1":"0");
    const bool vsync = std::getenv("BLACK_ENGINE_BENCHMARK_VSYNC") && std::string(std::getenv("BLACK_ENGINE_BENCHMARK_VSYNC")) == "1";
    Renderer renderer;renderer.SetGpuHint("nvidia");renderer.SetVsync(vsync);
    const auto initStart=Clock::now();
    if(!renderer.Initialize(hwnd,width,height,api)){std::cerr<<renderer.LastError()<<"\n";return false;}
    const double init=ms(initStart);
    renderer.SetProjection(math::PerspectiveFovRH(.78f,float(width)/height,.1f,1000.f));
    auto view=[&](int i){
        if(adaptiveSweep&&((i/8)%2)!=0){
            renderer.SetView(math::LookAtRH({0,0,45},{0,0,100},{0,1,0}));
            return;
        }
        const float x=8.f*std::sin(float(i)*.08f);
        renderer.SetView(math::LookAtRH({x,0,45},{x+1,0,0},{0,1,0}));
    };
    view(0);
    renderer.SetVerificationReadbackEnabled(true);
    const auto first=Clock::now();
    if(!renderer.Render(scene)||!renderer.LastVerificationFramePixels(image)){std::cerr<<renderer.LastError()<<"\n";return false;}
    const double firstMs=ms(first);
    if(image.size()!=std::size_t(width)*height*4)return false;
    bool visible=false;
    for(std::size_t i=4;i<image.size();i+=4)if(image[i]!=image[0]||image[i+1]!=image[1]||image[i+2]!=image[2]){visible=true;break;}
    if(!visible){std::cerr<<"BEP003 empty image "<<track<<"\n";return false;}
    renderer.SetVerificationReadbackEnabled(false);
    constexpr int warm=12,drain=12;
    int measured=16;
    if(const char* value=std::getenv("BLACK_ENGINE_BENCHMARK_MEASURED_FRAMES")){
        char* end=nullptr;const auto parsed=std::strtol(value,&end,10);
        if(!end||*end||parsed<16||parsed>512)return false;
        measured=static_cast<int>(parsed);
    }
    std::vector<Sample> samples; samples.reserve(static_cast<std::size_t>(measured));
    std::map<std::uint64_t,std::array<double,rhi::kGpuTimestampScopeCount>> timing;
    const auto entities=scene.Enumerate();
    bool sawAdaptiveDirect=renderer.Diagnostics().adaptiveGeometryDirect;
    bool sawAdaptiveGpu=renderer.Diagnostics().gpuCullingEnabled;
    bool sawAdaptiveDirectAfterGpu=false;
    for(int f=0;f<warm+measured+drain;++f){
        if(moving&&!adaptiveSweep&&!entities.empty()){
            const auto& item=entities[(std::min)(entities.size()-1,entities.size()/2+
                static_cast<std::size_t>(std::sqrt(double(entities.size())))/2)];
            auto world=item.instance.world;
            world.at(3,0)+=.25f*std::sin(float(f+1)*.2f);
            if(!scene.UpdateTransform(item.handle,world))return false;
        }
        view(f+1);const auto start=Clock::now();
        if(!renderer.Render(scene)){std::cerr<<renderer.LastError()<<"\n";return false;}
        const double elapsed=ms(start);const auto d=renderer.Diagnostics();
        if(adaptiveSweep){
            if(d.gpuCullingEnabled)sawAdaptiveGpu=true;
            if(d.adaptiveGeometryDirect&&sawAdaptiveGpu)sawAdaptiveDirectAfterGpu=true;
            sawAdaptiveDirect=sawAdaptiveDirect||d.adaptiveGeometryDirect;
        }
        if(f>=warm&&f<warm+measured){
            if(!d.gpuTimingAvailable||!d.lastSubmittedSerial)return false;
            samples.push_back({d.lastSubmittedSerial,elapsed,d,{}});
        }
        for(unsigned k=0;k<d.gpuTimestampCount;++k){
            const auto& t=d.gpuTimestampResults[k];const auto scope=unsigned(t.scope);
            if(scope<rhi::kGpuTimestampScopeCount&&t.durationNanoseconds)
                timing[t.submissionSerial][scope]=double(t.durationNanoseconds)/1.e6;
        }
    }
    if(adaptiveSweep&&(!sawAdaptiveDirect||!sawAdaptiveGpu||!sawAdaptiveDirectAfterGpu)){
        std::cerr<<"BEP009 camera sweep did not exercise both adaptive paths direct="<<sawAdaptiveDirect<<" gpu="<<sawAdaptiveGpu<<" direct_after_gpu="<<sawAdaptiveDirectAfterGpu<<"\\n";
        return false;
    }
    std::vector<double> cpu,frame,compute,indirect,sceneSync,pre,main,post,finish,build;
    for(auto& s:samples){
        auto it=timing.find(s.serial);
        if(it==timing.end()||it->second[0]<=0){std::cerr<<"BEP003 missing Frame timestamp "<<s.serial<<"\n";return false;}
        s.gpu=it->second;const auto& d=s.d;
        cpu.push_back(s.cpu);frame.push_back(s.gpu[0]);build.push_back(double(d.cpuGpuSceneBuildNanoseconds)/1.e6);
        if(s.gpu[1]>0)compute.push_back(s.gpu[1]);if(s.gpu[2]>0)indirect.push_back(s.gpu[2]);
        sceneSync.push_back(double(d.cpuSceneSyncNanoseconds)/1.e6);pre.push_back(double(d.cpuPreCommandNanoseconds)/1.e6);
        main.push_back(double(d.cpuMainCommandNanoseconds)/1.e6);post.push_back(double(d.cpuPostSubmitNanoseconds)/1.e6);
        finish.push_back(double(d.cpuFrameFinishNanoseconds)/1.e6);
        csv<<track<<','<<policy<<','<<triangles<<','<<scene.Size()<<','<<s.serial<<','<<s.cpu<<','<<s.gpu[0]<<','<<s.gpu[1]<<','<<s.gpu[2]
           <<','<<d.cpuSceneSyncNanoseconds<<','<<d.cpuLodUpdateNanoseconds<<','<<d.cpuGpuSceneBuildNanoseconds
           <<','<<d.cpuPreCommandNanoseconds<<','<<d.cpuAtlasCollectNanoseconds<<','<<d.cpuHzbHarvestNanoseconds
           <<','<<d.cpuMainCommandNanoseconds<<','<<d.cpuPostSubmitNanoseconds<<','<<d.cpuHzbBuildNanoseconds
           <<','<<d.directDrawCalls<<','<<d.gpuIndirectDrawCalls<<','<<d.gpuCullingClusterCount
           <<','<<d.blackMeshLodAtlasClusters<<','<<d.blackMeshLodSharedGeometryResidentBytes<<','<<d.bufferUpdateBytes
            <<','<<d.gpuCullingVisibleClusters<<','<<d.gpuCullingNodeCount<<','<<d.gpuCullingVisibleNodes<<','<<d.gpuCullingVisitedNodes<<','<<d.gpuCullingRejectedNodes<<','<<d.gpuCullingLevelDispatches
           <<','<<d.geometryRefitCount<<','<<d.geometryRefitClusters<<','<<d.geometryRefitNodes<<','<<d.geometryRefitUploadBytes<<','<<d.geometryRefitWaitNs<<','<<d.geometryRefitRanges<<','<<d.geometryRefitOrderedActive<<','<<d.sharedInstanceGeometryActive<<','<<d.sharedInstanceVisible<<','<<d.sharedInstanceGeometryBytes<<','<<d.sharedInstanceExpandedBytes<<'\n';
    }
    const auto& d=samples.back().d;
    const bool expectedGpuCulling=gpu&&!shared&&(!adaptive||!d.adaptiveGeometryDirect);
    if(d.gpuCullingEnabled!=expectedGpuCulling||d.adaptiveGeometryDirect!=(adaptive&&!d.gpuCullingEnabled)||d.sharedInstanceGeometryActive!=shared){std::cerr<<"BEP003 requested submission path not active\n";return false;}
    std::cout<<"BEP003 "<<track<<" policy="<<policy<<" source_triangles="<<triangles<<" entities="<<scene.Size()
        <<" init_ms="<<init<<" first_ms="<<firstMs<<" cpu_p50="<<percentile(cpu,.5)<<" cpu_p95="<<percentile(cpu,.95)
        <<" gpu_p50="<<percentile(frame,.5)<<" gpu_p95="<<percentile(frame,.95)
        <<" compute_p50="<<percentile(compute,.5)<<" indirect_p50="<<percentile(indirect,.5)
        <<" build_p50="<<percentile(build,.5)<<" sync_p50="<<percentile(sceneSync,.5)<<" pre_p50="<<percentile(pre,.5)
        <<" main_p50="<<percentile(main,.5)<<" post_p50="<<percentile(post,.5)
        <<" finish_p50="<<percentile(finish,.5)<<" finish_p95="<<percentile(finish,.95)
        <<" direct_draws="<<d.directDrawCalls<<" instanced_draws="<<d.instancedDrawCalls<<" indirect_draws="<<d.gpuIndirectDrawCalls
        <<" atlas_clusters="<<d.blackMeshLodAtlasClusters<<" clusters="<<d.gpuCullingClusterCount
        <<" visible_clusters="<<d.gpuCullingVisibleClusters<<" nodes="<<d.gpuCullingNodeCount
        <<" visible_nodes="<<d.gpuCullingVisibleNodes<<" visited_nodes="<<d.gpuCullingVisitedNodes
        <<" rejected_nodes="<<d.gpuCullingRejectedNodes<<" level_dispatches="<<d.gpuCullingLevelDispatches
        <<" oracle="<<d.gpuCullingOracleValidated<<" samples="<<samples.size()
        <<" refits="<<d.geometryRefitCount<<" dirty_clusters="<<d.geometryRefitClusters
        <<" dirty_nodes="<<d.geometryRefitNodes<<" refit_upload_bytes="<<d.geometryRefitUploadBytes<<" refit_wait_ns="<<d.geometryRefitWaitNs<<" refit_ranges="<<d.geometryRefitRanges<<" ordered="<<d.geometryRefitOrderedActive<<" shared="<<d.sharedInstanceGeometryActive
        <<" visible_instances="<<d.sharedInstanceVisible<<" shared_bytes="<<d.sharedInstanceGeometryBytes
        <<" expanded_bytes="<<d.sharedInstanceExpandedBytes<<"\n";
    if(moving){
        const bool refit=std::getenv("BLACK_ENGINE_INCREMENTAL_GEOMETRY_REFIT")&&
            std::string(std::getenv("BLACK_ENGINE_INCREMENTAL_GEOMETRY_REFIT"))=="1";
        if(policy==1&&refit&&d.geometryRefitCount!=warm+measured){std::cerr<<"BEP005 missing refit updates\n";return false;}
        renderer.SetVerificationReadbackEnabled(true);
        if(!renderer.Render(scene)||!renderer.LastVerificationFramePixels(image))return false;
        if(std::getenv("BLACK_ENGINE_TEST_ORDERED_RECOVERY")&&
            std::string(std::getenv("BLACK_ENGINE_TEST_ORDERED_RECOVERY"))=="1"){
            const auto& item=entities[(std::min)(entities.size()-1,entities.size()/2+
                static_cast<std::size_t>(std::sqrt(double(entities.size())))/2)];
            auto world=item.instance.world;
            world.at(3,0)+=1.25f;
            if(!scene.UpdateTransform(item.handle,world))return false;
            const auto before=renderer.Diagnostics();
            if(d.geometryRefitOrderedActive){
                if(!SetEnvironmentVariableA("BLACK_ENGINE_TEST_ORDERED_UPLOAD_FAIL","1"))return false;
                const bool accepted=renderer.Render(scene);
                SetEnvironmentVariableA("BLACK_ENGINE_TEST_ORDERED_UPLOAD_FAIL","0");
                if(accepted||renderer.LastError().find("OrderedBufferUpdates: staging batch failed")==std::string::npos||
                    renderer.Diagnostics().lastSubmittedSerial!=before.lastSubmittedSerial||
                    renderer.Diagnostics().geometryRefitCount!=before.geometryRefitCount){
                    std::cerr<<"BEP007 failed batch was not rejected cleanly\n";return false;
                }
            }
            if(!renderer.Render(scene)||!renderer.LastVerificationFramePixels(image))return false;
            if(d.geometryRefitOrderedActive){
                if(renderer.Diagnostics().geometryRefitCount!=before.geometryRefitCount||
                   !renderer.Diagnostics().gpuCullingEnabled)return false;
                std::cout<<"BEP007 injected staging failure rejected; full rebuild recovery PASS\n";
            }
        }
    }
    if(std::getenv("BLACK_ENGINE_TEST_SHARED_INSTANCE_PARITY")&&
        std::string(std::getenv("BLACK_ENGINE_TEST_SHARED_INSTANCE_PARITY"))=="1"&&
        std::string(track)=="instances"&&(policy==0||policy==3)){
        renderer.SetVerificationReadbackEnabled(true);
        const auto appendCapture=[&](){
            std::vector<std::uint8_t> pixels;
            if(!renderer.Render(scene)||!renderer.LastVerificationFramePixels(pixels)||
                pixels.size()!=std::size_t(width)*height*4)return false;
            image.insert(image.end(),pixels.begin(),pixels.end());return true;
        };
        // Include camera cuts, all-rejected, near-plane intersection, and
        // rotated/nonuniform instance transforms. Compare to unculled
        // instancing, which uses identical shader math and draw ordering.
        renderer.SetView(math::LookAtRH({0,0,45},{0,0,100},{0,1,0}));
        if(!appendCapture()||(shared&&renderer.Diagnostics().sharedInstanceVisible!=0))return false;
        renderer.SetView(math::LookAtRH({0,0,1},{0,0,-10},{0,1,0}));
        if(!appendCapture())return false;
        const auto item=entities[entities.size()/2];
        auto transform=item.instance.world;
        transform.at(0,0)=0;transform.at(0,1)=1.2f;
        transform.at(1,0)=-.7f;transform.at(1,1)=0;
        transform.at(2,2)=1.3f;
        transform.at(3,0)=0;transform.at(3,1)=0;
        if(!scene.UpdateTransform(item.handle,transform))return false;
        view(7);
        if(!appendCapture())return false;
        if(shared&&(!renderer.Diagnostics().sharedInstanceGeometryActive||
            !renderer.Diagnostics().sharedInstanceVisible))return false;
        // Force ineligibility without editing mesh or scene structure.
        if(shared){
            renderer.SetBlackMeshVisibilityFeedbackEnabled(true);
            if(!renderer.Render(scene)||renderer.Diagnostics().sharedInstanceGeometryActive||
                !renderer.Diagnostics().gpuCullingEnabled)return false;
            renderer.SetBlackMeshVisibilityFeedbackEnabled(false);
            transform.at(3,0)=.1f;
            if(!scene.UpdateTransform(item.handle,transform)||!renderer.Render(scene)||
                !renderer.Diagnostics().sharedInstanceGeometryActive)return false;
            std::cout<<"BEP008 shared fallback and re-entry PASS\n";
        }
    }
    if(adaptive&&std::string(track)=="unique"&&width==640){
        // Cross the measured threshold on the same renderer, then return.
        const auto original=scene.Enumerate();
        if(original.size()!=1)return false;
        const auto owner=scene.GetMesh(original[0].handle);
        std::vector<EntityHandle> added;
        for(int i=0;i<4;++i){
            MeshInstance item{owner};item.world=math::Identity();item.world.at(3,0)=100.f*(i+1);
            auto handle=scene.Add(item);if(!handle)return false;added.push_back(handle);
        }
        if(!renderer.Render(scene)||!renderer.Diagnostics().gpuCullingEnabled||
            renderer.Diagnostics().adaptiveGeometryDirect)return false;
        for(auto handle:added)if(!scene.Remove(handle))return false;
        if(!renderer.Render(scene)||!renderer.Diagnostics().adaptiveGeometryDirect)return false;
        // Feedback activation without a scene revision must invalidate bypass.
        renderer.SetBlackMeshVisibilityFeedbackEnabled(true);
        if(!renderer.Render(scene)||!renderer.Diagnostics().gpuCullingEnabled||
            renderer.Diagnostics().adaptiveGeometryDirect)return false;
        renderer.SetBlackMeshVisibilityFeedbackEnabled(false);
        std::cout<<"BEP003 threshold and feedback transitions PASS\n";
    }
    return bool(csv);
}
}
int main(int argc,char** argv){
    std::cout<<std::unitbuf;
    const bool vk=argc>1&&std::string(argv[1])=="vulkan";
    const bool smoke=argc>2&&std::string(argv[2])=="smoke";
    const bool million=argc>2&&std::string(argv[2])=="million";
    const bool moving=argc>5&&std::string(argv[5])=="moving";
    const std::string singleTrack=argc>3?argv[3]:"";
    const int singlePolicy=argc>4?std::atoi(argv[4]):-1;
    if(!singleTrack.empty()&&((singleTrack!="unique"&&singleTrack!="instances"&&singleTrack!="many")||singlePolicy<0||singlePolicy>3))return 1;
    const auto api=vk?rhi::Api::Vulkan:rhi::Api::Direct3D;
    const unsigned w=smoke?640:1920,h=smoke?360:1080;
    for(const char* flag:{"BLACK_ENGINE_BLACK_HORIZON","BLACK_ENGINE_HDR_SCENE","BLACK_ENGINE_FRAME_GRAPH",
        "BLACK_ENGINE_VALIDATE_GPU_LOD","BLACK_ENGINE_DISABLE_GPU_TIMESTAMPS","BLACK_ENGINE_H36B_PLANETARY_DEMO",
        "BLACK_ENGINE_H36B_WEATHER_HDR","BLACK_ENGINE_H36B_FOG","BLACK_ENGINE_INJECT_DEVICE_LOSS_ONCE"})
        _putenv_s(flag,"0");
    _putenv_s("BLACK_ENGINE_CPU_PROFILE","1");_putenv_s("BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS","1");
    SetEnvironmentVariableA("BLACK_ENGINE_D3D12_OFFLINE_SHADERS","1");
    std::filesystem::create_directories("Testing/GeometryBenchmark");
    const std::string prefix=std::string("Testing/GeometryBenchmark/")+(vk?"vulkan":"d3d12")+(smoke?"_smoke":million?"_million":"_1080p")+(moving?"_moving":"")+
        (singleTrack.empty()?"":"_"+singleTrack+"_"+std::to_string(singlePolicy))+
        ((singleTrack=="many"&&std::getenv("BLACK_ENGINE_BENCHMARK_MANY_DRAWS"))?"_draws_"+std::string(std::getenv("BLACK_ENGINE_BENCHMARK_MANY_DRAWS")):"")+
        ((singleTrack=="many"&&std::getenv("BLACK_ENGINE_BENCHMARK_MESH_GRID"))?"_meshgrid_"+std::string(std::getenv("BLACK_ENGINE_BENCHMARK_MESH_GRID")):"")+
        ((singleTrack=="many"&&std::getenv("BLACK_ENGINE_BENCHMARK_MANY_SPACING"))?"_spacing_"+std::string(std::getenv("BLACK_ENGINE_BENCHMARK_MANY_SPACING")):"")+
        ((std::getenv("BLACK_ENGINE_BENCHMARK_MEASURED_FRAMES"))?"_frames_"+std::string(std::getenv("BLACK_ENGINE_BENCHMARK_MEASURED_FRAMES")):"")+
        ((moving&&std::getenv("BLACK_ENGINE_INCREMENTAL_GEOMETRY_REFIT")&&std::string(std::getenv("BLACK_ENGINE_INCREMENTAL_GEOMETRY_REFIT"))=="1")?"_refit":"")+
        ((moving&&std::getenv("BLACK_ENGINE_SPARSE_GEOMETRY_REFIT")&&std::string(std::getenv("BLACK_ENGINE_SPARSE_GEOMETRY_REFIT"))=="1")?"_sparse":"")+
        ((moving&&std::getenv("BLACK_ENGINE_ORDERED_GEOMETRY_REFIT")&&std::string(std::getenv("BLACK_ENGINE_ORDERED_GEOMETRY_REFIT"))=="1")?"_ordered":"");
    std::ofstream csv(prefix+".csv");
    csv<<"track,policy,source_triangles,entities,serial,cpu_render_ms,gpu_frame_ms,gpu_compute_ms,gpu_indirect_ms,scene_sync_ns,lod_ns,gpu_scene_build_ns,pre_command_ns,atlas_collect_ns,hzb_harvest_ns,main_command_ns,post_submit_ns,hzb_build_ns,direct_draws,indirect_draws,clusters,atlas_clusters,shared_geometry_bytes,buffer_update_bytes,gpu_visible_clusters,gpu_nodes,gpu_visible_nodes,gpu_visited_nodes,gpu_rejected_nodes,gpu_level_dispatches,refit_count,refit_clusters,refit_nodes,refit_upload_bytes,refit_wait_ns,refit_ranges,refit_ordered,shared_active,visible_instances,shared_bytes,expanded_bytes\n";
    auto unique=Cubes(smoke?48:million?300:96,smoke?48:million?300:96);Scene a;
    if(!a.Add(MeshInstance{unique}))return 1;
    const auto uniqueTriangles=unique->indices.size()/3;
    auto shared=Cubes(million?15:6,million?15:6);Scene b;
    const unsigned side=smoke?8:million?20:16;
    for(unsigned y=0;y<side;++y)for(unsigned x=0;x<side;++x){
        MeshInstance i{shared};i.world=math::Identity();
        i.world.at(3,0)=(float(x)-float(side-1)*.5f)*(million?25:10);
        i.world.at(3,1)=(float(y)-float(side-1)*.5f)*(million?25:10);
        if(!b.Add(i))return 1;
    }
    const auto sharedTriangles=shared->indices.size()/3*b.Size();
    // Independently owned mesh resources exercise genuine multi-draw scaling.
    // Override the default 20-resource scene for controlled scaling sweeps.
    unsigned manyCount=20;
    if(const char* value=std::getenv("BLACK_ENGINE_BENCHMARK_MANY_DRAWS")){
        char* end=nullptr;const auto parsed=std::strtoul(value,&end,10);
        if(!end||*end||parsed<1||parsed>512)return 1;
        manyCount=static_cast<unsigned>(parsed);
    }
    Scene many;
    unsigned meshGrid=1;
    if(const char* value=std::getenv("BLACK_ENGINE_BENCHMARK_MESH_GRID")){
        char* end=nullptr;const auto parsed=std::strtoul(value,&end,10);
        if(!end||*end||parsed<1||parsed>32)return 1;
        meshGrid=static_cast<unsigned>(parsed);
    }
    const unsigned grid=(manyCount+15u)/16u;
    float manySpacing=2.2f;
    if(const char* value=std::getenv("BLACK_ENGINE_BENCHMARK_MANY_SPACING")){
        char* end=nullptr;const float parsed=std::strtof(value,&end);
        if(!end||*end||!std::isfinite(parsed)||parsed<.5f||parsed>100.f)return 1;
        manySpacing=parsed;
    }
    const float cellSpacing=1.4f/float(meshGrid);
    const float cubeHalfExtent=.35f/float(meshGrid);
    for(unsigned i=0;i<manyCount;++i){
        auto mesh=Cubes(meshGrid,meshGrid,cellSpacing,cubeHalfExtent);
        MeshInstance item{mesh};item.world=math::Identity();
        item.world.at(3,0)=(float(i%16)-7.5f)*manySpacing;
        item.world.at(3,1)=(float(i/16)-float(grid-1)*.5f)*manySpacing;
        if(!many.Add(item))return 1;
    }
    const auto manyTriangles=std::size_t(12)*meshGrid*meshGrid*many.Size();
    std::vector<std::uint8_t> direct,culled,adaptive;
    for(auto track:{"unique","instances","many"}){
        Scene& s=std::string(track)=="unique"?a:std::string(track)=="instances"?b:many;
        const auto tris=std::string(track)=="unique"?uniqueTriangles:std::string(track)=="instances"?sharedTriangles:manyTriangles;
        if(!singleTrack.empty()){
            if(singleTrack!=track)continue;
            if(!Run(api,track,s,tris,unsigned(singlePolicy),w,h,csv,direct,moving))return 1;
            std::ofstream raw(prefix+".rgba",std::ios::binary);
            raw.write(reinterpret_cast<const char*>(direct.data()),static_cast<std::streamsize>(direct.size()));
            if(!raw)return 1;
            continue;
        }
        if(!Run(api,track,s,tris,0,w,h,csv,direct)||!Run(api,track,s,tris,1,w,h,csv,culled)||
           !Run(api,track,s,tris,2,w,h,csv,adaptive))return 1;
        const bool same=direct==culled&&direct==adaptive;
        std::cout<<"BEP003 pixel equality "<<track<<'='<<same<<"\n";
        if(!same)return 1;
    }
    return 0;
}
