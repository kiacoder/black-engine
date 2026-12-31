#pragma once
#include "scene.h"
#include <array>
#include <cstdint>
#include <thread>
#include <optional>

namespace black { struct RendererDiagnostics; namespace echo {class MixerV1;} }
namespace black::intelligence {
// In-process preview contract, not a wire layout or a stable binary ABI.
// The host owns authorization and transport. A session ID is not a credential.
inline constexpr std::uint32_t kProtocolV1=1;
inline constexpr std::size_t kMaxSceneRecordsV1=64;
inline constexpr std::size_t kMaxPendingV1=16;
inline constexpr std::size_t kMaxMaterialCopyBytesV1=8u*1024u*1024u;

enum class ErrorV1 : std::uint8_t {
    ok, disabled, wrongThread, wrongSession, unsupportedVersion, replay,
    denied, stale, invalidArgument, invalidTarget, queueFull, noPending,
    notApproved, resourceFailure, unsupported
};
enum class CapabilityV1 : std::uint32_t {
    sceneRead=1u, sceneDiagnostics=2u, transformProposal=4u,
    primitiveCreationProposal=8u, sunProposal=16u, lightingRead=32u, rendererDiagnostics=64u, echoDiagnostics=128u,
    materialRead=256u, materialProposal=512u, echoControlProposal=1024u, echoControlRead=2048u
};
struct CapabilitiesV1 {
    std::uint32_t protocol=kProtocolV1;
    std::uint32_t supported=0,granted=0;
    std::uint32_t maxSceneRecords=static_cast<std::uint32_t>(kMaxSceneRecordsV1);
    std::uint32_t maxPending=static_cast<std::uint32_t>(kMaxPendingV1);
};
struct GrantsV1 { bool read=false,mutate=false; };
struct RequestV1 {
    std::uint32_t protocol=kProtocolV1;
    std::uint64_t session=0,sequence=0;
};
struct SceneCursorV1 {
    std::uint64_t identity=0,revision=0;
    std::uint32_t nextSlot=0;
};
struct EntityRecordV1 {
    EntityHandle entity{};
    math::Mat4 world{};
    std::uint32_t triangles=0;
    bool material=false,blackMeshLod=false;
};
struct ScenePageV1 {
    SceneCursorV1 cursor{};
    std::uint32_t count=0;
    bool more=false;
    std::array<EntityRecordV1,kMaxSceneRecordsV1> records{};
};
struct SceneDiagnosticsV1 {
    std::uint64_t identity=0,revision=0,structureRevision=0,transformRevision=0;
    std::uint64_t meshRevision=0,lodRevision=0,lightingRevision=0;
    std::size_t entities=0,localLights=0;
    bool sunEnabled=false;
    // Renderer/GPU/audio timing data is not part of this first capability.
};
// Detached metrics from a host-published completed frame. Optional values
// are deliberately absent when their native source has not reported a sample.
struct RendererPassTimingV1 {std::uint32_t scope=0;std::uint64_t submissionSerial=0,durationNanoseconds=0;};
struct RendererMetricsV1 {
    std::uint64_t sceneIdentity=0,sceneRevision=0,frameSerial=0,submissionSerial=0;
    std::uint32_t directDrawCalls=0,instancedDrawCalls=0,indirectDrawCalls=0,horizonLitDrawCalls=0;
    // Exact public RHI enum values and runtime feature mask, not raw handles.
    std::uint32_t backendApi=0,backendTier=0;
    std::uint64_t runtimeFeatures=0;
    std::uint64_t offlineShaderHits=0,onlineShaderCompileCalls=0,offlineShadersVerified=0;
    std::uint64_t blackMeshStreamingFailures=0;
    std::uint64_t lodSourceTriangles=0,lodSelectedTriangles=0,streamingGpuResidentBytes=0;
    std::uint64_t transientTextureBytes=0;
    std::optional<std::uint64_t> cpuRenderNanoseconds,gpuFrameNanoseconds,gpuTimestampSerial;
    bool frameGraphEnabled=false,streamingEnabled=false;
    std::uint32_t passCount=0;
    std::array<RendererPassTimingV1,32> passes{};
    // No total system/driver VRAM or error string is inferred from logical bytes.
};
struct EchoMetricsV1 {
    std::uint64_t sceneIdentity=0,sceneRevision=0;
    std::uint32_t sampleRate=0,capacity=0,activeVoices=0;
};
struct TransformRequestV1 {
    std::uint64_t sceneIdentity=0,sceneRevision=0;
    EntityHandle target{};
    math::Mat4 world{};
};
enum class MutationKindV1 : std::uint8_t {transform,createPrimitive,setSun,setMaterial,setEchoGain,setEchoMute};
enum class PrimitiveV1 : std::uint8_t {triangle,cube};
struct CreatePrimitiveRequestV1 {
    std::uint64_t sceneIdentity=0,sceneRevision=0;
    PrimitiveV1 primitive=PrimitiveV1::triangle;
    math::Mat4 world{};
    std::array<float,3> color{1.f,1.f,1.f};
};
struct SunRequestV1 {
    std::uint64_t sceneIdentity=0,sceneRevision=0;
    horizon::SunLightV1 sun{};
};
struct MaterialFactorsV1 {
    bool authored=false;
    float metallic=0.f,roughness=.78f;
    std::array<float,4> baseColorFactor{1.f,1.f,1.f,1.f};
    friend bool operator==(const MaterialFactorsV1&,const MaterialFactorsV1&)=default;
};
struct MaterialRecordV1 { EntityHandle entity{}; MaterialFactorsV1 factors{}; bool editable=false; };
struct MaterialRequestV1 {
    std::uint64_t sceneIdentity=0,sceneRevision=0;
    EntityHandle target{};
    MaterialFactorsV1 factors{};
};
// Host-provided audio binding identity/revision are correlation values, not
// credentials. Host must advance revision on replacement or any control edit.
struct EchoControlStateV1 {
    std::uint64_t binding=0,revision=0;
    std::uint32_t sampleRate=0,capacity=0;
    float targetGain=1.f;
    bool muted=false;
    friend bool operator==(const EchoControlStateV1&,const EchoControlStateV1&)=default;
};
struct EchoControlRequestV1 {
    std::uint64_t sceneIdentity=0,sceneRevision=0,binding=0,audioRevision=0;
    MutationKindV1 kind=MutationKindV1::setEchoGain;
    float gain=1.f;
    bool muted=false;
    std::uint32_t transitionMilliseconds=0;
};
struct MutationResultV1 {
    MutationKindV1 kind=MutationKindV1::transform;
    EntityHandle entity{};
    std::uint64_t sceneRevision=0;
};
struct ProposalTicketV1 {std::uint64_t session=0,id=0;};
struct ProposalV1 {
    std::uint64_t session=0,id=0,sceneIdentity=0,sceneRevision=0;
    EntityHandle target{};
    math::Mat4 before{},after{};
    MutationKindV1 kind=MutationKindV1::transform;
    PrimitiveV1 primitive=PrimitiveV1::triangle;
    std::array<float,3> color{1.f,1.f,1.f};
    horizon::SunLightV1 sunBefore{},sunAfter{};
    MaterialFactorsV1 materialBefore{},materialAfter{};
    EchoControlStateV1 echoBefore{};
    float echoGain=1.f;
    bool echoMuted=false;
    std::uint32_t echoTransitionMilliseconds=0;
};

// Construct, open, query, propose, approve, dispatch and revoke on one host
// owner thread. No background workers, callbacks, retained Scene pointers,
// network or file access. The host must serialize Scene access independently.
class SessionV1 final {
public:
    SessionV1() noexcept=default;
    SessionV1(const SessionV1&)=delete;
    SessionV1& operator=(const SessionV1&)=delete;
    ErrorV1 Open(const Scene&,GrantsV1,std::uint64_t& session) noexcept;
    ErrorV1 Revoke() noexcept;
    ErrorV1 Capabilities(CapabilitiesV1&) const noexcept;
    ErrorV1 ReadScene(const RequestV1&,const Scene&,SceneCursorV1,
                      std::uint32_t limit,ScenePageV1&) noexcept;
    ErrorV1 ReadDiagnostics(const RequestV1&,const Scene&,SceneDiagnosticsV1&) noexcept;
    ErrorV1 ReadLighting(const RequestV1&,const Scene&,horizon::SceneLightingV1&) noexcept;
    ErrorV1 ReadRendererDiagnostics(const RequestV1&,const Scene&,RendererMetricsV1&) noexcept;
    ErrorV1 ReadEchoDiagnostics(const RequestV1&,const Scene&,EchoMetricsV1&) noexcept;
    // Detached host-published observation, never a live mixer reference.
    ErrorV1 ReadEchoControl(const RequestV1&,const Scene&,EchoControlStateV1&) noexcept;
    // Host only: capture after a successful render of this Scene/revision;
    // publish Echo only on the mixer owner thread between audio renders.
    ErrorV1 PublishRendererDiagnostics(const Scene&,const RendererDiagnostics&) noexcept;
    ErrorV1 PublishEchoDiagnostics(const Scene&,const echo::MixerV1&) noexcept;
    ErrorV1 ProposeTransform(const RequestV1&,const Scene&,const TransformRequestV1&,ProposalTicketV1&) noexcept;
    ErrorV1 ProposeCreatePrimitive(const RequestV1&,const Scene&,const CreatePrimitiveRequestV1&,ProposalTicketV1&) noexcept;
    ErrorV1 ProposeSun(const RequestV1&,const Scene&,const SunRequestV1&,ProposalTicketV1&) noexcept;
    ErrorV1 ReadMaterial(const RequestV1&,const Scene&,EntityHandle,MaterialRecordV1&) noexcept;
    ErrorV1 ProposeMaterial(const RequestV1&,const Scene&,const MaterialRequestV1&,ProposalTicketV1&) noexcept;
    // Host-only mixer registration/dispatch, on its owner thread between renders.
    ErrorV1 PublishEchoControl(const Scene&,const echo::MixerV1&,std::uint64_t binding,std::uint64_t revision) noexcept;
    ErrorV1 ProposeEchoControl(const RequestV1&,const Scene&,const EchoControlRequestV1&,ProposalTicketV1&) noexcept;
    // Host-only calls: a provider may propose but must not be given these
    // methods by an adapter. Approval binds to the exact immutable proposal.
    ErrorV1 InspectProposal(const Scene&,ProposalTicketV1,ProposalV1&) noexcept;
    ErrorV1 Approve(const Scene&,const ProposalV1&) noexcept;
    ErrorV1 Dispatch(Scene&,std::uint64_t session,std::uint64_t proposalId) noexcept;
    ErrorV1 Dispatch(Scene&,std::uint64_t session,std::uint64_t proposalId,MutationResultV1&) noexcept;
    ErrorV1 DispatchEcho(const Scene&,echo::MixerV1&,std::uint64_t binding,std::uint64_t revision,
                         std::uint64_t session,std::uint64_t proposalId,MutationResultV1&) noexcept;
private:
    struct Pending {ProposalV1 proposal{}; bool used=false,approved=false;};
    const std::thread::id owner_=std::this_thread::get_id();
    std::uint64_t session_=0,sceneIdentity_=0,lastSequence_=0;
    GrantsV1 grants_{};
    std::array<Pending,kMaxPendingV1> pending_{};
    std::optional<RendererMetricsV1> rendererMetrics_;
    std::optional<EchoMetricsV1> echoMetrics_;
    std::optional<EchoControlStateV1> echoControl_;
    // Identity comparison only; never dereferenced or exposed to a provider.
    // The trusted host must revoke/republish before destroying/replacing it.
    const echo::MixerV1* echoControlMixer_=nullptr;
    std::uint64_t echoControlSceneRevision_=0;
    std::uint64_t lastEchoBinding_=0,lastEchoRevision_=0;
    bool OnOwner() const noexcept;
    ErrorV1 CheckOwnerScene(const Scene&) const noexcept;
    ErrorV1 Admit(const RequestV1&,const Scene&,bool mutation) noexcept;
    Pending* Find(std::uint64_t session,std::uint64_t id) noexcept;
    ErrorV1 Enqueue(const ProposalV1&,ProposalTicketV1&) noexcept;
};
} // namespace black::intelligence
