#include "black_intelligence.h"
#include "renderer.h"
#include "black_echo.h"
#include <algorithm>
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
        a.before.values==b.before.values&&a.after.values==b.after.values&&
        a.kind==b.kind&&a.primitive==b.primitive&&a.color==b.color&&
        a.sunBefore==b.sunBefore&&a.sunAfter==b.sunAfter;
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
    session_=sceneIdentity_=lastSequence_=0;grants_={};pending_={};rendererMetrics_.reset();echoMetrics_.reset();return ErrorV1::ok;
}
ErrorV1 SessionV1::Capabilities(CapabilitiesV1& output)const noexcept{
    if(!OnOwner())return ErrorV1::wrongThread;
    CapabilitiesV1 next;
    constexpr auto read=Bit(CapabilityV1::sceneRead)|Bit(CapabilityV1::sceneDiagnostics)|Bit(CapabilityV1::lightingRead);
    constexpr auto mutate=Bit(CapabilityV1::transformProposal)|Bit(CapabilityV1::primitiveCreationProposal)|Bit(CapabilityV1::sunProposal);
    next.supported=read|mutate|Bit(CapabilityV1::rendererDiagnostics)|Bit(CapabilityV1::echoDiagnostics);
    if(session_&&grants_.read){
        next.granted|=read;
        if(rendererMetrics_)next.granted|=Bit(CapabilityV1::rendererDiagnostics);
        if(echoMetrics_)next.granted|=Bit(CapabilityV1::echoDiagnostics);
    }
    if(session_&&grants_.mutate)next.granted|=mutate;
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
ErrorV1 SessionV1::ReadLighting(const RequestV1& r,const Scene& scene,horizon::SceneLightingV1& out)noexcept{
    auto err=Admit(r,scene,false);if(err!=ErrorV1::ok)return err;
    out=scene.LightingV1();return ErrorV1::ok;
}
ErrorV1 SessionV1::PublishRendererDiagnostics(const Scene& scene,const RendererDiagnostics& d)noexcept{
    auto err=CheckOwnerScene(scene);if(err!=ErrorV1::ok)return err;
    if(!grants_.read)return ErrorV1::denied;
    if(!d.frameSerial||!d.runtimeCapabilities.devicePresent)return ErrorV1::unsupported;
    if(d.gpuTimestampCount>d.gpuTimestampResults.size())return ErrorV1::invalidArgument;
    RendererMetricsV1 next;next.sceneIdentity=sceneIdentity_;next.sceneRevision=scene.Revision();
    next.frameSerial=d.frameSerial;next.submissionSerial=d.lastSubmittedSerial;
    next.directDrawCalls=d.directDrawCalls;next.instancedDrawCalls=d.instancedDrawCalls;
    next.indirectDrawCalls=d.gpuIndirectDrawCalls;next.horizonLitDrawCalls=d.blackHorizonLitDrawCalls;
    next.backendApi=static_cast<std::uint32_t>(d.runtimeCapabilities.api);
    next.backendTier=static_cast<std::uint32_t>(d.runtimeCapabilities.tier);
    next.runtimeFeatures=d.runtimeCapabilities.features;
    next.offlineShaderHits=d.shaderStartup.offlineShaderHits;
    next.onlineShaderCompileCalls=d.shaderStartup.onlineCompileCalls;
    next.offlineShadersVerified=d.shaderStartup.offlineVerified;
    next.blackMeshStreamingFailures=d.blackMeshStreamingFailureCount;
    next.lodSourceTriangles=d.blackMeshLodSourceTriangles;next.lodSelectedTriangles=d.blackMeshLodSelectedTriangles;
    next.streamingGpuResidentBytes=d.blackMeshStreamingGpuResidentBytes;
    next.transientTextureBytes=d.transientTextureBytes;
    next.frameGraphEnabled=d.frameGraphEnabled;next.streamingEnabled=d.blackMeshStreamingEnabled;
    if(d.cpuRenderTotalNanoseconds)next.cpuRenderNanoseconds=d.cpuRenderTotalNanoseconds;
    if(d.gpuTimingAvailable){
        if(d.gpuTimestampSerial){
            next.gpuTimestampSerial=d.gpuTimestampSerial;
            next.gpuFrameNanoseconds=d.gpuTimeNanoseconds;
        }
        for(std::uint32_t i=0;i<d.gpuTimestampCount;++i){
            const auto& ts=d.gpuTimestampResults[i];
            if(!ts.submissionSerial)continue;
            next.passes[next.passCount++]={static_cast<std::uint32_t>(ts.scope),ts.submissionSerial,ts.durationNanoseconds};
        }
    }
    rendererMetrics_=next;return ErrorV1::ok;
}
ErrorV1 SessionV1::ReadRendererDiagnostics(const RequestV1& r,const Scene& scene,RendererMetricsV1& out)noexcept{
    auto err=Admit(r,scene,false);if(err!=ErrorV1::ok)return err;
    if(!rendererMetrics_)return ErrorV1::unsupported;
    if(rendererMetrics_->sceneRevision!=scene.Revision())return ErrorV1::stale;
    out=*rendererMetrics_;return ErrorV1::ok;
}
ErrorV1 SessionV1::PublishEchoDiagnostics(const Scene& scene,const echo::MixerV1& mixer)noexcept{
    auto err=CheckOwnerScene(scene);if(err!=ErrorV1::ok)return err;
    if(!grants_.read)return ErrorV1::denied;
    const auto rate=mixer.SampleRate(),capacity=mixer.Capacity(),voices=mixer.ActiveVoiceCount();
    if(rate<echo::kMinSampleRateV1||rate>echo::kMaxSampleRateV1||!capacity||
       capacity>echo::kMaxVoicesV1||voices>capacity)return ErrorV1::unsupported;
    echoMetrics_=EchoMetricsV1{sceneIdentity_,scene.Revision(),rate,capacity,voices};return ErrorV1::ok;
}
ErrorV1 SessionV1::ReadEchoDiagnostics(const RequestV1& r,const Scene& scene,EchoMetricsV1& out)noexcept{
    auto err=Admit(r,scene,false);if(err!=ErrorV1::ok)return err;
    if(!echoMetrics_)return ErrorV1::unsupported;
    if(echoMetrics_->sceneRevision!=scene.Revision())return ErrorV1::stale;
    out=*echoMetrics_;return ErrorV1::ok;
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
    ProposalV1 next;next.session=session_;next.id=r.sequence;next.sceneIdentity=sceneIdentity_;
    next.sceneRevision=req.sceneRevision;next.target=req.target;next.before=before;next.after=req.world;
    return Enqueue(next,out);
}
ErrorV1 SessionV1::Enqueue(const ProposalV1& proposal,ProposalTicketV1& out)noexcept{
    for(auto& p:pending_)if(p.used&&p.proposal.sceneRevision!=proposal.sceneRevision)p={};
    for(auto& p:pending_)if(!p.used){
        p.proposal=proposal;p.used=true;p.approved=false;out={proposal.session,proposal.id};return ErrorV1::ok;
    }
    return ErrorV1::queueFull;
}
ErrorV1 SessionV1::ProposeCreatePrimitive(const RequestV1& r,const Scene& scene,
    const CreatePrimitiveRequestV1& req,ProposalTicketV1& out)noexcept{
    auto err=Admit(r,scene,true);if(err!=ErrorV1::ok)return err;
    if(req.sceneIdentity!=sceneIdentity_||req.sceneRevision!=scene.Revision())return ErrorV1::stale;
    if(req.primitive!=PrimitiveV1::triangle&&req.primitive!=PrimitiveV1::cube)return ErrorV1::unsupported;
    if(!ValidWorld(req.world))return ErrorV1::invalidArgument;
    for(float c:req.color)if(!std::isfinite(c)||c<0.f||c>1.f)return ErrorV1::invalidArgument;
    ProposalV1 next;next.session=session_;next.id=r.sequence;next.sceneIdentity=sceneIdentity_;
    next.sceneRevision=req.sceneRevision;next.kind=MutationKindV1::createPrimitive;
    next.primitive=req.primitive;next.color=req.color;next.after=req.world;
    return Enqueue(next,out);
}
ErrorV1 SessionV1::ProposeSun(const RequestV1& r,const Scene& scene,
    const SunRequestV1& req,ProposalTicketV1& out)noexcept{
    auto err=Admit(r,scene,true);if(err!=ErrorV1::ok)return err;
    if(req.sceneIdentity!=sceneIdentity_||req.sceneRevision!=scene.Revision())return ErrorV1::stale;
    if(!horizon::Validate(req.sun)||req.sun.directional.illuminanceLux>1.0e8f)return ErrorV1::invalidArgument;
    for(float c:req.sun.directional.color)if(c>1.0e8f)return ErrorV1::invalidArgument;
    for(float c:req.sun.directional.directionToLight)if(std::abs(c)>1.0e8f)return ErrorV1::invalidArgument;
    ProposalV1 next;next.session=session_;next.id=r.sequence;next.sceneIdentity=sceneIdentity_;
    next.sceneRevision=req.sceneRevision;next.kind=MutationKindV1::setSun;
    next.sunBefore=scene.LightingV1().sun;next.sunAfter=req.sun;
    return Enqueue(next,out);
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
    if(p->proposal.kind==MutationKindV1::transform&&!scene.IsAlive(p->proposal.target)){*p={};return ErrorV1::invalidTarget;}
    if(p->approved)return ErrorV1::replay;
    p->approved=true;return ErrorV1::ok;
}
ErrorV1 SessionV1::Dispatch(Scene& scene,std::uint64_t session,std::uint64_t id)noexcept{
    MutationResultV1 ignored;return Dispatch(scene,session,id,ignored);
}
ErrorV1 SessionV1::Dispatch(Scene& scene,std::uint64_t session,std::uint64_t id,MutationResultV1& out)noexcept{
    auto err=CheckOwnerScene(scene);if(err!=ErrorV1::ok)return err;
    if(!grants_.mutate)return ErrorV1::denied;
    auto* p=Find(session,id);if(!p)return ErrorV1::noPending;
    if(scene.Revision()!=p->proposal.sceneRevision){*p={};return ErrorV1::stale;}
    if(!p->approved)return ErrorV1::notApproved;
    const auto command=p->proposal;*p={}; // approval is one-shot even on failure
    try{
        EntityHandle entity{};
        switch(command.kind){
        case MutationKindV1::transform:
            if(!scene.IsAlive(command.target)||!scene.UpdateTransform(command.target,command.after))
                return ErrorV1::invalidTarget;
            entity=command.target;break;
        case MutationKindV1::createPrimitive:{
            auto mesh=std::make_shared<MeshData>();
            const auto v=[&](float x,float y,float z){return MeshVertex{{x,y,z},{command.color[0],command.color[1],command.color[2]}};};
            if(command.primitive==PrimitiveV1::triangle){
                mesh->vertices={v(0,0,0),v(1,0,0),v(0,1,0)};mesh->indices={0,1,2};
            }else if(command.primitive==PrimitiveV1::cube){
                mesh->vertices={v(-.5f,-.5f,-.5f),v(.5f,-.5f,-.5f),v(.5f,.5f,-.5f),v(-.5f,.5f,-.5f),
                                v(-.5f,-.5f,.5f),v(.5f,-.5f,.5f),v(.5f,.5f,.5f),v(-.5f,.5f,.5f)};
                mesh->indices={0,2,1,0,3,2,4,5,6,4,6,7,0,1,5,0,5,4,3,7,6,3,6,2,0,4,7,0,7,3,1,2,6,1,6,5};
            }else return ErrorV1::unsupported;
            MeshInstance inst{mesh};inst.world=command.after;
            entity=scene.Add(inst);if(!entity)return ErrorV1::resourceFailure;
            break;
        }
        case MutationKindV1::setSun:{
            auto lighting=scene.LightingV1();lighting.sun=command.sunAfter;
            if(!scene.SetLightingV1(lighting))return ErrorV1::invalidArgument;
            break;
        }
        default:return ErrorV1::unsupported;
        }
        out={command.kind,entity,scene.Revision()};return ErrorV1::ok;
    }catch(const std::bad_alloc&){return ErrorV1::resourceFailure;}
}
} // namespace black::intelligence
