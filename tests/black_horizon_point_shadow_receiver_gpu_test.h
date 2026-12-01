#pragma once
// Standalone hard-visibility fixture for the existing LS004 depth raster.
static bool receiverOracle(IDevice& device,const PointShadowAtlasLayoutV1& l,TextureHandle atlas,bool erased,bool soft=false){
    using namespace black::horizon::shaders;
    PointShadowDescV1 desc;desc.lightId=1;desc.position={2,-3,4};desc.radius=16;desc.nearPlane=.125f;
    PointShadowAtlasDescV1 ad;PointShadowAtlasStateV1 state;
    if(!InitPointShadowAtlasV1(ad,1,state)||state.layout!=l)return false;
    constexpr unsigned slots[]{0,7,8,17,32,47};
    std::vector<PointShadowFaceRequestV1> requests;std::vector<PointShadowAtlasAssignmentV1> assignments;
    // Fixed test slots are populated by the preceding GPU raster submission.
    state.lastSubmitFence=1;
    for(unsigned f=0;f<6;++f){
        if(erased&&f==4)continue; // missing face must fail open
        PointShadowFaceRequestV1 request{1,1,f};
        state.slots[slots[f]]={request,1,1};
        requests.push_back(request);assignments.push_back({{1,1,slots[f]},false});
    }
    struct alignas(16) Uniform {PointShadowReceiverTableV1 table;std::array<std::array<float,4>,48> points;std::array<unsigned char,176> padding;};
    static_assert(sizeof(Uniform)==1024);
    Uniform u{};
    if(!PackPointShadowReceiverTableV1(desc,state,requests,assignments,.0002f,u.table))return false;
    auto invalid=assignments;invalid[0].handle.generation=2;
    auto unchanged=u.table;
    if(PackPointShadowReceiverTableV1(desc,state,requests,invalid,.0002f,unchanged)||unchanged.slots!=u.table.slots)return false;
    if(PackPointShadowReceiverTableV1(desc,state,requests,assignments,-1.f,unchanged))return false;
    u.table.projection[3]=soft?1.f:0.f;
    std::array<double,48> expected{};
    const double g=1.0+2.0*desc.guardTexels/desc.faceTexels;
    for(unsigned row=0;row<8;++row)for(unsigned f=0;f<6;++f){
        double x=.5,y=.4,z=1;bool lit=true;
        switch(row){
        case 1:z=3+f*.25;lit=false;break;
        case 2:x=.2;y=.3;z=3+f*.25;break;
        case 3:x=.2;y=.3;z=6;lit=false;break;
        case 4:x=.05;y=.05;z=6;break;
        case 5:z=.05;break;
        case 6:z=20;break;
        case 7:z=2+f*.25+.0001;break;
        }
        double visibility=lit?1.0:0.0;
        if(soft&&(row==2||row==7)){
            x=(78.0+(row==2?-.25:.25))/260.0;y=.4;z=3+f*.25;visibility=row==2?.75:.25;
        }
        const double a=(2*x-1)*z*g,b=(1-2*y)*z*g;
        double w[3]{};
        switch(f){case 0:w[0]=z;w[1]=b;w[2]=-a;break;case 1:w[0]=-z;w[1]=b;w[2]=a;break;
        case 2:w[0]=a;w[1]=z;w[2]=-b;break;case 3:w[0]=a;w[1]=-z;w[2]=b;break;
        case 4:w[0]=a;w[1]=b;w[2]=z;break;default:w[0]=-a;w[1]=b;w[2]=-z;break;}
        const unsigned i=row*6+f;
        u.points[i]={float(w[0]+desc.position[0]),float(w[1]+desc.position[1]),float(w[2]+desc.position[2]),0};
        expected[i]=erased&&(f==2||f==4)?1.0:visibility;
    }
    const bool vk=device.Api()==Api::Vulkan;
    const char* vs=vk?kShadowPageVertexGlsl:kShadowPageVertexHlsl;
    const char* ps=vk?kPointShadowReceiverPixelGlsl:kPointShadowReceiverPixelHlsl;
    auto v=device.CreateShader(ShaderStage::Vertex,vs,std::strlen(vs),"VSMain","vs_5_0");
    auto p=device.CreateShader(ShaderStage::Pixel,ps,std::strlen(ps),"PSMain","ps_5_0");
    GraphicsResourceBindingV1 bindings[]={{3,GraphicsResourceKindV1::SampledTexture2D},{5,GraphicsResourceKindV1::UniformBuffer}};
    GraphicsResourceLayoutV1 layout{1,bindings,2};
    PipelineDesc pd{};pd.vertexShader=v;pd.pixelShader=p;pd.renderTargetFormats[0]=TextureFormat::RGBA8_Unorm;pd.depthFormat=TextureFormat::Depth32_Float;pd.graphicsResourceLayoutV1=&layout;
    auto pipe=(v&&p)?device.CreatePipeline(pd):PipelineHandle{};
    if(v)device.Destroy(v);if(p)device.Destroy(p);
    constexpr float verts[]{-1,-1,.5,1,1,1,3,-1,.5,1,1,1,-1,3,.5,1,1,1};
    constexpr std::uint32_t idx[]{0,1,2};
    auto makeBuffer=[&](std::uint64_t size,BufferUsage usage,const void* data,MemoryResidency residency=MemoryResidency::DeviceLocal){
        BufferDesc b{};b.sizeBytes=size;b.usage=std::uint16_t(usage);b.initialData=data;b.residency=residency;return device.CreateBuffer(b);};
    auto vb=makeBuffer(sizeof(verts),BufferUsage::Vertex,verts),ib=makeBuffer(sizeof(idx),BufferUsage::Index,idx),
        ub=makeBuffer(sizeof(u),BufferUsage::Uniform,&u,MemoryResidency::HostVisible),
        read=makeBuffer(256*8,BufferUsage::CopyDestination,nullptr,MemoryResidency::Readback);
    TextureDesc td{};td.width=6;td.height=8;td.format=TextureFormat::RGBA8_Unorm;td.usage=std::uint16_t(TextureUsage::RenderTarget)|std::uint16_t(TextureUsage::CopySource);
    auto color=device.CreateTexture(td);td.format=TextureFormat::Depth32_Float;td.usage=std::uint16_t(TextureUsage::DepthStencil);auto depth=device.CreateTexture(td);
    bool ok=pipe&&vb&&ib&&ub&&read&&color&&depth;
    if(ok){
        auto cmd=device.BeginCommandList();ok=bool(cmd);
        if(ok){
            constexpr float clear[4]={1,0,1,0},identity[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
            ok=device.TransitionTexture(cmd,color,TextureState::ColorAttachment)&&device.TransitionTexture(cmd,depth,TextureState::DepthAttachment)
                &&device.BeginTextureRenderPass(cmd,color,depth,clear);
            if(ok){
                device.SetViewport(cmd,6,8);device.SetPipeline(cmd,pipe);device.SetPushConstants(cmd,identity,sizeof(identity));
                ok=device.BindGraphicsTexture2DV1(cmd,3,atlas)&&device.BindGraphicsUniformBufferV1(cmd,5,ub);
                if(ok){device.BindVertexBuffer(cmd,vb,24);device.BindIndexBuffer(cmd,ib);device.DrawIndexed(cmd,3);}
                device.EndRenderPass(cmd);
            }
            ok=ok&&device.TransitionTexture(cmd,color,TextureState::CopySource)&&device.TransitionBuffer(cmd,read,BufferState::CopyDestination)
                &&device.CopyTextureToBuffer(cmd,color,read,0,256)&&device.TransitionBuffer(cmd,read,BufferState::HostRead);
            device.EndCommandList(cmd);
            if(ok){auto f=device.Submit(cmd);ok=f&&device.WaitForValue(f);}
        }
    }
    std::array<unsigned char,256*8> pixels{};ok=ok&&device.ReadBuffer(read,0,pixels.data(),pixels.size());
    unsigned wrong=0,lit=0,shadow=0,partial=0;
    if(ok)for(unsigned i=0;i<48;++i){
        auto px=pixels.data()+i/6*256+i%6*4;
        if(expected[i]==1)++lit;else if(expected[i]==0)++shadow;else ++partial;
        if(std::abs(int(px[0])-255*expected[i])>1.1||std::abs(int(px[1])-191.25*expected[i])>1.1||std::abs(int(px[2])-64)>1||px[3]!=255){
            ++wrong;std::cerr<<"receiver mismatch "<<i<<" got "<<int(px[0])<<","<<int(px[1])<<","<<int(px[2])<<","<<int(px[3])<<" expected lit="<<expected[i]<<"\n";
        }
    }
    std::cout<<"receiver erased="<<erased<<" pcf="<<soft<<" lit="<<lit<<" shadow="<<shadow<<" partial="<<partial<<" wrong="<<wrong<<"\n";
    if(!ok)std::cerr<<"receiver API error: "<<device.LastError()<<"\n";
    if(pipe)device.Destroy(pipe);for(auto h:{vb,ib,ub,read})if(h)device.Destroy(h);
    if(color)device.Destroy(color);if(depth)device.Destroy(depth);
    return ok&&!wrong;
}
