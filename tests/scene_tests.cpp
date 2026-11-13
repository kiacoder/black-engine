#include "scene.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <memory>

int main() {
 int failures=0; auto check=[&](bool v,const char*m){if(!v){std::cerr<<"FAIL: "<<m<<'\n';++failures;}};
 auto mesh=std::make_shared<black::MeshData>(); mesh->vertices.resize(3); mesh->indices={0,1,2};
 black::Scene scene; check(scene.Revision()==0,"initial revision");
 auto a=scene.Add({mesh}); check(scene.Revision()==1,"add increments revision");
 auto b=scene.Add({mesh}); check(scene.Revision()==2,"second add increments revision");
 check(a && b && a!=b,"unique handles"); check(scene.Enumerate().size()==2,"enumerates live entities");
 auto changed=black::MeshInstance{mesh}; changed.world.at(3,0)=2;
 check(scene.Update(a,changed) && scene.Get(a)->world.at(3,0)==2 && scene.Revision()==3,"update increments revision");
 check(scene.Remove(a) && !scene.Get(a) && !scene.Remove(a) && scene.Revision()==4,"remove increments revision; stale removal does not");
 auto c=scene.Add({mesh}); check(c.index==a.index && c.generation!=a.generation && !scene.Get(a),"slot reuse checks generation");
 check(scene.Enumerate().size()==2 && scene.Get(b),"other entity survives");
 auto bad=std::make_shared<black::MeshData>(*mesh); bad->indices={0,1,3}; check(!scene.Add({bad}),"reject out of range index");
 bad=std::make_shared<black::MeshData>(*mesh); bad->indices={0,1}; check(!scene.Add({bad}),"reject partial triangle");
 bad=std::make_shared<black::MeshData>(*mesh); bad->vertices[0].position[0]=std::numeric_limits<float>::infinity(); check(!scene.Add({bad}),"reject nonfinite vertex");
 bad=std::make_shared<black::MeshData>(); bad->vertices.resize(4); check(!scene.Add({bad}),"reject incomplete non-indexed triangle list");
 auto nanTransform=black::MeshInstance{mesh}; nanTransform.world.at(0,0)=std::numeric_limits<float>::quiet_NaN(); check(!scene.Add(nanTransform),"reject nonfinite transform");
 check(!scene.Update({999,1},{mesh}),"reject invalid update handle");
 auto alternateMesh=std::make_shared<black::MeshData>(*mesh);
 black::MeshInstance replacement{alternateMesh}; replacement.world.at(3,1)=3.0f;
 check(scene.Update(b,replacement),"revision: update entity to replacement mesh");
 const auto* updated=scene.Get(b);
 check(updated && updated->mesh==alternateMesh && updated->world.at(3,1)==3.0f,"revision: updated snapshot owns current mesh and transform");
 check(scene.Get(c) && scene.Get(c)->mesh==mesh,"revision: unrelated entity snapshot remains unchanged");
 auto invalidReplacement=black::MeshInstance{bad};
 const auto beforeInvalid = scene.Revision();
 check(!scene.Update(b,invalidReplacement) && scene.Get(b)->mesh==alternateMesh && scene.Revision()==beforeInvalid,"rejected update preserves state and revision");
 auto added=scene.Add({mesh});
 check(added && scene.Enumerate().size()==3,"revision: add changes enumerated snapshot");
 check(scene.Remove(added) && scene.Enumerate().size()==2,"revision: remove changes enumerated snapshot");
 check(scene.Get(b) && scene.Get(c),"revision: add/remove preserves pre-existing handles");
 return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
