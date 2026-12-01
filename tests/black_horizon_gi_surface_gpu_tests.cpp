// Trusted manifest-exported regional GI diagnostic, not an arbitrary file loader.
#include "shaders/black_horizon_gi_transport_sources.h"
#include "shaders/black_horizon_gi_receiver_sources.h"
#include "shaders/black_horizon_gi_surface_sources.h"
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
static bool renderSurface(IDevice& dev,BufferHandle cache,unsigned side,unsigned extent,unsigned mode,const std::string& output){
    const bool vk=dev.Api()==Api::Vulkan;
    const char* vs=vk?shaders::kShadowPageVertexGlsl:shaders::kShadowPageVertexHlsl;
    const char* ps=vk?shaders::kGiSurfacePixelGlsl:shaders::kGiSurfacePixelHlsl;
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
    const unsigned cfg[]{side,extent,mode,0,one,one,one,mode==2?one:0u};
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
static bool run(IDevice& dev,ComputePipelineHandle bake,ComputePipelineHandle sample,const char* path,const char* output){
    std::ifstream file(path,std::ios::binary);std::uint32_t h[4]{};
    if(!file.read(reinterpret_cast<char*>(h),sizeof(h))||h[0]!=0x47495331u||h[1]<4||h[1]>20000000||h[2]<8||h[2]>9000000||h[3]!=16+4096*12)return false;
    Words scene(h[1]),params(h[2]),queries(h[3]);
    for(auto* v:{&scene,&params,&queries})if(!file.read(reinterpret_cast<char*>(v->data()),v->size()*4))return false;
    if(file.peek()!=EOF||scene[3]!=1||scene[2]!=4ull+scene[0]*12ull||scene.size()!=scene[2]+scene[1]*12ull||
       params[0]!=108||params[3]!=64||params[4]>64||params[5]!=scene[1]||
       params[6]!=8ull+scene[1]*8ull||params[7]!=params[6]+params[4]*8ull||params.size()!=params[7]+params[0]*12ull||
       queries[0]!=4096||queries[3]!=18||!params[1]||params[1]>8192||!params[2]||params[2]>8192||
       !queries[1]||queries[1]>65536||!queries[2]||queries[2]>65536)return false;
    for(unsigned i=0;i<scene[0];++i){
        const unsigned p=4+i*12,c=scene[p+7],escape=scene[p+8];
        if(escape<=i||escape>scene[0]||c>4||(!c&&i+1>=escape)||scene[p+3]+std::uint64_t(c)>scene[1])return false;
    }
    for(unsigned i=0;i<scene[1];++i)if(scene[scene[2]+i*12+3]>=scene[1])return false;
    const unsigned count=queries[0];
    const auto ro=std::uint16_t(BufferUsage::StorageReadOnly)|std::uint16_t(BufferUsage::CopyDestination);
    const auto rw=std::uint16_t(BufferUsage::Storage)|std::uint16_t(BufferUsage::CopySource);
    auto make=[&](std::uint64_t bytes,std::uint16_t usage,MemoryResidency residency,const void* data=nullptr){
        BufferDesc b{};b.sizeBytes=bytes;b.usage=usage;b.residency=residency;b.initialData=data;return dev.CreateBuffer(b);
    };
    const std::uint64_t lbytes=params[0]*64ull,bytes=count*96ull;
    auto sb=make(scene.size()*4,ro,MemoryResidency::DeviceLocal,scene.data());
    auto pb=make(params.size()*4,ro,MemoryResidency::DeviceLocal,params.data());
    auto qb=make(queries.size()*4,ro,MemoryResidency::DeviceLocal,queries.data());
    auto lb=make(lbytes,rw,MemoryResidency::DeviceLocal);
    auto ob=make(bytes,rw,MemoryResidency::DeviceLocal);
    auto read=make(bytes,std::uint16_t(BufferUsage::CopyDestination),MemoryResidency::Readback);
    auto lr=make(lbytes,std::uint16_t(BufferUsage::CopyDestination),MemoryResidency::Readback);
    if(!sb||!pb||!qb||!lb||!ob||!read||!lr){std::cerr<<dev.LastError();return false;}
    auto dispatch=[&](bool update,Words& out,double& ms){
        auto cmd=dev.BeginCommandList();if(!cmd)return false;
        bool ok=dev.TransitionBuffer(cmd,sb,BufferState::StorageRead)&&dev.BeginGpuTimestamp(cmd,GpuTimestampScope::Compute);
        if(update)ok=ok&&dev.TransitionBuffer(cmd,pb,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,lb,BufferState::StorageReadWrite)&&
            dev.BindComputePipeline(cmd,bake)&&dev.BindStorageBuffer(cmd,0,sb,0,scene.size()*4)&&
            dev.BindStorageBuffer(cmd,1,pb,0,params.size()*4)&&dev.BindStorageBuffer(cmd,2,lb,0,lbytes)&&dev.Dispatch(cmd,params[0],1,1);
        ok=ok&&dev.TransitionBuffer(cmd,lb,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,qb,BufferState::StorageRead)&&
            dev.TransitionBuffer(cmd,ob,BufferState::StorageReadWrite)&&dev.BindComputePipeline(cmd,sample)&&
            dev.BindStorageBuffer(cmd,0,sb,0,scene.size()*4)&&dev.BindStorageBuffer(cmd,1,qb,0,queries.size()*4)&&
            dev.BindStorageBuffer(cmd,2,lb,0,lbytes)&&dev.BindStorageBuffer(cmd,3,ob,0,bytes)&&
            dev.Dispatch(cmd,(count+63)/64,1,1)&&dev.EndGpuTimestamp(cmd,GpuTimestampScope::Compute)&&
            dev.TransitionBuffer(cmd,ob,BufferState::CopySource)&&dev.TransitionBuffer(cmd,read,BufferState::CopyDestination)&&
            dev.CopyBuffer(cmd,ob,0,read,0,bytes)&&dev.TransitionBuffer(cmd,read,BufferState::HostRead);
        if(update)ok=ok&&dev.TransitionBuffer(cmd,lb,BufferState::CopySource)&&dev.TransitionBuffer(cmd,lr,BufferState::CopyDestination)&&
            dev.CopyBuffer(cmd,lb,0,lr,0,lbytes)&&dev.TransitionBuffer(cmd,lr,BufferState::HostRead);
        dev.EndCommandList(cmd);if(!ok){std::cerr<<dev.LastError();return false;}
        auto fence=dev.Submit(cmd);if(!fence||!dev.WaitForValue(fence))return false;
        GpuTimestampResult times[32];ms=0;
        for(unsigned i=0,n=unsigned(dev.CollectGpuTimestamps(times,32));i<n;++i)
            if(times[i].submissionSerial==fence&&times[i].scope==GpuTimestampScope::Compute)ms=times[i].durationNanoseconds/1.e6;
        out.resize(count*24);return ms>0&&dev.ReadBuffer(read,0,out.data(),bytes);
    };
    Words out,replay,probes(params[0]*16);double ms=0,repeat=0;
    if(!dispatch(true,out,ms)||!dev.ReadBuffer(lr,0,probes.data(),lbytes)||!dispatch(false,replay,repeat)||out!=replay)return false;
    unsigned invalid=0,badProbes=0,lit=0,dark=0;std::uint64_t nodes=0,triangles=0;
    double peak=0,mean=0;
    for(unsigned i=0;i<params[0];++i)if(probes[i*16+3])++badProbes;
    for(unsigned i=0;i<count;++i){
        const auto p=i*24;
        if(out[p+3])++invalid;
        const float coverage=real(out[p+7]);
        if(!std::isfinite(coverage)||coverage<0||coverage>1.00001f)return false;
        if(coverage==0)++dark;
        bool energy=false;
        for(unsigned c=0;c<3;++c){
            const float v=real(out[p+12+c]);if(!std::isfinite(v)||v<0)return false;
            peak=(std::max)(peak,double(v));mean+=v;energy|=v>0;
        }
        if(energy)++lit;
        nodes+=out[p+16];triangles+=out[p+17];
    }
    std::ofstream raw(std::string(output)+".bin",std::ios::binary);
    raw.write(reinterpret_cast<const char*>(out.data()),bytes);
    std::ofstream image(std::string(output)+".ppm",std::ios::binary);image<<"P6\n64 64\n255\n";
    for(unsigned i=0;i<count;++i)for(unsigned c=0;c<3;++c){
        const float v=real(out[i*24+12+c]);const auto b=static_cast<unsigned char>(255*std::pow(v/(1+v),1/2.2f)+.5f);
        image.write(reinterpret_cast<const char*>(&b),1);
    }
    std::cout<<"GI_SCENE_GPU triangles="<<scene[1]<<" nodes="<<scene[0]<<" lobes="<<params[0]<<" lights="<<params[4]
        <<" invalid_lobes="<<badProbes<<" invalid_receivers="<<invalid<<" lit="<<lit<<" zero_coverage="<<dark
        <<" receiver_node_tests="<<nodes<<" receiver_triangle_tests="<<triangles<<" peak="<<peak<<" mean="<<mean/(count*3)
        <<" bake_plus_sample_ms="<<ms<<" cached_sample_ms="<<repeat<<" replay_exact=1\n";
    bool graphics=renderSurface(dev,ob,64,64,0,std::string(output)+"_native64");
    graphics=graphics&&renderSurface(dev,ob,64,128,0,std::string(output)+"_nearest128");
    graphics=graphics&&renderSurface(dev,ob,64,128,1,std::string(output)+"_guard128");
    graphics=graphics&&renderSurface(dev,ob,64,128,2,std::string(output)+"_metal128");
    graphics=graphics&&renderSurface(dev,ob,64,1024,1,std::string(output)+"_guard1024");
    for(auto b:{sb,pb,qb,lb,ob,read,lr})dev.Destroy(b);
    return graphics&&raw&&image&&!invalid&&!badProbes&&lit>0;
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
    const ComputeStorageBindingDesc b[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},{2,StorageBufferAccess::ReadWrite}};
    const ComputeStorageBindingDesc s[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},{2,StorageBufferAccess::ReadOnly},{3,StorageBufferAccess::ReadWrite}};
    auto create=[&](const char* src,const ComputeStorageBindingDesc* bindings,unsigned n){
        auto sh=device->CreateShader(ShaderStage::Compute,src,std::strlen(src),"main",vk?"comp":"cs_5_0");
        auto p=sh?device->CreateComputePipeline({sh,bindings,n}):ComputePipelineHandle{};
        if(sh)device->Destroy(sh);return p;
    };
    auto bake=create(vk?shaders::kGiTransportComputeGlsl:shaders::kGiTransportComputeHlsl,b,3);
    auto sample=create(vk?shaders::kGiReceiverComputeGlsl:shaders::kGiReceiverComputeHlsl,s,4);
    if(!bake||!sample){std::cerr<<device->LastError();return 1;}
    bool ok=run(*device,bake,sample,argv[2],argv[3]);device->Destroy(bake);device->Destroy(sample);return ok?0:1;
}
