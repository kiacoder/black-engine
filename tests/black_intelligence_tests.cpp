#include "black_intelligence_provider.h"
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
    check(session.Capabilities(caps)==ErrorV1::ok&&caps.granted==0&&caps.supported==4095,"disabled capability discovery");
    check(session.ReadScene({},scene,{},1,page)==ErrorV1::disabled,"disabled read");
    check(session.Open(scene,{},id)==ErrorV1::denied&&id==0,"no grant");
    check(session.Open(scene,{true,false},id)==ErrorV1::ok&&id,"explicit read session");
    std::uint64_t seq=0;auto request=[&]{return RequestV1{kProtocolV1,id,++seq};};
    check(session.Capabilities(caps)==ErrorV1::ok&&caps.granted==291,"separate grants");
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
    check(session.Capabilities(caps)==ErrorV1::ok&&caps.granted==1023,"published diagnostic capability grants");
    scene.UpdateTransform(actor,math::Identity());
    check(session.ReadRendererDiagnostics(request(),scene,metrics)==ErrorV1::stale&&
          session.ReadEchoDiagnostics(request(),scene,audio)==ErrorV1::stale,"diagnostics revision binding");
    check(session.Revoke()==ErrorV1::ok&&session.Capabilities(caps)==ErrorV1::ok&&caps.granted==0,"diagnostics revoked");
    check(session.Open(scene,{true,true},id)==ErrorV1::ok,"open material and Echo controls");seq=0;
    MaterialRecordV1 record;
    check(session.ReadMaterial(request(),scene,actor,record)==ErrorV1::ok&&record.editable&&!record.factors.authored,"actual scalar material query");
    const auto shared=scene.GetMesh(actor);auto sibling=scene.Add(MeshInstance{shared});
    rev=scene.Revision();
    MaterialRequestV1 material{scene.IdentityV1(),rev,actor,record.factors};
    material.factors.metallic=.65f;material.factors.roughness=.3f;
    check(session.ProposeMaterial(request(),scene,material,ticket)==ErrorV1::ok&&scene.Revision()==rev,"material proposal no mutation");
    check(session.InspectProposal(scene,ticket,proposal)==ErrorV1::ok&&proposal.kind==MutationKindV1::setMaterial,"inspect material");
    altered=proposal;altered.materialAfter.metallic=.9f;
    check(session.Approve(scene,altered)==ErrorV1::invalidArgument&&session.Dispatch(scene,id,ticket.id,mutation)==ErrorV1::notApproved,"unauthorized material edit refused");
    check(session.Approve(scene,proposal)==ErrorV1::ok&&session.Dispatch(scene,id,ticket.id,mutation)==ErrorV1::ok,"approved material copy applied");
    const auto edited=scene.GetMesh(actor);
    check(edited&&edited!=shared&&scene.GetMesh(sibling)==shared&&shared->pbrMetallic!=edited->pbrMetallic&&
          edited->pbrMetallic==.65f&&edited->pbrRoughness==.3f&&edited->indices==shared->indices&&
          edited->vertices.size()==shared->vertices.size(),"copy-on-write leaves shared owner and geometry untouched");
    material.sceneRevision=scene.Revision();material.factors.roughness=0;
    check(session.ProposeMaterial(request(),scene,material,ticket)==ErrorV1::invalidArgument,"scalar roughness refused");
    auto authored=std::make_shared<MeshData>(*shared);auto texture=std::make_shared<horizon::MaterialAssetV1>();
    texture->baseColor.width=1;texture->baseColor.height=1;texture->baseColor.rgba={255,128,0,255};authored->material=texture;
    auto textured=scene.Add(MeshInstance{authored});auto texturedSibling=scene.Add(MeshInstance{authored});
    check(bool(textured)&&bool(texturedSibling),"authored material fixture");
    check(session.ReadMaterial(request(),scene,textured,record)==ErrorV1::ok&&record.editable&&record.factors.authored,"authored factors query");
    material={scene.IdentityV1(),scene.Revision(),textured,record.factors};material.factors.baseColorFactor={.5f,.75f,1.f,1.f};
    check(session.ProposeMaterial(request(),scene,material,ticket)==ErrorV1::ok&&session.InspectProposal(scene,ticket,proposal)==ErrorV1::ok&&
          session.Approve(scene,proposal)==ErrorV1::ok&&session.Dispatch(scene,id,ticket.id,mutation)==ErrorV1::ok,"approved authored color");
    const auto texturedEdit=scene.GetMesh(textured);
    check(texturedEdit->material!=texture&&texturedEdit->material->baseColorFactor==material.factors.baseColorFactor&&
          texturedEdit->material->baseColor.rgba==texture->baseColor.rgba&&scene.GetMesh(texturedSibling)==authored,"texture bytes and sibling owner preserved");
    check(scene.SetBlackMeshLodEnabled(textured,true),"LOD fixture enabled");
    material.sceneRevision=scene.Revision();
    check(session.ProposeMaterial(request(),scene,material,ticket)==ErrorV1::unsupported,"LOD owner replacement refused");
    auto largeMesh=std::make_shared<MeshData>(*authored);auto largeMaterial=std::make_shared<horizon::MaterialAssetV1>(*texture);
    largeMaterial->baseColor.width=2048;largeMaterial->baseColor.height=1025;
    largeMaterial->baseColor.rgba.assign(std::size_t(2048)*1025*4,255);largeMesh->material=largeMaterial;
    const auto large=scene.Add(MeshInstance{largeMesh});
    check(bool(large)&&session.ReadMaterial(request(),scene,large,record)==ErrorV1::ok&&!record.editable,"over-budget material not editable");
    material={scene.IdentityV1(),scene.Revision(),large,record.factors};
    check(session.ProposeMaterial(request(),scene,material,ticket)==ErrorV1::unsupported,"over-budget material copy refused");
    rev=scene.Revision();
    EchoControlRequestV1 echoReq{scene.IdentityV1(),rev,1,1,MutationKindV1::setEchoGain,.5f,false,0};
    check(session.ProposeEchoControl(request(),scene,echoReq,ticket)==ErrorV1::unsupported,"mixer not implicitly granted");
    ProviderEndpointV1 provider(session,scene);EchoControlStateV1 control;
    check(provider.ReadEchoControl(request(),control)==ErrorV1::unsupported,"unpublished control unavailable");
    check(session.PublishEchoControl(scene,mixer,1,1)==ErrorV1::ok,"host binds prepared mixer");
    check(provider.ReadEchoControl(request(),control)==ErrorV1::ok&&control.binding==1&&control.revision==1&&
          control.targetGain==1.f&&!control.muted&&control.sampleRate==48000&&control.capacity==8,"detached control through scoped provider");
    const auto controlBefore=control;
    check(session.Capabilities(caps)==ErrorV1::ok&&(caps.granted&static_cast<std::uint32_t>(CapabilityV1::echoControlProposal)),"explicit mixer capability");
    echoReq.gain=2.f;
    check(session.ProposeEchoControl(request(),scene,echoReq,ticket)==ErrorV1::invalidArgument,"invalid gain refused");
    echoReq.gain=.5f;
    check(session.ProposeEchoControl(request(),scene,echoReq,ticket)==ErrorV1::ok&&mixer.TargetOutputGain()==1.f,"Echo gain proposal detached");
    check(session.DispatchEcho(scene,mixer,1,1,id,ticket.id,mutation)==ErrorV1::notApproved,"unapproved audio action refused");
    check(session.InspectProposal(scene,ticket,proposal)==ErrorV1::ok,"host inspects audio");
    altered=proposal;altered.echoGain=.75f;
    check(session.Approve(scene,altered)==ErrorV1::invalidArgument,"altered audio approval refused");
    check(session.Approve(scene,proposal)==ErrorV1::ok&&session.Dispatch(scene,id,ticket.id,mutation)==ErrorV1::unsupported,"scene dispatcher cannot execute mixer control");
    {
        echo::MixerV1 decoy;check(decoy.Prepare(48000,8),"identical second mixer prepared");
        check(session.DispatchEcho(scene,decoy,1,1,id,ticket.id,mutation)==ErrorV1::stale&&
              decoy.TargetOutputGain()==1.f&&mixer.TargetOutputGain()==1.f,"wrong mixer instance cannot consume approval as a mutation");
    }
    check(session.ProposeEchoControl(request(),scene,echoReq,ticket)==ErrorV1::ok&&
          session.InspectProposal(scene,ticket,proposal)==ErrorV1::ok&&session.Approve(scene,proposal)==ErrorV1::ok,
          "wrong-instance rejection leaves proper binding reusable");
    check(session.DispatchEcho(scene,mixer,1,1,id,ticket.id,mutation)==ErrorV1::ok&&mixer.TargetOutputGain()==.5f&&scene.Revision()==rev,"approved gain on actual mixer");
    check(provider.ReadEchoControl(request(),control)==ErrorV1::unsupported&&control==controlBefore,"dispatch invalidates observation without altering prior output");
    check(session.DispatchEcho(scene,mixer,1,1,id,ticket.id,mutation)==ErrorV1::noPending&&
          session.PublishEchoControl(scene,mixer,1,1)==ErrorV1::stale,"audio ticket and old binding revision rejected");
    check(session.PublishEchoControl(scene,mixer,1,2)==ErrorV1::ok,"fresh mixer revision");
    check(provider.ReadEchoControl(request(),control)==ErrorV1::ok&&control.targetGain==.5f&&control.revision==2,"new control state published");
    echoReq.audioRevision=2;echoReq.kind=MutationKindV1::setEchoMute;echoReq.muted=true;
    check(session.ProposeEchoControl(request(),scene,echoReq,ticket)==ErrorV1::ok&&
          session.InspectProposal(scene,ticket,proposal)==ErrorV1::ok&&session.Approve(scene,proposal)==ErrorV1::ok,"mute approved");
    std::array<float,32> samples; samples.fill(.25f);
    echo::VoiceHandleV1 voice;
    check(mixer.Start({samples,48000,echo::PcmChannelsV1::Mono},{},voice),"actual mixer voice");
    check(session.DispatchEcho(scene,mixer,1,2,id,ticket.id,mutation)==ErrorV1::ok&&mixer.OutputMuted(),"approved mute on actual mixer");
    std::array<float,8> pcm;pcm.fill(1.f);
    check(mixer.Render(pcm)&&std::all_of(pcm.begin(),pcm.end(),[](float v){return v==0.f;}),"muted PCM exact silence");
    check(session.PublishEchoControl(scene,mixer,1,3)==ErrorV1::ok,"new audio observation");
    echoReq.audioRevision=3;echoReq.muted=false;
    check(session.ProposeEchoControl(request(),scene,echoReq,ticket)==ErrorV1::ok&&
          session.InspectProposal(scene,ticket,proposal)==ErrorV1::ok&&session.Approve(scene,proposal)==ErrorV1::ok,"unmute approval");
    check(mixer.SetOutputGain({.25f,0})&&session.DispatchEcho(scene,mixer,1,3,id,ticket.id,mutation)==ErrorV1::stale&&mixer.OutputMuted(),"external audio edit invalidates approval");
    check(session.Revoke()==ErrorV1::ok,"end stage-three session");
    check(session.Open(scene,{true,false},id)==ErrorV1::ok,"read-only audio session");seq=0;
    check(session.PublishEchoControl(scene,mixer,1,1)==ErrorV1::ok&&
          provider.ReadEchoControl(request(),control)==ErrorV1::ok&&control.targetGain==.25f&&control.muted,
          "host publication permitted for read-only session");
    check(session.Capabilities(caps)==ErrorV1::ok&&(caps.granted&2048u)&&!(caps.granted&1024u),"read and mutation capability remain separate");
    check(provider.ProposeEchoControl(request(),echoReq,ticket)==ErrorV1::denied,"read-only cannot propose audio");
    auto readRequest=request();threaded=ErrorV1::ok;
    std::thread wrongAudioThread([&]{threaded=provider.ReadEchoControl(readRequest,control);});wrongAudioThread.join();
    check(threaded==ErrorV1::wrongThread&&provider.ReadEchoControl(readRequest,control)==ErrorV1::ok&&
          provider.ReadEchoControl(readRequest,control)==ErrorV1::replay,"owner-thread and replay enforcement");
    check(scene.UpdateTransform(actor,moved)&&provider.ReadEchoControl(request(),control)==ErrorV1::stale,"scene revision invalidates control observation");
    check(session.Revoke()==ErrorV1::ok&&provider.ReadEchoControl(request(),control)==ErrorV1::disabled,"revocation disables audio read");
    check(session.Open(scene,{false,true},id)==ErrorV1::ok,"mutation-only audio session");seq=0;
    check(session.PublishEchoControl(scene,mixer,1,1)==ErrorV1::ok&&provider.ReadEchoControl(request(),control)==ErrorV1::denied,
          "mutation-only cannot read published control");
    check(session.Capabilities(caps)==ErrorV1::ok&&!(caps.granted&2048u)&&(caps.granted&1024u),"mutation-only capability distinct");
    check(session.Revoke()==ErrorV1::ok,"end detached control test");
    std::cout<<"Black Intelligence offline contract "<<checks-failed<<"/"<<checks<<" checks; owner-thread approved mutation, revoked pending and detached reads\n";
    return failed?1:0;
}
