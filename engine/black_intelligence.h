#pragma once
#include "scene.h"
#include <array>
#include <cstdint>
#include <thread>

namespace black::intelligence {
// In-process preview contract, not a wire layout or a stable binary ABI.
// The host owns authorization and transport. A session ID is not a credential.
inline constexpr std::uint32_t kProtocolV1=1;
inline constexpr std::size_t kMaxSceneRecordsV1=64;
inline constexpr std::size_t kMaxPendingV1=16;

enum class ErrorV1 : std::uint8_t {
    ok, disabled, wrongThread, wrongSession, unsupportedVersion, replay,
    denied, stale, invalidArgument, invalidTarget, queueFull, noPending,
    notApproved, resourceFailure, unsupported
};
enum class CapabilityV1 : std::uint32_t {
    sceneRead=1u, sceneDiagnostics=2u, transformProposal=4u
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
struct TransformRequestV1 {
    std::uint64_t sceneIdentity=0,sceneRevision=0;
    EntityHandle target{};
    math::Mat4 world{};
};
struct ProposalTicketV1 {std::uint64_t session=0,id=0;};
struct ProposalV1 {
    std::uint64_t session=0,id=0,sceneIdentity=0,sceneRevision=0;
    EntityHandle target{};
    math::Mat4 before{},after{};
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
    ErrorV1 ProposeTransform(const RequestV1&,const Scene&,const TransformRequestV1&,ProposalTicketV1&) noexcept;
    // Host-only calls: a provider may propose but must not be given these
    // methods by an adapter. Approval binds to the exact immutable proposal.
    ErrorV1 InspectProposal(const Scene&,ProposalTicketV1,ProposalV1&) noexcept;
    ErrorV1 Approve(const Scene&,const ProposalV1&) noexcept;
    ErrorV1 Dispatch(Scene&,std::uint64_t session,std::uint64_t proposalId) noexcept;
private:
    struct Pending {ProposalV1 proposal{}; bool used=false,approved=false;};
    const std::thread::id owner_=std::this_thread::get_id();
    std::uint64_t session_=0,sceneIdentity_=0,lastSequence_=0;
    GrantsV1 grants_{};
    std::array<Pending,kMaxPendingV1> pending_{};
    bool OnOwner() const noexcept;
    ErrorV1 CheckOwnerScene(const Scene&) const noexcept;
    ErrorV1 Admit(const RequestV1&,const Scene&,bool mutation) noexcept;
    Pending* Find(std::uint64_t session,std::uint64_t id) noexcept;
};
} // namespace black::intelligence
