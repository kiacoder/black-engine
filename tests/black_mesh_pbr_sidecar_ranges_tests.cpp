#include "black_horizon_textured_pbr_rhi_test.h"
#include "shaders/black_horizon_uv_normal_sources.h"
#include "shaders/black_horizon_uv_textured_pbr_sources.h"
#include "shaders/black_horizon_normal_mapped_pbr_sources.h"
#include "shaders/black_horizon_sampled_sources.h"
#include "black_mesh_asset.h"
#include "black_mesh_virtual_geometry_runtime.h"
#include <filesystem>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string_view>
#include <vector>

using namespace black::rhi;
namespace shaders=black::horizon::shaders;
namespace {
constexpr char baseVertexDx[] = R"(
struct VertexInput { float3 position : POSITION; float3 color : COLOR; };
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
cbuffer Transform : register(b0) { row_major float4x4 worldViewProjection; }
PixelInput VSMain(VertexInput input) {
    PixelInput output;
    output.position = mul(float4(input.position, 1.0), worldViewProjection);
    output.color = input.color;
    return output;
}
)";
constexpr char baseVertexVk[] = R"(#version 450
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
)";


// Barycentric subdivision of the same analytic reference triangle. Every
// interpolated UV and authored normal/tangent still matches the CPU centroid
// oracle, but now the lossless base requires several real BSX pages.
black::MeshData SubdividedReference(){
    black::MeshData mesh;
    constexpr unsigned n=8;
    unsigned ids[n+1][n+1]{};
    constexpr float u[3]={.2f,.8f,.1f};
    const auto& ref=rhi_test::ReferenceTriangle::vertices;
    for(unsigned i=0;i<=n;++i)for(unsigned j=0;j<=n-i;++j){
        const float b=float(i)/n,c=float(j)/n,a=1.f-b-c;
        const float weights[]{a,b,c};
        black::MeshVertex v{};
        float uv=0.f;
        for(unsigned k=0;k<3;++k){
            for(unsigned axis=0;axis<3;++axis){
                v.position[axis]+=weights[k]*ref[k].position[axis];
                v.color[axis]+=weights[k]*ref[k].color[axis];
            }
            uv+=weights[k]*u[k];
        }
        ids[i][j]=static_cast<unsigned>(mesh.vertices.size());
        mesh.vertices.push_back(v);
        mesh.normals.push_back({0,0,1});
        mesh.tangents.push_back({0,1,0,1});
        mesh.texcoords0.push_back({uv,.5f});
    }
    for(unsigned i=0;i<n;++i)for(unsigned j=0;j<n-i;++j){
        mesh.indices.insert(mesh.indices.end(),{ids[i][j],ids[i+1][j],ids[i][j+1]});
        if(i+j+2<=n)mesh.indices.insert(mesh.indices.end(),{ids[i+1][j],ids[i+1][j+1],ids[i][j+1]});
    }
    return mesh;
}
int RunResident(IDevice& device,const PipelineDesc& base,SwapChainHandle swap,TextureHandle depth,
    unsigned w,unsigned h,bool vk,const float* identity){
    using namespace black::mesh;
    auto fail=[&](const std::string& msg){std::cerr<<"Resident PBR: "<<msg<<" | "<<device.LastError()<<'\n';return EXIT_FAILURE;};
    const auto source=SubdividedReference();
    RecursiveSpatialLodOptions options;
    options.maximumLevels=2;options.minimumTriangles=4;
    options.mergedClustering.maxTrianglesPerCluster=8;
    options.spatial.maximumTrianglesPerGroup=16;options.spatial.targetTriangleRatio=.6;
    options.spatial.parent.parentClustering.maxTrianglesPerCluster=8;
    options.spatial.parent.geometricError.subdivisionDepth=2;
    RecursiveSpatialLodHierarchy recursive;std::vector<RecursiveSpatialLodGroupLink> links;
    GpuLodHierarchy hierarchy;BlackMeshPageLayout layout;
    BlackMeshPageLayoutOptions pageOpts;pageOpts.targetPageBytes=1024;
    if(!BuildRecursiveSpatialLodHierarchy(source,recursive,options)||!BuildRecursiveSpatialLodGroupLinks(recursive,links)||
       !BuildGpuLodHierarchy(recursive,links,hierarchy)||!BuildBlackMeshPageLayout(hierarchy,layout,pageOpts))
        return fail("build valid subdivided BSX hierarchy");
    const auto path=std::filesystem::temp_directory_path()/("black-mesh-resident-pbr-"+std::to_string(GetCurrentProcessId())+".bsx");
    struct TempFile{std::filesystem::path path;~TempFile(){std::error_code e;std::filesystem::remove(path,e);}} temp{path};
    std::string error;
    if(!WriteBlackMeshAsset(path.wstring(),source,hierarchy,error,&layout))return fail(error);
    black::MappedBsxAsset mapped;BlackMeshRuntimeAsset loaded;
    if(!mapped.Open(path.wstring(),error)||!LoadBlackMeshRuntimeAsset(mapped,loaded,error)||!loaded.pageLayout)return fail(error);
    std::vector<BlackMeshPageFileRange> ranges;
    for(unsigned i=0;i<loaded.pageLayout->pages.size();++i){
        BlackMeshPageFileRange range;
        if(!GetBlackMeshPagePayloadFileRange(mapped,*loaded.pageLayout,i,range,error))return fail(error);
        ranges.push_back(range);
    }
    mapped.Close();
    BlackMeshVirtualGeometryRuntime runtime;
    BlackMeshVirtualGeometryRuntime::Options ro;ro.packGpuPageStreams=true;ro.prefetchRadiusPages=0;
    ro.cpuBudgetBytes=ro.gpuBudgetBytes=4ull*1024*1024;
    ro.expectedHierarchy=loaded.hierarchy;
    if(!runtime.Initialize(device,path.wstring(),*loaded.pageLayout,ranges,ro,error))return fail(error);
    std::vector<std::uint32_t> clusters,pages;
    for(std::uint32_t c=0;c<loaded.hierarchy->baseClusterCount;++c){
        clusters.push_back(c);pages.push_back(loaded.pageLayout->clusterToPage[c]);
    }
    std::sort(pages.begin(),pages.end());pages.erase(std::unique(pages.begin(),pages.end()),pages.end());
    if(pages.size()<2||!runtime.SetActivePages(pages,1))return fail("multiple base pages required");
    for(auto c:clusters){
        const auto result=runtime.RequestCluster(c,1,false);
        if(result==BlackMeshVirtualGeometryRuntime::RequestResult::failed||
           result==BlackMeshVirtualGeometryRuntime::RequestResult::invalidPage)return fail("base page admission");
    }
    bool ready=false;
    for(std::uint64_t frame=2;frame<5000;++frame){
        runtime.Pump(frame);
        if(runtime.FallbackReady()&&std::all_of(clusters.begin(),clusters.end(),[&](auto c){return runtime.IsClusterReady(c);})){
            ready=true;break;
        }
        if(runtime.FailureCount())return fail(std::string(runtime.LastError()));
        Sleep(1);
    }
    if(!ready||runtime.FailureCount()||runtime.GpuResidentBytes()>ro.gpuBudgetBytes)return fail("bounded base residency");
    std::vector<BlackMeshResidentDrawBatch> plan;
    if(runtime.BuildResidentDrawPlan(clusters,5001,plan)!=BlackMeshDrawPlanResult::ready||plan.size()!=pages.size())
        return fail("complete resident draw plan");
    auto create=[&](const void* data,std::size_t size,BufferUsage usage){
        BufferDesc d{};d.sizeBytes=size;d.initialData=data;d.usage=static_cast<std::uint16_t>(usage);
        d.residency=MemoryResidency::DeviceLocal;return device.CreateBuffer(d);
    };
    auto vertex=create(source.vertices.data(),source.vertices.size()*sizeof(black::MeshVertex),BufferUsage::Vertex);
    auto index=create(source.indices.data(),source.indices.size()*sizeof(std::uint32_t),BufferUsage::Index);
    rhi_test::PbrResidentGeometryProbeV1 geometry;
    geometry.normals=create(source.normals.data(),source.normals.size()*sizeof(black::MeshNormal),BufferUsage::Vertex);
    geometry.uv=create(source.texcoords0.data(),source.texcoords0.size()*sizeof(black::MeshTexcoord),BufferUsage::Vertex);
    geometry.tangent=create(source.tangents.data(),source.tangents.size()*sizeof(black::MeshTangent),BufferUsage::Vertex);
    geometry.indexCount=static_cast<unsigned>(source.indices.size());
    if(!vertex||!index||!geometry.normals||!geometry.uv||!geometry.tangent)return fail("independent source buffers");
    std::uint64_t totalIndices=0;
    for(const auto& batch:plan){
        if(!batch.packedBuffer||batch.extendedSkinning||batch.arguments.empty())return fail("packed base draw plan");
        rhi_test::PbrResidentPageProbeV1 page;
        page.packed=batch.packedBuffer;page.drawCount=static_cast<unsigned>(batch.arguments.size());
        for(unsigned i=0;i<5;++i){
            page.offsets[i]=batch.packedLayout.streams[i].offset;page.bytes[i]=batch.packedLayout.streams[i].bytes;
            if(!page.bytes[i])return fail("missing actual packed sidecar");
        }
        for(const auto& args:batch.arguments){
            if(args.instanceCount!=1||args.firstInstance!=0)return fail("one instance per resident cluster");
            totalIndices+=args.indexCountPerInstance;
        }
        page.indirect=create(batch.arguments.data(),batch.arguments.size()*sizeof(DrawIndexedIndirectArgs),BufferUsage::IndirectArgs);
        page.countBuffer=create(&page.drawCount,sizeof(page.drawCount),BufferUsage::IndirectArgs);
        if(!page.indirect||!page.countBuffer)return fail("resident indirect args/count");
        geometry.pages.push_back(page);
    }
    if(totalIndices!=source.indices.size()||!device.SupportsIndirectDrawCount())return fail("exact base coverage and count-draw support");
    const auto choose=[&](const char* dx,const char* gl){return vk?gl:dx;};
    const auto* tone=choose(shaders::kHdrSceneCompositePixelHlsl,shaders::kHdrSceneCompositePixelGlsl);
    std::cout<<"Resident BSX packed pages="<<plan.size()<<" clusters="<<clusters.size()<<" triangles="<<totalIndices/3
             <<" GPU resident bytes="<<runtime.GpuResidentBytes()<<'\n';
    std::vector<std::uint8_t> plain,mappedReference;
    for(bool normalMapped:{false,true}){
        const auto* vs=normalMapped?choose(shaders::kNormalMappedPbrVertexHlsl,shaders::kNormalMappedPbrVertexGlsl):
            choose(shaders::kUvNormalVertexHlsl,shaders::kUvNormalVertexGlsl);
        const auto* ps=normalMapped?choose(shaders::kNormalMappedPbrPixelHlsl,shaders::kNormalMappedPbrPixelGlsl):
            choose(shaders::kUvTexturedPbrPixelHlsl,shaders::kUvTexturedPbrPixelGlsl);
        std::vector<std::uint8_t> ordinary,resident,counted;
        for(int mode=0;mode<3;++mode){
            std::string report;
            auto& out=mode==0?ordinary:mode==1?resident:counted;
            const bool ok=rhi_test::VerifyVaryingUvGpu(device,base,swap,depth,vertex,index,w,h,identity,!vk,
                vs,std::strlen(vs),ps,std::strlen(ps),tone,std::strlen(tone),report,normalMapped,mode!=0,&out,&geometry,mode==2);
            // Keep the strict CTest success receipt within its default limit.
            // Every mode still validates its own independent CPU centroid.
            if(mode==0||!ok)
                std::cout<<(normalMapped?"Normal-mapped":"Textured")<<" "<<(mode==0?"ordinary":mode==1?"resident":"resident count")<<": "<<report<<'\n';
            if(!ok)return fail("material oracle");
        }
        for(const auto* comparison:{&resident,&counted}){
            if(ordinary.size()!=comparison->size()||ordinary.empty())return fail("frame size");
            unsigned maximum=0;std::size_t changed=0;
            for(std::size_t i=0;i<ordinary.size();++i){
                const auto delta=static_cast<unsigned>(std::abs(int(ordinary[i])-int((*comparison)[i])));
                maximum=std::max(maximum,delta);changed+=delta!=0;
            }
            std::cout<<"Resident comparison "<<(normalMapped?"normal-mapped":"textured")<<" "<<(comparison==&resident?"indirect":"count")
                     <<" pixels="<<ordinary.size()/4<<" max byte delta="<<maximum<<" changed bytes="<<changed<<'\n';
            if(maximum!=0)return fail("resident/separate framebuffer differs");
        }
        (normalMapped?mappedReference:plain)=std::move(ordinary);
    }
    if(plain==mappedReference||runtime.FailureCount())return fail("material distinction or runtime failure");
    for(const auto& page:geometry.pages){device.Destroy(page.indirect);device.Destroy(page.countBuffer);}
    device.Destroy(vertex);device.Destroy(index);device.Destroy(geometry.normals);device.Destroy(geometry.uv);device.Destroy(geometry.tangent);
    runtime.Stop();
    // Actual immutable file with structurally valid, same-size but mismatched
    // expected atlas: the offending page must never become GPU-resident.
    auto foreign=std::make_shared<GpuLodHierarchy>(*loaded.hierarchy);
    const auto& layoutRef=*loaded.pageLayout;
    std::uint32_t rejectedPage=0;
    while(rejectedPage<layoutRef.pages.size()&&!layoutRef.pages[rejectedPage].pinned)++rejectedPage;
    if(rejectedPage>=layoutRef.pages.size())return fail("pinned identity fixture");
    const auto rejectedCluster=layoutRef.pageClusterIds[layoutRef.pages[rejectedPage].firstClusterRef];
    foreign->geometry.vertices[foreign->geometry.clusters[rejectedCluster].vertexOffset].color[0]+=.125f;
    ro.expectedHierarchy=foreign;
    if(!runtime.Initialize(device,path.wstring(),layoutRef,std::move(ranges),ro,error))return fail(error);
    for(std::uint64_t frame=1;frame<5000&&!runtime.FailureCount();++frame){
        runtime.Pump(frame);Sleep(1);
    }
    const auto failures=runtime.FailureCount();
    std::vector<BlackMeshResidentDrawBatch> rejectedPlan;
    if(!failures||runtime.IsPageReady(rejectedPage)||runtime.FallbackReady()||
       runtime.RequestPage(rejectedPage,5001,false)!=BlackMeshVirtualGeometryRuntime::RequestResult::failed||
       runtime.FailureCount()!=failures||
       runtime.BuildResidentDrawPlan(std::span<const std::uint32_t>(&rejectedCluster,1),5001,rejectedPlan)==BlackMeshDrawPlanResult::ready||
       !rejectedPlan.empty())return fail("foreign BSX page must remain nonresident and fail closed");
    runtime.Stop();
    std::cout<<"Foreign BSX page rejected before GPU residency\n";
    std::cout<<"PASS: actual BSX resident PBR pages match ordinary source for textured and normal-mapped indirect/count draws\n";
    return EXIT_SUCCESS;
}

int Run(const std::string_view mode,bool residentOnly) {
    const bool warp=mode=="warp",vk=mode=="vulkan";
    if(!warp&&!vk&&mode!="d3d12")return EXIT_FAILURE;
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackMeshMaterialSidecarRanges");
    if(!hwnd)return EXIT_FAILURE;
    struct Window{HWND h;~Window(){DestroyWindow(h);}} window{hwnd};
    RECT rect{};GetClientRect(hwnd,&rect);
    const auto w=static_cast<std::uint32_t>(rect.right),h=static_cast<std::uint32_t>(rect.bottom);
    DeviceDesc dd{};dd.nativeWindow=hwnd;dd.surfaceWidth=w;dd.surfaceHeight=h;dd.vsync=false;dd.gpuHint=warp?"warp":"nvidia";
    std::string error;auto device=CreateDevice(vk?Api::Vulkan:Api::Direct3D,dd,error);
    if(!device){std::cerr<<error<<'\n';return EXIT_FAILURE;}
    const bool software=device->IsVerifiedSoftwareAdapterV1();
    std::cout<<"Packed material adapter="<<device->AdapterName()<<" backend="<<(vk?"Vulkan":"Direct3D 12")
             <<" software verified="<<(software?"yes":"no")<<'\n';
    if(software!=warp||(!warp&&device->AdapterName().find("NVIDIA")==std::string::npos)||
       !device->SupportsMaterialVertexBufferRangesV1())return EXIT_FAILURE;
    const auto choose=[&](const char* dx,const char* gl){return vk?gl:dx;};
    const auto* baseVs=choose(baseVertexDx,baseVertexVk);
    const auto baseVertex=device->CreateShader(ShaderStage::Vertex,baseVs,std::strlen(baseVs),"VSMain","vs_5_0");
    if(!baseVertex)return EXIT_FAILURE;
    PipelineDesc base{};base.vertexShader=baseVertex;base.renderTargetFormats[0]=TextureFormat::RGBA8_Unorm;base.depthFormat=TextureFormat::Depth32_Float;
    const auto swap=device->CreateSwapChain(dd);
    TextureDesc depthDesc{};depthDesc.width=w;depthDesc.height=h;depthDesc.format=TextureFormat::Depth32_Float;
    depthDesc.usage=static_cast<std::uint16_t>(TextureUsage::DepthStencil)|static_cast<std::uint16_t>(TextureUsage::CopySource);
    const auto depth=device->CreateTexture(depthDesc);
    BufferDesc vd{};vd.sizeBytes=sizeof(rhi_test::ReferenceTriangle::vertices);vd.usage=static_cast<std::uint16_t>(BufferUsage::Vertex);
    vd.residency=MemoryResidency::HostVisible;vd.initialData=rhi_test::ReferenceTriangle::vertices;
    const auto vertex=device->CreateBuffer(vd);
    constexpr std::uint32_t indices[]{0,1,2};
    BufferDesc id{};id.sizeBytes=sizeof(indices);id.usage=static_cast<std::uint16_t>(BufferUsage::Index);id.residency=MemoryResidency::HostVisible;id.initialData=indices;
    const auto index=device->CreateBuffer(id);
    if(!swap||!depth||!vertex||!index)return EXIT_FAILURE;
    constexpr float identity[]{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    if(residentOnly)return RunResident(*device,base,swap,depth,w,h,vk,identity);
    const auto* tone=choose(shaders::kHdrSceneCompositePixelHlsl,shaders::kHdrSceneCompositePixelGlsl);
    std::vector<std::uint8_t> plain,mappedReference;
    for(bool mapped:{false,true}){
        const auto* materialVs=mapped?choose(shaders::kNormalMappedPbrVertexHlsl,shaders::kNormalMappedPbrVertexGlsl):
            choose(shaders::kUvNormalVertexHlsl,shaders::kUvNormalVertexGlsl);
        const auto* materialPs=mapped?choose(shaders::kNormalMappedPbrPixelHlsl,shaders::kNormalMappedPbrPixelGlsl):
            choose(shaders::kUvTexturedPbrPixelHlsl,shaders::kUvTexturedPbrPixelGlsl);
        std::vector<std::uint8_t> separate,packed;
        for(bool packedMode:{false,true}){
            std::string report;
            auto& out=packedMode?packed:separate;
            bool ok=rhi_test::VerifyVaryingUvGpu(*device,base,swap,depth,vertex,index,w,h,identity,!vk,
                materialVs,std::strlen(materialVs),materialPs,std::strlen(materialPs),tone,std::strlen(tone),
                report,mapped,packedMode,&out);
            std::cout<<(mapped?"Normal mapped":"Textured")<<" "<<(packedMode?"packed":"separate")<<": "<<report<<'\n';
            if(!ok)return EXIT_FAILURE;
        }
        if(separate!=packed||separate.empty())return EXIT_FAILURE;
        (mapped?mappedReference:plain)=std::move(separate);
        std::cout<<"Exact packed/separate "<<(mapped?"normal-mapped":"textured")<<" pixels="<<std::size_t(w)*h<<'\n';
    }
    if(plain==mappedReference)return EXIT_FAILURE;
    std::cout<<"PASS: native textured and normal-mapped PBR sidecar ranges match separate streams and CPU oracle\n";
    return EXIT_SUCCESS;
}
}
int main(int argc,char**argv){
    const bool resident=argc==3&&std::string_view(argv[2])=="--resident";
    return argc<=2||resident?Run(argc==1?"warp":argv[1],resident):EXIT_FAILURE;
}
