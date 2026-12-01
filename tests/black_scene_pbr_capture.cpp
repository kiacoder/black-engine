#include "geometry_buffer_v1.h"
#include "scene_light_tiles_v1.h"
#include "gltf_import.h"
#include "black_horizon_normal.h"
#include "shaders/black_horizon_uv_normal_sources.h"
#include "shaders/black_horizon_normal_mapped_pbr_sources.h"
#include "rhi_test_common.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <chrono>
#include <cstring>
#include <cmath>
#include <array>
#include <vector>
#include <algorithm>
using namespace black;
using namespace black::rhi;
namespace fs=std::filesystem;
static constexpr char gGeom[]=
#include "../engine/shaders/generated/black_scene_gbuffer_geometric_source.h"
;
static constexpr char gMapped[]=
#include "../engine/shaders/generated/black_scene_gbuffer_mapped_source.h"
;
static constexpr char fGeom[]=
#include "../engine/shaders/generated/black_scene_pbr_forward_geometric_source.h"
;
static constexpr char fMapped[]=
#include "../engine/shaders/generated/black_scene_pbr_forward_mapped_source.h"
;
static constexpr char resolveSource[]=
#include "../engine/shaders/generated/black_scene_pbr_resolve_source.h"
;
static constexpr char tiledResolveSource[]=
#include "../engine/shaders/generated/black_scene_pbr_tiled_resolve_source.h"
;
static constexpr char fullscreenVertex[]=R"BH(#version 450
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
struct MaterialParams {float base[4],material[4],alpha[4],padding[52]{};};
static_assert(sizeof(MaterialParams)==256);
struct alignas(16) CameraLights {
    float eye[4]{},right[4]{},up[4]{},forward[4]{},projection[4]{},sunDirCount[4]{},sunColorLux[4]{};
    float lights[32][4]{};
    float padding[36]{};
};
static_assert(sizeof(CameraLights)==768);
struct Asset {
    BufferHandle vb,ib,nb,uv,tangent,params;
    TextureHandle base,mr,normal;
    PipelineHandle gbuffer,forward;
    unsigned count=0;bool blend=false,mapped=false;
};
struct Item {Asset* asset;math::Mat4 world;};
static bool inside(const fs::path& root,const fs::path& path){
    auto r=root.begin(),p=path.begin();for(;r!=root.end();++r,++p)if(p==path.end()||*r!=*p)return false;return p!=path.end();
}
int wmain(int argc,wchar_t**argv){
    if(argc<5||argc>7)return 2;
    bool mips=false,tiled=false;
    for(int i=5;i<argc;++i){
        std::wstring arg(argv[i]);
        if(arg==L"--mips"&&!mips)mips=true;
        else if(arg==L"--tiled"&&!tiled)tiled=true;
        else return 2;
    }
    try{
    const auto root=fs::canonical(argv[1]),manifest=fs::canonical(argv[2]),out=fs::path(argv[3]);
    const unsigned W=std::wstring(argv[4])==L"1080p"?1920:1280,H=W==1920?1080:720;
    if((std::wstring(argv[4])!=L"1080p"&&std::wstring(argv[4])!=L"720p")||!inside(root,manifest)||
       fs::file_size(manifest)>65536||fs::exists(out))return 2;
    fs::create_directories(out);
    std::ifstream in(manifest);std::string magic,weather;unsigned count;
    math::Vec3 eye,target;float fov,nearPlane,az,el,lux;
    if(!(in>>magic>>count>>eye.x>>eye.y>>eye.z>>target.x>>target.y>>target.z>>fov>>nearPlane>>az>>el>>lux>>weather)||
       magic!="HORIZON_SCENE_V3"||count<1||count>256||!std::isfinite(fov)||fov<30||fov>100||
       !std::isfinite(nearPlane)||nearPlane<.1f||nearPlane>10)return 2;
    HWND hwnd=rhi_test::CreateHiddenWindow(L"Black Scene GBuffer Capture");
    if(!hwnd)return 1;
    struct Window{HWND h;~Window(){DestroyWindow(h);}} guard{hwnd};
    DeviceDesc dd{};dd.nativeWindow=hwnd;dd.surfaceWidth=W;dd.surfaceHeight=H;dd.vsync=false;dd.gpuHint="nvidia";
    std::string err;auto dev=CreateDevice(Api::Vulkan,dd,err);
    if(!dev){std::cerr<<err;return 1;}
    auto fail=[&](const char* msg){std::cerr<<msg<<": "<<err<<" | "<<dev->LastError()<<"\n";return 1;};
    if(!dev->SupportsTextureMrtV1()||!dev->SupportsGpuTimestamps())return fail("capability");
    auto shader=[&](ShaderStage stage,const char* s){return dev->CreateShader(stage,s,std::strlen(s),"main",stage==ShaderStage::Vertex?"vs_5_0":"ps_5_0");};
    const auto vg=shader(ShaderStage::Vertex,horizon::shaders::kUvNormalVertexGlsl);
    const auto vm=shader(ShaderStage::Vertex,horizon::shaders::kNormalMappedPbrVertexGlsl);
    const auto vf=shader(ShaderStage::Vertex,fullscreenVertex);
    const auto pg=shader(ShaderStage::Pixel,gGeom),pm=shader(ShaderStage::Pixel,gMapped);
    const auto fg=shader(ShaderStage::Pixel,fGeom),fm=shader(ShaderStage::Pixel,fMapped),rs=shader(ShaderStage::Pixel,tiled?tiledResolveSource:resolveSource);
    if(!vg||!vm||!vf||!pg||!pm||!fg||!fm||!rs)return fail("shaders");
    auto buffer=[&](BufferUsage usage,const void* initial,std::uint64_t size,MemoryResidency residency=MemoryResidency::HostVisible){
        BufferDesc b{};b.usage=static_cast<unsigned short>(usage);b.initialData=initial;b.sizeBytes=size;b.residency=residency;return dev->CreateBuffer(b);
    };
    std::uint64_t assetBytes=0;
    auto reserve=[&](std::uint64_t n){if(n>1024ull*1024*1024-assetBytes)return false;assetBytes+=n;return true;};
    auto texture=[&](const horizon::MaterialImageRgba8V1& source,horizon::ColorEncodingV1 encoding,bool normal=false,bool mask=false)->TextureHandle{
        const horizon::MaterialImageRgba8V1 white{1,1,encoding,{255,255,255,255}};
        const auto& img=source.width?source:white;
        if(!horizon::ValidateMaterialImageRgba8V1(img))return {};
        std::vector<horizon::MaterialMipLevelRgba8V1> levels;
        // Alpha-mask coverage preservation has not yet been qualified.
        if(mips&&!mask){
            if(!(normal?horizon::BuildNormalMapMipChainRgba8V1(img,levels):horizon::BuildMaterialMipChainRgba8V1(img,levels)))return {};
        }else levels.push_back({img.width,img.height,img.rgba});
        if(levels.empty()||levels.size()>16)return {};
        std::vector<unsigned> pitch(levels.size());
        std::vector<std::uint64_t> offsets(levels.size());
        std::uint64_t size=0;
        for(unsigned i=0;i<levels.size();++i){
            const auto& level=levels[i];
            if(!reserve(level.rgba.size()))return {};
            pitch[i]=(level.width*4+255)&~255u;
            size=(size+511)&~511ull;offsets[i]=size;size+=std::uint64_t(pitch[i])*level.height;
        }
        std::vector<unsigned char> uploadBytes(static_cast<std::size_t>(size));
        for(unsigned i=0;i<levels.size();++i){
            const auto& level=levels[i];
            for(unsigned y=0;y<level.height;++y)std::memcpy(uploadBytes.data()+offsets[i]+std::size_t(y)*pitch[i],
                level.rgba.data()+std::size_t(y)*level.width*4,level.width*4);
        }
        TextureDesc d{};d.width=img.width;d.height=img.height;d.mipLevels=static_cast<std::uint8_t>(levels.size());
        d.format=img.encoding==horizon::ColorEncodingV1::SRGB?TextureFormat::RGBA8_SRGB:TextureFormat::RGBA8_Unorm;
        d.usage=static_cast<unsigned short>(TextureUsage::RenderTarget)|static_cast<unsigned short>(TextureUsage::Sampled)|static_cast<unsigned short>(TextureUsage::CopyDestination);
        auto t=dev->CreateTexture(d);
        auto b=buffer(BufferUsage::CopySource,uploadBytes.data(),uploadBytes.size());
        if(!t||!b)return {};
        auto cmd=dev->BeginCommandList();
        if(!cmd||!dev->TransitionTexture(cmd,t,TextureState::CopyDestination))return {};
        for(unsigned i=0;i<levels.size();++i)
            if(!dev->CopyBufferToTexture2DMipV1(cmd,b,offsets[i],pitch[i],t,i))return {};
        if(!dev->TransitionTexture(cmd,t,TextureState::ShaderRead))return {};
        dev->EndCommandList(cmd);const auto fence=dev->Submit(cmd);
        if(!fence||!dev->WaitForValue(fence))return {};
        dev->Destroy(b);return t;
    };
    CameraLights camera{};
    struct TileUniform { CameraLights camera; horizon::SceneLightTilesV1 tiles; };
    static_assert(sizeof(TileUniform)==8960);
    static_assert(offsetof(TileUniform,tiles)==768);
    TileUniform tileUniform{};
    BufferDesc cameraDesc{};cameraDesc.usage=static_cast<unsigned short>(BufferUsage::Uniform);
    cameraDesc.sizeBytes=tiled?sizeof(tileUniform):sizeof(camera);cameraDesc.initialData=tiled?static_cast<const void*>(&tileUniform):static_cast<const void*>(&camera);cameraDesc.residency=MemoryResidency::HostVisible;
    cameraDesc.persistentMap=true;
    auto cameraBuffer=dev->CreateBuffer(cameraDesc);
    if(!cameraBuffer)return fail("camera uniform");
    std::map<unsigned,std::array<PipelineHandle,2>> pipelines;
    auto getPipelines=[&](const horizon::MaterialAssetV1& m,bool mapped)->std::array<PipelineHandle,2>{
        const horizon::TextureAddressV1 wraps[]={m.wrapU,m.wrapV,m.metallicRoughnessWrapU,m.metallicRoughnessWrapV,m.normalWrapU,m.normalWrapV};
        unsigned key=mapped?64:0;for(unsigned i=0;i<6;++i)if(wraps[i]==horizon::TextureAddressV1::Repeat)key|=1u<<i;
        if(auto it=pipelines.find(key);it!=pipelines.end())return it->second;
        GraphicsResourceBindingV1 b[5]{};
        b[0].binding=3;b[1].binding=4;b[2].binding=5;b[2].kind=GraphicsResourceKindV1::UniformBuffer;b[3].binding=6;
        for(unsigned i=0;i<3;++i){auto& a=b[i==2?3:i];a.addressU=static_cast<GraphicsTextureAddressV1>(wraps[i*2]);a.addressV=static_cast<GraphicsTextureAddressV1>(wraps[i*2+1]);}
        GraphicsResourceLayoutV1 layout{1,b,mapped?4u:3u};
        if(!IsGraphicsSceneGeometryMaterialLayoutV1(layout))return {};
        PipelineDesc p{};p.vertexShader=mapped?vm:vg;p.pixelShader=mapped?pm:pg;p.renderTargetCount=2;
        p.renderTargetFormats[0]=TextureFormat::RGBA8_Unorm;p.renderTargetFormats[1]=TextureFormat::RGBA16_Float;p.depthFormat=TextureFormat::Depth32_Float;
        p.normalStreamV1=true;p.texcoordStreamV1=true;p.normalMatrixV1=!mapped;p.tangentStreamV1=mapped;p.tangentFrameV1=mapped;
        p.frontFaceV1=GraphicsFrontFaceV1::CounterClockwise;p.graphicsResourceLayoutV1=&layout;
        const auto g=dev->CreatePipeline(p);p.pixelShader=mapped?fm:fg;p.renderTargetCount=1;
        p.renderTargetFormats[0]=TextureFormat::RGBA32_Float;
        b[layout.bindingCount]={};b[layout.bindingCount].binding=7;b[layout.bindingCount].kind=GraphicsResourceKindV1::UniformBuffer;
        ++layout.bindingCount;
        if(!IsGraphicsScenePbrLayoutV1(layout,false)){err="PBR layout validation";return {};}
        const auto f=dev->CreatePipeline(p);
        if(!g||!f)return {};
        return pipelines.emplace(key,std::array<PipelineHandle,2>{g,f}).first->second;
    };
    std::map<std::pair<std::string,float>,Asset> assets;
    std::vector<Item> items;std::uint64_t triangles=0;unsigned skipped=0,mappedDraws=0;
    for(unsigned i=0;i<count;++i){
        std::string path;float x,y,z,s,scale;unsigned lod;
        if(!(in>>path>>x>>y>>z>>s>>scale>>lod)||!std::isfinite(s)||s<.01f||s>100||
            !std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z)||!std::isfinite(scale)||scale<0||scale>2)return 2;
        const auto full=fs::canonical(root/path);
        if(!inside(root,full)||!fs::is_regular_file(full)||fs::file_size(full)>64ull*1024*1024)return 2;
        auto [it,inserted]=assets.try_emplace({path,scale});auto& a=it->second;
        if(inserted){
            MeshData mesh;auto imp=ImportGlbMeshV1(full.wstring(),mesh,err);
            if(!imp||!mesh.material||!ValidateMeshAttributeStreams(mesh)||mesh.normals.size()!=mesh.vertices.size()||
               mesh.texcoords0.size()!=mesh.vertices.size())return fail("asset import");
            const auto& m=*mesh.material;a.blend=m.alphaMode==horizon::AlphaModeV1::Blend;
            if(!a.blend){
                a.mapped=m.normalMap.width!=0;
                if(a.mapped&&mesh.tangents.size()!=mesh.vertices.size())return fail("tangent stream");
                if(!reserve(mesh.vertices.size()*(sizeof(MeshVertex)+sizeof(MeshNormal)+sizeof(MeshTexcoord)+(a.mapped?sizeof(MeshTangent):0))+mesh.indices.size()*4ull+256))return fail("asset byte budget");
                a.vb=buffer(BufferUsage::Vertex,mesh.vertices.data(),mesh.vertices.size()*sizeof(MeshVertex),MemoryResidency::DeviceLocal);
                a.ib=buffer(BufferUsage::Index,mesh.indices.data(),mesh.indices.size()*4,MemoryResidency::DeviceLocal);
                a.nb=buffer(BufferUsage::Vertex,mesh.normals.data(),mesh.normals.size()*sizeof(MeshNormal),MemoryResidency::DeviceLocal);
                a.uv=buffer(BufferUsage::Vertex,mesh.texcoords0.data(),mesh.texcoords0.size()*sizeof(MeshTexcoord),MemoryResidency::DeviceLocal);
                if(a.mapped)a.tangent=buffer(BufferUsage::Vertex,mesh.tangents.data(),mesh.tangents.size()*sizeof(MeshTangent),MemoryResidency::DeviceLocal);
                a.base=texture(m.baseColor,horizon::ColorEncodingV1::SRGB,false,m.alphaMode==horizon::AlphaModeV1::Mask);
                a.mr=texture(m.metallicRoughness,horizon::ColorEncodingV1::Linear);
                if(a.mapped)a.normal=texture(m.normalMap,horizon::ColorEncodingV1::Linear,true);
                MaterialParams params{};std::copy(m.baseColorFactor.begin(),m.baseColorFactor.end(),params.base);
                params.material[0]=m.metallicFactor;params.material[1]=m.roughnessFactor;
                params.material[2]=m.normalScale*scale;params.material[3]=m.doubleSided?1.f:0.f;
                params.alpha[0]=m.alphaCutoff;params.alpha[1]=m.alphaMode==horizon::AlphaModeV1::Mask?1.f:0.f;
                a.params=buffer(BufferUsage::Uniform,&params,sizeof(params));
                const auto p=getPipelines(m,a.mapped);a.gbuffer=p[0];a.forward=p[1];a.count=static_cast<unsigned>(mesh.indices.size());
                if(!a.vb||!a.ib||!a.nb||!a.uv||!a.base||!a.mr||!a.params||!a.gbuffer||!a.forward||(a.mapped&&(!a.normal||!a.tangent)))return fail("asset upload/pipeline");
            }
        }
        if(a.blend){++skipped;continue;}
        triangles+=a.count/3;if(triangles>3000000)return 2;
        mappedDraws+=a.mapped;
        auto world=math::Identity();world.at(0,0)=world.at(1,1)=world.at(2,2)=s;world.at(3,0)=x;world.at(3,1)=y;world.at(3,2)=z;
        items.push_back({&a,world});
    }
    unsigned lights=0;
    if(!(in>>lights)||lights>16)return fail("light count");
    for(unsigned i=0;i<lights;++i){
        auto& pr=camera.lights[2*i];auto& ci=camera.lights[2*i+1];
        if(!(in>>pr[0]>>pr[1]>>pr[2]>>ci[0]>>ci[1]>>ci[2]>>ci[3]>>pr[3]))return fail("point light input");
        for(float x:pr)if(!std::isfinite(x))return fail("light position");
        for(float x:ci)if(!std::isfinite(x)||x<0||x>10000)return fail("light color/intensity");
        if(pr[3]<=0||pr[3]>1000)return fail("light radius");
    }
    horizon::Float3 sun{};
    if(!horizon::SunDirectionToLightFromAnglesV1(az*.01745329252f,el*.01745329252f,sun)||!std::isfinite(lux)||lux<0||lux>150)return fail("sun");
    std::copy(sun.begin(),sun.end(),camera.sunDirCount);camera.sunDirCount[3]=float(lights);
    camera.sunColorLux[0]=1;camera.sunColorLux[1]=el<20?.72f:.96f;camera.sunColorLux[2]=el<20?.45f:.91f;camera.sunColorLux[3]=lux;
    std::cout<<"point_lights="<<lights<<" mip_chain="<<mips<<" assets="<<assets.size()<<" draws="<<items.size()<<" normal_mapped="<<mappedDraws<<" skipped_blend="<<skipped<<" triangles="<<triangles<<" asset_payload_bytes="<<assetBytes<<"\n"<<std::flush;
    GeometryBufferV1 gb;if(!gb.Initialize(*dev,W,H,3,160ull*1024*1024,err))return fail("GBuffer allocate");
    auto desc=GeometryBufferV1::Descriptors(W,H);
    auto hdr=desc[0];hdr.format=TextureFormat::RGBA32_Float;
    auto result=dev->CreateTexture(hdr),forward=dev->CreateTexture(hdr),dummy=dev->CreateTexture(desc[2]),forwardDepth=dev->CreateTexture(desc[2]);
    if(!result||!forward||!dummy||!forwardDepth)return fail("targets");
    GraphicsResourceBindingV1 b[4]{};for(unsigned i=0;i<3;++i)b[i].binding=i;
    b[3].binding=7;b[3].kind=GraphicsResourceKindV1::UniformBuffer;
    GraphicsResourceLayoutV1 l{1,b,4};PipelineDesc p{};p.vertexShader=vf;p.pixelShader=rs;p.renderTargetFormats[0]=TextureFormat::RGBA32_Float;p.depthFormat=TextureFormat::Depth32_Float;p.depthTest=false;p.depthWrite=false;p.graphicsResourceLayoutV1=&l;
    auto resolve=dev->CreatePipeline(p);if(!resolve)return fail("resolve pipeline");
    const MeshVertex full[3]={{{-1,-1,.5f},{0,0,0}},{{3,-1,.5f},{0,0,0}},{{-1,3,.5f},{0,0,0}}};
    const unsigned idx[3]={0,1,2};
    auto vb=buffer(BufferUsage::Vertex,full,sizeof(full)),ib=buffer(BufferUsage::Index,idx,sizeof(idx));
    const unsigned pitch=(W*4+255)&~255u,pitchN=(W*8+255)&~255u,pitchHdr=(W*16+255)&~255u;
    auto rowPitch=[&](unsigned i){return i==1?pitchN:i>=3?pitchHdr:pitch;};
    std::array<BufferHandle,5> read{};
    for(unsigned i=0;i<5;++i)read[i]=buffer(BufferUsage::CopyDestination,nullptr,std::uint64_t(rowPitch(i))*H,MemoryResidency::Readback);
    if(!vb||!ib||std::any_of(read.begin(),read.end(),[](auto h){return !h;}))return fail("readback resources");
    const float clear[2][4]={{0,0,0,0},{0,0,0,0}};
    auto drawScene=[&](CommandListHandle cmd,const math::Mat4& vp,bool gbuffer){
        dev->SetViewport(cmd,W,H);
        for(const auto& item:items){const auto& a=*item.asset;
            dev->SetPipeline(cmd,gbuffer?a.gbuffer:a.forward);
            const auto wvp=math::Multiply(item.world,vp);dev->SetPushConstants(cmd,wvp.values.data(),64);
            if(a.mapped){horizon::GpuTangentFrameV1 t{};if(!horizon::PackTangentFrameV1(item.world,t)||!dev->SetTangentFrameV1(cmd,&t,sizeof(t))||!dev->BindTangentBufferV1(cmd,a.tangent,sizeof(MeshTangent)))return false;}
            else{horizon::GpuNormalMatrixV1 n{};if(!horizon::PackNormalMatrixV1(item.world,n)||!dev->SetNormalMatrixV1(cmd,&n,sizeof(n)))return false;}
            if(!dev->BindNormalBuffer(cmd,a.nb,sizeof(MeshNormal))||!dev->BindTexcoordBufferV1(cmd,a.uv,sizeof(MeshTexcoord))||
               !dev->BindGraphicsTexture2DV1(cmd,3,a.base)||!dev->BindGraphicsTexture2DV1(cmd,4,a.mr)||
               !dev->BindGraphicsUniformBufferV1(cmd,5,a.params)||(a.mapped&&!dev->BindGraphicsTexture2DV1(cmd,6,a.normal))||
               (!gbuffer&&!dev->BindGraphicsUniformBufferV1(cmd,7,cameraBuffer)))return false;
            dev->BindVertexBuffer(cmd,a.vb,sizeof(MeshVertex));if(!dev->DrawIndexedRangeV1(cmd,a.ib,0,a.count))return false;
        }return true;
    };
    std::ofstream csv(out/"timing.csv");csv<<"frame,forward_first,geometry_ns,resolve_ns,forward_ns,geometry_cpu_ns,resolve_cpu_ns,forward_cpu_ns\n";
    std::ofstream tileStats(out/"tiles.csv");tileStats<<"frame,build_ns,tile_count,candidate_count,all_light_count\n";
    constexpr unsigned frames=80;
    for(unsigned frame=0;frame<frames;++frame){
        auto pos=eye;pos.x+=.10f*std::sin(float(frame)*.35f);pos.z+=.08f*std::sin(float(frame)*.25f);
        const auto view=math::LookAtRH(pos,target,{0,1,0});
        const auto proj=math::PerspectiveFovRH(fov*.01745329252f,float(W)/H,nearPlane,100000);
        camera.eye[0]=pos.x;camera.eye[1]=pos.y;camera.eye[2]=pos.z;
        for(unsigned i=0;i<3;++i){
            camera.right[i]=view.at(i,0)/proj.at(0,0);
            camera.up[i]=-view.at(i,1)/proj.at(1,1);
            camera.forward[i]=-view.at(i,2);
        }
        camera.projection[0]=-proj.at(2,2);camera.projection[1]=proj.at(3,2);
        camera.projection[2]=1.f/W;camera.projection[3]=1.f/H;
        if(tiled){
            const auto begin=std::chrono::steady_clock::now();
            tileUniform.camera=camera;
            if(!tileUniform.tiles.build(W,H,camera.eye,camera.right,camera.up,camera.forward,camera.projection,camera.lights,lights))return fail("tile cull");
            const auto elapsed=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-begin).count();
            unsigned total=0,nt=((W+31)/32)*((H+31)/32);
            for(unsigned i=0;i<nt;++i){auto mask=tileUniform.tiles.masks[i];while(mask){mask&=mask-1;++total;}}
            tileStats<<frame<<','<<elapsed<<','<<nt<<','<<total<<','<<nt*lights<<'\n';
            if(!dev->UpdateBuffer(cameraBuffer,0,&tileUniform,sizeof(tileUniform)))return fail("update tiles");
            if(frame+1==frames){std::ofstream f(out/"tile_masks.raw",std::ios::binary);f.write(reinterpret_cast<const char*>(tileUniform.tiles.masks.data()),sizeof(tileUniform.tiles.masks));if(!f)return fail("tile capture");}
        }else if(!dev->UpdateBuffer(cameraBuffer,0,&camera,sizeof(camera)))return fail("update camera");
        auto vp=math::Multiply(view,proj);
        if(frame+1==frames){std::ofstream f(out/"camera.raw",std::ios::binary);f.write(reinterpret_cast<const char*>(&camera),sizeof(camera));if(!f)return fail("camera record");}
        for(int i=0;i<4;++i)vp.at(i,1)=-vp.at(i,1);
        GeometryBufferV1::Handles h{};if(!gb.Acquire(h,err))return fail("lease");
        FrameGraph graph;FrameGraphResource r[7];
        for(unsigned i=0;i<7;++i){FrameGraphResourceDesc d{};d.texture=i==3||i==5?hdr:desc[i<3?i:2];d.transient=i<3;r[i]=graph.CreateResource("plane"+std::to_string(i),d);}
        const bool forwardFirst=(frame&1u)!=0;
        FrameGraphPass fwd{};
        auto addForward=[&](){return graph.AddPass("forward",{{r[5],FrameGraphUsage::ColorAttachmentWrite},{r[6],FrameGraphUsage::DepthAttachmentWrite}});};
        if(forwardFirst)fwd=addForward();
        const auto geo=graph.AddPass("geometry",{{r[0],FrameGraphUsage::ColorAttachmentWrite},{r[1],FrameGraphUsage::ColorAttachmentWrite},{r[2],FrameGraphUsage::DepthAttachmentWrite}});
        const auto light=graph.AddPass("resolve",{{r[0],FrameGraphUsage::ShaderRead},{r[1],FrameGraphUsage::ShaderRead},{r[2],FrameGraphUsage::ShaderRead},{r[3],FrameGraphUsage::ColorAttachmentWrite},{r[4],FrameGraphUsage::DepthAttachmentWrite}});
        if(!forwardFirst)fwd=addForward();
        FrameGraphPass copy{};
        if(frame+1==frames)copy=graph.AddPass("readback",{{r[0],FrameGraphUsage::CopySource},{r[1],FrameGraphUsage::CopySource},{r[2],FrameGraphUsage::CopySource},{r[3],FrameGraphUsage::CopySource},{r[5],FrameGraphUsage::CopySource}});
        CompiledFrameGraph plan;if(!graph.Compile(plan,err))return fail("graph compile");
        auto cmd=dev->BeginCommandList();if(!cmd)return fail("command");
        FrameGraphExecution ex(*dev,cmd,plan,{h[0],h[1],h[2],result,dummy,forward,forwardDepth});
        if(!ex.EnablePassTiming(geo,GpuTimestampScope::GeometryBuffer,true)||!ex.EnablePassTiming(light,GpuTimestampScope::Composite,true)||!ex.EnablePassTiming(fwd,GpuTimestampScope::SceneRaster,true))return fail("timing");
        auto recordDeferred=[&](){
            if(!ex.BeginPass(geo,err)||!dev->BeginTextureMrtPassV1(cmd,h.data(),2,h[2],clear)||!drawScene(cmd,vp,true))return false;
            dev->EndRenderPass(cmd);if(!ex.EndPass(geo,err)||!ex.BeginPass(light,err)||!dev->BeginTextureRenderPass(cmd,result,dummy,clear[0]))return false;
            dev->SetViewport(cmd,W,H);dev->SetPipeline(cmd,resolve);const auto identity=math::Identity();dev->SetPushConstants(cmd,identity.values.data(),64);
            for(unsigned i=0;i<3;++i)if(!dev->BindGraphicsTexture2DV1(cmd,i,h[i]))return false;
            if(!dev->BindGraphicsUniformBufferV1(cmd,7,cameraBuffer))return false;
            dev->BindVertexBuffer(cmd,vb,sizeof(MeshVertex));if(!dev->DrawIndexedRangeV1(cmd,ib,0,3))return false;
            dev->EndRenderPass(cmd);return ex.EndPass(light,err);
        };
        auto recordForward=[&](){
            if(!ex.BeginPass(fwd,err)||!dev->BeginTextureRenderPass(cmd,forward,forwardDepth,clear[0])||!drawScene(cmd,vp,false))return false;
            dev->EndRenderPass(cmd);return ex.EndPass(fwd,err);
        };
        if(forwardFirst?(!recordForward()||!recordDeferred()):(!recordDeferred()||!recordForward()))return fail("record passes");
        if(copy){
            if(!ex.BeginPass(copy,err))return fail("copy begin");
            const TextureHandle t[]={h[0],h[1],h[2],result,forward};
            for(unsigned i=0;i<5;++i)if(!dev->TransitionBuffer(cmd,read[i],BufferState::CopyDestination)||!dev->CopyTextureToBuffer(cmd,t[i],read[i],0,rowPitch(i))||!dev->TransitionBuffer(cmd,read[i],BufferState::HostRead))return fail("copy");
            if(!ex.EndPass(copy,err))return fail("copy end");
        }
        if(!ex.Complete(err))return fail("graph completion");
        dev->EndCommandList(cmd);const auto fence=dev->Submit(cmd);
        if(!fence||!gb.MarkSubmitted(h,fence)||!dev->WaitForValue(fence))return fail("fence");
        GpuTimestampResult ts[32]{};auto n=dev->CollectGpuTimestamps(ts,32);
        std::uint64_t times[3]{};for(unsigned i=0;i<n;++i)if(ts[i].submissionSerial==fence){
            if(ts[i].scope==GpuTimestampScope::GeometryBuffer)times[0]=ts[i].durationNanoseconds;
            if(ts[i].scope==GpuTimestampScope::Composite)times[1]=ts[i].durationNanoseconds;
            if(ts[i].scope==GpuTimestampScope::SceneRaster)times[2]=ts[i].durationNanoseconds;
        }
        if(!times[0]||!times[1]||!times[2])return fail("missing timestamps");
        std::uint64_t cpuTimes[3]{};
        for(auto& t:ex.Timings()){
            if(t.scope==GpuTimestampScope::GeometryBuffer)cpuTimes[0]=t.cpuNanoseconds;
            if(t.scope==GpuTimestampScope::Composite)cpuTimes[1]=t.cpuNanoseconds;
            if(t.scope==GpuTimestampScope::SceneRaster)cpuTimes[2]=t.cpuNanoseconds;
        }
        csv<<frame<<','<<forwardFirst<<','<<times[0]<<','<<times[1]<<','<<times[2];
        for(auto t:cpuTimes)csv<<','<<t;
        csv<<'\n';
        if(copy)for(unsigned i=0;i<5;++i){
            std::vector<unsigned char> data(std::size_t(rowPitch(i))*H);
            if(!dev->ReadBuffer(read[i],0,data.data(),data.size()))return fail("capture");
            std::ofstream file(out/("plane"+std::to_string(i)+".raw"),std::ios::binary);file.write(reinterpret_cast<const char*>(data.data()),data.size());if(!file)return fail("file");
        }
    }
    std::cout<<"PASS scene material GBuffer: "<<W<<"x"<<H<<" bytes="<<gb.AllocatedBytes()<<" frames="<<frames<<"\n";
    return csv?0:1;
    }catch(const std::exception& e){std::cerr<<e.what();return 1;}
}
