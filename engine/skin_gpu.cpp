#include "skin_gpu.h"
#include "rhi/rhi_device.h"
#include "shaders/skin_gpu_sources.h"
#include "shaders/skin_preview_graphics_sources.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <utility>

namespace black {
namespace {
using namespace rhi;
constexpr std::size_t kHeaderWords=4,kInputStride4=18,kInputStride8=26,kPaletteStride=12,kOutputStride=11;
constexpr std::uint32_t kSuccess=0x534b494eu,kThreads=64;
constexpr float kMaxMagnitude=1.0e8f;
using Words=std::vector<std::uint32_t>;

bool bounded(float value) {return std::isfinite(value)&&std::abs(value)<=kMaxMagnitude;}
std::uint32_t encode(float f){return std::bit_cast<std::uint32_t>(f);}
float decode(std::uint32_t u){return std::bit_cast<float>(u);}

bool PackPalette(std::span<const math::Mat4> palette,Words& matrices,bool dqs);
bool PackMorphDeltas(Words& words,const MeshData& mesh,std::span<const SkinGpuMorphTargetViewV1> targets);

bool Pack(const MeshData& mesh,std::span<const math::Mat4> palette,Words& vertices,Words& matrices) {
    const auto count=mesh.vertices.size();
    if(count==0u||count>kSkinGpuMaxVerticesV1||mesh.indices.empty()||
       mesh.indices.size()>6'000'000u||mesh.indices.size()%3u||
       palette.empty()||palette.size()>kSkinGpuMaxJointsV1||
       mesh.jointIndices.size()!=count||mesh.jointWeights.size()!=count||
       (!mesh.tangents.empty()&&mesh.normals.empty())||!ValidateMeshAttributeStreams(mesh))
        return false;
    for(const auto index:mesh.indices) if(index>=count) return false;
    const bool extended=!mesh.jointIndices1.empty();
    const auto stride=extended?kInputStride8:kInputStride4;
    vertices.resize(kHeaderWords+count*stride);
    vertices[0]=static_cast<std::uint32_t>(count);
    vertices[2]=0u; // diagnostic output mode
    vertices[3]=0u;
    vertices[1]=(mesh.normals.empty()?0u:1u)|(mesh.tangents.empty()?0u:2u)|(extended?4u:0u)|(mesh.jointInverseTransposeNormals?8u:0u)|(mesh.dualQuaternionSkinning?16u:0u);
    for(std::size_t i=0;i<count;++i) {
        auto* out=vertices.data()+kHeaderWords+i*stride;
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
            if(extended) {
                const auto secondJoint=mesh.jointIndices1[i][k];
                if(secondJoint>=palette.size())return false;
                out[18+k]=secondJoint;
                out[22+k]=encode(mesh.jointWeights1[i][k]);
            }
        }
    }
    return PackPalette(palette,matrices,mesh.dualQuaternionSkinning);
}

bool PackPalette(std::span<const math::Mat4> palette,Words& matrices,bool dqs) {
    if(palette.empty()||palette.size()>kSkinGpuMaxJointsV1||(dqs&&palette.size()>kRigidDqsMaxJointsV1))return false;
    matrices.clear();
    matrices.reserve(palette.size()*kPaletteStride);
    for(const auto& joint:palette) {
        if(dqs) {
            std::array<float,8> q{};
            if(!RigidDualQuaternionV1(joint,q))return false;
            for(float value:q){if(!bounded(value))return false;matrices.push_back(encode(value));}
            matrices.insert(matrices.end(),4u,0u);
            continue;
        }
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
    return Deform(bindMesh,palette,{},{},output,error);
}
bool SkinGpuDeformerV1::Deform(const MeshData& bindMesh,
    std::span<const math::Mat4> palette,std::span<const SkinGpuMorphTargetViewV1> targets,
    std::span<const float> weights,MeshData& output,std::string& error) {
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
        if(!Pack(bindMesh,palette,vertexWords,jointWords)||targets.size()!=weights.size()||
           !PackMorphDeltas(vertexWords,bindMesh,targets))
            return fail("Invalid or oversized GPU skinning input");
        vertexWords[2]=static_cast<std::uint32_t>(palette.size())<<1u;
        for(float weight:weights) {
            if(!bounded(weight))return fail("Invalid GPU morph weight");
            jointWords.push_back(encode(weight));
        }
        if(bindMesh.dualQuaternionSkinning&&!AppendDqsHemisphereMaskV1(jointWords,palette.size()))return fail("DQS hemisphere mask budget exceeded");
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
                // Native D3D12/Vulkan roll back a rejected ordered batch
                // before any dispatch recording. Retain the idle resources
                // so the next call can retry. Later encoder/submit failures
                // remain sticky because completion/state is uncertain.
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
        result.jointInverseTransposeNormals=false;
        result.dualQuaternionSkinning=false;
        result.jointIndices.clear();
        result.jointWeights.clear();
        result.jointIndices1.clear();
        result.jointWeights1.clear();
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

namespace {
constexpr std::size_t kResidentStride=6*sizeof(std::uint32_t);
static_assert(sizeof(MeshVertex)==kResidentStride);
constexpr std::size_t kMaxResidentMeshes=256;
constexpr std::size_t kMaxResidentTotalVertices=1'048'576;
constexpr std::size_t kMaxResidentTotalIndices=6'000'000;
constexpr std::size_t kMaxResidentTotalPaletteMatrices=262'144;
constexpr std::size_t kMaxResidentMorphTargets=64;
constexpr std::size_t kMaxResidentTotalMorphWords=24'000'000; // dense packed deltas <=96 MB
constexpr std::size_t kMorphDeltaWords=9;
bool PackMorphDeltas(Words& words,const MeshData& mesh,
                    std::span<const SkinGpuMorphTargetViewV1> targets) {
    const auto n=mesh.vertices.size();
    if(targets.size()>kMaxResidentMorphTargets||
        n>kSkinGpuMaxVerticesV1||targets.size()*n*kMorphDeltaWords>kMaxResidentTotalMorphWords)
        return false;
    words.reserve(words.size()+targets.size()*n*kMorphDeltaWords);
    for(const auto& target:targets) {
        if(target.position.empty()&&target.normal.empty()&&target.tangent.empty())return false;
        if((!target.normal.empty()&&mesh.normals.empty())||(!target.tangent.empty()&&mesh.tangents.empty()))return false;
        for(auto stream:{target.position,target.normal,target.tangent})
            if(!stream.empty()&&stream.size()!=n)return false;
        // Target-major packed 3x float3, including explicit zero absent streams.
        for(std::size_t v=0;v<n;++v)for(auto stream:{target.position,target.normal,target.tangent})
            for(std::size_t axis=0;axis<3;++axis) {
                const auto f=stream.empty()?0.f:stream[v][axis];
                if(!bounded(f))return false;
                words.push_back(encode(f));
            }
    }
    words[3]=static_cast<std::uint32_t>(targets.size());
    return true;
}
std::uint16_t Usage(BufferUsage flags) {return static_cast<std::uint16_t>(flags);}
struct ResidentMesh {
    BufferHandle bind{},palette{},vertex{},index{},statusReadback{};
    std::size_t vertices=0,joints=0,indices=0,targets=0,morphWords=0,bindBytes=0,paletteBytes=0;
    std::size_t vertexBytes=0,statusBytes=0;
    bool dqs=false;
    void Destroy(IDevice& device) {
        for(auto handle:{bind,palette,vertex,index,statusReadback})if(handle)device.Destroy(handle);
        *this={};
    }
};
}
struct SkinGpuResidentRendererV1::State {
    std::unique_ptr<IDevice> device;
    SwapChainHandle swap{};
    TextureHandle depth{};
    ShaderHandle cs{},vs{},ps{};
    ComputePipelineHandle compute{};
    PipelineHandle graphics{};
    std::vector<ResidentMesh> meshes;
    unsigned width=0,height=0;
    std::size_t totalVertices=0,totalIndices=0,totalJoints=0,totalMorphWords=0;
    std::uint64_t lastFence=0;
    bool unusable=false;
    ~State() {
        if(!device)return;
        if(lastFence)device->WaitForValue(lastFence);
        for(auto& mesh:meshes)mesh.Destroy(*device);
        if(compute)device->Destroy(compute);
        if(graphics)device->Destroy(graphics);
        for(auto shader:{cs,vs,ps})if(shader)device->Destroy(shader);
        if(depth)device->Destroy(depth);
    }
    bool Fail(std::string& error,const char* why,bool fault=false) {
        error=why;
        if(fault)unusable=true;
        if(device&&!device->LastError().empty())error+=": "+device->LastError();
        return false;
    }
    BufferHandle Buffer(std::size_t bytes,std::uint16_t usage,const void* initial=nullptr,
                        MemoryResidency residency=MemoryResidency::DeviceLocal) {
        BufferDesc desc{};desc.sizeBytes=bytes;desc.usage=usage;
        desc.initialData=initial;desc.residency=residency;
        return device->CreateBuffer(desc);
    }
    TextureHandle Depth(unsigned w,unsigned h) {
        TextureDesc d{};d.width=w;d.height=h;d.format=TextureFormat::Depth32_Float;
        d.usage=static_cast<std::uint16_t>(TextureUsage::DepthStencil);
        return device->CreateTexture(d);
    }
};
SkinGpuResidentRendererV1::SkinGpuResidentRendererV1() noexcept=default;
SkinGpuResidentRendererV1::~SkinGpuResidentRendererV1()=default;

bool SkinGpuResidentRendererV1::Open(void* nativeWindow,unsigned width,unsigned height,
    rhi::Api backend,bool vsync,std::string& error) {
    if(state_||!nativeWindow||!width||!height){error="Invalid/resident preview already opened";return false;}
    try {
        auto next=std::make_unique<State>();
        DeviceDesc d{};d.nativeWindow=nativeWindow;d.surfaceWidth=width;d.surfaceHeight=height;
        d.vsync=vsync;d.direct3DGeneration={12,0};d.debugName=L"Black resident skin";
        next->device=CreateDevice(backend,d,error);
        if(!next->device)return false;
        auto& dev=*next->device;
        const bool vulkan=dev.Api()==Api::Vulkan;
        if((!vulkan&&(dev.Api()!=Api::Direct3D||dev.BackendName()!="Direct3D 12"))
           ||!dev.SupportsCompute()||!dev.SupportsCompletionWait()||!dev.SupportsOrderedBufferUpdatesV1())
            return next->Fail(error,"Resident skin requires native ordered-update D3D12/Vulkan");
        next->swap=dev.CreateSwapChain(d);
        next->depth=next->Depth(width,height);
        if(!next->swap||!next->depth)return next->Fail(error,"Resident swap/depth unavailable");
        const auto* cs=vulkan?skin_gpu::shaders::kSkinGpuGlsl:skin_gpu::shaders::kSkinGpuHlsl;
        const auto* vs=vulkan?skin_gpu::graphics::kGlslVertex:skin_gpu::graphics::kHlslVertex;
        const auto* ps=vulkan?skin_gpu::graphics::kGlslPixel:skin_gpu::graphics::kHlslPixel;
        next->cs=dev.CreateShader(ShaderStage::Compute,cs,std::strlen(cs),"main",vulkan?"comp":"cs_5_0");
        next->vs=dev.CreateShader(ShaderStage::Vertex,vs,std::strlen(vs),"VSMain","vs_5_0");
        next->ps=dev.CreateShader(ShaderStage::Pixel,ps,std::strlen(ps),"PSMain","ps_5_0");
        if(!next->cs||!next->vs||!next->ps)return next->Fail(error,"Resident shaders unavailable");
        constexpr ComputeStorageBindingDesc bindings[]={
            {0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},
            {2,StorageBufferAccess::ReadWrite}};
        next->compute=dev.CreateComputePipeline({next->cs,bindings,3});
        PipelineDesc pipe{};pipe.vertexShader=next->vs;pipe.pixelShader=next->ps;
        pipe.renderTargetCount=1;pipe.renderTargetFormats[0]=TextureFormat::RGBA8_Unorm;
        pipe.depthFormat=TextureFormat::Depth32_Float;pipe.depthTest=true;pipe.depthWrite=true;
        next->graphics=dev.CreatePipeline(pipe);
        if(!next->compute||!next->graphics)return next->Fail(error,"Resident pipelines unavailable");
        next->width=width;next->height=height;
        state_=std::move(next);error.clear();return true;
    } catch(const std::exception&) {error="Resident initialization exception";return false;}
}
bool SkinGpuResidentRendererV1::AddMesh(const MeshData& bindMesh,
    std::span<const math::Mat4> initialPalette,std::string& error) {
    return AddMesh(bindMesh,initialPalette,{},error);
}
bool SkinGpuResidentRendererV1::AddMesh(const MeshData& bindMesh,
    std::span<const math::Mat4> initialPalette,
    std::span<const SkinGpuMorphTargetViewV1> targets,std::string& error) {
    if(!state_||state_->unusable){error="Resident renderer is not usable";return false;}
    auto& s=*state_;
    if(s.meshes.size()>=kMaxResidentMeshes||
        bindMesh.vertices.size()>kMaxResidentTotalVertices-s.totalVertices||
        bindMesh.indices.size()>kMaxResidentTotalIndices-s.totalIndices||
        initialPalette.size()>kMaxResidentTotalPaletteMatrices-s.totalJoints||
        targets.size()>kMaxResidentMorphTargets||
        bindMesh.vertices.size()>kSkinGpuMaxVerticesV1||
        targets.size()*bindMesh.vertices.size()*kMorphDeltaWords>kMaxResidentTotalMorphWords-s.totalMorphWords) {
        error="Resident scene resource budget exceeded";return false;
    }
    ResidentMesh mesh;
    auto& dev=*s.device;
    try {
        Words bind,palette;
        if(!Pack(bindMesh,initialPalette,bind,palette)){error="Invalid resident bind mesh";return false;}
        bind[2]=1u|(static_cast<std::uint32_t>(initialPalette.size())<<1u);
        if(!PackMorphDeltas(bind,bindMesh,targets)){error="Invalid resident morph targets";return false;}
        mesh.vertices=bindMesh.vertices.size();mesh.indices=bindMesh.indices.size();mesh.joints=initialPalette.size();
        mesh.dqs=bindMesh.dualQuaternionSkinning;
        mesh.targets=targets.size();mesh.morphWords=mesh.vertices*mesh.targets*kMorphDeltaWords;
        mesh.bindBytes=bind.size()*sizeof(std::uint32_t);
        mesh.paletteBytes=(palette.size()+mesh.targets+(mesh.dqs?mesh.joints*((mesh.joints+31u)/32u):0u))*sizeof(std::uint32_t);
        mesh.vertexBytes=mesh.vertices*kResidentStride;mesh.statusBytes=mesh.vertices*sizeof(std::uint32_t);
        const auto storageRead=static_cast<std::uint16_t>(Usage(BufferUsage::StorageReadOnly)|Usage(BufferUsage::CopyDestination));
        const auto storageVertex=static_cast<std::uint16_t>(Usage(BufferUsage::Storage)|Usage(BufferUsage::Vertex)|Usage(BufferUsage::CopySource));
        mesh.bind=s.Buffer(mesh.bindBytes,storageRead,bind.data());
        mesh.palette=s.Buffer(mesh.paletteBytes,storageRead);
        mesh.vertex=s.Buffer(mesh.vertexBytes+mesh.statusBytes,storageVertex);
        mesh.index=s.Buffer(mesh.indices*sizeof(std::uint32_t),Usage(BufferUsage::Index),bindMesh.indices.data());
        if(!mesh.bind||!mesh.palette||!mesh.vertex||!mesh.index) {
            mesh.Destroy(dev);return s.Fail(error,"Resident buffer allocation failed");
        }
        // push_back can throw. The temporary remains the owner until success.
        s.meshes.push_back(mesh);
        s.totalVertices+=mesh.vertices;s.totalIndices+=mesh.indices;s.totalJoints+=mesh.joints;s.totalMorphWords+=mesh.morphWords;
        error.clear();return true;
    } catch(const std::exception&) {mesh.Destroy(dev);error="Resident allocation exception";return false;}
}
bool SkinGpuResidentRendererV1::Render(std::span<const std::vector<math::Mat4>> palettes,
    const math::Mat4& viewProjection,std::string& error,std::vector<std::uint8_t>* verifyPixels) {
    return Render(palettes,{},viewProjection,error,verifyPixels);
}
bool SkinGpuResidentRendererV1::Render(std::span<const std::vector<math::Mat4>> palettes,
    std::span<const std::vector<float>> weights,
    const math::Mat4& viewProjection,std::string& error,std::vector<std::uint8_t>* verifyPixels) {
    if(!state_||state_->unusable||state_->meshes.empty()){error="Resident renderer is not usable";return false;}
    auto& s=*state_;auto& dev=*s.device;
    if(palettes.size()!=s.meshes.size()||(!weights.empty()&&weights.size()!=s.meshes.size())||!std::all_of(viewProjection.values.begin(),viewProjection.values.end(),
        [](float f){return std::isfinite(f);})) {error="Invalid resident frame parameters";return false;}
    try {
        // Validate ALL palette inputs prior to enqueuing any updates, keeping
        // a rejected input from partially advancing the scene.
        std::vector<Words> payloads(palettes.size());
        std::vector<IDevice::OrderedBufferUpdateV1> updates;
        updates.reserve(palettes.size());
        for(std::size_t i=0;i<palettes.size();++i) {
            auto& m=s.meshes[i];
            if(palettes[i].size()!=m.joints||!PackPalette(palettes[i],payloads[i],m.dqs)) {
                error="Invalid resident palette";return false;
            }
            const auto morph=weights.empty()?std::span<const float>{}:std::span<const float>(weights[i]);
            if(morph.size()!=m.targets||!std::all_of(morph.begin(),morph.end(),bounded)) {
                error="Invalid resident morph weights";return false;
            }
            for(float w:morph)payloads[i].push_back(encode(w));
            if(m.dqs&&!AppendDqsHemisphereMaskV1(payloads[i],m.joints)){error="Resident DQS hemisphere mask budget exceeded";return false;}
            updates.push_back({m.palette,0,payloads[i].data(),m.paletteBytes});
        }
        if(verifyPixels)for(auto& mesh:s.meshes)if(!mesh.statusReadback) {
            mesh.statusReadback=s.Buffer(mesh.statusBytes,Usage(BufferUsage::CopyDestination),nullptr,MemoryResidency::Readback);
            if(!mesh.statusReadback)return s.Fail(error,"Resident status verification allocation failed");
        }
        if(!dev.QueueOrderedBufferUpdatesV1(updates.data(),updates.size()))
            return s.Fail(error,"Resident palette upload failed",true);
        const auto cmd=dev.BeginCommandList();
        if(!cmd)return s.Fail(error,"Resident command list failed",true);
        // Upload and compute both occur on the graphics queue. The transition
        // below is the explicit compute-write -> vertex-input dependency.
        bool good=true;
        for(const auto& m:s.meshes) {
            if(!good)break;
            const auto groups=(static_cast<std::uint32_t>(m.vertices)+kThreads-1u)/kThreads;
            good=dev.BindComputePipeline(cmd,s.compute)&&
                 dev.TransitionBuffer(cmd,m.bind,BufferState::StorageRead)&&
                 dev.TransitionBuffer(cmd,m.palette,BufferState::StorageRead)&&
                 dev.TransitionBuffer(cmd,m.vertex,BufferState::StorageReadWrite)&&
                 dev.BindStorageBuffer(cmd,0,m.bind,0,m.bindBytes)&&
                 dev.BindStorageBuffer(cmd,1,m.palette,0,m.paletteBytes)&&
                 dev.BindStorageBuffer(cmd,2,m.vertex,0,m.vertexBytes+m.statusBytes)&&
                 dev.Dispatch(cmd,groups,1,1)&&
                 dev.TransitionBuffer(cmd,m.palette,BufferState::Undefined);
            if(verifyPixels&&good)good=dev.TransitionBuffer(cmd,m.vertex,BufferState::CopySource)&&
                 dev.TransitionBuffer(cmd,m.statusReadback,BufferState::CopyDestination)&&
                 dev.CopyBuffer(cmd,m.vertex,m.vertexBytes,m.statusReadback,0,m.statusBytes)&&
                 dev.TransitionBuffer(cmd,m.statusReadback,BufferState::HostRead);
            good=good&&dev.TransitionBuffer(cmd,m.vertex,BufferState::VertexRead)&&
                 dev.TransitionBuffer(cmd,m.index,BufferState::IndexRead);
        }
        const float color[4]={0.04f,0.06f,0.095f,1.f};
        if(good)good=dev.BeginRenderPass(cmd,s.swap,s.depth,color);
        if(good) {
            dev.SetViewport(cmd,s.width,s.height);dev.SetPipeline(cmd,s.graphics);
            // The public camera follows the same right-handed clip convention
            // as Renderer. Vulkan needs the same post-projection Y adaptation.
            auto backendViewProjection=viewProjection;
            if(dev.Api()==rhi::Api::Vulkan)
                for(int row=0;row<4;++row)backendViewProjection.at(row,1)=-backendViewProjection.at(row,1);
            dev.SetPushConstants(cmd,backendViewProjection.values.data(),64);
            for(const auto& m:s.meshes) {
                dev.BindVertexBuffer(cmd,m.vertex,sizeof(MeshVertex));
                dev.BindIndexBuffer(cmd,m.index);
                dev.DrawIndexed(cmd,static_cast<std::uint32_t>(m.indices));
            }
            dev.EndRenderPass(cmd);
        }
        dev.EndCommandList(cmd);
        if(!good)return s.Fail(error,"Resident compute/raster recording failed",true);
        s.lastFence=dev.Submit(cmd);
        if(!s.lastFence)return s.Fail(error,"Resident submit failed",true);
        // Normal frames intentionally have no host wait/readback of mesh
        // contents. Queue-ordered uploads and native per-frame fences handle
        // reuse. Verification reads only the status tail + final frame pixels.
        bool verifyOk=true;
        std::vector<std::uint8_t> pixels;
        if(verifyPixels) {
            if(!dev.WaitForValue(s.lastFence))return s.Fail(error,"Resident verification fence failed",true);
            for(const auto& m:s.meshes) {
                Words statuses(m.vertices);
                if(!dev.ReadBuffer(m.statusReadback,0,statuses.data(),m.statusBytes)||
                    !std::all_of(statuses.begin(),statuses.end(),[](auto u){return u==kSuccess;}))verifyOk=false;
            }
            verifyOk=dev.ReadSwapChainPixels(s.swap,0,0,s.width,s.height,pixels)&&verifyOk;
        }
        if(!dev.Present(s.swap))return s.Fail(error,"Resident present failed",true);
        if(!verifyOk){error="Resident GPU invalid pose or frame readback failed";return false;}
        if(verifyPixels)*verifyPixels=std::move(pixels);
        error.clear();return true;
    } catch(const std::exception&) {return s.Fail(error,"Resident frame exception",true);}
}
bool SkinGpuResidentRendererV1::Resize(unsigned width,unsigned height,std::string& error) {
    if(!state_||state_->unusable||!width||!height){error="Invalid resident resize";return false;}
    auto& s=*state_;auto& dev=*s.device;
    if(s.lastFence&&!dev.WaitForValue(s.lastFence))return s.Fail(error,"Resident resize fence failed",true);
    if(!dev.ResizeSwapChain(width,height))return s.Fail(error,"Resident swap resize failed",true);
    const auto depth=s.Depth(width,height);
    if(!depth)return s.Fail(error,"Resident depth resize failed",true);
    dev.Destroy(s.depth);s.depth=depth;s.width=width;s.height=height;
    error.clear();return true;
}
}
