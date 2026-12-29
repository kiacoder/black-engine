#include "apps/engine/scene_editor_document.h"
#include <cstdlib>
#include <iostream>

using namespace black;
namespace app=black::app;
namespace tags=app::object_tags;
namespace doc=app::document;
static unsigned checks=0;
static void check(bool passed,const char* expr){
    ++checks;if(!passed){std::cerr<<"FAIL "<<expr<<'\n';std::exit(1);}
}
#define CHECK(...) check(bool((__VA_ARGS__)),#__VA_ARGS__)

static tags::Metadata Tags(tags::CustomIcon icon,std::wstring_view list){
    const auto parsed=tags::ParseTags(list);CHECK(parsed);return {icon,*parsed};
}
static EntityHandle ByName(const Scene& scene,const app::EditorOutlinerV1& tree,std::wstring_view name){
    for(const auto& item:scene.Enumerate())if(tree.Name(item.handle)==name)return item.handle;
    return {};
}
static void RestoreCreatedGroup(Scene& scene,app::EditorOutlinerV1& tree,const app::EntityEditHistoryV1& history){
    CHECK(tree.Sync(scene));
    for(const auto& created:history.LastCreatedGroup()){
        CHECK(created.tags);
        CHECK(tree.Rename(scene,created.handle,created.name));
        CHECK(tree.SetTags(scene,created.handle,*created.tags));
    }
    for(const auto& created:history.LastCreatedGroup())if(created.parent)
        CHECK(tree.SetParents(scene,std::span{&created.handle,1},created.parent));
}
static app::EntityLifecycleMetadata Meta(const app::EditorOutlinerV1& tree,EntityHandle h){
    return {std::wstring(tree.Name(h)),tree.Parent(h),tree.Tags(h)};
}
int main(){
    using I=tags::CustomIcon;
    auto mesh=std::make_shared<MeshData>();
    mesh->vertices={{{-1,-1,0},{1,0,0}},{{1,-1,0},{0,1,0}},{{0,1,0},{0,0,1}}};
    mesh->indices={0,1,2};
    const auto world=math::Identity();
    const auto alpha=Tags(I::Folder,L"a first,\uFFFD,\U0001F680");
    const auto beta=Tags(I::Rock,L"b second");
    const auto edited=Tags(I::Tree,L"edited, foliage");
    const auto invalid=tags::Metadata{I::Cube,{L"UPPER"}};

    Scene scene;
    const auto root=scene.Add({mesh,world}),z=scene.Add({mesh,world}),a=scene.Add({mesh,world}),other=scene.Add({mesh,world});
    CHECK(root&&z&&a&&other);
    app::EditorOutlinerV1 tree;
    CHECK(tree.Sync(scene));
    CHECK(tree.Rename(scene,root,L"Parent"));
    CHECK(tree.Rename(scene,z,L"Zed"));
    CHECK(tree.Rename(scene,a,L"Alpha"));
    CHECK(tree.Rename(scene,other,L"Other"));
    CHECK(tree.SetParents(scene,std::array{z,a},root));
    CHECK(tree.Tags(z).Empty());
    doc::SourceCatalog catalog;
    CHECK(catalog.Capture(scene));
    const auto baseline=doc::Capture(scene,tree,catalog);CHECK(baseline);
    const auto oldBytes=doc::Encode(*baseline);CHECK(oldBytes&&oldBytes->starts_with("BLACK_EDITOR_SCENE_V1 "));
    const auto oldAgain=doc::Decode(*oldBytes,catalog);CHECK(oldAgain);
    CHECK(doc::Encode(*oldAgain)==oldBytes);
    for(const auto& obj:oldAgain->objects)CHECK(obj.tags.Empty());

    const auto revision=scene.Revision();
    app::document::EditCheckpoint checkpoint;checkpoint.Mark(scene,tree);
    const auto metadataRevision=tree.MetadataRevision();
    CHECK(tree.SetTags(scene,z,beta));
    CHECK(tree.SetTags(scene,a,alpha));
    CHECK(tree.MetadataRevision()==metadataRevision+2&&scene.Revision()==revision);
    CHECK(checkpoint.Dirty(scene,tree));
    CHECK(tree.SetTags(scene,z,beta)&&tree.MetadataRevision()==metadataRevision+2);
    CHECK(!tree.SetTags(scene,z,invalid)&&tree.Tags(z)==beta);
    Scene unrelated;
    unrelated.Add({mesh,world});
    CHECK(!tree.SetTags(unrelated,z,alpha));
    CHECK(!tree.SetTags(scene,EntityHandle{9999,3},alpha));
    CHECK(tree.Rows(L"second").empty());
    CHECK(tree.ToggleExpanded(scene,root));
    auto rows=tree.Rows(L"SECOND",true);
    CHECK(rows.size()==2&&rows[0].handle==root&&rows[1].handle==z&&rows[1].depth==1);
    CHECK(tree.ToggleExpanded(scene,root));
    rows=tree.Rows({},false,true);
    CHECK(rows.size()==4&&rows[1].handle==z&&rows[2].handle==a);
    rows=tree.Rows({},true,true);
    CHECK(rows.size()==4&&rows[0].handle==other&&rows[1].handle==root&&rows[2].handle==a&&rows[3].handle==z);

    tags::Visibility filter;
    CHECK(filter.SetHidden(L"b second",true));
    CHECK(tree.HiddenHandles(scene,filter,false)==std::vector<EntityHandle>{});
    CHECK(tree.HiddenHandles(scene,filter,true)==std::vector<EntityHandle>{z});
    CHECK(!tree.HiddenHandles(unrelated,filter,true));
    CHECK(tree.TagsInUse(scene)==std::vector<std::wstring>{L"a first",L"b second",L"\uFFFD",L"\U0001F680"});
    CHECK(filter.SetHidden(L"a first",true));
    CHECK(tree.HiddenHandles(scene,filter,true)==std::vector<EntityHandle>{z,a});

    auto authored=doc::Capture(scene,tree,catalog);CHECK(authored);
    CHECK(authored->objects.size()==4);
    auto bytes=doc::Encode(*authored);CHECK(bytes&&bytes->starts_with("BLACK_EDITOR_SCENE_V2 "));
    auto parsed=doc::Decode(*bytes,catalog);CHECK(parsed&&doc::Encode(*parsed)==bytes);
    const auto token=tags::Encode(alpha);CHECK(token);
    auto corrupted=*bytes;const auto pos=corrupted.find(*token);CHECK(pos!=std::string::npos);
    corrupted.replace(pos,token->size(),"0:00d800");
    CHECK(!doc::Decode(corrupted,catalog));
    corrupted=*bytes;corrupted.erase(pos,token->size());
    CHECK(!doc::Decode(corrupted,catalog));
    corrupted=*bytes;corrupted.replace(0,std::string("BLACK_EDITOR_SCENE_V2").size(),"BLACK_EDITOR_SCENE_V1");
    CHECK(!doc::Decode(corrupted,catalog));
    Scene loaded;
    app::EditorOutlinerV1 next;
    doc::SourceCatalog fresh;
    const auto before=loaded.Add({mesh,world});
    CHECK(fresh.Capture(loaded));
    CHECK(doc::Load(loaded,next,fresh,*parsed)&&!loaded.IsAlive(before));
    const auto loadedRoot=ByName(loaded,next,L"Parent"),loadedZ=ByName(loaded,next,L"Zed"),loadedA=ByName(loaded,next,L"Alpha");
    CHECK(loadedRoot&&loadedZ&&loadedA);
    CHECK(next.Tags(loadedZ)==beta&&next.Tags(loadedA)==alpha&&next.Tags(loadedRoot).Empty());
    CHECK(next.Parent(loadedZ)==loadedRoot&&next.Parent(loadedA)==loadedRoot);
    CHECK(next.HiddenHandles(loaded,filter,true)==std::vector<EntityHandle>{loadedZ,loadedA});
    const auto loadedRev=loaded.Revision(),loadedIdentity=loaded.IdentityV1(),nextRev=next.MetadataRevision();
    auto invalidDoc=*parsed;invalidDoc.objects[0].tags=invalid;
    CHECK(!doc::Encode(invalidDoc));
    CHECK(!doc::Load(loaded,next,fresh,invalidDoc));
    CHECK(loaded.Revision()==loadedRev&&loaded.IdentityV1()==loadedIdentity&&next.MetadataRevision()==nextRev);
    CHECK(doc::Load(loaded,next,fresh,*oldAgain));
    for(const auto& item:loaded.Enumerate())CHECK(next.Tags(item.handle).Empty());

    // Exercise actual scene generations and the exact existing lifecycle
    // history transition contract used by the Win32 editor.
    app::EntityEditHistoryV1 history;
    const auto source=app::ReadEntity(scene,z);CHECK(source);
    EntityHandle duplicate{};
    CHECK(history.Duplicate(scene,*source,{L"Bad",root,invalid},duplicate)==app::EditorResult::Invalid);
    CHECK(!duplicate&&scene.Size()==4&&history.Size()==0);
    CHECK(history.Duplicate(scene,*source,{L"Copy",root,tree.Tags(z)},duplicate)==app::EditorResult::Applied);
    CHECK(history.LastCreated()&&history.LastCreated()->tags&&*history.LastCreated()->tags==beta);
    RestoreCreatedGroup(scene,tree,history);
    CHECK(tree.Tags(duplicate)==beta&&tree.Parent(duplicate)==root);
    CHECK(app::SameOwner(scene.GetMesh(duplicate),scene.GetMesh(z)));
    CHECK(tree.SetTags(scene,duplicate,edited)&&tree.Tags(z)==beta);
    CHECK(!history.UpdateRemovalMetadata(true,{L"bad",root,invalid}));
    CHECK(history.UpdateRemovalMetadata(true,Meta(tree,duplicate)));
    CHECK(history.Undo(scene)==app::EditorResult::Applied&&!scene.IsAlive(duplicate)&&tree.Sync(scene));
    CHECK(tree.Tags(duplicate).Empty());
    CHECK(history.Redo(scene)==app::EditorResult::Applied);
    const auto redo=history.LastCreated()->handle;
    CHECK(redo!=duplicate);
    RestoreCreatedGroup(scene,tree,history);
    CHECK(tree.Tags(redo)==edited&&tree.Tags(z)==beta);
    auto removal=app::ReadEntity(scene,redo);CHECK(removal);
    CHECK(history.Delete(scene,*removal,{L"Copy",root,invalid})==app::EditorResult::Invalid);
    CHECK(scene.IsAlive(redo));
    CHECK(history.Delete(scene,*removal,Meta(tree,redo))==app::EditorResult::Applied);
    CHECK(history.Undo(scene)==app::EditorResult::Applied);
    const auto resurrected=history.LastCreated()->handle;
    RestoreCreatedGroup(scene,tree,history);
    CHECK(resurrected!=redo&&tree.Tags(resurrected)==edited);
    CHECK(history.UpdateRemovalMetadata(false,Meta(tree,resurrected)));
    CHECK(history.Redo(scene)==app::EditorResult::Applied&&!scene.IsAlive(resurrected));
    CHECK(tree.Sync(scene)&&tree.Tags(resurrected).Empty());
    CHECK(scene.Remove(z));
    CHECK(tree.HiddenHandles(scene,filter,true)==std::vector<EntityHandle>{a});
    auto recycled=scene.Add({mesh,world});CHECK(recycled&&recycled!=z);
    CHECK(tree.Sync(scene)&&tree.Tags(recycled).Empty());
    CHECK(tree.HiddenHandles(scene,filter,true)==std::vector<EntityHandle>{a});
    CHECK(tree.TagsInUse(scene)==std::vector<std::wstring>{L"a first",L"\uFFFD",L"\U0001F680"});
    CHECK(!tree.SetTags(scene,z,beta));
    std::cout<<"PASS editor object tags integration: "<<checks<<" checks\n";
}
