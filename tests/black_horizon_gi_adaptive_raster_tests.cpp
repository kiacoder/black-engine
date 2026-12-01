// Trusted manifest-exported regional GI diagnostic, not an arbitrary file loader.
#include "shaders/black_horizon_gi_transport_sources.h"
#include "shaders/black_horizon_gi_receiver_sources.h"
#include "shaders/black_horizon_gi_adaptive_surface_sources.h"
#include "shaders/black_horizon_shadow_sources.h"
#include "rhi/rhi_device.h"
#include "rhi_test_common.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <vector>
using namespace black::horizon;
using namespace black::rhi;
using Words=std::vector<std::uint32_t>;
static float real(unsigned v){return std::bit_cast<float>(v);}
static bool renderSurface(IDevice& dev,BufferHandle cache,unsigned side,unsigned extent,unsigned mode,unsigned refined,const std::string& output){
    const bool vk=dev.Api()==Api::Vulkan;
    const char* vs=vk?shaders::kShadowPageVertexGlsl:shaders::kShadowPageVertexHlsl;
    const char* ps=vk?shaders::kGiAdaptiveSurfacePixelGlsl:shaders::kGiAdaptiveSurfacePixelHlsl;
    auto v=dev.CreateShader(ShaderStage::Vertex,vs,std::strlen(vs),"VSMain","vs_5_0");
    auto p=dev.CreateShader(ShaderStage::Pixel,ps,std::strlen(ps),"PSMain","ps_5_0");
    GraphicsResourceBindingV1 bindings[]={{10,GraphicsResourceKindV1::ReadOnlyStorageBuffer},{11,GraphicsResourceKindV1::ReadOnlyStorageBuffer}};
    GraphicsResourceLayoutV1 layout{1,bindings,2};
    PipelineDesc pd{};pd.vertexShader=v;pd.pixelShader=p;pd.renderTargetFormats[0]=TextureFormat::RGBA8_Unorm;
    pd.depthFormat=TextureFormat::Depth32_Float;pd.graphicsResourceLayoutV1=&layout;
    auto pipe=(v&&p)?dev.CreatePipeline(pd):PipelineHandle{};
    if(v)dev.Destroy(v);if(p)dev.Destroy(p);
    constexpr float verts[]{-1,-1,.5,1,1,1,3,-1,.5,1,1,1,-1,3,.5,1,1,1};
    constexpr std::uint32_t idx[]{0,1,2};
    const auto one=std::bit_cast<unsigned>(1.f);
    // Neutral dielectric, or explicitly metal control.
    const unsigned cfg[]{side,extent,mode,refined,one,one,one,mode==2?one:0u};
    const unsigned pitch=(extent*4+255u)&~255u;
    auto make=[&](std::uint64_t size,BufferUsage usage,const void* data,MemoryResidency residency=MemoryResidency::DeviceLocal){
        BufferDesc b{};b.sizeBytes=size;b.usage=std::uint16_t(usage);b.initialData=data;b.residency=residency;return dev.CreateBuffer(b);};
    auto vb=make(sizeof(verts),BufferUsage::Vertex,verts),ib=make(sizeof(idx),BufferUsage::Index,idx),
        cb=make(sizeof(cfg),BufferUsage::StorageReadOnly,cfg),
        read=make(std::uint64_t(pitch)*extent,BufferUsage::CopyDestination,nullptr,MemoryResidency::Readback);
    TextureDesc td{};td.width=extent;td.height=extent;td.format=TextureFormat::RGBA8_Unorm;
    td.usage=std::uint16_t(TextureUsage::RenderTarget)|std::uint16_t(TextureUsage::CopySource);
    auto color=dev.CreateTexture(td);td.format=TextureFormat::Depth32_Float;td.usage=std::uint16_t(TextureUsage::DepthStencil);auto depth=dev.CreateTexture(td);
    bool ok=pipe&&vb&&ib&&cb&&read&&color&&depth;
    double ms=0;
    if(ok){
        auto cmd=dev.BeginCommandList();ok=bool(cmd);
        if(ok){
            constexpr float clear[4]={1,0,1,0},identity[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
            ok=dev.TransitionBuffer(cmd,cache,BufferState::FragmentStorageRead)&&dev.TransitionBuffer(cmd,cb,BufferState::FragmentStorageRead)&&
                dev.TransitionTexture(cmd,color,TextureState::ColorAttachment)&&dev.TransitionTexture(cmd,depth,TextureState::DepthAttachment)&&
                dev.BeginGpuTimestamp(cmd,GpuTimestampScope::IndirectDraw)&&dev.BeginTextureRenderPass(cmd,color,depth,clear);
            if(ok){
                dev.SetViewport(cmd,extent,extent);dev.SetPipeline(cmd,pipe);dev.SetPushConstants(cmd,identity,sizeof(identity));
                ok=dev.BindGraphicsStorageBufferV1(cmd,10,cache)&&dev.BindGraphicsStorageBufferV1(cmd,11,cb);
                if(ok){dev.BindVertexBuffer(cmd,vb,24);dev.BindIndexBuffer(cmd,ib);dev.DrawIndexed(cmd,3);}
                dev.EndRenderPass(cmd);
            }
            ok=ok&&dev.EndGpuTimestamp(cmd,GpuTimestampScope::IndirectDraw)&&dev.TransitionTexture(cmd,color,TextureState::CopySource)&&
                dev.TransitionBuffer(cmd,read,BufferState::CopyDestination)&&dev.CopyTextureToBuffer(cmd,color,read,0,pitch)&&dev.TransitionBuffer(cmd,read,BufferState::HostRead);
            dev.EndCommandList(cmd);
            if(ok){
                auto fence=dev.Submit(cmd);ok=fence&&dev.WaitForValue(fence);
                GpuTimestampResult times[32];for(unsigned i=0,n=unsigned(dev.CollectGpuTimestamps(times,32));i<n;++i)
                    if(times[i].submissionSerial==fence&&times[i].scope==GpuTimestampScope::IndirectDraw)ms=times[i].durationNanoseconds/1.e6;
            }
        }
    }
    std::vector<unsigned char> pixels(std::size_t(pitch)*extent);
    ok=ok&&dev.ReadBuffer(read,0,pixels.data(),pixels.size());
    unsigned alphaBad=0,nonzero=0;
    if(ok){
        std::ofstream image(output+".ppm",std::ios::binary);image<<"P6\n"<<extent<<" "<<extent<<"\n255\n";
        for(unsigned y=0;y<extent;++y)for(unsigned x=0;x<extent;++x){
            auto px=pixels.data()+std::size_t(y)*pitch+x*4;
            if(px[3]!=255)++alphaBad;if(px[0]||px[1]||px[2])++nonzero;
            image.write(reinterpret_cast<const char*>(px),3);
        }
        ok=bool(image)&&!alphaBad&&ms>0&&(mode==2?nonzero==0:nonzero>0);
    }
    std::cout<<"GI_SURFACE chart="<<side<<" extent="<<extent<<" mode="<<mode<<" lit_pixels="<<nonzero<<" invalid_alpha="<<alphaBad<<" graphics_ms="<<ms<<"\n";
    if(!ok)std::cerr<<"GI surface error "<<dev.LastError()<<"\n";
    if(pipe)dev.Destroy(pipe);for(auto b:{vb,ib,cb,read})if(b)dev.Destroy(b);
    if(color)dev.Destroy(color);if(depth)dev.Destroy(depth);return ok;
}
int main(int argc,char** argv){
    if(argc!=4)return 2;std::cout<<std::unitbuf;
    const bool vk=std::string(argv[1])=="vulkan";
    if(!vk&&std::string(argv[1])!="d3d12")return 2;
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackGiScene");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    DeviceDesc dd{};dd.nativeWindow=hwnd;dd.surfaceWidth=64;dd.surfaceHeight=64;dd.vsync=false;dd.gpuHint="nvidia";
    std::string error;auto device=CreateDevice(vk?Api::Vulkan:Api::Direct3D,dd,error);
    if(!device||!device->SupportsCompute()||!device->SupportsGpuTimestamps()){std::cerr<<error;return 1;}
    std::cout<<"GI scene adapter "<<device->AdapterName()<<"\n";

    std::ifstream file(argv[2],std::ios::binary);unsigned h[3]{};
    if(!file.read(reinterpret_cast<char*>(h),sizeof(h))||h[0]!=0x47494131u||h[1]>16384||
       h[2]!=(4096+h[1])*4+16384)return 1;
    Words words(h[2]);if(!file.read(reinterpret_cast<char*>(words.data()),words.size()*4)||file.peek()!=EOF)return 1;
    for(unsigned i=0;i<4096+h[1];++i)for(unsigned c=0;c<3;++c)
        if(!std::isfinite(real(words[4*i+c]))||real(words[4*i+c])<0)return 1;
    for(unsigned i=(4096+h[1])*4;i<words.size();++i)if(words[i]!=UINT32_MAX&&words[i]>=h[1])return 1;
    BufferDesc b{};b.sizeBytes=words.size()*4;b.usage=std::uint16_t(BufferUsage::StorageReadOnly);b.initialData=words.data();b.residency=MemoryResidency::DeviceLocal;
    auto cache=device->CreateBuffer(b);if(!cache)return 1;
    bool ok=renderSurface(*device,cache,64,128,1,h[1],std::string(argv[3])+"_adaptive128")&&
        renderSurface(*device,cache,64,128,2,h[1],std::string(argv[3])+"_metal128")&&
        renderSurface(*device,cache,64,1024,1,h[1],std::string(argv[3])+"_adaptive1024");
    device->Destroy(cache);return ok?0:1;
}
