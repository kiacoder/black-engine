#include "apps/engine/scene_editor_gizmo.h"
#include "apps/engine/scene_editor_command_provenance.h"
#include "apps/engine/scene_editor_preferences.h"
#include "apps/engine/scene_editor_recovery.h"
#include "apps/engine/scene_editor_outliner_kind.h"
#include "apps/engine/scene_editor_icon_mask.h"
#include "apps/engine/scene_editor_presentation.h"
#include "apps/engine/scene_editor_outliner.h"
#include "apps/engine/scene_editor_project_manifest.h"
#include "apps/engine/scene_editor_transform_details.h"
#include "apps/engine/scene_editor_selection_outline.h"
#include "apps/engine/scene_editor_navigation.h"
#include "apps/engine/scene_editor_asset_browser.h"
#include "apps/engine/project_horizon_editor_props.h"
#include "camera.h"
#include <iostream>
#include <cstdlib>
#include <limits>
using namespace black;
using namespace black::editor::viewport;
using black::app::EditorResult;
unsigned checks=0;
void Check(bool ok,const char* s){++checks;if(!ok){std::cerr<<"FAIL "<<s<<"\n";std::exit(1);}}
bool Near(double a,double b){return std::abs(a-b)<1e-4;}
Pixel At(const GizmoFrame& f,Point3 p){
    auto r=ProjectWorld(f.view,f.projection,f.viewport,p);Check(bool(r),"project visible");return r->pixel;
}
int main(){
    {
        namespace app=black::app;
        using V=app::EditorCommandValidityV1;
        Scene scene;app::EditorOutlinerV1 tree;app::EntityEditHistoryV1 history;
        auto mesh=std::make_shared<MeshData>();
        mesh->vertices={{{-1,-1,0},{1,1,1}},{{1,-1,0},{1,1,1}},{{0,1,0},{1,1,1}}};
        mesh->indices={0,1,2};
        const auto entity=scene.Add({mesh}),other=scene.Add({mesh});
        Check(entity&&other&&tree.Sync(scene),"provenance fixture");
        auto revisions=[&](){return app::EditorCommandRevisionsV1{tree.MetadataRevision(),2,3,4};};
        app::EditorCommandOwnerV1 first,second;
        const auto observed=first.Observe(scene,revisions(),entity);
        Check(first.Inspect(observed,scene,revisions(),entity)==V::Current,"current observation");
        Check(second.Inspect(observed,scene,revisions(),entity)==V::Foreign,"same scene and revision foreign controller");
        Check(first.Inspect({},scene,revisions(),entity)==V::Missing,"missing provenance rejected");
        Check(first.Inspect(observed,scene,revisions(),other)==V::InvalidTarget,"wrong target rejected");
        Check(first.Inspect(first.Observe(scene,revisions(),EntityHandle{999,1}),scene,revisions(),EntityHandle{999,1})==V::InvalidTarget,"dead target rejected");
        for(unsigned i=0;i<4;++i){
            auto changed=revisions();
            if(i==0)++changed.metadata;else if(i==1)++changed.project;
            else if(i==2)++changed.interaction;else ++changed.document;
            Check(first.Inspect(observed,scene,changed,entity)==V::Stale,"each editor revision invalidates observation");
        }
        Scene copy=scene;
        Check(copy.Revision()==scene.Revision()&&first.Inspect(observed,copy,revisions(),entity)==V::Stale,"same revision scene replacement rejected");
        std::optional<app::EditorCommandOwnerV1> storage(std::in_place);
        const auto old=storage->Observe(scene,revisions(),entity);
        const auto* address=&*storage;
        storage.reset();Check(old.OwnerExpired(),"destroyed owner token expires");
        storage.emplace();Check(&*storage==address,"controller reconstructed in same storage");
        Check(storage->Inspect(old,scene,revisions(),entity)==V::Expired,"storage reuse cannot adopt old command");
        auto apply=[&](app::EditorCommandOwnerV1& owner,const app::EditorCommandObservationV1& command){
            if(owner.Inspect(command,scene,revisions(),entity)!=V::Current)return false;
            const auto before=app::ReadEntity(scene,entity);
            if(!before)return false;
            auto next=before->world;next.at(3,0)+=1;
            if(!scene.UpdateTransform(entity,next))return false;
            const auto after=app::ReadEntity(scene,entity);
            return after&&history.CommitGroup(scene.IdentityV1(),std::span{&*before,1},std::span{&*after,1});
        };
        const auto base=scene.Revision();
        Check(!apply(second,observed)&&!apply(first,{})&&!apply(*storage,old),"foreign missing expired commands rejected");
        Check(scene.Revision()==base&&!history.CanUndo()&&!history.CanRedo(),"rejection leaves world and history unchanged");
        // Simulate a nested modal message pump modifying metadata after the
        // initial validation and before its affirmative result is processed.
        Check(first.Inspect(observed,scene,revisions(),entity)==V::Current,"before modal confirmation");
        Check(tree.Rename(scene,entity,L"Reentrant rename"),"nested message mutates metadata");
        const auto afterPrompt=scene.Revision();
        Check(!apply(first,observed)&&scene.Revision()==afterPrompt&&!history.CanUndo(),"stale affirmative prompt cannot mutate or add history");
        const auto fresh=first.Observe(scene,revisions(),entity);
        Check(apply(first,fresh)&&history.CanUndo(),"fresh observed edit records one undo");
        const auto afterEdit=scene.Revision();
        Check(!apply(first,fresh)&&scene.Revision()==afterEdit&&history.CanUndo()&&!history.CanRedo(),"stale replay leaves history unchanged");
        Check(first.SameOwnerAndScene(fresh,scene)&&!second.SameOwnerAndScene(fresh,scene)&&!first.SameOwnerAndScene(fresh,copy),"only same owner and scene can refresh own completed command");
        const auto priorRemoval=first.Observe(scene,revisions(),entity);
        Check(scene.Remove(entity),"remove observed entity");
        const auto replacement=scene.Add({mesh});
        Check(replacement&&replacement.index==entity.index&&replacement.generation!=entity.generation,"entity slot reused with new generation");
        Check(first.Inspect(priorRemoval,scene,revisions(),replacement)==V::Stale,"old command cannot target reused slot");
    }
    {
        namespace ed=black::app::document;namespace pp=ed::portable;
        Scene src;black::app::EditorOutlinerV1 tree;ed::SourceCatalog catalog;
        auto material=std::make_shared<horizon::MaterialAssetV1>();
        material->baseColor={2,2,horizon::ColorEncodingV1::SRGB,{255,0,0,255,0,255,0,255,0,0,255,255,255,255,0,255}};
        auto m=std::make_shared<MeshData>();m->vertices={{{-1,-1,0},{1,1,1}},{{1,-1,0},{1,1,1}},{{0,1,0},{1,1,1}}};
        m->indices={0,1,2};m->texcoords0={{{0,0}},{{1,0}},{{.5f,1}}};m->material=material;
        auto neighbor=std::make_shared<MeshData>(*m);neighbor->vertices[0].position[0]=-.75f;
        auto a=src.Add({m}),b=src.Add({neighbor});Check(a&&b&&catalog.Capture(src)&&tree.Sync(src),"portable fixture baseline");
        auto moved=math::Identity();moved.at(3,0)=2.5f;
        Check(src.UpdateTransform(a,moved)&&tree.Rename(src,a,L"Edited dependency")&&tree.Rename(src,b,L"Neighbor")&&
            tree.SetParents(src,std::span{&b,1},a),"portable fixture independent transform and parent");
        auto light=src.LightingV1();light.sun.directional.illuminanceLux=17;
        Check(src.SetLightingV1(light),"portable fixture lighting");
        const auto legacy=pp::EncodeProject(src,tree,catalog,{},pp::ProjectFormatVersion::LegacyV1);
        Check(legacy&&legacy->starts_with(pp::kMagicV1),"legacy portable fixture encoded");
        Scene old;black::app::EditorOutlinerV1 oldTree;ed::SourceCatalog oldCatalog;std::vector<pp::AssetRecord> oldRecords;
        Check(pp::DecodeProject(*legacy,old,oldTree,oldCatalog,&oldRecords)&&old.Size()==2&&
            old.WeatherV1()==horizon::WeatherEnvironmentV1{}&&oldRecords.size()==2&&oldRecords[0].label.empty(),"V1 backward compatibility");
        horizon::WeatherEnvironmentV1 weather;
        horizon::FogLayerV1 fog;fog.id="morning_mist";fog.enabled=true;fog.modelId="fog.height.exp";
        fog.parameters={.01234567f,.035f,0,0,1000};fog.placement.bounded=true;
        fog.placement.localMinMeters={-100,0,-100};fog.placement.localMaxMeters={100,80,100};
        fog.placement.windMetersPerSecond={.5f,0,0};fog.placement.timeOffsetSeconds=1.234567f;weather.fogLayers.push_back(fog);
        horizon::CloudLayerV1 cloud;cloud.id="moving_cloud";cloud.enabled=true;cloud.densityId=std::string(horizon::kCloudCellularV1);
        cloud.densityParameters={10,5,20,.8f,.1f,1.f,1.f,1.f};cloud.lightingId=std::string(horizon::kCloudBroadLightV1);
        cloud.lightingParameters={.9f,.4f,.4f};cloud.placement.originMeters={1.234567f,300,5};
        cloud.placement.windMetersPerSecond={2,.1f,0};cloud.placement.timeOffsetSeconds=.3456789f;
        weather.cloudLayers.push_back(cloud);
        const auto registry=horizon::MakeBuiltinWeatherRegistryV1();
        Check(src.SetWeatherV1(weather,registry),"V2 built-in weather fixture");
        Check(!pp::EncodeProject(src,tree,catalog,{},pp::ProjectFormatVersion::LegacyV1),"V1 writer refuses to discard weather");
        const std::array<std::wstring,2> labels{L"C:\\private\\source\\crate.glb#Crate 1",L"../vault/neighbor.gltf#Side"};
        const auto bytes=pp::EncodeProject(src,tree,catalog,labels,pp::ProjectFormatVersion::CurrentV2);Check(bytes&&bytes->starts_with(pp::kMagicV2),"V2 portable envelope encoded");
        struct GroupedDigits:std::numpunct<char>{char do_thousands_sep()const override{return '_';}std::string do_grouping()const override{return "\3";}};
        // Locale is scoped to the test process and restored immediately.
        const auto oldLocale=std::locale::global(std::locale(std::locale::classic(),new GroupedDigits));
        const auto localized=pp::EncodeProject(src,tree,catalog,labels,pp::ProjectFormatVersion::CurrentV2);
        std::locale::global(oldLocale);
        Check(localized==bytes,"V2 encoding independent of digit-grouping locale");

        Scene cold;auto stale=cold.Add({neighbor});black::app::EditorOutlinerV1 coldTree;ed::SourceCatalog coldCatalog;
        std::vector<pp::AssetRecord> records;
        Check(pp::DecodeProject(*bytes,cold,coldTree,coldCatalog,&records)&&cold.Size()==2&&!cold.IsAlive(stale),"portable cold decode no original catalog");
        Check(cold.WeatherV1()==weather,"V2 exact fog/cloud parameters, placement, wind and time");
        Check(records.size()==2&&records[0].id==1&&records[1].id==2&&records[0].contentKey!=records[1].contentKey&&
            records[0].contentKey==oldRecords[0].contentKey&&records[0].label==L"crate.glb#Crate 1"&&records[1].label==L"neighbor.gltf#Side",
            "V2 asset registry ids, stable content keys and private-path stripping");
        const std::array<std::wstring,2> roundtripLabels{records[0].label,records[1].label};
        Check(pp::EncodeProject(cold,coldTree,coldCatalog,roundtripLabels,pp::ProjectFormatVersion::CurrentV2)==bytes,"V2 byte-exact re-save");

        const auto rows=cold.Enumerate();Check(coldTree.Name(rows[0].handle)==L"Edited dependency"&&coldTree.Name(rows[1].handle)==L"Neighbor"&&
            coldTree.Parent(rows[1].handle)==rows[0].handle,"portable hierarchy and names intact");
        Check(rows[0].instance.world.values==moved.values&&rows[1].instance.world.values==math::Identity().values,"portable independent transforms intact");
        Check(rows[0].instance.mesh->material==rows[1].instance.mesh->material&&
            rows[0].instance.mesh->material->baseColor.rgba==material->baseColor.rgba&&cold.LightingV1()==light,"portable embedded texture, sharing and lighting intact");
        // Uneven free-list reuse must not alter painter order or reference IDs.
        Check(cold.Remove(rows.front().handle)&&pp::DecodeProject(*bytes,cold,coldTree,coldCatalog),"portable reload over recycled slots");
        const auto ordered=cold.Enumerate();
        Check(coldTree.Name(ordered[0].handle)==L"Edited dependency"&&coldTree.Name(ordered[1].handle)==L"Neighbor"&&
            ordered[0].instance.world.values==moved.values&&ordered[1].instance.world.values==math::Identity().values,
            "portable recycled slots preserve serialized order");
        const auto revision=cold.Revision();auto corrupt=*bytes;corrupt[corrupt.size()/2]^=1;
        Check(!pp::DecodeProject(corrupt,cold,coldTree,coldCatalog)&&cold.Revision()==revision,"portable corrupted body preserves live scene");
        Check(!pp::DecodeProject(std::string_view(*bytes).substr(0,bytes->size()-7),cold,coldTree,coldCatalog)&&cold.Revision()==revision,"portable truncation preserves live scene");
        // Correct digest does not bypass count/length checking.
        auto malformed=*bytes;const std::uint32_t huge=UINT32_MAX;
        std::memcpy(malformed.data()+pp::kMagic.size(),&huge,sizeof(huge));
        const auto digest=pp::Digest(std::string_view(malformed).substr(0,malformed.size()-8));
        std::memcpy(malformed.data()+malformed.size()-8,&digest,8);
        Check(!pp::DecodeProject(malformed,cold,coldTree,coldCatalog)&&cold.Revision()==revision,"portable oversized reference refuses before allocation");
        const auto fixChecksum=[](std::string& data){
            const auto key=pp::Digest(std::string_view(data).substr(0,data.size()-8));std::memcpy(data.data()+data.size()-8,&key,8);
        };
        auto invalidWeather=*bytes;const auto providerAt=invalidWeather.find("fog.height.exp");
        Check(providerAt!=std::string::npos,"V2 weather provider token present");
        invalidWeather.replace(providerAt,14,14,'x');fixChecksum(invalidWeather);
        const auto savedRecords=records;
        Check(!pp::DecodeProject(invalidWeather,cold,coldTree,coldCatalog,&records)&&cold.Revision()==revision&&records==savedRecords,
            "V2 unknown provider refused even with recomputed checksum, live scene and registry unchanged");
        auto invalidLabel=*bytes;const auto encoded=ed::EncodeName(L"crate.glb#Crate 1");
        Check(encoded&&invalidLabel.find(*encoded)!=std::string::npos,"V2 label field present");
        const auto injected=ed::EncodeName(std::wstring(L"/")+std::wstring(encoded->size()/6-1,L'x'));
        Check(injected&&injected->size()==encoded->size(),"V2 test label replacement length");
        invalidLabel.replace(invalidLabel.find(*encoded),encoded->size(),*injected);fixChecksum(invalidLabel);
        Check(!pp::DecodeProject(invalidLabel,cold,coldTree,coldCatalog,&records)&&cold.Revision()==revision&&records==savedRecords,
            "V2 path metadata refused, no lookup or mutation");
        auto future=*bytes;future[pp::kMagicV2.size()-2]='9';fixChecksum(future);
        Check(!pp::DecodeProject(future,cold,coldTree,coldCatalog)&&cold.Revision()==revision,"V2 unknown version refused");
        const auto v3=pp::EncodeProject(src,tree,catalog,labels,pp::ProjectFormatVersion::CurrentV3);
        Check(v3&&v3->starts_with(pp::kMagic)&&pp::UnpackChunks(*v3)==bytes,"V3 wraps exact compatible V2 payload");
        Scene coldV3;black::app::EditorOutlinerV1 coldV3Tree;ed::SourceCatalog coldV3Catalog;std::vector<pp::AssetRecord> v3Records;
        Check(pp::DecodeProject(*v3,coldV3,coldV3Tree,coldV3Catalog,&v3Records)&&v3Records==savedRecords&&coldV3.WeatherV1()==weather&&coldV3.Size()==2,
            "V3 cold decode preserves V2 asset records and weather");
        Check(pp::EncodeProject(coldV3,coldV3Tree,coldV3Catalog,roundtripLabels,pp::ProjectFormatVersion::CurrentV3)==v3,"V3 deterministic byte-exact re-save");
        const auto v4=pp::EncodeProject(src,tree,catalog,labels,pp::ProjectFormatVersion::CurrentV4);
        Check(v4&&v4->starts_with(pp::kMagicV4),"V4 legacy semantic project");
        const auto packedV4=pp::UnpackChunks(*v4);
        const auto directoryV4=packedV4?pp::InspectSemanticDirectory(*packedV4,packedV4->size()):std::nullopt;
        Check(directoryV4&&directoryV4->index.meshes.size()==2&&directoryV4->index.materials.size()==1&&
            directoryV4->index.meshes[0].materialId==1&&directoryV4->index.meshes[1].materialId==1&&
            packedV4->substr(directoryV4->prefixBytes)==*bytes,"V4 exact V2 inner payload and shared material dependency");
        const auto inner=std::string_view(*packedV4).substr(directoryV4->prefixBytes);
        const auto& texture=directoryV4->index.materials[0].textures[0];
        pp::Reader textureReader(inner.substr(texture.offset,texture.length));horizon::MaterialImageRgba8V1 image;
        pp::ImageFields(textureReader,image);
        Check(textureReader.ok&&!textureReader.Remaining()&&image.rgba==material->baseColor.rgba,"V4 individually indexed texture");
        const auto& meshSpan=directoryV4->index.meshes[1].data;
        pp::Reader meshReader(inner.substr(meshSpan.offset,meshSpan.length));std::uint32_t wireMaterial=0;meshReader.Scalar(wireMaterial);MeshData mesh;
        pp::MeshFields(meshReader,mesh);
        Check(meshReader.ok&&!meshReader.Remaining()&&wireMaterial==0&&mesh.vertices[0].position[0]==-.75f&&mesh.indices==neighbor->indices,"V4 individual mesh source");
        Scene coldV4;black::app::EditorOutlinerV1 coldV4Tree;ed::SourceCatalog coldV4Catalog;std::vector<pp::AssetRecord> v4Records;
        Check(pp::DecodeProject(*v4,coldV4,coldV4Tree,coldV4Catalog,&v4Records)&&v4Records==savedRecords&&coldV4.WeatherV1()==weather&&
            pp::EncodeProject(coldV4,coldV4Tree,coldV4Catalog,roundtripLabels,pp::ProjectFormatVersion::CurrentV4)==v4,"V4 full transactional cold decode and exact re-save");
        auto badDirectory=directoryV4->index;badDirectory.meshes[0].materialId=0;
        const auto badPrefix=pp::EncodeSemanticIndex(badDirectory);const auto badV4=pp::PackChunks(*badPrefix+std::string(inner),{},nullptr,true);
        const auto revisionV4=coldV4.Revision();
        Check(badV4&&!pp::DecodeProject(*badV4,coldV4,coldV4Tree,coldV4Catalog,&v4Records)&&coldV4.Revision()==revisionV4&&v4Records==savedRecords,
            "V4 structurally valid but wrong semantic dependency rejected transactionally");
        badDirectory=directoryV4->index;badDirectory.materials[0].textures[0].offset=0;
        const auto badRange=pp::EncodeSemanticIndex(badDirectory);
        Check(badRange&&!pp::InspectSemanticDirectory(*badRange,packedV4->size()),"V4 invalid nested range refused");
        std::cout<<"PORTABLE_PROJECT_V4 PASS semantic directory, exact V2 payload, mesh and texture IDs, dependency mismatch refusal\n";
        const auto v5=pp::EncodeProject(src,tree,catalog,labels);
        Check(v5&&v5->starts_with(pp::kMagicV5),"V5 default named project");
        auto rawV5=pp::UnpackChunks(*v5);auto named=pp::InspectSemanticDirectory(*rawV5,rawV5->size());
        Check(named&&named->index.labels==std::vector<std::wstring>{roundtripLabels.begin(),roundtripLabels.end()}&&
            rawV5->substr(named->prefixBytes)==*bytes,"V5 labels in directory, exact V2 payload");
        Check(pp::DecodeProject(*v5,coldV4,coldV4Tree,coldV4Catalog,&v4Records)&&v4Records==savedRecords&&
            pp::EncodeProject(coldV4,coldV4Tree,coldV4Catalog,roundtripLabels)==v5,"V5 exact cold roundtrip");
        auto mismatch=named->index;mismatch.labels[1]=L"wrong asset";
        auto prefix=pp::EncodeSemanticIndex(mismatch,true);
        auto wrong=pp::PackChunks(*prefix+*bytes,{},nullptr,true,true);
        const auto v5Revision=coldV4.Revision();
        Check(wrong&&!pp::DecodeProject(*wrong,coldV4,coldV4Tree,coldV4Catalog,&v4Records)&&coldV4.Revision()==v5Revision&&v4Records==savedRecords,
            "V5 contradictory index names refuse publication");
        mismatch.labels[1]=L"C:/private/file";
        Check(!pp::EncodeSemanticIndex(mismatch,true),"V5 path label refused");
        auto unicodeLabels=labels;unicodeLabels[1]=L"\u06a9\u0648\u0647";
        const auto unicode=pp::EncodeProject(src,tree,catalog,unicodeLabels);
        auto unicodeRaw=pp::UnpackChunks(*unicode);auto unicodeDir=pp::InspectSemanticDirectory(*unicodeRaw,unicodeRaw->size());
        Check(unicodeDir&&unicodeDir->index.labels[1]==unicodeLabels[1],"V5 Unicode display label roundtrip");
        // Import into another scene with an existing entity and earlier edit.
        {
            Scene dest;black::app::EditorOutlinerV1 destTree;ed::SourceCatalog destCatalog;black::app::EntityEditHistoryV1 history;
            auto existing=dest.Add({m});Check(existing&&destCatalog.Capture(dest)&&destTree.Sync(dest),"import destination baseline");
            std::vector<std::wstring> destLabels{L"Original"};auto identity=dest.IdentityV1();const auto oldToken=destCatalog.Token();
            auto placement=math::Identity();placement.at(3,0)=4;
            EntityHandle imported{};
            Check(pp::ImportMesh(dest,destTree,destCatalog,destLabels,history,neighbor,L"C:/private/Imported Toolbox",placement,imported)==EditorResult::Applied&&
                  dest.Size()==2&&dest.IdentityV1()==identity&&dest.IsAlive(existing)&&destTree.Name(imported)==L"Imported Toolbox"&&
                  destCatalog.Size()==2&&destCatalog.Token()!=oldToken&&destLabels[1]==L"Imported Toolbox","import preserves live identity and appends safe source");
            const auto importedRevision=dest.Revision();const auto importedToken=destCatalog.Token();
            EntityHandle rejected;auto invalid=placement;invalid.at(3,0)=std::numeric_limits<float>::infinity();
            Check(pp::ImportMesh(dest,destTree,destCatalog,destLabels,history,neighbor,L"bad",invalid,rejected)==EditorResult::Invalid&&
                dest.Revision()==importedRevision&&destCatalog.Token()==importedToken&&history.Size()==1,"invalid import preserves state");
            Check(history.Undo(dest)==EditorResult::Applied&&!dest.IsAlive(imported)&&dest.IsAlive(existing)&&destCatalog.Size()==2,"import undo removes instance retains asset");
            Check(history.Redo(dest)==EditorResult::Applied&&history.LastCreated()&&dest.IsAlive(history.LastCreated()->handle)&&!dest.IsAlive(imported),"import redo fresh generation");
            Check(destTree.Sync(dest)&&destTree.Rename(dest,history.LastCreated()->handle,history.LastCreated()->name),"import redo restores name");
            const auto portable=pp::EncodeProject(dest,destTree,destCatalog,destLabels);Scene restored;black::app::EditorOutlinerV1 restoredTree;ed::SourceCatalog restoredCatalog;
            std::vector<pp::AssetRecord> restoredRecords;
            Check(portable&&pp::DecodeProject(*portable,restored,restoredTree,restoredCatalog,&restoredRecords)&&restored.Size()==2&&restoredRecords[1].label==L"Imported Toolbox"&&
                restoredCatalog.Base(1)->material->baseColor.rgba==material->baseColor.rgba,"import portable cold reopen embeds material and texture");
            Check(pp::ImportMesh(dest,destTree,destCatalog,destLabels,history,neighbor,L"Imported Toolbox",placement,imported)==EditorResult::Applied&&
                destCatalog.Size()==2&&dest.Size()==3,"same owner reused without new catalog ID");
            auto independent=std::make_shared<MeshData>(*neighbor);
            auto copyMaterial=std::make_shared<horizon::MaterialAssetV1>(*neighbor->material);independent->material=copyMaterial;
            Check(pp::ImportMesh(dest,destTree,destCatalog,destLabels,history,independent,L"Independent copy",placement,imported)==EditorResult::Applied&&
                destCatalog.Size()==2&&dest.GetMesh(imported)==destCatalog.Base(1),"exact content reuse across separately decoded owners");
            auto changed=std::make_shared<MeshData>(*independent);auto changedMaterial=std::make_shared<horizon::MaterialAssetV1>(*copyMaterial);
            changedMaterial->baseColor.rgba[0]^=1;changed->material=changedMaterial;
            Check(pp::ImportMesh(dest,destTree,destCatalog,destLabels,history,changed,L"Different texture",placement,imported)==EditorResult::Applied&&
                destCatalog.Size()==3&&dest.GetMesh(imported)!=destCatalog.Base(1),"one texture byte difference prevents deduplication");
            std::cout<<"PORTABLE_IMPORT PASS append, rejection, undo/redo, fresh handle, embedded texture and exact content reuse\n";
        }
        {
            namespace pm=ed::project;pm::Manifest project{L"Project Horizon",1,{}};
            const auto one=std::make_shared<const std::string>(*v5);
            Scene empty;black::app::EditorOutlinerV1 emptyTree;ed::SourceCatalog emptyCatalog;
            Check(emptyCatalog.Capture(empty)&&emptyTree.Sync(empty),"empty project scene baseline");
            const auto blank=pp::EncodeProject(empty,emptyTree,emptyCatalog);
            Check(blank&&pm::Add(project,L"Mountain Base",one)&&pm::Add(project,L"Empty Level",std::make_shared<const std::string>(*blank)),"V6 add two independent scenes");
            project.startup=2;const auto packed=pm::EncodeV6(project);Check(packed&&packed->starts_with(pm::kMagicV6),"V6 manifest encode");
            const auto directory=pm::Inspect(*packed,packed->size());auto opened=pm::Decode(*packed);
            Check(directory&&directory->startup==2&&directory->scenes.size()==2&&opened&&opened->name==project.name&&
                *opened->Find(1)->bytes==*v5&&*opened->Find(2)->bytes==*blank&&pm::EncodeV6(*opened)==packed,"V6 exact manifest and separate scene snapshots");
            Scene startup;black::app::EditorOutlinerV1 startupTree;ed::SourceCatalog startupCatalog;
            Check(pp::DecodeProject(*opened->Find(opened->startup)->bytes,startup,startupTree,startupCatalog)&&startup.Size()==0,"V6 blank startup scene decodes");
            Check(!pm::Rename(*opened,2,L"Mountain Base")&&!pm::Rename(*opened,2,L"../folder")&&pm::Rename(*opened,2,L"New Level"),"V6 duplicate/path names rejected");
            auto corrupted=*packed;corrupted.back()^=1;
            Check(!pm::Decode(corrupted)&&!pm::Decode(std::string_view(*packed).substr(0,packed->size()-1)),"V6 corrupt/truncated inactive snapshot refused");
            Check(!pm::Add(*opened,L"Nested",std::make_shared<const std::string>(*packed)),"V6 nested project refused");
            std::cout<<"PORTABLE_MANIFEST PASS two snapshots, startup, byte-exact roundtrip, name validation, corruption and nesting refusal\n";
            Check(pm::Add(project,L"Mountain Base copy",std::make_shared<const std::string>(*v5)),"V7 duplicate archive fixture");
            pm::StorageStats stats;const auto shared=pm::Encode(project,&stats);const auto separate=pm::EncodeV6(project);
            Check(shared&&separate&&shared->starts_with(pm::kMagic)&&shared->size()<separate->size()&&stats.uniqueChunks<stats.chunkRefs,"V7 exact stored chunks physically deduplicated");
            auto pooled=pm::Inspect(*shared,shared->size());auto unpacked=pm::Decode(*shared);
            Check(pooled&&pooled->packed&&pooled->scenes[0].refs==pooled->scenes[2].refs&&unpacked&&
                  *unpacked->Find(1)->bytes==*v5&&*unpacked->Find(2)->bytes==*blank&&*unpacked->Find(3)->bytes==*v5&&pm::Encode(*unpacked)==shared,
                  "V7 shared offsets, byte-exact reconstruction and deterministic resave");
            auto broken=*shared;broken.back()^=1;
            Check(!pm::Decode(broken),"V7 corrupt shared blob rejected");
            auto invalid=*shared;std::uint32_t headerBytes=0;std::memcpy(&headerBytes,invalid.data()+pm::kMagic.size(),4);
            pp::Reader reader(std::string_view(invalid).substr(pm::kMagic.size()+4),pm::kMagic.size()+4);
            std::uint32_t count=0,startupId=0,blobs=0,id=0;std::uint64_t length=0;std::string title,name,innerHeader;
            reader.Scalar(count);reader.Scalar(startupId);reader.Scalar(blobs);reader.Text(title,pm::kMaxNameBytes);
            reader.Scalar(id);reader.Scalar(length);reader.Text(name,pm::kMaxNameBytes);reader.Text(innerHeader,pm::kMaxInnerHeader);
            const auto ref=reader.Position();const std::uint32_t zero=0;std::memcpy(invalid.data()+ref,&zero,4);
            const auto hd=pp::Digest(std::string_view(invalid).substr(0,headerBytes-8));std::memcpy(invalid.data()+headerBytes-8,&hd,8);
            Check(!pm::Inspect(invalid,invalid.size())&&!pm::Decode(invalid),"V7 invalid shared reference rejected even with corrected header digest");
            std::cout<<"PORTABLE_V7_POOL PASS "<<stats.chunkRefs<<" references -> "<<stats.uniqueChunks<<" distinct chunks, "<<separate->size()<<" -> "<<shared->size()<<" bytes\n";
            Check(tree.Rename(src,a,L"Edited dependency with a longer name"),"V8 variable-length scene metadata fixture");
            auto offsetScene=pp::EncodeProject(src,tree,catalog,labels);Check(offsetScene&&tree.Rename(src,a,L"Edited dependency"),"V8 shifted scene encoded");
            pm::Manifest semantic{L"Semantic project",2,{}};
            Check(pm::Add(semantic,L"Base",one)&&pm::Add(semantic,L"Shifted",std::make_shared<const std::string>(*offsetScene)),"V8 independent shifted scenes");
            pm::SemanticStats semanticStats;const auto v8=pm::EncodeSemantic(semantic,&semanticStats);Check(v8&&v8->starts_with(pm::kMagicV8)&&semanticStats.unique<semanticStats.refs,"V8 semantic sharing");
            const auto directory8=pm::Inspect(*v8,v8->size());const auto logical1=pp::UnpackChunks(*v5),logical2=pp::UnpackChunks(*offsetScene);
            const auto ix1=pp::InspectSemanticDirectory(*logical1,logical1->size()),ix2=pp::InspectSemanticDirectory(*logical2,logical2->size());
            const auto start1=ix1->prefixBytes+ix1->index.meshes[0].data.offset+4,start2=ix2->prefixBytes+ix2->index.meshes[0].data.offset+4;
            const auto& s1=*directory8->Find(1);const auto& s2=*directory8->Find(2);
            const auto i1=std::upper_bound(s1.ends.begin(),s1.ends.end(),start1)-s1.ends.begin(),i2=std::upper_bound(s2.ends.begin(),s2.ends.end(),start2)-s2.ends.begin();
            Check(directory8&&directory8->semanticStorage&&start1!=start2&&s1.refs[i1]==s2.refs[i2],"V8 identical geometry shares blob despite shifted offsets");
            auto read=[&](const pp::ChunkEntry& e){return pp::DecodeStoredChunk(std::string_view(*v8).substr(e.offset,e.storedBytes),e);};
            Check(pm::ReadSemanticRange(*directory8,s2,start2-2,20,read)==std::optional{logical2->substr(start2-2,20)},"V8 range crosses material ID and geometry boundary");
            auto semanticRecovered=pm::Decode(*v8);
            Check(semanticRecovered&&pp::UnpackChunks(*semanticRecovered->Find(1)->bytes)==logical1&&pp::UnpackChunks(*semanticRecovered->Find(2)->bytes)==logical2&&pm::EncodeSemantic(*semanticRecovered)==v8,"V8 exact logical roundtrip and deterministic resave");
            auto bad8=*v8;bad8.back()^=1;Check(!pm::Decode(bad8),"V8 damaged fragment rejected");
            std::cout<<"PORTABLE_V8_SEMANTIC PASS shifted record offsets, "<<semanticStats.refs<<" refs -> "<<semanticStats.unique<<" exact fragments\n";
            auto lazy=pm::OpenLazy(std::make_shared<const std::string>(*v8));
            Check(lazy&&lazy->backing&&!lazy->Find(1)->bytes&&!lazy->Find(2)->bytes,"lazy manifest retains shared outer backing without archive reconstruction");
            Scene lazyScene;black::app::EditorOutlinerV1 lazyTree;ed::SourceCatalog lazyCatalog;std::vector<pp::AssetRecord> lazyRecords;
            Check(pm::DecodeScene(*lazy,1,lazyScene,lazyTree,lazyCatalog,&lazyRecords)&&lazyScene.Size()==2&&lazyRecords==savedRecords&&
                !lazy->Find(1)->bytes&&!lazy->Find(2)->bytes,"V8 direct logical selected scene activation without compression roundtrip");
            Check(pm::DecodeScene(*lazy,2,lazyScene,lazyTree,lazyCatalog)&&lazyScene.Size()==2&&
                pm::WorkingBudget(*lazy)&&pm::MaterializeAll(*lazy)&&!lazy->backing&&*lazy->Find(1)->bytes==*v5&&*lazy->Find(2)->bytes==*offsetScene,
                "lazy scene switch and explicit full materialization preserve exact archives");
            auto lazyV6=pm::OpenLazy(std::make_shared<const std::string>(*packed));
            auto lazyV7=pm::OpenLazy(std::make_shared<const std::string>(*shared));
            Check(lazyV6&&lazyV7&&pm::DecodeScene(*lazyV6,2,lazyScene,lazyTree,lazyCatalog)&&lazyScene.Size()==0&&
                  pm::DecodeScene(*lazyV7,3,lazyScene,lazyTree,lazyCatalog)&&lazyScene.Size()==2,"V6/V7 lazy activation compatible");
            Check(!pm::OpenLazy(std::make_shared<const std::string>(bad8)),"lazy open still checks stored fragment corruption");
            // Structurally valid inactive V5 with invalid logical content is
            // not deserialized until requested; refusal must preserve live scene.
            auto invalidArchive=pp::PackChunks("invalid logical scene",{},nullptr,true,true);
            pm::Manifest deferred{L"Deferred validation",1,{}};
            Check(invalidArchive&&pm::Add(deferred,L"Valid scene",one)&&pm::Add(deferred,L"Invalid scene",std::make_shared<const std::string>(*invalidArchive)),"deferred invalid scene fixture");
            auto lazyBad=pm::OpenLazy(std::make_shared<const std::string>(*pm::Encode(deferred)));
            Check(lazyBad&&pm::DecodeScene(*lazyBad,1,lazyScene,lazyTree,lazyCatalog),"valid startup remains accessible");
            const auto priorRevision=lazyScene.Revision(),priorIdentity=lazyScene.IdentityV1();
            Check(!pm::DecodeScene(*lazyBad,2,lazyScene,lazyTree,lazyCatalog)&&lazyScene.Revision()==priorRevision&&lazyScene.IdentityV1()==priorIdentity,"invalid inactive scene refusal preserves live scene");
            std::cout<<"PORTABLE_LAZY PASS V6/V7/V8 backing, selected scene activation, deferred refusal, exact materialization\n";
            auto incremental=pm::OpenLazy(std::make_shared<const std::string>(*v8));pm::IncrementalStats unchangedStats;
            Check(incremental&&pm::EncodeSemanticIncremental(*incremental,nullptr,&unchangedStats)==v8&&unchangedStats.deferredScenes==2&&
                unchangedStats.newFragments==0&&unchangedStats.reusedFragments==semanticStats.unique,"V8 unchanged incremental save is byte exact");
            Check(tree.Rename(src,a,L"Incremental changed metadata"),"V8 incremental metadata fixture");
            auto direct=pp::EncodeLogicalV5(src,tree,catalog,labels);auto canonical=pp::EncodeProject(src,tree,catalog,labels);
            Check(direct&&canonical&&pp::UnpackChunks(*canonical)==direct&&tree.Rename(src,a,L"Edited dependency"),"direct logical encoding equals canonical V5 payload");
            pm::LogicalOverride change{1,*direct};pm::IncrementalStats changedStats;
            const auto reused=pm::EncodeSemanticIncremental(*incremental,&change,&changedStats);
            auto rebuilt=*incremental;rebuilt.scenes[0].bytes=std::make_shared<const std::string>(*canonical);
            Check(pm::MaterializeAll(rebuilt)&&reused&&pm::EncodeSemantic(rebuilt)==reused&&changedStats.deferredScenes==1&&
                changedStats.logicalOverrides==1&&changedStats.materializedScenes==0&&changedStats.reusedFragments>changedStats.newFragments,
                "V8 edited scene reuses exact old fragments and defers untouched scene");
            auto wrongDigest=*v8;std::uint32_t h8=0;std::memcpy(&h8,wrongDigest.data()+pm::kMagicV8.size(),4);
            wrongDigest[h8-16]^=1;const auto checksum8=pp::Digest(std::string_view(wrongDigest).substr(0,h8-8));std::memcpy(wrongDigest.data()+h8-8,&checksum8,8);
            auto badLazy=pm::OpenLazy(std::make_shared<const std::string>(wrongDigest));
            Check(badLazy&&!pm::EncodeSemanticIncremental(*badLazy),"incremental writer checks raw digest of reused fragments");
            std::cout<<"PORTABLE_V8_INCREMENTAL PASS old="<<changedStats.reusedFragments<<" new="<<changedStats.newFragments<<" deferred="<<changedStats.deferredScenes<<" exact eager parity\n";
        }
        const auto nested=pp::PackChunks(*v3);const auto v3Revision=coldV3.Revision();
        Check(nested&&!pp::DecodeProject(*nested,coldV3,coldV3Tree,coldV3Catalog)&&coldV3.Revision()==v3Revision,"nested V3 expansion refused");
        std::string mixed(pp::kChunkBytes*2u+137u,'A');
        std::uint32_t rng=0x65b3b148u;
        for(std::size_t i=pp::kChunkBytes;i<2u*pp::kChunkBytes;++i){
            rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;mixed[i]=static_cast<char>(rng&255u);
        }
        const auto packed=pp::PackChunks(mixed);Check(bool(packed),"V3 mixed compressible/incompressible blocks");
        const auto index=pp::InspectChunks(*packed);
        Check(index&&index->entries.size()==3&&index->entries[0].codec==pp::ChunkCodec::Lz&&
            index->entries[1].codec==pp::ChunkCodec::Raw&&index->entries[2].codec==pp::ChunkCodec::Lz,"V3 automatic raw fallback and independent chunks");
        Check(pp::ReadChunk(*packed,*index,1)==std::optional{mixed.substr(pp::kChunkBytes,pp::kChunkBytes)}&&
            pp::ReadChunk(*packed,*index,2)==std::optional{mixed.substr(2u*pp::kChunkBytes)}&&pp::UnpackChunks(*packed)==std::optional{mixed},
            "V3 random chunk access and exact whole reconstruction");
        auto damaged=*packed;damaged[index->payloadOffset]^=1;
        Check(pp::InspectChunks(damaged)&&!pp::ReadChunk(damaged,*index,0)&&
            pp::ReadChunk(damaged,*index,1)==std::optional{mixed.substr(pp::kChunkBytes,pp::kChunkBytes)}&&
            !pp::UnpackChunks(damaged),"V3 damage isolated to one chunk; full open fails");
        auto wrongIndex=*packed;const std::uint64_t badOffset=1;
        std::memcpy(wrongIndex.data()+pp::kMagic.size()+16,&badOffset,8);
        const auto indexHash=pp::Digest(std::string_view(wrongIndex).substr(0,index->payloadOffset-8));
        std::memcpy(wrongIndex.data()+index->payloadOffset-8,&indexHash,8);
        Check(!pp::InspectChunks(wrongIndex)&&!pp::UnpackChunks(wrongIndex),"V3 out-of-order offset refused despite valid directory checksum");
        Check(!pp::InspectChunks(std::string_view(*packed).substr(0,packed->size()-1)),"V3 truncated final chunk refused");
        const auto directory=pp::InspectChunkDirectory(std::string_view(*packed).substr(0,index->payloadOffset),packed->size());
        Check(directory&&directory->entries.size()==3&&directory->decodedBytes==mixed.size(),"V3 directory-only inspection");
        Check(!pp::InspectChunkDirectory(std::string_view(*packed).substr(0,index->payloadOffset-1),packed->size())&&
              !pp::InspectChunkDirectory(std::string_view(*packed).substr(0,index->payloadOffset),packed->size()+1),"V3 directory size checks");
        std::vector<std::size_t> touched;
        auto get=[&](std::size_t i){touched.push_back(i);return pp::ReadChunk(*packed,*directory,i);};
        Check(pp::ReadChunkRange(*directory,pp::kChunkBytes-8,20,get)==std::optional{mixed.substr(pp::kChunkBytes-8,20)}&&
              touched==std::vector<std::size_t>{0,1},"V3 boundary read touches exactly two chunks");
        touched.clear();
        Check(pp::ReadChunkRange(*directory,mixed.size()-12,12,get)==std::optional{mixed.substr(mixed.size()-12)}&&
              touched==std::vector<std::size_t>{2},"V3 final range touches only final chunk");
        touched.clear();
        Check(!pp::ReadChunkRange(*directory,mixed.size(),1,get)&&!pp::ReadChunkRange(*directory,0,pp::kChunkBytes+1,get)&&
              pp::ReadChunkRange(*directory,mixed.size(),0,get)==std::optional{std::string{}}&&touched.empty(),"V3 bounded invalid and empty ranges");
        pp::ChunkWriteStats reuse;
        Check(pp::PackChunks(mixed,*packed,&reuse)==packed&&reuse.total==3&&reuse.reused==3,"V3 full verified chunk reuse");
        auto edited=mixed;edited[pp::kChunkBytes+123]^=1;
        const auto fresh=pp::PackChunks(edited);
        Check(pp::PackChunks(edited,*packed,&reuse)==fresh&&reuse.total==3&&reuse.reused==2&&pp::UnpackChunks(*fresh)==std::optional{edited},
            "V3 single changed chunk re-encoded with exact output");
        Check(pp::PackChunks(mixed,damaged,&reuse)==packed&&reuse.reused==2,"V3 corrupted prior chunk re-encoded");
        Check(pp::PackChunks(mixed,wrongIndex,&reuse)==packed&&reuse.reused==0,"V3 invalid prior directory ignored");
        Check(pp::PackChunks(mixed,*bytes,&reuse)==packed&&reuse.reused==0,"V3 legacy prior payload ignored");
        edited=mixed;edited.append(17,'Z');
        Check(pp::PackChunks(edited,*packed,&reuse)==pp::PackChunks(edited)&&reuse.total==3&&reuse.reused==2,
            "V3 changed final size re-encoded");
        Check(pp::EncodeProject(coldV3,coldV3Tree,coldV3Catalog,roundtripLabels,pp::ProjectFormatVersion::CurrentV3,*v3,&reuse)==v3&&reuse.total==reuse.reused,
            "V3 project save integrates exact chunk reuse");
        const std::string overlap{char(0),'A',char(0x81),char(1),char(0)};
        Check(pp::DecompressChunk(overlap,6)==std::optional{std::string("AAAAAA")}&&
            !pp::DecompressChunk(std::string{char(0x80),char(0),char(0)},4)&&
            !pp::DecompressChunk(std::string{char(0x80),char(1),char(0)},4),"V3 bounded overlapping copy and invalid distance rejection");
        std::cout<<"PORTABLE_PROJECT_V3 PASS exact V2 payload, raw fallback, independent chunk random access, corrupt/truncated index and payload refusal, deterministic re-save\n";
        std::cout<<"PORTABLE_PROJECT_V2 PASS V1 migration, exact weather/asset metadata roundtrip, private path removal and transactional malformed input refusal\n";
        std::cout<<"PORTABLE_PROJECT PASS embedded textures/material sharing, hierarchy, independent transforms and corruption refusal\n";
    }
    {
        namespace icon=black::app::editor_icon_mask;
        Check(icon::Data().valid&&black::app::lucide_editor_icons::spans.size()==31,"all Lucide atlas spans decode");
        for(std::size_t i=0;i<icon::Data().masks.size();++i)for(unsigned n:{12u,20u,32u,48u}){
            unsigned ink=0,clear=0,soft=0;
            for(unsigned y=0;y<n;++y)for(unsigned x=0;x<n;++x){
                const auto a=icon::Coverage(i,x,y,n);ink+=a>0;clear+=a==0;soft+=a>0&&a<255;
            }
            Check(ink>0&&clear>0&&soft>0,"official icon remains recognizable, transparent and antialiased at each DPI");
        }
        Check(icon::Data().masks[5]==icon::Data().masks[28],"shared upstream box icon byte identical");
        Check(icon::Coverage(999,0,0,12)==0&&icon::Coverage(0,12,0,12)==0&&icon::Coverage(0,0,0,0)==0,"out-of-range icon and sample denied");
        Check(icon::Premultiplied(128,255,128,64)==0x80804020u&&icon::Premultiplied(0,255,255,255)==0,"premultiplied icon color and transparency");
    }
    {
        namespace kind=black::app::outliner_kind;using K=kind::Kind;
        Check(kind::Classify(L"terrain/valley.glb",L"renamed",false,false)==K::Terrain,"terrain classification from original asset");
        Check(kind::Classify(L"props/rock1.glb",L"tree",false,false)==K::Rock,"rename does not falsify source category");
        Check(kind::Classify(L"vegetation/tree3.glb",L"tree",false,false)==K::Tree,"tree icon category");
        Check(kind::Classify(L"vegetation/foliage.glb#grass tuft 2",L"grass",false,false)==K::Foliage,"partition source foliage category");
        Check(kind::Classify(L"props/unknown.glb",L"named rock",false,false)==K::Mesh,"unknown remains mesh rather than guessed type");
        Check(kind::Classify(L"",L"any",true,false)==K::Assembly,"real branch group category");
        Check(kind::Classify(L"",L"any",false,true)==K::Skinned,"real skin stream category");
        Check(kind::Classify(L"",L"CLIFFS",false,false)==K::Terrain,"fallback authored name classification");
        Check(std::wstring_view(kind::Label(K::Rock))==L"Rock"&&std::wstring_view(kind::Label(K::Mesh))==L"Mesh","type text labels");
    }
    {
        namespace pref=black::app::editor_preferences;
        const pref::Settings defaults;
        Check(pref::Valid(defaults)&&defaults.moveSnap==.01f&&defaults.fineGain==.1f&&defaults.snapEnabled,"centimeter snap and fine settings default");
        auto encoded=pref::Encode(defaults);
        Check(encoded&&pref::Decode(*encoded)==defaults,"preferences exact round trip");
        auto disabled=defaults;disabled.autosave=false;
        Check(pref::Decode(*pref::Encode(disabled))==disabled&&pref::Decode(encoded->substr(0,encoded->find("autosave=")))==defaults,"autosave opt-out persists and old preferences migrate");
        namespace recovery=black::app::document::recovery;
        recovery::Cadence cadence;cadence.Reset(100);recovery::Stamp stamp{1,2,3,4};
        const auto due=100+recovery::Cadence::intervalMs;
        Check(!cadence.Due(due-1,60000,true,false,stamp)&&!cadence.Due(due,1,true,false,stamp)&&
              !cadence.Due(due,60000,true,true,stamp)&&!cadence.Due(due,60000,false,false,stamp),"autosave delay, idle, drag and clean gates");
        Check(cadence.Due(due,60000,true,false,stamp),"dirty idle autosave due");
        cadence.Attempt(due);cadence.Saved(stamp);
        Check(!cadence.Due(due+recovery::Cadence::intervalMs,60000,true,false,stamp),"unchanged recovery not rewritten");
        ++stamp.project;
        Check(cadence.Due(due+recovery::Cadence::intervalMs,60000,true,false,stamp),"manifest-only change triggers recovery");
        cadence.Attempt(due+recovery::Cadence::intervalMs);
        Check(!cadence.Due(due+recovery::Cadence::intervalMs+1,60000,true,false,stamp),"failed autosave waits before retry");
        Check(!defaults.objectTags&&defaults.chromeArt==0,"optional organization and artwork default off");
        Check(pref::Decode(encoded->substr(0,encoded->find("object_tags=")))==defaults,"legacy preference record migrates with optional features disabled");
        for(unsigned art=0;art<=5;++art){auto styled=defaults;styled.chromeArt=art;styled.objectTags=true;
            Check(pref::Decode(*pref::Encode(styled))==styled,"all five artwork choices and none preserve preferences");}
        auto invalidArt=defaults;invalidArt.chromeArt=6;Check(!pref::Encode(invalidArt),"invalid artwork rejected");
        auto invalidTag=*encoded;invalidTag.replace(invalidTag.find("object_tags=0"),13,"object_tags=2");Check(!pref::Decode(invalidTag),"invalid tag feature flag rejected");
        auto custom=defaults;
        for(const auto& f:pref::numbers)custom.*f.value=f.minimum;
        for(const auto& f:pref::flags)custom.*f.value=!(defaults.*f.value);
        Check(pref::Decode(*pref::Encode(custom))==custom,"all minimum settings and changed flags round trip");
        for(const auto& f:pref::numbers)custom.*f.value=f.maximum;
        Check(pref::Decode(*pref::Encode(custom))==custom,"all maximum settings round trip");
        auto invalid=defaults;invalid.moveGain=0;Check(!pref::Encode(invalid),"zero gain rejected");
        invalid=defaults;invalid.lookGain=std::numeric_limits<float>::quiet_NaN();Check(!pref::Encode(invalid),"nonfinite settings rejected");
        invalid=defaults;invalid.moveSnap=-1;Check(!pref::Encode(invalid),"negative snap refused");
        auto bad=*encoded;bad.replace(bad.find("move_gain="),10,"bad_gain=");
        Check(!pref::Decode(bad)&&!pref::Decode(encoded->substr(0,encoded->size()-1))&&
            !pref::Decode(*encoded+"unknown=1\n")&&!pref::Decode(std::string(4097,'x')),"malformed/truncated/unknown/oversized preferences rejected");
        auto unknownBool=*encoded;unknownBool.replace(unknownBool.find("snap_enabled=1"),14,"snap_enabled=2");
        Check(!pref::Decode(unknownBool),"invalid boolean rejected");
    }
    {
        namespace number=black::app::editor_number;
        for(const auto& [value,label]:std::array<std::pair<float,std::wstring_view>,8>{{
            {.46f,L"0.46"},{.48f,L"0.48"},{.49f,L"0.49"},{.05f,L"0.05"},{-0.f,L"0"},{32.f,L"32"},{1.f,L"1"},{-.125f,L"-0.125"}}}){
            const auto text=number::Format(value);
            Check(std::wstring_view(text.data())==label,"clean inspector numeric label");
            const auto parsed=number::Parse(text.data());
            Check(parsed&&*parsed==value,"clean number retains original value");
        }
        Check(number::Parse(L"  +.25  ")==.25f&&number::Parse(L"-1e-4")==-1e-4f,"ordinary decimal input accepted");
        Check(!number::Parse(L"nan")&&!number::Parse(L"inf")&&!number::Parse(L"1.0x")&&!number::Parse(L"1e9999")&&!number::Parse(L"++1")&&!number::Parse(L"+-1")&&!number::Parse(L"  "),"invalid numbers refused");
        std::uint32_t bits=0x9e3779b9u;unsigned tested=0;
        for(unsigned i=0;i<16384;++i){
            bits=bits*1664525u+1013904223u;
            const auto value=std::bit_cast<float>(bits);
            if(!std::isfinite(value)||value==0)continue;
            const auto text=number::Format(value);const auto parsed=number::Parse(text.data());
            Check(parsed&&std::bit_cast<std::uint32_t>(*parsed)==bits,"shortest text round-trips exact float bits");
            ++tested;
        }
        Check(tested>16000,"deterministic float-domain coverage");
    }

    Camera cam{};cam.position={0,0,8};
    GizmoFrame f{cam.View(),math::PerspectiveFovRH(1.05f,800.f/600.f,.1f,100.f),{0,0,800,600}};
    auto m=math::Identity();m.at(3,0)=1;m.at(3,1)=2;
    const auto p=GizmoPivot(m);const auto start=At(f,{1.5,2.5,0}),end=At(f,{2.22,1.22,0});
    auto plane=BeginGizmo(GizmoMode::Translate,GizmoHandle::XY,GizmoSpace::World,m,f,start,{.25,0,0});
    Check(bool(plane),"XY plane starts");auto moved=PreviewGizmo(*plane,end);
    Check(moved&&Near(moved->at(3,0),1.75)&&Near(moved->at(3,1),.75)&&Near(moved->at(3,2),0),"plane exact two-axis snapping");
    Check(PreviewGizmo(*plane,start)->values==m.values,"frozen drag origin");
    auto free=BeginGizmo(GizmoMode::Translate,GizmoHandle::Free,GizmoSpace::World,m,f,start);
    Check(free&&PreviewGizmo(*free,end)&&Near(PreviewGizmo(*free,end)->at(3,0),1.72),"camera-plane translation");
    auto axis=BeginGizmo(GizmoMode::Translate,GizmoHandle::X,GizmoSpace::World,m,f,At(f,{2,2,0}));
    Check(axis&&Near(PreviewGizmo(*axis,At(f,{3,2,0}))->at(3,0),2),"single axis");
    auto precise=BeginGizmo(GizmoMode::Translate,GizmoHandle::X,GizmoSpace::World,m,f,At(f,{2,2,0}),{.001,0,0},nullptr,80,{},.01);
    Check(precise&&Near(PreviewGizmo(*precise,At(f,{3,2,0}))->at(3,0),1.01),"fine gain applies before centimeter/millimeter snap");
    Check(precise&&Near(PreviewGizmo(*precise,At(f,{2.1,2,0}))->at(3,0),1.001),"millimeter movement");
    auto finePlane=BeginGizmo(GizmoMode::Translate,GizmoHandle::XY,GizmoSpace::World,m,f,start,{.001,0,0},nullptr,80,{},.1);
    auto fineMoved=finePlane?PreviewGizmo(*finePlane,end):std::nullopt;
    Check(fineMoved&&Near(fineMoved->at(3,0),1.072)&&Near(fineMoved->at(3,1),1.872),"precision planar gain before snapping");
    auto fineRing=BeginGizmo(GizmoMode::Rotate,GizmoHandle::Z,GizmoSpace::World,m,f,At(f,{2,2,0}),{0,.1,0},nullptr,80,{},.1);
    auto fineRot=fineRing?PreviewGizmo(*fineRing,At(f,{1,3,0})):std::nullopt;
    Check(fineRot&&Near(fineRot->at(0,1),std::sin(std::numbers::pi/20)),"angle gain in absolute ring");
    Check(bool(fineRing),"fine ring begins");
    auto fineRelative=BeginRelativeRotation(*fineRing);
    auto fineRel=fineRelative?PreviewRelativeRotation(*fineRing,*fineRelative,
        {fineRelative->tangent.x*fineRelative->pixelsPerRadian*std::numbers::pi/2,
         fineRelative->tangent.y*fineRelative->pixelsPerRadian*std::numbers::pi/2}):std::nullopt;
    Check(fineRel&&Near(fineRel->at(0,1),fineRot->at(0,1)),"relative ring honors same fine gain");
    const auto fineCenter=At(f,p);
    auto fineScale=BeginGizmo(GizmoMode::Scale,GizmoHandle::Free,GizmoSpace::World,m,f,fineCenter,{},nullptr,80,{},.1);
    auto fineScaled=fineScale?PreviewGizmo(*fineScale,{fineCenter.x+80*std::log(2.),fineCenter.y-80*std::log(2.)}):std::nullopt;
    Check(fineScaled&&Near(fineScaled->at(0,0),std::pow(2.,.1)),"scale gain before exponential scaling");
    Check(!BeginGizmo(GizmoMode::Translate,GizmoHandle::X,GizmoSpace::World,m,f,At(f,{2,2,0}),{},nullptr,80,{},0),"invalid precision gain rejected");
    auto ring=BeginGizmo(GizmoMode::Rotate,GizmoHandle::Z,GizmoSpace::World,m,f,At(f,{2,2,0}),{0,15,0});
    Check(bool(ring),"rotation Z ring");
    auto rotated=PreviewGizmo(*ring,At(f,{1,3,0}));
    Check(rotated&&Near(rotated->at(0,0),0)&&Near(rotated->at(0,1),1)&&Near(rotated->at(1,0),-1),"90-degree row-vector rotation");
    Check(Near(rotated->at(3,0),p.x)&&Near(rotated->at(3,1),p.y),"rotation preserves pivot");
    auto viewring=BeginGizmo(GizmoMode::Rotate,GizmoHandle::ViewRing,GizmoSpace::World,m,f,At(f,{2,2,0}));
    Check(viewring&&Near(PreviewGizmo(*viewring,At(f,{1,3,0}))->at(0,1),1),"camera facing ring");
    auto center=At(f,p);
    auto ball=BeginGizmo(GizmoMode::Rotate,GizmoHandle::Arcball,GizmoSpace::World,m,f,center);
    Check(bool(ball),"arcball begins");
    auto ballResult=PreviewGizmo(*ball,{center.x+40,center.y});
    Check(ballResult&&Near(ballResult->at(2,0),.5)&&Near(ballResult->at(2,2),std::sqrt(.75)),"arcball mouse sphere rotation");
    Check(PreviewGizmo(*ball,center)->values==m.values,"arcball stable origin");
    {
        auto relative=BeginRelativeRotation(*ring);
        Check(bool(relative),"relative ring begin");
        const Pixel quarter{relative->tangent.x*relative->pixelsPerRadian*std::numbers::pi/2,
                            relative->tangent.y*relative->pixelsPerRadian*std::numbers::pi/2};
        std::optional<math::Mat4> result;
        for(int i=0;i<9;++i){result=PreviewRelativeRotation(*ring,*relative,quarter);Check(bool(result),"continuous relative ring update");}
        Check(relative->angle>4*std::numbers::pi&&Near(result->at(0,1),1)&&Near(result->at(0,0),0),"two full turns plus 90 degrees with snapping");
        for(int i=0;i<9;++i)result=PreviewRelativeRotation(*ring,*relative,{-quarter.x,-quarter.y});
        Check(result&&result->values==m.values,"relative reverse recovers exact start");
        auto trackball=BeginRelativeRotation(*ball);
        Check(bool(trackball),"relative arcball begin");
        for(int i=0;i<9;++i)result=PreviewRelativeRotation(*ball,*trackball,{trackball->pixelsPerRadian*std::numbers::pi/2,0});
        Check(result&&Near(result->at(2,0),1)&&Near(result->at(2,2),0),"arcball can turn repeatedly beyond screen");
        for(int i=0;i<9;++i)result=PreviewRelativeRotation(*ball,*trackball,{-trackball->pixelsPerRadian*std::numbers::pi/2,0});
        Check(result&&result->values==m.values,"relative arcball reverse exact");
        const Viewport bounds{-800,20,800,600};
        Check(!CursorWrapTarget(bounds,{-400,300}),"no wrap inside viewport");
        const auto wrap=CursorWrapTarget(bounds,{-792,300});
        Check(wrap&&wrap->x==-10&&wrap->y==300,"negative-monitor left edge wraps to right");
        const auto both=CursorWrapTarget(bounds,{-1,619});
        Check(both&&both->x==-791&&both->y==29,"corner wraps both axes");
        Check(!CursorWrapTarget({0,0,20,20},{0,0}),"small viewport refuses warp");
        RelativeCursorSample cursor;cursor.Rebase({-780,300});
        const auto movement=cursor.Sample({-792,300});
        Check(movement.x==-12&&movement.y==0,"physical motion before edge");
        cursor.Rebase(*wrap);
        const auto synthetic=cursor.Sample(*wrap);
        Check(synthetic.x==0&&synthetic.y==0,"cursor teleport contributes zero movement");
        const auto continued=cursor.Sample({wrap->x-15,wrap->y});
        Check(continued.x==-15&&continued.y==0,"continue same drag direction after edge wrap");
    }

    auto scale=BeginGizmo(GizmoMode::Scale,GizmoHandle::XY,GizmoSpace::World,m,f,center);
    Check(bool(scale),"two axis scale starts");
    auto scaled=PreviewGizmo(*scale,{center.x+80*std::log(2.),center.y+80*std::log(2.)});
    Check(scaled&&Near(scaled->at(0,0),2)&&Near(scaled->at(1,1),.5)&&Near(scaled->at(2,2),1),"horizontal/vertical independent factors");
    auto uniform=BeginGizmo(GizmoMode::Scale,GizmoHandle::Free,GizmoSpace::World,m,f,center,{0,0,.1});
    auto u=PreviewGizmo(*uniform,{center.x+80*std::log(1.24),center.y-80*std::log(1.24)});
    Check(u&&Near(u->at(0,0),1.2)&&Near(u->at(1,1),1.2)&&Near(u->at(2,2),1.2),"uniform snapped ratio");
    auto b=GizmoBasis(GizmoSpace::Local,*rotated);Check(b&&Near(b->axis[0].y,1),"local orientation");
    Check(!GizmoBasis(GizmoSpace::Parent,m),"undefined parent rejected");
    auto parent=GizmoBasis(GizmoSpace::Parent,m,&*rotated);Check(parent&&Near(parent->axis[0].y,1),"parent supplied basis");
    Camera parallelCam{};parallelCam.position={0,2,8};GizmoFrame parallelFrame{parallelCam.View(),f.projection,f.viewport};
    Check(!BeginGizmo(GizmoMode::Translate,GizmoHandle::XZ,GizmoSpace::World,m,parallelFrame,At(parallelFrame,{1,2,0})),"parallel plane rejected");
    Check(!PreviewGizmo(*scale,{std::numeric_limits<double>::quiet_NaN(),0}),"nonfinite pointer rejected");
    Check(!BeginGizmo(GizmoMode::Scale,GizmoHandle::Free,GizmoSpace::World,m,f,center,{0,0,-1}),"invalid snap rejected");
    // All three planes and three ring axes with oblique camera.
    cam.position={9,8,10};cam.yaw=-.73f;cam.pitch=-.48f;
    GizmoFrame ob{cam.View(),f.projection,f.viewport};
    for(auto h:{GizmoHandle::XY,GizmoHandle::XZ,GizmoHandle::YZ}){
        auto ab=gizmo_detail::Axes(h);auto basis=GizmoBasis(GizmoSpace::World,m);
        auto a=basis->axis[ab[0]],v=basis->axis[ab[1]];
        auto first=detail::Add(p,detail::Add(detail::Mul(a,.3),detail::Mul(v,.3)));
        auto last=detail::Add(first,detail::Add(detail::Mul(a,.7),detail::Mul(v,-.2)));
        auto drag=BeginGizmo(GizmoMode::Translate,h,GizmoSpace::World,m,ob,At(ob,first));
        Check(bool(drag),"oblique plane begins");
        auto result=PreviewGizmo(*drag,At(ob,last));Check(bool(result),"oblique plane previews");
        auto delta=detail::Sub(GizmoPivot(*result),p);
        Check(Near(detail::Dot(delta,a),.7)&&Near(detail::Dot(delta,v),-.2),"actual plane intersection");
    }
    auto layout=BuildGizmoLayout(GizmoMode::Translate,GizmoSpace::World,m,f);Check(bool(layout),"project shared overlay");
    Check(HitGizmoLayout(*layout,GizmoMode::Translate,layout->center)==GizmoHandle::Free,"center handle hit");
    for(const auto& shape:layout->shapes)if(shape.handle==GizmoHandle::XY&&shape.filled){Pixel mid{};for(auto q:shape.points){mid.x+=q.x/shape.points.size();mid.y+=q.y/shape.points.size();}Check(HitGizmoLayout(*layout,GizmoMode::Translate,mid)==GizmoHandle::XY,"projected plane hit");}
    // Genuine three-dimensional world-space shafts and tips, then the
    // exact four-sample depth raster consumed by the native alpha overlay.
    auto solid=BuildGizmoLayout(GizmoMode::Translate,GizmoSpace::World,m,ob,80);
    Check(solid&&solid->facets.size()>300&&solid->facets.size()<8192,"bounded volumetric mesh");
    for(unsigned axisIndex=0;axisIndex<3;++axisIndex){
        const auto h=static_cast<GizmoHandle>(axisIndex);
        std::size_t count=0;double lo[3]={1e9,1e9,1e9},hi[3]={-1e9,-1e9,-1e9};
        double lightLo=2,lightHi=0;
        for(const auto& face:solid->facets)if(face.handle==h){
            ++count;
            for(unsigned k=0;k<3;++k){
                const auto point=face.world[k];const double xyz[]{point.x,point.y,point.z};
                for(unsigned j=0;j<3;++j){lo[j]=(std::min)(lo[j],xyz[j]);hi[j]=(std::max)(hi[j],xyz[j]);}
                lightLo=(std::min)(lightLo,double(face.light[k]));lightHi=(std::max)(lightHi,double(face.light[k]));
                const auto q=ProjectWorld(ob.view,ob.projection,ob.viewport,point);
                Check(q&&Near(q->depth,face.projected[k].depth)&&Near(q->pixel.x,face.projected[k].pixel.x)&&Near(q->pixel.y,face.projected[k].pixel.y),"world vertex matches canonical camera");
            }
        }
        Check(count>40&&hi[0]-lo[0]>.005&&hi[1]-lo[1]>.005&&hi[2]-lo[2]>.005,"every axis has genuine volume in all three dimensions");
        Check(lightHi-lightLo>.3,"actual normals yield shaded solid surface");
    }
    for(const auto& shape:solid->shapes)if(static_cast<unsigned>(shape.handle)<3)
        Check(!shape.paint,"flat screen centerline is a hidden forgiving hit proxy");
    const int rx=int(solid->center.x)-180,ry=int(solid->center.y)-180;
    std::vector<GizmoSurfaceSample> raster;
    Check(RasterGizmoSurface(*solid,rx,ry,360,360,raster)&&raster.size()==360u*360u*4u,"bounded multisample gizmo raster");
    unsigned covered=0,edgeSubsamples=0,agreed=0;std::array<unsigned,3> axisSamples{};
    for(std::size_t i=0;i<raster.size();i+=4){
        unsigned n=0;
        for(unsigned k=0;k<4;++k)if(SurfaceCovered(raster[i+k])){
            ++n;++covered;const auto h=static_cast<unsigned>(raster[i+k].handle);if(h<3)++axisSamples[h];
            if(covered%97==0){
                const auto j=i/4;const Pixel pixel{rx+double(j%360)+.25+.5*(k&1),ry+double(j/360)+.25+.5*(k>>1)};
                const auto hit=HitGizmoSurface(*solid,pixel);
                Check(SurfaceCovered(hit)&&hit.handle==raster[i+k].handle&&hit.depth==raster[i+k].depth&&hit.light==raster[i+k].light,"painted sample and picking agree");
                ++agreed;
            }
        }
        if(n&&n<4)++edgeSubsamples;
    }
    Check(covered>2000&&edgeSubsamples>10&&agreed>10&&axisSamples[0]&&axisSamples[1]&&axisSamples[2],"three solid axes with subpixel antialias coverage");
    auto scaleSolid=BuildGizmoLayout(GizmoMode::Scale,GizmoSpace::World,m,ob,80);
    Check(scaleSolid&&std::count_if(scaleSolid->facets.begin(),scaleSolid->facets.end(),[](const auto& face){return face.handle==GizmoHandle::Free;})>=6,"scale center and end handles are solid cubes");
    GizmoFacet front{},back{};
    front.handle=GizmoHandle::X;back.handle=GizmoHandle::Y;
    for(unsigned i=0;i<3;++i){
        const Pixel p=i==0?Pixel{1,1}:i==1?Pixel{7,1}:Pixel{1,7};
        front.projected[i]={p,.2};back.projected[i]={p,.8};front.light[i]=.9f;back.light[i]=.5f;
    }
    GizmoLayout overlap{{4,4},80,{}, {},{front,back}};
    Check(HitGizmoSurface(overlap,{2.25,2.25}).handle==GizmoHandle::X,"near facet occludes farther facet");
    std::reverse(overlap.facets.begin(),overlap.facets.end());
    Check(RasterGizmoSurface(overlap,0,0,8,8,raster)&&raster[(2*8+2)*4].handle==GizmoHandle::X,"depth order invariant under triangle ordering");
    Check(!RasterGizmoSurface(overlap,0,0,513,8,raster),"oversized overlay refused");
    auto rings=BuildGizmoLayout(GizmoMode::Rotate,GizmoSpace::World,m,f);Check(bool(rings),"rotation layout");
    Check(rings&&rings->facets.size()>1000,"rotation rings are shaded torus surfaces");
    double zlo=1e9,zhi=-1e9;for(const auto& facet:rings->facets)if(facet.handle==GizmoHandle::Z)
        for(const auto& point:facet.world){zlo=(std::min)(zlo,point.z);zhi=(std::max)(zhi,point.z);}
    Check(zhi-zlo>.01,"rotation ring has real three-dimensional cross-section");
    Check(HitGizmoLayout(*rings,GizmoMode::Rotate,rings->center)==GizmoHandle::Arcball,"arcball interior");
    auto mesh=std::make_shared<MeshData>();mesh->vertices={{{-1,-1,0},{1,0,0}},{{1,-1,0},{0,1,0}},{{0,1,0},{0,0,1}}};mesh->indices={0,1,2};
    Scene scene;auto entity=scene.Add({mesh,m});Check(bool(entity),"real scene");
    LiveGizmoTransaction live;black::app::EntityEditHistoryV1 history;math::Mat4 actual{};
    Check(live.Begin(scene,entity,*plane),"transaction begins");Check(live.Preview(scene,end)==EditorResult::Applied,"live transform");
    Check(scene.GetTransform(entity,actual)&&actual.values==moved->values,"actual renderer scene preview");
    Check(live.Preview(scene,start)==EditorResult::Applied&&history.Size()==0,"no per-move history");
    Check(live.Preview(scene,end)==EditorResult::Applied&&live.Commit(scene,history)==EditorResult::Applied&&history.Size()==1,"one undo step");
    Check(history.Undo(scene)==EditorResult::Applied&&scene.GetTransform(entity,actual)&&actual.values==m.values,"undo exact");
    Check(history.Redo(scene)==EditorResult::Applied&&scene.GetTransform(entity,actual)&&actual.values==moved->values,"redo exact");
    Check(history.Undo(scene)==EditorResult::Applied&&live.Begin(scene,entity,*ring),"rotation transaction");
    Check(live.Preview(scene,At(f,{1,3,0}))==EditorResult::Applied,"live rotation");
    Check(live.Cancel(scene)==EditorResult::Applied&&scene.GetTransform(entity,actual)&&actual.values==m.values,"Escape restores rotation");
    Check(live.Begin(scene,entity,*scale)&&live.Preview(scene,{center.x+30,center.y})==EditorResult::Applied,"live scale");
    auto external=m;external.at(3,0)=5;Check(scene.UpdateTransform(entity,external),"external modification");
    Check(live.Cancel(scene)==EditorResult::Stale&&scene.GetTransform(entity,actual)&&actual.values==external.values,"cancel protects external change");
    Check(scene.UpdateTransform(entity,m)&&live.Begin(scene,entity,*plane),"begin before removal");
    Check(scene.Remove(entity),"delete entity");auto replacement=scene.Add({mesh,m});
    Check(replacement&&live.Preview(scene,end)==EditorResult::Stale,"recycled handle refused");
    Check(scene.GetTransform(replacement,actual)&&actual.values==m.values,"replacement unaffected");
    Check(black::app::SameOwner(scene.GetMesh(replacement),mesh),"no mesh clone");
    // Group translation, rotation and scaling operate around the primary
    // pivot, with one chronological history entry for the whole group.
    Scene group;auto first=group.Add({mesh,m});auto secondWorld=m;secondWorld.at(3,0)+=2;
    auto second=group.Add({mesh,secondWorld});std::array<EntityHandle,2> groupHandles{first,second};
    LiveGizmoTransaction groupDrag;black::app::EntityEditHistoryV1 groupHistory;math::Mat4 firstNow{},secondNow{};
    auto readGroup=[&](){return group.GetTransform(first,firstNow)&&group.GetTransform(second,secondNow);};
    Check(groupDrag.Begin(group,groupHandles,first,*plane),"group translate begins");
    Check(groupDrag.Preview(group,end)==EditorResult::Applied&&readGroup(),"group live preview");
    Check(Near(firstNow.at(3,0),1.75)&&Near(secondNow.at(3,0),3.75)&&Near(secondNow.at(3,1),.75),"same frozen delta both entities");
    Check(groupDrag.Commit(group,groupHistory)==EditorResult::Applied&&groupHistory.Size()==1,"group one history entry");
    Check(groupHistory.Undo(group)==EditorResult::Applied&&readGroup()&&firstNow.values==m.values&&secondNow.values==secondWorld.values,"group exact undo");
    Check(groupHistory.Redo(group)==EditorResult::Applied&&readGroup()&&Near(secondNow.at(3,0),3.75),"group redo");
    Check(groupHistory.Undo(group)==EditorResult::Applied&&groupDrag.Begin(group,groupHandles,first,*ring),"group rotation begins");
    Check(groupDrag.Preview(group,At(f,{1,3,0}))==EditorResult::Applied&&readGroup(),"group rotation preview");
    Check(Near(secondNow.at(3,0),1)&&Near(secondNow.at(3,1),4)&&Near(secondNow.at(0,1),1),"group rotation around primary pivot");
    Check(groupDrag.Cancel(group)==EditorResult::Applied&&readGroup()&&firstNow.values==m.values&&secondNow.values==secondWorld.values,"group Escape exact");
    {
        auto relative=BeginRelativeRotation(*ring);
        const Pixel quarter{relative->tangent.x*relative->pixelsPerRadian*std::numbers::pi/2,
                            relative->tangent.y*relative->pixelsPerRadian*std::numbers::pi/2};
        Check(groupDrag.Begin(group,groupHandles,first,*ring)&&groupDrag.EnableRelativeRotation(),"relative group begins");
        for(int i=0;i<5;++i)Check(groupDrag.PreviewRelative(group,quarter)==EditorResult::Applied,"relative group step");
        Check(readGroup()&&Near(secondNow.at(3,0),1)&&Near(secondNow.at(3,1),4),"relative group rotates around primary beyond full turn");
        Check(groupDrag.Commit(group,groupHistory)==EditorResult::Applied,"relative group commits once");
        Check(groupHistory.Undo(group)==EditorResult::Applied&&readGroup()&&firstNow.values==m.values&&secondNow.values==secondWorld.values,"relative group undo exact");
        Check(groupDrag.Begin(group,groupHandles,first,*ring)&&groupDrag.EnableRelativeRotation()&&
              groupDrag.PreviewRelative(group,quarter)==EditorResult::Applied&&groupDrag.Cancel(group)==EditorResult::Applied&&readGroup()&&
              firstNow.values==m.values&&secondNow.values==secondWorld.values,"relative cancel exact");
    }

    Check(groupDrag.Begin(group,groupHandles,first,*scale),"group scaling begins");
    Check(groupDrag.Preview(group,{center.x+80*std::log(2.),center.y})==EditorResult::Applied&&readGroup(),"group scale preview");
    Check(Near(firstNow.at(0,0),2)&&Near(secondNow.at(0,0),2)&&Near(secondNow.at(3,0),5),"scale relative to primary pivot");
    auto outside=secondNow;outside.at(3,2)=7;Check(group.UpdateTransform(second,outside),"external member change");
    Check(groupDrag.Cancel(group)==EditorResult::Stale&&readGroup()&&firstNow.values==m.values&&secondNow.values==outside.values,"external member preserved; owned preview restored");
    Check(group.UpdateTransform(second,secondWorld),"restore test fixture");
    Check(groupDrag.Begin(group,groupHandles,first,*plane)&&groupDrag.Preview(group,end)==EditorResult::Applied&&groupDrag.Commit(group,groupHistory)==EditorResult::Applied,"commit new group drops redo branch");
    Check(readGroup(),"read committed group");
    auto prior=firstNow;outside=secondNow;outside.at(3,2)=9;Check(group.UpdateTransform(second,outside),"external edit after commit");
    Check(groupHistory.Undo(group)==EditorResult::Stale&&readGroup()&&firstNow.values==prior.values&&secondNow.values==outside.values,"undo preflight prevents partial group overwrite");
    Check(!groupHistory.CanUndo()&&!groupHistory.CanRedo(),"stale group history cleared");
    Check(group.UpdateTransform(first,m)&&group.UpdateTransform(second,secondWorld),"restore originals");
    const std::array<EntityHandle,2> duplicate{first,first};
    Check(!groupDrag.Begin(group,duplicate,first,*plane),"duplicate entity rejected");
    Check(!groupDrag.Begin(group,groupHandles,EntityHandle{9999,3},*plane),"primary must belong to group");
    Check(groupDrag.Begin(group,groupHandles,first,*plane)&&groupDrag.Preview(group,end)==EditorResult::Applied,"before deletion");
    Check(group.Remove(second),"delete group member");
    auto reused=group.Add({mesh,secondWorld});Check(reused&&reused.generation!=second.generation,"new generation");
    Check(groupDrag.Cancel(group)==EditorResult::Stale&&group.GetTransform(first,firstNow)&&firstNow.values==m.values&&group.GetTransform(reused,secondNow)&&secondNow.values==secondWorld.values,"deleted/recycled member not touched");
    Check(black::app::SameOwner(group.GetMesh(first),mesh)&&black::app::SameOwner(group.GetMesh(reused),mesh),"group retains immutable mesh");
    Scene hierarchy;auto root=hierarchy.Add({mesh,m});auto child=hierarchy.Add({mesh,secondWorld});
    auto grandWorld=secondWorld;grandWorld.at(3,1)+=2;auto grand=hierarchy.Add({mesh,grandWorld});
    black::app::EditorOutlinerV1 tree;Check(tree.Sync(hierarchy),"outliner sync");
    Check(tree.Rename(hierarchy,root,L"  Building  ")&&tree.Name(root)==L"Building","rename trimmed");
    Check(tree.Rename(hierarchy,child,L"Rock")&&tree.Rename(hierarchy,grand,L"Tree"),"named descendants");
    Check(!tree.Rename(hierarchy,root,L"")&&!tree.Rename(hierarchy,root,L"Bad\nName"),"invalid names refused");
    Check(tree.SetParents(hierarchy,std::span{&child,1},root)&&tree.SetParents(hierarchy,std::span{&grand,1},child),"two hierarchy edges");
    Check(!tree.SetParents(hierarchy,std::span{&root,1},grand)&&!tree.SetParents(hierarchy,std::span{&root,1},root),"cycle and self parent refused");
    auto rows=tree.Rows();Check(rows.size()==3&&rows[0].handle==root&&rows[1].depth==1&&rows[2].depth==2,"ordered tree");
    Check(tree.ToggleExpanded(hierarchy,root)&&tree.Rows().size()==1,"collapse hides descendants");
    rows=tree.Rows(L"tReE");Check(rows.size()==3&&rows.back().handle==grand&&rows.back().depth==2,"case insensitive search reveals ancestry");
    Check(tree.Rows(L"absent").empty(),"no match");
    tree.ExpandAncestors(hierarchy,grand);Check(tree.Rows().size()==3,"expand ancestor chain");
    auto parentMatrix=tree.ParentWorld(hierarchy,child);Check(parentMatrix&&parentMatrix->values==m.values,"parent space reads actual matrix");
    std::array<EntityHandle,2> selectedTree{root,child};auto groupSet=tree.TransformGroup(hierarchy,selectedTree);
    Check(groupSet&&groupSet->size()==3,"group descendants deduplicated");
    Check(groupDrag.Begin(hierarchy,*groupSet,root,*plane)&&groupDrag.Preview(hierarchy,end)==EditorResult::Applied,"hierarchy transforms actual scene");
    Check(hierarchy.GetTransform(grand,actual)&&Near(actual.at(3,0),grandWorld.at(3,0)+.75)&&Near(actual.at(3,1),grandWorld.at(3,1)-1.25),"grandchild follows real parent motion");
    Check(groupDrag.Cancel(hierarchy)==EditorResult::Applied&&hierarchy.GetTransform(grand,actual)&&actual.values==grandWorld.values,"hierarchy cancellation");
    Check(tree.SetParents(hierarchy,std::span{&child,1},EntityHandle{})&&!tree.Parent(child),"unparent without changing matrix");
    Check(hierarchy.GetTransform(child,actual)&&actual.values==secondWorld.values,"unparent preserves world");
    Check(hierarchy.Remove(child)&&tree.Sync(hierarchy)&&!tree.Parent(grand),"removed generation detaches surviving child");
    auto recycledNode=hierarchy.Add({mesh,secondWorld});Check(recycledNode.generation!=child.generation&&tree.Sync(hierarchy)&&tree.Name(recycledNode)!=L"Rock","reused slot gets fresh name");
    // Structural transactions never resurrect a stale Scene handle.
    Scene lifecycle;black::app::EntityEditHistoryV1 life;
    const auto src=lifecycle.Add({mesh,m});Check(lifecycle.SetBlackMeshLodEnabled(src,true),"source LOD");
    auto srcState=black::app::ReadEntity(lifecycle,src);EntityHandle dup;
    Check(srcState&&life.Duplicate(lifecycle,*srcState,{L"Copy",src},dup)==EditorResult::Applied&&lifecycle.Size()==2,"duplicate actual Scene");
    Check(lifecycle.IsBlackMeshLodEnabled(dup)&&black::app::SameOwner(lifecycle.GetMesh(dup),mesh),"duplicate shares immutable mesh and copies LOD");
    auto dupBefore=black::app::ReadEntity(lifecycle,dup),dupAfter=dupBefore;dupAfter->world.at(3,2)=3;
    Check(lifecycle.UpdateTransform(dup,dupAfter->world)&&life.CommitGroup(lifecycle.IdentityV1(),std::span{&*dupBefore,1},std::span{&*dupAfter,1}),"edit duplicate");
    Check(life.Delete(lifecycle,*dupAfter,{L"Edited copy",src})==EditorResult::Applied&&!lifecycle.IsAlive(dup)&&lifecycle.Size()==1,"delete edited object");
    const auto unrelated=lifecycle.Add({mesh,m});Check(unrelated.index==dup.index&&unrelated.generation!=dup.generation,"external recycled slot");
    Check(life.Undo(lifecycle)==EditorResult::Applied&&life.LastCreated(),"undo deletion");
    const auto restored=life.LastCreated()->handle;
    Check(restored!=dup&&restored!=unrelated&&life.LastCreated()->name==L"Edited copy"&&life.LastCreated()->parent==src,"new generation and metadata");
    Check(lifecycle.GetTransform(restored,actual)&&actual.values==dupAfter->world.values&&lifecycle.IsBlackMeshLodEnabled(restored),"exact restored matrix and LOD");
    Check(life.Undo(lifecycle)==EditorResult::Applied&&lifecycle.GetTransform(restored,actual)&&actual.values==dupBefore->world.values,"prior edit remapped to restored object");
    Check(life.NextRemoval(true)==restored&&life.Undo(lifecycle)==EditorResult::Applied&&!lifecycle.IsAlive(restored),"undo original creation after remap");
    Check(lifecycle.GetTransform(unrelated,actual)&&actual.values==m.values,"unrelated recycled entity unchanged");
    Check(life.Redo(lifecycle)==EditorResult::Applied&&life.LastCreated()&&life.LastCreated()->handle!=restored,"redo creation allocates new generation");
    const auto recreated=life.LastCreated()->handle;
    Check(life.Redo(lifecycle)==EditorResult::Applied&&lifecycle.GetTransform(recreated,actual)&&actual.values==dupAfter->world.values,"redo older transform through second remap");
    Check(life.Redo(lifecycle)==EditorResult::Applied&&!lifecycle.IsAlive(recreated)&&lifecycle.IsAlive(unrelated),"redo deletion never touches unrelated object");
    Check(life.Undo(lifecycle)==EditorResult::Applied&&life.LastCreated(),"restore again");
    const auto externallyChanged=life.LastCreated()->handle;
    Check(lifecycle.UpdateTransform(externallyChanged,m),"external change to restored object");
    Check(life.Redo(lifecycle)==EditorResult::Stale&&lifecycle.IsAlive(externallyChanged)&&!life.CanUndo()&&!life.CanRedo(),"stale deletion refuses and clears history");
    Scene foreign;auto foreignEntity=foreign.Add({mesh,m});Check(bool(foreignEntity),"foreign scene");
    Check(life.Delete(lifecycle,*black::app::ReadEntity(lifecycle,externallyChanged),{L"Deleted",src})==EditorResult::Applied,"delete before cross-scene undo");
    Check(life.Undo(foreign)==EditorResult::Stale&&foreign.Size()==1&&foreign.IsAlive(foreignEntity),"cross scene restoration refused");
    // Two copied objects form an independent hierarchy, share assets,
    // and move through one chronological transaction even after slot reuse.
    Scene batch;black::app::EntityEditHistoryV1 batchHistory;
    black::app::EditorOutlinerV1 batchTree;
    const auto bp=batch.Add({mesh,m}),bc=batch.Add({mesh,secondWorld});
    Check(batchTree.Sync(batch)&&batchTree.SetParents(batch,std::span{&bc,1},bp),"batch tree");
    Check(!batchTree.CanRemoveGroup(batch,std::span{&bp,1}),"unselected child protects parent");
    const std::array<EntityHandle,2> pair{bp,bc};
    Check(batchTree.CanRemoveGroup(batch,pair),"explicit parent and child allowed");
    std::array<black::app::EntityEditSnapshot,2> originals{*black::app::ReadEntity(batch,bp),*black::app::ReadEntity(batch,bc)};
    std::array<EntityHandle,2> copies{};
    Check(batch.SetBlackMeshLodEnabled(bc,true),"child LOD");
    Check(batchHistory.DuplicateGroup(batch,originals,{{L"Parent copy",{}},{L"Child copy",bp}},copies)==EditorResult::Applied&&batch.Size()==4&&batchHistory.Size()==1,"group duplicate one transaction");
    auto newGroup=batchHistory.LastCreatedGroup();
    Check(newGroup.size()==2&&newGroup[1].parent==copies[0]&&newGroup[1].name==L"Child copy","copied hierarchy references copied parent");
    Check(!batch.IsBlackMeshLodEnabled(copies[0])&&batch.IsBlackMeshLodEnabled(copies[1]),"individual LOD preserved");
    std::array<black::app::EntityEditSnapshot,2> copied{*black::app::ReadEntity(batch,copies[0]),*black::app::ReadEntity(batch,copies[1])};
    auto changedCopies=copied;for(auto& x:changedCopies)x.world.at(3,2)+=3;
    Check(black::app::ApplyTransformBatch(batch,batch.IdentityV1(),copied,changedCopies)==EditorResult::Applied&&
          batchHistory.CommitGroup(batch.IdentityV1(),copied,changedCopies),"group transform recorded");
    Check(batchHistory.DeleteGroup(batch,changedCopies,{{L"Parent copy",{}},{L"Child copy",copies[0]}})==EditorResult::Applied&&batch.Size()==2,"group delete all");
    const auto outsider1=batch.Add({mesh,m}),outsider2=batch.Add({mesh,secondWorld});
    Check(outsider1&&outsider2&&!batch.IsAlive(copies[0])&&!batch.IsAlive(copies[1]),"external slot reuse");
    Check(batchHistory.Undo(batch)==EditorResult::Applied&&batch.Size()==6,"restore both");
    newGroup=batchHistory.LastCreatedGroup();
    const auto np=newGroup[0].handle,nc=newGroup[1].handle;
    Check(np!=copies[0]&&nc!=copies[1]&&newGroup[1].parent==np&&batch.IsBlackMeshLodEnabled(nc),"restored group generations remap parent");
    Check(batchHistory.Undo(batch)==EditorResult::Applied&&batch.GetTransform(np,actual)&&actual.values==copied[0].world.values&&
          batch.GetTransform(nc,actual)&&actual.values==copied[1].world.values,"older group transform remaps both");
    Check(batchHistory.Undo(batch)==EditorResult::Applied&&batch.Size()==4&&batch.IsAlive(outsider1)&&batch.IsAlive(outsider2),"undo group creation leaves originals and external entities");
    Check(batchHistory.Redo(batch)==EditorResult::Applied&&batch.Size()==6,"redo group creation");
    newGroup=batchHistory.LastCreatedGroup();const auto rp=newGroup[0].handle,rc=newGroup[1].handle;
    Check(newGroup[1].parent==rp&&rp!=np&&rc!=nc,"redo hierarchy remapped again");
    Check(batchHistory.Redo(batch)==EditorResult::Applied&&batch.GetTransform(rp,actual)&&actual.values==changedCopies[0].world.values&&
          batch.GetTransform(rc,actual)&&actual.values==changedCopies[1].world.values,"redo both matrices");
    Check(batch.UpdateTransform(rc,m),"external change one group member");
    const auto rev=batch.Revision();
    Check(batchHistory.Redo(batch)==EditorResult::Stale&&batch.Revision()==rev&&batch.IsAlive(rp)&&batch.IsAlive(rc),"stale member prevents entire removal");
    // Core structural API independently rejects malformed batches without partial mutation.
    const std::array<MeshInstance,2> invalidInstances{MeshInstance{mesh,m},MeshInstance{}};
    std::array<EntityHandle,2> outputs{bp,bc};
    Check(!batch.AddBatchV1(invalidInstances,outputs)&&outputs==pair&&batch.Revision()==rev,"invalid add batch leaves all output and scene unchanged");
    const std::array<EntityHandle,2> repeatedHandles{bp,bp};
    Check(!batch.RemoveBatchV1(repeatedHandles)&&batch.Revision()==rev,"duplicate removal handles refused atomically");
    std::array<EntityHandle,129> tooMany{};tooMany.fill(bp);
    Check(!batch.RemoveBatchV1(tooMany)&&batch.Revision()==rev,"batch limit enforced");
    std::array<black::app::EntityEditSnapshot,2> repeatedSources{originals[0],originals[0]};
    Check(batchHistory.DuplicateGroup(batch,repeatedSources,{{L"A",{}},{L"B",{}}},outputs)==EditorResult::Invalid&&batch.Revision()==rev,"duplicate source refuses entire editor group");
    Scene capacity;black::app::EntityEditHistoryV1 capHistory;
    std::array<MeshInstance,black::app::kEditorGroupLimit> maxBatch{};
    std::array<EntityHandle,black::app::kEditorGroupLimit> maxHandles{};
    for(std::size_t i=0;i<maxBatch.size();++i){auto transform=m;transform.at(3,0)+=float(i);maxBatch[i]={mesh,transform};}
    Check(capacity.AddBatchV1(maxBatch,maxHandles)&&capacity.Size()==maxBatch.size(),"maximum legal structural batch");
    std::vector<black::app::EntityEditSnapshot> maxStates;
    std::vector<black::app::EntityLifecycleMetadata> maxNames;
    for(std::size_t i=0;i<maxHandles.size();++i){
        capacity.SetBlackMeshLodEnabled(maxHandles[i],i%2!=0);
        maxStates.push_back(*black::app::ReadEntity(capacity,maxHandles[i]));
        maxNames.push_back({L"Member",i?maxHandles[i-1]:EntityHandle{}});
    }
    Check(capHistory.DeleteGroup(capacity,maxStates,maxNames)==EditorResult::Applied&&capacity.Size()==0&&capHistory.Size()==1,"delete full 128 member group");
    Check(capHistory.Undo(capacity)==EditorResult::Applied&&capacity.Size()==128&&capHistory.LastCreatedGroup().size()==128,"restore 128 fresh generations");
    bool fullMatch=true;const auto allRestored=capHistory.LastCreatedGroup();
    for(std::size_t i=0;i<allRestored.size();++i){
        const auto h=allRestored[i].handle;
        fullMatch=fullMatch&&h!=maxHandles[i]&&capacity.GetTransform(h,actual)&&actual.values==maxStates[i].world.values&&
            black::app::SameOwner(capacity.GetMesh(h),mesh)&&capacity.IsBlackMeshLodEnabled(h)==(i%2!=0)&&
            allRestored[i].parent==(i?allRestored[i-1].handle:EntityHandle{});
    }
    Check(fullMatch,"all 128 matrices meshes LOD and hierarchy links exact");
    Check(capHistory.Redo(capacity)==EditorResult::Applied&&capacity.Size()==0,"redo full group one step");
    namespace ed=black::app::document;
    Scene saved;black::app::EditorOutlinerV1 savedTree;ed::SourceCatalog catalog;
    auto sourceMaterial=std::make_shared<MeshData>(*mesh);
    sourceMaterial->material=std::make_shared<horizon::MaterialAssetV1>();
    const auto legacy=saved.Add({mesh,m}),authored=saved.Add({sourceMaterial,secondWorld});
    Check(catalog.Capture(saved)&&savedTree.Sync(saved),"capture immutable baseline");
    Check(savedTree.Rename(saved,legacy,L"Cliff \\u03a9")&&savedTree.Rename(saved,authored,L"Building")&&
          savedTree.SetParents(saved,std::span{&authored,1},legacy),"document hierarchy names");
    auto priorLegacy=*black::app::ReadEntity(saved,legacy);auto legacyEdit=black::app::ReadEdit(priorLegacy);
    legacyEdit.material.color={.25f,.5f,.75f};
    Check(black::app::ApplyEntityEdit(saved,priorLegacy,legacyEdit)==EditorResult::Applied&&catalog.TrackDerived(priorLegacy.mesh,saved.GetMesh(legacy)),"legacy palette provenance");
    auto priorMaterial=*black::app::ReadEntity(saved,authored);auto materialEdit=black::app::ReadEdit(priorMaterial);
    materialEdit.material.color={.4f,.3f,.2f};materialEdit.material.roughness=.7f;
    Check(black::app::ApplyEntityEdit(saved,priorMaterial,materialEdit)==EditorResult::Applied&&catalog.TrackDerived(priorMaterial.mesh,saved.GetMesh(authored)),"authored material provenance");
    auto sceneWorld=secondWorld;sceneWorld.at(0,0)=2;sceneWorld.at(1,1)=3;sceneWorld.at(3,2)=-12;
    Check(saved.UpdateTransform(authored,sceneWorld)&&saved.SetBlackMeshLodEnabled(authored,true),"document exact affine and LOD");
    const auto dupOwner=saved.GetMesh(authored);
    auto docDuplicate=saved.Add({dupOwner,m});
    Check(savedTree.Sync(saved)&&savedTree.Rename(saved,docDuplicate,L"Copy")&&savedTree.SetParents(saved,std::span{&docDuplicate,1},legacy)&&
          savedTree.SetExpanded(saved,legacy,false),"document duplicate shares owner, collapsed tree");
    auto skyEdit=black::app::ReadSky(saved);skyEdit.atmosphereEnabled=true;skyEdit.groundY=2;skyEdit.miePhase=.6f;
    Check(black::app::ApplySkyEdit(saved,black::app::ReadSky(saved),skyEdit)==EditorResult::Applied,"document editable sky");
    auto baked=saved.BakedSkyLayerV1();baked.cloudContrast=1.5f;Check(saved.SetBakedSkyLayerV1(baked),"document baked controls");
    auto doc=ed::Capture(saved,savedTree,catalog);Check(doc&&doc->objects.size()==3&&doc->variants.size()==2,"compact reference document");
    auto bytes=ed::Encode(*doc);Check(bytes&&bytes->size()<4096,"bounded reference document bytes");
    Scene reopened;black::app::EditorOutlinerV1 reopenedTree;ed::SourceCatalog freshCatalog;
    auto freshLegacy=reopened.Add({mesh,m});auto freshAuthored=reopened.Add({sourceMaterial,secondWorld});
    Check(freshCatalog.Capture(reopened)&&freshCatalog.Token()==catalog.Token(),"fresh baseline fingerprint");
    auto parsed=ed::Decode(*bytes,freshCatalog);Check(parsed&&ed::Load(reopened,reopenedTree,freshCatalog,*parsed)&&reopened.Size()==3,"load fresh actual Scene");
    Check(!reopened.IsAlive(freshLegacy)&&!reopened.IsAlive(freshAuthored),"load invalidates prior handles");
    EntityHandle loadedLegacy{},loadedAuthored{},loadedCopy{};
    for(const auto& item:reopened.Enumerate()){
        const auto name=reopenedTree.Name(item.handle);
        if(name==L"Cliff \\u03a9")loadedLegacy=item.handle;
        else if(name==L"Building")loadedAuthored=item.handle;
        else if(name==L"Copy")loadedCopy=item.handle;
    }
    Check(loadedLegacy&&loadedAuthored&&loadedCopy&&!reopenedTree.Expanded(loadedLegacy)&&reopenedTree.Parent(loadedCopy)==loadedLegacy&&reopenedTree.Parent(loadedAuthored)==loadedLegacy,"name, hierarchy and collapsed state restored");
    Check(reopened.GetTransform(loadedAuthored,actual)&&actual.values==sceneWorld.values&&reopened.IsBlackMeshLodEnabled(loadedAuthored),"exact transform and LOD restored");
    Check(black::app::SameOwner(reopened.GetMesh(loadedAuthored),reopened.GetMesh(loadedCopy))&&reopened.GetMesh(loadedAuthored)->material->baseColorFactor[0]==.4f,"shared overridden material restored");
    bool palette=true;for(const auto& vertex:reopened.GetMesh(loadedLegacy)->vertices)palette=palette&&vertex.color[0]==.25f&&vertex.color[1]==.5f&&vertex.color[2]==.75f;
    Check(palette&&black::app::ReadSky(reopened)==skyEdit&&reopened.BakedSkyLayerV1().cloudContrast==1.5f,"legacy palette and both sky controls restored");
    Check(ed::Capture(reopened,reopenedTree,freshCatalog).has_value(),"loaded variants can be saved again");
    const auto oldRevision=reopened.Revision();const auto oldIdentity=reopened.IdentityV1();
    auto invalidDoc=*parsed;invalidDoc.objects[0].parent=0;
    Check(!ed::Load(reopened,reopenedTree,freshCatalog,invalidDoc)&&reopened.Revision()==oldRevision&&reopened.IdentityV1()==oldIdentity,"cyclic document rejected transactionally");
    invalidDoc=*parsed;invalidDoc.baked.enabled=true;
    Check(!ed::Load(reopened,reopenedTree,freshCatalog,invalidDoc)&&reopened.Revision()==oldRevision,"missing atlas refuses whole load");
    Check(!ed::Decode(bytes->substr(0,bytes->size()-4),freshCatalog)&&!ed::Decode(*bytes+"extra",freshCatalog),"truncation and trailing garbage rejected");
    Scene wrong;ed::SourceCatalog wrongCatalog;wrong.Add({mesh,m});
    Check(wrongCatalog.Capture(wrong)&&!ed::Decode(*bytes,wrongCatalog),"different source catalog rejected");
    Check(!ed::DecodeName("00d800")&&!ed::DecodeName("110000")&&!ed::DecodeName("00000a"),"malformed Unicode rejected");
    Check(!ed::Decode(std::string(ed::kMaxDocumentBytes+1,'x'),freshCatalog),"oversized document refused");
    {
        Scene audit;black::app::EditorOutlinerV1 tree;ed::SourceCatalog sources;
        const auto root=audit.Add({mesh,math::Identity()});
        Check(root&&sources.Capture(audit)&&tree.Sync(audit),"audit scene checkpoint baseline");
        ed::EditCheckpoint checkpoint;checkpoint.Mark(audit,tree);
        Check(!checkpoint.Dirty(audit,tree),"new editor document clean");
        Check(tree.SetExpanded(audit,root,false)&&!checkpoint.Dirty(audit,tree),"view-only expansion not unsaved content");
        const auto malformed=std::wstring(1,wchar_t(0xd800));
        Check(!tree.Rename(audit,root,malformed)&&!checkpoint.Dirty(audit,tree),"malformed name refused before save");
        Check(tree.Rename(audit,root,L"Audit object")&&checkpoint.Dirty(audit,tree),"metadata-only rename marks unsaved");
        checkpoint.Mark(audit,tree);
        Check(tree.Rename(audit,root,L"Audit object")&&!checkpoint.Dirty(audit,tree),"no-op rename stays clean");
        auto tiny=math::Identity();tiny.at(0,0)=tiny.at(1,1)=tiny.at(2,2)=.00001f;
        Check(black::app::ValidEditorWorld(tiny)&&ed::ValidWorld(tiny),"small valid transform same contract in editor and document");
        auto before=*black::app::ReadEntity(audit,root);auto edit=black::app::ReadEdit(before);
        Check(black::app::ApplyEntityEdit(audit,before,edit,&tiny)==EditorResult::Applied&&checkpoint.Dirty(audit,tree),"tiny numeric transform applied");
        auto state=*black::app::ReadEntity(audit,root);auto invalid=state;invalid.world.at(0,3)=1;
        Check(black::app::ApplyTransformBatch(audit,audit.IdentityV1(),std::span{&state,1},std::span{&invalid,1})==EditorResult::Invalid&&black::app::SnapshotMatches(audit,state),"projective group transform rejected atomically");
        auto singular=tiny;singular.at(1,1)=0;
        Check(!ed::ValidWorld(singular)&&black::app::ApplyEntityEdit(audit,state,black::app::ReadEdit(state),&singular)==EditorResult::Invalid,"singular numeric edit rejected");
        auto captured=ed::Capture(audit,tree,sources);
        Check(captured&&ed::Encode(*captured).has_value(),"tiny valid transform saves");
        auto fresh=audit;black::app::EditorOutlinerV1 newTree;
        Check(ed::Load(fresh,newTree,sources,*captured)&&fresh.Enumerate().front().instance.world.values==tiny.values,"tiny transform reopens exactly");
        checkpoint.Mark(audit,tree);
        const auto child=audit.Add({mesh,math::Identity()});
        Check(child&&tree.Sync(audit)&&tree.SetParents(audit,std::span{&child,1},root)&&checkpoint.Dirty(audit,tree),"parent and structure changes mark unsaved");
        checkpoint.Mark(audit,tree);
        Check(tree.SetParents(audit,std::span{&child,1},root)&&!checkpoint.Dirty(audit,tree),"no-op parent request stays clean");
    }
    {
        Scene many;black::app::EditorOutlinerV1 tree;ed::SourceCatalog sources;
        const auto base=many.Add({mesh,math::Identity()});
        Check(base&&sources.Capture(many),"many material edits baseline");
        for(unsigned i=0;i<24;++i){
            const auto h=many.Add({mesh,math::Identity()});
            auto before=*black::app::ReadEntity(many,h);auto edit=black::app::ReadEdit(before);
            edit.material.color={float(i+1)/25.f,.13f,.37f};
            Check(ed::MaterialEditFitsDocument(many,sources,h),"live budget allows small variant");
            Check(black::app::ApplyEntityEdit(many,before,edit)==EditorResult::Applied&&sources.TrackDerived(before.mesh,many.GetMesh(h)),"distinct small material variant tracked");
        }
        const auto manyDoc=ed::Capture(many,tree,sources);
        Check(manyDoc&&manyDoc->variants.size()==25&&ed::ValidVariantBudget(*manyDoc,sources),"more than sixteen small material variants save within byte budget");
        const auto encoded=ed::Encode(*manyDoc);auto parsed=ed::Decode(*encoded,sources);
        Scene loaded=many;black::app::EditorOutlinerV1 other;
        Check(parsed&&ed::Load(loaded,other,sources,*parsed)&&loaded.Size()==25,"all distinct variants reopen");
        bool matches=true;const auto before=many.Enumerate(),after=loaded.Enumerate();
        for(const auto& item:before){
            const auto found=std::find_if(after.begin(),after.end(),[&](const auto& candidate){
                return tree.Name(item.handle)==other.Name(candidate.handle);
            });
            matches=matches&&found!=after.end()&&ed::ReadMaterial(*item.instance.mesh)==ed::ReadMaterial(*found->instance.mesh);
        }
        Check(matches,"all material factors round-trip exactly");
    }

    {
        Scene big;ed::SourceCatalog sources;
        auto heavy=std::make_shared<MeshData>(*mesh);
        auto material=std::make_shared<horizon::MaterialAssetV1>();
        material->baseColor.width=2048;material->baseColor.height=1536;
        material->baseColor.rgba.assign(2048u*1536u*4u,255);
        heavy->material=material;const auto h=big.Add({heavy,math::Identity()});
        Check(h&&sources.Capture(big),"large material budget baseline");
        ed::Variant variant;variant.source=0;variant.modified=true;variant.material=ed::ReadMaterial(*heavy);
        variant.pbrMetallic=heavy->pbrMetallic;variant.pbrRoughness=heavy->pbrRoughness;
        ed::Document budget;budget.variants.assign(20,variant);
        Check(ed::ValidVariantBudget(budget,sources),"240 MiB planned clones within aggregate budget");
        budget.variants.resize(22,variant);
        Check(!ed::ValidVariantBudget(budget,sources),"264 MiB planned clones refused before cloning");
        Check(ed::MaterialEditFitsDocument(big,sources,h),"single large edit fits document budget");
    }
    namespace td=black::app::transform_details;
    const td::Triple origin{3,4,5};
    for(float y:{-90.f,-89.999f,-45.f,0.f,67.f,89.999f,90.f}){
        for(float sx:{-2.f,2.f}){
            const td::Values input{{23,y,-71},{sx,3,4}};
            auto candidate=td::Candidate(math::Identity(),origin,&input);
            Check(bool(candidate),"numeric TRS valid");
            auto read=td::Read(*candidate);
            Check(read&&Near(read->scale[0],sx)&&Near(read->scale[1],3)&&Near(read->scale[2],4),"signed scale readback");
            Check(td::Candidate(*candidate,origin,&*read)->values==candidate->values,"numeric no-op bit exact");
            auto rebuild=td::Candidate(math::Identity(),origin,&*read);
            bool same=bool(rebuild);for(int i=0;i<16;++i)same=same&&Near(candidate->values[i],rebuild->values[i]);
            Check(same,"rotation roundtrip including gimbal lock");
        }
    }
    const td::Values rotation{{0,0,90},{2,3,1}};
    auto numeric=td::Candidate(math::Identity(),origin,&rotation);
    Check(numeric&&Near(numeric->at(0,1),2)&&Near(numeric->at(1,0),-3),"row vector rotation and nonuniform scale");
    auto scaleOnly=*td::Read(*numeric);scaleOnly.scale[0]=4;
    auto scaledNumeric=td::Candidate(*numeric,origin,&scaleOnly);
    Check(scaledNumeric&&scaledNumeric->at(0,1)==4&&scaledNumeric->at(1,0)==numeric->at(1,0),"scale only preserves untouched axes exactly");
    auto shear=math::Identity();shear.at(0,1)=.3f;
    Check(!td::Read(shear)&&!td::Candidate(shear,origin,&rotation),"shear rotation/scale refused");
    Check(td::Candidate(shear,origin)->at(0,1)==.3f,"shear translation preserved");
    auto invalid=rotation;invalid.scale[1]=0;
    Check(!td::Candidate(math::Identity(),origin,&invalid),"zero scale refused");
    invalid=rotation;invalid.rotation[0]=std::numeric_limits<float>::quiet_NaN();
    Check(!td::Candidate(math::Identity(),origin,&invalid),"nonfinite angle refused");
    auto numericChild=math::Identity();numericChild.at(3,0)=1;
    auto childMoved=td::Descendant(math::Identity(),*numeric,numericChild);
    Check(childMoved&&Near(childMoved->at(3,0),3)&&Near(childMoved->at(3,1),6)&&Near(childMoved->at(3,2),5),"descendant follows parent rotation and scale");
    // DPI-scaled handles and directional scaling; Y moves up, not sideways.
    auto largeLayout=BuildGizmoLayout(GizmoMode::Translate,GizmoSpace::World,m,f,140);
    Check(largeLayout&&largeLayout->labels.size()>=2&&HitGizmoLayout(*largeLayout,GizmoMode::Translate,largeLayout->center)==GizmoHandle::Free,"DPI-sized visible labels and center hit");
    auto scaleY=BeginGizmo(GizmoMode::Scale,GizmoHandle::Y,GizmoSpace::World,m,f,At(f,{1,3,0}));
    Check(bool(scaleY),"vertical scale axis starts");
    const auto sy=PreviewGizmo(*scaleY,{scaleY->start.x,scaleY->start.y-80*std::log(2.)});
    Check(sy&&Near(sy->at(1,1),2)&&sy->at(0,0)==1,"vertical scale follows projected axis");
    auto orthogonal=PreviewGizmo(*scaleY,{scaleY->start.x+80,scaleY->start.y});
    Check(orthogonal&&orthogonal->values==m.values,"perpendicular mouse movement does not scale Y");
    const Point3 meshCenter{2,2,0};
    auto offOrigin=BeginGizmo(GizmoMode::Rotate,GizmoHandle::Z,GizmoSpace::World,m,f,At(f,{3,2,0}),{},nullptr,80,meshCenter);
    Check(bool(offOrigin),"mesh-center pivot rotation begins");
    auto centered=PreviewGizmo(*offOrigin,At(f,{2,3,0}));
    Check(centered&&Near(centered->at(3,0),2)&&Near(centered->at(3,1),1),"rotation moves authored origin around selected center");
    auto fixedCenter=detail::Transform({1,0,0},*centered);
    Check(Near(fixedCenter.x,2)&&Near(fixedCenter.y,2),"selected geometry center remains fixed");
    auto centeredScale=BeginGizmo(GizmoMode::Scale,GizmoHandle::X,GizmoSpace::World,m,f,At(f,{3,2,0}),{},nullptr,80,meshCenter);
    Check(bool(centeredScale),"mesh-center pivot scale begins");
    auto centeredScaleResult=PreviewGizmo(*centeredScale,{centeredScale->start.x+80*std::log(2.),centeredScale->start.y});
    Check(centeredScaleResult&&Near(centeredScaleResult->at(0,0),2)&&Near(centeredScaleResult->at(3,0),0),"scale around offset mesh center");
    auto fixedScaleCenter=detail::Transform({1,0,0},*centeredScaleResult);
    Check(Near(fixedScaleCenter.x,2)&&Near(fixedScaleCenter.y,2),"scale preserves geometry center");
    Scene wrapScene;auto wrapEntity=wrapScene.Add({mesh,m});
    black::app::EntityEditHistoryV1 wrapHistory;LiveGizmoTransaction wrap;
    auto wrapRing=BeginGizmo(GizmoMode::Rotate,GizmoHandle::Z,GizmoSpace::World,m,f,At(f,{2,2,0}),{0,7,0});
    Check(wrapRing&&wrap.Begin(wrapScene,wrapEntity,*wrapRing),"continuous rotation starts");
    for(double deg:{80.,160.,178.,190.,260.,350.,370.}){
        const double a=deg*std::numbers::pi/180.;
        const auto result=wrap.Preview(wrapScene,At(f,{1+std::cos(a),2+std::sin(a),0}));
        Check(result==EditorResult::Applied||result==EditorResult::Unchanged,"continuous rotation sample applied");
        math::Mat4 state{};const double expected=std::round(deg/7)*7*std::numbers::pi/180.;
        Check(wrapScene.GetTransform(wrapEntity,state)&&Near(state.at(0,0),std::cos(expected))&&Near(state.at(0,1),std::sin(expected)),"rotation crossing seam keeps correct snapped angle");
    }
    Check(wrap.Commit(wrapScene,wrapHistory)==EditorResult::Applied&&wrapHistory.Undo(wrapScene)==EditorResult::Applied&&wrapScene.GetTransform(wrapEntity,actual)&&actual.values==m.values,"multi-turn rotation remains one exact undo");
    namespace outline=selection_outline;
    auto quad=std::make_shared<MeshData>();
    quad->vertices={{{-.5f,-.5f,0},{1,1,1}},{{.5f,-.5f,0},{1,1,1}},{{.5f,.5f,0},{1,1,1}},{{-.5f,.5f,0},{1,1,1}}};
    quad->indices={0,1,2,0,2,3};
    const detail::Bounds quadBounds{{-.5,-.5,0},{.5,.5,0}};
    outline::Source quadSource{quad,math::Identity(),quadBounds};
    auto mask=outline::Build(std::span{&quadSource,1},f);
    Check(mask.kind==outline::Kind::Silhouette&&mask.edgePixels>100&&mask.filledPixels>100&&mask.triangles==2,"two triangles create actual closed geometry silhouette");
    auto atCenter=ProjectWorld(f.view,f.projection,f.viewport,{0,0,0});
    Check(bool(atCenter),"selection center projects");
    const auto index=std::size_t(atCenter->pixel.y)*mask.width+std::size_t(atCenter->pixel.x);
    Check(mask.coverage[index]&&!mask.edge[index],"no internal triangle seam");
    bool contourOutside=true;for(std::size_t i=0;i<mask.edge.size();++i)if(mask.edge[i]&&mask.coverage[i])contourOutside=false;
    Check(contourOutside,"contour only surrounds union of visible projected triangles");
    // Padded GPU-depth rows, an actual source depth, and a foreground half.
    const unsigned dw=unsigned(f.viewport.width),dh=unsigned(f.viewport.height),pitch=dw+13;
    std::vector<float> depths(std::size_t(pitch)*dh,1.f);
    const auto selectedDepth=float(atCenter->depth);
    for(unsigned y=0;y<dh;++y)for(unsigned x=0;x<dw/2;++x)
        depths[std::size_t(y)*pitch+x]=selectedDepth-.02f;
    const outline::DepthImage depthImage{depths,dw,dh,pitch};
    auto partial=outline::Build(std::span{&quadSource,1},f,{},depthImage);
    Check(partial.depthTested&&partial.occludedSamples>0&&partial.filledPixels>0&&
        partial.filledPixels<mask.filledPixels&&partial.edgePixels>0,"foreground half removes hidden selection samples");
    Check(partial.coverage[index]&&!partial.coverage[index-10],"left occluded, right visible on padded readback");
    std::fill(depths.begin(),depths.end(),selectedDepth-.02f);
    auto hidden=outline::Build(std::span{&quadSource,1},f,{},depthImage);
    Check(hidden.depthTested&&hidden.kind==outline::Kind::None&&hidden.occludedSamples>0&&
        hidden.edgePixels==0&&hidden.filledPixels==0,"fully occluded selection has no ghost outline");
    std::fill(depths.begin(),depths.end(),selectedDepth);
    auto exact=outline::Build(std::span{&quadSource,1},f,{},depthImage);
    Check(exact.depthTested&&exact.coverage==mask.coverage&&exact.edge==mask.edge,"equal depth does not erase selected surface");
    // A close foreground patch entirely inside an otherwise visible mesh
    // must not paint an orange cutout contour across the selected surface.
    // These are actual depth-rejected samples, not missing source geometry.
    const auto cx=unsigned(atCenter->pixel.x),cy=unsigned(atCenter->pixel.y);
    for(unsigned y=cy-4;y<=cy+4;++y)for(unsigned x=cx-4;x<=cx+4;++x)
        depths[std::size_t(y)*pitch+x]=selectedDepth-.0001f;
    const auto fragmented=outline::Build(std::span{&quadSource,1},f,{},depthImage);
    Check(fragmented.depthTested&&fragmented.occludedSamples>0&&!fragmented.coverage[index],
          "internal depth discrepancy still removes covered samples");
    Check(fragmented.edge==mask.edge,"internal depth discrepancy must not manufacture outline fragments");
    bool subset=true;
    for(std::size_t i=0;i<partial.edge.size();++i)
        if(partial.edge[i]&&!mask.edge[i])subset=false;
    Check(subset,"partial visibility retains only source silhouette edges");
    std::fill(depths.begin(),depths.end(),selectedDepth);
    // Irregular sloping source: robust contour under a depth-only pocket.
    auto rock=std::make_shared<MeshData>();
    rock->vertices={{{-.7f,-.5f,.5f},{1,1,1}},{{.4f,-.65f,.5f},{1,1,1}},
        {{.7f,.1f,.5f},{1,1,1}},{{.3f,.65f,.5f},{1,1,1}},{{-.6f,.4f,.5f},{1,1,1}},
        {{0,0,.4f},{1,1,1}}};
    rock->indices={0,1,5,1,2,5,2,3,5,3,4,5,4,0,5};
    GizmoFrame flatFrame{math::Identity(),math::Identity(),{0,0,256,256}};
    outline::Source selectedRock{rock,math::Identity(),{}};
    const auto rockXray=outline::Build(std::span{&selectedRock,1},flatFrame);
    std::vector<float> rockDepth(256*256,1);
    for(unsigned y=115;y<141;++y)for(unsigned x=115;x<141;++x)rockDepth[y*256+x]=.35f;
    const auto rockVisible=outline::Build(std::span{&selectedRock,1},flatFrame,{},outline::DepthImage{rockDepth,256,256,256});
    Check(rockVisible.occludedSamples>0&&rockVisible.filledPixels<rockXray.filledPixels&&
        rockVisible.edge==rockXray.edge,"irregular static source preserves its silhouette despite depth-only pocket");
    std::fill(rockDepth.begin(),rockDepth.end(),.3f);
    const auto rockHidden=outline::Build(std::span{&selectedRock,1},flatFrame,{},outline::DepthImage{rockDepth,256,256,256});
    Check(rockHidden.kind==outline::Kind::None&&rockHidden.edgePixels==0,"fully occluded irregular source has no ghost outline");
    auto invalidDepth=depthImage;invalidDepth.rowFloats=dw-1;
    auto xray=outline::Build(std::span{&quadSource,1},f,{},invalidDepth);
    Check(!xray.depthTested&&xray.edge==mask.edge,"invalid depth rejects whole snapshot and falls back");
    auto offscreenSource=quadSource;offscreenSource.world.at(3,0)=1000;
    auto offscreenMask=outline::Build(std::span{&offscreenSource,1},f);
    Check(offscreenMask.kind==outline::Kind::None&&offscreenMask.edgePixels==0,"offscreen geometry not highlighted");
    auto nearMesh=std::make_shared<MeshData>();
    nearMesh->vertices={{{-.03f,-.03f,7.7f},{1,1,1}},{{.03f,-.03f,7.7f},{1,1,1}},{{0,.03f,8.05f},{1,1,1}}};
    nearMesh->indices={0,1,2};
    outline::Source nearSource{nearMesh,math::Identity(),std::nullopt};
    auto nearMask=outline::Build(std::span{&nearSource,1},f);
    Check(nearMask.kind==outline::Kind::Silhouette&&nearMask.filledPixels>0&&nearMask.filledPixels<nearMask.coverage.size()/2,"near plane and behind-eye clipping bounded");
    outline::Budget tiny;tiny.triangles=1;
    auto fallback=outline::Build(std::span{&quadSource,1},f,tiny);
    Check(fallback.kind==outline::Kind::Bounds&&fallback.reason==outline::Reason::Budget&&fallback.edgePixels>0&&fallback.filledPixels==0,"triangle budget produces distinct dashed bounds");
    tiny.triangles=10;tiny.rasterSamples=1;
    fallback=outline::Build(std::span{&quadSource,1},f,tiny);
    Check(fallback.kind==outline::Kind::Bounds&&fallback.pixelTests<=1&&std::none_of(fallback.coverage.begin(),fallback.coverage.end(),[](auto n){return n!=0;}),"pixel budget discards partial silhouette");
    auto badMesh=std::make_shared<MeshData>(*quad);badMesh->indices[3]=9;
    outline::Source badSource{badMesh,math::Identity(),quadBounds};
    auto badMask=outline::Build(std::span{&badSource,1},f);
    Check(badMask.kind==outline::Kind::Bounds&&badMask.reason==outline::Reason::Invalid,"malformed index never creates false complete contour");
    auto skinned=std::make_shared<MeshData>(*quad);skinned->jointIndices.resize(4);
    outline::Source skinnedSource{skinned,math::Identity(),quadBounds};
    Check(outline::Build(std::span{&skinnedSource,1},f).reason==outline::Reason::Deformed,"unsupported skinned outline uses bounds");
    auto leftSelection=quadSource,rightSelection=quadSource;
    leftSelection.world.at(3,0)=-2;rightSelection.world.at(3,0)=2;
    const std::array<outline::Source,2> groupOutline{leftSelection,rightSelection};
    auto groups=outline::Build(groupOutline,f);
    Check(groups.kind==outline::Kind::Silhouette&&groups.triangles==4&&!groups.coverage[index]&&!groups.edge[index],"two selected meshes have separate contour without fake bridge");
    auto hiDpiFrame=f;hiDpiFrame.viewport={0,0,3200,1800};
    auto hiDpiMask=outline::Build(std::span{&quadSource,1},hiDpiFrame);
    Check(hiDpiMask.kind==outline::Kind::Silhouette&&hiDpiMask.width<=1200&&hiDpiMask.height<=1200,"large viewport downsample memory bound");
    auto triad=BuildOrientationGuide(f,40);
    Check(triad&&triad->labels.size()==2&&triad->center.y>500&&triad->center.x<100,"orientation guide anchored lower left");
    auto obliqueTriad=BuildOrientationGuide(ob,40);
    Check(obliqueTriad&&obliqueTriad->labels.size()==3,"all three world axes appear for oblique camera");
    namespace nav=black::editor::viewport::navigation;
    Camera navigationCamera{};navigationCamera.position={0,0,8};
    const Point3 navAnchor{1,2,0};
    const Pixel navStart{400,300};
    auto orbit=nav::Begin(nav::Mode::Orbit,navigationCamera,navAnchor,f,navStart);
    Check(bool(orbit),"orbit gesture starts around selected geometry");
    auto noMove=nav::Preview(*orbit,navStart);
    Check(noMove&&noMove->View().values==navigationCamera.View().values,"zero orbit motion exact camera");
    auto orbitResult=nav::Preview(*orbit,{500,350});
    Check(orbitResult&&Near(detail::Length(detail::Sub(nav::Eye(*orbitResult),navAnchor)),orbit->distance),"orbit preserves anchor distance");
    auto orbitBefore=ProjectWorld(f.view,f.projection,f.viewport,navAnchor);
    auto orbitAfter=ProjectWorld(orbitResult->View(),f.projection,f.viewport,navAnchor);
    Check(orbitBefore&&orbitAfter&&std::hypot(orbitBefore->pixel.x-orbitAfter->pixel.x,orbitBefore->pixel.y-orbitAfter->pixel.y)<.001,"orbit preserves selected anchor screen position");
    auto pan=nav::Begin(nav::Mode::Pan,navigationCamera,navAnchor,f,navStart);
    auto panResult=nav::Preview(*pan,{435,318});
    auto panAfter=ProjectWorld(panResult->View(),f.projection,f.viewport,navAnchor);
    Check(panAfter&&Near(panAfter->pixel.x-orbitBefore->pixel.x,35)&&Near(panAfter->pixel.y-orbitBefore->pixel.y,18),"pan tracks exact screen pixel displacement at anchor depth");
    auto dolly=nav::Begin(nav::Mode::Dolly,navigationCamera,navAnchor,f,navStart);
    auto dollyResult=nav::Preview(*dolly,{500,300});
    Check(dollyResult&&detail::Length(detail::Sub(nav::Eye(*dollyResult),navAnchor))<dolly->distance&&dollyResult->yaw==navigationCamera.yaw,"dolly approaches anchor without rotating");
    auto wheel=nav::Wheel(navigationCamera,navAnchor,1);
    Check(wheel&&detail::Length(detail::Sub(nav::Eye(*wheel),navAnchor))<dolly->distance,"wheel smoothly dollies toward selection");
    auto hugeWheel=nav::Wheel(navigationCamera,navAnchor,1e30);
    Check(hugeWheel&&detail::Length(detail::Sub(nav::Eye(*hugeWheel),navAnchor))>=.19999,"dolly minimum distance prevents crossing target");
    auto fallbackAnchor=nav::Anchor(navigationCamera,Point3{0,0,20},5);
    Check(fallbackAnchor&&Near(fallbackAnchor->z,3),"behind-camera selection falls back to forward anchor");
    Check(!nav::Preview(*orbit,{std::numeric_limits<double>::quiet_NaN(),0}),"invalid camera mouse rejected");
    auto pitched=nav::Preview(*orbit,{400,-50000});
    Check(pitched&&std::abs(pitched->pitch)<1.56,"orbit pole clamp remains stable");
    const detail::Bounds focusBounds{{-3,-2,-1},{3,2,1}};
    auto focused=nav::Focus(navigationCamera,focusBounds,f.projection);
    Check(bool(focused),"bounds-based camera focus");
    bool fits=true;for(unsigned i=0;i<8;++i){
        auto point=ProjectWorld(focused->View(),f.projection,f.viewport,{i&1?3.:-3.,i&2?2.:-2.,i&4?1.:-1.});
        fits=fits&&point&&detail::Contains(f.viewport,point->pixel);
    }
    Check(fits,"focus fits all eight selected bounds corners");
    {
        using FV=nav::FocusVisibility;
        const detail::Bounds panel{{-.5,-.05,-.5},{.5,.05,.5}};
        const auto original=nav::Focus(navigationCamera,panel,f.projection);
        Check(bool(original),"small rooftop panel baseline focus");
        Scene blockers;
        auto wall=std::make_shared<MeshData>();
        wall->vertices={{{-1,-.1f,.8f},{1,1,1}},{{1,-.1f,.8f},{1,1,1}},
                        {{1,.1f,.8f},{1,1,1}},{{-1,.1f,.8f},{1,1,1}}};
        wall->indices={0,1,2,0,2,3};
        Check(bool(blockers.Add({wall,math::Identity()})),"static neighboring obstruction fixture");
        const auto occluders=blockers.Enumerate();PickBoundsCache focusCache;
        const auto visibility=[&](const Camera& camera,Point3 target){
            const auto eye=nav::Eye(camera),delta=detail::Sub(target,eye);
            const auto direction=detail::Unit(delta);if(!direction)return FV::Unknown;
            const auto hit=PickEntities(occluders,{eye,*direction,detail::Length(delta)-.01},focusCache);
            return hit.status==PickStatus::Hit?FV::Blocked:hit.status==PickStatus::Miss?FV::Clear:FV::Unknown;
        };
        Check(visibility(*original,{0,0,0})==FV::Blocked,"preferred focus camera occluded by actual triangles");
        const auto adjusted=nav::FocusVisible(navigationCamera,panel,f.projection,visibility);
        Check(adjusted&&adjusted->adjusted&&adjusted->visibility==FV::Clear&&adjusted->camera.position.y>0,
              "obstruction chooses elevated clear line of sight");
        Check(visibility(adjusted->camera,{0,0,0})==FV::Clear,"alternate camera independently verified by real picker");
        bool adjustedFits=true;for(unsigned i=0;i<8;++i){
            const auto corner=ProjectWorld(adjusted->camera.View(),f.projection,f.viewport,
                {i&1?.5:-.5,i&2?.05:-.05,i&4?.5:-.5});
            adjustedFits=adjustedFits&&corner&&detail::Contains(f.viewport,corner->pixel);
        }
        Check(adjustedFits,"alternate still fits all panel corners");
        unsigned probes=0;
        const auto clear=nav::FocusVisible(navigationCamera,panel,f.projection,[&](const Camera&,Point3){++probes;return FV::Clear;});
        Check(clear&&!clear->adjusted&&probes==1&&clear->camera.View().values==original->View().values,
              "unobstructed focus preserves exact camera and performs one query");
        probes=0;
        const auto incomplete=nav::FocusVisible(navigationCamera,panel,f.projection,[&](const Camera&,Point3){++probes;return FV::Unknown;});
        Check(incomplete&&!incomplete->adjusted&&incomplete->visibility==FV::Unknown&&probes==1&&
              incomplete->camera.View().values==original->View().values,"incomplete visibility preserves baseline without claiming clear");
        probes=0;
        const auto enclosed=nav::FocusVisible(navigationCamera,panel,f.projection,[&](const Camera&,Point3){++probes;return FV::Blocked;});
        Check(enclosed&&!enclosed->adjusted&&enclosed->visibility==FV::Blocked&&probes<=7&&
              enclosed->camera.View().values==original->View().values,"fully obstructed focus has a bounded fallback");
        probes=0;
        Check(!nav::FocusVisible(navigationCamera,{{1,0,0},{-1,0,0}},f.projection,[&](const Camera&,Point3){++probes;return FV::Clear;})&&probes==0,
              "invalid bounds never invoke visibility callback");
    }
    auto grid=outline::BuildGrid(ob,{0,0,0},2.5);
    Check(grid.kind==outline::Kind::Grid&&grid.edgePixels>100&&grid.coverage.empty(),"construction plane creates bounded screen grid");
    Check(Near(outline::GridStep(ob,{0,0,0},2.5),2.5),"grid honors custom translation snap");
    Check(std::find(grid.edge.begin(),grid.edge.end(),3)!=grid.edge.end()&&std::find(grid.edge.begin(),grid.edge.end(),4)!=grid.edge.end(),"grid contains world X and Z axis lines");
    Check(outline::BuildGrid(f,{std::numeric_limits<double>::quiet_NaN(),0,0},1).kind==outline::Kind::None,"invalid construction plane refused");
    namespace assets=black::app::asset_browser;
    Scene assetScene;
    const auto assetA=assetScene.Add({quad,math::Identity()}),assetB=assetScene.Add({nearMesh,m});
    const auto assetCopy=assetScene.Add({quad,m});
    black::app::document::SourceCatalog assetCatalog;
    Check(assetA&&assetB&&assetCopy&&assetCatalog.Capture(assetScene)&&assetCatalog.Size()==2,"source inventory deduplicates shared immutable meshes");
    const std::array<std::wstring,2> paths{L"external/rock.glb",L"architecture/Window.glb"};
    auto inventory=assets::BuildInventory(assetScene,assetCatalog,paths);
    Check(inventory.rows.size()==2&&inventory.knownInstances==3&&inventory.unknownInstances==0,"live source inventory exact counts");
    Check(inventory.rows[0].name==L"rock"&&inventory.rows[0].instances==2&&inventory.rows[0].representative==assetA,"actual source name and first live representative");
    Check(assets::Matches(inventory.rows[0],L"ROCK")&&assets::Matches(inventory.rows[1],L"ARCHITECTURE")&&!assets::Matches(inventory.rows[1],L"rock"),"asset search matches case insensitive source name/path");
    Check(assetScene.Remove(assetB),"remove last live instance");
    inventory=assets::BuildInventory(assetScene,assetCatalog,paths);
    Check(inventory.rows.size()==2&&inventory.rows[1].instances==0&&!inventory.rows[1].representative&&inventory.rows[1].mesh,"unused catalog asset retained");
    const auto unknownMesh=std::make_shared<MeshData>(*quad);const auto unknownEntity=assetScene.Add({unknownMesh});
    Check(unknownEntity&&assets::BuildInventory(assetScene,assetCatalog,paths).unknownInstances==1,"unregistered asset not misrepresented as known");
    PickBoundsCache previewCache;
    const auto thumbnail=assets::Thumbnail(inventory.rows[0],previewCache);
    Check(thumbnail.kind==outline::Kind::Silhouette&&thumbnail.width==80&&thumbnail.height==80&&thumbnail.edgePixels>0&&thumbnail.filledPixels>0,"real normalized geometry thumbnail");
    const auto farThumbnail=assets::Thumbnail(inventory.rows[1],previewCache);
    Check(farThumbnail.kind==outline::Kind::Silhouette&&farThumbnail.edgePixels>0,"off-origin geometry normalized to thumbnail");
    {
    namespace props=black::horizon_editor_props;
    MeshData batch;
    for(float x:{0.f,3.f,6.f}){
        batch.vertices.push_back({{x,0,0},{1,0,0}});
        batch.vertices.push_back({{x+1,0,0},{0,1,0}});
        batch.vertices.push_back({{x,1,0},{0,0,1}});
        batch.normals.insert(batch.normals.end(),3,{0,0,1});
        batch.tangents.insert(batch.tangents.end(),3,{1,0,0,1});
        batch.texcoords0.insert(batch.texcoords0.end(),{{0,0},{1,0},{0,1}});
    }
    batch.indices={0,1,2,3,4,5,6,7,8};batch.triangleMaterialIds={5,6,7};
    const props::Layout layout{9,9,{{"Multipart",{{0,3},{6,3}}},{"Independent",{{3,3}}}}};
    std::vector<props::Part> parts;
    Check(props::Split(batch,layout,parts)&&parts.size()==2,"separate authored multipart and independent geometry");
    Check(parts[0].mesh->vertices.size()==6&&parts[0].mesh->vertices[3].position[0]==6&&
        parts[0].mesh->indices==std::vector<std::uint32_t>{0,1,2,3,4,5}&&
        parts[0].mesh->triangleMaterialIds==std::vector<std::uint32_t>{5,7},"multipart preserved with exact remapped corners and material IDs");
    Check(parts[1].mesh->vertices.size()==3&&parts[1].mesh->vertices[0].position[0]==3&&
        parts[1].mesh->normals.size()==3&&parts[1].mesh->tangents.size()==3&&parts[1].mesh->texcoords0.size()==3&&
        parts[1].mesh->triangleMaterialIds==std::vector<std::uint32_t>{6},"all vertex and per-triangle channels retained");
    const auto priorPart=parts[0].mesh;
    auto wrong=layout;wrong.groups[0].ranges[0].count=2;
    Check(!props::Split(batch,wrong,parts)&&parts[0].mesh==priorPart,"unassigned vertex rejected without replacing output");
    wrong=layout;wrong.groups[1].ranges[0].first=2;
    Check(!props::Split(batch,wrong,parts)&&parts[0].mesh==priorPart,"overlapping ranges rejected");
    wrong=layout;wrong.groups[0].ranges[0].count=4;wrong.groups[1].ranges[0]={4,2};
    Check(!props::Split(batch,wrong,parts)&&parts[0].mesh==priorPart,"triangle crossing object boundary rejected");
    wrong=layout;wrong.vertices=10;
    Check(!props::Split(batch,wrong,parts)&&parts[0].mesh==priorPart,"unreviewed vertex count rejected");
    auto corrupted=batch;corrupted.indices[0]=99;
    Check(!props::Split(corrupted,layout,parts)&&parts[0].mesh==priorPart,"invalid source indices rejected");
    Check(assets::NameFromPath(L"architecture/crates.glb#Crate 7")==L"Crate 7","source fragment retains distinct editor label");
    const auto components=props::ConnectedLayout(batch,"Mesh component");
    Check(components&&components->groups.size()==3,"all separated solids recovered from index connectivity");
    auto seam=batch;seam.vertices[3].position[0]=0;seam.vertices[3].position[1]=0;
    const auto joined=props::ConnectedLayout(seam,"Seam");
    Check(joined&&joined->groups.size()==2,"position seam welding joins physically touching triangle components");
    auto invalidMesh=batch;invalidMesh.indices[0]=999;
    Check(!props::ConnectedLayout(invalidMesh,"Invalid"),"component discovery refuses invalid source triangle");
    Check(props::Split(batch,*components,parts)&&parts.size()==3,"connected geometry layout preserves source triangles");
    Scene assemblyScene;
    const auto first=assemblyScene.Add({parts[0].mesh}), second=assemblyScene.Add({parts[1].mesh}),third=assemblyScene.Add({parts[2].mesh});
    black::app::EditorOutlinerV1 assemblyTree;
    const std::array<std::pair<EntityHandle,std::string>,3> assemblyNames{{
        {first,"parts.glb#Frame|Solar panel 1"},{second,"parts.glb#Glass|Solar panel 1"},{third,"other.glb#Other"}}};
    Check(assets::SeedMetadata(assemblyScene,assemblyTree,assemblyNames)&&
          assemblyTree.Name(first)==L"Assembly: Solar panel 1"&&assemblyTree.Parent(second)==first&&
          !assemblyTree.Expanded(first),"authored material parts form one collapsed assembly");
    Check(assets::PickObject(assemblyTree,second)==first&&assets::PickObject(assemblyTree,third)==third,
          "viewport selects only the clicked assembly, not unrelated source");
    Check(assemblyTree.TransformGroup(assemblyScene,std::span{&first,1})->size()==2,"assembly moves both material parts");
    Check(assets::NameFromPath(L"parts.glb#Glass|Solar panel 1")==L"Glass","asset card has physical part label");
    }
    {
        namespace presentation=black::app::editor_presentation;
        Scene presentedScene;const auto handle=presentedScene.Add({quad});
        presentation::PresentedFrame shown;
        const presentation::GizmoOverlayKey key{presentation::Capture(presentedScene,f),handle,3,GizmoMode::Translate,GizmoSpace::World,true,80};
        auto alternateKey=key;
        Check(presentation::SameGizmoOverlayKey(key,alternateKey),"identical presentation and tool reuse cached overlay");
        alternateKey.radius=90;Check(!presentation::SameGizmoOverlayKey(key,alternateKey),"DPI radius invalidates overlay");
        alternateKey=key;alternateKey.metadataRevision++;Check(!presentation::SameGizmoOverlayKey(key,alternateKey),"hierarchy revision invalidates overlay");
        alternateKey=key;alternateKey.mode=GizmoMode::Rotate;Check(!presentation::SameGizmoOverlayKey(key,alternateKey),"tool switch invalidates overlay");
        alternateKey=key;alternateKey.stamp.frame.view.at(3,0)+=1;Check(!presentation::SameGizmoOverlayKey(key,alternateKey),"camera movement invalidates overlay");
        alternateKey=key;++alternateKey.stamp.displayPolicyRevision;
        Check(!presentation::SameGizmoOverlayKey(key,alternateKey),"transient visibility/mode policy invalidates cached overlay without Scene edit");

        const auto initial=presentation::Capture(presentedScene,f);
        Check(!shown.Matches(presentedScene,f)&&!shown.Publish(initial,0),"no overlay until successful frame serial");
        Check(shown.Publish(initial,1)&&shown.Matches(presentedScene,f),"successful presentation publishes one coherent stamp");
        Check(presentedScene.UpdateTransform(handle,m)&&!shown.Matches(presentedScene,f)&&shown.CanKeepOldOverlay(presentedScene,f),"pending transform cannot advance overlay or pick");
        const auto changed=presentation::Capture(presentedScene,f);
        Check(!shown.Publish(changed,1)&&!shown.Matches(presentedScene,f),"duplicate serial cannot publish newer scene");
        Check(shown.Publish(changed,2)&&shown.Matches(presentedScene,f),"new completed frame unlocks matching transform");
        auto cameraFrame=f;cameraFrame.view.at(3,0)+=1;
        Check(!shown.Matches(presentedScene,cameraFrame)&&shown.CanKeepOldOverlay(presentedScene,cameraFrame),"camera edit retains old matching pair until present");
        auto resized=f;resized.viewport.width+=1;
        Check(!shown.Matches(presentedScene,resized)&&!shown.CanKeepOldOverlay(presentedScene,resized),"resize invalidates old mask extent");
        const auto bakedRevision=presentedScene.BakedSkyRevisionV1();
        Check(presentedScene.SetBakedSkyLayerV1(presentedScene.BakedSkyLayerV1())&&
              presentedScene.BakedSkyRevisionV1()==bakedRevision+1&&!shown.Matches(presentedScene,f),"baked sky changes have coherent environment revision");
        auto invalid=presentedScene.BakedSkyLayerV1();invalid.cloudContrast=3;
        Check(!presentedScene.SetBakedSkyLayerV1(invalid)&&presentedScene.BakedSkyRevisionV1()==bakedRevision+1,"invalid sky edit leaves revision unchanged");
        Scene different=presentedScene;
        Check(!shown.CanKeepOldOverlay(different,f),"new scene identity forbids old overlays");
        shown.Invalidate();Check(!shown.Matches(presentedScene,f)&&!shown.CanKeepOldOverlay(presentedScene,f),"render failure clears presentation");
        Check(shown.Publish(presentation::Capture(presentedScene,cameraFrame),3)&&shown.Matches(presentedScene,cameraFrame),"recovered camera frame synchronized");
        presentation::DeferredPointer deferred;
        const auto stamp=presentation::Capture(presentedScene,cameraFrame);
        Check(deferred.Begin(stamp,{12,24},false)&&deferred.Held(),"pending press retained");
        Check(!deferred.Begin(stamp,{1,2},true),"bounded pending gesture cannot be overwritten");
        deferred.Motion({20,30});deferred.Release({44,55});deferred.Motion({99,99});
        Check(deferred.Active()&&!deferred.Held(),"release is retained across render");
        auto replay=deferred.Take(stamp);
        Check(replay&&replay->released&&replay->down.x==12&&replay->latest.x==44&&replay->latest.y==55&&!deferred.Active(),"exact press and final release replay once");
        Check(deferred.Begin(stamp,{1,2},true)&&!deferred.Take(presentation::Capture(presentedScene,resized))&&!deferred.Active(),"changed viewport cancels deferred input");
        Check(deferred.Begin(stamp,{1,2},true),"new gesture after cancellation");
        deferred.Cancel();Check(!deferred.Active()&&!deferred.Take(stamp),"focus loss cancels deferred input");
        const auto policyChanged=presentation::Capture(presentedScene,cameraFrame,1);
        Check(stamp.identity==policyChanged.identity&&stamp.revision==policyChanged.revision&&
              !presentation::SameStamp(stamp,policyChanged),"tag visibility/rendering override is not a Scene mutation but changes presented stamp");
        Check(!shown.Matches(presentedScene,cameraFrame,1)&&!shown.CanKeepOldOverlay(presentedScene,cameraFrame,1),"old X-ray overlay cannot leak into a changed visibility policy");
        Check(deferred.Begin(stamp,{12,24},false)&&!deferred.Take(policyChanged)&&!deferred.Active(),"queued input from old display policy is discarded");
        Check(shown.Publish(policyChanged,4)&&shown.Matches(presentedScene,cameraFrame,1)&&
              !shown.Matches(presentedScene,cameraFrame),"new presentation unlocks only the actual new policy");
        Check(deferred.Begin(policyChanged,{12,24},false)&&deferred.Take(policyChanged).has_value(),"fresh click after visibility frame works");
        Check(deferred.Begin(policyChanged,{12,24},false,false,7)&&!deferred.Take(policyChanged,8),"same rendered frame but tool/selection changed: reject old gesture");
        Check(deferred.Begin(policyChanged,{12,24},false,true,8),"current interaction precision press queued"); const auto precisionReplay=deferred.Take(policyChanged,8); Check(precisionReplay&&precisionReplay->precision,"same interaction revision keeps precision input");

    }
    std::cout<<"PASS "<<checks<<" gizmo math and live transaction checks\n";
}
