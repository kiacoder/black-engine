// Default strict software-only Scene renderer integration; opt-in native GPU modes.
#include "renderer.h"
#include "rhi/rhi_device.h"
#include "shaders/black_mesh_certified_frontier_sources.h"
#include "skin_deform.h"
#include "black_mesh_asset.h"
#include "black_mesh_page_residency.h"
#include "black_mesh_lod_selection.h"
#include "render_animated_page_culling.h"
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>
#include <filesystem>
#include <iostream>
#include <set>
#include <string_view>
#include <thread>

using namespace black;
using namespace black::mesh;
namespace {
int fail(const std::string& msg){std::cerr<<"FAIL: "<<msg<<'\n';return 1;}
MeshData MakeGrid(bool dqs,bool inverseTranspose){
    MeshData mesh;
    mesh.dualQuaternionSkinning=dqs;
    mesh.jointInverseTransposeNormals=inverseTranspose;
    for(std::uint32_t y=0;y<=8;++y)for(std::uint32_t x=0;x<=8;++x) {
        mesh.vertices.push_back({{-.4f+x*.1f,-.4f+y*.1f,.5f},{.55f+x*.04f,.18f+y*.04f,.1f}});
        mesh.normals.push_back({0.f,0.f,1.f});
        mesh.tangents.push_back({1.f,0.f,0.f,1.f});
        mesh.texcoords0.push_back({float(x)/8,float(y)/8});
        mesh.jointIndices.push_back({0,1,2,3});
        mesh.jointWeights.push_back({.125f,.125f,.125f,.125f});
        mesh.jointIndices1.push_back({4,5,6,7});
        mesh.jointWeights1.push_back({.125f,.125f,.125f,.125f});
    }
    for(std::uint32_t y=0;y<8;++y)for(std::uint32_t x=0;x<8;++x){
        const auto a=y*9+x,b=a+1,c=a+9,d=c+1;
        mesh.indices.insert(mesh.indices.end(),{a,b,d,a,d,c});
    }
    return mesh;
}
struct TempFile {std::filesystem::path path;~TempFile(){std::error_code e;std::filesystem::remove(path,e);}};
struct HiddenWindow {HWND value{};~HiddenWindow(){if(value)DestroyWindow(value);}};
}
namespace {
using Pixels=std::vector<std::uint8_t>;
constexpr unsigned extent=96;
struct Capture {
    const char* label;
    math::Mat4 world;
    std::vector<math::Mat4> palette;
    bool coarse;
    Pixels pixels;
};
struct Coverage {unsigned count{};double centerX{};};
Coverage Foreground(const Pixels& image,const std::array<std::uint8_t,4>& clear){
    Coverage result;
    for(unsigned y=0;y<extent;++y)for(unsigned x=0;x<extent;++x){
        const auto i=(y*extent+x)*4u;
        if(!std::equal(clear.begin(),clear.end(),image.begin()+i)){
            ++result.count;result.centerX+=x;
        }
    }
    if(result.count)result.centerX/=result.count;
    return result;
}
// Independently assemble the same explicit root frontier from the canonical
// atlas, without using GPU residency, draw arguments, or page byte decoding.
bool MakeRootMesh(const GpuLodHierarchy& atlas,MeshData& root){
    const auto& g=atlas.geometry;
    root.vertices=g.vertices;root.normals=g.normals;root.tangents=g.tangents;
    root.texcoords0=g.texcoords0;root.jointIndices=g.jointIndices;
    root.jointWeights=g.jointWeights;root.jointIndices1=g.jointIndices1;
    root.jointWeights1=g.jointWeights1;root.dualQuaternionSkinning=g.dualQuaternionSkinning;
    root.jointInverseTransposeNormals=g.jointInverseTransposeNormals;
    for(auto id:atlas.rootNodes){
        if(id>=atlas.nodes.size())return false;
        for(auto c:atlas.nodes[id].coarseClusterIds){
            if(c>=g.clusters.size())return false;
            const auto& cluster=g.clusters[c];
            for(std::uint32_t i=0;i<cluster.indexCount;++i)
                root.indices.push_back(cluster.vertexOffset+g.indices[cluster.indexOffset+i]);
        }
    }
    return !root.indices.empty()&&Scene::ValidateMeshData(root);
}
int VerifyMultiple(Renderer& renderer,const char* policy,
    const MeshData& source,const MeshData& coarseSource,const std::shared_ptr<const MeshData>& owner,
    const std::wstring& bsxPath){
    using Mode=Renderer::StreamedSkinLodModeV1;
    using Result=Renderer::StreamedSkinFrameResultV1;
    using Pose=Renderer::StreamedSkinPoseV1;
    Scene scene;
    auto worldA=math::Identity(),worldB=math::Identity();
    worldA.at(3,0)=-.15f;worldA.at(3,2)=.1f;
    worldB.at(3,0)=.15f;worldB.at(3,2)=-.1f;
    const auto a=scene.Add({owner,worldA}),b=scene.Add({owner,worldB});
    if(!a||!b||!scene.SetBlackMeshLodEnabled(a,true)||!scene.SetBlackMeshLodEnabled(b,true))
        return fail("multi-instance Scene source");
    std::vector<math::Mat4> paletteA(8,math::Identity()),paletteB(8,math::Identity());
    for(unsigned j=4;j<8;++j){paletteA[j].at(3,0)=-.4f;paletteB[j].at(3,0)=.4f;}
    // Reverse registration and pose order intentionally. The two actors
    // share one immutable BSX owner, but not residency, palette or output.
    constexpr auto budget=2u*1024u*1024u;
    std::array<Pose,2> poses{{{b,paletteB,Mode::coarsePreview},{a,paletteA,Mode::lossless}}};
    if(!renderer.BindGpuStreamedSkinMeshV1(scene,b,bsxPath,budget,budget))
        return fail("first shared-owner registration: "+renderer.LastError());
    if(renderer.RenderGpuStreamedSkinSceneV1(scene,std::span(poses).first(1))!=Result::invalid||
       renderer.Render(scene))return fail("partial registration must not render");
    if(!renderer.BindGpuStreamedSkinMeshV1(scene,a,bsxPath,budget,budget))
        return fail("second shared-owner registration: "+renderer.LastError());
    if(renderer.BindGpuStreamedSkinMeshV1(scene,a,bsxPath,budget,budget))
        return fail("duplicate slot registration accepted");
    auto duplicate=poses;duplicate[1]=duplicate[0];
    if(renderer.RenderGpuStreamedSkinSceneV1(scene,duplicate)!=Result::invalid||
       renderer.RenderGpuStreamedSkinV1(scene,a,paletteA)!=Result::invalid)
        return fail("duplicate or incomplete pose list accepted");
    const auto present=[&](){
        for(unsigned i=0;i<2000;++i){
            const auto result=renderer.RenderGpuStreamedSkinSceneV1(scene,poses);
            if(result==Result::presented)return true;
            if(result!=Result::streaming){std::cerr<<renderer.LastError()<<'\n';return false;}
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    };
    Pixels overlap,oneVisible;
    if(!present()||!renderer.LastVerificationFramePixels(overlap)||overlap.size()!=extent*extent*4u)
        return fail("two independently posed actors shared depth framebuffer");
    const auto combined=renderer.LastGpuStreamedSkinFrameStatsV1();
    auto shortPose=poses;
    shortPose[0].objectLocalPalette=std::span(paletteB).first(7);
    Pixels unchanged;
    if(renderer.RenderGpuStreamedSkinSceneV1(scene,shortPose)!=Result::invalid||
       !renderer.LastVerificationFramePixels(unchanged)||unchanged!=overlap)
        return fail("invalid secondary palette must not present a partial frame");
    if(combined.entities!=2||combined.coarseEntities!=1||
       combined.selectedTriangles!=source.indices.size()/3u+coarseSource.indices.size()/3u||
       combined.drawnTriangles!=combined.selectedTriangles)
        return fail("multi-instance independent selection and draw totals");
    const auto overlapWorldB=worldB;worldB.at(3,0)=20.f;
    if(!scene.UpdateTransform(b,worldB)||!present()||
       !renderer.LastVerificationFramePixels(oneVisible)||oneVisible.size()!=overlap.size())
        return fail("independent posed actor culling framebuffer");
    const auto culled=renderer.LastGpuStreamedSkinFrameStatsV1();
    if(culled.entities!=2||culled.coarseEntities!=1||!culled.culledPages||
       culled.drawnTriangles!=source.indices.size()/3u||overlap==oneVisible)
        return fail("culling one actor must not affect its shared-owner neighbor");
    // A reused Scene slot cannot adopt the retired actor's palette or pages.
    if(!scene.Remove(b))return fail("remove streamed actor");
    const auto replacement=scene.Add({owner,worldB});
    if(!replacement||replacement.index!=b.index||replacement.generation==b.generation||
       !scene.SetBlackMeshLodEnabled(replacement,true))
        return fail("reused Scene slot fixture");
    if(renderer.BindGpuStreamedSkinMeshV1(scene,replacement,bsxPath,budget,budget)||
       renderer.RenderGpuStreamedSkinSceneV1(scene,poses)!=Result::invalid)
        return fail("stale registration inherited by new entity generation");
    if(!renderer.UnbindGpuStreamedSkinMeshV1(scene,b)||
       !renderer.BindGpuStreamedSkinMeshV1(scene,replacement,bsxPath,budget,budget))
        return fail("retire original generation and bind new one");
    poses[0].entity=replacement;
    Pixels replaced;
    if(!present()||!renderer.LastVerificationFramePixels(replaced)||replaced!=oneVisible)
        return fail("new generation independent residency or unchanged neighbor");
    if(!renderer.UnbindGpuStreamedSkinMeshV1(scene,replacement)||
       !renderer.UnbindGpuStreamedSkinMeshV1(scene,a))
        return fail("multi-instance fence-gated retirement");
    MeshData cpuA,cpuB;std::string error;
    if(!DeformSkinMeshWorldV1(source,paletteA,cpuA,error)||
       !DeformSkinMeshWorldV1(coarseSource,paletteB,cpuB,error))
        return fail("multi-instance CPU oracle: "+error);
    const auto staticA=std::make_shared<MeshData>(std::move(cpuA));
    const auto staticB=std::make_shared<MeshData>(std::move(cpuB));
    unsigned exact=0,total=0,maxDelta=0;
    for(bool hideB:{false,true}){
        Scene cpuScene;
        if(!cpuScene.Add({staticA,worldA})||!cpuScene.Add({staticB,hideB?worldB:overlapWorldB}))
            return fail("independent two-actor CPU Scene");
        Pixels cpu;
        const auto& gpu=hideB?oneVisible:overlap;
        if(!renderer.Render(cpuScene)||!renderer.LastVerificationFramePixels(cpu)||cpu.size()!=gpu.size())
            return fail("multi-instance CPU framebuffer");
        for(std::size_t i=0;i<cpu.size();i+=4){
            unsigned delta=0;
            for(unsigned k=0;k<4;++k)delta=std::max(delta,unsigned(std::abs(int(cpu[i+k])-int(gpu[i+k]))));
            exact+=delta==0;++total;maxDelta=std::max(maxDelta,delta);
            if(delta>1)return fail(std::string("multi-instance framebuffer mismatch: ")+policy);
        }
    }
    std::cout<<"PASS: MULTI "<<policy<<" shared BSX owner, 2 independently posed actors, "
             <<combined.selectedTriangles<<" selected triangles, "<<culled.culledPages
             <<" culled pages for hidden actor, "<<exact<<"/"<<total
             <<" exact pixels, max delta "<<maxDelta<<", duplicate/stale/partial/short-palette rejected, generation reuse exact\n";
    return 0;
}
int VerifyMode(Renderer& renderer,const char* adapterProof,const char* policy,bool dqs,bool inverseTranspose){
    const auto source=MakeGrid(dqs,inverseTranspose);
    RecursiveSpatialLodOptions options;
    options.maximumLevels=2;options.minimumTriangles=8;
    options.mergedClustering.maxTrianglesPerCluster=16;
    options.mergedClustering.preserveSecondarySkinning=true;
    options.spatial.maximumTrianglesPerGroup=32;options.spatial.targetTriangleRatio=.6;
    options.spatial.parent.parentClustering.maxTrianglesPerCluster=16;
    options.spatial.parent.parentClustering.preserveSecondarySkinning=true;
    options.spatial.parent.geometricError.subdivisionDepth=2;
    RecursiveSpatialLodHierarchy recursive;
    std::vector<RecursiveSpatialLodGroupLink> links;
    GpuLodHierarchy atlas;
    BlackMeshPageLayout layout;
    BlackMeshPageLayoutOptions pageOpts;pageOpts.targetPageBytes=2048;pageOpts.preserveSecondarySkinning=true;
    if(!BuildRecursiveSpatialLodHierarchy(source,recursive,options)||
       !BuildRecursiveSpatialLodGroupLinks(recursive,links)||
       !BuildGpuLodHierarchy(recursive,links,atlas,true)||
       !BuildBlackMeshPageLayout(atlas,layout,pageOpts))return fail("prepare exact streamed Scene asset");
    TempFile temp{std::filesystem::temp_directory_path()/("black-scene-streamed-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bsx")};
    std::string error;
    if(!WriteBlackMeshAsset(temp.path.wstring(),source,atlas,error,&layout))return fail(error);
    MappedBsxAsset mapped;
    BlackMeshRuntimeAsset loaded;
    if(!mapped.Open(temp.path.wstring(),error)||!LoadBlackMeshRuntimeAsset(mapped,loaded,error,true))return fail(error);
    mapped.Close();
    Scene scene;
    const auto actor=scene.Add({loaded.sourceMesh,math::Identity()});
    if(!scene.SetBlackMeshLodEnabled(actor,true))return fail("Scene LOD flag");
    if(!renderer.BindGpuStreamedSkinMeshV1(scene,actor,temp.path.wstring(),2u*1024u*1024u,2u*1024u*1024u))
        return fail(renderer.LastError());
    if(renderer.Render(scene))return fail("legacy renderer drew bind pose despite animated binding");
    using Mode=Renderer::StreamedSkinLodModeV1;
    using Result=Renderer::StreamedSkinFrameResultV1;
    std::vector<math::Mat4> palette(8,math::Identity());
    auto world=math::Identity();
    std::vector<Capture> captures;
    const auto capture=[&](const char* label,bool coarse){
        Capture c{label,world,palette,coarse,{}};
        if(!renderer.LastVerificationFramePixels(c.pixels)||c.pixels.size()!=extent*extent*4u)
            return false;
        captures.push_back(std::move(c));return true;
    };
    const auto present=[&](Mode mode){
        for(unsigned i=0;i<2000;++i){
            const auto result=renderer.RenderGpuStreamedSkinV1(scene,actor,palette,mode);
            if(result==Result::presented)return true;
            if(result!=Result::streaming){std::cerr<<renderer.LastError()<<'\n';return false;}
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    };
    if(!present(Mode::lossless)||!capture("bind",false))return fail("lossless animated pixels");
    const auto full=renderer.LastGpuStreamedSkinFrameStatsV1();
    if(full.selectedTriangles!=source.indices.size()/3u||full.drawnTriangles!=full.selectedTriangles||
       !full.draws||full.coarsePreview)return fail("lossless frontier and actual submitted draws");
    if(!present(Mode::coarsePreview)||!capture("coarse-bind",true))return fail("explicit coarse animated pixels");
    const auto coarse=renderer.LastGpuStreamedSkinFrameStatsV1();
    if(!coarse.coarsePreview||!coarse.draws||coarse.selectedTriangles>=full.selectedTriangles)
        return fail("explicit coarse preview actually reduces selected triangles");
    // All bind positions are outside clip space after the Scene entity moves
    // +2, but the second four joints move the posed geometry back into view.
    world.at(3,0)=2.f;
    if(!scene.UpdateTransform(actor,world))return fail("Scene transform update");
    for(std::size_t j=4;j<8;++j)palette[j].at(3,0)=-3.25f;
    if(!present(Mode::lossless)||!capture("secondary-motion",false))return fail("secondary-only motion into view");
    const auto moving=renderer.LastGpuStreamedSkinFrameStatsV1();
    if(!moving.draws||moving.drawnTriangles!=full.drawnTriangles)
        return fail("stale bind pose must not cull animated geometry in view");
    if(!present(Mode::coarsePreview)||!capture("coarse-motion",true))return fail("coarse posed pixels");
    // A genuinely non-translation pose: rigid rotation for DQS, anisotropic
    // scaling for the ordinary and inverse-transpose LBS profiles.
    world=math::Identity();
    if(!scene.UpdateTransform(actor,world))return fail("pose world reset");
    palette.assign(8,math::Identity());
    for(std::size_t j=4;j<8;++j){
        if(dqs){
            const float c=std::cos(.42f),v=std::sin(.42f);
            palette[j].at(0,0)=c;palette[j].at(0,1)=v;
            palette[j].at(1,0)=-v;palette[j].at(1,1)=c;
        }else{
            palette[j].at(0,0)=1.2f;palette[j].at(1,1)=.8f;
        }
        palette[j].at(3,1)=.25f;
    }
    if(!present(Mode::lossless)||!capture("rotation-or-scale",false))return fail("non-translation posed pixels");
    world.at(3,0)=20.f;
    if(!scene.UpdateTransform(actor,world)||!present(Mode::lossless)||!capture("outside",false))return fail("posed page outside frustum frame");
    const auto outside=renderer.LastGpuStreamedSkinFrameStatsV1();
    if(outside.draws!=0||outside.culledPages!=outside.selectedPages)
        return fail("posed page conservative culling");
    if(!renderer.UnbindGpuStreamedSkinMeshV1(scene,actor))return fail(renderer.LastError());
    MeshData coarseSource;
    if(!MakeRootMesh(atlas,coarseSource)||coarseSource.indices.size()/3u!=coarse.selectedTriangles)
        return fail("independent CPU coarse frontier");
    const auto& blank=captures.back().pixels;
    std::array<std::uint8_t,4> clear{};
    std::copy_n(blank.begin(),4,clear.begin());
    if(Foreground(blank,clear).count!=0)return fail("culled frame not uniformly clear");
    // The test must actually exercise interpolated vertex colors, not just
    // silhouette coverage of a uniformly colored rectangle.
    std::set<std::array<std::uint8_t,4>> colors;
    const auto& basePixels=captures.front().pixels;
    for(std::size_t i=0;i<basePixels.size();i+=4){
        std::array<std::uint8_t,4> rgba{};
        std::copy_n(basePixels.begin()+i,4,rgba.begin());
        if(rgba!=clear)colors.insert(rgba);
    }
    if(colors.size()<32)return fail("vertex color gradient absent from actual framebuffer");
    const auto initial=Foreground(captures.front().pixels,clear);
    const auto moved=Foreground(captures[2].pixels,clear);
    if(initial.count<900||moved.count<900||moved.centerX-initial.centerX<12.)
        return fail("secondary animation did not actually move visible pixels");
    if(Foreground(captures[4].pixels,clear).count<700||
       captures[4].pixels==captures.front().pixels)
        return fail("non-translation pose did not change framebuffer");
    unsigned compared=0,exact=0,withinOne=0,maxDelta=0;
    for(const auto& c:captures){
        MeshData deformed;
        if(!DeformSkinMeshWorldV1(c.coarse?coarseSource:source,c.palette,deformed,error))
            return fail("CPU deformation oracle: "+error);
        Scene cpuScene;
        cpuScene.Add({std::make_shared<MeshData>(std::move(deformed)),c.world});
        Pixels cpu;
        if(!renderer.Render(cpuScene)||!renderer.LastVerificationFramePixels(cpu)||
           cpu.size()!=c.pixels.size())return fail("ordinary CPU mesh framebuffer: "+renderer.LastError());
        unsigned frameExact=0,frameNear=0,frameMax=0;
        for(std::size_t i=0;i<cpu.size();i+=4){
            unsigned delta=0;
            for(unsigned k=0;k<4;++k)delta=std::max(delta,unsigned(std::abs(int(cpu[i+k])-int(c.pixels[i+k]))));
            frameMax=std::max(frameMax,delta);
            frameExact+=delta==0;frameNear+=delta<=1;
        }
        const unsigned total=extent*extent;
        std::cout<<"PIXELS "<<policy<<" "<<c.label<<": exact "<<frameExact<<"/"<<total
                 <<", within 1 "<<frameNear<<"/"<<total<<", max channel delta "<<frameMax
                 <<", foreground CPU/GPU "<<Foreground(cpu,clear).count<<"/"<<Foreground(c.pixels,clear).count<<"\n";
        if(frameNear!=total)return fail(std::string("CPU/GPU framebuffer mismatch: ")+policy+" "+c.label);
        compared+=total;exact+=frameExact;withinOne+=frameNear;maxDelta=std::max(maxDelta,frameMax);
    }
    std::cout<<"PASS: "<<adapterProof<<" Scene animated draws "<<policy<<", lossless "<<full.selectedTriangles
             <<" triangles, explicit coarse "<<coarse.selectedTriangles
             <<", secondary motion visible, posed outside pages "<<outside.culledPages<<" culled; "
             <<exact<<"/"<<compared<<" exact pixels, "<<withinOne<<" within 1, max delta "<<maxDelta
             <<", centroid shift "<<moved.centerX-initial.centerX<<" px, "<<colors.size()<<" foreground colors\n";
    if(VerifyMultiple(renderer,policy,source,coarseSource,loaded.sourceMesh,temp.path.wstring()))return 1;
    return 0;
}

}
namespace {
int VerifyNativeBasePbr(bool software,rhi::Api api){
    HiddenWindow window{CreateWindowW(L"STATIC",L"Black-Mesh native base PBR",
        WS_POPUP,0,0,extent,extent,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr)};
    if(!window.value)return fail("native base hidden window");
    Renderer renderer;renderer.SetGpuHint(software?"warp":"nvidia");renderer.SetVsync(false);
    renderer.SetVerificationReadbackEnabled(true);
    RendererOptionsV1 options{RendererProfileV1::NativeHorizonV1,true,true};
    options.nativeBlackMeshSourceTriangleBudget=1024;
    options.nativeBlackMeshStreamedBaseRasterV1=true;
    if(!renderer.Initialize(window.value,extent,extent,api,options))
        return fail("native base renderer: "+renderer.LastError());
    const auto identity=renderer.Diagnostics();
    const auto backend=api==rhi::Api::Vulkan?"Vulkan":"Direct3D 12";
    if(identity.backendName!=backend||renderer.IsVerifiedSoftwareAdapterV1()!=software||
       (!software&&identity.adapterName.find(L"NVIDIA")==std::wstring::npos))
        return fail("native base adapter identity");
    renderer.SetView(math::LookAtRH({0,0,3},{0,0,0},{0,1,0}));
    renderer.SetProjection(math::PerspectiveFovRH(.8f,1.f,.1f,100.f));
    auto source=MakeGrid(false,false);
    source.jointIndices.clear();source.jointWeights.clear();
    source.jointIndices1.clear();source.jointWeights1.clear();
    RecursiveSpatialLodOptions prep;
    prep.maximumLevels=2;prep.minimumTriangles=8;
    prep.mergedClustering.maxTrianglesPerCluster=16;
    prep.spatial.maximumTrianglesPerGroup=32;prep.spatial.targetTriangleRatio=.6;
    prep.spatial.parent.parentClustering.maxTrianglesPerCluster=16;
    prep.spatial.parent.geometricError.subdivisionDepth=2;
    RecursiveSpatialLodHierarchy recursive;
    std::vector<RecursiveSpatialLodGroupLink> links;
    GpuLodHierarchy atlas;BlackMeshPageLayout layout;
    BlackMeshPageLayoutOptions pages;pages.targetPageBytes=2048;
    if(!BuildRecursiveSpatialLodHierarchy(source,recursive,prep)||
       !BuildRecursiveSpatialLodGroupLinks(recursive,links)||
       !BuildGpuLodHierarchy(recursive,links,atlas)||
       !BuildBlackMeshPageLayout(atlas,layout,pages))return fail("native base hierarchy");
    TempFile temp{std::filesystem::temp_directory_path()/("black-native-base-pbr-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bsx")};
    std::string error;MappedBsxAsset mapped;BlackMeshRuntimeAsset loaded;
    if(!WriteBlackMeshAsset(temp.path.wstring(),source,atlas,error,&layout)||
       !mapped.Open(temp.path.wstring(),error)||!LoadBlackMeshRuntimeAsset(mapped,loaded,error)||
       !loaded.pageLayout)return fail("native base BSX "+error);
    std::vector<BlackMeshPageFileRange> ranges;
    for(std::uint32_t id=0;id<loaded.pageLayout->pages.size();++id){
        BlackMeshPageFileRange range;
        if(!GetBlackMeshPagePayloadFileRange(mapped,*loaded.pageLayout,id,range,error))
            return fail("native base BSX range "+error);
        ranges.push_back(range);
    }
    mapped.Close();
    std::vector<std::uint8_t> texturedReference;
    for(bool normalMapped:{false,true}){
        auto owner=std::make_shared<MeshData>(source);
        auto material=std::make_shared<horizon::MaterialAssetV1>();
        material->baseColor={2,2,horizon::ColorEncodingV1::SRGB,{180,70,30,255,90,170,70,255,70,90,200,255,210,190,60,255}};
        material->metallicRoughness={1,1,horizon::ColorEncodingV1::Linear,{0,180,35,255}};
        material->doubleSided=true;
        if(normalMapped)material->normalMap={1,1,horizon::ColorEncodingV1::Linear,{210,128,220,255}};
        owner->material=material;
        Scene scene;auto lighting=scene.LightingV1();lighting.sun.enabled=true;
        lighting.sun.directional.directionToLight={.8f,0,.6f};lighting.sun.directional.illuminanceLux=9;
        if(!scene.SetLightingV1(lighting))return fail("native base lighting");
        const auto actor=scene.Add({owner,math::Identity()});
        if(!actor||!scene.SetBlackMeshLodEnabled(actor,true)||
           !renderer.SetBlackMeshPreprocessedHierarchy(owner,loaded.hierarchy))return fail("native base owner");
        using Pixels=std::vector<std::uint8_t>;
        auto capture=[&](Pixels& image){
            return renderer.Render(scene)&&renderer.LastVerificationLinearHdrV1(image)&&image.size()==extent*extent*8u;
        };
        Pixels reference,frame;
        if(!capture(reference)||!renderer.Diagnostics().blackHorizonLitDrawCalls||
           renderer.Diagnostics().blackMeshStreamingDrawEntities)return fail("native base ordinary oracle "+renderer.LastError());
        // Require actual nonuniform material radiance, not a blank frame.
        std::set<std::array<std::uint8_t,8>> colors;
        for(std::size_t i=0;i<reference.size();i+=8){
            std::array<std::uint8_t,8> pixel{};std::copy_n(reference.begin()+i,8,pixel.begin());colors.insert(pixel);
        }
        if(colors.size()<16)return fail("native base ordinary radiance empty");
        if(normalMapped&&reference==texturedReference)return fail("normal-map oracle unchanged");
        if(!normalMapped)texturedReference=reference;
        constexpr auto budget=2u*1024u*1024u;
        if(!renderer.SetBlackMeshStreamingSource(owner,temp.path.wstring(),loaded.pageLayout,ranges,budget,budget))
            return fail("native base registration "+renderer.LastError());
        bool waiting=false,resident=false;std::uint32_t actualPages=0,actualClusters=0;
        for(unsigned tries=0;tries<160;++tries){
            if(!capture(frame))return fail("native base frame "+renderer.LastError());
            const auto d=renderer.Diagnostics();
            if(frame!=reference)return fail("native base framebuffer differs from full source");
            if(d.blackMeshStreamingDrawEntities==0){
                waiting=true;
            }else{
                actualPages=d.blackMeshStreamingDrawPageBatches;
                actualClusters=d.blackMeshStreamingDrawClusters;
                if(d.blackMeshStreamingDrawEntities!=1||actualPages<2||actualClusters!=atlas.baseClusterCount||
                   !d.gpuIndirectDrawCalls||!d.blackHorizonLitDrawCalls||d.blackMeshLodAtlasClusters)
                    return fail("native base actual resident draw diagnostics");
                resident=true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        if(!waiting||!resident)return fail("native base fallback or resident branch not observed");
        if(!capture(frame)||frame!=reference||!renderer.Diagnostics().blackMeshStreamingDrawEntities)
            return fail("native base steady residency");
        // A rejected replacement cannot discard the already qualified stream.
        if(renderer.SetBlackMeshStreamingSource(owner,temp.path.wstring(),loaded.pageLayout,ranges,1,1)||
           !capture(frame)||frame!=reference||!renderer.Diagnostics().blackMeshStreamingDrawEntities)
            return fail("native base rejected replacement preserves resident draw");
        if(!scene.SetBlackMeshLodEnabled(actor,false)||!capture(frame)||frame!=reference||
           renderer.Diagnostics().blackMeshStreamingDrawEntities)
            return fail("native base LOD opt-out draws ordinary source");
        if(!scene.SetBlackMeshLodEnabled(actor,true)||!capture(frame)||frame!=reference||
           !renderer.Diagnostics().blackMeshStreamingDrawEntities)
            return fail("native base re-enable restores stream");
        renderer.ClearBlackMeshStreamingSource(owner);
        if(!capture(frame)||frame!=reference||renderer.Diagnostics().blackMeshStreamingDrawEntities||
           renderer.Diagnostics().blackMeshStreamingEnabled)return fail("native base clear fallback");
        std::cout<<"NATIVE BASE PBR "<<(normalMapped?"normal-mapped":"textured")
                 <<" pages="<<actualPages<<" clusters="<<actualClusters<<" exact "<<extent*extent
                 <<" HDR pixels, fallback, rejected replacement, opt-out/re-enable and clear exact\n";
    }
    std::cout<<"PASS native base PBR "<<(software?"verified WARP":"verified NVIDIA")
             <<" backend="<<backend<<" separate full-source shadows retained\n";
    return 0;
}
}
namespace {
int VerifyNativeAdaptivePbr(bool software,rhi::Api api){
    auto source=MakeGrid(false,false);
    source.jointIndices.clear();source.jointWeights.clear();
    source.jointIndices1.clear();source.jointWeights1.clear();
    for(auto& v:source.vertices)v.position[2]+=.35f*v.position[0]*v.position[0]+.25f*v.position[1]*v.position[1];
    auto material=std::make_shared<horizon::MaterialAssetV1>();
    material->baseColor={2,2,horizon::ColorEncodingV1::SRGB,{180,70,30,255,90,170,70,255,70,90,200,255,210,190,60,255}};
    material->metallicRoughness={1,1,horizon::ColorEncodingV1::Linear,{0,180,35,255}};
    material->normalMap={1,1,horizon::ColorEncodingV1::Linear,{210,128,220,255}};
    material->doubleSided=true;source.material=material;
    RecursiveSpatialLodOptions prep;
    prep.maximumLevels=2;prep.minimumTriangles=8;
    prep.mergedClustering.maxTrianglesPerCluster=16;
    prep.spatial.maximumTrianglesPerGroup=32;prep.spatial.targetTriangleRatio=.6;
    prep.spatial.parent.parentClustering.maxTrianglesPerCluster=16;
    prep.spatial.parent.geometricError.subdivisionDepth=2;
    RecursiveSpatialLodHierarchy recursive;
    std::vector<RecursiveSpatialLodGroupLink> links;
    GpuLodHierarchy atlas;BlackMeshPageLayout layout;
    BlackMeshPageLayoutOptions pages;pages.targetPageBytes=2048;
    if(!BuildRecursiveSpatialLodHierarchy(source,recursive,prep)||
       !BuildRecursiveSpatialLodGroupLinks(recursive,links)||
       !BuildGpuLodHierarchy(recursive,links,atlas)||
       !BuildBlackMeshPageLayout(atlas,layout,pages))return fail("adaptive root hierarchy");
    MeshData root;
    if(!MakeRootMesh(atlas,root)||root.indices.size()>=source.indices.size())return fail("adaptive root triangle reduction");
    root.material=material;
    constexpr double fov=.8,nearPlane=.1;
    const auto nearView=math::LookAtRH({0,0,2.4f},{0,0,0},{0,1,0});
    const auto farView=math::LookAtRH({0,0,6.f},{0,0,0},{0,1,0});
    const auto projection=math::PerspectiveFovRH(float(fov),1.f,float(nearPlane),100.f);
    auto maximumError=[&](double z){
        double maximum=0;
        for(auto id:atlas.rootNodes){
            const auto& node=atlas.nodes[id];const auto* c=node.bounds.sphereCenter;
            const auto distance=std::sqrt(double(c[0])*c[0]+double(c[1])*c[1]+(z-c[2])*(z-c[2]));
            const auto projected=EstimateProjectedErrorPixels({node.cumulativeGeometricError,distance,node.bounds.sphereRadius,fov,extent,nearPlane});
            if(!projected)return -1.;
            maximum=(std::max)(maximum,projected.pixelError);
        }
        return maximum;
    };
    const double closeError=maximumError(2.4),farError=maximumError(6.);
    if(!(closeError>farError&&farError>=0.0))return fail("adaptive root projected error separation");
    RendererOptionsV1 opts{RendererProfileV1::NativeHorizonV1,true,true};
    opts.nativeBlackMeshSourceTriangleBudget=1024;
    opts.nativeBlackMeshStreamedBaseRasterV1=true;
    opts.nativeBlackMeshAdaptiveRootRasterV1=true;
    opts.nativeBlackMeshAdaptiveRootCoarsenPixelsV1=(closeError+2.*farError)/3.;
    opts.nativeBlackMeshAdaptiveRootRefinePixelsV1=(2.*closeError+farError)/3.;
    double lo=2.4,hi=6.;const double target=(opts.nativeBlackMeshAdaptiveRootRefinePixelsV1+opts.nativeBlackMeshAdaptiveRootCoarsenPixelsV1)*.5;
    for(unsigned i=0;i<32;++i){const double z=(lo+hi)*.5;if(maximumError(z)>target)lo=z;else hi=z;}
    const float midZ=static_cast<float>((lo+hi)*.5);
    const auto midView=math::LookAtRH({0,0,midZ},{0,0,0},{0,1,0});
    if(!(maximumError(midZ)>opts.nativeBlackMeshAdaptiveRootCoarsenPixelsV1&&
         maximumError(midZ)<opts.nativeBlackMeshAdaptiveRootRefinePixelsV1))return fail("adaptive root hysteresis fixture");
    HiddenWindow window{CreateWindowW(L"STATIC",L"Black-Mesh native adaptive root PBR",
        WS_POPUP,0,0,extent,extent,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr)};
    if(!window.value)return fail("adaptive root hidden window");
    Renderer renderer;renderer.SetGpuHint(software?"warp":"nvidia");renderer.SetVsync(false);
    renderer.SetVerificationReadbackEnabled(true);
    if(!renderer.Initialize(window.value,extent,extent,api,opts))return fail("adaptive root renderer "+renderer.LastError());
    const auto identity=renderer.Diagnostics();const auto backend=api==rhi::Api::Vulkan?"Vulkan":"Direct3D 12";
    if(identity.backendName!=backend||renderer.IsVerifiedSoftwareAdapterV1()!=software||
       (!software&&identity.adapterName.find(L"NVIDIA")==std::wstring::npos))return fail("adaptive root adapter identity");
    renderer.SetProjection(projection);
    TempFile temp{std::filesystem::temp_directory_path()/("black-native-adaptive-pbr-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bsx")};
    std::string error;MappedBsxAsset mapped;BlackMeshRuntimeAsset loaded;
    if(!WriteBlackMeshAsset(temp.path.wstring(),source,atlas,error,&layout)||
       !mapped.Open(temp.path.wstring(),error)||!LoadBlackMeshRuntimeAsset(mapped,loaded,error)||
       !loaded.pageLayout)return fail("adaptive root BSX "+error);
    std::vector<BlackMeshPageFileRange> ranges;
    for(std::uint32_t id=0;id<loaded.pageLayout->pages.size();++id){
        BlackMeshPageFileRange range;
        if(!GetBlackMeshPagePayloadFileRange(mapped,*loaded.pageLayout,id,range,error))
            return fail("adaptive root BSX range "+error);
        ranges.push_back(range);
    }
    mapped.Close();
    const auto owner=std::make_shared<MeshData>(source);
    Scene scene,rootOracle;
    // Unshadowed local lighting isolates the color raster oracle. The source
    // shadow path was independently checked by the base-raster regression.
    auto configure=[&](Scene& target){
        auto lighting=target.LightingV1();lighting.sun.enabled=false;
        std::vector<horizon::LocalLightV1> lights(1);
        lights[0].position={0,0,2};lights[0].radius=8;lights[0].intensityCandela=15;
        return target.SetLightingV1(lighting)&&target.SetLocalLightsV1(lights);
    };
    if(!configure(scene)||!configure(rootOracle))return fail("adaptive root unshadowed local lighting");
    const auto actor=scene.Add({owner,math::Identity()});
    const auto coarse=rootOracle.Add({std::make_shared<MeshData>(root),math::Identity()});
    if(!actor||!coarse||!scene.SetBlackMeshLodEnabled(actor,true))return fail("adaptive root scenes");
    using Pixels=std::vector<std::uint8_t>;
    auto capture=[&](const Scene& input,Pixels& output){
        return renderer.Render(input)&&renderer.LastVerificationLinearHdrV1(output)&&output.size()==extent*extent*8u;
    };
    Pixels nearReference,farBase,farRoot,midBase,midRoot,actual;
    renderer.SetView(nearView);
    if(!capture(scene,nearReference)||!renderer.Diagnostics().blackHorizonLitDrawCalls)return fail("adaptive root near oracle "+renderer.LastError());
    renderer.SetView(farView);
    if(!capture(scene,farBase)||!capture(rootOracle,farRoot)||farBase==farRoot)
        return fail("adaptive root separate far source/coarse oracle "+renderer.LastError());
    renderer.SetView(midView);
    if(!capture(scene,midBase)||!capture(rootOracle,midRoot)||midBase==midRoot)
        return fail("adaptive root separate hysteresis oracles");
    renderer.SetView(farView);
    std::set<std::array<std::uint8_t,8>> colors;
    for(std::size_t i=0;i<farRoot.size();i+=8){
        std::array<std::uint8_t,8> pixel{};std::copy_n(farRoot.begin()+i,8,pixel.begin());colors.insert(pixel);
    }
    if(colors.size()<8)return fail("adaptive root material oracle empty");
    constexpr auto budget=2u*1024u*1024u;
    if(!renderer.SetBlackMeshPreprocessedHierarchy(owner,loaded.hierarchy)||
       !renderer.SetBlackMeshStreamingSource(owner,temp.path.wstring(),loaded.pageLayout,ranges,budget,budget))
        return fail("adaptive root source registration "+renderer.LastError());
    const auto expectedBase=source.indices.size()/3u,expectedRoot=root.indices.size()/3u;
    auto waitFor=[&](bool rootSelected,const Pixels& expected,const Pixels& fallback,unsigned entities=1u){
        for(unsigned tries=0;tries<160;++tries){
            if(!capture(scene,actual)){std::cerr<<renderer.LastError()<<'\n';return false;}
            const auto d=renderer.Diagnostics();
            if(d.blackMeshStreamingDrawEntities==0){
                if(actual!=fallback)return false; // complete ordinary source, never a partial frontier
            }else{
                if(d.blackMeshStreamingDrawEntities!=entities||d.nativeBlackMeshRootRasterEntitiesV1!=(rootSelected?entities:0u)||
                   d.nativeBlackMeshResidentTrianglesV1!=entities*(rootSelected?expectedRoot:expectedBase)||
                   !d.gpuIndirectDrawCalls||!d.blackHorizonLitDrawCalls||actual!=expected)return false;
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        return false;
    };
    if(!waitFor(true,farRoot,farBase))return fail("adaptive root far coarse framebuffer");
    renderer.SetView(midView);
    if(!waitFor(true,midRoot,midBase))return fail("adaptive root coarse hysteresis hold");
    renderer.SetView(nearView);
    if(!waitFor(false,nearReference,nearReference))return fail("adaptive root refine across threshold");
    renderer.SetView(midView);
    if(!waitFor(false,midBase,midBase))return fail("adaptive root fine hysteresis hold");
    renderer.SetView(farView);
    if(!waitFor(true,farRoot,farBase))return fail("adaptive root coarsen across threshold");
    RendererLodView aux{nearView,projection,extent};
    if(!renderer.SetAdditionalLodViews(&aux,1)||!waitFor(false,farBase,farBase))
        return fail("adaptive root additional closer view must refine owner");
    renderer.ClearAdditionalLodViews();
    if(!waitFor(true,farRoot,farBase))return fail("adaptive root clear auxiliary coarsens");
    renderer.SetView(nearView);
    if(!waitFor(false,nearReference,nearReference))return fail("adaptive root near base framebuffer");
    renderer.SetView(farView);
    if(!waitFor(true,farRoot,farBase))return fail("adaptive root move far coarsens");
    // A genuinely closer instance sharing the owner must promote both to
    // lossless without permitting the farther instance to use stale args.
    auto closeWorld=math::Identity();closeWorld.at(3,0)=.35f;closeWorld.at(3,2)=3.9f;
    Scene pairOracle;
    if(!configure(pairOracle)||!pairOracle.Add({owner,math::Identity()})||!pairOracle.Add({owner,closeWorld}))
        return fail("adaptive root shared-owner oracle");
    Pixels pairReference;
    if(!capture(pairOracle,pairReference)||pairReference==farBase)return fail("adaptive root shared-owner image");
    const auto neighbor=scene.Add({owner,closeWorld});
    if(!neighbor||!scene.SetBlackMeshLodEnabled(neighbor,true)||!waitFor(false,pairReference,pairReference,2))
        return fail("adaptive root closer shared owner must refine both");
    if(!scene.Remove(neighbor)||!waitFor(true,farRoot,farBase))
        return fail("adaptive root removed shared owner must restore coarse");
    renderer.ClearBlackMeshStreamingSource(owner);
    if(!capture(scene,actual)||actual!=farBase||renderer.Diagnostics().blackMeshStreamingDrawEntities)
        return fail("adaptive root clear full-source fallback");
    std::cout<<"PASS native adaptive two-frontier PBR "<<(software?"verified WARP":"verified NVIDIA")
             <<" backend="<<backend<<" base="<<expectedBase<<" root="<<expectedRoot
             <<" triangles, near/far/auxiliary/hysteresis/shared-owner/root clear "<<extent*extent
             <<" HDR pixels exact per oracle; projected near="<<closeError<<" far="<<farError<<"\n";
    return 0;
}
}
namespace {
bool MakeCertifiedMixedOracle(const MeshData& source,const GpuLodHierarchy& atlas,
    const CertifiedPbrFrontierV1& selection,MeshData& result){
    const auto& g=atlas.geometry;
    result.vertices=g.vertices;result.normals=g.normals;result.tangents=g.tangents;
    result.texcoords0=g.texcoords0;result.material=source.material;
    for(const auto cid:selection.clusters){
        if(cid>=g.clusters.size())return false;
        const auto& c=g.clusters[cid];
        for(std::uint32_t j=0;j<c.indexCount;++j)
            result.indices.push_back(c.vertexOffset+g.indices[c.indexOffset+j]);
    }
    return result.indices.size()/3u==selection.selectedTriangles&&Scene::ValidateMeshData(result);
}

// Direct GPU compute proof on the real certified atlas. This prototype
// deliberately does not yet publish results to Renderer or change its CPU
// fallback. Both native backends now use source-matched offline shaders.
int VerifyCertifiedGpuKeyPlan(bool software,rhi::Api api,const GpuLodHierarchy& atlas,
    const std::vector<NativePbrNodeBoundaryProofV1>& certs,
    const std::vector<double>& baseErrors,const std::vector<double>& middleErrors,
    const std::vector<double>& highErrors,double refine,double coarsen){
    using namespace rhi;
    std::cout<<"CTEST_FULL_OUTPUT\n";
    DeviceDesc desc{};desc.gpuHint=software?"warp":"nvidia";
    std::string err;auto dev=CreateDevice(api,desc,err);
    if(!dev||dev->IsVerifiedSoftwareAdapterV1()!=software||
       (!software&&dev->AdapterName().find("NVIDIA")==std::string::npos))
        return fail("GPU key plan adapter identity: "+err);
    const char* backend=api==Api::Vulkan?"Vulkan":"Direct3D 12";

    const auto* code=api==Api::Vulkan?shaders::kCertifiedFrontierGlsl:shaders::kCertifiedFrontierHlsl;
    const auto shader=dev->CreateShader(ShaderStage::Compute,code,std::strlen(code),"main",api==Api::Vulkan?"comp":"cs_5_0");
    const ComputeStorageBindingDesc bindings[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},
        {2,StorageBufferAccess::ReadOnly},{3,StorageBufferAccess::ReadWrite}};
    const auto pipeline=shader?dev->CreateComputePipeline({shader,bindings,4}):ComputePipelineHandle{};
    if(!pipeline)return fail("GPU key plan compute creation: "+dev->LastError());
    const auto ro=std::uint16_t(BufferUsage::StorageReadOnly)|std::uint16_t(BufferUsage::CopyDestination);
    const auto rw=std::uint16_t(BufferUsage::Storage)|std::uint16_t(BufferUsage::CopySource)|std::uint16_t(BufferUsage::CopyDestination);
    auto make=[&](std::size_t bytes,std::uint16_t usage,const void* data,MemoryResidency residency=MemoryResidency::DeviceLocal){
        BufferDesc d{};d.sizeBytes=bytes;d.usage=usage;d.initialData=data;d.residency=residency;return dev->CreateBuffer(d);
    };
    constexpr std::uint32_t guard=0x1234abcdu;
    std::size_t cases=0,flags=0;
    auto run=[&](const std::vector<double>& errors,const std::vector<std::uint8_t>& prior,
        const std::vector<NativePbrNodeBoundaryProofV1>& proofs,CertifiedPbrFrontierV1& admitted){
        CertifiedPbrGpuSelectionInputV1 input;CertifiedPbrFrontierV1 expected;
        if(!BuildCertifiedPbrGpuSelectionInputV1(atlas,proofs,errors,prior,refine,coarsen,input)||
           !SelectCertifiedPbrFrontierV1(atlas,proofs,errors,prior,refine,coarsen,expected))return false;
        const std::uint32_t params[]={static_cast<std::uint32_t>(input.nodes.size()),
            static_cast<std::uint32_t>(input.clusters.size()),input.refineLow,input.refineHigh,input.coarsenLow,input.coarsenHigh};
        std::vector<std::uint32_t> actual(input.clusters.size()+1,guard);
        const std::array<std::size_t,4> sizes{input.nodes.size()*sizeof(CertifiedPbrGpuNodeV1),
            input.clusters.size()*sizeof(CertifiedPbrGpuClusterV1),sizeof(params),actual.size()*sizeof(std::uint32_t)};
        const std::array<const void*,4> data{input.nodes.data(),input.clusters.data(),params,actual.data()};
        std::array<BufferHandle,4> buffers{};
        for(unsigned j=0;j<4;++j)buffers[j]=make(sizes[j],j==3?rw:ro,data[j]);
        const auto read=make(sizes[3],std::uint16_t(BufferUsage::CopyDestination),nullptr,MemoryResidency::Readback);
        if(!read||std::any_of(buffers.begin(),buffers.end(),[](auto b){return !b;}))return false;
        const auto cmd=dev->BeginCommandList();
        if(!cmd)return false;
        bool ok=dev->BindComputePipeline(cmd,pipeline);
        for(unsigned j=0;ok&&j<4;++j)ok=dev->TransitionBuffer(cmd,buffers[j],j==3?BufferState::StorageReadWrite:BufferState::StorageRead)&&
            dev->BindStorageBuffer(cmd,j,buffers[j],0,sizes[j]);
        ok=ok&&dev->Dispatch(cmd,(params[1]+63u)/64u,1,1)&&
            dev->TransitionBuffer(cmd,buffers[3],BufferState::CopySource)&&dev->TransitionBuffer(cmd,read,BufferState::CopyDestination)&&
            dev->CopyBuffer(cmd,buffers[3],0,read,0,sizes[3])&&dev->TransitionBuffer(cmd,read,BufferState::HostRead);
        if(!ok){dev->AbortCommandList(cmd);return false;}
        dev->EndCommandList(cmd);const auto fence=dev->Submit(cmd);
        if(!fence||!dev->WaitForValue(fence)||!dev->ReadBuffer(read,0,actual.data(),sizes[3]))return false;
        for(auto b:buffers)dev->Destroy(b);dev->Destroy(read);
        if(actual.back()!=guard)return false;
        std::vector<std::uint32_t> selected;
        for(std::size_t c=0;c<input.clusters.size();++c){
            if(actual[c]>1u)return false;
            if(actual[c])selected.push_back(static_cast<std::uint32_t>(c));
        }
        if(!ValidateCertifiedPbrFrontierClustersV1(atlas,proofs,selected,prior,admitted)||
            admitted.clusters!=expected.clusters||admitted.coarseStates!=expected.coarseStates||
            admitted.selectedTriangles!=expected.selectedTriangles)return false;
        ++cases;flags+=input.clusters.size();return true;
    };
    std::vector<std::uint8_t> states(atlas.nodes.size(),0);
    CertifiedPbrFrontierV1 first,middle,high,restore;
    if(!run(baseErrors,states,certs,first)||!run(middleErrors,first.coarseStates,certs,middle)||
       !run(highErrors,middle.coarseStates,certs,high)||!run(baseErrors,high.coarseStates,certs,restore)||
       first.clusters!=restore.clusters||first.selectedTriangles>=middle.selectedTriangles||
       middle.selectedTriangles>=high.selectedTriangles)return fail("GPU key plan actual mixed/intermediate/base/restore: "+dev->LastError());
    for(const double value:{0.0,std::nextafter(coarsen,0.0),coarsen,std::nextafter(coarsen,refine),
        std::nextafter(refine,coarsen),refine,std::nextafter(refine,std::numeric_limits<double>::infinity()),
        std::numeric_limits<double>::max()}){
        const std::vector<double> errors(atlas.nodes.size(),value);
        CertifiedPbrFrontierV1 boundary;
        if(!run(errors,states,certs,boundary)||!run(errors,first.coarseStates,certs,boundary))
            return fail("GPU key plan exact double boundary: "+dev->LastError());
    }
    auto uncertified=certs;
    for(auto& c:uncertified)c.status=NativePbrNodeBoundaryStatusV1::boundaryMismatch;
    CertifiedPbrFrontierV1 lossless;
    if(!run(baseErrors,first.coarseStates,uncertified,lossless)||lossless.coarseNodes||
       lossless.baseClusters!=atlas.baseClusterCount)return fail("GPU key plan uncertified fallback");
    dev->Destroy(pipeline);dev->Destroy(shader);
    std::cout<<"PASS certified GPU key prototype "<<(software?"verified WARP":"verified NVIDIA")<<" backend="<<backend
       <<" cases="<<cases<<" flags="<<flags<<" untouched guards, exact CPU oracle; mixed="<<first.selectedTriangles
       <<" intermediate="<<middle.selectedTriangles<<" refined="<<high.selectedTriangles<<" CPU-projected errors\n";
    return 0;
}

// Same-command-list GPU membership -> page-local indirect argument proof.
// Readback happens only after both dispatches; the page-local offsets come
// from the actual decoded BSX payload, not the global atlas offsets.
int VerifyCertifiedResidentArgsPlan(bool software,rhi::Api api,const GpuLodHierarchy& atlas,
    const std::vector<CertifiedResidentGpuSlotV1>& slots,const std::vector<NativePbrNodeBoundaryProofV1>& certs,
    const std::vector<double>& baseErrors,const std::vector<double>& middleErrors,
    const std::vector<double>& highErrors,double refine,double coarsen){
    using namespace rhi;
    std::cout<<"CTEST_FULL_OUTPUT\n";
    const auto clusterCount=static_cast<std::uint32_t>(atlas.geometry.clusters.size()),baseCount=atlas.baseClusterCount;
    if(!ValidateCertifiedResidentGpuSlotsV1(slots,clusterCount,baseCount))return fail("resident mask immutable slot map");
    DeviceDesc desc{};desc.gpuHint=software?"warp":"nvidia";
    std::string err;auto dev=CreateDevice(api,desc,err);
    if(!dev||dev->IsVerifiedSoftwareAdapterV1()!=software||
       (!software&&dev->AdapterName().find("NVIDIA")==std::string::npos))
        return fail("resident mask adapter identity: "+err);
    const char* backend=api==Api::Vulkan?"Vulkan":"Direct3D 12";
    const auto target=api==Api::Vulkan?"comp":"cs_5_0";
    const auto* keyCode=api==Api::Vulkan?shaders::kCertifiedFrontierGlsl:shaders::kCertifiedFrontierHlsl;
    const auto* maskCode=api==Api::Vulkan?shaders::kCertifiedResidentArgsGlsl:shaders::kCertifiedResidentArgsHlsl;
    const auto keyShader=dev->CreateShader(ShaderStage::Compute,keyCode,std::strlen(keyCode),"main",target);
    const auto maskShader=dev->CreateShader(ShaderStage::Compute,maskCode,std::strlen(maskCode),"main",target);
    const ComputeStorageBindingDesc keyBindings[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},
        {2,StorageBufferAccess::ReadOnly},{3,StorageBufferAccess::ReadWrite}};
    const ComputeStorageBindingDesc maskBindings[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},
        {2,StorageBufferAccess::ReadOnly},{3,StorageBufferAccess::WriteOnly},{4,StorageBufferAccess::WriteOnly}};
    const auto keyPipe=keyShader?dev->CreateComputePipeline({keyShader,keyBindings,4}):ComputePipelineHandle{};
    const auto maskPipe=maskShader?dev->CreateComputePipeline({maskShader,maskBindings,5}):ComputePipelineHandle{};
    if(!keyPipe||!maskPipe)return fail("resident mask compute creation: "+dev->LastError());
    const auto ro=std::uint16_t(BufferUsage::StorageReadOnly)|std::uint16_t(BufferUsage::CopyDestination);
    const auto rw=std::uint16_t(BufferUsage::Storage)|std::uint16_t(BufferUsage::CopySource)|std::uint16_t(BufferUsage::CopyDestination);
    auto make=[&](std::size_t bytes,std::uint16_t usage,const void* data,MemoryResidency residency=MemoryResidency::DeviceLocal){
        BufferDesc d{};d.sizeBytes=bytes;d.usage=usage;d.initialData=data;d.residency=residency;return dev->CreateBuffer(d);
    };
    constexpr std::uint32_t guard=0x1234abcdu;
    std::size_t cases=0,words=0;
    auto run=[&](const std::vector<double>& errors,const std::vector<std::uint8_t>& prior,
        unsigned invalidMode,CertifiedPbrFrontierV1& expected){
        CertifiedPbrGpuSelectionInputV1 input;
        if(!BuildCertifiedPbrGpuSelectionInputV1(atlas,certs,errors,prior,refine,coarsen,input)||
           !SelectCertifiedPbrFrontierV1(atlas,certs,errors,prior,refine,coarsen,expected))return false;
        const std::uint32_t keyParams[]={static_cast<std::uint32_t>(input.nodes.size()),clusterCount,
            input.refineLow,input.refineHigh,input.coarsenLow,input.coarsenHigh};
        const std::uint32_t maskParams[]={clusterCount,baseCount,static_cast<std::uint32_t>(slots.size()),guard};
        std::vector<std::uint32_t> membership(clusterCount+1u,0);
        membership.back()=guard;
        for(auto id:expected.clusters)membership[id]=1;
        if(invalidMode==1)membership[0]=2;
        if(invalidMode==2)membership.back()=0;
        std::vector<std::uint32_t> reference;std::uint32_t status=0;
        if(!BuildCertifiedResidentIndirectReferenceV1(slots,clusterCount,baseCount,membership,guard,reference,status)||
           status!=(invalidMode?1u:0u))return false;
        std::vector<std::uint32_t> flagInitial(clusterCount+1u,guard);
        if(invalidMode)flagInitial=membership;
        std::vector<std::uint32_t> args(reference.size()+1u,guard);
        std::array<std::uint32_t,2> actualStatus{guard,guard};
        const std::array<std::uint64_t,8> sizes{
            input.nodes.size()*sizeof(CertifiedPbrGpuNodeV1),input.clusters.size()*sizeof(CertifiedPbrGpuClusterV1),
            sizeof(keyParams),flagInitial.size()*sizeof(std::uint32_t),slots.size()*sizeof(CertifiedResidentGpuSlotV1),
            sizeof(maskParams),args.size()*sizeof(std::uint32_t),sizeof(actualStatus)};
        const std::array<const void*,8> data{input.nodes.data(),input.clusters.data(),keyParams,flagInitial.data(),
            slots.data(),maskParams,args.data(),actualStatus.data()};
        std::array<BufferHandle,8> buffers{};
        for(unsigned i=0;i<buffers.size();++i)buffers[i]=make(sizes[i],
            i==6?static_cast<std::uint16_t>(rw|std::uint16_t(BufferUsage::IndirectArgs)):(i==3||i==7?rw:ro),data[i]);
        const auto read=make(sizes[3]+sizes[6]+sizes[7],std::uint16_t(BufferUsage::CopyDestination),nullptr,MemoryResidency::Readback);
        if(!read||std::any_of(buffers.begin(),buffers.end(),[](auto b){return !b;}))return false;
        const auto cmd=dev->BeginCommandList();
        if(!cmd)return false;
        bool ok=true;
        if(!invalidMode){
            ok=dev->BindComputePipeline(cmd,keyPipe);
            for(unsigned i=0;ok&&i<4;++i)ok=dev->TransitionBuffer(cmd,buffers[i],i==3?BufferState::StorageReadWrite:BufferState::StorageRead)&&
                dev->BindStorageBuffer(cmd,i,buffers[i],0,sizes[i]);
            ok=ok&&dev->Dispatch(cmd,(clusterCount+63u)/64u,1,1);
        }
        // No intervening submit or host readback between GPU membership
        // and the page-local indexed-indirect argument mask.
        ok=ok&&dev->BindComputePipeline(cmd,maskPipe);
        const std::array<unsigned,5> order{3,4,5,6,7};
        for(unsigned i=0;ok&&i<order.size();++i){
            const auto j=order[i];
            ok=dev->TransitionBuffer(cmd,buffers[j],i<3?BufferState::StorageRead:BufferState::StorageWrite)&&
                dev->BindStorageBuffer(cmd,i,buffers[j],0,sizes[j]);
        }
        ok=ok&&dev->Dispatch(cmd,1,1,1)&&dev->TransitionBuffer(cmd,buffers[6],BufferState::IndirectArgument)&&
            dev->TransitionBuffer(cmd,read,BufferState::CopyDestination);
        std::uint64_t offset=0;
        for(unsigned j:{3u,6u,7u}){
            ok=ok&&dev->TransitionBuffer(cmd,buffers[j],BufferState::CopySource)&&
                dev->CopyBuffer(cmd,buffers[j],0,read,offset,sizes[j]);offset+=sizes[j];
        }
        ok=ok&&dev->TransitionBuffer(cmd,read,BufferState::HostRead);
        if(!ok){dev->AbortCommandList(cmd);return false;}
        dev->EndCommandList(cmd);const auto fence=dev->Submit(cmd);
        if(!fence||!dev->WaitForValue(fence)||!dev->ReadBuffer(read,0,flagInitial.data(),sizes[3])||
           !dev->ReadBuffer(read,sizes[3],args.data(),sizes[6])||!dev->ReadBuffer(read,sizes[3]+sizes[6],actualStatus.data(),sizes[7]))return false;
        for(auto b:buffers)dev->Destroy(b);dev->Destroy(read);
        if(flagInitial!=membership||args.back()!=guard||actualStatus[0]!=status||actualStatus[1]!=guard||
           !std::equal(reference.begin(),reference.end(),args.begin()))return false;
        ++cases;words+=reference.size();
        return true;
    };
    std::vector<std::uint8_t> states(atlas.nodes.size(),0);
    CertifiedPbrFrontierV1 first,middle,high,restore,badFlag,badGuard;
    if(!run(baseErrors,states,0,first)||!run(middleErrors,first.coarseStates,0,middle)||
       !run(highErrors,middle.coarseStates,0,high)||!run(baseErrors,high.coarseStates,0,restore)||
       first.clusters!=restore.clusters||first.selectedTriangles>=middle.selectedTriangles||middle.selectedTriangles>=high.selectedTriangles||
       !run(baseErrors,states,1,badFlag)||!run(baseErrors,states,2,badGuard))
        return fail("GPU page-local indirect mask oracle: "+dev->LastError());
    dev->Destroy(maskPipe);dev->Destroy(keyPipe);dev->Destroy(maskShader);dev->Destroy(keyShader);
    std::cout<<"PASS certified resident indirect mask "<<(software?"verified WARP":"verified NVIDIA")<<" backend="<<backend
       <<" cases="<<cases<<" words="<<words<<" slots="<<slots.size()<<" exact CPU oracle; mixed="
       <<first.selectedTriangles<<" intermediate="<<middle.selectedTriangles<<" refined="<<high.selectedTriangles
       <<"; invalid flag and guard select complete base; untouched guards, same submission\n";
    return 0;
}

int VerifyNativeCertifiedMixedPbr(bool software,rhi::Api api,bool computeOnly=false,bool gpuMixed=false,bool maskProof=false,bool gpuRasterMask=false){
    // One connected static surface with varying camera distance and
    // continuous authored position/color/normal/tangent/UV boundaries.
    MeshData source;
    constexpr unsigned cols=16,rows=8;
    for(unsigned y=0;y<=rows;++y)for(unsigned x=0;x<=cols;++x){
        const float u=float(x)/cols,v=float(y)/rows,px=(u-.5f)*1.2f,py=(v-.5f)*.8f;
        source.vertices.push_back({{px,py,-1.7f*px+.08f*py*py},{.3f+.6f*u,.25f+.5f*v,.4f}});
        source.normals.push_back({.8619f,0.f,.5070f});
        source.tangents.push_back({.5070f,0.f,-.8619f,1.f});
        source.texcoords0.push_back({u,v});
    }
    for(unsigned y=0;y<rows;++y)for(unsigned x=0;x<cols;++x){
        const auto a=y*(cols+1)+x,b=a+1,c=a+cols+1,d=c+1;
        source.indices.insert(source.indices.end(),{a,b,d,a,d,c});
    }
    auto material=std::make_shared<horizon::MaterialAssetV1>();
    material->baseColor={2,2,horizon::ColorEncodingV1::SRGB,{180,70,30,255,90,170,70,255,70,90,200,255,210,190,60,255}};
    material->metallicRoughness={1,1,horizon::ColorEncodingV1::Linear,{0,180,35,255}};
    material->normalMap={1,1,horizon::ColorEncodingV1::Linear,{210,128,220,255}};
    material->doubleSided=true;source.material=material;
    RecursiveSpatialLodOptions prep;
    prep.maximumLevels=2;prep.minimumTriangles=8;
    prep.mergedClustering.maxTrianglesPerCluster=16;
    prep.spatial.maximumTrianglesPerGroup=32;prep.spatial.targetTriangleRatio=.6;
    prep.spatial.parent.parentClustering.maxTrianglesPerCluster=16;
    prep.spatial.parent.geometricError.subdivisionDepth=2;
    RecursiveSpatialLodHierarchy recursive;
    std::vector<RecursiveSpatialLodGroupLink> links;
    GpuLodHierarchy atlas;BlackMeshPageLayout layout;
    BlackMeshPageLayoutOptions pages;pages.targetPageBytes=2048;
    if(!BuildRecursiveSpatialLodHierarchy(source,recursive,prep)||
       !BuildRecursiveSpatialLodGroupLinks(recursive,links)||
       !BuildGpuLodHierarchy(recursive,links,atlas)||
       !BuildBlackMeshPageLayout(atlas,layout,pages))return fail("certified mixed hierarchy");
    std::vector<NativePbrNodeBoundaryProofV1> certificates;
    if(!CertifyGpuLodStaticPbrNodeBoundariesV1(source,atlas,certificates))return fail("certified mixed authored boundaries");
    constexpr double fov=.85,nearPlane=.1;
    const auto projection=math::PerspectiveFovRH(float(fov),1.f,float(nearPlane),100.f);
    auto errorsFor=[&](black::math::Vec3 camera,std::uint32_t viewport){
        std::vector<double> errors;
        for(const auto& node:atlas.nodes){
            const auto* c=node.bounds.sphereCenter;
            const auto dx=double(c[0])-camera.x,dy=double(c[1])-camera.y,dz=double(c[2])-camera.z;
            const auto projected=EstimateProjectedErrorPixels({node.cumulativeGeometricError,
                std::sqrt(dx*dx+dy*dy+dz*dz),node.bounds.sphereRadius,fov,viewport,nearPlane});
            if(!projected)return std::vector<double>{};
            errors.push_back(projected.pixelError);
        }
        return errors;
    };
    const black::math::Vec3 camera{0,0,3};
    auto errors=errorsFor(camera,extent);
    if(errors.size()!=atlas.nodes.size())return fail("certified mixed projected error oracle");
    auto sorted=errors;std::sort(sorted.begin(),sorted.end());
    sorted.erase(std::unique(sorted.begin(),sorted.end()),sorted.end());
    CertifiedPbrFrontierV1 expected,middleExpected,auxExpected;
    std::vector<std::uint8_t> states(atlas.nodes.size(),0);
    double coarsen=0,refine=0;std::uint32_t middleViewport=0;
    auto auxErrors=errorsFor(camera,8192);
    if(auxErrors.size()!=errors.size())return fail("mixed auxiliary projected view");
    for(std::size_t i=0;i<errors.size();++i)auxErrors[i]=(std::max)(auxErrors[i],errors[i]);
    for(std::size_t n=1;n<sorted.size();++n){
        const double cut=(sorted[n-1]+sorted[n])*.5;
        CertifiedPbrFrontierV1 candidate,high,restored;
        if(!(cut>0&&SelectCertifiedPbrFrontierV1(atlas,certificates,errors,states,cut*1.25,cut,candidate)&&
             candidate.coarseNodes>0&&candidate.baseClusters>0&&candidate.selectedTriangles<source.indices.size()/3u))continue;
        if(!SelectCertifiedPbrFrontierV1(atlas,certificates,auxErrors,candidate.coarseStates,cut*1.25,cut,high)||
           high.selectedTriangles<=candidate.selectedTriangles||
           !SelectCertifiedPbrFrontierV1(atlas,certificates,errors,high.coarseStates,cut*1.25,cut,restored)||
           restored.clusters!=candidate.clusters)continue;
        for(std::uint32_t v=extent+8;v<=1024;v+=8){
            auto e=errorsFor(camera,v);
            if(e.size()!=errors.size())return fail("mixed intermediate view error");
            for(std::size_t i=0;i<errors.size();++i)e[i]=(std::max)(e[i],errors[i]);
            CertifiedPbrFrontierV1 middle,back;
            if(SelectCertifiedPbrFrontierV1(atlas,certificates,e,candidate.coarseStates,cut*1.25,cut,middle)&&
               middle.coarseNodes>0&&middle.baseClusters>0&&middle.selectedTriangles>candidate.selectedTriangles&&
               SelectCertifiedPbrFrontierV1(atlas,certificates,errors,middle.coarseStates,cut*1.25,cut,back)&&
               back.clusters==candidate.clusters){
                if(!coarsen||candidate.selectedTriangles<expected.selectedTriangles){
                    coarsen=cut;refine=cut*1.25;middleViewport=v;
                    expected=candidate;middleExpected=middle;auxExpected=high;
                }
                break;
            }
        }
    }
    if(!coarsen||!middleViewport)return fail("no distinct certified mixed transition in test fixture");
    if(computeOnly){
        auto mid=errorsFor(camera,middleViewport);
        if(mid.size()!=errors.size())return fail("GPU key prototype intermediate errors");
        for(std::size_t i=0;i<mid.size();++i)mid[i]=(std::max)(mid[i],errors[i]);
        if(maskProof){
            TempFile temp{std::filesystem::temp_directory_path()/("black-certified-mask-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bsx")};
            std::string error;MappedBsxAsset mapped;
            if(!WriteBlackMeshAsset(temp.path.wstring(),source,atlas,error,&layout)||!mapped.Open(temp.path.wstring(),error))
                return fail("resident mask BSX "+error);
            std::vector<CertifiedResidentGpuSlotV1> slots;
            for(std::uint32_t page=0;page<layout.pages.size();++page){
                BlackMeshPagePayload payload;
                if(!LoadBlackMeshPagePayload(mapped,layout,page,payload,error)||!ValidateBlackMeshPageAgainstHierarchy(payload,layout,atlas)||
                   payload.clusterIds.size()!=payload.geometry.clusters.size())return fail("resident mask page "+error);
                const auto begin=slots.size();
                for(std::size_t c=0;c<payload.clusterIds.size();++c){
                    const auto& cl=payload.geometry.clusters[c];
                    slots.push_back({payload.clusterIds[c],cl.indexCount,cl.indexOffset,static_cast<std::int32_t>(cl.vertexOffset)});
                }
                std::sort(slots.begin()+begin,slots.end(),[](const auto& a,const auto& b){return a.clusterId<b.clusterId;});
            }
            mapped.Close();
            return VerifyCertifiedResidentArgsPlan(software,api,atlas,slots,certificates,errors,mid,auxErrors,refine,coarsen);
        }
        return VerifyCertifiedGpuKeyPlan(software,api,atlas,certificates,errors,mid,auxErrors,refine,coarsen);
    }
    MeshData mixedMesh,middleMesh,auxMesh;
    if(!MakeCertifiedMixedOracle(source,atlas,expected,mixedMesh)||
       !MakeCertifiedMixedOracle(source,atlas,middleExpected,middleMesh)||
       !MakeCertifiedMixedOracle(source,atlas,auxExpected,auxMesh))return fail("mixed standalone material geometry");
    RendererOptionsV1 opts{RendererProfileV1::NativeHorizonV1,true,true};
    opts.nativeBlackMeshSourceTriangleBudget=1024;
    opts.nativeBlackMeshStreamedBaseRasterV1=true;
    opts.nativeBlackMeshAdaptiveRootRasterV1=true;
    opts.nativeBlackMeshCertifiedMixedRasterV1=true;
    opts.nativeBlackMeshGpuCertifiedMixedRasterV1=gpuMixed||gpuRasterMask;
    opts.nativeBlackMeshGpuResidentMaskRasterV1=gpuRasterMask;
    opts.nativeBlackMeshAdaptiveRootCoarsenPixelsV1=coarsen;
    opts.nativeBlackMeshAdaptiveRootRefinePixelsV1=refine;
    HiddenWindow window{CreateWindowW(L"STATIC",L"Black-Mesh native certified mixed PBR",
        WS_POPUP,0,0,extent,extent,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr)};
    if(!window.value)return fail("mixed hidden window");
    Renderer renderer;renderer.SetGpuHint(software?"warp":"nvidia");renderer.SetVsync(false);
    renderer.SetVerificationReadbackEnabled(true);
    if(!renderer.Initialize(window.value,extent,extent,api,opts))return fail("certified mixed renderer "+renderer.LastError());
    const auto identity=renderer.Diagnostics();const auto backend=api==rhi::Api::Vulkan?"Vulkan":"Direct3D 12";
    if(identity.backendName!=backend||renderer.IsVerifiedSoftwareAdapterV1()!=software||
       (!software&&identity.adapterName.find(L"NVIDIA")==std::wstring::npos))return fail("mixed adapter identity");
    const auto view=math::LookAtRH(camera,{0,0,0},{0,1,0});
    renderer.SetView(view);renderer.SetProjection(projection);
    TempFile temp{std::filesystem::temp_directory_path()/("black-native-certified-mixed-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bsx")};
    std::string error;MappedBsxAsset mapped;BlackMeshRuntimeAsset loaded;
    if(!WriteBlackMeshAsset(temp.path.wstring(),source,atlas,error,&layout)||
       !mapped.Open(temp.path.wstring(),error)||!LoadBlackMeshRuntimeAsset(mapped,loaded,error)||
       !loaded.pageLayout)return fail("mixed BSX "+error);
    std::vector<BlackMeshPageFileRange> ranges;
    for(std::uint32_t id=0;id<loaded.pageLayout->pages.size();++id){
        BlackMeshPageFileRange range;
        if(!GetBlackMeshPagePayloadFileRange(mapped,*loaded.pageLayout,id,range,error))
            return fail("mixed BSX range "+error);
        ranges.push_back(range);
    }
    mapped.Close();
    const auto owner=std::make_shared<MeshData>(source);
    Scene scene,mixedOracle,middleOracle,auxOracle;
    auto configure=[&](Scene& target){
        auto lighting=target.LightingV1();lighting.sun.enabled=false;
        std::vector<horizon::LocalLightV1> lights(1);
        lights[0].position={0,0,2};lights[0].radius=8;lights[0].intensityCandela=15;
        return target.SetLightingV1(lighting)&&target.SetLocalLightsV1(lights);
    };
    if(!configure(scene)||!configure(mixedOracle)||!configure(middleOracle)||!configure(auxOracle))return fail("mixed unshadowed local lighting");
    const auto actor=scene.Add({owner,math::Identity()});
    if(!actor||!mixedOracle.Add({std::make_shared<MeshData>(mixedMesh),math::Identity()})||
       !middleOracle.Add({std::make_shared<MeshData>(middleMesh),math::Identity()})||
       !auxOracle.Add({std::make_shared<MeshData>(auxMesh),math::Identity()})||
       !scene.SetBlackMeshLodEnabled(actor,true))return fail("mixed oracle scenes");
    using Pixels=std::vector<std::uint8_t>;
    auto capture=[&](const Scene& input,Pixels& output){
        return renderer.Render(input)&&renderer.LastVerificationLinearHdrV1(output)&&output.size()==extent*extent*8u;
    };
    Pixels baseReference,mixedReference,middleReference,auxReference,actual;
    if(!capture(scene,baseReference)||!capture(mixedOracle,mixedReference)||!capture(middleOracle,middleReference)||
       !capture(auxOracle,auxReference)||baseReference==mixedReference)return fail("mixed independent HDR oracles "+renderer.LastError());
    constexpr auto budget=4u*1024u*1024u;
    if(!renderer.SetBlackMeshPreprocessedHierarchy(owner,loaded.hierarchy)||
       !renderer.SetBlackMeshStreamingSource(owner,temp.path.wstring(),loaded.pageLayout,ranges,budget,budget))
        return fail("mixed source registration "+renderer.LastError());
    auto waitFor=[&](const CertifiedPbrFrontierV1& front,const Pixels& expectedPixels){
        for(unsigned tries=0;tries<120;++tries){
            if(!capture(scene,actual)){std::cerr<<renderer.LastError()<<'\n';return false;}
            const auto d=renderer.Diagnostics();
            if(d.blackMeshStreamingDrawEntities==0){
                if(actual!=baseReference)return false;
            }else{
                if(gpuRasterMask&&d.nativeBlackMeshGpuResidentMaskEntitiesV1){
                    if(d.blackMeshStreamingDrawEntities!=1||d.nativeBlackMeshGpuResidentMaskEntitiesV1!=1||
                       d.nativeBlackMeshGpuResidentMaskSlotsV1!=atlas.geometry.clusters.size()||
                       d.nativeBlackMeshResidentTrianglesV1||d.nativeBlackMeshGpuCertifiedMixedEntitiesV1||
                       !d.gpuIndirectDrawCalls||!d.blackHorizonLitDrawCalls||actual!=expectedPixels||
                       d.nativeBlackMeshGpuFrontierQueriesV1>8||d.nativeBlackMeshGpuFrontierReservedBytesV1>8u*1024u*1024u)return false;
                    return true;
                }
                if(d.blackMeshStreamingDrawEntities!=1||d.nativeBlackMeshResidentTrianglesV1!=front.selectedTriangles||
                   !d.gpuIndirectDrawCalls||!d.blackHorizonLitDrawCalls||actual!=expectedPixels)return false;
                if(front.coarseNodes&&front.baseClusters&&
                   (d.nativeBlackMeshCertifiedMixedEntitiesV1!=1||d.nativeBlackMeshCertifiedMixedCoarseNodesV1!=front.coarseNodes||
                    d.nativeBlackMeshCertifiedMixedBaseClustersV1!=front.baseClusters))return false;
                if(gpuMixed&&(d.nativeBlackMeshGpuFrontierQueriesV1>8||
                    d.nativeBlackMeshGpuFrontierReservedBytesV1>8u*1024u*1024u))return false;
                if(!gpuRasterMask&&(!gpuMixed||d.nativeBlackMeshGpuCertifiedMixedEntitiesV1==1))return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        return false;
    };
    if(!waitFor(expected,mixedReference))return fail("certified mixed resident HDR oracle");
    if(gpuRasterMask){
        // The initial query used the prior all-base hysteresis input; allow the
        // next stable input to settle, then require six actual reused draws.
        bool settled=false;
        for(unsigned i=0;i<4;++i){
            if(!capture(scene,actual)||actual!=mixedReference)return fail("mask reuse settle HDR");
            const auto d=renderer.Diagnostics();
            if(d.nativeBlackMeshGpuResidentMaskEntitiesV1==1&&d.nativeBlackMeshGpuResidentMaskReusesV1==1&&
               d.nativeBlackMeshGpuResidentMaskDispatchesV1==0){settled=true;break;}
        }
        if(!settled)return fail("unchanged mask did not reuse immutable query");
        for(unsigned i=0;i<6;++i){
            if(!capture(scene,actual)||actual!=mixedReference)return fail("reused mask exact HDR");
            const auto d=renderer.Diagnostics();
            if(d.nativeBlackMeshGpuResidentMaskEntitiesV1!=1||d.nativeBlackMeshGpuResidentMaskReusesV1!=1||
               d.nativeBlackMeshGpuResidentMaskDispatchesV1||d.nativeBlackMeshGpuFrontierQueriesV1!=1)
                return fail("unchanged mask dispatched or allocated redundant query");
        }
        std::cout<<"PASS unchanged resident GPU mask reused 6/6 frames, zero extra dispatch pairs, one query, exact HDR\n";
    }
    RendererLodView middleAux{view,projection,middleViewport};
    if(!renderer.SetAdditionalLodViews(&middleAux,1))return fail("mixed intermediate view");
    if(gpuMixed){
        if(!capture(scene,actual)||renderer.Diagnostics().nativeBlackMeshGpuCertifiedMixedEntitiesV1||
           (actual!=baseReference&&actual!=middleReference))return fail("stale GPU result not rejected on changed view");
    }
    if(gpuRasterMask){
        // Already resident: new view must mask current arguments in this very frame.
        if(!capture(scene,actual)||renderer.Diagnostics().nativeBlackMeshGpuResidentMaskEntitiesV1!=1||
           renderer.Diagnostics().nativeBlackMeshGpuResidentMaskDispatchesV1!=1||
           renderer.Diagnostics().nativeBlackMeshGpuResidentMaskReusesV1||actual!=middleReference)
            return fail("same-frame changed-view GPU mask must dispatch fresh");
    }
    if(!waitFor(middleExpected,middleReference))
        return fail("certified mixed changed immutable indirect buffer HDR oracle");
    renderer.ClearAdditionalLodViews();
    if(!waitFor(expected,mixedReference))return fail("certified mixed restores earlier mixed buffer");
    RendererLodView aux{view,projection,8192};
    if(!renderer.SetAdditionalLodViews(&aux,1)||!waitFor(auxExpected,auxReference))
        return fail("certified mixed auxiliary refinement HDR oracle");
    renderer.ClearAdditionalLodViews();
    if(!waitFor(expected,mixedReference))return fail("certified mixed repeated resident HDR oracle");
    if(gpuMixed||gpuRasterMask){
        // Submit without the test's forced HDR readback before replacing the
        // owner; old in-flight query handles/reservation must remain retired.
        if(gpuRasterMask){
            bool reused=false;
            for(unsigned i=0;i<4;++i){
                if(!capture(scene,actual)||actual!=mixedReference)return fail("replacement reuse settle");
                if(renderer.Diagnostics().nativeBlackMeshGpuResidentMaskReusesV1==1){reused=true;break;}
            }
            if(!reused)return fail("replacement fixture did not obtain a reusable query");
        }
        renderer.SetVerificationReadbackEnabled(false);
        if(!renderer.Render(scene))return fail("GPU query submit without verification readback");
        if(gpuRasterMask&&(renderer.Diagnostics().nativeBlackMeshGpuResidentMaskReusesV1!=1||
            renderer.Diagnostics().nativeBlackMeshGpuResidentMaskDispatchesV1||
            !renderer.Render(scene)||renderer.Diagnostics().nativeBlackMeshGpuResidentMaskReusesV1!=1||
            renderer.Diagnostics().nativeBlackMeshGpuResidentMaskDispatchesV1))
            return fail("in-flight reuse before replacement");
        renderer.SetVerificationReadbackEnabled(true);
        if(!renderer.SetBlackMeshStreamingSource(owner,temp.path.wstring(),loaded.pageLayout,ranges,budget,budget))
            return fail("GPU certified replacement registration");
        if(!capture(scene,actual)||renderer.Diagnostics().nativeBlackMeshGpuCertifiedMixedEntitiesV1||
           renderer.Diagnostics().nativeBlackMeshGpuResidentMaskReusesV1||
           (actual!=baseReference&&actual!=mixedReference))return fail("old GPU result crossed replacement ownership");
        if(!waitFor(expected,mixedReference))return fail("replacement GPU frontier recovery");
    }
    if(gpuRasterMask){
        // Base and pinned pages fit, but the complete candidate set does not.
        // CPU selection or full-source fallback must remain valid without any mask.
        std::vector<bool> required(layout.pages.size(),false);
        for(std::uint32_t c=0;c<atlas.baseClusterCount;++c)required[layout.clusterToPage[c]]=true;
        std::uint64_t baseBudget=0,allBudget=0;
        for(std::size_t page=0;page<layout.pages.size();++page){
            allBudget+=layout.pages[page].payloadBytes;
            if(required[page]||layout.pages[page].pinned)baseBudget+=layout.pages[page].payloadBytes;
        }
        if(!baseBudget||baseBudget>=allBudget)return fail("mask budget fixture cannot exclude intermediate pages");
        if(!renderer.SetBlackMeshStreamingSource(owner,temp.path.wstring(),loaded.pageLayout,ranges,baseBudget,budget))
            return fail("mask limited source registration");
        for(unsigned i=0;i<20;++i){
            if(!capture(scene,actual)||renderer.Diagnostics().nativeBlackMeshGpuResidentMaskEntitiesV1||
               renderer.Diagnostics().nativeBlackMeshGpuResidentMaskReusesV1||renderer.Diagnostics().nativeBlackMeshGpuResidentMaskDispatchesV1||
               (actual!=baseReference&&actual!=mixedReference))return fail("mask over-budget complete fallback");
        }
        if(!renderer.SetBlackMeshStreamingSource(owner,temp.path.wstring(),loaded.pageLayout,ranges,budget,budget)||
           !waitFor(expected,mixedReference))return fail("mask recovers with restored budget");
    }
    renderer.ClearBlackMeshStreamingSource(owner);
    if(!capture(scene,actual)||actual!=baseReference||renderer.Diagnostics().blackMeshStreamingDrawEntities||
       renderer.Diagnostics().nativeBlackMeshGpuCertifiedMixedEntitiesV1||renderer.Diagnostics().nativeBlackMeshGpuResidentMaskEntitiesV1||
       renderer.Diagnostics().nativeBlackMeshGpuResidentMaskReusesV1||renderer.Diagnostics().nativeBlackMeshGpuResidentMaskDispatchesV1)
        return fail("certified mixed clear full-source fallback");
    if(gpuRasterMask)std::cout<<"PASS native GPU resident mask raster: same-frame indirect PBR, no membership/argument readback, change/restore/refine/replacement/budget/clear exact; bounded query reservations\n";
    if(gpuMixed)std::cout<<"PASS native GPU certified mixed resident selection: actual GPU draw, changed-view CPU fallback, restore/refine/replacement/clear exact; bounded query reservations\n";
    std::cout<<"PASS native certified mixed PBR "<<(software?"verified WARP":"verified NVIDIA")
             <<" backend="<<backend<<" base="<<source.indices.size()/3u<<" mixed="<<expected.selectedTriangles
             <<" intermediate="<<middleExpected.selectedTriangles<<" auxiliary="<<auxExpected.selectedTriangles<<" triangles, coarse nodes="<<expected.coarseNodes
             <<" base neighbors="<<expected.baseClusters<<", exact "<<extent*extent<<" HDR pixels per oracle, clear exact\n";
    return 0;
}
}
int main(int argc,char** argv){
    // No-argument CTest remains the strict WARP software gate.
    const bool software=argc==1;
    const std::string_view mode=argc==2?argv[1]:"";
    if(mode=="--gpu-raster-mask-warp"||mode=="--gpu-raster-mask-d3d12"||mode=="--gpu-raster-mask-vulkan")
        return VerifyNativeCertifiedMixedPbr(mode=="--gpu-raster-mask-warp",mode=="--gpu-raster-mask-vulkan"?rhi::Api::Vulkan:rhi::Api::Direct3D,false,false,false,true);
    if(mode=="--gpu-resident-mask-warp"||mode=="--gpu-resident-mask-d3d12"||mode=="--gpu-resident-mask-vulkan")
        return VerifyNativeCertifiedMixedPbr(mode=="--gpu-resident-mask-warp",mode=="--gpu-resident-mask-vulkan"?rhi::Api::Vulkan:rhi::Api::Direct3D,true,false,true);
    if(mode=="--gpu-key-warp"||mode=="--gpu-key-d3d12"||mode=="--gpu-key-vulkan")
        return VerifyNativeCertifiedMixedPbr(mode=="--gpu-key-warp",mode=="--gpu-key-vulkan"?rhi::Api::Vulkan:rhi::Api::Direct3D,true);
    if(mode=="--gpu-mixed-pbr-warp"||mode=="--gpu-mixed-pbr-d3d12"||mode=="--gpu-mixed-pbr-vulkan")
        return VerifyNativeCertifiedMixedPbr(mode=="--gpu-mixed-pbr-warp",mode=="--gpu-mixed-pbr-vulkan"?rhi::Api::Vulkan:rhi::Api::Direct3D,false,true);
    if(mode=="--mixed-pbr-warp"||mode=="--mixed-pbr-d3d12"||mode=="--mixed-pbr-vulkan")
        return VerifyNativeCertifiedMixedPbr(mode=="--mixed-pbr-warp",mode=="--mixed-pbr-vulkan"?rhi::Api::Vulkan:rhi::Api::Direct3D);
    if(mode=="--adaptive-pbr-warp"||mode=="--adaptive-pbr-d3d12"||mode=="--adaptive-pbr-vulkan")
        return VerifyNativeAdaptivePbr(mode=="--adaptive-pbr-warp",mode=="--adaptive-pbr-vulkan"?rhi::Api::Vulkan:rhi::Api::Direct3D);
    if(mode=="--pbr-warp"||mode=="--pbr-d3d12"||mode=="--pbr-vulkan")
        return VerifyNativeBasePbr(mode=="--pbr-warp",mode=="--pbr-vulkan"?rhi::Api::Vulkan:rhi::Api::Direct3D);
    if(!software&&mode!="--d3d12"&&mode!="--vulkan")
        return fail("usage: black_mesh_streamed_scene_warp_tests [--d3d12|--vulkan]");
    const auto api=mode=="--vulkan"?rhi::Api::Vulkan:rhi::Api::Direct3D;
    const char* backend=api==rhi::Api::Vulkan?"Vulkan":"Direct3D 12";
    const char* adapterProof=software?"verified software WARP":
        (api==rhi::Api::Vulkan?"verified native NVIDIA Vulkan":"verified native NVIDIA D3D12");
    // Preserve every per-policy framebuffer comparison in CTest XML.
    std::cout<<"CTEST_FULL_OUTPUT\n";
    HiddenWindow window{CreateWindowW(L"STATIC",L"Black-Mesh streamed skin Scene",
        WS_POPUP,0,0,extent,extent,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr)};
    if(!window.value)return fail("hidden window");
    Renderer renderer;
    renderer.SetGpuHint(software?"warp":"nvidia");renderer.SetVsync(false);
    if(!renderer.Initialize(window.value,extent,extent,api))
        return fail("requested renderer initialization failed: "+renderer.LastError());
    const auto identity=renderer.Diagnostics();
    const auto verifiedSoftware=renderer.IsVerifiedSoftwareAdapterV1();
    if(identity.backendName!=backend||verifiedSoftware!=software||
       (!software&&identity.adapterName.find(L"NVIDIA")==std::wstring::npos))
        return fail("requested backend/adapter identity not proven");
    std::cout<<"Streamed Scene adapter: "
             <<std::string(identity.adapterName.begin(),identity.adapterName.end())
             <<" backend="<<identity.backendName<<" software verified="<<(verifiedSoftware?"yes":"no")<<"\n";
    renderer.SetView(math::Identity());renderer.SetProjection(math::Identity());
    renderer.SetVerificationReadbackEnabled(true);
    if(VerifyMode(renderer,adapterProof,"LBS",false,false)||
       VerifyMode(renderer,adapterProof,"inverse-transpose",false,true)||
       VerifyMode(renderer,adapterProof,"DQS",true,false))return 1;
    return 0;
}
