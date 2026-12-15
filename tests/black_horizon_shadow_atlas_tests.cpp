#include "black_horizon_shadow_pages.h"
#include "shaders/black_horizon_shadow_sources.h"
#include "rhi_test_common.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <random>
#include <vector>

using namespace black::horizon;
using namespace black::rhi;
struct Vertex {float p[3],color[3];};
struct Rect {float x0,y0,x1,y1,z;};
struct Mesh {BufferHandle vb;};
int main(int argc,char** argv){
    std::cout<<std::unitbuf;
    const bool vk=argc>1&&std::string(argv[1])=="vulkan";
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackShadowAtlas");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    DeviceDesc dd{};dd.nativeWindow=hwnd;dd.surfaceWidth=64;dd.surfaceHeight=64;dd.vsync=false;dd.gpuHint="nvidia";
    std::string err;auto dev=CreateDevice(vk?Api::Vulkan:Api::Direct3D,dd,err);
    if(!dev){std::cerr<<err;return 1;}auto& d=*dev;
    auto fail=[&](const char* msg){std::cerr<<msg<<": "<<d.LastError()<<"\n";return 1;};
    auto vs=d.CreateShader(ShaderStage::Vertex,vk?shaders::kShadowPageVertexGlsl:shaders::kShadowPageVertexHlsl,
        std::strlen(vk?shaders::kShadowPageVertexGlsl:shaders::kShadowPageVertexHlsl),"VSMain","vs_5_0");
    auto ps=d.CreateShader(ShaderStage::Pixel,vk?shaders::kShadowPagePixelGlsl:shaders::kShadowPagePixelHlsl,
        std::strlen(vk?shaders::kShadowPagePixelGlsl:shaders::kShadowPagePixelHlsl),"PSMain","ps_5_0");
    PipelineDesc pd{};pd.vertexShader=vs;pd.pixelShader=ps;pd.renderTargetFormats[0]=TextureFormat::RGBA8_Unorm;
    pd.depthFormat=TextureFormat::Depth32_Float;pd.depthTest=true;pd.depthWrite=true;
    auto pipe=d.CreatePipeline(pd);if(!vs||!ps||!pipe)return fail("shadow pipeline");
    DirectionalShadowDescV1 desc;desc.directionToLight={0,0,1};desc.finestTexelWorld=.03125;
    desc.pagesPerAxis=4;desc.levels=2;desc.receiverBounds={{-100,-100,-100},{100,100,100}};
    const unsigned n=desc.pageTexels+2*desc.guardTexels,pages=desc.pagesPerAxis*desc.pagesPerAxis*desc.levels;
    const unsigned pitch=(n*4+255)&~255u;
    const std::uint64_t stride=(std::uint64_t(pitch)*n+511)&~511ull;
    auto tex=[&](bool depth){
        TextureDesc t{};t.width=n;t.height=n;t.format=depth?TextureFormat::Depth32_Float:TextureFormat::RGBA8_Unorm;
        t.usage=depth?static_cast<std::uint16_t>(TextureUsage::DepthStencil)|static_cast<std::uint16_t>(TextureUsage::CopySource):
            static_cast<std::uint16_t>(TextureUsage::RenderTarget);return d.CreateTexture(t);};
    auto color=tex(false),scratch=tex(true);
    constexpr unsigned columns=8,rows=4;
    const unsigned atlasW=n*columns,atlasH=n*rows,atlasPitch=(atlasW*4+255)&~255u;
    const std::uint64_t atlasBytes=std::uint64_t(atlasPitch)*atlasH;
    TextureDesc ad{};ad.width=atlasW;ad.height=atlasH;ad.format=TextureFormat::Depth32_Float;
    ad.usage=static_cast<std::uint16_t>(TextureUsage::DepthStencil)|static_cast<std::uint16_t>(TextureUsage::CopySource)|static_cast<std::uint16_t>(TextureUsage::Sampled);
    auto atlas=d.CreateTexture(ad);ad.format=TextureFormat::RGBA8_Unorm;ad.usage=static_cast<std::uint16_t>(TextureUsage::RenderTarget);
    auto atlasColor=d.CreateTexture(ad);
    if(!color||!scratch||!atlas||!atlasColor||pages!=columns*rows)return fail("atlas textures");
    auto buffer=[&](std::uint64_t bytes,BufferUsage usage,MemoryResidency residency,const void* data=nullptr){
        BufferDesc b{};b.sizeBytes=bytes;b.usage=static_cast<std::uint16_t>(usage);b.residency=residency;b.initialData=data;
        return d.CreateBuffer(b);};
    auto read=buffer((std::max)(stride*pages,atlasBytes),BufferUsage::CopyDestination,MemoryResidency::Readback);
    const std::uint32_t indices[]={0,1,2,0,2,3};
    auto ib=buffer(sizeof(indices),BufferUsage::Index,MemoryResidency::HostVisible,indices);
    if(!read||!ib)return fail("readback/index");
    // Asymmetric overlapping world-space rectangles. Positive world Z is
    // upstream; no camera visibility is consulted for shadow casters.
    std::vector<Rect> rects={{-1.21f,-2.37f,2.13f,1.17f,8},
        {-.7f,-1.2f,1.7f,2.4f,15},{3.71f,-1.21f,5.33f,2.13f,50}};
    std::mt19937 rng(23);auto rnd=[&](float a,float b){return std::uniform_real_distribution<float>(a,b)(rng);};
    for(unsigned i=0;i<45;++i){
        float x=rnd(-25,25),y=rnd(-25,25);
        rects.push_back({x,y,x+rnd(.25f,2.5f),y+rnd(.25f,2.5f),rnd(-5,60)});
    }
    std::vector<ShadowCasterV1> casters;std::vector<Mesh> meshes;
    auto makeMesh=[&](const Rect& r){
        Vertex v[]={{{r.x0,r.y0,r.z},{}},{{r.x1,r.y0,r.z},{}},{{r.x1,r.y1,r.z},{}},{{r.x0,r.y1,r.z},{}}};
        return buffer(sizeof(v),BufferUsage::Vertex,MemoryResidency::HostVisible,v);};
    auto bounds=[](const Rect& r){return ShadowBoundsV1{{r.x0,r.y0,r.z},{r.x1,r.y1,r.z}};};
    for(unsigned i=0;i<rects.size();++i){casters.push_back({i+1,1,bounds(rects[i])});meshes.push_back({makeMesh(rects[i])});if(!meshes.back().vb)return fail("caster mesh");}
    DirectionalShadowPlanV1 old;
    std::vector<unsigned> oldSlots;
    unsigned changedFrames=0;std::uint64_t oracleSamples=0,shadowed=0,lit=0;
    double maxError=0;
    for(unsigned frame=0;frame<5;++frame){
        if(frame==1)desc.cameraPosition={.125f,.125f,0};
        if(frame==2)desc.cameraPosition={0,4.125f,0};
        if(frame==3){
            rects[0].x0+=4;rects[0].x1+=4;++casters[0].contentRevision;casters[0].bounds=bounds(rects[0]);
            d.Destroy(meshes[0].vb);meshes[0].vb=makeMesh(rects[0]);if(!meshes[0].vb)return fail("moving mesh");
        }
        if(frame==4){rects.pop_back();casters.pop_back();d.Destroy(meshes.back().vb);meshes.pop_back();}
        DirectionalShadowPlanV1 plan;
        if(!BuildDirectionalShadowPlanV1(desc,casters,plan)||plan.pages.size()!=pages)return fail("plan");
        std::vector<std::uint8_t> reuse(pages,0);
        if(frame&&!MatchDirectionalShadowPagesV1(old,plan,reuse))return fail("reuse");
        std::vector<unsigned> slots(pages,UINT32_MAX);std::vector<bool> used(pages,false);
        unsigned retained=0;
        for(unsigned i=0;i<pages;++i)if(reuse[i]){
            auto found=std::find_if(old.pages.begin(),old.pages.end(),[&](const auto& p){return p.key==plan.pages[i].key;});
            if(found==old.pages.end())return fail("retained identity");
            slots[i]=oldSlots[found-old.pages.begin()];if(used[slots[i]])return fail("slot alias");
            used[slots[i]]=true;++retained;
        }
        for(unsigned i=0;i<pages;++i)if(!reuse[i]){
            auto found=std::find(used.begin(),used.end(),false);if(found==used.end())return fail("pool exhausted");
            slots[i]=unsigned(found-used.begin());*found=true;
        }
        if(frame==1&&retained!=pages)return fail("stationary cache");
        if(frame==2&&retained!=pages-desc.pagesPerAxis)return fail("camera shift");
        if(frame>=3&&retained==pages&&frame==3)return fail("dirty caster");
        if(frame>=2&&retained<pages)++changedFrames;
        std::vector<float> reference,actual;
        auto render=[&](bool cached,std::vector<float>& result,double& ms,unsigned& draws){
            auto cmd=d.BeginCommandList();if(!cmd)return false;
            if(!d.TransitionTexture(cmd,color,TextureState::ColorAttachment)||
                !d.TransitionBuffer(cmd,read,BufferState::CopyDestination)||
                !d.BeginGpuTimestamp(cmd,GpuTimestampScope::Frame))return false;
            if(cached){
                if(!d.TransitionTexture(cmd,atlasColor,TextureState::ColorAttachment)||
                   !d.TransitionTexture(cmd,atlas,TextureState::DepthAttachment))return false;
                const float clear[4]={0,0,0,1};
                if(d.BeginTextureRegionPassV1(cmd,atlasColor,atlas,atlasW-1,0,2,n,clear)||
                   d.BeginTextureRegionPassV1(cmd,atlasColor,atlas,0,0,0,n,clear)||
                   d.BeginTextureRegionPassV1(cmd,color,atlas,0,0,n,n,clear))return false;
            }
            for(unsigned i=0;i<pages;++i){
                auto depth=cached?atlas:scratch;
                if(!cached||!reuse[i]){
                    std::array<double,16> matrix;
                    if(!DirectionalShadowPageMatrixV1(plan,i,matrix))return false;
                    float m[16];for(unsigned j=0;j<16;++j)m[j]=float(matrix[j]);
                    const float clear[4]={0,0,0,1};
                    if(cached){
                        // Same-layout writes require an execution dependency on Vulkan.
                        if(!d.TransitionTexture(cmd,atlasColor,TextureState::ColorAttachment)||
                           !d.TransitionTexture(cmd,atlas,TextureState::DepthAttachment)||
                           !d.BeginTextureRegionPassV1(cmd,atlasColor,atlas,(slots[i]%columns)*n,(slots[i]/columns)*n,n,n,clear))return false;
                    }else{
                        if(!d.TransitionTexture(cmd,depth,TextureState::DepthAttachment)||
                           !d.BeginTextureRenderPass(cmd,color,depth,clear))return false;
                        d.SetViewport(cmd,n,n);
                    }
                    d.SetPipeline(cmd,pipe);d.SetPushConstants(cmd,m,64);d.BindIndexBuffer(cmd,ib);
                    auto draw=[&](unsigned j){d.BindVertexBuffer(cmd,meshes[j].vb,sizeof(Vertex));d.DrawIndexed(cmd,6);++draws;};
                    if(cached){for(auto j:ShadowPageCastersV1(plan,i))draw(j);}
                    else for(unsigned j=0;j<meshes.size();++j)draw(j);
                    d.EndRenderPass(cmd);
                }
                if(!cached&&(!d.TransitionTexture(cmd,depth,TextureState::CopySource)||
                    !d.CopyTextureToBuffer(cmd,depth,read,stride*i,pitch)))return false;
            }
            if(cached&&(!d.TransitionTexture(cmd,atlas,TextureState::CopySource)||
                !d.CopyTextureToBuffer(cmd,atlas,read,0,atlasPitch)))return false;
            if(!d.EndGpuTimestamp(cmd,GpuTimestampScope::Frame)||!d.TransitionBuffer(cmd,read,BufferState::HostRead))return false;
            d.EndCommandList(cmd);auto fence=d.Submit(cmd);
            if(!fence||!d.WaitForValue(fence))return false;
            GpuTimestampResult times[16];ms=0;
            for(unsigned i=0,k=unsigned(d.CollectGpuTimestamps(times,16));i<k;++i)
                if(times[i].submissionSerial==fence&&times[i].scope==GpuTimestampScope::Frame)ms=double(times[i].durationNanoseconds)/1.e6;
            if(ms<=0)return false;
            std::vector<std::uint8_t> bytes(cached?atlasBytes:stride*pages);
            if(!d.ReadBuffer(read,0,bytes.data(),bytes.size()))return false;
            result.resize(std::size_t(pages)*n*n);
            for(unsigned p=0;p<pages;++p)for(unsigned y=0;y<n;++y)
                std::memcpy(result.data()+std::size_t(p)*n*n+std::size_t(y)*n,
                    bytes.data()+(cached?std::uint64_t(atlasPitch)*(std::uint64_t(slots[p]/columns)*n+y)+std::uint64_t(slots[p]%columns)*n*4:stride*p+std::uint64_t(pitch)*y),n*4);
            return true;
        };
        double refMs=0,cacheMs=0;unsigned refDraws=0,cacheDraws=0;
        if(!render(false,reference,refMs,refDraws)||!render(true,actual,cacheMs,cacheDraws))return fail("render/readback");
        if(std::memcmp(reference.data(),actual.data(),actual.size()*4)!=0){
            unsigned different=0;double maxDiff=0;
            for(unsigned i=0;i<actual.size();++i)if(actual[i]!=reference[i]){
                ++different;maxDiff=(std::max)(maxDiff,std::abs(double(actual[i])-reference[i]));
                if(different<4)std::cerr<<"diff index "<<i<<" "<<actual[i]<<" "<<reference[i]<<"\n";
            }
            std::cerr<<"atlas diff "<<different<<" max "<<maxDiff<<"\n";return fail("exact D32 parity");
        }
        // Independent analytic raster oracle: project each texel center
        // back onto the XY plane (right=world Y, up=world X), find the
        // closest intersecting rectangle. Skip only ambiguous edge centers.
        for(unsigned p=0;p<pages;++p){
            const auto& page=plan.pages[p];
            for(unsigned row=0;row<n;++row)for(unsigned col=0;col<n;++col){
                const double worldY=page.minX-page.guardWorld+(col+.5)*page.texelWorld;
                const double worldX=page.maxY+page.guardWorld-(row+.5)*page.texelWorld;
                double expected=1;bool edge=false;
                for(const auto& r:rects){
                    if(std::abs(worldX-r.x0)<1.e-5||std::abs(worldX-r.x1)<1.e-5||
                        std::abs(worldY-r.y0)<1.e-5||std::abs(worldY-r.y1)<1.e-5)edge=true;
                    if(worldX>r.x0&&worldX<r.x1&&worldY>r.y0&&worldY<r.y1)
                        expected=(std::min)(expected,(-double(r.z)-plan.minDepth)/(plan.maxDepth-plan.minDepth));
                }
                float got=actual[std::size_t(p)*n*n+std::size_t(row)*n+col];
                if(!std::isfinite(got)||got<0||got>1)return fail("invalid depth");
                if(edge)continue;
                const double error=std::abs(got-expected);maxError=(std::max)(maxError,error);
                if(error>2.e-6){std::cerr<<"oracle page="<<p<<" row="<<row<<" col="<<col<<" actual="<<got<<" expected="<<expected<<"\n";return 1;}
                ++oracleSamples;
                const double receiver=(0-plan.minDepth)/(plan.maxDepth-plan.minDepth);
                if(receiver>expected+1.e-5){if(!(receiver>got+1.e-5))return fail("missed shadow");++shadowed;}
                else if(receiver<expected-1.e-5){if(!(receiver<got-1.e-5))return fail("false shadow");++lit;}
            }
        }
        std::cout<<"BEP028 frame="<<frame<<" pages="<<pages<<" retained="<<retained<<" brute_draws="<<refDraws
            <<" dirty_texels="<<std::uint64_t(pages-retained)*n*n<<" cached_draws="<<cacheDraws<<" brute_gpu_ms="<<refMs<<" cached_gpu_ms="<<cacheMs<<" exact_D32 PASS\n";
        old=std::move(plan);oldSlots=std::move(slots);
    }
    if(changedFrames<2||!shadowed||!lit)return fail("nontrivial fixture");
    std::cout<<"BEP028 oracle_samples="<<oracleSamples<<" shadowed="<<shadowed<<" lit="<<lit<<" max_depth_abs="<<maxError<<" PASS\n";
    for(auto& m:meshes)d.Destroy(m.vb);d.Destroy(atlas);d.Destroy(atlasColor);
    d.Destroy(color);d.Destroy(scratch);d.Destroy(ib);d.Destroy(read);d.Destroy(pipe);d.Destroy(vs);d.Destroy(ps);
    return 0;
}
