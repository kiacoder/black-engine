#include "scene.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <memory>
#include <vector>

int main() {
 int failures=0; auto check=[&](bool v,const char*m){if(!v){std::cerr<<"FAIL: "<<m<<'\n';++failures;}};
 auto mesh=std::make_shared<black::MeshData>(); mesh->vertices.resize(3); mesh->indices={0,1,2};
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
       !lodScene.IsBlackMeshLodEnabled(lodEntity),"removed entities discard their LOD opt-in state"); return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
