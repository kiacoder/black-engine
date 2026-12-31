#include "black_intelligence.h"
#include <atomic>
#include <cmath>
#include <limits>
#include <new>

namespace black::intelligence {
namespace {
std::atomic<std::uint64_t> nextSession{1};
std::uint64_t NewSession() noexcept {
    auto id=nextSession.load(std::memory_order_relaxed);
    while(id!=std::numeric_limits<std::uint64_t>::max()){
        if(nextSession.compare_exchange_weak(id,id+1,std::memory_order_relaxed))return id;
    }
    return 0;
}
constexpr std::uint32_t Bit(CapabilityV1 c) noexcept{return static_cast<std::uint32_t>(c);}
bool ValidWorld(const math::Mat4& m) noexcept {
    // First-stage provider boundary is intentionally narrower than Scene:
    // bounded finite affine matrices only; projective matrices are unsupported.
    for(float v:m.values)if(!std::isfinite(v)||std::abs(v)>1.0e8f)return false;
    return m.at(0,3)==0.f&&m.at(1,3)==0.f&&m.at(2,3)==0.f&&m.at(3,3)==1.f;
}
bool SameProposal(const ProposalV1& a,const ProposalV1& b) noexcept {
    return a.session==b.session&&a.id==b.id&&a.sceneIdentity==b.sceneIdentity&&
        a.sceneRevision==b.sceneRevision&&a.target==b.target&&
        a.before.values==b.before.values&&a.after.values==b.after.values;
}
}
bool SessionV1::OnOwner()const noexcept{return std::this_thread::get_id()==owner_;}
ErrorV1 SessionV1::Open(const Scene& scene,GrantsV1 grants,std::uint64_t& session)noexcept{
    if(!OnOwner())return ErrorV1::wrongThread;
    if(session_)return ErrorV1::invalidArgument;
    if(!grants.read&&!grants.mutate)return ErrorV1::denied;
    const auto id=NewSession();if(!id)return ErrorV1::resourceFailure;
    session_=id;sceneIdentity_=scene.IdentityV1();grants_=grants;lastSequence_=0;
    pending_={};session=id;return ErrorV1::ok;
}
ErrorV1 SessionV1::Revoke()noexcept{
    if(!OnOwner())return ErrorV1::wrongThread;
    session_=sceneIdentity_=lastSequence_=0;grants_={};pending_={};return ErrorV1::ok;
}
ErrorV1 SessionV1::Capabilities(CapabilitiesV1& output)const noexcept{
    if(!OnOwner())return ErrorV1::wrongThread;
    CapabilitiesV1 next;
    next.supported=Bit(CapabilityV1::sceneRead)|Bit(CapabilityV1::sceneDiagnostics)|Bit(CapabilityV1::transformProposal);
    if(session_&&grants_.read)next.granted|=Bit(CapabilityV1::sceneRead)|Bit(CapabilityV1::sceneDiagnostics);
    if(session_&&grants_.mutate)next.granted|=Bit(CapabilityV1::transformProposal);
    output=next;return ErrorV1::ok;
}
ErrorV1 SessionV1::CheckOwnerScene(const Scene& scene)const noexcept{
    if(!OnOwner())return ErrorV1::wrongThread;
    if(!session_)return ErrorV1::disabled;
    return scene.IdentityV1()==sceneIdentity_?ErrorV1::ok:ErrorV1::stale;
}
ErrorV1 SessionV1::Admit(const RequestV1& r,const Scene& scene,bool mutation)noexcept{
    auto err=CheckOwnerScene(scene);if(err!=ErrorV1::ok)return err;
    if(r.protocol!=kProtocolV1)return ErrorV1::unsupportedVersion;
    if(r.session!=session_)return ErrorV1::wrongSession;
    if(!r.sequence||r.sequence<=lastSequence_)return ErrorV1::replay;
    // A correctly associated envelope is single-use even if its body or
    // grant is rejected. No retry with an altered body under the same ID.
    lastSequence_=r.sequence;
    return (mutation?grants_.mutate:grants_.read)?ErrorV1::ok:ErrorV1::denied;
}
ErrorV1 SessionV1::ReadScene(const RequestV1& r,const Scene& scene,SceneCursorV1 cursor,
                             std::uint32_t limit,ScenePageV1& out)noexcept{
    auto err=Admit(r,scene,false);if(err!=ErrorV1::ok)return err;
    if(!limit||limit>kMaxSceneRecordsV1)return ErrorV1::invalidArgument;
    const auto revision=scene.Revision();
    if((cursor.identity||cursor.revision||cursor.nextSlot)&&
       (cursor.identity!=sceneIdentity_||cursor.revision!=revision))return ErrorV1::stale;
    if(cursor.nextSlot>scene.SlotCapacity())return ErrorV1::invalidArgument;
    ScenePageV1 next;next.cursor={sceneIdentity_,revision,0};
    const bool exhausted=scene.VisitEntitiesV1([&](EntityHandle h,const auto& owner,const math::Mat4& world){
        if(h.index<cursor.nextSlot)return true;
        if(next.count==limit){next.more=true;next.cursor.nextSlot=h.index;return false;}
        auto& dst=next.records[next.count++];
        dst={h,world,static_cast<std::uint32_t>(owner->indices.size()/3u),bool(owner->material),scene.IsBlackMeshLodEnabled(h)};
        return true;
    });
    if((!exhausted&&!next.more)||scene.Revision()!=revision||scene.IdentityV1()!=sceneIdentity_)return ErrorV1::stale;
    if(!next.more)next.cursor.nextSlot=static_cast<std::uint32_t>(scene.SlotCapacity());
    out=next;return ErrorV1::ok;
}
ErrorV1 SessionV1::ReadDiagnostics(const RequestV1& r,const Scene& scene,SceneDiagnosticsV1& out)noexcept{
    auto err=Admit(r,scene,false);if(err!=ErrorV1::ok)return err;
    out={sceneIdentity_,scene.Revision(),scene.StructureRevision(),scene.TransformRevision(),
         scene.MeshRevision(),scene.LodRevision(),scene.LightingRevision(),scene.Size(),
         scene.LocalLightsV1().size(),scene.LightingV1().sun.enabled};
    return ErrorV1::ok;
}
SessionV1::Pending* SessionV1::Find(std::uint64_t session,std::uint64_t id)noexcept{
    if(session!=session_)return nullptr;
    for(auto& p:pending_)if(p.used&&p.proposal.id==id)return &p;
    return nullptr;
}
ErrorV1 SessionV1::ProposeTransform(const RequestV1& r,const Scene& scene,
                                    const TransformRequestV1& req,ProposalTicketV1& out)noexcept{
    auto err=Admit(r,scene,true);if(err!=ErrorV1::ok)return err;
    if(req.sceneIdentity!=sceneIdentity_||req.sceneRevision!=scene.Revision())return ErrorV1::stale;
    if(!ValidWorld(req.world))return ErrorV1::invalidArgument;
    math::Mat4 before;
    if(!scene.GetTransform(req.target,before))return ErrorV1::invalidTarget;
    for(auto& p:pending_)if(p.used&&p.proposal.sceneRevision!=req.sceneRevision)p={};
    for(auto& p:pending_)if(!p.used){
        p.proposal={session_,r.sequence,sceneIdentity_,req.sceneRevision,req.target,before,req.world};
        p.used=true;p.approved=false;out={session_,r.sequence};return ErrorV1::ok;
    }
    return ErrorV1::queueFull;
}
ErrorV1 SessionV1::InspectProposal(const Scene& scene,ProposalTicketV1 ticket,ProposalV1& out)noexcept{
    auto err=CheckOwnerScene(scene);if(err!=ErrorV1::ok)return err;
    if(!grants_.mutate)return ErrorV1::denied;
    auto* p=Find(ticket.session,ticket.id);if(!p)return ErrorV1::noPending;
    if(scene.Revision()!=p->proposal.sceneRevision){*p={};return ErrorV1::stale;}
    out=p->proposal;return ErrorV1::ok;
}
ErrorV1 SessionV1::Approve(const Scene& scene,const ProposalV1& proposal)noexcept{
    auto err=CheckOwnerScene(scene);if(err!=ErrorV1::ok)return err;
    if(!grants_.mutate)return ErrorV1::denied;
    auto* p=Find(proposal.session,proposal.id);if(!p)return ErrorV1::noPending;
    if(!SameProposal(p->proposal,proposal))return ErrorV1::invalidArgument;
    if(scene.Revision()!=p->proposal.sceneRevision){*p={};return ErrorV1::stale;}
    if(!scene.IsAlive(p->proposal.target)){*p={};return ErrorV1::invalidTarget;}
    if(p->approved)return ErrorV1::replay;
    p->approved=true;return ErrorV1::ok;
}
ErrorV1 SessionV1::Dispatch(Scene& scene,std::uint64_t session,std::uint64_t id)noexcept{
    auto err=CheckOwnerScene(scene);if(err!=ErrorV1::ok)return err;
    if(!grants_.mutate)return ErrorV1::denied;
    auto* p=Find(session,id);if(!p)return ErrorV1::noPending;
    if(scene.Revision()!=p->proposal.sceneRevision){*p={};return ErrorV1::stale;}
    if(!p->approved)return ErrorV1::notApproved;
    const auto command=p->proposal;*p={}; // approval is one-shot even on failure
    if(!scene.IsAlive(command.target))return ErrorV1::invalidTarget;
    try{
        return scene.UpdateTransform(command.target,command.after)?ErrorV1::ok:ErrorV1::invalidTarget;
    }catch(const std::bad_alloc&){return ErrorV1::resourceFailure;}
}
} // namespace black::intelligence
