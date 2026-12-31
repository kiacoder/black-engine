#pragma once
#include "skin_gpu.h"
#include "rhi/rhi_device.h"
#include "shaders/skin_scene_gpu_sources.h"
#include <algorithm>
#include <bit>
#include <cstring>
#include <limits>
#include <cmath>

namespace black::skin_scene_gpu {
using namespace rhi;
inline constexpr std::size_t kMaxMorphWords=24'000'000,kMaxSceneVertices=1'048'576,
    kMaxSceneJoints=262'144,kMaxSceneBindings=256,kMaxSceneIndices=6'000'000;
inline constexpr std::uint32_t kSuccess=0x534b494eu;
using Words=std::vector<std::uint32_t>;
inline bool bounded(float x) noexcept {return std::isfinite(x)&&std::abs(x)<=1.e8f;}
inline std::uint32_t bits(float x) noexcept {return std::bit_cast<std::uint32_t>(x);}
inline std::uint16_t usage(BufferUsage x) noexcept {return static_cast<std::uint16_t>(x);}
struct Bounds {
    std::array<double,3> lo{},hi{};
    Bounds(){lo.fill(std::numeric_limits<double>::infinity());hi.fill(-std::numeric_limits<double>::infinity());}
    void Add(const std::array<double,3>& v) noexcept {
        for(unsigned i=0;i<3;++i){lo[i]=(std::min)(lo[i],v[i]);hi[i]=(std::max)(hi[i],v[i]);}
    }
};
struct Prepared {Words palette;Bounds bounds;};
// Shared conservative palette/bounds preparation for ordinary meshes and
// streamed, independently resident pages. The shader receives exactly the
// outward-rounded interval used by rendering/culling.
inline bool PrepareSkinPaletteV1(const Bounds& base,std::span<const Bounds> deltas,
                                bool dualQuaternionSkinning,std::size_t joints,
                                std::span<const math::Mat4> matrices,std::span<const float> weights,
                                Prepared& out,std::string& error) {
        const auto targets=deltas.size();
        if(matrices.size()!=joints||weights.size()!=targets){error="GPU PBR palette/weight shape mismatch";return false;}
        Prepared next;next.palette.reserve(joints*12u+targets+6u);
        Bounds morphed=base;
        std::array<double,3> sourceAbs{},errorScale{};
        for(unsigned k=0;k<3;++k)sourceAbs[k]=std::max(std::abs(base.lo[k]),std::abs(base.hi[k]));
        for(std::size_t i=0;i<weights.size();++i) {
            const double w=weights[i];
            if(!bounded(weights[i])){error="Invalid GPU PBR morph weight";return false;}
            for(unsigned k=0;k<3;++k) {
                morphed.lo[k]+=w*(w>=0?deltas[i].lo[k]:deltas[i].hi[k]);
                morphed.hi[k]+=w*(w>=0?deltas[i].hi[k]:deltas[i].lo[k]);
                sourceAbs[k]+=std::abs(w)*std::max(std::abs(deltas[i].lo[k]),std::abs(deltas[i].hi[k]));
            }
        }
        // Union of all joint-transformed, expanded morph AABBs contains any
        // normalized nonnegative weighted point. O(joints*8), no vertex walk.
        double maxTranslation=0;
        for(const auto& joint:matrices) {
            if(joint.at(0,3)!=0||joint.at(1,3)!=0||joint.at(2,3)!=0||joint.at(3,3)!=1){
                error="GPU PBR palette must be affine";return false;
            }
            if(dualQuaternionSkinning) {
                std::array<float,8> q{};
                if(!RigidDualQuaternionV1(joint,q)){error="GPU PBR DQS requires a proper rigid palette";return false;}
                for(float x:q){if(!bounded(x)){error="Invalid GPU PBR DQS value";return false;}next.palette.push_back(bits(x));}
                next.palette.insert(next.palette.end(),4u,0u);
                maxTranslation=std::max(maxTranslation,std::hypot(double(joint.at(3,0)),double(joint.at(3,1)),double(joint.at(3,2))));
            } else {
                for(unsigned row=0;row<4;++row)for(unsigned col=0;col<3;++col){
                    const auto x=joint.at(row,col);
                    if(!bounded(x)){error="Invalid GPU PBR palette value";return false;}
                    next.palette.push_back(bits(x));
                }
            }
            for(unsigned j=0;j<3;++j)errorScale[j]=std::max(errorScale[j],
                sourceAbs[0]*std::abs(joint.at(0,j))+sourceAbs[1]*std::abs(joint.at(1,j))+
                sourceAbs[2]*std::abs(joint.at(2,j))+std::abs(joint.at(3,j)));
            for(unsigned c=0;c<8;++c){
                std::array<double,3> p{(c&1u)?morphed.hi[0]:morphed.lo[0],
                    (c&2u)?morphed.hi[1]:morphed.lo[1],(c&4u)?morphed.hi[2]:morphed.lo[2]},q{};
                for(unsigned j=0;j<3;++j)q[j]=p[0]*joint.at(0,j)+p[1]*joint.at(1,j)+p[2]*joint.at(2,j)+joint.at(3,j);
                next.bounds.Add(q);
            }
        }
        if(dualQuaternionSkinning) {
            // With heaviest-joint hemisphere alignment, norm of weighted real
            // quaternion >= max weight. For <=8 positive influences the
            // translation bound is <=8*max joint translation; rotation
            // preserves point radius. Conservative even at screw overshoot.
            const double radius=std::hypot(sourceAbs[0],sourceAbs[1],sourceAbs[2])+8*maxTranslation;
            next.bounds.Add({-radius,-radius,-radius});next.bounds.Add({radius,radius,radius});
            for(auto& x:errorScale)x=std::max(x,radius);
        }
        for(float weight:weights)next.palette.push_back(bits(weight));
        // The shader's invalid-pose fallback uses original bind positions.
        // Include that box as well so even a diagnostic fallback does not
        // escape shadow caster bounds.
        next.bounds.Add(base.lo);next.bounds.Add(base.hi);
        // Margin covers ordinary FP32 accumulation/roundoff; range is native
        // shadow-preview bound. Conservative motion bounds, not exact geometry.
        for(unsigned k=0;k<3;++k) {
            const auto margin=.001+errorScale[k]*1.e-4;
            next.bounds.lo[k]-=margin;next.bounds.hi[k]+=margin;
            // Publish the exact outward-rounded float interval used both by
            // shadow planning and by the GPU per-vertex containment check.
            next.bounds.lo[k]=std::nextafter(static_cast<float>(next.bounds.lo[k]),-std::numeric_limits<float>::infinity());
            next.bounds.hi[k]=std::nextafter(static_cast<float>(next.bounds.hi[k]),std::numeric_limits<float>::infinity());
            if(!std::isfinite(next.bounds.lo[k])||!std::isfinite(next.bounds.hi[k])||
               next.bounds.lo[k]<-1.e5||next.bounds.hi[k]>1.e5){
                error="GPU PBR conservative bound outside native shadow range";return false;
            }
        }
        for(double x:next.bounds.lo)next.palette.push_back(bits(static_cast<float>(x)));
        for(double x:next.bounds.hi)next.palette.push_back(bits(static_cast<float>(x)));
        if(dualQuaternionSkinning&&!AppendDqsHemisphereMaskV1(next.palette,joints)){error="GPU PBR DQS hemisphere mask budget exceeded";return false;}
        out=std::move(next);return true;
}
struct Pipeline {
    IDevice& dev;
    ShaderHandle shader{};
    ComputePipelineHandle pipe{};
    explicit Pipeline(IDevice& owner):dev(owner){}
    ~Pipeline(){if(pipe)dev.Destroy(pipe);if(shader)dev.Destroy(shader);}
    bool Create(std::string& error) {
        const bool vk=dev.Api()==Api::Vulkan;
        if((!vk&&(dev.Api()!=Api::Direct3D||dev.BackendName()!="Direct3D 12"))||
           !dev.SupportsCompute()||!dev.SupportsOrderedBufferUpdatesV1()||!dev.SupportsCompletionWait()){
            error="Scene GPU skinning requires native compute and ordered updates";return false;
        }
        const auto* source=vk?shaders::kSkinSceneGlsl:shaders::kSkinSceneHlsl;
        shader=dev.CreateShader(ShaderStage::Compute,source,std::strlen(source),"main",vk?"comp":"cs_5_0");
        constexpr ComputeStorageBindingDesc bindings[]={
            {0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},
            {2,StorageBufferAccess::ReadWrite},{3,StorageBufferAccess::ReadWrite},
            {4,StorageBufferAccess::ReadWrite}};
        if(shader)pipe=dev.CreateComputePipeline({shader,bindings,5});
        if(!pipe){error="Scene GPU skin pipeline: "+dev.LastError();return false;}
        return true;
    }
};
struct Binding {
    IDevice& dev;
    std::shared_ptr<const MeshData> owner;
    std::uint32_t entityIndex=0,entityGeneration=0;
    std::uint64_t sceneId=0;
    std::size_t count=0,joints=0,targets=0,morphWords=0,bindBytes=0,paletteBytes=0;
    std::size_t vertexBytes=0,statusBytes=0,normalBytes=0,tangentBytes=0;
    Bounds base;
    std::vector<Bounds> deltas;
    Prepared pending;
    BufferHandle input{},palette{},vertices{},normals{},tangents{},statusReadback{},unusedTangentUav{};
    std::size_t TangentStorageBytes() const noexcept {
        return tangentBytes?tangentBytes:(unusedTangentUav?sizeof(MeshTangent):0u);
    }
    explicit Binding(IDevice& ownerDevice):dev(ownerDevice){}
    ~Binding(){
        for(auto h:{input,palette,vertices,normals,tangents,statusReadback,unusedTangentUav})if(h)dev.Destroy(h);
    }
    BufferHandle Buffer(std::size_t bytes,std::uint16_t flags,const void* initial=nullptr,
                        MemoryResidency memory=MemoryResidency::DeviceLocal) {
        BufferDesc desc{};desc.sizeBytes=bytes;desc.usage=flags;desc.initialData=initial;desc.residency=memory;
        return dev.CreateBuffer(desc);
    }
    bool Create(std::shared_ptr<const MeshData> mesh,std::size_t jointCount,
              std::span<const SkinGpuMorphTargetViewV1> views,std::string& error) {
        owner=std::move(mesh);
        const auto& m=*owner;count=m.vertices.size();joints=jointCount;targets=views.size();
        if(count==0||count>kSkinGpuMaxVerticesV1||joints==0||joints>kSkinGpuMaxJointsV1||
           targets>64||(m.dualQuaternionSkinning&&joints>kRigidDqsMaxJointsV1)||m.indices.empty()||m.indices.size()%3||m.indices.size()>6'000'000||
           !ValidateMeshAttributeStreams(m)||m.normals.size()!=count||
           m.texcoords0.size()!=count||m.jointIndices.size()!=count||m.jointWeights.size()!=count||
           !m.material||m.material->alphaMode==horizon::AlphaModeV1::Blend||m.material->nativeThinGlassV1||
           (m.material->normalMap.width&&m.tangents.empty())) {
            error="Invalid or unsupported GPU PBR skin mesh";return false;
        }
        for(auto i:m.indices)if(i>=count){error="GPU PBR mesh index outside range";return false;}
        morphWords=targets*count*9u;
        if(morphWords>kMaxMorphWords){error="GPU PBR morph budget exceeded";return false;}
        Words words;words.reserve(4+count*29+morphWords);
        words.push_back(static_cast<std::uint32_t>(count));words.push_back((m.tangents.empty()?1u:3u)|(m.jointInverseTransposeNormals?8u:0u)|(m.dualQuaternionSkinning?16u:0u));
        words.push_back(static_cast<std::uint32_t>(joints));words.push_back(static_cast<std::uint32_t>(targets));
        const auto push3=[&](const auto& v) {
            for(unsigned k=0;k<3;++k){if(!bounded(v[k]))return false;words.push_back(bits(v[k]));}return true;
        };
        for(std::size_t i=0;i<count;++i) {
            const auto& v=m.vertices[i];base.Add({v.position[0],v.position[1],v.position[2]});
            if(!push3(v.position)||!push3(m.normals[i])){error="Nonfinite PBR bind position or normal";return false;}
            if(m.tangents.empty()) {
                words.push_back(bits(1.f));words.push_back(0);words.push_back(0);words.push_back(bits(1.f));
            } else {
                if(!push3(m.tangents[i])||(m.tangents[i][3]!=1.f&&m.tangents[i][3]!=-1.f)){
                    error="Invalid PBR bind tangent";return false;
                }
                words.push_back(bits(m.tangents[i][3]));
            }
            const auto append=[&](const MeshJointIndices& indices,const MeshJointWeights& weights) {
                for(auto index:indices){if(index>=joints)return false;words.push_back(index);}
                for(float w:weights)words.push_back(bits(w));
                return true;
            };
            if(!append(m.jointIndices[i],m.jointWeights[i])||
               (!m.jointIndices1.empty()&&!append(m.jointIndices1[i],m.jointWeights1[i]))) {
                error="PBR skin joint outside palette";return false;
            }
            if(m.jointIndices1.empty())words.insert(words.end(),8,0u);
            if(!push3(v.color)){error="Invalid PBR vertex color";return false;}
        }
        deltas.resize(targets);
        for(std::size_t target=0;target<targets;++target) {
            const auto& view=views[target];
            if((view.position.empty()&&view.normal.empty()&&view.tangent.empty())||
               (!view.tangent.empty()&&m.tangents.empty())){
                error="Invalid PBR morph attributes";return false;
            }
            for(auto stream:{view.position,view.normal,view.tangent})
                if(!stream.empty()&&stream.size()!=count){error="PBR morph stream misalignment";return false;}
            for(std::size_t v=0;v<count;++v) {
                deltas[target].Add(view.position.empty()?std::array<double,3>{}:std::array<double,3>{view.position[v][0],view.position[v][1],view.position[v][2]});
                for(auto stream:{view.position,view.normal,view.tangent}) {
                    if(stream.empty())words.insert(words.end(),3,0u);
                    else if(!push3(stream[v])){error="Nonfinite PBR morph delta";return false;}
                }
            }
        }
        bindBytes=words.size()*4u;paletteBytes=(joints*12u+targets+6u+(m.dualQuaternionSkinning?joints*((joints+31u)/32u):0u))*4u; // matrix/weight/dynamic AABB
        vertexBytes=count*sizeof(MeshVertex);statusBytes=count*4u;
        normalBytes=count*sizeof(MeshNormal);tangentBytes=m.tangents.empty()?0u:count*sizeof(MeshTangent);
        const auto read=std::uint16_t(usage(BufferUsage::StorageReadOnly)|usage(BufferUsage::CopyDestination));
        const auto write=std::uint16_t(usage(BufferUsage::Storage)|usage(BufferUsage::Vertex)|usage(BufferUsage::CopySource));
        input=Buffer(bindBytes,read,words.data());palette=Buffer(paletteBytes,read);
        vertices=Buffer(vertexBytes+statusBytes,write);normals=Buffer(normalBytes,write);
        if(tangentBytes)tangents=Buffer(tangentBytes,write);
        else unusedTangentUav=Buffer(sizeof(MeshTangent),usage(BufferUsage::Storage));
        if(!input||!palette||!vertices||!normals||(!tangents&&!unusedTangentUav)){error="GPU PBR buffer allocation: "+dev.LastError();return false;}
        return true;
    }
    std::size_t ResidentBytes() const noexcept {
        return bindBytes+paletteBytes+vertexBytes+statusBytes+normalBytes+TangentStorageBytes()+
               (statusReadback?statusBytes:0u);
    }
    bool Prepare(std::span<const math::Mat4> matrices,std::span<const float> weights,
                 Prepared& out,std::string& error) const {
        return PrepareSkinPaletteV1(base,deltas,owner->dualQuaternionSkinning,joints,matrices,weights,out,error);
    }
    bool EnsureVerification(std::string& error) {
        if(!statusReadback)statusReadback=Buffer(statusBytes,usage(BufferUsage::CopyDestination),nullptr,MemoryResidency::Readback);
        if(!statusReadback){error="GPU PBR verification allocation: "+dev.LastError();return false;}
        return true;
    }
    bool Record(CommandListHandle cmd,ComputePipelineHandle pipe,bool verify,std::string& error) {
        const auto tangentOutput=tangents?tangents:unusedTangentUav;
        bool ok=dev.BindComputePipeline(cmd,pipe)&&
            dev.TransitionBuffer(cmd,input,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,palette,BufferState::StorageRead)&&
            dev.TransitionBuffer(cmd,vertices,BufferState::StorageReadWrite)&&
            dev.TransitionBuffer(cmd,normals,BufferState::StorageReadWrite)&&dev.TransitionBuffer(cmd,tangentOutput,BufferState::StorageReadWrite)&&
            dev.BindStorageBuffer(cmd,0,input,0,bindBytes)&&dev.BindStorageBuffer(cmd,1,palette,0,paletteBytes)&&
            dev.BindStorageBuffer(cmd,2,vertices,0,vertexBytes+statusBytes)&&dev.BindStorageBuffer(cmd,3,normals,0,normalBytes)&&
            dev.BindStorageBuffer(cmd,4,tangentOutput,0,TangentStorageBytes())&&dev.Dispatch(cmd,static_cast<std::uint32_t>((count+63)/64),1,1)&&
            dev.TransitionBuffer(cmd,palette,BufferState::Undefined);
        if(ok&&verify)ok=dev.TransitionBuffer(cmd,vertices,BufferState::CopySource)&&
            dev.TransitionBuffer(cmd,statusReadback,BufferState::CopyDestination)&&
            dev.CopyBuffer(cmd,vertices,vertexBytes,statusReadback,0,statusBytes)&&
            dev.TransitionBuffer(cmd,statusReadback,BufferState::HostRead);
        ok=ok&&dev.TransitionBuffer(cmd,vertices,BufferState::VertexRead)&&
            dev.TransitionBuffer(cmd,normals,BufferState::VertexRead)&&(!tangents||dev.TransitionBuffer(cmd,tangents,BufferState::VertexRead));
        if(!ok)error="GPU PBR dispatch recording: "+dev.LastError();
        return ok;
    }
    enum class VerifyResult { Valid, InvalidPose, BackendError };
    VerifyResult Verify(std::string& error) {
        Words status(count);
        if(!dev.ReadBuffer(statusReadback,0,status.data(),statusBytes)){
            error="GPU PBR status readback failed: "+dev.LastError();
            return VerifyResult::BackendError;
        }
        if(!std::all_of(status.begin(),status.end(),[](auto u){return u==kSuccess;})){
            error="GPU PBR invalid pose or exceeded conservative bound";
            return VerifyResult::InvalidPose;
        }
        return VerifyResult::Valid;
    }
};
}
