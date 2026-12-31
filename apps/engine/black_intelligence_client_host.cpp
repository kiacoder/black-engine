#include "black_intelligence_provider.h"
#include "black_intelligence_editor_host.h"
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

using namespace black;
using namespace black::intelligence;
using namespace black::app;

// Deliberately disposable, one-process/one-session stdio fixture. Tokens are
// connection-local aliases, not credentials or native handles. No network,
// project files, external executables or arbitrary commands are accepted.
int main(int argc,char** argv){
    const bool permit=argc==2&&std::string_view(argv[1])=="--approve-disposable-fixture";
    if(argc!=1&&!permit)return 2;
    Scene scene;
    auto mesh=std::make_shared<MeshData>();
    mesh->vertices={{{0,0,0},{1,1,1}},{{1,0,0},{1,1,1}},{{0,1,0},{1,1,1}}};
    mesh->indices={0,1,2};
    const auto actor=scene.Add(MeshInstance{mesh});
    EditorOutlinerV1 outliner;EntityEditHistoryV1 history;EditorCommandOwnerV1 owner;
    if(!actor||!outliner.Sync(scene))return 1;
    SessionV1 session;std::uint64_t id=0,seq=0;
    if(session.Open(scene,{true,true},id)!=ErrorV1::ok)return 1;
    ProviderEndpointV1 endpoint(session,scene);
    auto request=[&]{return RequestV1{kProtocolV1,id,++seq};};
    const auto revisions=EditorCommandRevisionsV1{outliner.MetadataRevision(),1,1,1};
    const auto initialRevision=scene.Revision();
    std::optional<ReviewedEditorTransformV1> pending;
    auto reply=[](std::string_view message){std::cout<<message<<'\n'<<std::flush;};
    reply("BE1 READY");
    constexpr std::size_t maxLine=96,maxRequests=16;
    std::size_t count=0;
    bool clean=true;
    for(;;){
        std::string line;char ch=0;
        while(std::cin.get(ch)&&ch!='\n'){
            if(line.size()==maxLine){clean=false;break;}
            line.push_back(ch);
        }
        if(!clean||(!line.empty()&&ch!='\n')){reply("BE1 REFUSED FRAME");clean=false;break;}
        if(!std::cin&&line.empty()){clean=std::cin.eof()&&!std::cin.bad();break;}
        if(++count>maxRequests){reply("BE1 REFUSED LIMIT");clean=false;break;}
        if(!line.empty()&&line.back()=='\r')line.pop_back();
        if(line=="BE1 READ"){
            ScenePageV1 page;
            if(endpoint.ReadScene(request(),{},1,page)!=ErrorV1::ok||page.count!=1||
                page.records[0].entity!=actor||page.records[0].world.at(3,0)!=0.f||
                scene.Revision()!=initialRevision||history.CanUndo())return 1;
            reply("BE1 STATE object-A x=0 undo=0");
        }else if(line=="BE1 PROPOSE object-A x=2"){
            if(pending){reply("BE1 REFUSED PENDING");continue;}
            auto world=math::Identity();world.at(3,0)=2.f;
            ProposalTicketV1 ticket;
            if(endpoint.ProposeTransform(request(),{scene.IdentityV1(),scene.Revision(),actor,world},ticket)!=ErrorV1::ok)return 1;
            ReviewedEditorTransformV1 review;
            if(ObserveEditorTransform(session,scene,outliner,owner,revisions,true,ticket,review)!=ErrorV1::ok)return 1;
            pending=review;
            reply("BE1 PROPOSED pending");
        }else{
            reply("BE1 REFUSED COMMAND");
        }
    }
    // A client cannot approve via stdin: the only approval policy is the
    // trusted launch-time flag for this exact synthetic transform, applied
    // after the client half-closes the request stream. On malformed framing,
    // oversized input, or request-limit violation, revoke without approval.
    if(clean&&permit&&pending){
        const auto& p=pending->proposal;
        auto expected=math::Identity();expected.at(3,0)=2.f;
        if(p.target!=actor||p.before.values!=math::Identity().values||
            p.after.values!=expected.values||p.sceneRevision!=initialRevision)return 1;
        if(ApplyReviewedEditorTransform(session,scene,outliner,history,owner,revisions,true,*pending)!=ErrorV1::ok)return 1;
        math::Mat4 actual;
        if(!scene.GetTransform(actor,actual)||actual.values!=expected.values||history.Size()!=1)return 1;
        reply("BE1 HOST APPROVED x=2 undo=1");
        if(history.Undo(scene)!=EditorResult::Applied||!scene.GetTransform(actor,actual)||
            actual.values!=math::Identity().values||!history.CanRedo())return 1;
        reply("BE1 HOST UNDID x=0 redo=1");
    }else{
        if(scene.Revision()!=initialRevision||history.CanUndo())return 1;
        reply("BE1 HOST DECLINED x=0 undo=0");
    }
    if(session.Revoke()!=ErrorV1::ok)return 1;
    reply("BE1 CLOSED");
    return 0;
}
