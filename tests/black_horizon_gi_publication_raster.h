// Controlled graphics consumer of the complete GPU-owned chart table.
struct GiPublicationRaster {
    static constexpr unsigned width=512,height=220,pitch=width*4;
    PipelineHandle pipe{};
    BufferHandle vb{},ib{},cfg{},read{};
    TextureHandle color{},depth{};
    bool Init(IDevice& dev){
        const bool vk=dev.Api()==Api::Vulkan;
        const char* vs=vk?shaders::kShadowPageVertexGlsl:shaders::kShadowPageVertexHlsl;
        const char* ps=vk?shaders::kGiPublicationPixelGlsl:shaders::kGiPublicationPixelHlsl;
        auto v=dev.CreateShader(ShaderStage::Vertex,vs,std::strlen(vs),"VSMain","vs_5_0");
        auto p=dev.CreateShader(ShaderStage::Pixel,ps,std::strlen(ps),"PSMain","ps_5_0");
        GraphicsResourceBindingV1 bindings[]={{10,GraphicsResourceKindV1::ReadOnlyStorageBuffer},{11,GraphicsResourceKindV1::ReadOnlyStorageBuffer}};
        GraphicsResourceLayoutV1 layout{1,bindings,2};
        PipelineDesc pd{};pd.vertexShader=v;pd.pixelShader=p;pd.renderTargetFormats[0]=TextureFormat::RGBA8_Unorm;
        pd.depthFormat=TextureFormat::Depth32_Float;pd.graphicsResourceLayoutV1=&layout;
        if(v&&p)pipe=dev.CreatePipeline(pd);
        if(v)dev.Destroy(v);if(p)dev.Destroy(p);
        constexpr float verts[]{-1,-1,.5,1,1,1,3,-1,.5,1,1,1,-1,3,.5,1,1,1};
        constexpr unsigned idx[]{0,1,2},config[]{width,height,0,0};
        auto make=[&](std::uint64_t size,BufferUsage usage,const void* initial,MemoryResidency residency=MemoryResidency::DeviceLocal){
            BufferDesc b{};b.sizeBytes=size;b.usage=std::uint16_t(usage);b.initialData=initial;b.residency=residency;return dev.CreateBuffer(b);
        };
        vb=make(sizeof(verts),BufferUsage::Vertex,verts);ib=make(sizeof(idx),BufferUsage::Index,idx);
        cfg=make(sizeof(config),BufferUsage::StorageReadOnly,config);
        read=make(pitch*height,BufferUsage::CopyDestination,nullptr,MemoryResidency::Readback);
        TextureDesc td{};td.width=width;td.height=height;td.format=TextureFormat::RGBA8_Unorm;
        td.usage=std::uint16_t(TextureUsage::RenderTarget)|std::uint16_t(TextureUsage::CopySource);color=dev.CreateTexture(td);
        td.format=TextureFormat::Depth32_Float;td.usage=std::uint16_t(TextureUsage::DepthStencil);depth=dev.CreateTexture(td);
        return pipe&&vb&&ib&&cfg&&read&&color&&depth;
    }
    bool Record(IDevice& dev,CommandListHandle cmd,BufferHandle active){
        constexpr float clear[]{1,0,1,0},identity[]{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
        bool ok=dev.TransitionBuffer(cmd,active,BufferState::FragmentStorageRead)&&dev.TransitionBuffer(cmd,cfg,BufferState::FragmentStorageRead)&&
            dev.TransitionTexture(cmd,color,TextureState::ColorAttachment)&&dev.TransitionTexture(cmd,depth,TextureState::DepthAttachment)&&
            dev.BeginGpuTimestamp(cmd,GpuTimestampScope::IndirectDraw)&&dev.BeginTextureRenderPass(cmd,color,depth,clear);
        if(!ok)return false;
        dev.SetViewport(cmd,width,height);dev.SetPipeline(cmd,pipe);dev.SetPushConstants(cmd,identity,sizeof(identity));
        ok=dev.BindGraphicsStorageBufferV1(cmd,10,active)&&dev.BindGraphicsStorageBufferV1(cmd,11,cfg);
        if(ok){dev.BindVertexBuffer(cmd,vb,24);dev.BindIndexBuffer(cmd,ib);dev.DrawIndexed(cmd,3);}
        dev.EndRenderPass(cmd);
        return ok&&dev.EndGpuTimestamp(cmd,GpuTimestampScope::IndirectDraw)&&dev.TransitionTexture(cmd,color,TextureState::CopySource)&&
            dev.TransitionBuffer(cmd,read,BufferState::CopyDestination)&&dev.CopyTextureToBuffer(cmd,color,read,0,pitch)&&dev.TransitionBuffer(cmd,read,BufferState::HostRead);
    }
    bool Read(IDevice& dev,std::vector<unsigned char>& pixels){
        pixels.resize(pitch*height);return dev.ReadBuffer(read,0,pixels.data(),pixels.size());
    }
    static bool Oracle(const std::vector<unsigned char>& pixels,const Words& table,unsigned& maxError){
        if(pixels.size()!=pitch*height||table.size()!=193+4*width*height)return false;
        maxError=0;
        for(unsigned i=0;i<width*height;++i){
            if(pixels[4*i+3]!=255)return false;
            for(unsigned c=0;c<3;++c){
                float e=table[193+4*i+3]?real(table[193+4*i+c])/3.14159265358979323846f:0.f;
                const int ref=int(255*std::pow(e/(1+e),1/2.2f)+.5f);
                maxError=(std::max)(maxError,unsigned(std::abs(ref-int(pixels[4*i+c]))));
            }
        }
        return maxError<=1;
    }
    static bool Save(const std::vector<unsigned char>& pixels,const std::string& path){
        std::ofstream f(path,std::ios::binary);f<<"P6\n"<<width<<" "<<height<<"\n255\n";
        for(unsigned i=0;i<width*height;++i)f.write(reinterpret_cast<const char*>(pixels.data()+i*4),3);
        return bool(f);
    }
    void Destroy(IDevice& dev){
        if(pipe)dev.Destroy(pipe);for(auto b:{vb,ib,cfg,read})if(b)dev.Destroy(b);
        if(color)dev.Destroy(color);if(depth)dev.Destroy(depth);
    }
};
