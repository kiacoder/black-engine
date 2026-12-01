#include "scene.h"
#include "shaders/black_horizon_clustered_lighting_sources.h"
#include "rhi_test_common.h"
#include <bit>
#include <iostream>
#include <random>
#include <algorithm>
#include <chrono>
using namespace black;
using namespace black::horizon;
using namespace black::rhi;
using Words=std::vector<std::uint32_t>;
constexpr char vsHlsl[]=R"VS(
struct VertexInput { float3 position : POSITION; float3 color : COLOR; };
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
cbuffer Transform : register(b0) { row_major float4x4 worldViewProjection; }
PixelInput VSMain(VertexInput input) {
    PixelInput output;
    output.position = mul(float4(input.position, 1.0), worldViewProjection);
    output.color = input.color;
    return output;
}
)VS";
constexpr char vsGlsl[]=R"VS(#version 450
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
)VS";
std::uint32_t bits(float f){return std::bit_cast<std::uint32_t>(f);}
int main(int argc,char** argv){
    std::cout<<std::unitbuf;
    const bool vk=argc>1&&std::string(argv[1])=="vulkan";
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackLocalLightRaster");
    if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    RECT rect{};GetClientRect(hwnd,&rect);
    DeviceDesc dd{};dd.nativeWindow=hwnd;dd.surfaceWidth=rect.right;dd.surfaceHeight=rect.bottom;dd.vsync=false;dd.gpuHint="nvidia";
    std::string err;auto device=CreateDevice(vk?Api::Vulkan:Api::Direct3D,dd,err);
    if(!device){std::cerr<<err;return 1;}auto& d=*device;
    auto fail=[&](const char* stage){std::cerr<<stage<<": "<<d.LastError()<<"\n";return 1;};
    auto swap=d.CreateSwapChain(dd);
    TextureDesc td{};td.width=dd.surfaceWidth;td.height=dd.surfaceHeight;td.format=TextureFormat::Depth32_Float;
    td.usage=static_cast<std::uint16_t>(TextureUsage::DepthStencil);
    auto depth=d.CreateTexture(td);
    auto shader=[&](ShaderStage stage,const char* source,const char* entry,const char* target){
        return d.CreateShader(stage,source,std::strlen(source),entry,target);
    };
    auto vs=shader(ShaderStage::Vertex,vk?vsGlsl:vsHlsl,"VSMain","vs_5_0");
    auto ps=shader(ShaderStage::Pixel,vk?shaders::kClusterAxisRasterPixelGlsl:shaders::kClusterAxisRasterPixelHlsl,"PSMain","ps_5_0");
    auto cs=shader(ShaderStage::Compute,vk?shaders::kClusterAxisAssignGlsl:shaders::kClusterAxisAssignHlsl,"main",vk?"comp":"cs_5_0");
    const GraphicsResourceBindingV1 bindings[]={{10,GraphicsResourceKindV1::ReadOnlyStorageBuffer},{11,GraphicsResourceKindV1::ReadOnlyStorageBuffer}};
    GraphicsResourceLayoutV1 layout{1,bindings,2};
    PipelineDesc pd{};pd.vertexShader=vs;pd.pixelShader=ps;pd.renderTargetFormats[0]=TextureFormat::RGBA8_Unorm;pd.depthFormat=td.format;pd.graphicsResourceLayoutV1=&layout;
    auto pipe=d.CreatePipeline(pd);
    const ComputeStorageBindingDesc cb[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadWrite}};
    auto assign=d.CreateComputePipeline({cs,cb,2});
    if(!swap||!depth||!vs||!ps||!cs||!pipe||!assign)return fail("create");
    // The reference vertex color stream carries interpolated view-space
    // positions for this test surface. Production material ABI is untouched.
    struct Vertex{float p[3],view[3];};
    const Vertex verts[]={{{-1,-1,.5f},{-8,-4,8}},{{1,-1,.5f},{8,-4,8}},{{1,1,.5f},{8,4,8}},{{-1,1,.5f},{-8,4,8}}};
    const std::uint32_t inds[]={0,1,2,0,2,3};
    auto make=[&](std::uint64_t bytes,std::uint16_t usage,MemoryResidency residency,const void* data){
        BufferDesc b{};b.sizeBytes=bytes;b.usage=usage;b.residency=residency;b.initialData=data;return d.CreateBuffer(b);
    };
    auto vb=make(sizeof(verts),static_cast<std::uint16_t>(BufferUsage::Vertex),MemoryResidency::HostVisible,verts);
    auto ib=make(sizeof(inds),static_cast<std::uint16_t>(BufferUsage::Index),MemoryResidency::HostVisible,inds);
    Scene scene;std::vector<LocalLightV1> lights(257);
    std::mt19937 rng(47);
    auto rnd=[&](float a,float b){return std::uniform_real_distribution<float>(a,b)(rng);};
    for(auto& l:lights){
        l.position={rnd(-13,13),rnd(-8,8),rnd(1,7)};
        l.radius=rnd(1,4);l.intensityCandela=rnd(.01f,.25f);l.color={rnd(.1f,1),rnd(.1f,1),rnd(.1f,1)};
    }
    lights[0].position={0,0,6};lights[0].radius=4;lights[0].intensityCandela=2;
    lights[1].spot=true;lights[1].direction={0,0,1};
    LightClusterDescV1 desc;desc.nearZ=.5f;desc.farZ=32;
    Words header;std::uint32_t words=0;
    if(!BuildLightAxisLayoutV1(desc,unsigned(lights.size()),1,header,words))return fail("layout");
    const unsigned masks=words-unsigned(header.size());
    const auto ro=static_cast<std::uint16_t>(BufferUsage::StorageReadOnly)|static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    const auto rw=static_cast<std::uint16_t>(BufferUsage::Storage)|static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    auto lb=make(lights.size()*64,ro,MemoryResidency::DeviceLocal,nullptr);
    auto brute=make(header.size()*4,ro,MemoryResidency::DeviceLocal,header.data());
    header[6]=1;
    auto grid=make(words*4,rw,MemoryResidency::DeviceLocal,nullptr);
    if(!vb||!ib||!lb||!brute||!grid||!d.UpdateBuffer(grid,0,header.data(),header.size()*4))return fail("buffers");
    const float identity[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    const float clear[4]={0,0,0,1};
    std::vector<std::uint8_t> previous;
    for(unsigned frame=0;frame<3;++frame){
        if(frame)for(unsigned i=0;i<lights.size();++i){
            lights[i].position[0]+=.75f;
            if(frame==2&&i%2==0)lights[i].intensityCandela=0;
        }
        // Author in RH world space. Camera looks along -Z, so the
        // runtime packer yields the same positive-depth test coordinates.
        auto worldLights=lights;
        for(auto& l:worldLights){l.position[2]=-l.position[2];l.direction[2]=-l.direction[2];}
        if(!scene.SetLocalLightsV1(worldLights))return fail("world lights");
        Words packed;
        if(!scene.PackLocalLightsViewV1(math::Identity(),packed)||packed.size()!=lights.size()*16)return fail("pack lights");
        if(!d.UpdateBuffer(lb,0,packed.data(),packed.size()*4))return fail("update lights");
        std::vector<std::uint8_t> reference;
        std::vector<double> timings[2];
        for(unsigned run=0;run<14;++run){
            const unsigned mode=run%4==1||run%4==2;
            const bool capture=run<2;
            auto cmd=d.BeginCommandList();if(!cmd)return fail("begin");
            if(!d.BeginGpuTimestamp(cmd,GpuTimestampScope::Frame))return fail("timestamp begin");
            if(mode){
                if(!d.TransitionBuffer(cmd,lb,BufferState::StorageRead)||
                   !d.TransitionBuffer(cmd,grid,BufferState::StorageReadWrite)||
                   !d.BindComputePipeline(cmd,assign)||
                   !d.BindStorageBuffer(cmd,0,lb,0,packed.size()*4)||
                   !d.BindStorageBuffer(cmd,1,grid,0,words*4)||
                   !d.Dispatch(cmd,(masks+63)/64,1,1))return fail("assign");
            }
            auto selected=mode?grid:brute;
            if(!d.TransitionBuffer(cmd,lb,BufferState::FragmentStorageRead)||
               !d.TransitionBuffer(cmd,selected,BufferState::FragmentStorageRead)||
               !d.BeginRenderPass(cmd,swap,depth,clear))return fail("pass");
            d.SetViewport(cmd,dd.surfaceWidth,dd.surfaceHeight);d.SetPipeline(cmd,pipe);
            d.SetPushConstants(cmd,identity,64);
            if(d.BindGraphicsStorageBufferV1(cmd,9,lb)||d.BindGraphicsStorageBufferV1(cmd,10,vb)||
               !d.BindGraphicsStorageBufferV1(cmd,10,lb)||!d.BindGraphicsStorageBufferV1(cmd,11,selected))return fail("binding");
            d.BindVertexBuffer(cmd,vb,sizeof(Vertex));d.BindIndexBuffer(cmd,ib);d.DrawIndexed(cmd,6);
            d.EndRenderPass(cmd);
            if(!d.EndGpuTimestamp(cmd,GpuTimestampScope::Frame))return fail("timestamp end");
            if(!d.TransitionBuffer(cmd,lb,BufferState::Undefined)||
               !d.TransitionBuffer(cmd,selected,BufferState::Undefined))return fail("return state");
            d.EndCommandList(cmd);auto fence=d.Submit(cmd);
            if(!fence||!d.WaitForValue(fence))return fail("submit");
            GpuTimestampResult ts[16];bool found=false;
            for(unsigned i=0,n=unsigned(d.CollectGpuTimestamps(ts,16));i<n;++i)
                if(ts[i].submissionSerial==fence&&ts[i].scope==GpuTimestampScope::Frame){
                    found=true;if(!capture)timings[mode].push_back(double(ts[i].durationNanoseconds)/1.e6);
                }
            if(!found)return fail("timestamp result");
            if(capture){
                std::vector<std::uint8_t> pixels;
                if(!d.ReadSwapChainPixels(swap,0,0,dd.surfaceWidth,dd.surfaceHeight,pixels)||
                   pixels.size()!=std::size_t(dd.surfaceWidth)*dd.surfaceHeight*4)return fail("readback");
                if(!mode)reference=pixels;
                else if(pixels!=reference)return fail("raster parity");
            }
            if(!d.Present(swap))return fail("present");
        }
        for(auto& t:timings)std::sort(t.begin(),t.end());
        unsigned colored=0;
        for(std::size_t i=0;i<reference.size();i+=4)colored+=reference[i]||reference[i+1]||reference[i+2];
        if(!colored||(frame&&reference==previous))return fail("nontrivial fixture");
        previous=std::move(reference);
        std::cout<<"BEP015 raster frame="<<frame<<" lights="<<lights.size()<<" pixels="<<dd.surfaceWidth*dd.surfaceHeight
            <<" colored="<<colored<<" brute_gpu_ms="<<timings[0][3]<<" clustered_gpu_ms="<<timings[1][3]<<" exact RGBA PASS\n";
    }
    auto stats=d.MaterialSnapshotStats();
    if(stats.builds<6)return fail("descriptor snapshots");
    for(auto b:{vb,ib,lb,brute,grid})d.Destroy(b);
    d.Destroy(assign);d.Destroy(pipe);d.Destroy(cs);d.Destroy(ps);d.Destroy(vs);d.Destroy(depth);
    return 0;
}
