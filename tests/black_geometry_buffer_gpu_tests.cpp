#include "geometry_buffer_v1.h"
#include "rhi_test_common.h"
#include "../engine/shaders/black_horizon_sampled_sources.h"
#include <array>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <cstring>
#include <vector>
#include <algorithm>
using namespace black;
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
static constexpr char pixelSource[]=
#include "../engine/shaders/generated/black_geometry_buffer_source.h"
;
static constexpr char resolveSource[]=
#include "../engine/shaders/generated/black_geometry_resolve_source.h"
;
int main(int argc,char** argv){
    const bool lineage=argc==3&&std::string_view(argv[2])=="--lineage";
    if(argc>2&&!lineage)return 2;
    if(lineage){
        // A previous capture cannot serve as evidence of this run.
        for(unsigned i=0;i<7;++i)if(std::filesystem::exists(std::string(argv[1])+"_"+std::to_string(i)+".raw")){
            std::cerr<<"lineage output prefix already contains evidence\n";return 2;
        }
    }
    HWND hwnd=rhi_test::CreateHiddenWindow(L"Black Geometry Buffer GPU");
    if(!hwnd)return 1;
    struct Window{HWND h;~Window(){DestroyWindow(h);}} guard{hwnd};
    DeviceDesc dd{};dd.nativeWindow=hwnd;dd.surfaceWidth=64;dd.surfaceHeight=64;dd.vsync=false;dd.gpuHint="nvidia";
    std::string err;auto dev=CreateDevice(Api::Vulkan,dd,err);
    if(!dev){std::cerr<<err;return 1;}
    auto fail=[&](const char* msg){std::cerr<<msg<<": "<<err<<" | "<<dev->LastError()<<"\n";return 1;};
    if(!dev->SupportsTextureMrtV1()||!dev->SupportsGpuTimestamps())return fail("capability");
    auto vs=dev->CreateShader(ShaderStage::Vertex,vertexSource,std::strlen(vertexSource),"main","vs_5_0");
    auto ps=dev->CreateShader(ShaderStage::Pixel,pixelSource,std::strlen(pixelSource),"main","ps_5_0");
    PipelineDesc pd{};pd.vertexShader=vs;pd.pixelShader=ps;pd.renderTargetCount=2;
    pd.renderTargetFormats[0]=TextureFormat::RGBA8_Unorm;pd.renderTargetFormats[1]=TextureFormat::RGBA16_Float;
    pd.depthFormat=TextureFormat::Depth32_Float;
    auto pipeline=dev->CreatePipeline(pd);
    pd.renderTargetCount=3;if(dev->CreatePipeline(pd))return fail("unsupported target count");
    if(!vs||!ps||!pipeline)return fail("pipeline");
    pd.renderTargetCount=1;if(dev->CreatePipeline(pd))return fail("MRT output count mismatch accepted");
    auto rs=dev->CreateShader(ShaderStage::Pixel,resolveSource,std::strlen(resolveSource),"main","ps_5_0");
    GraphicsResourceBindingV1 bindings[3]{};for(unsigned i=0;i<3;++i)bindings[i].binding=i;
    GraphicsResourceLayoutV1 layout{1,bindings,3};
    if(!IsGraphicsGeometryResolveLayoutV1(layout))return fail("resolve layout");
    bindings[2].binding=1;if(IsGraphicsGeometryResolveLayoutV1(layout))return fail("duplicate resolve binding");
    bindings[2].binding=2;
    pd.pixelShader=rs;pd.depthTest=false;pd.depthWrite=false;pd.graphicsResourceLayoutV1=&layout;
    auto resolve=dev->CreatePipeline(pd);if(!rs||!resolve)return fail("resolve pipeline");
    ShaderHandle hdrShader{};PipelineHandle hdrPipeline{};
    if(lineage){
        // Reuse the canonical known HDR shader. No runtime arbitrary shader
        // ingestion or new production shader variant is required.
        const auto& src=black::horizon::shaders::kHdrRadiancePixelGlsl;
        hdrShader=dev->CreateShader(ShaderStage::Pixel,src,std::strlen(src),"main","ps_5_0");
        PipelineDesc hdr{};hdr.vertexShader=vs;hdr.pixelShader=hdrShader;
        hdr.renderTargetFormats[0]=TextureFormat::RGBA16_Float;hdr.depthFormat=TextureFormat::Depth32_Float;
        hdrPipeline=dev->CreatePipeline(hdr);
        if(!hdrShader||!hdrPipeline)return fail("lineage HDR pipeline");
    }
    constexpr unsigned W=257,H=145,P0=1280,P1=2304;
    GeometryBufferV1 buffers;
    if(buffers.Initialize(*dev,W,H,3,1,err))return fail("budget accepted");
    if(!buffers.Initialize(*dev,W,H,3,64ull*1024*1024,err))return fail("GBuffer initialize");
    std::cout<<"allocated_bytes="<<buffers.AllocatedBytes()<<"\n";
    auto desc=GeometryBufferV1::Descriptors(W,H);
    FrameGraph graph;FrameGraphResource g[3];
    for(unsigned i=0;i<3;++i){FrameGraphResourceDesc d{};d.texture=desc[i];g[i]=graph.CreateResource("plane"+std::to_string(i),d);}
    const auto raster=graph.AddPass("geometry",{{g[0],FrameGraphUsage::ColorAttachmentWrite},{g[1],FrameGraphUsage::ColorAttachmentWrite},{g[2],FrameGraphUsage::DepthAttachmentWrite}});
    FrameGraphResourceDesc rd{};rd.texture=desc[0];rd.transient=false;
    const auto result=graph.CreateResource("resolved",rd);
    rd.texture=desc[2];const auto dummy=graph.CreateResource("resolve-depth",rd);
    const auto lighting=graph.AddPass("diagnostic resolve",{{g[0],FrameGraphUsage::ShaderRead},{g[1],FrameGraphUsage::ShaderRead},{g[2],FrameGraphUsage::ShaderRead},{result,FrameGraphUsage::ColorAttachmentWrite},{dummy,FrameGraphUsage::DepthAttachmentWrite}});
    const auto read=graph.AddPass("readback",{{g[0],FrameGraphUsage::CopySource},{g[1],FrameGraphUsage::CopySource},{g[2],FrameGraphUsage::CopySource},{result,FrameGraphUsage::CopySource}});
    CompiledFrameGraph compiled;
    if(!graph.Compile(compiled,err)||compiled.dependencies.size()!=3||compiled.barriers.size()!=12||
        compiled.transientAllocationCount!=3||compiled.barrierSpans[raster.index].count!=3||
        compiled.barrierSpans[lighting.index].count!=5||compiled.barrierSpans[read.index].count!=4)return fail("graph compile");
    auto resultTex=dev->CreateTexture(desc[0]),dummyTex=dev->CreateTexture(desc[2]);
    if(!resultTex||!dummyTex)return fail("resolve targets");
    using V=rhi_test::ReferenceTriangle::Vertex;
    const V v[3]={{{-.8f,-.8f,.25f},{1,0,0}},{{.8f,-.8f,.25f},{1,0,0}},{{0,.8f,.25f},{1,0,0}}};
    // Second opaque object behind the first, with partly visible edge.
    const V v2[3]={{{-.1f,-.8f,.5f},{0,1,0}},{{.95f,-.8f,.5f},{0,1,0}},{{.9f,.8f,.5f},{0,1,0}}};
    const unsigned indices[3]={0,1,2};
    const V full[3]={{{-1,-1,.5f},{0,0,0}},{{3,-1,.5f},{0,0,0}},{{-1,3,.5f},{0,0,0}}};
    auto buffer=[&](BufferUsage usage,const void* initial,unsigned size,MemoryResidency residency){
        BufferDesc b{};b.usage=static_cast<unsigned short>(usage);b.initialData=initial;b.sizeBytes=size;b.residency=residency;return dev->CreateBuffer(b);
    };
    auto vb=buffer(BufferUsage::Vertex,v,sizeof(v),MemoryResidency::HostVisible);
    auto ib=buffer(BufferUsage::Index,indices,sizeof(indices),MemoryResidency::HostVisible);
    BufferHandle vb2{};
    if(lineage){vb2=buffer(BufferUsage::Vertex,v2,sizeof(v2),MemoryResidency::HostVisible);if(!vb2)return fail("second object");}

    auto fullscreen=buffer(BufferUsage::Vertex,full,sizeof(full),MemoryResidency::HostVisible);
    if(!fullscreen)return fail("fullscreen buffer");
    auto r0=buffer(BufferUsage::CopyDestination,nullptr,P0*H,MemoryResidency::Readback);
    auto r1=buffer(BufferUsage::CopyDestination,nullptr,P1*H,MemoryResidency::Readback);
    auto rz=buffer(BufferUsage::CopyDestination,nullptr,P0*H,MemoryResidency::Readback);
    auto rr=buffer(BufferUsage::CopyDestination,nullptr,P0*H,MemoryResidency::Readback);
    if(!vb||!ib||!r0||!r1||!rz||!rr)return fail("buffers");
    const std::array<float,16> identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    const float clear[2][4]={{0,0,0,1},{0,0,0,0}};
    std::vector<std::uint64_t> gpu,cpu;
    GeometryBufferV1::Handles initial{};
    // 12 ring cycles; read back every frame for correctness, not a production benchmark.
    for(unsigned frame=0;frame<12;++frame){
        GeometryBufferV1::Handles h{},invalid{};
        if(!buffers.Acquire(h,err)||buffers.Acquire(invalid,err))return fail("lease");
        if(frame==0){initial=h;if(buffers.MarkSubmitted(h,0))return fail("zero fence accepted");}
        if(frame==3&&h!=initial)return fail("ring reuse");
        auto cmd=dev->BeginCommandList();
        if(!cmd)return fail("begin");
        FrameGraphExecution ex(*dev,cmd,compiled,{h[0],h[1],h[2],resultTex,dummyTex});
        if(!ex.EnablePassTiming(raster,GpuTimestampScope::GeometryBuffer,true)||
           !ex.EnablePassTiming(read,GpuTimestampScope::Readback,true)||
           !ex.EnablePassTiming(lighting,GpuTimestampScope::Composite,true)||
           ex.EnablePassTiming(read,GpuTimestampScope::GeometryBuffer,true)||
           !ex.BeginPass(raster,err))return fail("graph timing/raster");
        TextureHandle duplicates[2]={h[0],h[0]};
        if(dev->BeginTextureMrtPassV1(cmd,duplicates,2,h[2],clear)||
           dev->BeginTextureMrtPassV1(cmd,h.data(),1,h[2],clear)||
           !dev->BeginTextureMrtPassV1(cmd,h.data(),2,h[2],clear))return fail("MRT begin");
        dev->SetViewport(cmd,W,H);dev->SetPipeline(cmd,pipeline);dev->SetPushConstants(cmd,identity.data(),64);
        dev->BindVertexBuffer(cmd,vb,sizeof(V));dev->BindIndexBuffer(cmd,ib);
        if(!dev->DrawIndexedRangeV1(cmd,ib,0,3))return fail("draw");
        if(lineage){dev->BindVertexBuffer(cmd,vb2,sizeof(V));if(!dev->DrawIndexedRangeV1(cmd,ib,0,3))return fail("second geometry draw");}
        dev->EndRenderPass(cmd);
        if(!ex.EndPass(raster,err)||!ex.BeginPass(lighting,err))return fail("graph lighting transition");
        if(!dev->BeginTextureRenderPass(cmd,resultTex,dummyTex,clear[0]))return fail("resolve begin");
        dev->SetViewport(cmd,W,H);dev->SetPipeline(cmd,resolve);dev->SetPushConstants(cmd,identity.data(),64);
        for(unsigned i=0;i<3;++i)if(!dev->BindGraphicsTexture2DV1(cmd,i,h[i]))return fail("sampled GBuffer binding");
        dev->BindVertexBuffer(cmd,fullscreen,sizeof(V));dev->BindIndexBuffer(cmd,ib);
        if(!dev->DrawIndexedRangeV1(cmd,ib,0,3))return fail("resolve draw");
        dev->EndRenderPass(cmd);
        if(!ex.EndPass(lighting,err)||!ex.BeginPass(read,err))return fail("graph readback transition");
        const BufferHandle rb[]={r0,r1,rz,rr};const unsigned pitch[]={P0,P1,P0,P0};
        const TextureHandle textures[]={h[0],h[1],h[2],resultTex};
        for(unsigned i=0;i<4;++i)
            if(!dev->TransitionBuffer(cmd,rb[i],BufferState::CopyDestination)||
               !dev->CopyTextureToBuffer(cmd,textures[i],rb[i],0,pitch[i])||
               !dev->TransitionBuffer(cmd,rb[i],BufferState::HostRead))return fail("copy");
        if(!ex.EndPass(read,err)||!ex.Complete(err))return fail("graph complete");
        cpu.push_back(ex.Timings()[0].cpuNanoseconds);
        dev->EndCommandList(cmd);const auto fence=dev->Submit(cmd);
        if(!fence||!buffers.MarkSubmitted(h,fence)||!dev->WaitForValue(fence))return fail("fence");
        unsigned char albedo[4]{};unsigned short normal[4]{};float depth=0;
        if(!dev->ReadBuffer(r0,(H/2)*P0+(W/2)*4,albedo,4)||
           !dev->ReadBuffer(r1,(H/2)*P1+(W/2)*8,normal,8)||
           !dev->ReadBuffer(rz,(H/2)*P0+(W/2)*4,&depth,4))return fail("readback");
        if(albedo[0]!=255||albedo[1]||albedo[2]||albedo[3]!=255||
           normal[0]!=0x3800||normal[1]!=0x3800||normal[2]!=0x3c00||normal[3]!=0x3400||depth!=.25f)
           return fail("foreground mismatch");
        if(!dev->ReadBuffer(r0,0,albedo,4)||!dev->ReadBuffer(r1,0,normal,8)||!dev->ReadBuffer(rz,0,&depth,4)||
           albedo[0]||albedo[1]||albedo[2]||albedo[3]!=255||normal[0]||normal[1]||normal[2]||normal[3]||depth!=1.f)
           return fail("clear mismatch");
        GpuTimestampResult times[32]{};auto n=dev->CollectGpuTimestamps(times,32);
        for(unsigned i=0;i<n;++i)if(times[i].submissionSerial==fence&&times[i].scope==GpuTimestampScope::GeometryBuffer)gpu.push_back(times[i].durationNanoseconds);
        if(!dev->ReadBuffer(rr,(H/2)*P0+(W/2)*4,albedo,4)||albedo[0]!=191||albedo[1]||albedo[2]||albedo[3]!=255||
           !dev->ReadBuffer(rr,0,albedo,4)||albedo[0]||albedo[1]||albedo[2]||albedo[3]!=255)return fail("resolve mismatch");
        if(frame==11&&(argc==2||lineage)){
            for(unsigned i=0;i<4;++i){
                std::vector<unsigned char> data(pitch[i]*H);
                if(!dev->ReadBuffer(rb[i],0,data.data(),data.size()))return fail("full readback");
                std::ofstream file(std::string(argv[1])+"_"+std::to_string(i)+".raw",std::ios::binary);
                file.write(reinterpret_cast<const char*>(data.data()),data.size());if(!file)return fail("write capture");
            }
        }
    }
    if(lineage){
        // Replay the identical two-object geometry, viewport and depth policy
        // into dedicated ID/HDR/depth targets, with no production path changes.
        auto idTex=dev->CreateTexture(desc[0]),hdrTex=dev->CreateTexture(desc[1]),idDepth=dev->CreateTexture(desc[2]);
        auto idNormal=dev->CreateTexture(desc[1]);
        auto idRb=buffer(BufferUsage::CopyDestination,nullptr,P0*H,MemoryResidency::Readback);
        auto hdrRb=buffer(BufferUsage::CopyDestination,nullptr,P1*H,MemoryResidency::Readback);
        auto depthRb=buffer(BufferUsage::CopyDestination,nullptr,P0*H,MemoryResidency::Readback);
        if(!idTex||!hdrTex||!idDepth||!idNormal||!idRb||!hdrRb||!depthRb)return fail("lineage targets");
        auto cmd=dev->BeginCommandList();
        const TextureHandle colors[]={idTex,idNormal};const float zero[2][4]={{0,0,0,0},{0,0,0,0}};
        if(!cmd||!dev->TransitionTexture(cmd,idTex,TextureState::ColorAttachment)||
           !dev->TransitionTexture(cmd,idNormal,TextureState::ColorAttachment)||
           !dev->TransitionTexture(cmd,idDepth,TextureState::DepthAttachment)||
           !dev->BeginTextureMrtPassV1(cmd,colors,2,idDepth,zero))return fail("lineage begin");
        dev->SetViewport(cmd,W,H);dev->SetPipeline(cmd,pipeline);
        dev->SetPushConstants(cmd,identity.data(),64);dev->BindIndexBuffer(cmd,ib);
        dev->BindVertexBuffer(cmd,vb,sizeof(V));if(!dev->DrawIndexedRangeV1(cmd,ib,0,3))return fail("lineage object 1");
        dev->BindVertexBuffer(cmd,vb2,sizeof(V));if(!dev->DrawIndexedRangeV1(cmd,ib,0,3))return fail("lineage object 2");
        dev->EndRenderPass(cmd);
        // Same geometry/depth replay using the engine's existing known HDR
        // radiance shader. The ID plane remains untouched.
        if(!dev->TransitionTexture(cmd,hdrTex,TextureState::ColorAttachment)||
           !dev->BeginTextureRenderPass(cmd,hdrTex,idDepth,zero[0]))return fail("lineage HDR begin");
        dev->SetViewport(cmd,W,H);dev->SetPipeline(cmd,hdrPipeline);
        dev->SetPushConstants(cmd,identity.data(),64);dev->BindIndexBuffer(cmd,ib);
        dev->BindVertexBuffer(cmd,vb,sizeof(V));if(!dev->DrawIndexedRangeV1(cmd,ib,0,3))return fail("HDR object 1");
        dev->BindVertexBuffer(cmd,vb2,sizeof(V));if(!dev->DrawIndexedRangeV1(cmd,ib,0,3))return fail("HDR object 2");
        dev->EndRenderPass(cmd);
        const TextureHandle textures[]={idTex,hdrTex,idDepth};
        const BufferHandle target[]={idRb,hdrRb,depthRb};const unsigned pitch[]={P0,P1,P0};
        for(unsigned i=0;i<3;++i)
            if(!dev->TransitionTexture(cmd,textures[i],TextureState::CopySource)||
               !dev->TransitionBuffer(cmd,target[i],BufferState::CopyDestination)||
               !dev->CopyTextureToBuffer(cmd,textures[i],target[i],0,pitch[i])||
               !dev->TransitionBuffer(cmd,target[i],BufferState::HostRead))return fail("lineage copy");
        dev->EndCommandList(cmd);const auto fence=dev->Submit(cmd);
        if(!fence||!dev->WaitForValue(fence))return fail("lineage fence");
        std::vector<unsigned char> ids(P0*H),hdr(P1*H),depth(P0*H),originalDepth(P0*H);
        if(!dev->ReadBuffer(idRb,0,ids.data(),ids.size())||!dev->ReadBuffer(hdrRb,0,hdr.data(),hdr.size())||
           !dev->ReadBuffer(depthRb,0,depth.data(),depth.size())||!dev->ReadBuffer(rz,0,originalDepth.data(),originalDepth.size()))
            return fail("lineage readback");
        unsigned counts[3]{};
        for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
            const auto o=y*P0+x*4;const auto h=y*P1+x*8;
            float z=0,original=0;std::memcpy(&z,depth.data()+o,4);std::memcpy(&original,originalDepth.data()+o,4);
            unsigned short rgba[4]{};std::memcpy(rgba,hdr.data()+h,8);
            unsigned id=0;
            if(ids[o]==255&&ids[o+1]==0&&ids[o+2]==0&&ids[o+3]==255)id=1;
            else if(ids[o]==0&&ids[o+1]==255&&ids[o+2]==0&&ids[o+3]==255)id=2;
            else if(ids[o]||ids[o+1]||ids[o+2]||ids[o+3])return fail("invalid object ID");
            const float expected=id==1?.25f:id==2?.5f:1.f;
            if(z!=expected||z!=original||rgba[0]!=(id?0x4400:0)||
               rgba[1]!=(id?0x3c00:0)||rgba[2]!=(id?0x3400:0)||rgba[3]!=(id?0x3c00:0))
                return fail("object/geometry depth or HDR lineage mismatch");
            ++counts[id];
        }
        if(!counts[0]||!counts[1]||!counts[2])return fail("missing object coverage");
        const std::vector<unsigned char>* captures[]={&ids,&hdr,&depth};
        for(unsigned i=0;i<3;++i){
            std::ofstream file(std::string(argv[1])+"_"+std::to_string(i+4)+".raw",std::ios::binary);
            file.write(reinterpret_cast<const char*>(captures[i]->data()),captures[i]->size());if(!file)return fail("lineage file");
        }
        std::cout<<"BLACK_LAB_LINEAGE PASS pixels="<<W*H<<" background="<<counts[0]<<" object1="<<counts[1]<<" object2="<<counts[2]<<"\n";
    }
    if(gpu.size()!=12)return fail("missing GPU samples");
    std::sort(gpu.begin(),gpu.end());std::sort(cpu.begin(),cpu.end());
    std::cout<<"geometry_gpu_median_ns="<<gpu[6]<<" cpu_record_median_ns="<<cpu[6]<<" samples="<<gpu.size()<<"\n";
    std::cout<<"PASS: native MRT, mixed formats, depth, sampled resolve, clear, graph barriers, fence ring, timestamps\n";
    return 0;
}
