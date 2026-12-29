#include "black_horizon_gi_scene.h"
#include <cmath>
#include <iostream>
#include <thread>
#include <chrono>
#include <type_traits>
using namespace black;
using namespace black::horizon;
static_assert(std::is_default_constructible_v<GiGeometryWorkerV1>);
static_assert(!std::is_copy_constructible_v<GiGeometryWorkerV1>);
static_assert(!std::is_copy_assignable_v<GiGeometryWorkerV1>);
static_assert(!std::is_move_constructible_v<GiGeometryWorkerV1>);
static_assert(!std::is_move_assignable_v<GiGeometryWorkerV1>);
int main(){
    unsigned errors=0;auto check=[&](bool v,const char* label){if(!v){++errors;std::cerr<<"FAIL "<<label<<"\n";}};
    auto mesh=std::make_shared<MeshData>();
    mesh->vertices={{{0,0,0},{1,1,1}},{{1,0,0},{1,1,1}},{{0,1,0},{1,1,1}}};
    mesh->indices={0,1,2};mesh->texcoords0={{.1f,.2f},{.2f,.1f},{.3f,.3f}};
    auto mat=std::make_shared<MaterialAssetV1>();
    mat->baseColor={1,1,ColorEncodingV1::SRGB,{128,64,255,255}};
    mat->baseColorFactor={.8f,.6f,.5f,1};mat->metallicFactor=.25f;
    mat->metallicRoughness={1,1,ColorEncodingV1::Linear,{0,255,128,255}};
    mat->emissive={1,1,ColorEncodingV1::SRGB,{255,128,0,255}};mat->emissiveFactor={.5f,.5f,.5f};
    mesh->material=mat;
    Scene scene;MeshInstance instance{mesh};instance.world.at(3,0)=2;
    auto a=scene.Add(instance);check(bool(a),"add");
    instance.world.at(3,0)=20;check(bool(scene.Add(instance)),"outside add");
    auto glass=std::make_shared<MeshData>(*mesh);auto gm=std::make_shared<MaterialAssetV1>(*mat);gm->alphaMode=AlphaModeV1::Blend;glass->material=gm;
    check(bool(scene.Add({glass})),"glass add");
    LocalLightV1 l;l.position={2,0,1};l.radius=4;l.color={.25f,.5f,1};l.intensityCandela=8;
    auto distant=l;distant.position={100,0,0};
    const LocalLightV1 lights[]={l,distant};check(scene.SetLocalLightsV1(lights),"lights");
    GiSceneExtractDescV1 d;d.lo={-1,-1,-1};d.hi={4,2,2};
    GiSceneExtractV1 out;check(ExtractGiSceneV1(scene,d,out),"extract");
    check(out.stats.sourceTriangles==3&&out.stats.retained==1&&out.stats.outside==1&&out.stats.transparent==1,"accounting");
    check(out.triangles.size()==1&&out.lights.size()==1,"retained records");
    if(out.triangles.size()!=1||out.lights.size()!=1)return 1;
    const auto& t=out.triangles[0];auto decode=[](double x){return std::pow((x/255+.055)/1.055,2.4);};
    check(t.a==GiVec3V1{2,0,0}&&t.b==GiVec3V1{3,0,0}&&t.c==GiVec3V1{2,1,0},"world transform");
    check(std::abs(t.albedo[0]-decode(128)*.8*(1-.25*128/255))<1e-7&&std::abs(t.emission[1]-decode(128)*.5)<1e-7,"linear texture and metal");
    check(out.lights[0].intensity==GiVec3V1{2,4,8}&&out.lights[0].radius==4,"native light semantics");
    auto original=out.key;auto w=math::Identity();w.at(3,0)=3;
    check(scene.UpdateTransform(a,w)&&ExtractGiSceneV1(scene,d,out)&&out.key!=original&&out.triangles[0].a[0]==3,"transform revision");
    GiBvhV1 bvh;GiReferenceDescV1 q;GiGpuTransportDescV1 td;q.samples=td.samples;
    std::vector<std::uint32_t> transport,packed;
    check(bvh.Build(out.triangles)&&bvh.PackGpuTraceV1(packed)&&PackGiGpuTransportV1(bvh,out.lights,std::span(&q,1),td,transport),"initial packed scene");
    GiGeometrySnapshotV1 rebuilt;
    check(RebuildGiGeometryV1(scene,d,transport,rebuilt)&&rebuilt.geometry==packed&&rebuilt.params==transport,"initial exact rebuild");
    w.at(3,0)=2.5f;
    check(scene.UpdateTransform(a,w)&&RebuildGiGeometryV1(scene,d,transport,rebuilt)&&rebuilt.geometry!=packed&&rebuilt.params==transport,"transform rebuild");
    const auto changed=rebuilt.geometry;
    auto invalid=transport;invalid[6]=UINT32_MAX;
    check(!RebuildGiGeometryV1(scene,d,invalid,rebuilt)&&rebuilt.geometry==changed,"invalid template transactional");
    d.maxSourceTriangles=1;
    check(!RebuildGiGeometryV1(scene,d,transport,rebuilt)&&rebuilt.geometry==changed,"rebuild capacity transactional");
    d.maxSourceTriangles=100;
    check(ExtractGiSceneV1(scene,d,out),"refresh extraction");
    GiGeometryCacheV1 cache;GiGeometrySnapshotV1 cached,full;
    check(cache.Update(scene,d,transport,cached)&&RebuildGiGeometryV1(scene,d,transport,full)&&cached.geometry==full.geometry&&cached.params==full.params&&cached.changedEntities==3,"cache first exact");
    w.at(3,0)=2.6f;
    check(scene.UpdateTransform(a,w)&&cache.Update(scene,d,transport,cached)&&RebuildGiGeometryV1(scene,d,transport,full)&&cached.geometry==full.geometry&&cached.params==full.params&&cached.refitted&&cached.changedEntities==1&&cached.reusedEntities==2,"cache refit exact");
    check(cached.visibilityDeltaKnown&&cached.visibilityChanged&&cached.visibilityLo[0]<2.5&&cached.visibilityHi[0]>3.6,
        "dirty bounds contain old/new geometry");
    check(cache.Update(scene,d,transport,cached)&&cached.visibilityDeltaKnown&&!cached.visibilityChanged,"unchanged visibility delta");
    w.at(3,0)=20;
    auto outside=scene.Enumerate()[1].handle;
    auto inward=math::Identity();inward.at(3,0)=2;
    check(scene.UpdateTransform(outside,inward)&&cache.Update(scene,d,transport,cached)&&!cached.refitted&&RebuildGiGeometryV1(scene,d,transport,full)&&cached.geometry==full.geometry&&cached.params==full.params,"cache membership fallback");
    inward.at(3,0)=20;
    check(scene.UpdateTransform(outside,inward)&&cache.Update(scene,d,transport,cached)&&!cached.refitted,"cache removes out-of-region triangle");
    const auto saved=cached.geometry;
    check(!cache.Update(scene,d,invalid,cached)&&cached.geometry==saved,"cache invalid template transactional");
    GiGeometryWorkerV1 worker;GiGeometrySnapshotV1 initialized,oracle;
    check(worker.Initialize(scene,d,transport,initialized),"worker initialize");
    w.at(3,0)=2.8f;
    check(scene.UpdateTransform(a,w)&&RebuildGiGeometryV1(scene,d,transport,oracle),"worker oracle");
    const auto revision=scene.TransformRevision();
    check(worker.Start(scene,d,transport)&&!worker.Start(scene,d,transport),"worker single outstanding");
    w.at(3,0)=3.2f;check(scene.UpdateTransform(a,w),"scene edited after snapshot");
    GiGeometryWorkerResultV1 result;int ready=0;
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(!(ready=worker.Poll(result))&&std::chrono::steady_clock::now()<deadline)std::this_thread::yield();
    check(ready==1&&result.revision==revision&&result.snapshot.geometry==oracle.geometry&&
        result.snapshot.params==oracle.params&&!worker.Busy(),"worker immutable snapshot exact");
    check(worker.Start(scene,d,transport),"worker restart");
    ready=0;const auto deadline2=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(!(ready=worker.Poll(result))&&std::chrono::steady_clock::now()<deadline2)std::this_thread::yield();
    check(ready==1&&result.revision==scene.TransformRevision()&&RebuildGiGeometryV1(scene,d,transport,oracle)&&
        result.snapshot.geometry==oracle.geometry&&result.snapshot.params==oracle.params,"worker latest snapshot exact");
    check(ExtractGiSceneV1(scene,d,out),"refresh cache extraction");
    original=out.key;d.maxSourceTriangles=1;
    check(!ExtractGiSceneV1(scene,d,out)&&out.key==original&&out.triangles.size()==1,"budget transactional");
    d.maxSourceTriangles=100;d.maxTriangles=1;
    check(bool(scene.Add({mesh}))&&!ExtractGiSceneV1(scene,d,out)&&out.key==original,"retained capacity transactional");
    std::cout<<"GI scene extraction errors="<<errors<<"\n";return errors?1:0;
}
