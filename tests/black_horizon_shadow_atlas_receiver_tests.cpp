#include "black_horizon_shadow_pages.h"
#include "shaders/black_horizon_shadow_sources.h"
#include "rhi_test_common.h"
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
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackShadowAtlasReceiver");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    DeviceDesc dd{};dd.nativeWindow=hwnd;dd.surfaceWidth=64;dd.surfaceHeight=64;dd.vsync=false;dd.gpuHint="nvidia";
    std::string err;auto dev=CreateDevice(vk?Api::Vulkan:Api::Direct3D,dd,err);
    if(!dev){std::cerr<<err;return 1;}auto& d=*dev;
    auto fail=[&](const char* msg){std::cerr<<msg<<": "<<d.LastError()<<"\n";return 1;};
    if(!d.SupportsSampledDepth32V1())return fail("sampled D32 capability");
    auto shader=[&](ShaderStage stage,const char* src,const char* entry,const char* target){
        return d.CreateShader(stage,src,std::strlen(src),entry,target);};
    auto vs=shader(ShaderStage::Vertex,vk?shaders::kShadowPageVertexGlsl:shaders::kShadowPageVertexHlsl,"VSMain","vs_5_0");
    auto ps=shader(ShaderStage::Pixel,vk?shaders::kShadowPagePixelGlsl:shaders::kShadowPagePixelHlsl,"PSMain","ps_5_0");
    auto rs=shader(ShaderStage::Pixel,vk?shaders::kShadowReceiverPixelGlsl:shaders::kShadowReceiverPixelHlsl,"PSMain","ps_5_0");
    PipelineDesc pd{};pd.vertexShader=vs;pd.pixelShader=ps;pd.renderTargetFormats[0]=TextureFormat::RGBA8_Unorm;
    pd.depthFormat=TextureFormat::Depth32_Float;auto casterPipe=d.CreatePipeline(pd);
    const GraphicsResourceBindingV1 bindings[]={{3,GraphicsResourceKindV1::SampledTexture2D},{5,GraphicsResourceKindV1::UniformBuffer}};
    const GraphicsResourceLayoutV1 layout{1,bindings,2};
    pd.pixelShader=rs;pd.renderTargetFormats[0]=TextureFormat::RGBA16_Float;pd.graphicsResourceLayoutV1=&layout;
    auto receiverPipe=d.CreatePipeline(pd);
    auto as=shader(ShaderStage::Pixel,vk?shaders::kShadowAtlasReceiverPixelGlsl:shaders::kShadowAtlasReceiverPixelHlsl,"PSMain","ps_5_0");
    pd.pixelShader=as;auto atlasPipe=d.CreatePipeline(pd);
    if(!as||!atlasPipe)return fail("atlas receiver pipeline");
    if(!vs||!ps||!rs||!casterPipe||!receiverPipe)return fail("pipeline");
    DirectionalShadowDescV1 desc;desc.directionToLight={0,0,1};desc.finestTexelWorld=.03125;
    desc.pagesPerAxis=2;desc.levels=1;desc.receiverBounds={{-8,-8,-8},{8,8,8}};
    const unsigned n=desc.pageTexels+2*desc.guardTexels,pages=4,pitch=(n*8+255)&~255u;
    const std::uint64_t stride=(std::uint64_t(pitch)*n+511)&~511ull;
    auto tex=[&](TextureFormat format,std::uint16_t usage){
        TextureDesc t{};t.width=n;t.height=n;t.format=format;t.usage=usage;return d.CreateTexture(t);};
    const auto rt=static_cast<std::uint16_t>(TextureUsage::RenderTarget);
    const auto depth=static_cast<std::uint16_t>(TextureUsage::DepthStencil);
    auto scratch=tex(TextureFormat::RGBA8_Unorm,rt);
    auto hdr=tex(TextureFormat::RGBA16_Float,rt|static_cast<std::uint16_t>(TextureUsage::CopySource));
    auto receiverDepth=tex(TextureFormat::Depth32_Float,depth);
    const unsigned full=2*desc.pageTexels,fullPitch=(full*8+255)&~255u;
    auto bigTex=[&](unsigned size,TextureFormat format,std::uint16_t usage){
        TextureDesc t{};t.width=t.height=size;t.format=format;t.usage=usage;return d.CreateTexture(t);};
    auto atlas=bigTex(2*n,TextureFormat::Depth32_Float,depth|static_cast<std::uint16_t>(TextureUsage::Sampled));
    auto atlasScratch=bigTex(2*n,TextureFormat::RGBA8_Unorm,rt);
    auto fullHdr=bigTex(full,TextureFormat::RGBA16_Float,rt|static_cast<std::uint16_t>(TextureUsage::CopySource));
    auto fullDepth=bigTex(full,TextureFormat::Depth32_Float,depth);
    if(!atlas||!atlasScratch||!fullHdr||!fullDepth)return fail("atlas textures");
    std::vector<TextureHandle> maps;
    // Intentionally omit CopySource: tests sampled-depth store semantics.
    for(unsigned i=0;i<pages;++i)maps.push_back(tex(TextureFormat::Depth32_Float,depth|static_cast<std::uint16_t>(TextureUsage::Sampled)));
    if(!scratch||!hdr||!receiverDepth||std::any_of(maps.begin(),maps.end(),[](auto h){return !h;}))return fail("textures");
    auto buffer=[&](std::uint64_t bytes,BufferUsage usage,MemoryResidency residency,const void* data=nullptr){
        BufferDesc b{};b.sizeBytes=bytes;b.usage=static_cast<std::uint16_t>(usage);b.residency=residency;b.initialData=data;return d.CreateBuffer(b);};
    const std::uint32_t indices[]={0,1,2,0,2,3};
    auto ib=buffer(sizeof(indices),BufferUsage::Index,MemoryResidency::HostVisible,indices);
    auto read=buffer(stride*pages,BufferUsage::CopyDestination,MemoryResidency::Readback);
    auto fullRead=buffer(std::uint64_t(fullPitch)*full,BufferUsage::CopyDestination,MemoryResidency::Readback);
    if(!fullRead)return fail("atlas readback");
    std::uint64_t exactPixels=0,missingPixels=0;
    BufferHandle params[3]{};
    for(unsigned mode=0;mode<3;++mode){float data[64]{};data[0]=float(mode);data[1]=1.e-5f;data[2]=float(n);
        params[mode]=buffer(sizeof(data),BufferUsage::Uniform,MemoryResidency::HostVisible,data);}
    if(!ib||!read||!params[0]||!params[1]||!params[2])return fail("buffers");
    auto mesh=[&](const Rect& r){
        Vertex v[]={{{r.x0,r.y0,r.z},{}},{{r.x1,r.y0,r.z},{}},{{r.x1,r.y1,r.z},{}},{{r.x0,r.y1,r.z},{}}};
        return buffer(sizeof(v),BufferUsage::Vertex,MemoryResidency::HostVisible,v);};
    Rect plane{-8,-8,8,8,0};
    auto receiver=mesh(plane);if(!receiver)return fail("receiver");
    std::vector<Rect> rects={{-1.21f,-2.37f,2.13f,1.17f,4},
        {-.7f,-1.2f,1.7f,2.4f,6},{-3.41f,-.53f,-2.18f,2.77f,-2}};
    std::vector<std::uint16_t> initialHard;
    std::uint64_t oracleCount=0,partial=0,shadowed=0,lit=0,seams=0;
    double maxError=0;
    for(unsigned frame=0;frame<3;++frame){
        if(frame==1){rects[0].x0+=1.5f;rects[0].x1+=1.5f;rects[1].y0-=1.2f;rects[1].y1-=1.2f;}
        if(frame==2)rects.clear();
        std::vector<ShadowCasterV1> casters{{1,1,{{plane.x0,plane.y0,0},{plane.x1,plane.y1,0}}}};
        std::vector<BufferHandle> geometry{receiver};
        for(unsigned i=0;i<rects.size();++i){
            const auto& r=rects[i];casters.push_back({i+2,frame+1,{{r.x0,r.y0,r.z},{r.x1,r.y1,r.z}}});
            geometry.push_back(mesh(r));if(!geometry.back())return fail("mesh");}
        DirectionalShadowPlanV1 plan;
        if(!BuildDirectionalShadowPlanV1(desc,casters,plan)||plan.pages.size()!=pages)return fail("plan");
        std::vector<std::array<float,16>> matrices(pages);
        for(unsigned i=0;i<pages;++i){
            std::array<double,16> m;
            if(!DirectionalShadowPageMatrixV1(plan,i,m))return fail("matrix");
            for(unsigned j=0;j<16;++j)matrices[i][j]=float(m[j]);
        }
        // Repack all four logical pages differently each frame.
        const std::array<unsigned,4> permutations[3]={{2,0,3,1},{1,3,0,2},{3,2,1,0}};
        const auto slots=permutations[frame];
        auto window=plan;
        window.pages[0].minX=plan.pages[0].minX;
        window.pages[0].minY=plan.pages[0].minY;
        window.pages[0].maxX=plan.pages[3].maxX;
        window.pages[0].maxY=plan.pages[3].maxY;
        window.pages[0].guardWorld=0;
        std::array<double,16> wm;
        if(!DirectionalShadowPageMatrixV1(window,0,wm))return fail("receiver window matrix");
        std::array<float,16> fullMatrix;for(unsigned i=0;i<16;++i)fullMatrix[i]=float(wm[i]);
        auto cmd=d.BeginCommandList();if(!cmd)return fail("begin shadows");
        const float clear[4]={0,0,0,1};
        if(!d.TransitionTexture(cmd,scratch,TextureState::ColorAttachment))return fail("scratch state");
        for(unsigned p=0;p<pages;++p){
            if(!d.TransitionTexture(cmd,maps[p],TextureState::DepthAttachment)||
                !d.BeginTextureRenderPass(cmd,scratch,maps[p],clear))return fail("shadow pass");
            d.SetViewport(cmd,n,n);d.SetPipeline(cmd,casterPipe);d.SetPushConstants(cmd,matrices[p].data(),64);d.BindIndexBuffer(cmd,ib);
            for(auto i:ShadowPageCastersV1(plan,p)){d.BindVertexBuffer(cmd,geometry[i],sizeof(Vertex));d.DrawIndexed(cmd,6);}
            d.EndRenderPass(cmd);
            if(!d.TransitionTexture(cmd,maps[p],TextureState::ShaderRead))return fail("shadow shader state");
        }
        if(!d.TransitionTexture(cmd,atlasScratch,TextureState::ColorAttachment)||
            !d.TransitionTexture(cmd,atlas,TextureState::DepthAttachment))return fail("atlas states");
        for(unsigned p=0;p<pages;++p){
            if(!d.TransitionTexture(cmd,atlasScratch,TextureState::ColorAttachment)||
                !d.TransitionTexture(cmd,atlas,TextureState::DepthAttachment)||
                !d.BeginTextureRegionPassV1(cmd,atlasScratch,atlas,slots[p]%2*n,slots[p]/2*n,n,n,clear))return fail("atlas region");
            d.SetPipeline(cmd,casterPipe);d.SetPushConstants(cmd,matrices[p].data(),64);d.BindIndexBuffer(cmd,ib);
            for(auto i:ShadowPageCastersV1(plan,p)){d.BindVertexBuffer(cmd,geometry[i],sizeof(Vertex));d.DrawIndexed(cmd,6);}
            d.EndRenderPass(cmd);
        }
        if(!d.TransitionTexture(cmd,atlas,TextureState::ShaderRead))return fail("atlas shader state");
        d.EndCommandList(cmd);auto fence=d.Submit(cmd);if(!fence||!d.WaitForValue(fence))return fail("submit shadows");
        std::vector<std::uint16_t> off;
        for(unsigned mode=0;mode<3;++mode){
            cmd=d.BeginCommandList();if(!cmd)return fail("begin receiver");
            if(!d.TransitionBuffer(cmd,read,BufferState::CopyDestination)||
                !d.TransitionTexture(cmd,receiverDepth,TextureState::DepthAttachment))return fail("receiver state");
            for(unsigned p=0;p<pages;++p){
                if(!d.TransitionTexture(cmd,hdr,TextureState::ColorAttachment)||
                    !d.BeginTextureRenderPass(cmd,hdr,receiverDepth,clear))return fail("receiver pass");
                d.SetViewport(cmd,n,n);d.SetPipeline(cmd,receiverPipe);d.SetPushConstants(cmd,matrices[p].data(),64);
                if(!d.BindGraphicsTexture2DV1(cmd,3,maps[p])||!d.BindGraphicsUniformBufferV1(cmd,5,params[mode]))return fail("receiver bindings");
                d.BindVertexBuffer(cmd,receiver,sizeof(Vertex));d.BindIndexBuffer(cmd,ib);d.DrawIndexed(cmd,6);d.EndRenderPass(cmd);
                if(!d.TransitionTexture(cmd,hdr,TextureState::CopySource)||
                    !d.CopyTextureToBuffer(cmd,hdr,read,stride*p,pitch))return fail("HDR copy");
            }
            if(!d.TransitionBuffer(cmd,read,BufferState::HostRead))return fail("host state");
            d.EndCommandList(cmd);fence=d.Submit(cmd);if(!fence||!d.WaitForValue(fence))return fail("receiver submit");
            std::vector<std::uint8_t> raw(stride*pages);
            if(!d.ReadBuffer(read,0,raw.data(),raw.size()))return fail("HDR read");
            std::vector<std::uint16_t> pixels(std::size_t(pages)*n*n*4);
            for(unsigned p=0;p<pages;++p)for(unsigned y=0;y<n;++y)
                std::memcpy(pixels.data()+(std::size_t(p)*n*n+std::size_t(y)*n)*4,raw.data()+stride*p+pitch*y,n*8);
            // A single receiver draw covers the entire logical window.
            // GPU selects logical page from pixel position, reads the table,
            // and addresses the shuffled physical slot. Missing slot sentinel
            // deliberately tested with a shadowed region, not an empty page.
            for(unsigned missing=0;missing<=(mode&&frame==0?1u:0u);++missing){
                struct alignas(16) Table{float params[4];std::uint32_t slots[4];std::uint32_t pad[56];};
                Table table{};table.params[0]=float(mode);table.params[1]=1.e-5f;
                table.params[2]=float(n);table.params[3]=float(desc.guardTexels);
                for(unsigned p=0;p<pages;++p)table.slots[p]=slots[p];
                if(missing)table.slots[0]=UINT32_MAX;
                auto u=buffer(sizeof(table),BufferUsage::Uniform,MemoryResidency::HostVisible,&table);
                if(!u)return fail("page table");
                cmd=d.BeginCommandList();if(!cmd)return fail("begin atlas receiver");
                if(!d.TransitionBuffer(cmd,fullRead,BufferState::CopyDestination)||
                    !d.TransitionTexture(cmd,fullHdr,TextureState::ColorAttachment)||
                    !d.TransitionTexture(cmd,fullDepth,TextureState::DepthAttachment)||
                    !d.BeginTextureRenderPass(cmd,fullHdr,fullDepth,clear))return fail("full receiver pass");
                d.SetViewport(cmd,full,full);d.SetPipeline(cmd,atlasPipe);d.SetPushConstants(cmd,fullMatrix.data(),64);
                if(!d.BindGraphicsTexture2DV1(cmd,3,atlas)||!d.BindGraphicsUniformBufferV1(cmd,5,u))return fail("atlas receiver bindings");
                d.BindVertexBuffer(cmd,receiver,sizeof(Vertex));d.BindIndexBuffer(cmd,ib);d.DrawIndexed(cmd,6);d.EndRenderPass(cmd);
                if(!d.TransitionTexture(cmd,fullHdr,TextureState::CopySource)||
                    !d.CopyTextureToBuffer(cmd,fullHdr,fullRead,0,fullPitch)||
                    !d.TransitionBuffer(cmd,fullRead,BufferState::HostRead))return fail("atlas HDR copy");
                d.EndCommandList(cmd);fence=d.Submit(cmd);
                if(!fence||!d.WaitForValue(fence))return fail("atlas receiver submit");
                std::vector<std::uint8_t> packed(std::uint64_t(fullPitch)*full);
                if(!d.ReadBuffer(fullRead,0,packed.data(),packed.size()))return fail("atlas HDR read");
                unsigned missingChanged=0;
                for(unsigned y=0;y<full;++y)for(unsigned x=0;x<full;++x){
                    const unsigned p=(1-y/desc.pageTexels)*2+x/desc.pageTexels;
                    const unsigned localY=y%desc.pageTexels+desc.guardTexels,localX=x%desc.pageTexels+desc.guardTexels;
                    const auto index=(std::size_t(p)*n*n+std::size_t(localY)*n+localX)*4;
                    const auto* expected=(missing&&p==0?off:pixels).data()+index;
                    if(missing&&p==0&&std::memcmp(expected,pixels.data()+index,8)!=0)++missingChanged;
                    if(std::memcmp(expected,packed.data()+std::size_t(y)*fullPitch+x*8,8)!=0){
                        std::cerr<<"atlas HDR mismatch frame="<<frame<<" mode="<<mode<<" missing="<<missing
                            <<" x="<<x<<" y="<<y<<" logical="<<p<<" slot="<<slots[p]<<"\n";return 1;
                    }
                    if(missing&&p==0)++missingPixels;else ++exactPixels;
                }
                if(missing&&!missingChanged)return fail("missing fixture did not exercise occlusion");
                d.Destroy(u);
            }
            if(mode==0)off=pixels;
            if(frame==2&&pixels!=off)return fail("clear/self-shadow parity");
            if(mode==1&&frame==0)initialHard=pixels;
            if(mode==1&&frame==1&&pixels==initialHard)return fail("moving caster unchanged");
            unsigned mixed=0;
            for(unsigned p=0;p<pages;++p){
                const auto& page=plan.pages[p];
                for(unsigned y=desc.guardTexels;y<n-desc.guardTexels;++y)for(unsigned x=desc.guardTexels;x<n-desc.guardTexels;++x){
                    int taps=0,visible=0;const int radius=mode==2?1:0;
                    for(int j=-radius;j<=radius;++j)for(int i=-radius;i<=radius;++i){
                        const double wy=page.minX-page.guardWorld+(double(x)+i+.5)*page.texelWorld;
                        const double wx=page.maxY+page.guardWorld-(double(y)+j+.5)*page.texelWorld;
                        bool blocked=false;
                        if(mode)for(const auto& r:rects)if(r.z>0&&wx>r.x0&&wx<r.x1&&wy>r.y0&&wy<r.y1)blocked=true;
                        ++taps;visible+=!blocked;
                    }
                    double vis=double(visible)/taps;
                    const double expected[]={.125+2*vis,.25+vis,.5+.5*vis,1};
                    const auto index=(std::size_t(p)*n*n+std::size_t(y)*n+x)*4;
                    for(unsigned k=0;k<4;++k){
                        const double got=half(pixels[index+k]),error=std::abs(got-expected[k]);
                        maxError=(std::max)(maxError,error);
                        if(got<0||error>.001){std::cerr<<"HDR oracle frame="<<frame<<" mode="<<mode<<" page="<<p<<" x="<<x<<" y="<<y<<" got="<<got<<" expected="<<expected[k]<<"\n";return 1;}
                    }
                    ++oracleCount;
                    if(mode){shadowed+=visible==0;lit+=visible==taps;if(visible&&visible<taps){++mixed;++partial;}}
                }
            }
            // Adjacent guarded pages overlap in 4 columns/rows. Compare
            // the inner two overlap texels: both 3x3 neighborhoods exist.
            for(unsigned a=0;a<pages;++a)for(unsigned b=0;b<pages;++b){
                const auto& A=plan.pages[a].key;const auto& B=plan.pages[b].key;
                if(B.x==A.x+1&&B.y==A.y){
                    for(unsigned y=1;y<n-1;++y)for(unsigned x=1;x<3;++x){
                        auto ia=(std::size_t(a)*n*n+std::size_t(y)*n+desc.pageTexels+x)*4;
                        auto ibb=(std::size_t(b)*n*n+std::size_t(y)*n+x)*4;
                        if(!std::equal(pixels.begin()+ia,pixels.begin()+ia+4,pixels.begin()+ibb))return fail("horizontal seam");
                        ++seams;
                    }
                }
                if(B.y==A.y+1&&B.x==A.x){
                    for(unsigned x=1;x<n-1;++x)for(unsigned y=1;y<3;++y){
                        auto ia=(std::size_t(a)*n*n+std::size_t(y)*n+x)*4;
                        auto ibb=(std::size_t(b)*n*n+(desc.pageTexels+std::size_t(y))*n+x)*4;
                        if(!std::equal(pixels.begin()+ia,pixels.begin()+ia+4,pixels.begin()+ibb))return fail("vertical seam");
                        ++seams;
                    }
                }
            }
            std::cout<<"BEP029 frame="<<frame<<" mode="<<mode<<" samples="<<pages*desc.pageTexels*desc.pageTexels<<" partial="<<mixed<<" HDR oracle PASS\n";
        }
        for(unsigned i=1;i<geometry.size();++i)d.Destroy(geometry[i]);
    }
    if(!partial||!shadowed||!lit)return fail("nontrivial visibility");
    std::cout<<"BEP029 oracle_pixels="<<oracleCount<<" fully_shadowed="<<shadowed<<" fully_lit="<<lit
        <<" partial="<<partial<<" seam_pairs="<<seams<<" max_hdr_abs="<<maxError<<" PASS\n";
    std::cout<<"BEP029 exact_atlas_pixels="<<exactPixels<<" missing_fallback_pixels="<<missingPixels<<" PASS\n";
    d.Destroy(atlas);d.Destroy(atlasScratch);d.Destroy(fullHdr);d.Destroy(fullDepth);d.Destroy(fullRead);
    d.Destroy(atlasPipe);d.Destroy(as);
    for(auto t:maps)d.Destroy(t);for(auto p:params)d.Destroy(p);
    d.Destroy(receiver);d.Destroy(ib);d.Destroy(read);d.Destroy(scratch);d.Destroy(hdr);d.Destroy(receiverDepth);
    d.Destroy(receiverPipe);d.Destroy(casterPipe);d.Destroy(vs);d.Destroy(ps);d.Destroy(rs);return 0;
}
