from pathlib import Path
p=Path(__file__).resolve().parents[1]/"tests"
s=(p/"black_horizon_gi_scene_gpu_tests.cpp").read_text()
def rep(a,b):
    global s
    assert s.count(a)==1,(a,s.count(a))
    s=s.replace(a,b)
rep('#include "shaders/black_horizon_gi_receiver_sources.h"','#include "shaders/black_horizon_gi_receiver_sources.h"\n#include "shaders/black_horizon_gi_surface_sources.h"\n#include "shaders/black_horizon_shadow_sources.h"')
rep('static bool run(IDevice& dev,',r'''static bool renderSurface(IDevice& dev,BufferHandle cache,unsigned side,unsigned extent,unsigned mode,const std::string& output){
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
static bool run(IDevice& dev,''')
rep('    for(auto b:{sb,pb,qb,lb,ob,read,lr})dev.Destroy(b);','''    bool graphics=renderSurface(dev,ob,64,64,0,std::string(output)+"_native64");
    graphics=graphics&&renderSurface(dev,ob,64,128,0,std::string(output)+"_nearest128");
    graphics=graphics&&renderSurface(dev,ob,64,128,1,std::string(output)+"_guard128");
    graphics=graphics&&renderSurface(dev,ob,64,128,2,std::string(output)+"_metal128");
    graphics=graphics&&renderSurface(dev,ob,64,1024,1,std::string(output)+"_guard1024");
    for(auto b:{sb,pb,qb,lb,ob,read,lr})dev.Destroy(b);''')
rep('return raw&&image&&!invalid&&!badProbes&&lit>0;','return graphics&&raw&&image&&!invalid&&!badProbes&&lit>0;')
(p/"black_horizon_gi_surface_gpu_tests.cpp").write_text(s,encoding="utf-8",newline="\n")
# Dense reference with independently placed receiver centers, original exact shader.
s=(p/"black_horizon_gi_scene_gpu_tests.cpp").read_text()
rep('h[3]!=16+4096*12','h[3]!=16+16384*12')
rep('queries[0]!=4096','queries[0]!=16384')
rep('image<<"P6\\n64 64\\n255\\n"','image<<"P6\\n128 128\\n255\\n"')
(p/"black_horizon_gi_dense_gpu_tests.cpp").write_text(s,encoding="utf-8",newline="\n")
