#include "black_mesh_page_skin.h"
#include "skin_scene_gpu.h"
#include "shaders/black_mesh_page_skin_pack_sources.h"
#include <algorithm>
#include <cstring>

namespace black::mesh {
using namespace rhi;
namespace {
std::uint16_t Usage(BufferUsage x){return static_cast<std::uint16_t>(x);}
BufferHandle Create(IDevice& dev,std::uint64_t size,std::uint16_t usage,
                    const void* initial=nullptr,MemoryResidency residency=MemoryResidency::DeviceLocal) {
    BufferDesc d{};d.sizeBytes=size;d.usage=usage;d.initialData=initial;d.residency=residency;
    return dev.CreateBuffer(d);
}
struct Temporary {
    IDevice& dev;
    std::array<BufferHandle,4> handles{};
    void Reset(){for(auto& h:handles){if(h)dev.Destroy(h);h={};}}
    ~Temporary(){Reset();}
};
}

BlackMeshDeformedResidentBatch::~BlackMeshDeformedResidentBatch() {
    if(device_) {
        for(auto h:{vertices,normals,tangents,unusedTangentUav,arguments})if(h)device_->Destroy(h);
        if(ownsTexcoords&&texcoords)device_->Destroy(texcoords);
    }
}
bool BlackMeshDeformedResidentBatch::RecordDraws(CommandListHandle cmd,bool materialStreams) const {
    if(!device_||!vertices||!source.indices||!arguments||source.arguments.empty())return false;
    auto& d=*device_;
    if(d.SupportsVertexIndexBufferRangesV1()) {
        if(!d.BindVertexBufferRangeV1(cmd,vertices,0,vertexBytes,sizeof(MeshVertex)))return false;
    } else d.BindVertexBuffer(cmd,vertices,sizeof(MeshVertex));
    if(source.packedBuffer) {
        const auto& range=source.packedLayoutV2.streams[1];
        if(!d.BindIndexBufferRangeV1(cmd,source.packedBuffer,range.offset,range.bytes))return false;
    } else d.BindIndexBuffer(cmd,source.indices);
    if(materialStreams) {
        if(!normals||!texcoords||!d.BindNormalBuffer(cmd,normals,sizeof(MeshNormal))||
           !d.BindTexcoordBufferV1(cmd,texcoords,sizeof(MeshTexcoord)))return false;
        if(source.tangents && (!tangents||!d.BindTangentBufferV1(cmd,tangents,sizeof(MeshTangent))))return false;
    }
    return d.DrawIndexedIndirect(cmd,arguments,0,static_cast<std::uint32_t>(source.arguments.size()),
                                sizeof(DrawIndexedIndirectArgs));
}

struct BlackMeshPageSkinDeformerV1::State {
    IDevice& dev;
    skin_scene_gpu::Pipeline deformation;
    ShaderHandle packShader{};
    ComputePipelineHandle packPipe{};
    // One exact-size scratch set; only a completed, verified dispatch
    // returns its buffers here. Draw results retain independent ownership.
    Temporary scratch;
    std::uint64_t packedBytes=0,paletteBytes=0,statusBytes=0;
    explicit State(IDevice& d):dev(d),deformation(d),scratch{d}{}
    ~State(){if(packPipe)dev.Destroy(packPipe);if(packShader)dev.Destroy(packShader);}
    bool Create(std::string& error) {
        if(!deformation.Create(error))return false;
        const bool vk=dev.Api()==Api::Vulkan;
        const char* text=vk?shaders::kPageSkinPackGlsl:shaders::kPageSkinPackHlsl;
        packShader=dev.CreateShader(ShaderStage::Compute,text,std::strlen(text),"main",vk?"comp":"cs_5_0");
        constexpr ComputeStorageBindingDesc bindings[]={
            {0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},
            {2,StorageBufferAccess::ReadOnly},{3,StorageBufferAccess::ReadOnly},
            {4,StorageBufferAccess::ReadOnly},{5,StorageBufferAccess::ReadOnly},
            {6,StorageBufferAccess::ReadOnly},{7,StorageBufferAccess::ReadOnly},
            {8,StorageBufferAccess::ReadWrite}};
        if(packShader)packPipe=dev.CreateComputePipeline({packShader,bindings,9});
        if(!packPipe){error="Page skin pack pipeline: "+dev.LastError();return false;}
        return true;
    }
};
BlackMeshPageSkinDeformerV1::BlackMeshPageSkinDeformerV1(IDevice& d) noexcept:device_(d){}
BlackMeshPageSkinDeformerV1::~BlackMeshPageSkinDeformerV1()=default;

bool BlackMeshPageSkinDeformerV1::Deform(const BlackMeshResidentDrawBatch& batch,
    std::span<const math::Mat4> palette,std::unique_ptr<BlackMeshDeformedResidentBatch>& output,std::string& error) {
    const auto fail=[&](const char* msg){error=msg;return false;};
    if(!batch.extendedSkinning||!batch.vertices||!batch.indices||!batch.normals||
       !batch.jointIndices||!batch.jointWeights||!batch.jointIndices1||!batch.jointWeights1||
       batch.arguments.empty()||batch.arguments.size()>UINT32_MAX||
       palette.empty()||palette.size()>kSkinGpuMaxJointsV1||
       (batch.dualQuaternionSkinning&&palette.size()>kRigidDqsMaxJointsV1)||
       (batch.dualQuaternionSkinning&&batch.jointInverseTransposeNormals))
        return fail("Invalid or unsupported extended page skin binding");
    const auto count=batch.streamBytes[0]/sizeof(MeshVertex);
    if(!count||count>kSkinGpuMaxVerticesV1||batch.streamBytes[0]!=count*sizeof(MeshVertex)||
       batch.streamBytes[2]!=count*sizeof(MeshNormal)||
       (batch.tangents?batch.streamBytes[3]!=count*sizeof(MeshTangent):batch.streamBytes[3]!=0)||
       batch.streamBytes[5]!=count*sizeof(MeshJointIndices)||batch.streamBytes[6]!=count*sizeof(MeshJointWeights)||
       batch.streamBytes[8]!=count*sizeof(MeshJointIndices)||batch.streamBytes[9]!=count*sizeof(MeshJointWeights)||
       (batch.texcoords0?batch.streamBytes[4]!=count*sizeof(MeshTexcoord):batch.streamBytes[4]!=0))
        return fail("Extended page stream extent mismatch");
    if(batch.packedBuffer) {
        for(std::size_t i=0;i<batch.streamBytes.size();++i) {
            const auto& r=batch.packedLayoutV2.streams[i];
            if(r.bytes!=batch.streamBytes[i]||r.offset>batch.packedLayoutV2.bytes||
               r.bytes>batch.packedLayoutV2.bytes-r.offset)return fail("Extended page packed range mismatch");
        }
    }
    for(const auto& a:batch.arguments) {
        if(a.instanceCount!=1u||a.firstInstance!=0u||!a.indexCountPerInstance||
           a.firstIndex>batch.streamBytes[1]/4u||
           a.indexCountPerInstance>batch.streamBytes[1]/4u-a.firstIndex||
           a.vertexOffset<0||static_cast<std::uint64_t>(a.vertexOffset)>=count)
            return fail("Invalid extended page draw argument");
    }
    try {
        skin_scene_gpu::Bounds base;
        for(std::size_t k=0;k<3;++k) {
            if(!skin_scene_gpu::bounded(batch.bindMin[k])||!skin_scene_gpu::bounded(batch.bindMax[k])||
               batch.bindMin[k]>batch.bindMax[k])return fail("Invalid page bind bounds");
            base.lo[k]=batch.bindMin[k];base.hi[k]=batch.bindMax[k];
        }
        skin_scene_gpu::Prepared prepared;
        if(!skin_scene_gpu::PrepareSkinPaletteV1(base,{},batch.dualQuaternionSkinning,palette.size(),
                                               palette,{},prepared,error))return false;
        if(!state_) {
            auto next=std::make_unique<State>(device_);
            if(!next->Create(error))return false;
            state_=std::move(next);
        }
        const auto read=Usage(BufferUsage::StorageReadOnly)|Usage(BufferUsage::CopyDestination);
        const auto write=Usage(BufferUsage::Storage)|Usage(BufferUsage::Vertex)|Usage(BufferUsage::CopySource);
        auto next=std::make_unique<BlackMeshDeformedResidentBatch>(device_);
        next->source=batch;
        next->vertexBytes=count*sizeof(MeshVertex);next->normalBytes=count*sizeof(MeshNormal);
        next->tangentBytes=batch.tangents?count*sizeof(MeshTangent):0u;
        for(std::size_t k=0;k<3;++k){next->posedMin[k]=static_cast<float>(prepared.bounds.lo[k]);next->posedMax[k]=static_cast<float>(prepared.bounds.hi[k]);}
        const auto statusBytes=count*4u;
        const std::uint32_t flags=1u|(batch.tangents?2u:0u)|(batch.jointInverseTransposeNormals?8u:0u)|
                                  (batch.dualQuaternionSkinning?16u:0u);
        const std::array<std::uint32_t,4> meta{static_cast<std::uint32_t>(count),flags,static_cast<std::uint32_t>(palette.size()),0u};
        // The serialized count is uint64_t while vector::size_type is
        // 32-bit on WASM. Keep both buffer byte extents explicitly 64-bit.
        const std::uint64_t packedBytes=(4u+count*29u)*4u;
        const std::uint64_t paletteBytes=static_cast<std::uint64_t>(prepared.palette.size())*4u;
        Temporary temp{device_};
        auto& m=temp.handles[0];auto& packed=temp.handles[1];auto& p=temp.handles[2];auto& status=temp.handles[3];
        auto& cached=state_->scratch;
        const bool reuse=cached.handles[0]&&state_->packedBytes==packedBytes&&
            state_->paletteBytes==paletteBytes&&state_->statusBytes==statusBytes;
        if(reuse) {
            // Transfer ownership for this invocation. Any failure retires the
            // entire set rather than caching resources with uncertain state.
            temp.handles.swap(cached.handles);
        } else {
            cached.Reset();
            m=Create(device_,sizeof(meta),read,meta.data());
            packed=Create(device_,packedBytes,Usage(BufferUsage::Storage)|Usage(BufferUsage::StorageReadOnly));
            p=Create(device_,paletteBytes,read,prepared.palette.data());
            status=Create(device_,statusBytes,Usage(BufferUsage::CopyDestination),nullptr,MemoryResidency::Readback);
            if(!m||!packed||!p||!status)return fail("Page skin scratch allocation failed");
            ++scratchDiagnostics_.setsAllocated;
        }
        next->vertices=Create(device_,next->vertexBytes+statusBytes,write);
        next->normals=Create(device_,next->normalBytes,write);
        if(next->tangentBytes)next->tangents=Create(device_,next->tangentBytes,write);
        else next->unusedTangentUav=Create(device_,sizeof(MeshTangent),Usage(BufferUsage::Storage));
        const auto tangentOutput=next->tangents?next->tangents:next->unusedTangentUav;
        next->arguments=Create(device_,batch.arguments.size()*sizeof(DrawIndexedIndirectArgs),
            Usage(BufferUsage::IndirectArgs)|Usage(BufferUsage::CopyDestination),batch.arguments.data());
        if(batch.texcoords0) {
            next->texcoords=Create(device_,batch.streamBytes[4],Usage(BufferUsage::Vertex)|Usage(BufferUsage::CopyDestination));
            next->ownsTexcoords=true;
        } else next->texcoords=batch.texcoords0;
        if(!m||!packed||!p||!status||!next->vertices||!next->normals||!tangentOutput||!next->arguments||
           (batch.texcoords0&&!next->texcoords))return fail("Page skin buffer allocation failed");
        if(reuse) {
            const IDevice::OrderedBufferUpdateV1 updates[]={
                {m,0,meta.data(),sizeof(meta)},{p,0,prepared.palette.data(),paletteBytes}};
            if(!device_.QueueOrderedBufferUpdatesV1(updates,2))
                return fail("Page skin scratch refresh failed");
        }
        const auto cmd=device_.BeginCommandList();
        if(!cmd)return fail("Page skin command list unavailable");
        const std::array<BufferHandle,7> buffers{batch.vertices,batch.normals,
            batch.tangents?batch.tangents:batch.normals,batch.jointIndices,batch.jointWeights,batch.jointIndices1,batch.jointWeights1};
        const std::array<std::size_t,7> slots{0,2,batch.tangents?3u:2u,5,6,8,9};
        bool ok=device_.BindComputePipeline(cmd,state_->packPipe);
        for(std::size_t i=0;ok&&i<buffers.size();++i) {
            const auto slot=slots[i];
            const auto off=batch.packedBuffer?batch.packedLayoutV2.streams[slot].offset:0;
            ok=device_.TransitionBuffer(cmd,buffers[i],BufferState::StorageRead)&&
                device_.BindStorageBuffer(cmd,static_cast<std::uint32_t>(i),buffers[i],off,batch.streamBytes[slot]);
        }
        ok=ok&&device_.TransitionBuffer(cmd,m,BufferState::StorageRead)&&device_.BindStorageBuffer(cmd,7,m,0,sizeof(meta))&&
            device_.TransitionBuffer(cmd,packed,BufferState::StorageReadWrite)&&
            device_.BindStorageBuffer(cmd,8,packed,0,packedBytes)&&
            device_.Dispatch(cmd,static_cast<std::uint32_t>((count+63)/64),1,1);
        ok=ok&&device_.BindComputePipeline(cmd,state_->deformation.pipe)&&
            device_.TransitionBuffer(cmd,packed,BufferState::StorageRead)&&
            device_.TransitionBuffer(cmd,p,BufferState::StorageRead)&&
            device_.TransitionBuffer(cmd,next->vertices,BufferState::StorageReadWrite)&&
            device_.TransitionBuffer(cmd,next->normals,BufferState::StorageReadWrite)&&
            device_.TransitionBuffer(cmd,tangentOutput,BufferState::StorageReadWrite)&&
            device_.BindStorageBuffer(cmd,0,packed,0,packedBytes)&&
            device_.BindStorageBuffer(cmd,1,p,0,paletteBytes)&&
            device_.BindStorageBuffer(cmd,2,next->vertices,0,next->vertexBytes+statusBytes)&&
            device_.BindStorageBuffer(cmd,3,next->normals,0,next->normalBytes)&&
            device_.BindStorageBuffer(cmd,4,tangentOutput,0,next->TangentStorageBytes())&&
            device_.Dispatch(cmd,static_cast<std::uint32_t>((count+63)/64),1,1)&&
            device_.TransitionBuffer(cmd,next->vertices,BufferState::CopySource)&&
            device_.TransitionBuffer(cmd,status,BufferState::CopyDestination)&&
            device_.CopyBuffer(cmd,next->vertices,next->vertexBytes,status,0,statusBytes)&&
            device_.TransitionBuffer(cmd,status,BufferState::HostRead);
        if(ok&&next->ownsTexcoords)ok=device_.TransitionBuffer(cmd,batch.texcoords0,BufferState::CopySource)&&
            device_.TransitionBuffer(cmd,next->texcoords,BufferState::CopyDestination)&&
            device_.CopyBuffer(cmd,batch.texcoords0,batch.packedBuffer?batch.packedLayoutV2.streams[4].offset:0,next->texcoords,0,batch.streamBytes[4]);
        ok=ok&&device_.TransitionBuffer(cmd,next->vertices,BufferState::VertexRead)&&
            device_.TransitionBuffer(cmd,next->normals,BufferState::VertexRead)&&
            (!next->tangents||device_.TransitionBuffer(cmd,next->tangents,BufferState::VertexRead))&&
            device_.TransitionBuffer(cmd,batch.indices,BufferState::IndexRead)&&
            device_.TransitionBuffer(cmd,next->arguments,BufferState::IndirectArgument);
        if(ok&&next->texcoords)ok=device_.TransitionBuffer(cmd,next->texcoords,BufferState::VertexRead);
        // Ordered uploads on the next invocation require these destinations
        // to finish in Undefined/COMMON. Packed/status have explicit next-use
        // transitions and are reused only after the completed fence.
        ok=ok&&device_.TransitionBuffer(cmd,m,BufferState::Undefined)&&
            device_.TransitionBuffer(cmd,p,BufferState::Undefined);
        if(!ok){device_.AbortCommandList(cmd);error="Page skin recording: "+device_.LastError();return false;}
        device_.EndCommandList(cmd);
        const auto serial=device_.Submit(cmd);
        if(!serial||!device_.WaitForValue(serial))return fail("Page skin submission/fence failed");
        skin_scene_gpu::Words words(count);
        if(!device_.ReadBuffer(status,0,words.data(),statusBytes)||
           !std::all_of(words.begin(),words.end(),[](auto v){return v==skin_scene_gpu::kSuccess;}))
            return fail("Page skin invalid pose, palette index or conservative bound");
        cached.handles.swap(temp.handles);
        state_->packedBytes=packedBytes;state_->paletteBytes=paletteBytes;state_->statusBytes=statusBytes;
        if(reuse)++scratchDiagnostics_.successfulReuses;
        output=std::move(next);error.clear();return true;
    } catch(const std::bad_alloc&) {return fail("Page skin allocation failed");}
}
}
