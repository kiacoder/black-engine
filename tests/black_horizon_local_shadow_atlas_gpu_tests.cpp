#include "black_horizon_local_shadow.h"
#include "rhi/rhi_device.h"
#include <windows.h>
#include <cstring>
#include <cmath>
#include <algorithm>
#include "shaders/black_horizon_shadow_sources.h"
#include <iostream>
#include <string>
#include <vector>
using namespace black::rhi;
using namespace black::horizon;
#include "black_horizon_point_shadow_receiver_gpu_test.h"
// LS004: six asymmetric near/far overlapping quads with independent
// analytic pixel coverage and perspective depth oracle.
static bool raster(IDevice& device,const PointShadowAtlasLayoutV1& l,TextureHandle depth,BufferHandle buffer,unsigned pitch,std::vector<unsigned char>& bytes){
    using namespace black::horizon::shaders;
    const char* source=device.Api()==Api::Vulkan?kShadowPageVertexGlsl:kShadowPageVertexHlsl;
    auto shader=device.CreateShader(ShaderStage::Vertex,source,std::strlen(source),"VSMain","vs_5_0");
    if(!shader)return false;
    PipelineDesc pd{};pd.vertexShader=shader;pd.renderTargetCount=0;pd.depthFormat=TextureFormat::Depth32_Float;
    auto pipe=device.CreatePipeline(pd);device.Destroy(shader);if(!pipe)return false;
    struct Vertex {float x,y,z,r,g,b;};
    constexpr std::uint32_t idx[]{0,1,2,0,2,3,4,5,6,4,6,7};
    BufferDesc ib{};ib.sizeBytes=sizeof(idx);ib.usage=std::uint16_t(BufferUsage::Index);ib.initialData=idx;
    auto indices=device.CreateBuffer(ib);
    std::array<BufferHandle,6> verts{};
    constexpr unsigned slots[]{0,7,8,17,32,47};
    PointShadowDescV1 desc;desc.lightId=1;desc.position={2,-3,4};desc.radius=16;desc.nearPlane=.125f;
    const double g=1.0+2.0*desc.guardTexels/desc.faceTexels;
    // Tile UV coordinates deliberately asymmetric. Edges avoid pixel centres.
    constexpr double rect[2][4]={{.30,.22,.67,.58},{.13,.10,.83,.81}};
    bool ok=bool(indices);
    for(unsigned f=0;ok&&f<6;++f){
        Vertex v[8]{};
        for(unsigned q=0;q<2;++q){
            const double z=(q==0?2.0:4.0)+f*.25;
            for(unsigned j=0;j<4;++j){
                const double u=rect[q][j==1||j==2?2:0],t=rect[q][j>=2?3:1];
                const double x=(2*u-1)*z*g,y=(1-2*t)*z*g;
                double w[3]{};
                switch(f){case 0:w[0]=z;w[1]=y;w[2]=-x;break;case 1:w[0]=-z;w[1]=y;w[2]=x;break;
                case 2:w[0]=x;w[1]=z;w[2]=-y;break;case 3:w[0]=x;w[1]=-z;w[2]=y;break;
                case 4:w[0]=x;w[1]=y;w[2]=z;break;default:w[0]=-x;w[1]=y;w[2]=-z;break;}
                v[q*4+j]={float(w[0]+desc.position[0]),float(w[1]+desc.position[1]),float(w[2]+desc.position[2]),1,1,1};
            }
        }
        BufferDesc vb{};vb.sizeBytes=sizeof(v);vb.usage=std::uint16_t(BufferUsage::Vertex);vb.initialData=v;
        verts[f]=device.CreateBuffer(vb);ok=bool(verts[f]);
    }
    auto submit=[&](bool erase){
        auto cmd=device.BeginCommandList();if(!cmd)return false;
        bool good=device.TransitionTexture(cmd,depth,TextureState::DepthAttachment);
        for(unsigned f=0;good&&f<6;++f){
            if(erase&&f!=2)continue;
            PointShadowTileV1 t{};good=PointShadowAtlasTileV1(l,slots[f],t)&&device.BeginDepthRegionPassV1(cmd,depth,t.x,t.y,t.extent,t.extent);
            if(!good)break;
            if(!erase){
                std::array<double,16> m{};good=PointShadowFaceMatrixV1(desc,f,m);
                float mat[16];for(unsigned j=0;j<16;++j)mat[j]=float(m[j]);
                if(good){device.SetPipeline(cmd,pipe);device.SetPushConstants(cmd,mat,sizeof(mat));device.BindVertexBuffer(cmd,verts[f],sizeof(Vertex));device.BindIndexBuffer(cmd,indices);device.DrawIndexed(cmd,12);}
            }
            device.EndRenderPass(cmd);
        }
        good=good&&device.TransitionTexture(cmd,depth,TextureState::CopySource)&&device.TransitionBuffer(cmd,buffer,BufferState::CopyDestination)
            &&device.CopyTextureToBuffer(cmd,depth,buffer,0,pitch)&&device.TransitionBuffer(cmd,buffer,BufferState::HostRead)
            &&device.TransitionTexture(cmd,depth,TextureState::ShaderRead);
        device.EndCommandList(cmd);
        if(!good)return false;
        auto fence=device.Submit(cmd);return fence&&device.WaitForValue(fence)&&device.ReadBuffer(buffer,0,bytes.data(),bytes.size());
    };
    if(ok)ok=submit(false);
    std::uint64_t checked=0,wrong=0,covered=0,edges=0;double maxError=0;
    auto pixel=[&](unsigned x,unsigned y){float v;std::memcpy(&v,bytes.data()+std::size_t(y)*pitch+x*4,4);return v;};
    if(ok)for(unsigned y=0;y<l.height;++y)for(unsigned x=0;x<l.width;++x){
        const unsigned slot=y/l.tileExtent*(l.width/l.tileExtent)+x/l.tileExtent;
        int face=-1;for(unsigned f=0;f<6;++f)if(slot==slots[f])face=int(f);
        double expected=1;bool boundary=false;
        if(face>=0){
            const double u=(x%l.tileExtent+.5)/l.tileExtent,v=(y%l.tileExtent+.5)/l.tileExtent;
            // Ignore only pixels within 1/16 pixel of rectangle edges (fixed-point raster snapping).
            for(int q=1;q>=0;--q){
                const auto& b=rect[q];
                const double e=1.0/(16*l.tileExtent);
                if(((std::abs(u-b[0])<e||std::abs(u-b[2])<e)&&v>=b[1]-e&&v<=b[3]+e)
                    ||((std::abs(v-b[1])<e||std::abs(v-b[3])<e)&&u>=b[0]-e&&u<=b[2]+e))boundary=true;
                if(u>b[0]&&u<b[2]&&v>b[1]&&v<b[3]){
                    const double z=(q==0?2.0:4.0)+face*.25;
                    expected=double(desc.radius)/(desc.radius-desc.nearPlane)*(1-double(desc.nearPlane)/z);
                }
            }
        }
        if(boundary){++edges;continue;}
        const double e=std::abs(double(pixel(x,y))-expected);++checked;if(expected<1)++covered;
        if(!std::isfinite(e)||e>2e-6)++wrong;else maxError=(std::max)(maxError,e);
    }
    if(ok&&!wrong)ok=receiverOracle(device,l,depth,false)&&receiverOracle(device,l,depth,false,true);
    const auto before=bytes;std::uint64_t preserved=0,cleared=0,updateWrong=0;
    if(ok)ok=submit(true);
    if(ok)for(unsigned y=0;y<l.height;++y)for(unsigned x=0;x<l.width;++x){
        const unsigned slot=y/l.tileExtent*(l.width/l.tileExtent)+x/l.tileExtent;
        const auto pos=std::size_t(y)*pitch+x*4;
        if(slot==slots[2]){++cleared;if(pixel(x,y)!=1.f)++updateWrong;}
        else{++preserved;if(std::memcmp(bytes.data()+pos,before.data()+pos,4)!=0)++updateWrong;}
    }
    std::cout<<"raster checked="<<checked<<" covered="<<covered<<" edgeExcluded="<<edges<<" wrong="<<wrong<<" maxError="<<maxError
        <<" partialClear="<<cleared<<" preserved="<<preserved<<" updateWrong="<<updateWrong<<"\n";
    if(ok&&!updateWrong)ok=receiverOracle(device,l,depth,true)&&receiverOracle(device,l,depth,true,true);
    if(!ok)std::cerr<<device.LastError()<<"\n";
    for(auto h:verts)if(h)device.Destroy(h);if(indices)device.Destroy(indices);device.Destroy(pipe);
    return ok&&checked&&covered&&!wrong&&preserved&&cleared&&!updateWrong;
}
static bool run(IDevice& device){
    PointShadowAtlasDescV1 desc;
    PointShadowAtlasStateV1 state;
    if(!InitPointShadowAtlasV1(desc,1,state)||!device.SupportsSampledDepth32V1()||!device.SupportsDepthOnlyRegionPassV1())return false;
    const auto& l=state.layout;
    TextureDesc td{};td.width=l.width;td.height=l.height;td.format=TextureFormat::Depth32_Float;
    td.usage=std::uint16_t(TextureUsage::DepthStencil)|std::uint16_t(TextureUsage::Sampled)|std::uint16_t(TextureUsage::CopySource);
    TextureMemoryRequirements mem{};
    if(!device.GetTextureMemoryRequirements(td,mem)||!mem.sizeBytes||mem.sizeBytes>desc.maxPayloadBytes)return false;
    const auto depth=device.CreateTexture(td);if(!depth)return false;
    const unsigned pitch=(l.width*4+255u)&~255u;
    BufferDesc bd{};bd.sizeBytes=std::uint64_t(pitch)*l.height;bd.usage=std::uint16_t(BufferUsage::CopyDestination);bd.residency=MemoryResidency::Readback;
    const auto buffer=device.CreateBuffer(bd);
    if(!buffer){device.Destroy(depth);return false;}
    const auto cmd=device.BeginCommandList();
    bool ok=bool(cmd);
    if(ok){
        ok=device.TransitionTexture(cmd,depth,TextureState::DepthAttachment);
        for(unsigned i=0;ok&&i<l.capacity;++i){
            PointShadowTileV1 tile{};
            ok=PointShadowAtlasTileV1(l,i,tile)&&device.BeginDepthRegionPassV1(cmd,depth,tile.x,tile.y,tile.extent,tile.extent);
            if(ok)device.EndRenderPass(cmd);
        }
        ok=ok&&device.TransitionTexture(cmd,depth,TextureState::CopySource)
            &&device.TransitionBuffer(cmd,buffer,BufferState::CopyDestination)
            &&device.CopyTextureToBuffer(cmd,depth,buffer,0,pitch)
            &&device.TransitionBuffer(cmd,buffer,BufferState::HostRead)
            &&device.TransitionTexture(cmd,depth,TextureState::ShaderRead);
        device.EndCommandList(cmd);
        if(ok){const auto fence=device.Submit(cmd);ok=fence&&device.WaitForValue(fence);}
    }
    std::vector<unsigned char> bytes(static_cast<std::size_t>(bd.sizeBytes));
    ok=ok&&device.ReadBuffer(buffer,0,bytes.data(),bytes.size());
    std::uint64_t checked=0,wrong=0;
    if(ok)for(unsigned y=0;y<l.height;++y)for(unsigned x=0;x<l.width;++x){
        float v;std::memcpy(&v,bytes.data()+std::size_t(y)*pitch+x*4,4);++checked;if(v!=1.f)++wrong;
    }
    std::cout<<"atlas="<<l.width<<"x"<<l.height<<" slots="<<l.capacity<<" payload="<<l.payloadBytes<<" required="<<mem.sizeBytes<<" pixels="<<checked<<" wrong="<<wrong<<"\n";
    if(!ok)std::cerr<<device.LastError()<<"\n";
    if(ok&&!wrong)ok=raster(device,l,depth,buffer,pitch,bytes);
    device.Destroy(buffer);device.Destroy(depth);return ok&&!wrong;
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    const std::string name=argv[1];if(name!="vulkan"&&name!="d3d12")return 2;
    WNDCLASSEXW wc{sizeof(wc)};wc.lpfnWndProc=DefWindowProcW;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"BlackLocalShadowAtlasTest";
    if(!RegisterClassExW(&wc))return 2;
    HWND hwnd=CreateWindowExW(0,wc.lpszClassName,L"Local Shadow Atlas Test",WS_OVERLAPPEDWINDOW,0,0,320,240,nullptr,nullptr,wc.hInstance,nullptr);
    if(!hwnd)return 2;
    RECT rect{};GetClientRect(hwnd,&rect);
    DeviceDesc dd{};dd.nativeWindow=hwnd;dd.surfaceWidth=rect.right;dd.surfaceHeight=rect.bottom;dd.vsync=false;
    std::string error;auto device=CreateDevice(name=="vulkan"?Api::Vulkan:Api::Direct3D,dd,error);
    if(!device){std::cerr<<error<<"\n";DestroyWindow(hwnd);return 1;}
    std::cout<<device->BackendName()<<" "<<device->AdapterName()<<"\n";
    const bool ok=run(*device);device.reset();DestroyWindow(hwnd);UnregisterClassW(wc.lpszClassName,wc.hInstance);return ok?0:1;
}
