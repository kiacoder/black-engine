// Isolated native Vulkan traversal replay, not the live renderer.
#include "shaders/black_bvg_queue_replay_sources.h"
#include "black_horizon_gi_world_field.h"
#include "black_horizon_bvg_boundary_field.h"
#include "rhi/rhi_device.h"
#include "rhi_test_common.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <fstream>
#include <iostream>
#include <numeric>
#include <vector>
using namespace black::rhi;
using namespace black::horizon;
using Words=std::vector<unsigned>;
int main(int argc,char** argv){
    if(argc!=2)return 2;
    std::cout<<std::unitbuf;
    std::ifstream in(argv[1],std::ios::binary);
    unsigned h[4]{};
    if(!in.read(reinterpret_cast<char*>(h),16)||h[0]!=0x42515231u||h[1]<16||h[1]>21000000||h[2]<8||h[2]>4194304||!h[3]||h[3]>2073600)return 2;
    Words field(h[1]),ref(h[2]),recv(size_t(h[3])*8),queue(h[3]),row(h[3]);
    for(auto* a:{&field,&ref,&recv,&queue})
        if(!in.read(reinterpret_cast<char*>(a->data()),a->size()*4))return 2;
    if(in.peek()!=EOF||!ValidateGiWorldFieldV1(field)||!ValidateBvgFallbackRefinementV1(field,ref))return 2;
    std::iota(row.begin(),row.end(),0u);
    auto check=queue;std::sort(check.begin(),check.end());if(check!=row)return 2;
    for(size_t i=0;i<recv.size();i+=8){
        double n=0;
        for(unsigned j=0;j<8;++j){float v=std::bit_cast<float>(recv[i+j]);if(!std::isfinite(v))return 2;if(j>=4&&j<7)n+=double(v)*v;}
        if(n<.0001)return 2;
    }
    const unsigned base=unsigned(field.size());
    field.insert(field.end(),ref.begin(),ref.end());field.push_back(base);
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackBvgQueueReplay");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    DeviceDesc dd{};dd.nativeWindow=hwnd;dd.surfaceWidth=64;dd.surfaceHeight=64;dd.vsync=false;dd.gpuHint="nvidia";
    std::string err;auto dev=CreateDevice(Api::Vulkan,dd,err);
    if(!dev||!dev->SupportsCompute()||!dev->SupportsGpuTimestamps()){std::cerr<<err;return 1;}
    std::cout<<"adapter="<<dev->AdapterName()<<" receivers="<<h[3]<<"\n";
    const auto* src=black::horizon::shaders::kBvgQueueReplayGlsl;
    auto sh=dev->CreateShader(ShaderStage::Compute,src,std::strlen(src),"main","comp");
    const ComputeStorageBindingDesc bindings[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},{2,StorageBufferAccess::ReadOnly},{3,StorageBufferAccess::ReadWrite}};
    auto pipe=sh?dev->CreateComputePipeline({sh,bindings,4}):ComputePipelineHandle{};
    if(!pipe){std::cerr<<dev->LastError();return 1;}
    const auto ro=std::uint16_t(BufferUsage::StorageReadOnly)|std::uint16_t(BufferUsage::CopyDestination);
    const auto rw=std::uint16_t(BufferUsage::Storage)|std::uint16_t(BufferUsage::CopySource)|std::uint16_t(BufferUsage::CopyDestination);
    auto make=[&](size_t bytes,std::uint16_t usage,MemoryResidency residency,const void* data=nullptr){
        BufferDesc b{};b.sizeBytes=bytes;b.usage=usage;b.residency=residency;b.initialData=data;return dev->CreateBuffer(b);
    };
    const size_t fb=field.size()*4,rb=recv.size()*4,qb=queue.size()*4,ob=queue.size()*16;
    Words seed(queue.size()*4,0xffffffffu);
    auto f=make(fb,ro,MemoryResidency::DeviceLocal,field.data()),r=make(rb,ro,MemoryResidency::DeviceLocal,recv.data());
    auto q0=make(qb,ro,MemoryResidency::DeviceLocal,row.data()),q1=make(qb,ro,MemoryResidency::DeviceLocal,queue.data());
    auto out0=make(ob,rw,MemoryResidency::DeviceLocal,seed.data()),out1=make(ob,rw,MemoryResidency::DeviceLocal,seed.data());
    auto read=make(ob,std::uint16_t(BufferUsage::CopyDestination),MemoryResidency::Readback);
    if(!f||!r||!q0||!q1||!out0||!out1||!read){std::cerr<<dev->LastError();return 1;}
    auto run=[&](bool sorted,Words& result,double& ms){
        auto q=sorted?q1:q0,out=sorted?out1:out0;auto cmd=dev->BeginCommandList();if(!cmd)return false;
        bool ok=dev->TransitionBuffer(cmd,f,BufferState::StorageRead)&&dev->TransitionBuffer(cmd,r,BufferState::StorageRead)&&
            dev->TransitionBuffer(cmd,q,BufferState::StorageRead)&&dev->TransitionBuffer(cmd,out,BufferState::StorageReadWrite)&&
            dev->BindComputePipeline(cmd,pipe)&&dev->BindStorageBuffer(cmd,0,f,0,fb)&&dev->BindStorageBuffer(cmd,1,r,0,rb)&&
            dev->BindStorageBuffer(cmd,2,q,0,qb)&&dev->BindStorageBuffer(cmd,3,out,0,ob)&&
            dev->BeginGpuTimestamp(cmd,GpuTimestampScope::Compute)&&dev->Dispatch(cmd,(h[3]+31)/32,1,1)&&
            dev->EndGpuTimestamp(cmd,GpuTimestampScope::Compute)&&dev->TransitionBuffer(cmd,out,BufferState::CopySource)&&
            dev->TransitionBuffer(cmd,read,BufferState::CopyDestination)&&dev->CopyBuffer(cmd,out,0,read,0,ob)&&dev->TransitionBuffer(cmd,read,BufferState::HostRead);
        dev->EndCommandList(cmd);if(!ok){std::cerr<<dev->LastError();return false;}
        auto fence=dev->Submit(cmd);if(!fence||!dev->WaitForValue(fence))return false;
        GpuTimestampResult ts[32];ms=0;
        for(unsigned i=0,n=unsigned(dev->CollectGpuTimestamps(ts,32));i<n;++i)
            if(ts[i].submissionSerial==fence&&ts[i].scope==GpuTimestampScope::Compute)ms=ts[i].durationNanoseconds/1.e6;
        result.resize(seed.size());return ms>0&&dev->ReadBuffer(read,0,result.data(),ob);
    };
    Words baseline,actual;double ms=0;std::vector<double> a,b;
    if(!run(false,baseline,ms)||!run(true,actual,ms)||baseline!=actual)return 1;
    unsigned long long nodes=0,triangles=0,calls=0;
    for(size_t i=0;i<baseline.size();i+=4){
        if(baseline[i]>8192||baseline[i+1]>8192||baseline[i+2]>65535||baseline[i+3]>8)return 1;
        nodes+=baseline[i];triangles+=baseline[i+1];calls+=baseline[i+3];
    }
    if(!nodes||!calls)return 1;
    for(unsigned j=0;j<12;++j){
        for(unsigned k=0;k<2;++k){
            bool sorted=((j+k)%2)!=0;
            if(!run(sorted,actual,ms)||actual!=baseline)return 1;
            (sorted?b:a).push_back(ms);
        }
    }
    std::cout<<"row_ms=";for(double v:a)std::cout<<v<<",";std::cout<<"\nsorted_ms=";for(double v:b)std::cout<<v<<",";
    std::sort(a.begin(),a.end());std::sort(b.begin(),b.end());
    std::cout<<"\nPASS exact_words="<<baseline.size()<<" nodes="<<nodes<<" triangles="<<triangles<<" calls="<<calls
             <<" row_median_ms="<<(a[5]+a[6])/2<<" sorted_median_ms="<<(b[5]+b[6])/2<<"\n";
    return 0;
}
