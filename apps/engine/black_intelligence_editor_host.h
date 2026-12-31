#pragma once
#include "black_intelligence.h"
#include "scene_editor_command_provenance.h"
#include "scene_editor_outliner.h"

namespace black::app {
// Trusted host-only bridge to the editor model, not a provider endpoint.
// The host owns the review UI, EditorCommandOwner, live outliner and history.
// Only isolated existing entities are accepted; hierarchy-aware edits must
// go through the editor's group transaction rather than direct Scene dispatch.
struct ReviewedEditorTransformV1 {
    intelligence::ProposalV1 proposal{};
    EditorCommandObservationV1 observation{};
};
inline bool IsolatedEditorEntity(const Scene& scene,const EditorOutlinerV1& outliner,
                                 EntityHandle target)noexcept{
    return target&&!outliner.Parent(target)&&
        outliner.CanRemoveGroup(scene,std::span{&target,1});
}
inline intelligence::ErrorV1 ObserveEditorTransform(
    intelligence::SessionV1& session,const Scene& scene,const EditorOutlinerV1& outliner,
    const EditorCommandOwnerV1& owner,EditorCommandRevisionsV1 revisions,bool editorIdle,
    intelligence::ProposalTicketV1 ticket,ReviewedEditorTransformV1& output)noexcept{
    using intelligence::ErrorV1;
    intelligence::CapabilitiesV1 caps;
    if(const auto status=session.Capabilities(caps);status!=ErrorV1::ok)return status;
    if(!editorIdle||revisions.metadata!=outliner.MetadataRevision())return ErrorV1::stale;
    ReviewedEditorTransformV1 next;
    const auto error=session.InspectProposal(scene,ticket,next.proposal);
    if(error!=ErrorV1::ok)return error;
    const auto& p=next.proposal;
    if(p.kind!=intelligence::MutationKindV1::transform||!IsolatedEditorEntity(scene,outliner,p.target))
        return ErrorV1::unsupported;
    if(!ValidEditorWorld(p.before)||!ValidEditorWorld(p.after)||p.before.values==p.after.values)
        return ErrorV1::invalidArgument;
    next.observation=owner.Observe(scene,revisions,p.target);
    if(owner.Inspect(next.observation,scene,revisions,p.target)!=EditorCommandValidityV1::Current)
        return ErrorV1::stale;
    output=next;return ErrorV1::ok;
}
// Call only after the host has independently presented and authorized the
// exact reviewed proposal. No provider can call this through its facade.
inline intelligence::ErrorV1 ApplyReviewedEditorTransform(
    intelligence::SessionV1& session,Scene& scene,const EditorOutlinerV1& outliner,
    EntityEditHistoryV1& history,const EditorCommandOwnerV1& owner,
    EditorCommandRevisionsV1 revisions,bool editorIdle,const ReviewedEditorTransformV1& review){
    using intelligence::ErrorV1;
    intelligence::CapabilitiesV1 caps;
    if(const auto status=session.Capabilities(caps);status!=ErrorV1::ok)return status;
    const auto& p=review.proposal;
    if(!editorIdle||revisions.metadata!=outliner.MetadataRevision()||
       owner.Inspect(review.observation,scene,revisions,p.target)!=EditorCommandValidityV1::Current)
        return ErrorV1::stale;
    if(p.kind!=intelligence::MutationKindV1::transform||!IsolatedEditorEntity(scene,outliner,p.target))
        return ErrorV1::unsupported;
    const auto mesh=scene.GetMesh(p.target);
    if(!mesh||mesh->vertices.empty())return ErrorV1::invalidTarget;
    const auto before=ReadEntity(scene,p.target);
    if(!before||before->world.values!=p.before.values)return ErrorV1::stale;
    auto after=*before;after.world=p.after;
    ErrorV1 result=ErrorV1::ok;
    const auto edit=history.ApplyPreparedSingleTransform(scene,*before,after,[&]()noexcept{
        result=session.Approve(scene,p);
        if(result!=ErrorV1::ok)return false;
        result=session.Dispatch(scene,p.session,p.id);
        return result==ErrorV1::ok;
    });
    if(result!=ErrorV1::ok)return result;
    switch(edit){
        case EditorResult::Applied:return ErrorV1::ok;
        case EditorResult::Budget:return ErrorV1::resourceFailure;
        case EditorResult::Stale:return ErrorV1::stale;
        default:return ErrorV1::invalidArgument;
    }
}
} // namespace black::app
