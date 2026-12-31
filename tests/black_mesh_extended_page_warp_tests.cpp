// Default software-only WARP qualification. Native NVIDIA replay requires an explicit argument.
#include "black_mesh_gpu_page_cache.h"
#include "black_mesh_virtual_geometry_runtime.h"
#include "black_mesh_page_skin.h"
#include "skin_deform.h"
#include <cmath>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <thread>
#include <array>
#include <cstring>
#include <iostream>
#include <vector>
#include <string_view>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

using namespace black;
using namespace black::mesh;
using namespace black::rhi;

namespace {
int failures=0;
void Check(bool ok,const char* msg) { if(!ok){++failures;std::cerr<<"FAIL: "<<msg<<'\n';} }

constexpr std::uint64_t residentBytes=sizeof(MeshCluster)+3*(sizeof(MeshVertex)+
    sizeof(MeshNormal)+sizeof(MeshTangent)+sizeof(MeshTexcoord)+
    2*sizeof(MeshJointIndices)+2*sizeof(MeshJointWeights))+3*sizeof(std::uint16_t)+2*sizeof(std::uint32_t);
constexpr std::uint64_t gpuBytes=residentBytes-sizeof(MeshCluster)-sizeof(std::uint32_t)+
    3*(sizeof(std::uint32_t)-sizeof(std::uint16_t));

BlackMeshPagePayload MakePage(std::uint32_t id) {
    BlackMeshPagePayload p;
    p.pageId=id;p.pinned=id==0;p.residentBytes=residentBytes;p.clusterIds={id};
    auto& g=p.geometry;
    g.dualQuaternionSkinning=true;
    g.vertices={{{0,0,0},{1,0,0}},{{1,0,0},{0,1,0}},{{0,1,0},{0,0,1}}};
    g.indices={0,1,2};g.sourceTriangleIds={id};g.triangleMaterialIds={id+7};
    g.normals.assign(3,{0,0,1});g.tangents.assign(3,{1,0,0,1});g.texcoords0={{0,0},{1,0},{0,1}};
    g.jointIndices={{0,1,2,3},{1,2,3,4},{2,3,4,5}};
    g.jointWeights={{.125f,.125f,.125f,.125f},{.0625f,.1875f,.125f,.125f},{.25f,.0625f,.0625f,.125f}};
    const auto j=static_cast<std::uint16_t>(8+id*8);
    g.jointIndices1.assign(3,{j,static_cast<std::uint16_t>(j+1),static_cast<std::uint16_t>(j+2),static_cast<std::uint16_t>(j+3)});
    g.jointWeights1={{.125f,.125f,.125f,.125f},{.1875f,.0625f,.125f,.125f},{.0625f,.25f,.125f,.0625f}};
    MeshCluster c{};c.vertexCount=3;c.indexCount=3;c.triangleCount=1;
    g.clusters={c};return p;
}

bool ExactReadback(IDevice& device,const BlackMeshGpuPageView& view,const BlackMeshPagePayload& page,bool packed) {
    if(!view.extendedSkinning || !view.dualQuaternionSkinning || view.jointInverseTransposeNormals ||
       !view.jointIndices1 || !view.jointWeights1 || view.drawCount!=1) return false;
    const auto& g=page.geometry;
    const std::array<std::uint32_t,3> indices{0,1,2};
    const std::array<const void*,10> expected{g.vertices.data(),indices.data(),g.normals.data(),
        g.tangents.data(),g.texcoords0.data(),g.jointIndices.data(),g.jointWeights.data(),
        g.triangleMaterialIds.data(),g.jointIndices1.data(),g.jointWeights1.data()};
    const std::array<std::uint64_t,10> sizes{3*sizeof(MeshVertex),sizeof(indices),3*sizeof(MeshNormal),
        3*sizeof(MeshTangent),3*sizeof(MeshTexcoord),3*sizeof(MeshJointIndices),3*sizeof(MeshJointWeights),
        sizeof(std::uint32_t),3*sizeof(MeshJointIndices),3*sizeof(MeshJointWeights)};
    const std::array<BufferHandle,10> handles{view.vertices,view.indices,view.normals,view.tangents,
        view.texcoords0,view.jointIndices,view.jointWeights,view.triangleMaterialIds,view.jointIndices1,view.jointWeights1};
    std::array<std::uint64_t,10> offsets{};
    std::uint64_t bytes=0;
    for(std::size_t i=0;i<handles.size();++i) {
        if(!handles[i])return false;
        if(packed) {
            const auto& range=view.packedLayoutV2.streams[i];
            const auto aligned=(bytes+255u)&~255ull;
            if(handles[i]!=view.packedBuffer || range.offset!=aligned || range.bytes!=sizes[i])return false;
            offsets[i]=aligned;bytes=aligned+sizes[i];
        } else {
            for(std::size_t j=0;j<i;++j)if(handles[j]==handles[i])return false;
            offsets[i]=bytes;bytes+=sizes[i];
        }
    }
    if(view.gpuBytes!=bytes || (packed && (view.packedLayout.bytes!=0 || view.packedLayoutV2.bytes!=bytes)) ||
       (!packed && (view.packedBuffer || view.packedLayoutV2.bytes!=0 || bytes!=gpuBytes))) return false;
    BufferDesc d{};d.sizeBytes=bytes;d.usage=static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    d.residency=MemoryResidency::Readback;
    const auto read=device.CreateBuffer(d);
    if(!read)return false;
    const auto cmd=device.BeginCommandList();
    bool copied=cmd&&device.TransitionBuffer(cmd,read,BufferState::CopyDestination);
    if(packed) {
        copied=copied&&device.TransitionBuffer(cmd,view.packedBuffer,BufferState::CopySource)&&
               device.CopyBuffer(cmd,view.packedBuffer,0,read,0,bytes);
    } else {
        for(std::size_t i=0;copied&&i<handles.size();++i)
            copied=device.TransitionBuffer(cmd,handles[i],BufferState::CopySource)&&
                device.CopyBuffer(cmd,handles[i],0,read,offsets[i],sizes[i]);
    }
    copied=copied&&device.TransitionBuffer(cmd,read,BufferState::HostRead);
    if(!copied) {
        if(cmd)device.AbortCommandList(cmd);
        device.Destroy(read);return false;
    }
    device.EndCommandList(cmd);
    const auto serial=device.Submit(cmd);
    std::vector<std::uint8_t> actual(static_cast<std::size_t>(bytes));
    bool ok=serial&&device.WaitForValue(serial)&&device.ReadBuffer(read,0,actual.data(),actual.size());
    std::uint64_t previousEnd=0;
    for(std::size_t i=0;ok&&i<expected.size();++i) {
        ok=std::memcmp(actual.data()+offsets[i],expected[i],static_cast<std::size_t>(sizes[i]))==0;
        for(auto j=previousEnd;ok&&j<offsets[i];++j)ok=actual[j]==0;
        previousEnd=offsets[i]+sizes[i];
    }
    device.Destroy(read);return ok;
}

// Actual cooked BSX, independent disk page reads, GPU uploads, and the
// consumer-facing resident draw plan on the same verified WARP device.
bool ExactBatchSkin(IDevice& device,const BlackMeshResidentDrawBatch& batch,const BlackMeshPagePayload& page) {
    const auto& g=page.geometry;
    if(!batch.extendedSkinning || batch.dualQuaternionSkinning!=g.dualQuaternionSkinning ||
       batch.jointInverseTransposeNormals!=g.jointInverseTransposeNormals ||
       !batch.jointIndices || !batch.jointWeights || !batch.jointIndices1 || !batch.jointWeights1) return false;
    const std::array<BufferHandle,4> handles{batch.jointIndices,batch.jointWeights,batch.jointIndices1,batch.jointWeights1};
    const std::array<const void*,4> data{g.jointIndices.data(),g.jointWeights.data(),g.jointIndices1.data(),g.jointWeights1.data()};
    const std::array<std::size_t,4> slots{5,6,8,9};
    const std::array<std::uint64_t,4> sizes{g.jointIndices.size()*sizeof(MeshJointIndices),
        g.jointWeights.size()*sizeof(MeshJointWeights),g.jointIndices1.size()*sizeof(MeshJointIndices),
        g.jointWeights1.size()*sizeof(MeshJointWeights)};
    std::uint64_t total=0;
    for(std::size_t i=0;i<4;++i){
        if(!sizes[i] || batch.streamBytes[slots[i]]!=sizes[i])return false;
        total+=sizes[i];
    }
    if(batch.streamBytes[0]!=g.vertices.size()*sizeof(MeshVertex) ||
       batch.streamBytes[1]!=g.indices.size()*sizeof(std::uint32_t) ||
       (batch.packedBuffer && (batch.packedLayout.bytes!=0 || !batch.packedLayoutV2.bytes)))return false;
    BufferDesc d{};d.sizeBytes=total;d.usage=static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    d.residency=MemoryResidency::Readback;
    const auto read=device.CreateBuffer(d);
    if(!read)return false;
    const auto cmd=device.BeginCommandList();
    bool copied=cmd&&device.TransitionBuffer(cmd,read,BufferState::CopyDestination);
    std::uint64_t dest=0;
    for(std::size_t i=0;copied&&i<4;++i) {
        const auto srcOffset=batch.packedBuffer?batch.packedLayoutV2.streams[slots[i]].offset:0;
        copied=device.TransitionBuffer(cmd,handles[i],BufferState::CopySource)&&
               device.CopyBuffer(cmd,handles[i],srcOffset,read,dest,sizes[i]);
        dest+=sizes[i];
    }
    copied=copied&&device.TransitionBuffer(cmd,read,BufferState::HostRead);
    if(!copied){if(cmd)device.AbortCommandList(cmd);device.Destroy(read);return false;}
    device.EndCommandList(cmd);
    const auto serial=device.Submit(cmd);
    std::vector<std::uint8_t> actual(static_cast<std::size_t>(total));
    bool ok=serial&&device.WaitForValue(serial)&&device.ReadBuffer(read,0,actual.data(),actual.size());
    dest=0;
    for(std::size_t i=0;ok&&i<4;++i){ok=std::memcmp(actual.data()+dest,data[i],static_cast<std::size_t>(sizes[i]))==0;dest+=sizes[i];}
    device.Destroy(read);return ok;
}

bool VerifyPosedBatch(IDevice& device,const BlackMeshDeformedResidentBatch& posed,
                      const BlackMeshPagePayload& page,std::span<const math::Mat4> palette) {
    MeshData bind;
    const auto& g=page.geometry;
    bind.vertices=g.vertices;bind.normals=g.normals;bind.tangents=g.tangents;bind.texcoords0=g.texcoords0;
    bind.jointIndices=g.jointIndices;bind.jointWeights=g.jointWeights;
    bind.jointIndices1=g.jointIndices1;bind.jointWeights1=g.jointWeights1;
    bind.dualQuaternionSkinning=g.dualQuaternionSkinning;
    bind.jointInverseTransposeNormals=g.jointInverseTransposeNormals;
    for(const auto& c:g.clusters)for(std::uint32_t i=0;i<c.indexCount;++i)
        bind.indices.push_back(c.vertexOffset+g.indices[c.indexOffset+i]);
    MeshData expected;std::string error;
    if(!DeformSkinMeshWorldV1(bind,palette,expected,error))return false;
    const bool hasTangents=!expected.tangents.empty();
    if(bool(posed.tangents)!=hasTangents ||
       posed.tangentBytes!=expected.tangents.size()*sizeof(MeshTangent) ||
       bool(posed.unusedTangentUav)==hasTangents ||
       posed.TangentStorageBytes()!=(hasTangents?posed.tangentBytes:sizeof(MeshTangent))){
        std::cerr<<"Unexpected tangent output allocation"<<'\n';return false;
    }
    const std::uint64_t total=posed.vertexBytes+posed.normalBytes+posed.tangentBytes;
    BufferDesc d{};d.sizeBytes=total;d.usage=static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    d.residency=MemoryResidency::Readback;
    const auto read=device.CreateBuffer(d);
    if(!read)return false;
    const auto cmd=device.BeginCommandList();
    bool ok=cmd&&device.TransitionBuffer(cmd,read,BufferState::CopyDestination)&&
        device.TransitionBuffer(cmd,posed.vertices,BufferState::CopySource)&&
        device.CopyBuffer(cmd,posed.vertices,0,read,0,posed.vertexBytes)&&
        device.TransitionBuffer(cmd,posed.normals,BufferState::CopySource)&&
        device.CopyBuffer(cmd,posed.normals,0,read,posed.vertexBytes,posed.normalBytes);
    if(ok&&hasTangents)ok=device.TransitionBuffer(cmd,posed.tangents,BufferState::CopySource)&&
        device.CopyBuffer(cmd,posed.tangents,0,read,posed.vertexBytes+posed.normalBytes,posed.tangentBytes);
    ok=ok&&device.TransitionBuffer(cmd,read,BufferState::HostRead);
    if(!ok){if(cmd)device.AbortCommandList(cmd);device.Destroy(read);return false;}
    device.EndCommandList(cmd);
    const auto fence=device.Submit(cmd);
    std::vector<std::uint8_t> actual(static_cast<std::size_t>(total));
    ok=fence&&device.WaitForValue(fence)&&device.ReadBuffer(read,0,actual.data(),actual.size());
    const auto close=[](float a,float b){return std::isfinite(a)&&std::abs(a-b)<2.e-4f;};
    bool moved=false;
    for(std::size_t i=0;ok&&i<expected.vertices.size();++i) {
        MeshVertex v{};MeshNormal n{};MeshTangent t{};
        std::memcpy(&v,actual.data()+i*sizeof(v),sizeof(v));
        std::memcpy(&n,actual.data()+posed.vertexBytes+i*sizeof(n),sizeof(n));
        if(hasTangents)std::memcpy(&t,actual.data()+posed.vertexBytes+posed.normalBytes+i*sizeof(t),sizeof(t));
        for(std::size_t k=0;k<3;++k) {
            ok=ok&&close(v.position[k],expected.vertices[i].position[k])&&
                close(v.color[k],expected.vertices[i].color[k])&&close(n[k],expected.normals[i][k])&&
                (!hasTangents||close(t[k],expected.tangents[i][k]))&&v.position[k]>=posed.posedMin[k]&&v.position[k]<=posed.posedMax[k];
            moved|=std::abs(v.position[k]-bind.vertices[i].position[k])>.01f;
        }
        ok=ok&&(!hasTangents||close(t[3],expected.tangents[i][3]));
    }
    device.Destroy(read);return ok&&moved;
}

bool RunResidentBatches(IDevice& device,bool dqs,bool inverseTranspose,bool withTangents=true,bool benchmark=false) {
    MeshData source;
    constexpr std::uint32_t width=8,height=8;
    for(std::uint32_t y=0;y<=height;++y)for(std::uint32_t x=0;x<=width;++x) {
        source.vertices.push_back({{float(x),float(y),0.f},{.3f,.6f,.9f}});
        source.normals.push_back({0.f,.6f,.8f});
        if(withTangents)source.tangents.push_back({1.f,0.f,0.f,1.f});
        source.texcoords0.push_back({float(x)/width,float(y)/height});
        source.jointIndices.push_back({0,1,2,3});
        source.jointWeights.push_back({.125f,.125f,.125f,.125f});
        source.jointIndices1.push_back({4,5,6,7});
        source.jointWeights1.push_back({.125f,.125f,.125f,.125f});
    }
    for(std::uint32_t y=0;y<height;++y)for(std::uint32_t x=0;x<width;++x) {
        const auto a=y*(width+1)+x,b=a+1,c=a+width+1,d=c+1;
        source.indices.insert(source.indices.end(),{a,b,d,a,d,c});
    }
    source.dualQuaternionSkinning=dqs;source.jointInverseTransposeNormals=inverseTranspose;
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
    BlackMeshPageLayoutOptions pageOptions;pageOptions.targetPageBytes=2048;pageOptions.preserveSecondarySkinning=true;
    if(!BuildRecursiveSpatialLodHierarchy(source,recursive,options) ||
       !BuildRecursiveSpatialLodGroupLinks(recursive,links) ||
       !BuildGpuLodHierarchy(recursive,links,atlas,true) ||
       !BuildBlackMeshPageLayout(atlas,layout,pageOptions)) return false;
    std::vector<std::uint32_t> fallback;
    BlackMeshRefinementPrefetchMap refinement;
    if(!BuildBlackMeshPinnedFallbackClusterSet(atlas,layout,fallback,true) || fallback.empty() ||
       BuildBlackMeshRefinementPrefetchMap(atlas,layout,refinement) ||
       !BuildBlackMeshRefinementPrefetchMap(atlas,layout,refinement,true) ||
       refinement.clusterOffsets.size()!=atlas.geometry.clusters.size()+1) return false;
    const auto token=std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path=std::filesystem::temp_directory_path()/("black_mesh_warp_batch_"+std::to_string(token)+".bsx");
    struct Cleanup{std::filesystem::path path;~Cleanup(){std::error_code e;std::filesystem::remove(path,e);}} cleanup{path};
    std::string error;
    if(!WriteBlackMeshAsset(path.wstring(),source,atlas,error,&layout))return false;
    MappedBsxAsset mapped;
    if(!mapped.Open(path.wstring(),error))return false;
    BlackMeshRuntimeAsset loaded;
    if(!LoadBlackMeshRuntimeAsset(mapped,loaded,error,true)||!loaded.pageLayout)return false;
    std::vector<BlackMeshPageFileRange> ranges(layout.pages.size());
    for(std::uint32_t id=0;id<ranges.size();++id)
        if(!GetBlackMeshPagePayloadFileRange(mapped,*loaded.pageLayout,id,ranges[id],error))return false;
    BlackMeshVirtualGeometryRuntime runtime;
    BlackMeshVirtualGeometryRuntime::Options opts;
    opts.cpuBudgetBytes=layout.totalPayloadBytes;opts.gpuBudgetBytes=2u*1024u*1024u;
    opts.packGpuPageStreams=dqs;opts.prefetchRadiusPages=0;
    if(runtime.Initialize(device,path.wstring(),*loaded.pageLayout,ranges,opts,error))return false;
    opts.allowExtendedPageUpload=true;
    if(!runtime.Initialize(device,path.wstring(),*loaded.pageLayout,ranges,opts,error))return false;
    std::uint64_t frame=0;
    const auto await=[&](auto ready){
        for(unsigned i=0;i<2000;++i){runtime.Pump(++frame);if(ready())return true;std::this_thread::sleep_for(std::chrono::milliseconds(1));}
        return false;
    };
    if(!await([&](){return runtime.FallbackReady();})){
        std::cerr<<"fallback: "<<runtime.LastError()<<'\n';return false;
    }
    std::vector<BlackMeshResidentDrawBatch> plan;
    if(runtime.BuildResidentDrawPlan(fallback,++frame,plan)!=BlackMeshDrawPlanResult::unsupportedSkinning || !plan.empty())return false;
    if(runtime.BuildResidentDrawPlan(fallback,++frame,plan,true)!=BlackMeshDrawPlanResult::ready || plan.empty())return false;
    auto fine=UINT32_MAX;
    for(std::uint32_t id=0;id<layout.pages.size();++id)if(!layout.pages[id].pinned){fine=id;break;}
    if(fine==UINT32_MAX)return false;
    const auto cluster=layout.pageClusterIds[layout.pages[fine].firstClusterRef];
    if(runtime.BuildResidentDrawPlan(std::span(&cluster,1),++frame,plan,true)!=BlackMeshDrawPlanResult::missingResidency || !plan.empty())return false;
    const auto queued=runtime.RequestCluster(cluster,++frame,false);
    if(queued==BlackMeshVirtualGeometryRuntime::RequestResult::failed ||
       !await([&](){return runtime.IsClusterReady(cluster);}))return false;
    auto wanted=fallback;wanted.push_back(cluster);wanted.push_back(cluster);
    std::reverse(wanted.begin(),wanted.end());
    if(runtime.BuildResidentDrawPlan(wanted,++frame,plan,true)!=BlackMeshDrawPlanResult::ready)return false;
    std::size_t draws=0,vertices=0;
    for(const auto& batch:plan) {
        BlackMeshPagePayload page;
        if(!LoadBlackMeshPagePayload(mapped,*loaded.pageLayout,batch.pageId,page,error) ||
           !ExactBatchSkin(device,batch,page))return false;
        if(batch.arguments.size()!=batch.clusterIds.size())return false;
        for(std::size_t i=0;i<batch.clusterIds.size();++i) {
            const auto* draw=runtime.ClusterDraw(batch.clusterIds[i]);
            const auto& arg=batch.arguments[i];
            if(!draw || arg.indexCountPerInstance!=draw->indexCount || arg.firstIndex!=draw->firstIndex ||
               arg.vertexOffset!=draw->vertexOffset)return false;
        }
        draws+=batch.clusterIds.size();vertices+=page.geometry.vertices.size();
    }
    if(draws!=fallback.size()+1 || runtime.FailureCount()!=0)return false;
    std::cout<<"Streamed batch plan: "<<plan.size()<<" pages, "<<draws<<" unique draws, "
             <<vertices<<" vertices; both joint pairs read back exactly\n";
    // The four primary joints are identity. Animation comes exclusively
    // from the second four; truncation would leave the mesh in bind pose.
    std::vector<math::Mat4> palette(8,math::Identity());
    for(std::size_t i=4;i<8;++i) {
        palette[i].at(3,0)=float(i-3)*.2f;
        palette[i].at(3,1)=float(i-3)*.1f;
        if(!dqs){palette[i].at(0,0)=1.f+.05f*float(i-3);palette[i].at(1,1)=1.f+.1f*float(i-3);}
    }
    BlackMeshPageSkinDeformerV1 deformer(device);
    std::vector<std::unique_ptr<BlackMeshDeformedResidentBatch>> posed;
    const auto beforeDeform=device.LastSubmittedSerial();
    if(!runtime.BuildDeformedResidentDrawPlan(wanted,++frame,palette,deformer,posed,error)){
        std::cerr<<"DEFORM PLAN: "<<error<<'\n';return false;
    }
    const auto submissions=device.LastSubmittedSerial()-beforeDeform;
    // This fixture deliberately spans several source pages. Four page
    // dispatches may share one bounded command-list completion fence.
    if(plan.size()<2 || submissions!=(plan.size()+BlackMeshPageSkinDeformerV1::kPagesPerSubmissionV1-1)/BlackMeshPageSkinDeformerV1::kPagesPerSubmissionV1) {
        std::cerr<<"DEFORM BATCH SUBMISSIONS: "<<plan.size()<<" pages, "<<submissions
                 <<" submissions; expected "<<(plan.size()+BlackMeshPageSkinDeformerV1::kPagesPerSubmissionV1-1)/BlackMeshPageSkinDeformerV1::kPagesPerSubmissionV1<<'\n';return false;
    }
    std::cout<<"Page skin batch submission: "<<plan.size()<<" pages, "<<submissions<<" fences\n";
    std::size_t posedVertices=0;
    for(const auto& batch:posed) {
        BlackMeshPagePayload page;
        if(!LoadBlackMeshPagePayload(mapped,*loaded.pageLayout,batch->source.pageId,page,error) ||
           !VerifyPosedBatch(device,*batch,page,palette)) {
            std::cerr<<"DEFORM PARITY FAILED\n";return false;
        }
        posedVertices+=page.geometry.vertices.size();
    }
    if(posedVertices!=vertices || posed.size()!=plan.size())return false;
    // Opt-in, isolated CPU-wall-clock measurement of the same five resident
    // packed DQS pages using the single-page API versus the batched API.
    // No timing threshold: exact submissions and pose parity are the contracts.
    if(benchmark) {
        BlackMeshPageSkinDeformerV1 serialDeformer(device),batchDeformer(device);
        std::vector<std::unique_ptr<BlackMeshDeformedResidentBatch>> serialPose,batchPose;
        constexpr unsigned repeats=10,pairs=6;
        auto measure=[&](bool batched,unsigned count,double& ms){
            const auto before=device.LastSubmittedSerial();
            const auto start=std::chrono::steady_clock::now();
            for(unsigned i=0;i<count;++i) {
                if(batched) {
                    if(!batchDeformer.DeformMany(plan,palette,batchPose,error))return false;
                } else {
                    std::vector<std::unique_ptr<BlackMeshDeformedResidentBatch>> next;
                    next.reserve(plan.size());
                    for(const auto& page:plan) {
                        std::unique_ptr<BlackMeshDeformedResidentBatch> item;
                        if(!serialDeformer.Deform(page,palette,item,error))return false;
                        next.push_back(std::move(item));
                    }
                    serialPose=std::move(next);
                }
            }
            ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/count;
            return device.LastSubmittedSerial()-before==count*(batched?submissions:plan.size());
        };
        double unused=0;
        if(!measure(false,3,unused)||!measure(true,3,unused))return false;
        for(unsigned i=0;i<pairs;++i) {
            double serialMs=0,batchMs=0;
            if(i%2==0) {
                if(!measure(false,repeats,serialMs)||!measure(true,repeats,batchMs))return false;
            } else if(!measure(true,repeats,batchMs)||!measure(false,repeats,serialMs))return false;
            std::cout<<"PAGE_SKIN_AB pair="<<i<<" serial_ms="<<serialMs<<" batched_ms="<<batchMs
                     <<" pages="<<plan.size()<<" repetitions="<<repeats<<'\n';
        }
        for(const auto* outputs:{&serialPose,&batchPose}) {
            if(outputs->size()!=plan.size())return false;
            for(const auto& batch:*outputs) {
                BlackMeshPagePayload page;
                if(!LoadBlackMeshPagePayload(mapped,*loaded.pageLayout,batch->source.pageId,page,error)||
                   !VerifyPosedBatch(device,*batch,page,palette))return false;
            }
        }
        std::cout<<"PAGE_SKIN_AB verified all timed-path final poses and submission counts\n";
    }
    // A malformed page in the *second* chunk rejects the entire plan after
    // an already completed first chunk. The caller's old outputs stay alive.
    if(withTangents) {
        if(plan.size()<=BlackMeshPageSkinDeformerV1::kPagesPerSubmissionV1)return false;
        auto invalid=plan;
        ++invalid.back().streamBytes[0];
        std::vector<const BlackMeshDeformedResidentBatch*> retained;
        for(const auto& batch:posed)retained.push_back(batch.get());
        const auto beforeReject=device.LastSubmittedSerial();
        if(deformer.DeformMany(invalid,palette,posed,error)||
           error.find("Extended page stream extent mismatch")==std::string::npos||
           device.LastSubmittedSerial()-beforeReject!=1||posed.size()!=retained.size())return false;
        for(std::size_t i=0;i<posed.size();++i) {
            BlackMeshPagePayload page;
            if(posed[i].get()!=retained[i]||
               !LoadBlackMeshPagePayload(mapped,*loaded.pageLayout,posed[i]->source.pageId,page,error)||
               !VerifyPosedBatch(device,*posed[i],page,palette))return false;
        }
        auto movedPalette=palette;movedPalette[7].at(3,1)+=.35f;
        const auto beforeRetry=device.LastSubmittedSerial();
        if(!deformer.DeformMany(plan,movedPalette,posed,error)||
           device.LastSubmittedSerial()-beforeRetry!=submissions||posed.size()!=plan.size())return false;
        for(const auto& batch:posed) {
            BlackMeshPagePayload page;
            if(!LoadBlackMeshPagePayload(mapped,*loaded.pageLayout,batch->source.pageId,page,error)||
               !VerifyPosedBatch(device,*batch,page,movedPalette))return false;
        }
        std::cout<<"Page skin second-chunk rejection preserves every prior result; moved retry exact\n";
    }
    if(!withTangents) {
        std::uint64_t storage=0;
        for(const auto& batch:posed)storage+=batch->TangentStorageBytes();
        std::cout<<"Absent tangent page output: "<<posedVertices<<" vertices, "
                 <<posedVertices*sizeof(MeshTangent)<<" -> "<<storage<<" bytes; CPU parity PASS\n";
    }
    // Isolated same-page cache test: keep the first result alive and verify
    // both poses, then force an exact-size change and reuse the new set.
    if(withTangents) {
        BlackMeshPageSkinDeformerV1 scratchDeformer(device);
        BlackMeshPagePayload page;
        const auto& sourceBatch=plan.front();
        if(!LoadBlackMeshPagePayload(mapped,*loaded.pageLayout,sourceBatch.pageId,page,error))return false;
        std::unique_ptr<BlackMeshDeformedResidentBatch> first, second, larger, largerAgain;
        auto movedPalette=palette;
        movedPalette[7].at(3,1)+=.35f;
        auto biggerPalette=movedPalette;
        biggerPalette.push_back(math::Identity());
        if(!scratchDeformer.Deform(sourceBatch,palette,first,error)||
           scratchDeformer.ScratchDiagnostics().setsAllocated!=1||
           scratchDeformer.ScratchDiagnostics().successfulReuses!=0||
           !scratchDeformer.Deform(sourceBatch,movedPalette,second,error)||
           scratchDeformer.ScratchDiagnostics().setsAllocated!=1||
           scratchDeformer.ScratchDiagnostics().successfulReuses!=1||
           !VerifyPosedBatch(device,*first,page,palette)||
           !VerifyPosedBatch(device,*second,page,movedPalette)||
           !scratchDeformer.Deform(sourceBatch,biggerPalette,larger,error)||
           scratchDeformer.ScratchDiagnostics().setsAllocated!=2||
           !scratchDeformer.Deform(sourceBatch,biggerPalette,largerAgain,error)||
           scratchDeformer.ScratchDiagnostics().setsAllocated!=2||
           scratchDeformer.ScratchDiagnostics().successfulReuses!=2||
           !VerifyPosedBatch(device,*larger,page,biggerPalette)||
           !VerifyPosedBatch(device,*largerAgain,page,biggerPalette)||
           !VerifyPosedBatch(device,*first,page,palette)) {
            std::cerr<<"Page skin scratch reuse/resize or retained output failed: "<<error<<'\n';return false;
        }
        std::cout<<"Page skin scratch: 4 verified poses, 2 allocated sets, 2 reuses; 8 vs 16 scratch buffers, retained output PASS\n";
#ifdef _WIN32
        const auto* retained=largerAgain.get();
        if(!SetEnvironmentVariableA("BLACK_ENGINE_TEST_ORDERED_UPLOAD_FAIL","1"))return false;
        const bool accepted=scratchDeformer.Deform(sourceBatch,biggerPalette,largerAgain,error);
        const bool restored=SetEnvironmentVariableA("BLACK_ENGINE_TEST_ORDERED_UPLOAD_FAIL",nullptr)!=0;
        if(!restored||accepted||largerAgain.get()!=retained||
           error.find("Page skin scratch refresh failed")==std::string::npos||
           scratchDeformer.ScratchDiagnostics().setsAllocated!=2||
           scratchDeformer.ScratchDiagnostics().successfulReuses!=2||
           !VerifyPosedBatch(device,*largerAgain,page,biggerPalette)||
           !scratchDeformer.Deform(sourceBatch,biggerPalette,largerAgain,error)||
           scratchDeformer.ScratchDiagnostics().setsAllocated!=3||
           scratchDeformer.ScratchDiagnostics().successfulReuses!=2||
           !VerifyPosedBatch(device,*largerAgain,page,biggerPalette)) {
            std::cerr<<"Page skin scratch failure retirement or retry failed: "<<error<<'\n';return false;
        }
        std::cout<<"Page skin scratch rejection retires set and preserves output; fresh retry PASS\n";
#endif
    }
    auto* previous=posed.front().get();
    const std::array<math::Mat4,1> invalidPalette{math::Identity()};
    if(runtime.BuildDeformedResidentDrawPlan(wanted,++frame,invalidPalette,deformer,posed,error) ||
       posed.empty() || posed.front().get()!=previous)return false;
    std::cout<<"Animated batch plan: "<<posed.size()<<" pages, "<<posedVertices
             <<" vertices; secondary-only "<<(dqs?"DQS":inverseTranspose?"LBS inverse-transpose":"LBS")
             <<" motion matches CPU, bounds contain posed vertices\n";
    // Drop owned deformed buffers before retiring source pages.
    posed.clear();runtime.Stop();mapped.Close();return true;
}
}

int main(int argc,char** argv) {
    // CTest's default 1024-byte passing-output cap would truncate the
    // third independent mode's receipt. Keep all explicit proof markers.
    std::cout<<"CTEST_FULL_OUTPUT\n";
    const std::string_view mode=argc==1?"warp":argv[1];
    const bool benchmark=argc==3&&std::string_view(argv[2])=="--ab";
    if((argc>2&&!benchmark)||(mode!="warp"&&mode!="native-d3d12"&&mode!="native-vulkan"))return 2;
    const bool software=mode=="warp";
    DeviceDesc desc{};desc.gpuHint=software?"warp":"nvidia";
    std::string error;auto device=CreateDevice(mode=="native-vulkan"?Api::Vulkan:Api::Direct3D,desc,error);
    if(!device||(software?!device->IsVerifiedSoftwareAdapterV1():
       (device->IsVerifiedSoftwareAdapterV1()||device->AdapterName().find("NVIDIA")==std::string::npos))){
        std::cerr<<"FAIL: explicitly requested adapter required: "<<error<<'\n';return 1;
    }
    std::cout<<"Adapter: "<<device->AdapterName()<<" (software verified="<<(software?"yes":"no")<<")\n";
    BlackMeshPageLayout layout;
    layout.extendedSkinning=true;layout.dualQuaternionSkinning=true;
    layout.pages={{0,1,residentBytes,true},{1,1,residentBytes,false},{2,1,residentBytes,false}};
    layout.pageClusterIds={0,1,2};layout.clusterToPage={0,1,2};
    layout.clusterPayloadBytes.assign(3,residentBytes);layout.totalPayloadBytes=3*residentBytes;
    layout.pinnedPayloadBytes=residentBytes;
    const auto p0=MakePage(0),p1=MakePage(1),p2=MakePage(2);
    BlackMeshGpuPageCache cache;
    Check(!cache.Initialize(*device,layout,2*gpuBytes),"legacy cache rejects extended layout");
    Check(bool(cache.Initialize(*device,layout,2*gpuBytes,false,true)),"explicit extended cache initializes");
    auto invalid=p0;invalid.geometry.jointWeights1[0][0]=.5f;
    Check(!cache.UploadPage(invalid,1)&&cache.ResidentBytes()==0,"invalid combined weights refuse upload");
    invalid=p0;invalid.geometry.dualQuaternionSkinning=false;
    Check(!cache.UploadPage(invalid,1)&&cache.ResidentBytes()==0,"policy mismatch refuses upload");
    const auto before=device->LastSubmittedSerial();
    Check(cache.BeginUploadBatch(2)&&bool(cache.QueueUploadPage(p0,1))&&bool(cache.QueueUploadPage(p1,1))&&
          !cache.IsPageResident(0)&&!cache.IsPageResident(1)&&cache.ResidentBytes()==0&&
          device->LastSubmittedSerial()==before,"prepared uploads remain unpublished");
    Check(bool(cache.FinishUploadBatch())&&cache.WaitPageReady(0)&&cache.WaitPageReady(1)&&
          cache.ResidentBytes()==2*gpuBytes,"both eight-influence pages publish on fence");
    Check(ExactReadback(*device,cache.PageView(0),p0,false)&&ExactReadback(*device,cache.PageView(1),p1,false),
          "separate buffers: all ten streams byte exact");
    Check(bool(cache.UploadPage(p2,2))&&cache.WaitPageReady(2)&&!cache.IsPageResident(1)&&
          cache.IsPageResident(0)&&cache.ResidentBytes()==2*gpuBytes,"evict nonpinned while retaining pinned");
    Check(ExactReadback(*device,cache.PageView(2),p2,false),"replacement page all ten streams exact");
    Check(bool(cache.UploadPage(p1,3))&&cache.WaitPageReady(1)&&!cache.IsPageResident(2)&&
          ExactReadback(*device,cache.PageView(1),p1,false),"evicted page reload exact");
    cache.Reset();
    Check(bool(cache.Initialize(*device,layout,16384,true,true))&&bool(cache.UploadPage(p0,1))&&
          cache.WaitPageReady(0)&&ExactReadback(*device,cache.PageView(0),p0,true),
          "packed v2 ten aligned streams and zero padding exact");
    const auto packedBytes=cache.PageView(0).gpuBytes;
    cache.Reset();
    Check(bool(cache.Initialize(*device,layout,gpuBytes,true,true))&&bool(cache.UploadPage(p0,1))&&
          cache.WaitPageReady(0)&&ExactReadback(*device,cache.PageView(0),p0,false),
          "tight budget uses ten separate buffers, not lossy packed fallback");
    cache.Reset();
    Check(RunResidentBatches(*device,true,false,true,benchmark),"actual paged BSX to animated packed DQS plan");
    Check(RunResidentBatches(*device,false,true),"actual paged BSX to animated separate LBS inverse-transpose plan");
    Check(RunResidentBatches(*device,false,false),"actual paged BSX to animated separate LBS plan");
    Check(RunResidentBatches(*device,true,false,false),"actual paged BSX to animated packed DQS plan without tangents");
    Check(RunResidentBatches(*device,false,false,false),"actual paged BSX to animated separate LBS plan without tangents");
    if(failures)return 1;
    std::cout<<"PASS: "<<mode<<" eight-influence page upload, 10 streams; separate "<<gpuBytes
             <<" bytes, packed "<<packedBytes<<" bytes; fence, evict/reload, exact readback\n";
    return 0;
}
