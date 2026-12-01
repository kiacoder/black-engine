#include "black_horizon_shadow_pages.h"
#include "black_math.h"
#include "shaders/black_horizon_shadow_sources.h"
#include "rhi_test_common.h"
#include "black_mesh_shadow_source_ranges.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <vector>
using namespace black::horizon;
using namespace black::rhi;
struct Vertex{float p[3],color[3];};
struct Rect{float x0,y0,x1,y1,z;};
// Decode positive binary16 values without a compiler-specific half type.
double half(std::uint16_t v){
    const int e=(v>>10)&31,m=v&1023;
    if((v&0x8000)||e==31)return -1;
    return e?std::ldexp(1.+m/1024.,e-15):std::ldexp(double(m),-24);
}
int main(int argc,char** argv){
    std::cout<<std::unitbuf;
    bool vk=argc>1&&std::string(argv[1])=="vulkan";
    const bool depthOnly=argc>2&&std::string(argv[2])=="depth-only";
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackShadowClipmap");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    DeviceDesc dd{};dd.nativeWindow=hwnd;dd.surfaceWidth=64;dd.surfaceHeight=64;dd.vsync=false;dd.gpuHint="nvidia";
    std::string err;auto dev=CreateDevice(vk?Api::Vulkan:Api::Direct3D,dd,err);
    if(!dev){std::cerr<<err;return 1;}auto& d=*dev;
    auto fail=[&](const char* msg){std::cerr<<msg<<": "<<d.LastError()<<"\n";return 1;};
    if(!d.SupportsSampledDepth32V1())return fail("sampled D32 capability");
    auto shader=[&](ShaderStage stage,const char* src,const char* entry,const char* target){
        return d.CreateShader(stage,src,std::strlen(src),entry,target);};
    auto vs=shader(ShaderStage::Vertex,vk?shaders::kShadowPageVertexGlsl:shaders::kShadowPageVertexHlsl,"VSMain","vs_5_0");
    if(depthOnly&&!d.SupportsDepthOnlyRegionPassV1())return fail("depth-only capability");
    ShaderHandle ps{};
    if(!depthOnly)ps=shader(ShaderStage::Pixel,vk?shaders::kShadowPagePixelGlsl:shaders::kShadowPagePixelHlsl,"PSMain","ps_5_0");
    auto rv=shader(ShaderStage::Vertex,vk?shaders::kShadowClipmapVertexGlsl:shaders::kShadowClipmapVertexHlsl,"VSMain","vs_5_0");
    auto rp=shader(ShaderStage::Pixel,vk?shaders::kShadowClipmapPixelGlsl:shaders::kShadowClipmapPixelHlsl,"PSMain","ps_5_0");
    PipelineDesc pd{};pd.vertexShader=vs;pd.pixelShader=ps;pd.renderTargetFormats[0]=TextureFormat::RGBA8_Unorm;
    pd.depthFormat=TextureFormat::Depth32_Float;
    if(depthOnly){
        pd.renderTargetCount=0;pd.renderTargetFormats[0]=TextureFormat::Unknown;
        auto bad=pd;bad.pixelShader=rp;if(d.CreatePipeline(bad))return fail("depth-only rejects pixel shader");
        bad=pd;bad.depthWrite=false;if(d.CreatePipeline(bad))return fail("depth-only rejects disabled depth write");
        bad=pd;bad.depthFormat=TextureFormat::Unknown;if(d.CreatePipeline(bad))return fail("depth-only requires D32");
    }
    auto casterPipe=d.CreatePipeline(pd);pd.renderTargetCount=1;
    const GraphicsResourceBindingV1 bindings[]={{3,GraphicsResourceKindV1::SampledTexture2D},{5,GraphicsResourceKindV1::UniformBuffer}};
    const GraphicsResourceLayoutV1 layout{1,bindings,2};
    pd.vertexShader=rv;pd.pixelShader=rp;pd.renderTargetFormats[0]=TextureFormat::RGBA16_Float;pd.graphicsResourceLayoutV1=&layout;
    auto receiverPipe=d.CreatePipeline(pd);
    if(!vs||(!depthOnly&&!ps)||!rv||!rp||!casterPipe||!receiverPipe)return fail("pipeline");
    DirectionalShadowDescV1 desc;desc.directionToLight={0,0,1};desc.finestTexelWorld=.03125;
    desc.pagesPerAxis=2;desc.levels=2;desc.receiverBounds={{-24,-24,-8},{24,24,8}};
    constexpr unsigned w=385,h=289,columns=4,rows=2,pages=8;
    const unsigned n=desc.pageTexels+2*desc.guardTexels,pitch=(w*8+255)&~255u;
    auto tex=[&](unsigned width,unsigned height,TextureFormat format,std::uint16_t usage){
        TextureDesc t{};t.width=width;t.height=height;t.format=format;t.usage=usage;return d.CreateTexture(t);};
    const auto rt=static_cast<std::uint16_t>(TextureUsage::RenderTarget);
    const auto depth=static_cast<std::uint16_t>(TextureUsage::DepthStencil);
    TextureHandle scratch{};if(!depthOnly)scratch=tex(n*columns,n*rows,TextureFormat::RGBA8_Unorm,rt);
    auto atlas=tex(n*columns,n*rows,TextureFormat::Depth32_Float,depth|static_cast<std::uint16_t>(TextureUsage::Sampled));
    auto hdr=tex(w,h,TextureFormat::RGBA16_Float,rt|static_cast<std::uint16_t>(TextureUsage::CopySource));
    auto receiverDepth=tex(w,h,TextureFormat::Depth32_Float,depth);
    if((!depthOnly&&!scratch)||!atlas||!hdr||!receiverDepth)return fail("textures");
    auto buffer=[&](std::uint64_t bytes,BufferUsage usage,MemoryResidency residency,const void* data=nullptr){
        BufferDesc b{};b.sizeBytes=bytes;b.usage=static_cast<std::uint16_t>(usage);b.residency=residency;b.initialData=data;return d.CreateBuffer(b);};
    const std::uint32_t indices[]={0,1,2,0,2,3};
    auto ib=buffer(sizeof(indices),BufferUsage::Index,MemoryResidency::HostVisible,indices);
    auto read=buffer(std::uint64_t(pitch)*h,BufferUsage::CopyDestination,MemoryResidency::Readback);
    if(!ib||!read)return fail("buffers");
    auto mesh=[&](const Rect& r){
        Vertex v[]={{{r.x0,r.y0,r.z},{}},{{r.x1,r.y0,r.z},{}},{{r.x1,r.y1,r.z},{}},{{r.x0,r.y1,r.z},{}}};
        return buffer(sizeof(v),BufferUsage::Vertex,MemoryResidency::HostVisible,v);};
    Rect plane{-24,-24,24,24,0};
    auto receiver=mesh(plane);if(!receiver)return fail("receiver");
    std::vector<Rect> rects={{-2.21f,-2.37f,2.13f,1.17f,4},
        {-1.7f,-1.2f,1.7f,2.4f,6},{-3.41f,-.53f,-2.18f,2.77f,-2},
        {-6.71f,2.33f,-3.27f,6.41f,5},{3.43f,-6.27f,6.19f,-3.13f,3}};
    if(depthOnly){
        // Direct depth readback: render the whole texture to .25, clear
        // a strict subrectangle, then prove all outside pixels survived.
        auto z=tex(64,32,TextureFormat::Depth32_Float,depth|static_cast<std::uint16_t>(TextureUsage::CopySource));
        auto rb=buffer(64*32*4,BufferUsage::CopyDestination,MemoryResidency::Readback);
        auto quad=mesh({-1,-1,1,1,.25f});
        if(!z||!rb||!quad)return fail("depth region fixture");
        auto cmd=d.BeginCommandList();if(!cmd)return fail("depth region begin");
        if(d.BeginDepthRegionPassV1(cmd,z,0,0,64,32))return fail("depth region rejects wrong state");
        if(!d.TransitionTexture(cmd,z,TextureState::DepthAttachment))return fail("depth region transition");
        if(d.BeginDepthRegionPassV1(cmd,z,0,0,0,32)||d.BeginDepthRegionPassV1(cmd,z,63,0,2,32)||
            d.BeginDepthRegionPassV1(cmd,z,UINT32_MAX,0,2,32)||d.BeginDepthRegionPassV1(cmd,hdr,0,0,1,1))
            return fail("depth region rejects invalid rectangle/attachment");
        if(!d.BeginDepthRegionPassV1(cmd,z,0,0,64,32))return fail("depth region initial");
        if(d.BeginDepthRegionPassV1(cmd,z,0,0,1,1))return fail("depth region rejects nested pass");
        const std::uint32_t rangeIndices[]={0,0,0,0,0,0,0,1,2,0,2,3};
        auto rangeBuffer=buffer(sizeof(rangeIndices),BufferUsage::Index,MemoryResidency::HostVisible,rangeIndices);
        if(!rangeBuffer)return fail("range index buffer");
        const auto identity=black::math::Identity();
        d.SetPipeline(cmd,casterPipe);d.SetPushConstants(cmd,identity.values.data(),64);
        d.BindVertexBuffer(cmd,quad,sizeof(Vertex));
        if(d.DrawIndexedRangeV1(cmd,rangeBuffer,12,3)||d.DrawIndexedRangeV1(cmd,rangeBuffer,1,3)||
           d.DrawIndexedRangeV1(cmd,rangeBuffer,6,0)||d.DrawIndexedRangeV1(cmd,quad,0,3)||
           !d.DrawIndexedRangeV1(cmd,rangeBuffer,6,6))return fail("validated indexed range");
        d.EndRenderPass(cmd);
        if(!d.TransitionTexture(cmd,z,TextureState::DepthAttachment)||
           !d.BeginDepthRegionPassV1(cmd,z,13,7,21,11))return fail("depth region selective clear");
        d.EndRenderPass(cmd);
        if(!d.TransitionTexture(cmd,z,TextureState::CopySource)||!d.TransitionBuffer(cmd,rb,BufferState::CopyDestination)||
           !d.CopyTextureToBuffer(cmd,z,rb,0,256)||!d.TransitionBuffer(cmd,rb,BufferState::HostRead))
            return fail("depth region copy");
        d.EndCommandList(cmd);auto f=d.Submit(cmd);if(!f||!d.WaitForValue(f))return fail("depth region submit");
        std::vector<float> values(64*32);
        if(!d.ReadBuffer(rb,0,values.data(),values.size()*4))return fail("depth region read");
        for(unsigned y=0;y<32;++y)for(unsigned x=0;x<64;++x)
            if(values[y*64+x]!=(x>=13&&x<34&&y>=7&&y<18?1.f:.25f))return fail("depth region preservation");
        std::cout<<"BEP038 direct_depth_texels=2048 cleared=231 preserved=1817 PASS\n";

        // S37: two visible halves separated by a fully clip-excluded quad.
        // Extra degenerate source triangles provide a realistic budget; no
        // leading/trailing gap is submitted. Compare direct D32 readbacks.
        const Vertex gapVertices[]={
            {{-1,-1,.25f},{}},{{0,-1,.25f},{}},{{0,1,.25f},{}},{{-1,1,.25f},{}},
            {{2,-1,.1f},{}},{{3,-1,.1f},{}},{{3,1,.1f},{}},{{2,1,.1f},{}},
            {{0,-1,.5f},{}},{{1,-1,.5f},{}},{{1,1,.5f},{}},{{0,1,.5f},{}}};
        std::uint32_t gapIndices[96]={0,1,2,0,2,3,4,5,6,4,6,7,8,9,10,8,10,11};
        auto gv=buffer(sizeof(gapVertices),BufferUsage::Vertex,MemoryResidency::HostVisible,gapVertices);
        auto gi=buffer(sizeof(gapIndices),BufferUsage::Index,MemoryResidency::HostVisible,gapIndices);
        if(!gv||!gi)return fail("gap buffers");
        std::vector<float> gapReference;
        for(unsigned batch=0;batch<2;++batch){
            cmd=d.BeginCommandList();if(!cmd||!d.TransitionTexture(cmd,z,TextureState::DepthAttachment)||
                !d.BeginDepthRegionPassV1(cmd,z,0,0,64,32))return fail("gap depth pass");
            d.SetPipeline(cmd,casterPipe);d.SetPushConstants(cmd,identity.values.data(),64);d.BindVertexBuffer(cmd,gv,sizeof(Vertex));
            black::mesh::ShadowSourceDrawBatchV1 b(96,batch!=0);unsigned calls=0;
            auto emit=[&](unsigned first,unsigned count){++calls;return d.DrawIndexedRangeV1(cmd,gi,first,count);};
            if(!b.Add(0,6,emit)||!b.Add(12,6,emit)||!b.Flush(emit)||calls!=(batch?1u:2u)||b.bridgedIndices!=(batch?6u:0u))return fail("gap batching");
            d.EndRenderPass(cmd);
            if(!d.TransitionTexture(cmd,z,TextureState::CopySource)||!d.TransitionBuffer(cmd,rb,BufferState::CopyDestination)||
               !d.CopyTextureToBuffer(cmd,z,rb,0,256)||!d.TransitionBuffer(cmd,rb,BufferState::HostRead))return fail("gap copy");
            d.EndCommandList(cmd);f=d.Submit(cmd);if(!f||!d.WaitForValue(f)||!d.ReadBuffer(rb,0,values.data(),values.size()*4))return fail("gap read");
            for(unsigned y=0;y<32;++y)for(unsigned x=0;x<64;++x)if(values[y*64+x]!=(x<32?.25f:.5f))return fail("gap depth oracle");
            if(!batch)gapReference=values;else if(values!=gapReference)return fail("gap equivalence");
        }
        d.Destroy(gv);d.Destroy(gi);std::cout<<"S37 gap_depth_texels=4096 draws=2->1 PASS\n";

        // S30: depth-only sampled alpha test, exact D32 oracle. The
        // horizontal 2x1 texture is [0,1], sampled bilinearly at LOD0.
        auto cv=shader(ShaderStage::Vertex,vk?shaders::kShadowMaskVertexGlsl:shaders::kShadowMaskVertexHlsl,"VSMain","vs_5_0");
        auto cp=shader(ShaderStage::Pixel,vk?shaders::kShadowMaskPixelGlsl:shaders::kShadowMaskPixelHlsl,"PSMain","ps_5_0");
        if(!cv||!cp)return fail("cutout shaders");
        const float normals[12]={0,0,1,0,0,1,0,0,1,0,0,1};
        const float uvs[8]={.25f,1.25f,1.25f,1.25f,1.25f,.25f,.25f,.25f};
        auto nb=buffer(sizeof(normals),BufferUsage::Vertex,MemoryResidency::HostVisible,normals);
        auto uvb=buffer(sizeof(uvs),BufferUsage::Vertex,MemoryResidency::HostVisible,uvs);
        // Retain the 1D reference and extend to an asymmetric 2D alpha texture.
        for(unsigned textureCase=0;textureCase<2;++textureCase){
        auto cutout=tex(2,textureCase?2:1,TextureFormat::RGBA8_SRGB,rt|static_cast<std::uint16_t>(TextureUsage::Sampled)|static_cast<std::uint16_t>(TextureUsage::CopyDestination));
        std::uint8_t bytes[512]={255,255,255,0,255,255,255,255};
        for(unsigned i=256;i<264;++i)bytes[i]=255;
        auto upload=buffer(sizeof(bytes),BufferUsage::CopySource,MemoryResidency::HostVisible,bytes);
        if(!nb||!uvb||!cutout||!upload)return fail("cutout resources");
        unsigned total=0,holes=0,covered=0,boundary=0;
        for(unsigned mode=0;mode<(textureCase?4u:2u);++mode){
            const GraphicsResourceBindingV1 cb[]={
                {3,GraphicsResourceKindV1::SampledTexture2D,GraphicsResourceStageV1::Fragment,
                 mode&1?GraphicsTextureAddressV1::Repeat:GraphicsTextureAddressV1::Clamp,mode&2?GraphicsTextureAddressV1::Repeat:GraphicsTextureAddressV1::Clamp},
                {5,GraphicsResourceKindV1::UniformBuffer}};
            const GraphicsResourceLayoutV1 cl{1,cb,2};
            PipelineDesc cd{};cd.vertexShader=cv;cd.pixelShader=cp;cd.renderTargetCount=0;
            cd.depthFormat=TextureFormat::Depth32_Float;cd.normalStreamV1=true;cd.texcoordStreamV1=true;
            cd.graphicsResourceLayoutV1=&cl;cd.depthAlphaTestV1=true;
            auto bad=cd;bad.depthAlphaTestV1=false;if(d.CreatePipeline(bad))return fail("cutout requires explicit flag");
            bad=cd;bad.graphicsResourceLayoutV1=nullptr;if(d.CreatePipeline(bad))return fail("cutout rejects missing layout");
            bad=cd;bad.texcoordStreamV1=false;if(d.CreatePipeline(bad))return fail("cutout rejects missing UV");
            bad=cd;bad.renderTargetCount=1;if(d.CreatePipeline(bad))return fail("cutout rejects color attachment");
            auto pipe=d.CreatePipeline(cd);if(!pipe)return fail("cutout pipeline");
            for(unsigned test=0;test<2;++test){
                const float factor=test?.5f:1.f,cutoff=test?.375f:.5f;
                float params[64]{};params[24]=factor;params[25]=cutoff;
                auto ubo=buffer(sizeof(params),BufferUsage::Uniform,MemoryResidency::HostVisible,params);
                if(!ubo)return fail("cutout material UBO");
                cmd=d.BeginCommandList();if(!cmd)return fail("cutout begin");
                if(mode==0&&test==0){
                    if(!d.TransitionTexture(cmd,cutout,TextureState::CopyDestination)||
                       !d.CopyBufferToTexture2DV1(cmd,upload,0,256,cutout)||
                       !d.TransitionTexture(cmd,cutout,TextureState::ShaderRead))return fail("cutout upload");
                }
                if(!d.TransitionTexture(cmd,z,TextureState::DepthAttachment)||
                   !d.BeginDepthRegionPassV1(cmd,z,0,0,64,32))return fail("cutout depth pass");
                d.SetPipeline(cmd,pipe);d.SetPushConstants(cmd,identity.values.data(),64);
                d.BindVertexBuffer(cmd,quad,sizeof(Vertex));d.BindIndexBuffer(cmd,ib);
                if(!d.BindNormalBuffer(cmd,nb,12)||!d.BindTexcoordBufferV1(cmd,uvb,8)||
                   !d.BindGraphicsTexture2DV1(cmd,3,cutout)||!d.BindGraphicsUniformBufferV1(cmd,5,ubo))return fail("cutout bindings");
                d.DrawIndexed(cmd,6);d.EndRenderPass(cmd);
                if(!d.TransitionTexture(cmd,z,TextureState::CopySource)||
                   !d.TransitionBuffer(cmd,rb,BufferState::CopyDestination)||
                   !d.CopyTextureToBuffer(cmd,z,rb,0,256)||!d.TransitionBuffer(cmd,rb,BufferState::HostRead))return fail("cutout readback copy");
                d.EndCommandList(cmd);f=d.Submit(cmd);if(!f||!d.WaitForValue(f))return fail("cutout submit");
                if(!d.ReadBuffer(rb,0,values.data(),values.size()*4))return fail("cutout readback");
                for(unsigned y=0;y<32;++y)for(unsigned x=0;x<64;++x){
                    const double u=.25+(x+.5)/64.,v=.25+(y+.5)/32.,q=u*2-.5,r=v*2-.5;
                    const int i=int(std::floor(q)),j=int(std::floor(r));const double t=q-i,s=r-j;
                    const auto index=[](int k,bool repeat){return repeat?(k%2+2)%2:std::clamp(k,0,1);};
                    const auto alpha=[&](int xx,int yy){return double(index(xx,mode&1)!=0||(textureCase&&index(yy,mode&2)!=0));};
                    const double coverage=((alpha(i,j)*(1-t)+alpha(i+1,j)*t)*(1-s)+
                        (alpha(i,j+1)*(1-t)+alpha(i+1,j+1)*t)*s)*factor;
                    const bool cast=coverage>=cutoff;
                    // The analytic bilinear oracle is real-valued; native UNORM
                    // filtering can quantize intermediate weights/results. Keep
                    // the original 1D oracle exact, and classify the 2D cases
                    // within one alpha code separately, requiring legal D32.
                    if(textureCase&&std::abs(coverage-cutoff)<=factor/255.){
                        if(values[y*64+x]!=.25f&&values[y*64+x]!=1.f)return fail("cutout boundary depth invalid");
                        ++boundary;continue;
                    }
                    if(values[y*64+x]!=(cast?.25f:1.f)){
                        std::cerr<<"S30 alpha oracle mode="<<mode<<" test="<<test<<" x="<<x<<" y="<<y<<" coverage="<<coverage<<" expected="<<(cast?.25f:1.f)<<" actual="<<values[y*64+x]<<"\n";return 1;}
                    ++total;if(cast)++covered;else ++holes;
                }
                d.Destroy(ubo);
            }
            d.Destroy(pipe);
        }
        std::cout<<"S31 texture_case="<<textureCase<<" cutout_depth_texels="<<total<<" covered="<<covered<<" holes="<<holes<<" boundary="<<boundary<<" PASS\n";
        d.Destroy(cutout);d.Destroy(upload);
        }
        d.Destroy(cv);d.Destroy(cp);d.Destroy(nb);d.Destroy(uvb);
        d.Destroy(rangeBuffer);d.Destroy(z);d.Destroy(rb);d.Destroy(quad);
    }
    std::uint64_t verified=0,skipped=0,counts[3]{},shadowCounts[3]{},partial=0;
    double maxError=0;
    for(unsigned frame=0;frame<3;++frame){
        if(frame==1){rects[0].x0+=1.5f;rects[0].x1+=1.5f;desc.cameraPosition={.3f,4.25f,0};}
        if(frame==2){desc.cameraPosition={-4.25f,-.3f,0};}
        std::vector<ShadowCasterV1> casters{{1,1,{{plane.x0,plane.y0,0},{plane.x1,plane.y1,0}}}};
        std::vector<BufferHandle> geometry{receiver};
        for(unsigned i=0;i<rects.size();++i){const auto& r=rects[i];
            casters.push_back({i+2,frame+1,{{r.x0,r.y0,r.z},{r.x1,r.y1,r.z}}});
            geometry.push_back(mesh(r));if(!geometry.back())return fail("mesh");}
        DirectionalShadowPlanV1 plan;
        if(!BuildDirectionalShadowPlanV1(desc,casters,plan)||plan.pages.size()!=pages)return fail("plan");
        const std::array<unsigned,8> permutations[3]={{6,0,4,3,7,1,5,2},{1,7,3,5,0,4,2,6},{7,6,5,4,3,2,1,0}};
        auto slots=permutations[frame];
        if(frame==1){slots[0]=UINT32_MAX;slots[2]=UINT32_MAX;}
        if(frame==2){for(unsigned i=0;i<4;++i)slots[i]=UINT32_MAX;slots[4]=UINT32_MAX;}
        ShadowClipmapTableV1 table;
        if(!PackShadowClipmapTableV1(plan,slots,columns,rows,1,1.e-5f,table))return fail("table pack");
        auto before=table;
        auto bad=slots;bad[0]=bad[1]=0;
        if(PackShadowClipmapTableV1(plan,bad,columns,rows,1,1.e-5f,table)||std::memcmp(&table,&before,sizeof(table)))return fail("duplicate slot transactional");
        bad=slots;bad[0]=pages;
        if(PackShadowClipmapTableV1(plan,bad,columns,rows,1,1.e-5f,table)||std::memcmp(&table,&before,sizeof(table)))return fail("invalid slot transactional");
        auto cmd=d.BeginCommandList();if(!cmd)return fail("begin shadows");
        const float clear[4]={0,0,0,1};
        for(unsigned p=0;p<pages;++p)if(slots[p]!=UINT32_MAX){
            std::array<double,16> matrix;
            if(!DirectionalShadowPageMatrixV1(plan,p,matrix))return fail("page matrix");
            float m[16];for(unsigned j=0;j<16;++j)m[j]=float(matrix[j]);
            if(!d.TransitionTexture(cmd,atlas,TextureState::DepthAttachment))return fail("atlas transition");
            if(depthOnly){
                if(!d.BeginDepthRegionPassV1(cmd,atlas,slots[p]%columns*n,slots[p]/columns*n,n,n))return fail("depth-only atlas region");
            }else if(!d.TransitionTexture(cmd,scratch,TextureState::ColorAttachment)||
                !d.BeginTextureRegionPassV1(cmd,scratch,atlas,slots[p]%columns*n,slots[p]/columns*n,n,n,clear))return fail("atlas region");
            d.SetPipeline(cmd,casterPipe);d.SetPushConstants(cmd,m,64);d.BindIndexBuffer(cmd,ib);
            for(auto i:ShadowPageCastersV1(plan,p)){d.BindVertexBuffer(cmd,geometry[i],sizeof(Vertex));d.DrawIndexed(cmd,6);}
            d.EndRenderPass(cmd);
        }
        if(!d.TransitionTexture(cmd,atlas,TextureState::ShaderRead))return fail("atlas state");
        d.EndCommandList(cmd);auto fence=d.Submit(cmd);if(!fence||!d.WaitForValue(fence))return fail("submit atlas");
        // Camera is independent of the clipmap anchor and oblique to the plane.
        const black::math::Vec3 eye{.31f+.27f*frame,-.27f+.13f*frame,10};
        const auto view=black::math::LookAtRH(eye,{.2f,.1f,0},{0,1,0});
        const auto projection=black::math::PerspectiveFovRH(1.3f,float(w)/h,.1f,100.f);
        const auto camera=black::math::Multiply(view,projection);
        for(unsigned mode=1;mode<=2;++mode){
            if(!PackShadowClipmapTableV1(plan,slots,columns,rows,mode,1.e-5f,table))return fail("sampling table");
            auto u=buffer(sizeof(table),BufferUsage::Uniform,MemoryResidency::HostVisible,&table);
            if(!u)return fail("uniform");
            cmd=d.BeginCommandList();if(!cmd)return fail("receiver begin");
            if(!d.TransitionBuffer(cmd,read,BufferState::CopyDestination)||
                !d.TransitionTexture(cmd,hdr,TextureState::ColorAttachment)||
                !d.TransitionTexture(cmd,receiverDepth,TextureState::DepthAttachment)||
                !d.BeginTextureRenderPass(cmd,hdr,receiverDepth,clear))return fail("receiver pass");
            d.SetViewport(cmd,w,h);d.SetPipeline(cmd,receiverPipe);d.SetPushConstants(cmd,camera.values.data(),64);
            if(!d.BindGraphicsTexture2DV1(cmd,3,atlas)||!d.BindGraphicsUniformBufferV1(cmd,5,u))return fail("receiver bindings");
            d.BindVertexBuffer(cmd,receiver,sizeof(Vertex));d.BindIndexBuffer(cmd,ib);d.DrawIndexed(cmd,6);d.EndRenderPass(cmd);
            if(!d.TransitionTexture(cmd,hdr,TextureState::CopySource)||
                !d.CopyTextureToBuffer(cmd,hdr,read,0,pitch)||
                !d.TransitionBuffer(cmd,read,BufferState::HostRead))return fail("copy");
            d.EndCommandList(cmd);fence=d.Submit(cmd);if(!fence||!d.WaitForValue(fence))return fail("submit receiver");
            std::vector<std::uint8_t> raw(std::size_t(pitch)*h);
            if(!d.ReadBuffer(read,0,raw.data(),raw.size()))return fail("read");
            unsigned frameCounts[3]{},frameDark=0;
            for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){
                // Independent CPU ray-plane intersection from camera basis.
                double dir[3]{};
                const double vx=(2*(x+.5)/w-1)/projection.at(0,0),vy=(1-2*(y+.5)/h)/projection.at(1,1);
                for(unsigned j=0;j<3;++j)dir[j]=vx*view.at(j,0)+vy*view.at(j,1)-view.at(j,2);
                const double t=-eye.z/dir[2],wx=eye.x+t*dir[0],wy=eye.y+t*dir[1];
                // With sun +Z, light X=world Y, light Y=world X.
                int selected=-1;bool ambiguous=false;int px=0,py=0;
                for(unsigned p=0;p<pages;++p){
                    const auto& a=plan.pages[p];
                    if(slots[p]==UINT32_MAX||wy<a.minX||wy>=a.maxX||wx<a.minY||wx>=a.maxY)continue;
                    selected=int(p);
                    const double tx=(wy-a.minX)/a.texelWorld+desc.guardTexels,
                        ty=(a.maxY-wx)/a.texelWorld+desc.guardTexels;
                    px=int(std::floor(tx));py=int(std::floor(ty));
                    ambiguous=std::abs(tx-std::round(tx))<.001||std::abs(ty-std::round(ty))<.001;
                    break;
                }
                // Exclude explicitly near grid-boundary samples where float
                // raster interpolation may legally choose the adjacent texel.
                for(const auto& a:plan.pages)if(std::abs(wy-a.minX)<.00004||std::abs(wy-a.maxX)<.00004||
                    std::abs(wx-a.minY)<.00004||std::abs(wx-a.maxY)<.00004)ambiguous=true;
                if(ambiguous){++skipped;continue;}
                unsigned cls=selected<0?2:plan.pages[selected].key.level;
                int visible=0,taps=0,radius=mode==2?1:0;
                if(selected<0){visible=taps=1;}
                else{
                    const auto& a=plan.pages[selected];
                    for(int j=-radius;j<=radius;++j)for(int i=-radius;i<=radius;++i){
                        const double sy=a.minX-a.guardWorld+(px+i+.5)*a.texelWorld,
                            sx=a.maxY+a.guardWorld-(py+j+.5)*a.texelWorld;
                        bool blocked=false;
                        for(const auto& r:rects)if(r.z>0&&sx>r.x0&&sx<r.x1&&sy>r.y0&&sy<r.y1)blocked=true;
                        visible+=!blocked;++taps;
                    }
                }
                const double vis=double(visible)/taps,expected[]={.125+2*vis,.25+vis,.5+.5*vis,cls==0?1.:cls==1?.5:.25};
                std::uint16_t pixel[4];std::memcpy(pixel,raw.data()+std::size_t(y)*pitch+x*8,8);
                for(unsigned k=0;k<4;++k){
                    const double got=half(pixel[k]),error=std::abs(got-expected[k]);maxError=(std::max)(maxError,error);
                    if(got<0||error>(k==3?0.:.001)){
                        std::cerr<<"clipmap oracle frame="<<frame<<" mode="<<mode<<" x="<<x<<" y="<<y<<" channel="<<k
                            <<" selected="<<selected<<" world="<<wx<<","<<wy<<" got="<<got<<" expected="<<expected[k]<<"\n";return 1;
                    }
                }
                ++verified;++counts[cls];++frameCounts[cls];
                if(visible==0){++shadowCounts[cls];++frameDark;}if(visible&&visible<taps)++partial;
            }
            std::cout<<"BEP030 frame="<<frame<<" mode="<<mode<<" fine="<<frameCounts[0]<<" coarse="<<frameCounts[1]
                <<" missing="<<frameCounts[2]<<" fully_shadowed="<<frameDark<<" PASS\n";
            d.Destroy(u);
        }
        for(unsigned i=1;i<geometry.size();++i)d.Destroy(geometry[i]);
    }
    if(!counts[0]||!counts[1]||!counts[2]||!shadowCounts[0]||!shadowCounts[1]||!partial)return fail("nontrivial coverage");
    std::cout<<"BEP030 verified="<<verified<<" boundary_excluded="<<skipped<<" fine="<<counts[0]<<" coarse="<<counts[1]
        <<" missing="<<counts[2]<<" fine_shadowed="<<shadowCounts[0]<<" coarse_shadowed="<<shadowCounts[1]
        <<" partial="<<partial<<" max_hdr_abs="<<maxError<<" PASS\n";
    d.Destroy(receiver);d.Destroy(ib);d.Destroy(read);if(scratch)d.Destroy(scratch);d.Destroy(atlas);d.Destroy(hdr);d.Destroy(receiverDepth);
    d.Destroy(receiverPipe);d.Destroy(casterPipe);d.Destroy(vs);if(ps)d.Destroy(ps);d.Destroy(rv);d.Destroy(rp);return 0;
}
