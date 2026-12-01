// Trusted snapshot bake and chart-free world field export.
#include "black_horizon_gi_world_field.h"
#include "shaders/black_horizon_gi_two_bounce_sources.h"
#include "rhi/rhi_device.h"
#include "rhi_test_common.h"
#include <fstream>
#include <iostream>
#include <cstring>
#include <chrono>
using namespace black::horizon;
using namespace black::rhi;
using Words=std::vector<unsigned>;
static bool run(IDevice& dev,const char* path,const char* charts,const char* output){
    auto read=[](const char* path,Words& v){
        std::ifstream f(path,std::ios::binary|std::ios::ate);if(!f)return false;
        const auto n=static_cast<std::streamoff>(f.tellg());if(n<=0||n>128ll*1024*1024||n%4)return false;
        v.resize(size_t(n/4));f.seekg(0);return bool(f.read(reinterpret_cast<char*>(v.data()),n));
    };
    Words snapshot,table;GiRegionLayoutV1 layout;
    if(!read(path,snapshot)||!read(charts,table)||!InspectGiRegionV1(snapshot,table,layout)){
        std::cerr<<"world source invalid: snapshot/charts/read/inspect"<<std::endl;return false;}
    auto scene=std::span<const unsigned>(snapshot).subspan(4,snapshot[1]);
    auto params=std::span<const unsigned>(snapshot).subspan(4+snapshot[1],snapshot[2]);
    Words energy;
    for(unsigned i=0;i<params[4];++i)for(unsigned j=0;j<7;++j)energy.push_back(params[params[6]+i*8+j]);
    if(energy.empty())energy.resize(7);
    const auto ro=std::uint16_t(BufferUsage::StorageReadOnly)|std::uint16_t(BufferUsage::CopyDestination);
    auto make=[&](std::uint64_t size,std::uint16_t usage,const void* initial=nullptr,MemoryResidency residency=MemoryResidency::DeviceLocal){
        BufferDesc d{};d.sizeBytes=size;d.usage=usage;d.initialData=initial;d.residency=residency;return dev.CreateBuffer(d);
    };
    const bool vk=dev.Api()==Api::Vulkan;
    const char* src=vk?shaders::kGiWorldTwoBounceTransportGlsl:shaders::kGiWorldTwoBounceTransportHlsl;
    auto sh=dev.CreateShader(ShaderStage::Compute,src,std::strlen(src),"main",vk?"comp":"cs_5_0");
    const ComputeStorageBindingDesc bindings[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},{2,StorageBufferAccess::ReadWrite},{3,StorageBufferAccess::ReadOnly},{4,StorageBufferAccess::ReadOnly}};
    auto pipeline=sh?dev.CreateComputePipeline({sh,bindings,5}):ComputePipelineHandle{};
    if(sh)dev.Destroy(sh);
    const auto bytes=64ull*params[0];
    auto sb=make(scene.size_bytes(),ro,scene.data()),pb=make(params.size_bytes(),ro,params.data()),eb=make(energy.size()*4ull,ro,energy.data());
    auto lb=make(bytes,std::uint16_t(BufferUsage::Storage)|std::uint16_t(BufferUsage::CopySource));
    auto rb=make(bytes,std::uint16_t(BufferUsage::CopyDestination),nullptr,MemoryResidency::Readback);
    if(!pipeline||!sb||!pb||!eb||!lb||!rb){
        std::cerr<<"world bake resource creation failed: "<<dev.LastError()<<std::endl;return false;}
    double gpuMs=0;
    for(unsigned i=0;i<params[0];i+=64){
        unsigned range[]={i,(std::min)(64u,params[0]-i),0,0};
        auto cb=make(sizeof(range),ro,range);
        auto cmd=dev.BeginCommandList();if(!cb||!cmd){std::cerr<<"world bake command allocation failed"<<std::endl;return false;}
        bool ok=dev.TransitionBuffer(cmd,sb,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,pb,BufferState::StorageRead)&&
            dev.TransitionBuffer(cmd,eb,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,cb,BufferState::StorageRead)&&
            dev.TransitionBuffer(cmd,lb,BufferState::StorageReadWrite)&&dev.BindComputePipeline(cmd,pipeline)&&
            dev.BindStorageBuffer(cmd,0,sb,0,scene.size_bytes())&&dev.BindStorageBuffer(cmd,1,pb,0,params.size_bytes())&&
            dev.BindStorageBuffer(cmd,2,lb,0,bytes)&&dev.BindStorageBuffer(cmd,3,cb,0,sizeof(range))&&
            dev.BindStorageBuffer(cmd,4,eb,0,energy.size()*4ull)&&dev.BeginGpuTimestamp(cmd,GpuTimestampScope::Compute)&&
            dev.Dispatch(cmd,range[1],1,1)&&dev.EndGpuTimestamp(cmd,GpuTimestampScope::Compute);
        if(i+range[1]==params[0])ok=ok&&dev.TransitionBuffer(cmd,lb,BufferState::CopySource)&&dev.TransitionBuffer(cmd,rb,BufferState::CopyDestination)&&dev.CopyBuffer(cmd,lb,0,rb,0,bytes)&&dev.TransitionBuffer(cmd,rb,BufferState::HostRead);
        dev.EndCommandList(cmd);if(!ok){std::cerr<<"world bake dispatch/transition failed: "<<dev.LastError()<<std::endl;return false;}
        auto f=dev.Submit(cmd);if(!f||!dev.WaitForValue(f)){std::cerr<<"world bake submit/wait failed: "<<dev.LastError()<<std::endl;return false;}
        GpuTimestampResult times[32];for(unsigned j=0,n=unsigned(dev.CollectGpuTimestamps(times,32));j<n;++j)
            if(times[j].submissionSerial==f&&times[j].scope==GpuTimestampScope::Compute)gpuMs+=times[j].durationNanoseconds/1e6;
        dev.Destroy(cb);
    }
    Words lobes(bytes/4),field;GiWorldFieldStatsV1 stats;
    if(!dev.ReadBuffer(rb,0,lobes.data(),bytes)){std::cerr<<"world bake readback failed: "<<dev.LastError()<<std::endl;return false;}
    auto start=std::chrono::steady_clock::now();
    std::cerr<<"world packing start probes="<<layout.probes<<" bvh_words="<<scene.size()<<" lobe_words="<<lobes.size()<<std::endl;
    if(!PackGiWorldFieldV2(snapshot,lobes,field,stats)){std::cerr<<"world packing failed"<<std::endl;return false;}
    std::cerr<<"world packing complete words="<<field.size()<<" clear_blocked="<<stats.certified<<" blocked="<<stats.blocked<<std::endl;
    const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    if(!ValidateGiWorldFieldV1(field)){std::cerr<<"world field post-pack validation failed size="<<field.size()<<std::endl;return false;}
    auto invalid=field;invalid[15]=0;if(ValidateGiWorldFieldV1(invalid))return false;
    invalid=field;invalid.back()=65536;if(ValidateGiWorldFieldV1(invalid))return false;
    std::ofstream file(output,std::ios::binary);
    if(!file.write(reinterpret_cast<const char*>(field.data()),field.size()*4ull)){std::cerr<<"world field write failed: "<<output<<std::endl;return false;}
    for(auto b:{sb,pb,eb,lb,rb})dev.Destroy(b);dev.Destroy(pipeline);
    std::cout<<"GI world probes="<<layout.probes<<" lobes="<<layout.lobes<<" bytes="<<field.size()*4ull
        <<" certified="<<stats.certified<<"/"<<stats.total<<" blocked="<<stats.blocked<<" nodes="<<stats.nodeTests<<" pack_ms="<<ms<<" bake_gpu_ms="<<gpuMs<<std::endl;
    return true;
}
int main(int argc,char** argv){
    if(argc!=5)return 2;
    HWND hwnd=rhi_test::CreateHiddenWindow(L"Black GI world field");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    DeviceDesc dd{};dd.nativeWindow=hwnd;dd.surfaceWidth=64;dd.surfaceHeight=64;dd.vsync=false;dd.gpuHint="nvidia";
    std::string err;auto dev=CreateDevice(std::string(argv[1])=="vulkan"?Api::Vulkan:Api::Direct3D,dd,err);
    if(!dev||!run(*dev,argv[2],argv[3],argv[4])){std::cerr<<(dev?dev->LastError():err)<<std::endl;return 1;}return 0;
}
