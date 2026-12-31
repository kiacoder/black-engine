#include "scene.h"
#include "black_echo_scene.h"
#include "engine_limits.h"
#include <algorithm>
#include <cmath>
#include <bit>
#include <cstdlib>
#include <iostream>
#include <iterator>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <vector>
#include <array>
#include <new>

// Test-only allocation countdown, scoped to this CPU test executable.
// No actual memory exhaustion; exercise Scene's reservation transaction.
namespace { thread_local int allocationsUntilFailure=-1; }
// Keep the matched replacement allocation pair out of GCC inlining:
// otherwise optimized std::allocator callers can misdiagnose malloc/free.
#if defined(__GNUC__) && !defined(__clang__)
[[gnu::noinline]]
#endif
void* operator new(std::size_t n) {
    if(allocationsUntilFailure==0){allocationsUntilFailure=-1;throw std::bad_alloc{};}
    if(allocationsUntilFailure>0)--allocationsUntilFailure;
    if(auto* p=std::malloc(n?n:1))return p;
    throw std::bad_alloc{};
}
#if defined(__GNUC__) && !defined(__clang__)
[[gnu::noinline]]
#endif
void operator delete(void* p) noexcept {std::free(p);}
#if defined(__GNUC__) && !defined(__clang__)
[[gnu::noinline]]
#endif
void operator delete(void* p,std::size_t) noexcept {std::free(p);}

int main() {
 int failures=0; auto check=[&](bool v,const char*m){if(!v){std::cerr<<"FAIL: "<<m<<'\n';++failures;}};
 auto mesh=std::make_shared<black::MeshData>(); mesh->vertices.resize(3); mesh->indices={0,1,2};
 // Every SoA allocation must succeed before publishing any structural mutation.
 for(int failure=0;failure<6;++failure){
    black::Scene candidate;
    allocationsUntilFailure=failure;
    bool rejected=false;
    try{(void)candidate.Add({mesh});}catch(const std::bad_alloc&){rejected=true;}
    allocationsUntilFailure=-1;
    check(rejected&&candidate.Size()==0&&candidate.SlotCapacity()==0&&
        candidate.Revision()==0&&candidate.StructureRevision()==0&&candidate.MeshRevision()==0&&
        candidate.Enumerate().empty(),"failed slot reservation leaves empty scene unchanged");
    const auto added=candidate.Add({mesh});
    check(added&&candidate.IsAlive(added)&&candidate.GetMesh(added)==mesh&&
        candidate.Size()==1&&candidate.SlotCapacity()==1&&candidate.Revision()==1,
        "slot allocation retry after rejection");
 }
 for(int failure=0;failure<6;++failure){
    black::Scene candidate;
    const auto original=candidate.Add({mesh});
    std::array<black::MeshInstance,128> instances;
    for(auto& item:instances)item.mesh=mesh;
    std::array<black::EntityHandle,128> handles{};
    allocationsUntilFailure=failure;
    bool rejected=false;
    try{(void)candidate.AddBatchV1(instances,handles);}catch(const std::bad_alloc&){rejected=true;}
    allocationsUntilFailure=-1;
    check(rejected&&candidate.Size()==1&&candidate.SlotCapacity()==1&&
        candidate.IsAlive(original)&&candidate.Revision()==1&&candidate.StructureRevision()==1&&
        candidate.MeshRevision()==1&&candidate.Enumerate().size()==1&&
        std::all_of(handles.begin(),handles.end(),[](auto h){return !h;}),
        "failed batch reservation preserves original scene and caller output");
    check(candidate.AddBatchV1(instances,handles)&&candidate.Size()==129&&
        candidate.SlotCapacity()==129&&candidate.IsAlive(original)&&
        std::all_of(handles.begin(),handles.end(),[&](auto h){return candidate.IsAlive(h);}),
        "batch reservation retry succeeds");
 }
 // The borrowed visitor must match snapshot order without allocating or
 // incrementing mesh owners, even after holes and reused generations.
 {
    black::Scene visit;
    int emptyCalls=0;
    check(visit.VisitEntitiesV1([&](auto,const auto&,const auto&){++emptyCalls;return true;})&&emptyCalls==0,
          "empty scene visitor completes");
    std::array<black::EntityHandle,5> ids{};
    for(std::uint32_t i=0;i<ids.size();++i){
        auto instance=black::MeshInstance{mesh};instance.world.at(3,0)=float(i);
        ids[i]=visit.Add(instance);
    }
    check(visit.Remove(ids[1])&&visit.Remove(ids[3]),"visitor holes");
    auto replacement=black::MeshInstance{mesh};replacement.world.at(3,1)=11.f;
    const auto reused=visit.Add(replacement);
    check(reused&&reused!=ids[3],"visitor recycled generation");
    const auto snapshot=visit.Enumerate();
    const auto owners=mesh.use_count();
    const auto revision=visit.Revision();
    std::size_t visited=0;bool exact=true,completed=false;
    allocationsUntilFailure=0;
    try{
        completed=visit.VisitEntitiesV1([&](black::EntityHandle h,const auto& owner,const auto& world){
            if(visited>=snapshot.size())return false;
            const auto& expected=snapshot[visited++];
            exact=exact&&h==expected.handle&&owner==expected.instance.mesh&&
                world.values==expected.instance.world.values&&mesh.use_count()==owners;
            return true;
        });
    }catch(const std::bad_alloc&){exact=false;}
    allocationsUntilFailure=-1;
    check(completed&&exact&&visited==snapshot.size()&&visit.Revision()==revision,
          "borrowed traversal exact snapshot parity without allocation or owner copy");
    visited=0;
    check(!visit.VisitEntitiesV1([&](auto,const auto&,const auto&){return ++visited<2;})&&visited==2,
          "visitor stops exactly at caller boundary");
    visited=0;
    check(!visit.VisitEntitiesV1([&](auto h,const auto&,const auto&){
        ++visited;return visit.UpdateTransform(h,black::math::Identity());
    })&&visited==1,"visitor stops after mutation through alias");
    check(snapshot.size()==4&&snapshot.back().instance.mesh==mesh,
          "owning snapshot remains usable after later mutation");
 }
 // Distinct subobjects can share a control block. Mesh revision must still
 // invalidate renderer geometry when the selected alias changes.
 {
    auto owner=std::make_shared<std::array<black::MeshData,2>>();
    (*owner)[0]=*mesh; (*owner)[1]=*mesh;
    (*owner)[1].vertices[0].position[0]=2.f;
    std::shared_ptr<black::MeshData> first(owner,&(*owner)[0]);
    std::shared_ptr<black::MeshData> second(owner,&(*owner)[1]);
    black::Scene aliases;
    const auto h=aliases.Add({first});
    check(h&&first.get()!=second.get()&&!first.owner_before(second)&&!second.owner_before(first),
          "fixture shares ownership with distinct mesh objects");
    check(aliases.Update(h,{second})&&aliases.GetMesh(h)==second&&
          aliases.MeshRevision()==2&&aliases.StructureRevision()==1&&aliases.TransformRevision()==1,
          "changing aliased mesh invalidates geometry without changing topology");
    check(aliases.Update(h,{second})&&aliases.MeshRevision()==2&&aliases.TransformRevision()==2,
          "identical mesh alias remains transform-only");
    check(aliases.Update(h,{first})&&aliases.GetMesh(h)==first&&aliases.MeshRevision()==3,
          "restoring initial mesh alias invalidates geometry again");
 }
 black::Scene scene; check(scene.Revision()==0,"initial revision");
 auto a=scene.Add({mesh}); check(scene.Revision()==1,"add increments revision");
 check(scene.StructureRevision()==1 && scene.MeshRevision()==1 && scene.TransformRevision()==0,"add classifies structure and mesh revisions");
 auto b=scene.Add({mesh}); check(scene.Revision()==2,"second add increments revision");
 check(scene.StructureRevision()==2 && scene.MeshRevision()==2 && scene.TransformRevision()==0,"second add increments classified revisions");
 check(a && b && a!=b,"unique handles"); check(scene.Enumerate().size()==2,"enumerates live entities");
 auto changed=black::MeshInstance{mesh}; changed.world.at(3,0)=2;
 black::math::Mat4 worldOut{};
 check(scene.Update(a,changed) && scene.GetTransform(a,worldOut) && worldOut.at(3,0)==2 && scene.Revision()==3,"update increments revision");
 check(scene.TransformRevision()==1 && scene.MeshRevision()==2 && scene.StructureRevision()==2,"transform-only update classification");
 auto moved=changed.world; moved.at(3,0)=4;
 check(scene.UpdateTransform(a,moved) && scene.Revision()==4 && scene.TransformRevision()==2 && scene.GetTransform(a,worldOut) && worldOut.at(3,0)==4,"direct transform update classification");

 std::vector<std::uint32_t> dirty;
 scene.ConsumeDirtyTransforms(dirty);
 check(dirty.size()==1 && dirty[0]==a.index,"dirty-bitset deduplicates repeated updates to same entity");
 scene.ConsumeDirtyTransforms(dirty);
 check(dirty.empty(),"ConsumeDirtyTransforms clears dirty state");

 // Independent revision observers must not depend on the mutable legacy bitset.
 {
    black::Scene journal;
    const auto x=journal.Add({mesh}),y=journal.Add({mesh}),z=journal.Add({mesh});
    const auto id=journal.IdentityV1();
    auto transform=black::math::Identity();transform.at(3,0)=1.f;
    check(journal.UpdateTransform(x,transform),"journal first mutation");
    const auto firstCursor=journal.TransformRevision();
    transform.at(3,0)=2.f;
    check(journal.UpdateTransform(y,transform),"journal second slot mutation");
    const auto secondCursor=journal.TransformRevision();
    transform.at(3,0)=3.f;
    check(journal.UpdateTransform(x,transform),"journal repeated slot mutation");
    std::vector<std::uint32_t> fast,other,legacy;
    const auto matches=[](std::vector<std::uint32_t> indices,std::vector<std::uint32_t> expected){
        std::sort(indices.begin(),indices.end());std::sort(expected.begin(),expected.end());
        return indices==expected;
    };
    check(journal.GetTransformChangesSince(id,firstCursor,fast)&&matches(fast,{x.index,y.index}),
          "observer A sees changed slots once");
    check(journal.GetTransformChangesSince(id,secondCursor,other)&&matches(other,{x.index}),
          "observer B independently sees its newer revision range");
    journal.ConsumeDirtyTransforms(legacy);
    check(matches(legacy,{x.index,y.index})&&
          journal.GetTransformChangesSince(id,firstCursor,fast)&&matches(fast,{x.index,y.index}),
          "legacy consume leaves independent history intact");
    journal.ClearDirtyTransforms();
    check(journal.GetTransformChangesSince(id,journal.TransformRevision(),fast)&&fast.empty(),
          "unchanged revision fast path returns no changes");
    // Make a distinct slot dirty just before more edits than the journal can
    // retain. An older observer must recover the evicted change via stamps.
    const auto lagCursor=journal.TransformRevision();
    check(journal.UpdateTransform(y,transform),"lagged observer distant change");
    const auto journalBoundary=journal.TransformRevision();
    bool burst=true;
    for(std::size_t i=0;i<black::Scene::kTransformJournalCapacityV1;++i){
        transform.at(3,0)=static_cast<float>(i%7u);
        if(!journal.UpdateTransform(x,transform)){burst=false;break;}
    }
    check(burst&&journal.GetTransformChangesSince(id,lagCursor,fast)&&matches(fast,{x.index,y.index}),
          "journal rollover fallback preserves evicted distinct slot revision");
    check(journal.GetTransformChangesSince(id,journalBoundary,fast)&&matches(fast,{x.index}),
          "journal boundary cursor deduplicates all retained repeated edits");
    const auto beforeRemove=journal.TransformRevision();
    check(journal.UpdateTransform(z,transform)&&journal.Remove(z),"dirty generation removed");
    const auto recycled=journal.Add({mesh});
    check(recycled.index==z.index&&recycled.generation!=z.generation&&
          journal.GetTransformChangesSince(id,beforeRemove,other)&&other.empty(),
          "recycled slot cannot inherit old generation transform revision");
    journal.GetDirtyTransforms(legacy);
    check(std::find(legacy.begin(),legacy.end(),recycled.index)==legacy.end(),
          "legacy dirty set cannot report a removed generation's recycled slot");
    check(journal.UpdateTransform(recycled,transform)&&
          journal.GetTransformChangesSince(id,beforeRemove,other)&&matches(other,{recycled.index}),
          "new generation obtains its own revision");
    const auto replaceCursor=journal.TransformRevision();
    const auto distinctMesh=std::make_shared<black::MeshData>(*mesh);
    check(journal.Update(y,{distinctMesh,transform})&&
          journal.GetTransformChangesSince(id,replaceCursor,other)&&matches(other,{y.index}),
          "mesh replacement also records current transform revision");

    const black::Scene immutable=journal;
    check(immutable.IdentityV1()!=id&&immutable.TransformRevision()==journal.TransformRevision(),
          "copied nonempty scene has independent revision domain");
    other={123u};
    check(!immutable.GetTransformChangesSince(id,0,other)&&other==std::vector<std::uint32_t>{123u},
          "foreign identity leaves output unchanged");
    check(!immutable.GetTransformChangesSince(immutable.IdentityV1(),immutable.TransformRevision()+1u,other)&&
          other==std::vector<std::uint32_t>{123u},"future cursor leaves output unchanged");
    check(immutable.GetTransformChangesSince(immutable.IdentityV1(),replaceCursor,other)&&matches(other,{y.index}),
          "truly const copy reads its own immutable journal");
    black::Scene copied=journal;
    const auto copiedId=copied.IdentityV1();
    black::Scene movedJournal=std::move(copied);
    check(movedJournal.IdentityV1()!=copiedId&&copied.IdentityV1()!=copiedId&&
          movedJournal.GetTransformChangesSince(movedJournal.IdentityV1(),replaceCursor,other)&&matches(other,{y.index}),
          "moved nonempty scene retains stamps under new revision domain");
    const auto assignedId=copied.IdentityV1();
    copied=journal;
    check(copied.IdentityV1()!=assignedId&&copied.GetTransformChangesSince(copied.IdentityV1(),replaceCursor,other)&&matches(other,{y.index}),
          "copy assignment renews identity and preserves journal data");
 }

 check(scene.Remove(a) && !scene.IsAlive(a) && !scene.Remove(a) && scene.Revision()==5,"remove increments revision; stale removal does not");
 check(scene.StructureRevision()==3 && scene.MeshRevision()==3 && scene.TransformRevision()==2,"remove classification");
 auto c=scene.Add({mesh}); check(c.index==a.index && c.generation!=a.generation && !scene.IsAlive(a),"slot reuse checks generation");
 check(scene.Enumerate().size()==2 && scene.IsAlive(b),"other entity survives");
 auto bad=std::make_shared<black::MeshData>(*mesh); bad->indices={0,1,3}; check(!scene.Add({bad}),"reject out of range index");
 bad=std::make_shared<black::MeshData>(*mesh); bad->indices={0,1}; check(!scene.Add({bad}),"reject partial triangle");
 bad=std::make_shared<black::MeshData>(*mesh); bad->vertices[0].position[0]=std::numeric_limits<float>::infinity(); check(!scene.Add({bad}),"reject nonfinite vertex");
 bad=std::make_shared<black::MeshData>(); bad->vertices.resize(4); check(!scene.Add({bad}),"reject incomplete non-indexed triangle list");
 auto nanTransform=black::MeshInstance{mesh}; nanTransform.world.at(0,0)=std::numeric_limits<float>::quiet_NaN(); check(!scene.Add(nanTransform),"reject nonfinite transform");
 check(!scene.Update({999,1},{mesh}),"reject invalid update handle");
 const auto beforeInvalidTransform = scene.Revision();
 const auto beforeInvalidTransformRevision = scene.TransformRevision();
 auto invalidMatrix = moved; invalidMatrix.at(0,0) = std::numeric_limits<float>::infinity();
 check(!scene.UpdateTransform(a,invalidMatrix) && scene.Revision()==beforeInvalidTransform &&
       scene.TransformRevision()==beforeInvalidTransformRevision,"reject invalid direct transform without revision change");
 auto alternateMesh=std::make_shared<black::MeshData>(*mesh);
 black::MeshInstance replacement{alternateMesh}; replacement.world.at(3,1)=3.0f;
 check(scene.Update(b,replacement),"revision: update entity to replacement mesh");
 check(scene.IsAlive(b) && scene.GetMesh(b)==alternateMesh && scene.GetTransform(b,worldOut) && worldOut.at(3,1)==3.0f,"revision: updated snapshot owns current mesh and transform");
 check(scene.IsAlive(c) && scene.GetMesh(c)==mesh,"revision: unrelated entity snapshot remains unchanged");
 auto invalidReplacement=black::MeshInstance{bad};
 const auto beforeInvalid = scene.Revision();
 const auto structureBeforeInvalid = scene.StructureRevision();
 const auto transformBeforeInvalid = scene.TransformRevision();
 const auto meshBeforeInvalid = scene.MeshRevision();
 check(!scene.Update(b,invalidReplacement) && scene.GetMesh(b)==alternateMesh && scene.Revision()==beforeInvalid,"rejected update preserves state and revision");
 check(scene.StructureRevision()==structureBeforeInvalid && scene.TransformRevision()==transformBeforeInvalid && scene.MeshRevision()==meshBeforeInvalid,"rejected update preserves classified revisions");
 auto added=scene.Add({mesh});
 check(added && scene.Enumerate().size()==3,"revision: add changes enumerated snapshot");
 check(scene.StructureRevision()==5 && scene.MeshRevision()==6,"revision: add changes structural revisions");
 check(scene.Remove(added) && scene.Enumerate().size()==2,"revision: remove changes enumerated snapshot");
 check(scene.StructureRevision()==6 && scene.MeshRevision()==7,"revision: remove changes structural revisions");
 check(scene.IsAlive(b) && scene.IsAlive(c),"revision: add/remove preserves pre-existing handles");
 black::Scene lodScene;
 auto lodEntity=lodScene.Add({mesh});
 const auto lodRevisionBefore=lodScene.Revision();
 const auto meshRevisionBefore=lodScene.MeshRevision();
 check(lodScene.SetBlackMeshLodEnabled(lodEntity,true) &&
       lodScene.IsBlackMeshLodEnabled(lodEntity),"scene opts an entity into renderer-owned Black-Mesh LOD");
 check(lodScene.Revision()==lodRevisionBefore+1 && lodScene.LodRevision()==1 &&
       lodScene.MeshRevision()==meshRevisionBefore,"LOD enablement has its own classified scene revision");
 check(lodScene.SetBlackMeshLodEnabled(lodEntity,true) &&
       lodScene.Revision()==lodRevisionBefore+1,"idempotent LOD enablement does not dirty the scene");
 check(lodScene.SetBlackMeshLodEnabled(lodEntity,false) &&
       !lodScene.IsBlackMeshLodEnabled(lodEntity) && lodScene.LodRevision()==2,
       "LOD can be disabled without changing mesh ownership");
 check(!lodScene.SetBlackMeshLodEnabled({999,1},true),"stale handles cannot toggle Black-Mesh LOD");
 check(lodScene.SetBlackMeshLodEnabled(lodEntity,true) && lodScene.Remove(lodEntity) &&
       !lodScene.IsBlackMeshLodEnabled(lodEntity),"removed entities discard their LOD opt-in state");

 black::Scene lightingScene;
 check(lightingScene.Revision()==0 && lightingScene.LightingRevision()==0 &&
       black::horizon::Validate(lightingScene.LightingV1()),
       "H1.0G scene lighting starts valid and clean");
 const auto lightingStructureBefore=lightingScene.StructureRevision();
 const auto lightingMeshBefore=lightingScene.MeshRevision();
 const auto lightingTransformBefore=lightingScene.TransformRevision();
 const auto lightingLodBefore=lightingScene.LodRevision();
 check(lightingScene.SetSunAnglesV1(3.14159265359f,0.0f),
       "H1.0G scene accepts authored sun angles");
 check(lightingScene.Revision()==1 && lightingScene.LightingRevision()==1 &&
       lightingScene.StructureRevision()==lightingStructureBefore &&
       lightingScene.MeshRevision()==lightingMeshBefore &&
       lightingScene.TransformRevision()==lightingTransformBefore &&
       lightingScene.LodRevision()==lightingLodBefore,
       "H1.0G sun edit has an isolated lighting revision");
 const auto authoredSun=lightingScene.LightingV1().sun.directional.directionToLight;
 check(std::abs(authoredSun[0])<1.0e-5f &&
       std::abs(authoredSun[1])<1.0e-5f &&
       std::abs(authoredSun[2]+1.0f)<1.0e-5f,
       "H1.0G scene stores authored -Z sun direction");
 check(lightingScene.SetSunAnglesV1(3.14159265359f,0.0f) &&
       lightingScene.Revision()==1 && lightingScene.LightingRevision()==1,
       "H1.0G idempotent sun edit does not dirty scene");
 const auto revisionBeforeInvalidLighting=lightingScene.Revision();
 const auto lightingRevisionBeforeInvalid=lightingScene.LightingRevision();
 check(!lightingScene.SetSunAnglesV1(0.0f,2.0f) &&
       lightingScene.Revision()==revisionBeforeInvalidLighting &&
       lightingScene.LightingRevision()==lightingRevisionBeforeInvalid,
       "H1.0G invalid sun angle is transactional");
 auto invalidLighting=lightingScene.LightingV1();
 invalidLighting.environment.ambientRadiance[0]=-1.0f;
 check(!lightingScene.SetLightingV1(invalidLighting) &&
       lightingScene.Revision()==revisionBeforeInvalidLighting &&
       lightingScene.LightingRevision()==lightingRevisionBeforeInvalid,
       "H1.0G invalid scene lighting is transactional");
 auto disabledLighting=lightingScene.LightingV1();
 disabledLighting.sun.enabled=false;
 check(lightingScene.SetLightingV1(disabledLighting) &&
       lightingScene.Revision()==revisionBeforeInvalidLighting+1 &&
       lightingScene.LightingRevision()==lightingRevisionBeforeInvalid+1 &&
       !lightingScene.LightingV1().sun.enabled,
       "H1.0G scene sun enablement is authorable lighting state");

 black::Scene atmosphereScene;
 check(atmosphereScene.AtmosphereRevision()==0 &&
       black::horizon::Validate(atmosphereScene.AtmosphereV1()) &&
       !atmosphereScene.AtmosphereV1().enabled,
       "H3 renderer atmosphere starts valid, disabled and clean");
 const auto atmosphereStructureBefore=atmosphereScene.StructureRevision();
 const auto atmosphereMeshBefore=atmosphereScene.MeshRevision();
 const auto atmosphereTransformBefore=atmosphereScene.TransformRevision();
 const auto atmosphereLightingBefore=atmosphereScene.LightingRevision();
 auto atmosphere=atmosphereScene.AtmosphereV1();
 atmosphere.enabled=true;
 atmosphere.worldGroundY=-12.5f;
 check(atmosphereScene.SetAtmosphereV1(atmosphere),
       "H3 renderer atmosphere can be enabled");
 check(atmosphereScene.Revision()==1 &&
       atmosphereScene.AtmosphereRevision()==1 &&
       atmosphereScene.StructureRevision()==atmosphereStructureBefore &&
       atmosphereScene.MeshRevision()==atmosphereMeshBefore &&
       atmosphereScene.TransformRevision()==atmosphereTransformBefore &&
       atmosphereScene.LightingRevision()==atmosphereLightingBefore &&
       atmosphereScene.AtmosphereV1().worldGroundY==-12.5f,
       "H3 atmosphere edit has isolated scene revision");
 check(atmosphereScene.SetAtmosphereV1(atmosphere) &&
       atmosphereScene.Revision()==1 &&
       atmosphereScene.AtmosphereRevision()==1,
       "H3 idempotent atmosphere edit does not dirty scene");
 auto invalidAtmosphere=atmosphere;
 invalidAtmosphere.worldGroundY=
     std::numeric_limits<float>::quiet_NaN();
 check(!atmosphereScene.SetAtmosphereV1(invalidAtmosphere) &&
       atmosphereScene.Revision()==1 &&
       atmosphereScene.AtmosphereRevision()==1,
       "H3 invalid world ground is transactional");
 invalidAtmosphere=atmosphere;
 invalidAtmosphere.settings.atmosphereRadiusMeters=
     invalidAtmosphere.settings.planetRadiusMeters;
 check(!atmosphereScene.SetAtmosphereV1(invalidAtmosphere) &&
       atmosphereScene.Revision()==1 &&
       atmosphereScene.AtmosphereRevision()==1,
       "H3 invalid atmosphere physics is transactional");

 // BEP010: address reuse and copy/assignment must not alias revision domains.
 black::Scene identityA;
 const auto aId=identityA.IdentityV1();
 black::Scene identityB=identityA;
 check(aId!=identityB.IdentityV1(),"BEP010 copied scene has new identity");
 const auto bId=identityB.IdentityV1();
 identityB=identityA;
 check(bId!=identityB.IdentityV1()&&aId==identityA.IdentityV1(),"BEP010 assignment renews identity");
 black::Scene identityC=std::move(identityB);
 check(identityC.IdentityV1()!=identityB.IdentityV1()&&identityC.IdentityV1()!=aId,"BEP010 move has independent identity");
 black::Scene localScene;
 black::horizon::LocalLightV1 local;
 local.position={1,2,3};
 check(localScene.SetLocalLightsV1(std::span(&local,1))&&localScene.LocalLightsV1().size()==1&&
       localScene.LocalLightsRevisionV1()==1&&localScene.Revision()==1&&localScene.MeshRevision()==0&&
       localScene.LightingRevision()==0,"BEP015 local-light isolated revision");
 check(localScene.SetLocalLightsV1(std::span(&local,1))&&localScene.Revision()==1,"BEP015 idempotent local lights");
 std::vector<std::uint32_t> packed;
 auto view=black::math::LookAtRH({1,2,5},{1,2,4},{0,1,0});
 check(localScene.PackLocalLightsViewV1(view,packed)&&packed.size()==16&&
       std::bit_cast<float>(packed[0])==0&&std::bit_cast<float>(packed[1])==0&&
       std::bit_cast<float>(packed[2])==2,"BEP015 world to view packed position");

 {
     std::vector<std::uint32_t> result,scratch;
     check(localScene.PackLocalLightsViewV1(view,result,scratch)&&result==packed,
           "reusable light pack exact baseline");
     check(localScene.PackLocalLightsViewV1(view,result,scratch)&&result==packed,
           "reusable light pack warm second buffer");
     const auto first=result.data(),second=scratch.data();
     for(int i=0;i<64;++i) {
         check(localScene.PackLocalLightsViewV1(view,result,scratch)&&result==packed,
               "warmed light pack exact output");
         check((result.data()==first||result.data()==second)&&
               (scratch.data()==first||scratch.data()==second),"no new warmed light allocation");
     }
     auto bad=view;bad.at(0,0)=2;
     check(!localScene.PackLocalLightsViewV1(bad,result,scratch)&&result==packed,
           "reusable light pack remains transactional");
     check(!localScene.PackLocalLightsViewV1(view,result,result)&&result==packed,
           "scratch/output alias refused");
     std::cout<<"Warm light packing: 64 exact calls, two reused allocations\n";
 }
 auto invalidView=view;invalidView.at(0,0)=2;
 auto saved=packed;
 check(!localScene.PackLocalLightsViewV1(invalidView,packed)&&packed==saved,"BEP015 nonrigid view rejected transactionally");

 {
     using namespace black::limits;
     const auto old=Snapshot(Kind::LocalLights);
     std::vector<black::horizon::LocalLightV1> excessive(Maximum(Kind::LocalLights)+1,local);
     check(!localScene.SetLocalLightsV1(excessive)&&localScene.LocalLightsV1().size()==1&&
           localScene.LocalLightsRevisionV1()==1,"local light ceiling refuses transactionally");
     const auto after=Snapshot(Kind::LocalLights);
     check(after.rejections==old.rejections+1&&after.largestRejected.observed>=excessive.size()&&
           after.largestRejected.maximum==Maximum(Kind::LocalLights),
           "local light structured limit telemetry");
 }
 local.radius=-1;
 check(!localScene.SetLocalLightsV1(std::span(&local,1))&&localScene.LocalLightsRevisionV1()==1&&
       localScene.LocalLightsV1()[0].radius==5,"BEP015 invalid local light transactional");
 check(localScene.SetLocalLightsV1({})&&localScene.LocalLightsV1().empty()&&
       localScene.LocalLightsRevisionV1()==2,"BEP015 clear local lights");

 // Movable/customizable cloud layers use the same transactional weather path.
 {
     using namespace black::horizon;
     const auto registry=MakeBuiltinWeatherRegistryV1();
     WeatherEnvironmentV1 weather;
     CloudLayerV1 cloud;
     cloud.id="movable_cloud";
     cloud.enabled=true;
     cloud.densityId=std::string(kCloudEllipsoidV1);
     cloud.densityParameters={5,3,7,.8f,.18f};
     cloud.placement.originMeters={0,0,0};
     cloud.placement.bounded=true;
     cloud.placement.localMinMeters={-100,-100,-100};
     cloud.placement.localMaxMeters={100,100,100};
     weather.cloudLayers.push_back(cloud);
     black::Scene clouds;
     check(clouds.SetWeatherV1(weather,registry)&&clouds.Revision()==1&&
           clouds.WeatherRevision()==1,"cloud edit fixture installs weather");

     WeatherPlacementV1 moved;
     moved.originMeters={0,0,0};
     moved.bounded=true;
     moved.localMinMeters={-100,-100,-100};
     moved.localMaxMeters={100,100,100};
     moved.windMetersPerSecond={2,0,-1};
     moved.timeOffsetSeconds=.5f;
     check(clouds.SetCloudPlacementV1(0,moved,registry)&&
           clouds.WeatherV1().cloudLayers[0].placement==moved&&
           clouds.Revision()==2&&clouds.WeatherRevision()==2&&
           clouds.LightingRevision()==0&&clouds.AtmosphereRevision()==0,
           "cloud origin wind and time edit is isolated");
     CloudQueryV1 query{{1,0,0},0};
     float firstDensity=-1,secondDensity=-1;
     query.timeSeconds=2;
     check(SampleCloudLayerV1(clouds.WeatherV1().cloudLayers[0],registry,
                              CloudQueryV1{{1,0,0},0},firstDensity)&&
           SampleCloudLayerV1(clouds.WeatherV1().cloudLayers[0],registry,query,secondDensity)&&
           firstDensity>=0&&secondDensity>=0&&firstDensity!=secondDensity,
           "wind and time offset move the sampled cloud");

     const auto beforeInvalid=clouds.WeatherV1();
     const auto revisionBeforeInvalid=clouds.Revision();
     const auto weatherRevisionBeforeInvalid=clouds.WeatherRevision();
     check(!clouds.SetCloudPlacementV1(1,moved,registry)&&
           !clouds.SetCloudDensityParametersV1(1,{},registry)&&
           clouds.WeatherV1()==beforeInvalid&&clouds.Revision()==revisionBeforeInvalid&&
           clouds.WeatherRevision()==weatherRevisionBeforeInvalid,
           "out-of-range cloud edits are transactional");
     auto invalidPlacement=moved;
     invalidPlacement.localMaxMeters[0]=-101;
     check(!clouds.SetCloudPlacementV1(0,invalidPlacement,registry)&&
           clouds.WeatherV1()==beforeInvalid&&clouds.Revision()==revisionBeforeInvalid,
           "invalid cloud bounds preserve the prior layer");
     check(clouds.SetCloudPlacementV1(0,moved,registry)&&clouds.Revision()==revisionBeforeInvalid&&
           clouds.WeatherRevision()==weatherRevisionBeforeInvalid,
           "idempotent cloud placement does not dirty revisions");

     const float density[]={8,4,6,.7f,.2f};
     check(clouds.SetCloudDensityParametersV1(0,std::span<const float>(density),registry)&&
           clouds.WeatherV1().cloudLayers[0].densityParameters==
               std::vector<float>(std::begin(density),std::end(density))&&
           clouds.Revision()==3&&clouds.WeatherRevision()==3,
           "cloud density parameters are customizable");
     const float badDensity[]={1};
     const auto beforeBadDensity=clouds.WeatherV1();
     check(!clouds.SetCloudDensityParametersV1(0,std::span<const float>(badDensity),registry)&&
           clouds.WeatherV1()==beforeBadDensity&&clouds.Revision()==3,
           "invalid density signature rolls back");

     auto lit=clouds.WeatherV1().cloudLayers[0];
     lit.lightingId=std::string(kCloudSunLightV1);
     lit.lightingParameters={.8f,.2f};
     check(clouds.SetCloudLayerV1(0,lit,registry)&&
           clouds.WeatherV1().cloudLayers[0].lightingId==lit.lightingId&&
           clouds.Revision()==4&&clouds.WeatherRevision()==4,
           "full cloud layer replacement updates lighting provider");
     const float lighting[]={.65f,.3f};
     check(clouds.SetCloudLightingParametersV1(0,std::span<const float>(lighting),registry)&&
           clouds.WeatherV1().cloudLayers[0].lightingParameters==
               std::vector<float>(std::begin(lighting),std::end(lighting))&&
           clouds.Revision()==5&&clouds.WeatherRevision()==5,
           "cloud lighting parameters are customizable");
     const float badLighting[]={1};
     const auto beforeBadLighting=clouds.WeatherV1();
     check(!clouds.SetCloudLightingParametersV1(0,std::span<const float>(badLighting),registry)&&
           clouds.WeatherV1()==beforeBadLighting&&clouds.Revision()==5,
           "invalid lighting signature rolls back");
     auto badLayer=lit;
     badLayer.densityId="cloud.density.missing";
     check(!clouds.SetCloudLayerV1(0,badLayer,registry)&&
           clouds.WeatherV1()==beforeBadLighting&&clouds.Revision()==5,
           "invalid full-layer provider rolls back");
 }
 {
   using namespace black::echo;
   black::Scene audioScene;
   auto audioMesh=std::make_shared<black::MeshData>();
   audioMesh->vertices={{{-1,-1,-1},{1,1,1}},{{1,-1,1},{1,1,1}},{{1,1,-1},{1,1,1}},{{-1,1,1},{1,1,1}}};
   audioMesh->indices={0,1,2,0,2,3};
   auto translate=[](float x,float y,float z){auto m=black::math::Identity();m.at(3,0)=x;m.at(3,1)=y;m.at(3,2)=z;return m;};
   const auto emitter=audioScene.Add({audioMesh,translate(4,0,0)});
   const auto listenerEntity=audioScene.Add({audioMesh,translate(0,0,0)});
   const auto obstruction=audioScene.Add({audioMesh,translate(2,0,0)});
   const auto wall=audioScene.Add({audioMesh,translate(0,0,-6)});
   check(emitter&&listenerEntity&&obstruction&&wall,"audio actual Scene entities");
   SceneAudioEntityV1 source{},listenerOwner{};
   check(BindSceneAudioEntityV1(audioScene,emitter,source)&&
         BindSceneAudioEntityV1(audioScene,listenerEntity,listenerOwner),"generation-specific audio bindings");
   SceneAcousticMaterialV1 obstacleMaterial;obstacleMaterial.broadLossDbPerMetre=12;
   obstacleMaterial.extraHighLossDbPerMetre=18;
   SceneAcousticMaterialV1 wallMaterial;wallMaterial.reflectiveFaces=1u<<5;wallMaterial.reflectivity=.8f;
   std::array<SceneAcousticBindingV1,2> bindings{};
   check(BindSceneAcousticBoxV1(audioScene,obstruction,{-.5f,-1,-1},{.5f,1,1},obstacleMaterial,bindings[0])&&
         BindSceneAcousticBoxV1(audioScene,wall,{-8,-2,-.25f},{8,2,.25f},wallMaterial,bindings[1]),
         "bind local acoustic box and authored reflective face");
   SceneAcousticBindingV1 meshProxy;
   check(BindSceneMeshAcousticBoxV1(audioScene,obstruction,obstacleMaterial,meshProxy)&&meshProxy.fromMesh,
         "mesh-local acoustic proxy bounds prepared on game thread");
   SceneAcousticSnapshotV1 snapshot;
   check(BuildSceneAcousticSnapshotV1(audioScene,bindings,snapshot)&&snapshot.IsCurrent(audioScene)&&
         snapshot.Occluders().size()==2&&snapshot.Reflectors().size()==1,"build bounded actual scene snapshot");
   PreparedSpatialListenerV1 listener;
   check(PrepareSceneAudioListenerV1(audioScene,listenerOwner,{},listener),"listener follows Scene world transform");
   SpatialEmitterV1 settings;settings.nearDistance=10;settings.farDistance=50;settings.transitionMilliseconds=40;
   SceneAudioEvaluationV1 result;
   check(EvaluateSceneAudioEmitterV1(audioScene,source,settings,listener,snapshot,.4f,result)&&
         std::abs(result.direct.crossedMetres-1)<1.e-6&&result.direct.transmission<.3f&&
         result.direct.highFrequencyGain<.2f&&result.reflections.count==1&&result.voice.reflectionCount==1&&
         result.voice.reverbSend==.4f&&result.voice.transitionMilliseconds==40,"scene occlusion reflection and room sends");
   const auto original=result;
   check(audioScene.UpdateTransform(obstruction,translate(2,4,0))&&!snapshot.IsCurrent(audioScene),
         "transform revision invalidates acoustic snapshot");
   check(!EvaluateSceneAudioEmitterV1(audioScene,source,settings,listener,snapshot,.4f,result)&&
         result.direct.crossedMetres==original.direct.crossedMetres,"stale snapshot leaves controls intact");
   check(BuildSceneAcousticSnapshotV1(audioScene,bindings,snapshot)&&
         EvaluateSceneAudioEmitterV1(audioScene,source,settings,listener,snapshot,.4f,result)&&
         result.direct.crossedMetres==0&&result.direct.transmission==1&&result.reflections.count==1,
         "moved obstruction no longer muffles direct arrival");
   check(audioScene.UpdateTransform(listenerEntity,translate(3,0,0))&&
         BuildSceneAcousticSnapshotV1(audioScene,bindings,snapshot)&&
         EvaluateBoundSceneAudioV1(audioScene,listenerOwner,{},source,settings,snapshot,.4f,result)&&
         std::abs(result.direct.spatial.distance-1)<1.e-6,"single-call listener and source follow current scene");
   // Authored room zones follow the listener; tie resolution is deterministic,
   // invalid lower-priority zones still reject transactionally.
   SceneAudioEntityV1 roomOwner{};
   check(BindSceneAudioEntityV1(audioScene,wall,roomOwner),"room owner bound to scene");
   SceneAudioEntityV1 broadOwner{};
   check(BindSceneAudioEntityV1(audioScene,emitter,broadOwner),"second room owner bound");
   const RoomReverbParamsV1 outdoor{0,.2f,1,80},inner{.7f,1.2f,.4f,80};
   std::array<SceneAudioRoomV1,2> rooms{{
       {broadOwner,{-10,-10,-10},{10,10,10},{.3f,.6f,.8f,80},1},
       {roomOwner,{-10,-10,-10},{10,10,10},inner,2}}};
   SceneAudioRoomSelectionV1 selected;
   check(SelectSceneAudioRoomV1(audioScene,listenerOwner,{},rooms,outdoor,selected)&&selected.indoors&&
         selected.room.entity==wall&&selected.reverb.wetGain==inner.wetGain,"higher priority room selected");
   rooms[1].priority=1;rooms[1].localMinimum={-3,-3,-3};rooms[1].localMaximum={7,3,7};
   check(SelectSceneAudioRoomV1(audioScene,listenerOwner,{},rooms,outdoor,selected)&&selected.room.entity==wall,
         "smaller overlapping room wins tie");
   rooms[0].reverb.wetGain=2;
   check(!SelectSceneAudioRoomV1(audioScene,listenerOwner,{},rooms,outdoor,selected)&&
         selected.room.entity==wall,"invalid room leaves previous preset unchanged");
   rooms[0].reverb.wetGain=.3f;
   check(audioScene.UpdateTransform(listenerEntity,translate(30,0,0))&&
         SelectSceneAudioRoomV1(audioScene,listenerOwner,{},rooms,outdoor,selected)&&!selected.indoors&&
         selected.reverb.wetGain==0&&selected.reverb.transitionMilliseconds==80,
         "outdoor preset on zone exit");
   check(audioScene.UpdateTransform(listenerEntity,translate(3,0,0)),"listener restored for following checks");
   auto rotated=translate(0,0,-6);rotated.at(0,0)=.70710678f;rotated.at(0,2)=.70710678f;
   rotated.at(2,0)=-.70710678f;rotated.at(2,2)=.70710678f;
   check(audioScene.UpdateTransform(wall,rotated)&&!BuildSceneAcousticSnapshotV1(audioScene,bindings,snapshot),
         "reject rotated reflective face rather than invent a planar echo");
   bindings[1].material.reflectiveFaces=0;
   check(BuildSceneAcousticSnapshotV1(audioScene,bindings,snapshot)&&snapshot.Reflectors().empty(),
         "rotated conservative occluder accepted without reflection");
   check(audioScene.Remove(obstruction)&&!BuildSceneAcousticSnapshotV1(audioScene,bindings,snapshot),
         "stale entity binding rejected transactionally");
   black::Scene another=audioScene;
   check(!PrepareSceneAudioListenerV1(another,listenerOwner,{},listener),"foreign scene identity rejected");
   check(!snapshot.IsCurrent(another),"foreign acoustic snapshot rejected");
   std::cout<<"PASS Scene acoustic bindings: actual transform, occlusion, reflection, generation/revision checks\n";
 }
 return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
