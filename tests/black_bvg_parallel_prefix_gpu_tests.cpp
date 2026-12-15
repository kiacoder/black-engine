// Native GPU parallel prefix versus independent CPU exclusive-scan oracle.
#include "black_bvg_live_queue.h"
#include "rhi_test_common.h"
#include <iostream>
#include <vector>
#include <random>
#include <numeric>
using namespace black::rhi;
int main(){
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackBvgPrefix");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    DeviceDesc dd{};dd.nativeWindow=hwnd;dd.surfaceWidth=64;dd.surfaceHeight=64;dd.vsync=false;dd.gpuHint="nvidia";
    std::string err;auto dev=CreateDevice(Api::Vulkan,dd,err);
    if(!dev||!dev->SupportsCompute()){std::cerr<<err;return 1;}
    auto fail=[&](const char* msg){std::cerr<<msg<<" "<<dev->LastError()<<"\n";return 1;};
    using A=StorageBufferAccess;using S=BufferState;
    auto sh=dev->CreateShader(ShaderStage::Compute,bvg_live::parallelPrefixSource,std::strlen(bvg_live::parallelPrefixSource),"main","comp");
    ComputeStorageBindingDesc b[]={{0,A::ReadWrite},{1,A::ReadWrite},{2,A::ReadWrite}};
    auto pipe=sh?dev->CreateComputePipeline({sh,b,3}):ComputePipelineHandle{};if(!pipe)return fail("pipeline");
    constexpr unsigned count=2304,capacity=518400;
    constexpr auto rw=uint16_t(BufferUsage::Storage)|uint16_t(BufferUsage::CopySource);
    auto make=[&](uint64_t size,uint16_t usage,MemoryResidency res,const void* initial=nullptr){
        BufferDesc d{};d.sizeBytes=size;d.usage=usage;d.residency=res;d.initialData=initial;return dev->CreateBuffer(d);
    };
    auto hRead=make(count*4,uint16_t(BufferUsage::CopyDestination),MemoryResidency::Readback);
    auto iRead=make(8,uint16_t(BufferUsage::CopyDestination),MemoryResidency::Readback);
    auto aRead=make(12,uint16_t(BufferUsage::CopyDestination),MemoryResidency::Readback);
    auto ids=make((capacity+2ull)*4,rw,MemoryResidency::DeviceLocal);
    auto args=make(12,rw|uint16_t(BufferUsage::IndirectArgs),MemoryResidency::DeviceLocal);
    if(!hRead||!iRead||!aRead||!ids||!args)return fail("resources");
    std::mt19937 rng(390040u);unsigned cases=0;
    for(unsigned test=0;test<48;++test){
        std::vector<unsigned> input(count),expected(count),actual(count);
        if(test==1)input.front()=1;
        else if(test==2)input.back()=capacity;
        else if(test==3)input.back()=capacity+1;
        else if(test==4){input[8]=capacity-1;input[9]=1;}
        else if(test==5){input[8]=capacity;input[9]=1;}
        else if(test==6)for(auto& x:input)x=900;
        else if(test>=7)for(auto& x:input)x=(rng()%4==0)?rng()%2000:0;
        std::exclusive_scan(input.begin(),input.end(),expected.begin(),0u);
        unsigned total=std::accumulate(input.begin(),input.end(),0u),accepted=total<=capacity?total:0;
        auto hist=make(count*4,rw,MemoryResidency::DeviceLocal,input.data());if(!hist)return fail("hist");
        auto cmd=dev->BeginCommandList();if(!cmd)return fail("begin");
        auto copy=[&](BufferHandle src,BufferHandle dst,uint64_t size){return dev->TransitionBuffer(cmd,src,S::CopySource)&&dev->TransitionBuffer(cmd,dst,S::CopyDestination)&&dev->CopyBuffer(cmd,src,0,dst,0,size)&&dev->TransitionBuffer(cmd,dst,S::HostRead);};
        bool ok=dev->TransitionBuffer(cmd,hist,S::StorageReadWrite)&&dev->TransitionBuffer(cmd,ids,S::StorageReadWrite)&&dev->TransitionBuffer(cmd,args,S::StorageReadWrite)&&dev->BindComputePipeline(cmd,pipe)&&dev->BindStorageBuffer(cmd,0,hist,0,count*4)&&dev->BindStorageBuffer(cmd,1,ids,0,(capacity+2ull)*4)&&dev->BindStorageBuffer(cmd,2,args,0,12)&&dev->Dispatch(cmd,1,1,1)&&copy(hist,hRead,count*4)&&copy(ids,iRead,8)&&copy(args,aRead,12);
        dev->EndCommandList(cmd);if(!ok)return fail("record");
        const auto fence=dev->Submit(cmd);if(!fence||!dev->WaitForValue(fence))return fail("fence");
        unsigned head[2]{},indirect[3]{};
        if(!dev->ReadBuffer(hRead,0,actual.data(),count*4)||!dev->ReadBuffer(iRead,0,head,8)||!dev->ReadBuffer(aRead,0,indirect,12))return fail("readback");
        if(actual!=expected||head[0]!=accepted||head[1]!=total||indirect[0]!=(accepted+31)/32||indirect[1]!=1||indirect[2]!=1)return fail("scan mismatch");
        dev->Destroy(hist);++cases;
    }
    std::cout<<"PASS native parallel exclusive prefix: "<<cases<<" cases, "<<cases*count<<" offsets, exact-capacity and overflow args verified\n";
    return 0;
}
