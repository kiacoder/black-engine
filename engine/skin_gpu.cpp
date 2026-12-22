#include "skin_gpu.h"
#include "rhi/rhi_device.h"
#include "shaders/skin_gpu_sources.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <utility>

namespace black {
namespace {
using namespace rhi;
constexpr std::size_t kHeaderWords=4,kInputStride=18,kPaletteStride=12,kOutputStride=11;
constexpr std::uint32_t kSuccess=0x534b494eu,kThreads=64;
constexpr float kMaxMagnitude=1.0e8f;
using Words=std::vector<std::uint32_t>;

bool bounded(float value) {return std::isfinite(value)&&std::abs(value)<=kMaxMagnitude;}
std::uint32_t encode(float f){return std::bit_cast<std::uint32_t>(f);}
float decode(std::uint32_t u){return std::bit_cast<float>(u);}

bool Pack(const MeshData& mesh,std::span<const math::Mat4> palette,Words& vertices,Words& matrices) {
    const auto count=mesh.vertices.size();
    if(count==0u||count>kSkinGpuMaxVerticesV1||mesh.indices.empty()||
       mesh.indices.size()>6'000'000u||mesh.indices.size()%3u||
       palette.empty()||palette.size()>kSkinGpuMaxJointsV1||
       mesh.jointIndices.size()!=count||mesh.jointWeights.size()!=count||
       (!mesh.tangents.empty()&&mesh.normals.empty())||!ValidateMeshAttributeStreams(mesh))
        return false;
    for(const auto index:mesh.indices) if(index>=count) return false;
    vertices.resize(kHeaderWords+count*kInputStride);
    vertices[0]=static_cast<std::uint32_t>(count);
    vertices[1]=(mesh.normals.empty()?0u:1u)|(mesh.tangents.empty()?0u:2u);
    for(std::size_t i=0;i<count;++i) {
        auto* out=vertices.data()+kHeaderWords+i*kInputStride;
        for(std::size_t axis=0;axis<3;++axis) {
            if(!bounded(mesh.vertices[i].position[axis])||!std::isfinite(mesh.vertices[i].color[axis]))
                return false;
            out[axis]=encode(mesh.vertices[i].position[axis]);
            if(!mesh.normals.empty()) {
                const auto normal=mesh.normals[i][axis];
                if(!bounded(normal))return false;
                out[3+axis]=encode(normal);
            }
            if(!mesh.tangents.empty()) {
                const auto tangent=mesh.tangents[i][axis];
                if(!bounded(tangent))return false;
                out[6+axis]=encode(tangent);
            }
        }
        if(!mesh.tangents.empty()) {
            const auto sign=mesh.tangents[i][3];
            if(sign!=-1.f&&sign!=1.f)return false;
            out[9]=encode(sign);
        }
        for(std::size_t k=0;k<4;++k) {
            const auto joint=mesh.jointIndices[i][k];
            if(joint>=palette.size())return false;
            out[10+k]=joint;
            out[14+k]=encode(mesh.jointWeights[i][k]);
        }
    }
    matrices.reserve(palette.size()*kPaletteStride);
    for(const auto& joint:palette) {
        if(joint.at(0,3)!=0.f||joint.at(1,3)!=0.f||joint.at(2,3)!=0.f||joint.at(3,3)!=1.f)
            return false;
        for(int row=0;row<4;++row) for(int axis=0;axis<3;++axis) {
            const auto value=joint.at(row,axis);
            if(!bounded(value))return false;
            matrices.push_back(encode(value));
        }
    }
    return true;
}

}

struct SkinGpuDeformerV1::State {
    explicit State(IDevice& owner) noexcept:device(owner){}
    IDevice& device;
    ShaderHandle shader{};
    ComputePipelineHandle pipeline{};
    BufferHandle input{},palette{},output{},readback{};
    std::size_t vertexBytes=0,jointBytes=0,resultBytes=0;
    bool unusable=false;
    void ClearBuffers() {
        for(auto* handle:{&input,&palette,&output,&readback}) {
            if(*handle)device.Destroy(*handle);
            *handle={};
        }
        vertexBytes=jointBytes=resultBytes=0;
    }
    ~State() {
        ClearBuffers();
        if(pipeline)device.Destroy(pipeline);
        if(shader)device.Destroy(shader);
    }
};

SkinGpuDeformerV1::SkinGpuDeformerV1(rhi::IDevice& device) noexcept:device_(device){}
SkinGpuDeformerV1::~SkinGpuDeformerV1()=default;

bool SkinGpuDeformerV1::Deform(const MeshData& bindMesh,
    std::span<const math::Mat4> palette,MeshData& output,std::string& error) {
    auto& device=device_;
    auto fail=[&](const char* reason,bool backend=false) {
        error=reason;
        if(backend&&!device.LastError().empty()) error+=": "+device.LastError();
        return false;
    };
    try {
        const auto api=device.Api();
        const bool d3d12=api==rhi::Api::Direct3D&&device.BackendName()=="Direct3D 12";
        if((!d3d12&&api!=rhi::Api::Vulkan)||!device.SupportsCompute()||!device.SupportsCompletionWait())
            return fail("GPU skinning requires D3D12/Vulkan compute");
        Words vertexWords,jointWords;
        if(!Pack(bindMesh,palette,vertexWords,jointWords))
            return fail("Invalid or oversized GPU skinning input");
        if(!state_)state_=std::make_unique<State>(device);
        auto& res=*state_;
        if(res.unusable)return fail("GPU skin context previously failed dispatch setup");
        if(!res.shader) {
            const bool vulkan=api==rhi::Api::Vulkan;
            const auto* source=vulkan?skin_gpu::shaders::kSkinGpuGlsl:skin_gpu::shaders::kSkinGpuHlsl;
            res.shader=device.CreateShader(ShaderStage::Compute,source,std::strlen(source),"main",
                                           vulkan?"comp":"cs_5_0");
            if(!res.shader)return fail("GPU skin shader creation failed",true);
        }
        if(!res.pipeline) {
            constexpr ComputeStorageBindingDesc bindings[]={
                {0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},
                {2,StorageBufferAccess::ReadWrite}};
            res.pipeline=device.CreateComputePipeline({res.shader,bindings,3});
            if(!res.pipeline)return fail("GPU skin pipeline creation failed",true);
        }
        const auto u=[](BufferUsage flags){return static_cast<std::uint16_t>(flags);};
        const auto buffer=[&](std::uint64_t size,std::uint16_t usage,MemoryResidency residency,
                              const void* initial=nullptr) {
            BufferDesc b{};b.sizeBytes=size;b.usage=usage;b.residency=residency;b.initialData=initial;
            return device.CreateBuffer(b);
        };
        const auto vertexBytes=vertexWords.size()*sizeof(std::uint32_t),
            jointBytes=jointWords.size()*sizeof(std::uint32_t),
            resultBytes=bindMesh.vertices.size()*kOutputStride*sizeof(std::uint32_t);
        const auto storageRead=static_cast<std::uint16_t>(u(BufferUsage::StorageReadOnly)|u(BufferUsage::CopyDestination));
        const auto storageWrite=static_cast<std::uint16_t>(u(BufferUsage::Storage)|u(BufferUsage::CopySource));
        if(res.vertexBytes==vertexBytes&&res.jointBytes==jointBytes&&res.resultBytes==resultBytes&&
           device.SupportsOrderedBufferUpdatesV1()) {
            const IDevice::OrderedBufferUpdateV1 updates[]={
                {res.input,0,vertexWords.data(),vertexBytes},
                {res.palette,0,jointWords.data(),jointBytes}};
            if(!device.QueueOrderedBufferUpdatesV1(updates,2)) {
                res.unusable=true;
                return fail("GPU skin buffer refresh failed",true);
            }
        } else {
            res.ClearBuffers();
            res.input=buffer(vertexBytes,storageRead,MemoryResidency::DeviceLocal,vertexWords.data());
            res.palette=buffer(jointBytes,storageRead,MemoryResidency::DeviceLocal,jointWords.data());
            res.output=buffer(resultBytes,storageWrite,MemoryResidency::DeviceLocal);
            res.readback=buffer(resultBytes,u(BufferUsage::CopyDestination),MemoryResidency::Readback);
            if(!res.input||!res.palette||!res.output||!res.readback) {
                res.ClearBuffers();
                return fail("GPU skin buffer allocation failed",true);
            }
            res.vertexBytes=vertexBytes;res.jointBytes=jointBytes;res.resultBytes=resultBytes;
        }
        const auto cmd=device.BeginCommandList();
        if(!cmd){
            res.unusable=true;
            return fail("GPU skin command list unavailable",true);
        }
        const auto groups=(static_cast<std::uint32_t>(bindMesh.vertices.size())+kThreads-1u)/kThreads;
        const bool recorded=device.TransitionBuffer(cmd,res.input,BufferState::StorageRead)&&
            device.TransitionBuffer(cmd,res.palette,BufferState::StorageRead)&&
            device.TransitionBuffer(cmd,res.output,BufferState::StorageReadWrite)&&
            device.BindComputePipeline(cmd,res.pipeline)&&
            device.BindStorageBuffer(cmd,0,res.input,0,vertexBytes)&&
            device.BindStorageBuffer(cmd,1,res.palette,0,jointBytes)&&
            device.BindStorageBuffer(cmd,2,res.output,0,resultBytes)&&
            device.Dispatch(cmd,groups,1,1)&&
            // Prepare input buffers for the next ordered upload without changing
            // readback order or relying on implicit native state decay.
            device.TransitionBuffer(cmd,res.input,BufferState::Undefined)&&
            device.TransitionBuffer(cmd,res.palette,BufferState::Undefined)&&
            device.TransitionBuffer(cmd,res.output,BufferState::CopySource)&&
            device.TransitionBuffer(cmd,res.readback,BufferState::CopyDestination)&&
            device.CopyBuffer(cmd,res.output,0,res.readback,0,resultBytes)&&
            device.TransitionBuffer(cmd,res.readback,BufferState::HostRead);
        device.EndCommandList(cmd);
        if(!recorded){
            res.unusable=true;
            return fail("GPU skin dispatch recording failed",true);
        }
        const auto fence=device.Submit(cmd);
        if(!fence||!device.WaitForValue(fence)){
            res.unusable=true;
            return fail("GPU skin dispatch did not complete",true);
        }
        Words words(resultBytes/sizeof(std::uint32_t));
        if(!device.ReadBuffer(res.readback,0,words.data(),resultBytes))
            return fail("GPU skin readback failed",true);
        MeshData result=bindMesh;
        for(std::size_t i=0;i<result.vertices.size();++i) {
            const auto* data=words.data()+i*kOutputStride;
            if(data[0]!=kSuccess)return fail("GPU skin rejected a degenerate or ill-conditioned transform");
            for(std::size_t axis=0;axis<3;++axis) {
                auto p=decode(data[1+axis]);
                if(!std::isfinite(p))return fail("Non-finite GPU skin position");
                result.vertices[i].position[axis]=p;
                if(!result.normals.empty()) result.normals[i][axis]=decode(data[4+axis]);
                if(!result.tangents.empty()) result.tangents[i][axis]=decode(data[7+axis]);
            }
            if(!result.tangents.empty()) {
                const auto sign=decode(data[10]);
                if(sign!=-1.f&&sign!=1.f)return fail("Invalid GPU skin tangent handedness");
                result.tangents[i][3]=sign;
            }
        }
        result.jointIndices.clear();
        result.jointWeights.clear();
        if(!ValidateMeshAttributeStreams(result))return fail("Invalid GPU skin readback streams");
        output=std::move(result);
        error.clear();
        return true;
    } catch(const std::exception&) {
        return fail("GPU skinning allocation or backend exception");
    }
}

bool DeformSkinMeshGpuWorldV1(rhi::IDevice& device,const MeshData& bindMesh,
    std::span<const math::Mat4> palette,MeshData& output,std::string& error) {
    SkinGpuDeformerV1 deformer(device);
    return deformer.Deform(bindMesh,palette,output,error);
}
}
