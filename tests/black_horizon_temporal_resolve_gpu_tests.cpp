// Native GPU test: real HDR targets and D32 histories, with explicit rejection cases.
#include "rhi/rhi_device.h"
#include "rhi_test_common.h"
#include <array>
#include <cmath>
#include <cstring>
#include <iostream>
using namespace black::rhi;
static constexpr char vertexSource[]=R"BH(#version 450
layout(push_constant) uniform Push { mat4 worldViewProjection; } pushConstants;
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 color;
layout(location = 2) in vec4 instanceRow0;
layout(location = 3) in vec4 instanceRow1;
layout(location = 4) in vec4 instanceRow2;
layout(location = 5) in vec4 instanceRow3;
layout(location = 0) out vec3 fragColor;
void main() {
    mat4 instanceWvp = mat4(instanceRow0, instanceRow1, instanceRow2, instanceRow3);
    mat4 wvp = (instanceRow3.w != 0.0 || instanceRow0.x != 0.0 || instanceRow1.y != 0.0 || instanceRow2.z != 0.0)
        ? instanceWvp : pushConstants.worldViewProjection;
    gl_Position = wvp * vec4(position, 1.0);
    fragColor = color;
}
)BH";
static constexpr char pixelSource[]=R"BH(#version 450
layout(location = 0) in vec3 fragColor;
layout(location = 0) out vec4 outColor;
void main() {
    outColor = vec4(fragColor, 1.0);
}
)BH";
static constexpr char resolveSource[]=
#include "../engine/shaders/generated/black_horizon_temporal_resolve_source.h"
;
static float half(unsigned short x) {
    unsigned e=(x>>10)&31,m=x&1023;
    return (x&32768?-1.f:1.f)*(e?std::ldexp(1.f+float(m)/1024,int(e)-15):std::ldexp(float(m)/1024,-14));
}
int main(){
    HWND hwnd=rhi_test::CreateHiddenWindow(L"Black Temporal Resolve GPU");
    if(!hwnd)return 1;
    struct Window{HWND h;~Window(){DestroyWindow(h);}} guard{hwnd};
    DeviceDesc dd{};dd.nativeWindow=hwnd;dd.surfaceWidth=64;dd.surfaceHeight=64;dd.vsync=false;dd.gpuHint="nvidia";
    std::string err;auto dev=CreateDevice(Api::Vulkan,dd,err);
    if(!dev){std::cerr<<err;return 1;}
    auto fail=[&](const char* msg){std::cerr<<msg<<": "<<dev->LastError()<<"\n";return 1;};
    auto vs=dev->CreateShader(ShaderStage::Vertex,vertexSource,std::strlen(vertexSource),"main","vs_5_0");
    auto ps=dev->CreateShader(ShaderStage::Pixel,pixelSource,std::strlen(pixelSource),"main","ps_5_0");
    auto ts=dev->CreateShader(ShaderStage::Pixel,resolveSource,std::strlen(resolveSource),"main","ps_5_0");
    if(!vs||!ps||!ts)return fail("shader");
    PipelineDesc pd{};pd.vertexShader=vs;pd.pixelShader=ps;pd.renderTargetFormats[0]=TextureFormat::RGBA16_Float;pd.depthFormat=TextureFormat::Depth32_Float;
    auto scene=dev->CreatePipeline(pd);
    GraphicsResourceBindingV1 bindings[5]{};
    for(unsigned i=0;i<5;++i)bindings[i].binding=i;
    bindings[4].kind=GraphicsResourceKindV1::UniformBuffer;
    GraphicsResourceLayoutV1 layout{1,bindings,5};
    if(!IsGraphicsTemporalResolveLayoutV1(layout))return fail("layout");
    bindings[4].binding=3;
    if(IsGraphicsTemporalResolveLayoutV1(layout))return fail("duplicate binding accepted");
    bindings[4].binding=4;
    pd.pixelShader=ts;pd.depthTest=false;pd.depthWrite=false;pd.graphicsResourceLayoutV1=&layout;
    auto pipeline=dev->CreatePipeline(pd);
    constexpr unsigned W=16,H=16,PITCH=256;
    TextureDesc c{};c.width=W;c.height=H;c.format=TextureFormat::RGBA16_Float;
    c.usage=static_cast<unsigned short>(TextureUsage::RenderTarget)|static_cast<unsigned short>(TextureUsage::Sampled);
    auto current=dev->CreateTexture(c),history=dev->CreateTexture(c),dummy=dev->CreateTexture(c);
    c.usage=static_cast<unsigned short>(TextureUsage::RenderTarget)|static_cast<unsigned short>(TextureUsage::CopySource);
    auto result=dev->CreateTexture(c);
    TextureDesc d{};d.width=W;d.height=H;d.format=TextureFormat::Depth32_Float;
    d.usage=static_cast<unsigned short>(TextureUsage::DepthStencil)|static_cast<unsigned short>(TextureUsage::Sampled);
    auto currDepth=dev->CreateTexture(d),histDepth=dev->CreateTexture(d),dummyDepth=dev->CreateTexture(d);
    using Vertex=rhi_test::ReferenceTriangle::Vertex;
    constexpr Vertex verts[3]={{{-1,-1,.5f},{0,0,0}},{{3,-1,.5f},{2,2,2}},{{-1,3,.5f},{0,0,0}}};
    constexpr unsigned idx[3]={0,1,2};
    auto buffer=[&](unsigned short usage,const void* initial,unsigned size,MemoryResidency residency){
        BufferDesc b{};b.usage=usage;b.initialData=initial;b.sizeBytes=size;b.residency=residency;return dev->CreateBuffer(b);
    };
    auto vb=buffer(static_cast<unsigned short>(BufferUsage::Vertex),verts,sizeof(verts),MemoryResidency::HostVisible);
    auto ib=buffer(static_cast<unsigned short>(BufferUsage::Index),idx,sizeof(idx),MemoryResidency::HostVisible);
    auto read=buffer(static_cast<unsigned short>(BufferUsage::CopyDestination),nullptr,PITCH*H,MemoryResidency::Readback);
    if(!scene||!pipeline||!current||!history||!dummy||!result||!currDepth||!histDepth||!dummyDepth||!vb||!ib||!read)return fail("resources");
    const std::array<float,16> identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    const float black[4]={0,0,0,1}, gray[4]={.5f,.5f,.5f,1}, bright[4]={1,1,1,1};
    struct Params{std::array<float,16> inv,prev;std::array<float,4> controls,depth;std::array<float,24> padding{};};
    static_assert(sizeof(Params)==256);
    auto draw=[&](CommandListHandle cmd,PipelineHandle p,const std::array<float,16>& mat){
        dev->SetViewport(cmd,W,H);dev->SetPipeline(cmd,p);dev->SetPushConstants(cmd,mat.data(),64);
        dev->BindVertexBuffer(cmd,vb,sizeof(Vertex));dev->BindIndexBuffer(cmd,ib);dev->DrawIndexed(cmd,3);
    };
    for(unsigned i=0;i<5;++i){
        Params params{identity,identity,{i==0?0.f:1.f,.8f,.01f,.001f},{1,-.1f,0,0}};
        if(i==3)params.prev[12]=3.f;
        auto uniform=buffer(static_cast<unsigned short>(BufferUsage::Uniform),&params,sizeof(params),MemoryResidency::HostVisible);
        auto cmd=dev->BeginCommandList();
        if(!cmd||!uniform)return fail("begin");
        auto begin=[&](TextureHandle color,TextureHandle depth,const float* clear){
            return dev->TransitionTexture(cmd,color,TextureState::ColorAttachment)&&dev->TransitionTexture(cmd,depth,TextureState::DepthAttachment)&&dev->BeginTextureRenderPass(cmd,color,depth,clear);
        };
        if(!begin(current,currDepth,black))return fail("current pass");
        draw(cmd,scene,identity);dev->EndRenderPass(cmd);
        if(!begin(history,dummyDepth,i==4?bright:gray))return fail("history color");
        dev->EndRenderPass(cmd);
        if(!begin(dummy,histDepth,black))return fail("history depth");
        auto mat=identity;if(i==2)mat[14]=.25f;
        draw(cmd,scene,mat);dev->EndRenderPass(cmd);
        for(auto t:{current,history,currDepth,histDepth})if(!dev->TransitionTexture(cmd,t,TextureState::ShaderRead))return fail("shader read");
        if(!begin(result,dummyDepth,black))return fail("resolve target");
        dev->SetViewport(cmd,W,H);dev->SetPipeline(cmd,pipeline);dev->SetPushConstants(cmd,identity.data(),64);
        if(!dev->BindGraphicsTexture2DV1(cmd,0,current)||!dev->BindGraphicsTexture2DV1(cmd,1,currDepth)||
           !dev->BindGraphicsTexture2DV1(cmd,2,history)||!dev->BindGraphicsTexture2DV1(cmd,3,histDepth)||
           !dev->BindGraphicsUniformBufferV1(cmd,4,uniform))return fail("resolve bindings");
        dev->BindVertexBuffer(cmd,vb,sizeof(Vertex));dev->BindIndexBuffer(cmd,ib);dev->DrawIndexed(cmd,3);dev->EndRenderPass(cmd);
        if(!dev->TransitionTexture(cmd,result,TextureState::CopySource)||!dev->TransitionBuffer(cmd,read,BufferState::CopyDestination)||
           !dev->CopyTextureToBuffer(cmd,result,read,0,PITCH)||!dev->TransitionBuffer(cmd,read,BufferState::HostRead))return fail("copy");
        dev->EndCommandList(cmd);auto fence=dev->Submit(cmd);
        if(!fence||!dev->WaitForValue(fence))return fail("fence");
        unsigned short rgba[4]{};
        if(!dev->ReadBuffer(read,7*PITCH+7*8,rgba,sizeof(rgba)))return fail("readback");
        constexpr float now=7.5f/16;
        const float expected=i==1?now*.2f+.5f*.8f:i==4?now*.2f+(8.5f/16)*.8f:now;
        const float actual=half(rgba[0]);
        std::cout<<"case "<<i<<" actual="<<actual<<" expected="<<expected<<"\n";
        if(std::abs(actual-expected)>.002f)return fail("temporal pixel mismatch");
        dev->Destroy(uniform);
    }
    std::cout<<"PASS: native GPU temporal resolve, valid history, disabled history, disocclusion, offscreen history, neighborhood clamp\n";
    return 0;
}
