#include "black_intelligence_provider.h"
#include "black_intelligence_editor_host.h"
#include <iostream>
#include <memory>
#include <string_view>
#include <thread>

using namespace black;
using namespace black::intelligence;
using namespace black::app;
template<class T> concept ProviderHasApproval = requires(T& p,const Scene& s,const ProposalV1& m){p.Approve(s,m);};
template<class T> concept ProviderHasDispatch = requires(T& p,Scene& s){p.Dispatch(s,1,1);};
static_assert(!ProviderHasApproval<ProviderEndpointV1>);
static_assert(!ProviderHasDispatch<ProviderEndpointV1>);

int main(int argc,char** argv){
    // Explicit deterministic disposable fixture; no live project/API access.
    if(argc!=2||std::string_view(argv[1])!="--approved-fixture"){
        std::cerr<<"This independent host demo requires explicit --approved-fixture\n";return 2;
    }
    unsigned checks=0,failed=0;
    auto check=[&](bool ok,const char* label){++checks;if(!ok){++failed;std::cerr<<"FAIL: "<<label<<'\n';}};
    Scene scene;auto mesh=std::make_shared<MeshData>();
    mesh->vertices={{{0,0,0},{1,1,1}},{{1,0,0},{1,1,1}},{{0,1,0},{1,1,1}}};
    mesh->indices={0,1,2};const auto actor=scene.Add(MeshInstance{mesh});
    const auto sibling=scene.Add(MeshInstance{mesh});
    EditorOutlinerV1 outliner;EntityEditHistoryV1 history;EditorCommandOwnerV1 owner,foreign;
    if(!actor||!sibling||!outliner.Sync(scene))return 1;
    SessionV1 session;std::uint64_t id=0;
    if(session.Open(scene,{true,true},id)!=ErrorV1::ok)return 1;
    ProviderEndpointV1 endpoint(session,scene);
    std::uint64_t seq=0;auto request=[&]{return RequestV1{kProtocolV1,id,++seq};};
    auto revisions=[&]{return EditorCommandRevisionsV1{outliner.MetadataRevision(),1,2,3};};
    ScenePageV1 snapshot;ProposalTicketV1 ticket;
    check(endpoint.ReadScene(request(),{},2,snapshot)==ErrorV1::ok&&snapshot.count==2,"provider reads actual editor scene");
    auto world=snapshot.records[0].world;world.at(3,0)=2.f;
    auto propose=[&](EntityHandle target,const math::Mat4& w){
        return endpoint.ProposeTransform(request(),{scene.IdentityV1(),scene.Revision(),target,w},ticket);
    };
    check(propose(actor,world)==ErrorV1::ok,"provider submits typed edit");
    const auto rev=scene.Revision();
    check(session.Dispatch(scene,id,ticket.id)==ErrorV1::notApproved&&scene.Revision()==rev&&!history.CanUndo(),
          "proposal cannot mutate scene or undo");
    ReviewedEditorTransformV1 review;
    check(ObserveEditorTransform(session,scene,outliner,owner,revisions(),true,ticket,review)==ErrorV1::ok&&
          review.proposal.target==actor&&review.proposal.before.at(3,0)==0&&review.proposal.after.at(3,0)==2.f,
          "trusted host observes exact transform");
    auto apply=[&](const ReviewedEditorTransformV1& observed){
        return ApplyReviewedEditorTransform(session,scene,outliner,history,owner,revisions(),true,observed);
    };
    auto forged=review;forged.proposal.after.at(3,0)=9.f;
    check(apply(forged)==ErrorV1::invalidArgument&&scene.Revision()==rev&&history.Size()==0,
          "altered review cannot gain approval or history");
    auto stale=revisions();++stale.project;
    check(ApplyReviewedEditorTransform(session,scene,outliner,history,owner,stale,true,review)==ErrorV1::stale&&
          ApplyReviewedEditorTransform(session,scene,outliner,history,foreign,revisions(),true,review)==ErrorV1::stale&&
          ApplyReviewedEditorTransform(session,scene,outliner,history,owner,revisions(),false,review)==ErrorV1::stale&&
          scene.Revision()==rev&&!history.CanUndo(),"stale, foreign or busy editor refuses review");
    ErrorV1 wrongThread=ErrorV1::ok;
    const auto threadRevisions=revisions();
    std::thread nonOwner([&]{wrongThread=ApplyReviewedEditorTransform(session,scene,outliner,history,owner,threadRevisions,true,review);});nonOwner.join();
    check(wrongThread==ErrorV1::wrongThread&&scene.Revision()==rev&&!history.CanUndo(),"non-owner thread rejected before editor access");
    // This fixture explicitly authorizes only the inspected disposable edit.
    check(apply(review)==ErrorV1::ok&&history.Size()==1&&history.CanUndo(),"approved edit recorded in actual editor history");
    math::Mat4 actual,other;
    check(scene.GetTransform(actor,actual)&&actual.values==world.values&&scene.GetMesh(actor)==mesh&&
          scene.GetTransform(sibling,other)&&other.at(3,0)==0&&scene.GetMesh(sibling)==mesh,"exact selected transform only");
    check(history.Undo(scene)==EditorResult::Applied&&scene.GetTransform(actor,actual)&&actual.values==review.proposal.before.values&&
          history.CanRedo(),"actual editor undo");
    check(history.Redo(scene)==EditorResult::Applied&&scene.GetTransform(actor,actual)&&actual.values==world.values,"actual editor redo");
    check(apply(review)==ErrorV1::stale&&history.Size()==1,"old review cannot replay after undo or redo");
    // Metadata review becomes stale without a Scene revision change.
    auto next=world;next.at(3,1)=4.f;
    check(propose(actor,next)==ErrorV1::ok&&ObserveEditorTransform(session,scene,outliner,owner,revisions(),true,ticket,review)==ErrorV1::ok,
          "next exact review");
    check(outliner.Rename(scene,actor,L"Reviewed actor")&&apply(review)==ErrorV1::stale&&history.Size()==1&&
          scene.GetTransform(actor,actual)&&actual.values==world.values,"metadata edit invalidates review");
    check(outliner.SetParents(scene,std::span{&sibling,1},actor),"actual editor hierarchy");
    check(propose(actor,next)==ErrorV1::ok&&ObserveEditorTransform(session,scene,outliner,owner,revisions(),true,ticket,review)==ErrorV1::unsupported,
          "group parent must use hierarchy-aware editor transaction");
    check(propose(sibling,next)==ErrorV1::ok&&ObserveEditorTransform(session,scene,outliner,owner,revisions(),true,ticket,review)==ErrorV1::unsupported,
          "group member not exposed through isolated transform lane");
    check(outliner.SetParents(scene,std::span{&sibling,1},{})&&propose(actor,next)==ErrorV1::ok&&
          ObserveEditorTransform(session,scene,outliner,owner,revisions(),true,ticket,review)==ErrorV1::ok,"isolated entity review restored");
    check(session.Revoke()==ErrorV1::ok&&apply(review)==ErrorV1::disabled&&history.Size()==1&&
          scene.GetTransform(actor,actual)&&actual.values==world.values,"disconnect revokes pending approval; history unchanged");
    check(endpoint.ReadScene(request(),{},1,snapshot)==ErrorV1::disabled,"provider disconnected");
    if(failed)return 1;
    std::cout<<"PASS: independent host fixture, provider-only proposal, host approval, exact undo and disconnect; "
             <<checks<<"/"<<checks<<" editor model checks including redo, provenance, hierarchy guard and history\n";
    return 0;
}
