// Software-only Direct3D12 WARP qualification; never select a physical adapter.
#include "black_mesh_gpu_page_cache.h"
#include <array>
#include <cstring>
#include <iostream>
#include <vector>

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
}

int main() {
    DeviceDesc desc{};desc.gpuHint="warp";
    std::string error;auto device=CreateDevice(Api::Direct3D,desc,error);
    if(!device || !device->IsVerifiedSoftwareAdapterV1()){
        std::cerr<<"FAIL: verified WARP adapter required: "<<error<<'\n';return 1;
    }
    std::cout<<"Adapter: "<<device->AdapterName()<<" (software verified=yes)\n";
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
    if(failures)return 1;
    std::cout<<"PASS: WARP eight-influence page upload, 10 streams; separate "<<gpuBytes
             <<" bytes, packed "<<packedBytes<<" bytes; fence, evict/reload, exact readback\n";
    return 0;
}
