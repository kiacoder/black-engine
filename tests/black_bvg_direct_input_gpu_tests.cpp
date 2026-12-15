// Vulkan direct receiver ABI, negative bindings, and empty queue regression.
#include "black_bvg_live_queue.h"
#include "rhi_test_common.h"
#include <iostream>
#include <vector>
#include <algorithm>
using namespace black::rhi;
int main(){
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackBvgDirectInput");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    DeviceDesc dd{};dd.nativeWindow=hwnd;dd.surfaceWidth=64;dd.surfaceHeight=64;dd.vsync=false;dd.gpuHint="nvidia";
    std::string err;auto dev=CreateDevice(Api::Vulkan,dd,err);
    if(!dev||!dev->SupportsComputeSampledTexture2D()||!dev->SupportsIndirectDispatch()){std::cerr<<err;return 1;}
    auto fail=[&](const char* msg){std::cerr<<msg<<" "<<dev->LastError()<<"\n";return 1;};
    bvg_live::Queue q;if(!q.Init(*dev,16,16,false,true))return fail("init");
    auto make=[&](uint64_t size,uint16_t usage,MemoryResidency res){
        BufferDesc d{};d.sizeBytes=size;d.usage=usage;d.residency=res;return dev->CreateBuffer(d);
    };
    auto field=make(64,uint16_t(BufferUsage::StorageReadOnly),MemoryResidency::DeviceLocal);
    auto read=make(q.result.size,uint16_t(BufferUsage::CopyDestination),MemoryResidency::Readback);
    auto idsRead=make(q.ids.size,uint16_t(BufferUsage::CopyDestination),MemoryResidency::Readback);
    auto argsRead=make(12,uint16_t(BufferUsage::CopyDestination),MemoryResidency::Readback);
    TextureDesc td{};td.width=16;td.height=16;td.format=TextureFormat::RGBA32_Float;
    td.usage=uint16_t(TextureUsage::RenderTarget)|uint16_t(TextureUsage::Sampled);
    auto pos=dev->CreateTexture(td),norm=dev->CreateTexture(td);
    td.format=TextureFormat::Depth32_Float;td.usage=uint16_t(TextureUsage::DepthStencil)|uint16_t(TextureUsage::Sampled);
    auto depth=dev->CreateTexture(td);
    if(!field||!read||!idsRead||!argsRead||!pos||!norm||!depth)return fail("resources");
    using A=StorageBufferAccess;
    auto sh=dev->CreateShader(ShaderStage::Compute,bvg_live::directClassifySource,std::strlen(bvg_live::directClassifySource),"main","comp");
    if(!sh)return fail("shader");
    ComputeStorageBindingDesc b[]={{0,A::ReadOnly},{1,A::ReadOnly,true},{2,A::ReadOnly,true},{3,A::ReadWrite},{4,A::ReadWrite},{5,A::ReadWrite}};
    b[1].access=A::ReadWrite;if(dev->CreateComputePipeline({sh,b,6}))return fail("writable image accepted");
    b[1].access=A::ReadOnly;b[2].binding=1;if(dev->CreateComputePipeline({sh,b,6}))return fail("duplicate binding accepted");
    b[2].binding=2;auto pipe=dev->CreateComputePipeline({sh,b,6});if(!pipe)return fail("valid pipeline");
    auto cmd=dev->BeginCommandList();if(!cmd||!dev->BindComputePipeline(cmd,pipe))return fail("command");
    if(dev->BindComputeSampledTexture2D(cmd,1,pos))return fail("undefined image accepted");
    if(!dev->TransitionBuffer(cmd,field,BufferState::StorageRead)||dev->BindStorageBuffer(cmd,1,field,0,64))return fail("buffer in image binding");
    if(!dev->TransitionTexture(cmd,pos,TextureState::ColorAttachment)||!dev->TransitionTexture(cmd,norm,TextureState::ColorAttachment)||!dev->TransitionTexture(cmd,depth,TextureState::DepthAttachment))return fail("attachment transitions");
    const TextureHandle colors[]={pos,norm};const float clear[2][4]={};
    if(!dev->BeginTextureMrtPassV1(cmd,colors,2,depth,clear))return fail("clear");
    dev->EndRenderPass(cmd);
    if(!dev->TransitionTexture(cmd,pos,TextureState::ShaderRead)||!dev->TransitionTexture(cmd,norm,TextureState::ShaderRead))return fail("read transitions");
    if(dev->BindComputeSampledTexture2D(cmd,0,pos)||!dev->BindComputeSampledTexture2D(cmd,1,pos)||dev->Dispatch(cmd,1,1,1))return fail("binding/dispatch validation");
    if(!q.Record(*dev,cmd,{field,64},pos,norm,256))return fail("empty queue record");
    auto copy=[&](bvg_live::Queue::B src,BufferHandle dst){return dev->TransitionBuffer(cmd,src.h,BufferState::CopySource)&&dev->TransitionBuffer(cmd,dst,BufferState::CopyDestination)&&dev->CopyBuffer(cmd,src.h,0,dst,0,src.size)&&dev->TransitionBuffer(cmd,dst,BufferState::HostRead);};
    if(!copy(q.result,read)||!copy(q.ids,idsRead)||!copy(q.args,argsRead))return fail("readback copy");
    dev->EndCommandList(cmd);const auto fence=dev->Submit(cmd);if(!fence||!dev->WaitForValue(fence))return fail("fence");
    std::vector<unsigned> results(q.result.size/4);unsigned ids[2]{99,99},args[3]{99,99,99};
    if(!dev->ReadBuffer(read,0,results.data(),q.result.size)||!dev->ReadBuffer(idsRead,0,ids,8)||!dev->ReadBuffer(argsRead,0,args,12))return fail("readback");
    // Sparse record pool is intentionally uninitialized; only pixel map must be zero.
    if(ids[0]||ids[1]||args[0]||args[1]!=1||args[2]!=1||std::any_of(results.begin(),results.begin()+q.pixels,[](auto x){return x!=0;}))return fail("empty queue publication");
    std::cout<<"PASS direct sampled image ABI: writable image, duplicate binding, undefined image, wrong binding types, missing binding rejected; zero queue and indirect args verified\n";
    bvg_live::Queue fused;if(!fused.Init(*dev,16,16,false,true,true))return fail("fused init");
    unsigned cameraData[192]{};
    BufferDesc cameraDesc{};cameraDesc.sizeBytes=sizeof(cameraData);cameraDesc.usage=uint16_t(BufferUsage::Uniform);cameraDesc.residency=MemoryResidency::HostVisible;cameraDesc.persistentMap=true;cameraDesc.initialData=cameraData;
    auto camera=dev->CreateBuffer(cameraDesc);if(!camera||!dev->UpdateBuffer(camera,0,cameraData,sizeof(cameraData)))return fail("camera");
    auto fs=dev->CreateShader(ShaderStage::Compute,bvg_live::fusedClassifySource,std::strlen(bvg_live::fusedClassifySource),"main","comp");
    if(!fs)return fail("fused shader");
    ComputeStorageBindingDesc fb[]={{0,A::ReadOnly},{1,A::ReadOnly,true},{2,A::ReadOnly,true},{3,A::ReadWrite},{4,A::ReadWrite},{5,A::ReadWrite},{6,A::ReadOnly,false,true},{7,A::ReadOnly,true},{8,A::ReadOnly,true}};
    fb[6].access=A::ReadWrite;if(dev->CreateComputePipeline({fs,fb,9}))return fail("writable uniform accepted");
    fb[6].access=A::ReadOnly;fb[6].sampledTexture2D=true;if(dev->CreateComputePipeline({fs,fb,9}))return fail("ambiguous binding accepted");
    fb[6].sampledTexture2D=false;auto fp=dev->CreateComputePipeline({fs,fb,9});if(!fp)return fail("valid fused pipeline");
    cmd=dev->BeginCommandList();
    if(!cmd||!dev->BindComputePipeline(cmd,fp)||!dev->TransitionTexture(cmd,depth,TextureState::ShaderRead))return fail("fused command");
    if(dev->BindComputeUniformBuffer(cmd,6,field)||dev->BindComputeUniformBuffer(cmd,0,camera)||
        dev->BindStorageBuffer(cmd,6,field,0,64)||!dev->BindComputeUniformBuffer(cmd,6,camera)||
        !dev->BindComputeSampledTexture2D(cmd,1,depth)||dev->Dispatch(cmd,1,1,1))return fail("uniform/depth validation");
    if(!fused.Record(*dev,cmd,{field,64},depth,norm,256,false,{camera,768},pos,pos))return fail("fused empty queue");
    if(!copy(fused.result,read)||!copy(fused.ids,idsRead)||!copy(fused.args,argsRead))return fail("fused copy");
    dev->EndCommandList(cmd);const auto f2=dev->Submit(cmd);if(!f2||!dev->WaitForValue(f2))return fail("fused fence");
    if(!dev->ReadBuffer(read,0,results.data(),fused.result.size)||!dev->ReadBuffer(idsRead,0,ids,8)||!dev->ReadBuffer(argsRead,0,args,12))return fail("fused readback");
    if(ids[0]||ids[1]||args[0]||args[1]!=1||args[2]!=1||std::any_of(results.begin(),results.begin()+fused.pixels,[](auto x){return x!=0;}))return fail("fused empty publication");
    std::cout<<"PASS fused depth/uniform ABI: invalid uniform layouts and bindings rejected; empty scene and zero dispatch verified\n";
    return 0;
}
