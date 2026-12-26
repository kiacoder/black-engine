// Explicit software-only Scene renderer integration. No physical adapter.
#include "renderer.h"
#include "black_mesh_asset.h"
#include "black_mesh_page_residency.h"
#include "render_animated_page_culling.h"
#define NOMINMAX
#include <windows.h>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <thread>

using namespace black;
using namespace black::mesh;
namespace {
int fail(const std::string& msg){std::cerr<<"FAIL: "<<msg<<'\n';return 1;}
MeshData MakeGrid(){
    MeshData mesh;
    for(std::uint32_t y=0;y<=8;++y)for(std::uint32_t x=0;x<=8;++x) {
        mesh.vertices.push_back({{-.4f+x*.1f,-.4f+y*.1f,.5f},{.9f,.3f,.1f}});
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
int main(){
    const auto source=MakeGrid();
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
    TempFile temp{std::filesystem::temp_directory_path()/("black-scene-streamed-warp-"+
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
    HiddenWindow window{CreateWindowW(L"STATIC",L"Black-Mesh streamed skin WARP Scene",
        WS_POPUP,0,0,96,96,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr)};
    if(!window.value)return fail("hidden window");
    Renderer renderer;
    renderer.SetGpuHint("warp");renderer.SetVsync(false);
    if(!renderer.Initialize(window.value,96,96,rhi::Api::Direct3D)||
       !renderer.IsVerifiedSoftwareAdapterV1())return fail("verified WARP only: "+renderer.LastError());
    renderer.SetView(math::Identity());renderer.SetProjection(math::Identity());
    if(!renderer.BindGpuStreamedSkinMeshV1(scene,actor,temp.path.wstring(),2u*1024u*1024u,2u*1024u*1024u))
        return fail(renderer.LastError());
    if(renderer.Render(scene))return fail("legacy renderer drew bind pose despite animated binding");
    using Mode=Renderer::StreamedSkinLodModeV1;
    using Result=Renderer::StreamedSkinFrameResultV1;
    std::vector<math::Mat4> palette(8,math::Identity());
    const auto present=[&](Mode mode){
        for(unsigned i=0;i<2000;++i){
            const auto result=renderer.RenderGpuStreamedSkinV1(scene,actor,palette,mode);
            if(result==Result::presented)return true;
            if(result!=Result::streaming){std::cerr<<renderer.LastError()<<'\n';return false;}
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    };
    if(!present(Mode::lossless))return fail("lossless animated frame");
    const auto full=renderer.LastGpuStreamedSkinFrameStatsV1();
    if(full.selectedTriangles!=source.indices.size()/3u||full.drawnTriangles!=full.selectedTriangles||
       !full.draws||full.coarsePreview)return fail("lossless frontier and actual submitted draws");
    if(!present(Mode::coarsePreview))return fail("explicit coarse animated frame");
    const auto coarse=renderer.LastGpuStreamedSkinFrameStatsV1();
    if(!coarse.coarsePreview||!coarse.draws||coarse.selectedTriangles>=full.selectedTriangles)
        return fail("explicit coarse preview actually reduces selected triangles");
    // All bind positions are outside clip space after the Scene entity moves
    // +2, but the second four joints move the posed geometry back into view.
    auto world=math::Identity();world.at(3,0)=2.f;
    if(!scene.UpdateTransform(actor,world))return fail("Scene transform update");
    for(std::size_t j=4;j<8;++j)palette[j].at(3,0)=-4.f;
    if(!present(Mode::lossless))return fail("secondary-only motion into view");
    const auto moving=renderer.LastGpuStreamedSkinFrameStatsV1();
    if(!moving.draws||moving.drawnTriangles!=full.drawnTriangles)
        return fail("stale bind pose must not cull animated geometry in view");
    world.at(3,0)=20.f;
    if(!scene.UpdateTransform(actor,world)||!present(Mode::lossless))return fail("posed page outside frustum frame");
    const auto outside=renderer.LastGpuStreamedSkinFrameStatsV1();
    if(outside.draws!=0||outside.culledPages!=outside.selectedPages)
        return fail("posed page conservative culling");
    if(!renderer.UnbindGpuStreamedSkinMeshV1(scene,actor))return fail(renderer.LastError());
    std::cout<<"PASS: verified software WARP Scene animated draws, lossless "<<full.selectedTriangles
             <<" triangles, explicit coarse "<<coarse.selectedTriangles
             <<", secondary motion visible, posed outside pages "<<outside.culledPages<<" culled\n";
    return 0;
}
