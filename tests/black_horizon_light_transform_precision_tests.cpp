#include "scene.h"
#include "shaders/black_horizon_clustered_lighting_sources.h"
#include "rhi_test_common.h"
#include <bit>
#include <cstring>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <random>
#include <vector>
using namespace black;
using namespace black::rhi;
using Words=std::vector<std::uint32_t>;
int main(int argc,char** argv){
    const bool vk=argc>1&&std::string(argv[1])=="vulkan";
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackLightTransformPrecision");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    DeviceDesc dd{};dd.nativeWindow=hwnd;dd.surfaceWidth=64;dd.surfaceHeight=64;dd.vsync=false;dd.gpuHint="nvidia";
    std::string err;auto device=CreateDevice(vk?Api::Vulkan:Api::Direct3D,dd,err);
    if(!device){std::cerr<<err;return 1;}auto& d=*device;
    auto fail=[&](const char* why){std::cerr<<why<<": "<<d.LastError()<<"\n";return 1;};
    const char* src=vk?horizon::shaders::kLocalLightTransformGlsl:horizon::shaders::kLocalLightTransformHlsl;
    auto shader=d.CreateShader(ShaderStage::Compute,src,std::strlen(src),"main",vk?"comp":"cs_5_0");
    const ComputeStorageBindingDesc bindings[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},{2,StorageBufferAccess::ReadWrite}};
    auto pipe=d.CreateComputePipeline({shader,bindings,3});if(!shader||!pipe)return fail("pipeline");
    std::mt19937 rng(320);auto rnd=[&](float a,float b){return std::uniform_real_distribution<float>(a,b)(rng);};
    Scene scene;std::vector<horizon::LocalLightV1> lights(257);
    for(auto& l:lights){l.position={rnd(-8,8),rnd(-5,5),rnd(.3f,4.f)};l.radius=rnd(.4f,1.5f);
        l.intensityCandela=rnd(.05f,.6f);l.color={rnd(.1f,1),rnd(.1f,1),rnd(.1f,1)};}
    lights[1].spot=true;lights[1].direction={-.2f,-.1f,-1};
    for(unsigned i=2;i<lights.size();i+=3){lights[i].spot=true;lights[i].direction={rnd(-1,1),rnd(-1,1),rnd(-1,1)};}
    if(!scene.SetLocalLightsV1(lights))return fail("lights");
    unsigned posDiff=0,axisDiff=0,otherDiff=0;float maxPos=0,maxAxis=0;
    for(unsigned frame=0;frame<8;++frame){
        const auto view=math::LookAtRH({.3f*frame,.17f*frame,4},{0,0,0},{0,1,0});
        Words world,reference;
        if(!scene.PackLocalLightsViewV1(math::Identity(),world)||!scene.PackLocalLightsViewV1(view,reference))return fail("packing");
        if(!scene.PatchLocalLightViewSpotAxesV1(view,world))return fail("spot patch");
        Words grid(26);grid[0]=8;grid[1]=unsigned(lights.size());
        for(int j=0;j<3;++j)for(int i=0;i<3;++i)grid[12+3*j+i]=std::bit_cast<std::uint32_t>(view.at(i,j)*(j==2?-1.f:1.f));
        for(int j=0;j<3;++j)grid[23+j]=std::bit_cast<std::uint32_t>(view.at(3,j)*(j==2?-1.f:1.f));
        auto make=[&](std::uint64_t bytes,std::uint16_t usage,MemoryResidency residency,const void* data=nullptr){
            BufferDesc b{};b.sizeBytes=bytes;b.usage=usage;b.residency=residency;b.initialData=data;return d.CreateBuffer(b);};
        const auto ro=static_cast<std::uint16_t>(BufferUsage::StorageReadOnly)|static_cast<std::uint16_t>(BufferUsage::CopyDestination);
        const auto rw=static_cast<std::uint16_t>(BufferUsage::Storage)|static_cast<std::uint16_t>(BufferUsage::CopySource);
        const auto bytes=world.size()*4;
        auto w=make(bytes,ro,MemoryResidency::DeviceLocal,world.data()),g=make(grid.size()*4,ro,MemoryResidency::DeviceLocal,grid.data());
        auto out=make(bytes,rw,MemoryResidency::DeviceLocal),read=make(bytes,static_cast<std::uint16_t>(BufferUsage::CopyDestination),MemoryResidency::Readback);
        auto cmd=d.BeginCommandList();
        if(!w||!g||!out||!read||!cmd||!d.TransitionBuffer(cmd,w,BufferState::StorageRead)||!d.TransitionBuffer(cmd,g,BufferState::StorageRead)||
            !d.TransitionBuffer(cmd,out,BufferState::StorageReadWrite)||!d.BindComputePipeline(cmd,pipe)||
            !d.BindStorageBuffer(cmd,0,w,0,bytes)||!d.BindStorageBuffer(cmd,1,g,0,grid.size()*4)||!d.BindStorageBuffer(cmd,2,out,0,bytes)||
            !d.Dispatch(cmd,(unsigned(lights.size())+63)/64,1,1)||!d.TransitionBuffer(cmd,out,BufferState::CopySource)||
            !d.TransitionBuffer(cmd,read,BufferState::CopyDestination)||!d.CopyBuffer(cmd,out,0,read,0,bytes)||!d.TransitionBuffer(cmd,read,BufferState::HostRead))return fail("dispatch");
        d.EndCommandList(cmd);auto fence=d.Submit(cmd);Words actual(world.size());
        if(!fence||!d.WaitForValue(fence)||!d.ReadBuffer(read,0,actual.data(),bytes))return fail("read");
        for(unsigned i=0;i<actual.size();++i){
            if(actual[i]==reference[i])continue;
            const float a=std::bit_cast<float>(actual[i]),b=std::bit_cast<float>(reference[i]);unsigned field=i%16;
            if(a==b)continue;
            if(field<3){++posDiff;maxPos=(std::max)(maxPos,std::abs(a-b));}
            else if(field>=8&&field<=10){++axisDiff;maxAxis=(std::max)(maxAxis,std::abs(a-b));}
            else ++otherDiff;
        }
        for(auto b:{w,g,out,read})d.Destroy(b);
    }
    std::cout<<"BEP020 native record oracle position_diffs="<<posDiff<<" axis_diffs="<<axisDiff<<" other_diffs="<<otherDiff
        <<" max_position="<<maxPos<<" max_axis="<<maxAxis<<"\n";
    d.Destroy(pipe);d.Destroy(shader);
    return posDiff||axisDiff||otherDiff?1:0;
}
