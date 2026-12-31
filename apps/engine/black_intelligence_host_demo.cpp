#include "black_intelligence_provider.h"
#include <iostream>
#include <memory>
#include <string_view>

using namespace black;
using namespace black::intelligence;
template<class T> concept ProviderHasApproval = requires(T& p,const Scene& s,const ProposalV1& m){p.Approve(s,m);};
template<class T> concept ProviderHasDispatch = requires(T& p,Scene& s){p.Dispatch(s,1,1);};
static_assert(!ProviderHasApproval<ProviderEndpointV1>);
static_assert(!ProviderHasDispatch<ProviderEndpointV1>);

int main(int argc,char** argv){
    // Explicit deterministic disposable fixture; no live project/API access.
    if(argc!=2||std::string_view(argv[1])!="--approved-fixture"){
        std::cerr<<"This independent host demo requires explicit --approved-fixture\n";return 2;
    }
    Scene scene;auto mesh=std::make_shared<MeshData>();
    mesh->vertices={{{0,0,0},{1,1,1}},{{1,0,0},{1,1,1}},{{0,1,0},{1,1,1}}};
    mesh->indices={0,1,2};const auto actor=scene.Add(MeshInstance{mesh});if(!actor)return 1;
    SessionV1 session;std::uint64_t id=0;
    if(session.Open(scene,{true,true},id)!=ErrorV1::ok)return 1;
    ScenePageV1 snapshot;ProposalTicketV1 ticket;
    // Provider-facing API only: read and submit a typed proposal.
    {
        ProviderEndpointV1 endpoint(session,scene);
        CapabilitiesV1 caps;
        if(endpoint.Capabilities(caps)!=ErrorV1::ok||
           endpoint.ReadScene({kProtocolV1,id,1},{},1,snapshot)!=ErrorV1::ok||snapshot.count!=1)return 1;
        auto world=snapshot.records[0].world;world.at(3,0)=2.f;
        if(endpoint.ProposeTransform({kProtocolV1,id,2},
           {snapshot.cursor.identity,snapshot.cursor.revision,actor,world},ticket)!=ErrorV1::ok)return 1;
    }
    const auto rev=scene.Revision();math::Mat4 world;
    if(!scene.GetTransform(actor,world)||world.at(3,0)!=0||
       session.Dispatch(scene,id,ticket.id)!=ErrorV1::notApproved||scene.Revision()!=rev)return 1;
    // Trusted host observes and independently authorizes this known demo
    // request. The provider endpoint has no approval or dispatch operation.
    ProposalV1 observed;
    if(session.InspectProposal(scene,ticket,observed)!=ErrorV1::ok||observed.target!=actor||
       observed.before.at(3,0)!=0||observed.after.at(3,0)!=2.f)return 1;
    if(session.Approve(scene,observed)!=ErrorV1::ok||session.Dispatch(scene,id,ticket.id)!=ErrorV1::ok||
       !scene.GetTransform(actor,world)||world.at(3,0)!=2.f)return 1;
    // Host-owned one-step undo using the exact observation, not a provider call.
    if(!scene.UpdateTransform(actor,observed.before)||!scene.GetTransform(actor,world)||world.at(3,0)!=0)return 1;
    if(session.Revoke()!=ErrorV1::ok)return 1;
    ProviderEndpointV1 closed(session,scene);
    if(closed.ReadScene({kProtocolV1,id,3},{},1,snapshot)!=ErrorV1::disabled)return 1;
    std::cout<<"PASS: independent host fixture, provider-only proposal, host approval, exact undo and disconnect\n";
    return 0;
}
