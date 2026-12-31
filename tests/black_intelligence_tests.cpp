#include "black_intelligence.h"
#include "renderer.h"
#include "black_echo.h"
#include <iostream>
#include <limits>
#include <memory>
#include <thread>
using namespace black;
using namespace black::intelligence;
int main(){
    unsigned checks=0,failed=0;
    auto check=[&](bool ok,const char* label){++checks;if(!ok){++failed;std::cerr<<"FAIL: "<<label<<'\n';}};
    Scene scene;
    auto mesh=std::make_shared<MeshData>();mesh->vertices={{{0,0,0},{1,1,1}},{{1,0,0},{1,1,1}},{{0,1,0},{1,1,1}}};mesh->indices={0,1,2};
    auto actor=scene.Add(MeshInstance{mesh});
    for(unsigned i=0;i<70;++i)scene.Add(MeshInstance{mesh});
    check(bool(actor)&&scene.Size()==71,"disposable scene");
    SessionV1 session;
    CapabilitiesV1 caps;std::uint64_t id=0;ScenePageV1 page;
    check(session.Capabilities(caps)==ErrorV1::ok&&caps.granted==0&&caps.supported==255,"disabled capability discovery");
    check(session.ReadScene({},scene,{},1,page)==ErrorV1::disabled,"disabled read");
    check(session.Open(scene,{},id)==ErrorV1::denied&&id==0,"no grant");
    check(session.Open(scene,{true,false},id)==ErrorV1::ok&&id,"explicit read session");
    std::uint64_t seq=0;auto request=[&]{return RequestV1{kProtocolV1,id,++seq};};
    check(session.Capabilities(caps)==ErrorV1::ok&&caps.granted==35,"separate grants");
    check(session.ReadScene(request(),scene,{},65,page)==ErrorV1::invalidArgument,"bounded oversized page refusal");
    check(session.ReadScene(request(),scene,{},64,page)==ErrorV1::ok&&page.count==64&&page.more&&page.records[0].entity==actor,"bounded detached first page");
    const auto first=page;check(session.ReadScene(request(),scene,page.cursor,64,page)==ErrorV1::ok&&page.count==7&&!page.more,"exact continuation");
    SceneDiagnosticsV1 diagnostic;
    check(session.ReadDiagnostics(request(),scene,diagnostic)==ErrorV1::ok&&diagnostic.entities==71&&diagnostic.revision==scene.Revision(),"scene diagnostics");
    auto moved=math::Identity();moved.at(3,0)=3.f;
    TransformRequestV1 transform{scene.IdentityV1(),scene.Revision(),actor,moved};
    ProposalTicketV1 ticket;ProposalV1 proposal;auto rev=scene.Revision();
    check(session.ProposeTransform(request(),scene,transform,ticket)==ErrorV1::denied&&scene.Revision()==rev,"read-only cannot propose");
    auto replay=request();check(session.ReadDiagnostics(replay,scene,diagnostic)==ErrorV1::ok&&session.ReadDiagnostics(replay,scene,diagnostic)==ErrorV1::replay,"replay rejected");
    auto badVersion=request();badVersion.protocol=2;
    check(session.ReadDiagnostics(badVersion,scene,diagnostic)==ErrorV1::unsupportedVersion,"version negotiation");
    auto wrong=request();wrong.session=id+1;
    check(session.ReadDiagnostics(wrong,scene,diagnostic)==ErrorV1::wrongSession,"foreign session");
    const auto oldId=id;check(session.Revoke()==ErrorV1::ok&&session.Open(scene,{false,true},id)==ErrorV1::ok&&id!=oldId,"revocation and fresh session");seq=0;
    check(session.ReadScene(request(),scene,{},1,page)==ErrorV1::denied,"mutation-only cannot read");
    check(session.ProposeTransform(request(),scene,transform,ticket)==ErrorV1::ok&&scene.Revision()==rev,"proposal never mutates");
    check(session.Dispatch(scene,id,ticket.id)==ErrorV1::notApproved&&scene.Revision()==rev,"unapproved dispatch refused");
    check(session.InspectProposal(scene,ticket,proposal)==ErrorV1::ok,"host inspects immutable proposal; provider has ticket only");
    auto altered=proposal;altered.after.at(3,0)=99.f;
    check(session.Approve(scene,altered)==ErrorV1::invalidArgument,"approval binds exact payload");
    check(session.Approve(scene,proposal)==ErrorV1::ok&&session.Approve(scene,proposal)==ErrorV1::replay,"one-shot approval");
    ErrorV1 threaded=ErrorV1::ok;std::thread wrongThread([&]{threaded=session.Dispatch(scene,id,ticket.id);});wrongThread.join();
    check(threaded==ErrorV1::wrongThread&&scene.Revision()==rev,"owner thread only");
    check(session.Dispatch(scene,id,ticket.id)==ErrorV1::ok&&scene.Revision()==rev+1,"approved mutation applied once");
    math::Mat4 actual;scene.GetTransform(actor,actual);
    check(actual.values==moved.values&&session.Dispatch(scene,id,ticket.id)==ErrorV1::noPending,"exact mutation replay blocked");
    check(first.records[0].world.values!=moved.values,"snapshot remains detached");
    transform.sceneRevision=rev;
    check(session.ProposeTransform(request(),scene,transform,ticket)==ErrorV1::stale,"stale proposal");
    transform.sceneRevision=scene.Revision();transform.world.at(0,0)=std::numeric_limits<float>::infinity();
    check(session.ProposeTransform(request(),scene,transform,ticket)==ErrorV1::invalidArgument,"nonfinite transform refused");
    transform.world=moved;transform.world.at(0,3)=1;
    check(session.ProposeTransform(request(),scene,transform,ticket)==ErrorV1::invalidArgument,"nonaffine refused");
    transform.world=moved;transform.target.generation++;
    check(session.ProposeTransform(request(),scene,transform,ticket)==ErrorV1::invalidTarget,"generation handle validated");
    transform.target=actor;rev=scene.Revision();
    for(std::size_t i=0;i<kMaxPendingV1;++i)check(session.ProposeTransform(request(),scene,transform,ticket)==ErrorV1::ok,"bounded queue admission");
    check(session.ProposeTransform(request(),scene,transform,ticket)==ErrorV1::queueFull&&scene.Revision()==rev,"queue full no mutation");
    check(session.InspectProposal(scene,ticket,proposal)==ErrorV1::ok&&session.Approve(scene,proposal)==ErrorV1::ok,"approve queued command");
    check(scene.UpdateTransform(actor,math::Identity())&&session.Dispatch(scene,id,ticket.id)==ErrorV1::stale,"revision changes revoke stale approval");
    transform.sceneRevision=scene.Revision();
    check(session.ProposeTransform(request(),scene,transform,ticket)==ErrorV1::ok,
          "new revision expires stale queue entries");
    check(session.InspectProposal(scene,ticket,proposal)==ErrorV1::ok&&session.Approve(scene,proposal)==ErrorV1::ok,
          "approved pending command before disconnect");
    const auto revokedTicket=ticket;
    check(session.Revoke()==ErrorV1::ok&&session.Dispatch(scene,id,ticket.id)==ErrorV1::disabled,"disconnect clears pending");
    check(session.Open(scene,{true,true},id)==ErrorV1::ok,"reopen");seq=0;
    check(session.Dispatch(scene,revokedTicket.session,revokedTicket.id)==ErrorV1::noPending,
          "approved ticket cannot cross reconnect");
    auto invalidRead=request();ScenePageV1 unchanged=page;
    check(session.ReadScene(invalidRead,scene,{},0,page)==ErrorV1::invalidArgument&&page.count==unchanged.count&&page.cursor.revision==unchanged.cursor.revision,
          "invalid page preserves caller output");
    check(session.ReadScene(invalidRead,scene,{},1,page)==ErrorV1::replay,"malformed admitted sequence cannot be reused");
    auto threadRead=request();std::thread external([&]{threaded=session.ReadScene(threadRead,scene,{},1,page);});external.join();
    check(threaded==ErrorV1::wrongThread&&session.ReadScene(threadRead,scene,{},1,page)==ErrorV1::ok,
          "wrong thread cannot consume a request");

    check(session.ReadScene(request(),scene,{},1,page)==ErrorV1::ok,"new read");
    auto cursor=page.cursor;scene.UpdateTransform(actor,moved);
    check(session.ReadScene(request(),scene,cursor,1,page)==ErrorV1::stale,"stale snapshot cursor refused");
    Scene other=scene;
    check(session.ReadDiagnostics(request(),other,diagnostic)==ErrorV1::stale,"foreign scene lifetime");
    const auto beforeCreation=scene.Size();rev=scene.Revision();
    CreatePrimitiveRequestV1 creation{scene.IdentityV1(),rev,PrimitiveV1::cube,moved,{.25f,.5f,.75f}};
    MutationResultV1 mutation;
    check(session.ProposeCreatePrimitive(request(),scene,creation,ticket)==ErrorV1::ok&&scene.Size()==beforeCreation,"creation proposal detached");
    check(session.Dispatch(scene,id,ticket.id,mutation)==ErrorV1::notApproved,"creation without approval refused");
    check(session.InspectProposal(scene,ticket,proposal)==ErrorV1::ok&&proposal.kind==MutationKindV1::createPrimitive,"inspect creation");
    altered=proposal;altered.color[0]=1.f;
    check(session.Approve(scene,altered)==ErrorV1::invalidArgument,"altered creation approval refused");
    check(session.Approve(scene,proposal)==ErrorV1::ok&&session.Dispatch(scene,id,ticket.id,mutation)==ErrorV1::ok&&
          scene.Size()==beforeCreation+1&&scene.Revision()==rev+1&&mutation.kind==MutationKindV1::createPrimitive,"approved cube created once");
    const auto created=scene.GetMesh(mutation.entity);
    check(created&&created->indices.size()==36&&created->vertices.size()==8&&created->vertices[0].color[1]==.5f,"built-in cube exact mesh and color");
    check(session.Dispatch(scene,id,ticket.id,mutation)==ErrorV1::noPending,"creation replay refused");
    creation.sceneRevision=scene.Revision();creation.primitive=static_cast<PrimitiveV1>(99);
    check(session.ProposeCreatePrimitive(request(),scene,creation,ticket)==ErrorV1::unsupported,"unknown primitive refused");
    creation.primitive=PrimitiveV1::triangle;creation.color[0]=-1.f;
    check(session.ProposeCreatePrimitive(request(),scene,creation,ticket)==ErrorV1::invalidArgument,"bad primitive color refused");
    horizon::SceneLightingV1 lighting;
    check(session.ReadLighting(request(),scene,lighting)==ErrorV1::ok&&lighting==scene.LightingV1(),"actual lighting query");
    SunRequestV1 sun{scene.IdentityV1(),scene.Revision(),lighting.sun};sun.sun.directional.illuminanceLux=10.f;
    check(session.ProposeSun(request(),scene,sun,ticket)==ErrorV1::ok&&scene.LightingV1()==lighting,"sun proposal detached");
    check(session.InspectProposal(scene,ticket,proposal)==ErrorV1::ok&&proposal.kind==MutationKindV1::setSun&&proposal.sunBefore==lighting.sun,"inspect exact sun");
    altered=proposal;altered.sunAfter.directional.illuminanceLux=100.f;
    check(session.Approve(scene,altered)==ErrorV1::invalidArgument,"altered sun approval refused");
    check(session.Approve(scene,proposal)==ErrorV1::ok&&session.Dispatch(scene,id,ticket.id,mutation)==ErrorV1::ok&&
          scene.LightingV1().sun==sun.sun&&scene.LightingV1().environment==lighting.environment,"approved sun preserves unrelated environment");
    sun.sceneRevision=scene.Revision();sun.sun.directional.illuminanceLux=-1.f;
    check(session.ProposeSun(request(),scene,sun,ticket)==ErrorV1::invalidArgument,"invalid light rejected");
    RendererMetricsV1 metrics;EchoMetricsV1 audio;
    check(session.ReadRendererDiagnostics(request(),scene,metrics)==ErrorV1::unsupported&&
          session.ReadEchoDiagnostics(request(),scene,audio)==ErrorV1::unsupported,"unpublished diagnostics unavailable");
    RendererDiagnostics frame;
    check(session.PublishRendererDiagnostics(scene,frame)==ErrorV1::unsupported,"no completed renderer frame");
    // Deliberate synthetic boundary fixture; native renderer proof is separate.
    frame.runtimeCapabilities.devicePresent=true;frame.frameSerial=4;frame.lastSubmittedSerial=7;
    frame.directDrawCalls=3;frame.instancedDrawCalls=2;frame.gpuIndirectDrawCalls=1;
    frame.blackMeshLodSelectedTriangles=17;frame.blackMeshStreamingGpuResidentBytes=2048;
    frame.runtimeCapabilities.api=rhi::Api::Direct3D;frame.runtimeCapabilities.features=3;
    frame.shaderStartup.offlineShaderHits=10;frame.shaderStartup.onlineCompileCalls=2;
    frame.shaderStartup.offlineVerified=9;frame.blackMeshStreamingFailureCount=1;
    frame.gpuTimingAvailable=true; // support alone is not a measurement
    check(session.PublishRendererDiagnostics(scene,frame)==ErrorV1::ok&&
          session.ReadRendererDiagnostics(request(),scene,metrics)==ErrorV1::ok&&
          metrics.directDrawCalls==3&&metrics.lodSelectedTriangles==17&&metrics.streamingGpuResidentBytes==2048&&
          metrics.backendApi==static_cast<std::uint32_t>(rhi::Api::Direct3D)&&metrics.runtimeFeatures==3&&
          metrics.offlineShaderHits==10&&metrics.onlineShaderCompileCalls==2&&metrics.offlineShadersVerified==9&&
          metrics.blackMeshStreamingFailures==1&&
          !metrics.cpuRenderNanoseconds&&!metrics.gpuFrameNanoseconds&&!metrics.gpuTimestampSerial,"exact counters; absent timings explicit");
    frame.cpuRenderTotalNanoseconds=123;frame.gpuTimestampSerial=6;frame.gpuTimeNanoseconds=456;
    frame.gpuTimestampCount=1;frame.gpuTimestampResults[0].submissionSerial=6;
    frame.gpuTimestampResults[0].durationNanoseconds=45;
    check(session.PublishRendererDiagnostics(scene,frame)==ErrorV1::ok&&
          session.ReadRendererDiagnostics(request(),scene,metrics)==ErrorV1::ok&&
          metrics.cpuRenderNanoseconds==123&&metrics.gpuFrameNanoseconds==456&&metrics.gpuTimestampSerial==6&&
          metrics.submissionSerial==7&&metrics.passCount==1&&metrics.passes[0].durationNanoseconds==45,
          "timing serials preserved without implying current-frame measurement");
    echo::MixerV1 mixer;
    check(session.PublishEchoDiagnostics(scene,mixer)==ErrorV1::unsupported,"unprepared mixer unavailable");
    check(mixer.Prepare(48000,8)&&session.PublishEchoDiagnostics(scene,mixer)==ErrorV1::ok&&
          session.ReadEchoDiagnostics(request(),scene,audio)==ErrorV1::ok&&audio.sampleRate==48000&&audio.capacity==8&&audio.activeVoices==0,
          "actual prepared Black Echo mixer metrics");
    check(session.Capabilities(caps)==ErrorV1::ok&&caps.granted==255,"published diagnostic capability grants");
    scene.UpdateTransform(actor,math::Identity());
    check(session.ReadRendererDiagnostics(request(),scene,metrics)==ErrorV1::stale&&
          session.ReadEchoDiagnostics(request(),scene,audio)==ErrorV1::stale,"diagnostics revision binding");
    check(session.Revoke()==ErrorV1::ok&&session.Capabilities(caps)==ErrorV1::ok&&caps.granted==0,"diagnostics revoked");
    std::cout<<"Black Intelligence offline contract "<<checks-failed<<"/"<<checks<<" checks; owner-thread approved mutation, revoked pending and detached reads\n";
    return failed?1:0;
}
