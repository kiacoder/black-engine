#include "black_horizon_gi_reference.h"
#include "shaders/black_horizon_gi_trace_sources.h"
#include "rhi/rhi_device.h"
#include "rhi_test_common.h"
#include <bit>
#include <cmath>
#include <cstring>
#include <iostream>
#include <random>
#include <vector>
using namespace black::horizon;
using namespace black::rhi;
using Words=std::vector<std::uint32_t>;
static unsigned bits(float v){return std::bit_cast<unsigned>(v);}
static float real(unsigned v){return std::bit_cast<float>(v);}
static bool run(IDevice& dev,ComputePipelineHandle pipeline){
    std::vector<GiTriangleV1> triangles;
    std::mt19937 rng(7604);
    auto rnd=[&](float lo,float hi){return std::uniform_real_distribution<float>(lo,hi)(rng);};
    // Separated triangles at arbitrary orientations, FP32 inputs exact on CPU.
    while(triangles.size()<1024){
        GiTriangleV1 t;
        for(unsigned a=0;a<3;++a){float x=rnd(-20,20);t.a[a]=x;t.b[a]=float(x+rnd(-1,1));t.c[a]=float(x+rnd(-1,1));}
        const auto a=t.b,b=t.c,c=t.a;
        const double x=(a[1]-c[1])*(b[2]-c[2])-(a[2]-c[2])*(b[1]-c[1]);
        const double y=(a[2]-c[2])*(b[0]-c[0])-(a[0]-c[0])*(b[2]-c[2]);
        const double z=(a[0]-c[0])*(b[1]-c[1])-(a[1]-c[1])*(b[0]-c[0]);
        if(x*x+y*y+z*z>.01)triangles.push_back(t);
    }
    // Isolated exact duplicate hits, away from randomized geometry.
    triangles.push_back({{100,1,0},{102,1,0},{100,1,2},{},{}});
    triangles.push_back(triangles.back());
    GiBvhV1 bvh;if(!bvh.Build(triangles))return false;
    Words scene;if(!bvh.PackGpuTraceV1(scene))return false;
    if(scene[0]!=bvh.NodeCount()||scene[1]!=triangles.size()||scene[2]!=4+12*scene[0]||scene.size()!=scene[2]+12*scene[1])return false;
    for(unsigned i=0;i<scene[0];++i){unsigned p=4+i*12;if(scene[p+8]<=i||scene[p+8]>scene[0])return false;}
    const unsigned count=8197;
    std::vector<GiRayV1> rayList;
    Words rays{count,8192,8192,0};
    for(unsigned i=0;i<count;++i){
        GiRayV1 r;
        for(unsigned a=0;a<3;++a){r.origin[a]=rnd(-24,24);r.direction[a]=rnd(-1,1);}
        if(i%2==0){const auto& t=triangles[i%1024];for(unsigned a=0;a<3;++a)r.direction[a]=float((t.a[a]+t.b[a]+t.c[a])/3-r.origin[a]);}
        r.minT=.001f;r.maxT=100;
        if(i%11==0)r.skip=i%1024;
        if(i%13==0)r.maxT=.5f;
        if(i<5){
            r={{100.5,0,.5},{0,1,0},.001f,2,UINT32_MAX};
            if(i==1)r.skip=1024;if(i==2)r.maxT=1;if(i==3)r.minT=1;if(i==4)r.direction={0,-1,0};
        }
        rayList.push_back(r);
        for(double x:r.origin)rays.push_back(bits(float(x)));rays.push_back(bits(float(r.minT)));
        for(double x:r.direction)rays.push_back(bits(float(x)));rays.push_back(bits(float(r.maxT)));
        rays.push_back(r.skip);rays.insert(rays.end(),3,0);
    }
    const auto ro=std::uint16_t(BufferUsage::StorageReadOnly)|std::uint16_t(BufferUsage::CopyDestination);
    const auto rw=std::uint16_t(BufferUsage::Storage)|std::uint16_t(BufferUsage::CopySource);
    auto make=[&](std::uint64_t bytes,std::uint16_t usage,MemoryResidency residency,const void* data=nullptr){
        BufferDesc b{};b.sizeBytes=bytes;b.usage=usage;b.residency=residency;b.initialData=data;return dev.CreateBuffer(b);
    };
    const auto bytes=std::uint64_t(count)*32;
    auto sb=make(scene.size()*4,ro,MemoryResidency::DeviceLocal,scene.data());
    auto rb=make(rays.size()*4,ro,MemoryResidency::DeviceLocal,rays.data());
    auto ob=make(bytes,rw,MemoryResidency::DeviceLocal);
    auto read=make(bytes,std::uint16_t(BufferUsage::CopyDestination),MemoryResidency::Readback);
    if(!sb||!rb||!ob||!read){std::cerr<<dev.LastError();return false;}
    auto dispatch=[&](BufferHandle input,Words& out,double& ms){
        auto cmd=dev.BeginCommandList();if(!cmd)return false;
        bool ok=dev.TransitionBuffer(cmd,sb,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,input,BufferState::StorageRead)&&
            dev.TransitionBuffer(cmd,ob,BufferState::StorageReadWrite)&&dev.BindComputePipeline(cmd,pipeline)&&
            dev.BindStorageBuffer(cmd,0,sb,0,scene.size()*4)&&dev.BindStorageBuffer(cmd,1,input,0,rays.size()*4)&&
            dev.BindStorageBuffer(cmd,2,ob,0,bytes)&&dev.BeginGpuTimestamp(cmd,GpuTimestampScope::Compute)&&
            dev.Dispatch(cmd,(count+63)/64,1,1)&&dev.EndGpuTimestamp(cmd,GpuTimestampScope::Compute)&&
            dev.TransitionBuffer(cmd,ob,BufferState::CopySource)&&dev.TransitionBuffer(cmd,read,BufferState::CopyDestination)&&
            dev.CopyBuffer(cmd,ob,0,read,0,bytes)&&dev.TransitionBuffer(cmd,read,BufferState::HostRead);
        dev.EndCommandList(cmd);if(!ok){std::cerr<<dev.LastError();return false;}
        auto fence=dev.Submit(cmd);if(!fence||!dev.WaitForValue(fence))return false;
        GpuTimestampResult times[32];ms=0;
        for(unsigned i=0,n=unsigned(dev.CollectGpuTimestamps(times,32));i<n;++i)if(times[i].submissionSerial==fence&&times[i].scope==GpuTimestampScope::Compute)ms=times[i].durationNanoseconds/1.e6;
        out.resize(count*8);return ms>0&&dev.ReadBuffer(read,0,out.data(),bytes);
    };
    Words out,again;double ms=0,replayMs=0;
    if(!dispatch(rb,out,ms)||!dispatch(rb,again,replayMs)||again!=out)return false;
    unsigned errors=0,hits=0;double maxError=0;std::uint64_t nodes=0,tests=0;
    for(unsigned i=0;i<count;++i){
        GiRayHitV1 expected;GiRayWorkV1 work{};
        if(!bvh.Trace(rayList[i],100000,100000,work,expected))return false;
        const auto p=i*8;const double err=std::abs(real(out[p+1])-expected.distance);
        if(err>maxError)maxError=err;
        if(out[p]!=expected.triangle||out[p+4]!=0||!std::isfinite(err)||err>2e-4*(std::max)(1.0,expected.distance)){
            if(errors<8)std::cerr<<"ray "<<i<<" GPU "<<out[p]<<" CPU "<<expected.triangle<<" error "<<err<<" status "<<out[p+4]<<"\n";
            ++errors;
        }
        if(out[p]!=UINT32_MAX)++hits;nodes+=out[p+2];tests+=out[p+3];
    }
    // Exhausted work must return explicit invalid status, never a partial hit.
    rays[1]=0;auto limited=make(rays.size()*4,ro,MemoryResidency::DeviceLocal,rays.data());
    Words stopped;double unused=0;
    if(!limited||!dispatch(limited,stopped,unused))return false;
    for(unsigned i=0;i<count;++i)if(stopped[i*8]!=UINT32_MAX||stopped[i*8+4]!=1)++errors;
    dev.Destroy(limited);
    rays[1]=8192;rays[2]=0;limited=make(rays.size()*4,ro,MemoryResidency::DeviceLocal,rays.data());
    if(!limited||!dispatch(limited,stopped,unused))return false;
    unsigned limitedRays=0;
    for(unsigned i=0;i<count;++i){
        const auto p=i*8;if(out[p+3]){++limitedRays;if(stopped[p]!=UINT32_MAX||stopped[p+4]!=2)++errors;}
        else if(stopped[p+4]!=0||stopped[p]!=UINT32_MAX)++errors;
    }
    dev.Destroy(limited);
    for(auto b:{sb,rb,ob,read})dev.Destroy(b);
    std::cout<<"GI004 rays="<<count<<" hits="<<hits<<" nodes="<<nodes<<" triangles="<<tests<<" packed_bytes="<<scene.size()*4
        <<" max_distance_error="<<maxError<<" gpu_ms="<<ms<<" replay_ms="<<replayMs<<" node_budget_cases="<<count
        <<" triangle_budget_cases="<<limitedRays<<" replay_exact=1 errors="<<errors<<"\n";
    return errors==0;
}
int main(int argc,char** argv){
    std::cout<<std::unitbuf;
    bool vk=argc>1&&std::string(argv[1])=="vulkan";
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackGiTrace");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    DeviceDesc dd{};dd.nativeWindow=hwnd;dd.surfaceWidth=64;dd.surfaceHeight=64;dd.vsync=false;dd.gpuHint="nvidia";
    std::string error;auto device=CreateDevice(vk?Api::Vulkan:Api::Direct3D,dd,error);
    if(!device||!device->SupportsCompute()||!device->SupportsGpuTimestamps()){std::cerr<<error;return 1;}
    std::cout<<"GI004 adapter "<<device->AdapterName()<<"\n";
    const char* src=vk?shaders::kGiTraceComputeGlsl:shaders::kGiTraceComputeHlsl;
    auto sh=device->CreateShader(ShaderStage::Compute,src,std::strlen(src),"main",vk?"comp":"cs_5_0");
    const ComputeStorageBindingDesc bindings[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},{2,StorageBufferAccess::ReadWrite}};
    auto p=device->CreateComputePipeline({sh,bindings,3});
    if(!sh||!p){std::cerr<<device->LastError();return 1;}
    bool ok=run(*device,p);device->Destroy(p);device->Destroy(sh);return ok?0:1;
}
