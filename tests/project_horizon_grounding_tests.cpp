#include "../apps/engine/project_horizon_game.h"
#include "../apps/engine/app_runtime_policy.h"
#include "../apps/engine/app_input_policy.h"
#include "../apps/engine/scene_editor_model.h"
#include "../apps/engine/scene_editor_gizmo.h"
#include "../apps/engine/scene_editor_selection_outline.h"
#include "../apps/engine/scene_editor_asset_browser.h"
#include "../apps/engine/scene_editor_project_manifest.h"
#include "../apps/engine/project_horizon_baked_sky.h"
#include "camera.h"
#include "env.h"
#include <iostream>
#include <cstdlib>
#include <cstring>
#include "rhi_test_common.h"

namespace black {
struct ProjectHorizonGroundingTest {
    static MeshData Surface(float x0,float x1,float slope,float base) {
        MeshData m;
        for(float z:{-5.f,5.f})for(float x:{x0,x1})
            m.vertices.push_back({{x,base+slope*(x-x0),z},{1,1,1}});
        m.indices={0,2,1,1,2,3};
        return m;
    }
    static bool CheckPose(ProjectHorizonGame& game,Scene& scene,const char* name) {
        game.UpdateParts(scene);
        float minClearance=1e30f;
        for(const auto& part:game.parts_)if(part.animation==13||part.animation==14) {
            math::Mat4 world;
            if(!scene.GetTransform(part.handle,world))return false;
            const auto mesh=scene.GetMesh(part.handle);
            if(!mesh)return false;
            for(const auto& v:mesh->vertices) {
                const auto& p=v.position;
                const float x=p[0]*world.at(0,0)+p[1]*world.at(1,0)+p[2]*world.at(2,0)+world.at(3,0);
                const float y=p[0]*world.at(0,1)+p[1]*world.at(1,1)+p[2]*world.at(2,1)+world.at(3,1);
                const float z=p[0]*world.at(0,2)+p[1]*world.at(1,2)+p[2]*world.at(2,2)+world.at(3,2);
                minClearance=(std::min)(minClearance,y-game.GroundAt(x,z));
            }
        }
        std::cout<<name<<" clearance="<<minClearance<<"\n";
        return std::abs(minClearance)<.025f;
    }
    // Optional local bundle check: no graphics device, no writes to the
    // authored scene or meshes. This requires the real untracked Horizon assets.
    static int VerifyEditorScene() {
        namespace ev=editor::viewport;
        ProjectHorizonGame game;Scene scene;std::string error;
        if(!game.Load(scene,fs::current_path(),error,false,nullptr,true)){std::cerr<<error<<"\n";return 31;}
        const auto entities=scene.Enumerate();
        if(entities.size()<100)return 32;
        const auto names=game.EditorAssetNames();if(names.size()!=entities.size())return 32;
        for(const auto& [handle,name]:names)if(!scene.IsAlive(handle)||name.empty())return 32;
        if(!LoadProjectHorizonBakedSky(scene,fs::current_path()/"assets/horizon",error)||!game.CreatePlayer(scene)){
            std::cerr<<error;return 49;
        }
        app::document::SourceCatalog catalog;app::EditorOutlinerV1 tree;
        if(!catalog.Capture(scene)||!tree.Sync(scene))return 49;
        std::vector<std::wstring> sourcePaths(catalog.Size());
        for(const auto& [handle,name]:names){
            if(!tree.Rename(scene,handle,app::asset_browser::NameFromPath(fs::path(name).wstring())))return 49;
            if(auto id=catalog.Resolve(scene.GetMesh(handle));id&&sourcePaths[*id].empty())sourcePaths[*id]=fs::path(name).wstring();
        }
        const auto inventory=app::asset_browser::BuildInventory(scene,catalog,sourcePaths);
        if(inventory.rows.size()!=catalog.Size()||inventory.knownInstances!=scene.Size()||inventory.unknownInstances)return 62;
        ev::PickBoundsCache previewCache;unsigned thumbnails=0,boundsThumbnails=0,rockSources=0;
        for(const auto& row:inventory.rows){
            if(app::asset_browser::Matches(row,L"rock.glb"))++rockSources;
            const auto preview=app::asset_browser::Thumbnail(row,previewCache);
            if(preview.kind==ev::selection_outline::Kind::Silhouette&&preview.edgePixels)++thumbnails;
            else if(preview.kind==ev::selection_outline::Kind::Bounds&&preview.edgePixels)++boundsThumbnails;
        }
        if(!rockSources||thumbnails<40)return 63;
        std::cout<<"HORIZON_EDITOR_ASSETS PASS sources="<<inventory.rows.size()<<" instances="<<inventory.knownInstances
            <<" geometry previews="<<thumbnails<<" bounds previews="<<boundsThumbnails<<" rock sources="<<rockSources<<"\n";
        ev::PickBoundsCache cache;
        // Independently import the four unchanged source batches, compare
        // every vertex stream and triangle corner with the actual editor scene.
        std::size_t verifiedParts=0,verifiedCorners=0;
        EntityHandle crateA{},crateB{},toolbox{};
        for(const auto path:{"architecture/v52_material_polish/crates.glb",
                             "architecture/v49_exterior_supply_final/exterior_supplies.glb",
                             "architecture/v53_generator_final/industrial.glb",
                             "architecture/v49_service_detail/service_accessories.glb"}){
            const auto plan=horizon_editor_props::ReviewedLayout(path);
            MeshData original;
            if(!ImportGlbMeshV1((fs::current_path()/"artifacts/project-horizon"/path).wstring(),original,error))return 80;
            std::vector<std::vector<std::uint32_t>> corners(plan.groups.size());
            std::vector<std::size_t> owners(original.vertices.size(),SIZE_MAX);
            std::vector<std::uint32_t> remap(original.vertices.size());
            std::vector<std::vector<std::uint32_t>> expectedMaterials(plan.groups.size());
            std::shared_ptr<const horizon::MaterialAssetV1> sharedMaterial;
            for(std::size_t i=0;i<plan.groups.size();++i){
                const auto& group=plan.groups[i];const auto key=std::string(path)+"#"+group.label;
                auto it=std::find_if(names.begin(),names.end(),[&](const auto& pair){return pair.second==key;});
                if(it==names.end())return 81;
                auto mesh=scene.GetMesh(it->first);if(!mesh||!mesh->material)return 81;
                if(!sharedMaterial)sharedMaterial=mesh->material;
                if(sharedMaterial!=mesh->material)return 81;
                std::vector<std::uint32_t> old;
                for(auto range:group.ranges)for(std::size_t v=range.first;v<range.first+range.count;++v){
                    if(v>=original.vertices.size()||owners[v]!=SIZE_MAX)return 82;
                    owners[v]=i;remap[v]=static_cast<std::uint32_t>(old.size());old.push_back(static_cast<std::uint32_t>(v));
                }
                if(old.size()!=mesh->vertices.size())return 82;
                auto exact=[&](const auto& a,const auto& b){
                    if(a.empty())return b.empty();
                    if(b.size()!=old.size())return false;
                    for(std::size_t k=0;k<old.size();++k)if(std::memcmp(&a[old[k]],&b[k],sizeof(b[k]))!=0)return false;
                    return true;
                };
                if(!exact(original.vertices,mesh->vertices)||!exact(original.normals,mesh->normals)||
                   !exact(original.tangents,mesh->tangents)||!exact(original.texcoords0,mesh->texcoords0))return 83;
                if(group.label=="Crate 1")crateA=it->first;
                if(group.label=="Crate 2")crateB=it->first;
                if(group.label=="Toolbox 1")toolbox=it->first;
                ++verifiedParts;
            }
            for(std::size_t t=0;t<original.indices.size();t+=3){
                auto group=owners[original.indices[t]];
                if(group==SIZE_MAX||owners[original.indices[t+1]]!=group||owners[original.indices[t+2]]!=group)return 84;
                for(std::size_t k=0;k<3;++k)corners[group].push_back(remap[original.indices[t+k]]);
                if(!original.triangleMaterialIds.empty())expectedMaterials[group].push_back(original.triangleMaterialIds[t/3]);
                verifiedCorners+=3;
            }
            for(std::size_t i=0;i<plan.groups.size();++i){
                const auto key=std::string(path)+"#"+plan.groups[i].label;
                auto it=std::find_if(names.begin(),names.end(),[&](const auto& pair){return pair.second==key;});
                const auto mesh=scene.GetMesh(it->first);
                if(mesh->indices!=corners[i]||mesh->triangleMaterialIds!=expectedMaterials[i])return 84;
            }
            auto invalid=plan;invalid.groups.front().ranges.front().count--;
            std::vector<horizon_editor_props::Part> untouched{{"sentinel",nullptr}};
            if(horizon_editor_props::Split(original,invalid,untouched)||untouched.size()!=1||untouched[0].label!="sentinel")return 85;
        }
        if(verifiedParts!=91||verifiedCorners!=10056||!crateA||!crateB||!toolbox||
           scene.GetMesh(crateA)->vertices.size()!=24||scene.GetMesh(crateB)->vertices.size()!=24||
           scene.GetMesh(toolbox)->vertices.size()!=120)return 86;
        auto pickReal=[&](EntityHandle handle){
            const auto state=app::ReadEntity(scene,handle);if(!state)return false;
            const auto& mesh=*state->mesh;
            for(std::size_t t=0;t<mesh.indices.size();t+=3){
                auto point=[&](auto v){return ev::detail::Transform(ev::detail::Vertex(mesh.vertices[v]),state->world);};
                const auto a=point(mesh.indices[t]),b=point(mesh.indices[t+1]),c=point(mesh.indices[t+2]);
                const auto normal=ev::detail::Unit(ev::detail::Cross(ev::detail::Sub(b,a),ev::detail::Sub(c,a)));
                if(!normal)continue;
                const auto center=ev::detail::Mul(ev::detail::Add(ev::detail::Add(a,b),c),1./3);
                const ev::Ray ray{ev::detail::Add(center,ev::detail::Mul(*normal,.025)),ev::detail::Mul(*normal,-1),.05};
                const auto hit=ev::PickScene(scene,ray,cache);
                if(hit.status==ev::PickStatus::Hit&&hit.hit&&hit.hit->entity==handle)return true;
            }
            return false;
        };
        if(!pickReal(crateA)||!pickReal(crateB)||!pickReal(toolbox))return 87;
        const auto crateBefore=app::ReadEntity(scene,crateA),neighbor=app::ReadEntity(scene,crateB);
        const auto boxBefore=app::ReadEntity(scene,toolbox);
        if(!crateBefore||!neighbor||!boxBefore)return 88;
        ev::PickStats boundsStats{};
        auto bounds=cache.Get(crateBefore->mesh,ev::PickBudget{},boundsStats);if(!bounds)return 88;
        auto cratePivot=ev::detail::Transform(ev::detail::Mul(ev::detail::Add(bounds->lo,bounds->hi),.5),crateBefore->world);
        ev::GizmoFrame crateFrame{math::LookAtRH({float(cratePivot.x),float(cratePivot.y+2),float(cratePivot.z+5)},
            {float(cratePivot.x),float(cratePivot.y),float(cratePivot.z)},{0,1,0}),
            math::PerspectiveFovRH(1.05f,800.f/600.f,.1f,100.f),{0,0,800,600}};
        const auto cratePixel=ev::ProjectWorld(crateFrame.view,crateFrame.projection,crateFrame.viewport,cratePivot);
        if(!cratePixel)return 88;
        const auto crateDrag=ev::BeginGizmo(ev::GizmoMode::Translate,ev::GizmoHandle::Free,ev::GizmoSpace::World,
            crateBefore->world,crateFrame,cratePixel->pixel,{},nullptr,80,cratePivot);
        ev::LiveGizmoTransaction crateTxn;app::EntityEditHistoryV1 crateHistory;
        if(!crateDrag||!crateTxn.Begin(scene,crateA,*crateDrag)||
           crateTxn.Preview(scene,{cratePixel->pixel.x+40,cratePixel->pixel.y})!=app::EditorResult::Applied||
           crateTxn.Commit(scene,crateHistory)!=app::EditorResult::Applied)return 89;
        const auto movedCrate=app::ReadEntity(scene,crateA);
        if(!movedCrate||movedCrate->world.values==crateBefore->world.values||
           !app::SnapshotMatches(scene,*neighbor)||!app::SnapshotMatches(scene,*boxBefore)||
           crateHistory.Undo(scene)!=app::EditorResult::Applied||!app::SnapshotMatches(scene,*crateBefore)||
           crateHistory.Redo(scene)!=app::EditorResult::Applied||!app::SnapshotMatches(scene,*movedCrate)||
           !app::SnapshotMatches(scene,*neighbor)||!app::SnapshotMatches(scene,*boxBefore))return 89;
        std::cout<<"HORIZON_EDITOR_PROPS PASS separate parts="<<verifiedParts<<" exact triangle corners="<<verifiedCorners
            <<" crate/neighbor/toolbox picked independently, move and undo/redo isolated\n";
        // Real authored rocks from the gallery camera, not an editor mock.
        const ev::GizmoFrame gallery{math::LookAtRH({-10,39,-24},{-.2f,40,4},{0,1,0}),
            math::PerspectiveFovRH(1.04719755f,1280.f/720.f,.1f,5000),{0,0,1280,720}};
        unsigned contours=0;std::uint64_t contourTriangles=0,contourPixels=0;
        for(const auto& [handle,name]:names){
            if(name.find("rock.glb")==std::string::npos)continue;
            const auto state=app::ReadEntity(scene,handle);if(!state)continue;
            ev::PickStats boundsStats{};
            const auto bounds=cache.Get(state->mesh,ev::PickBudget{},boundsStats);
            const ev::selection_outline::Source source{state->mesh,state->world,bounds};
            const auto contour=ev::selection_outline::Build(std::span{&source,1},gallery);
            if(contour.kind==ev::selection_outline::Kind::Silhouette&&contour.edgePixels){
                ++contours;contourTriangles+=contour.triangles;contourPixels+=contour.edgePixels;
            }
        }
        if(!contours||!contourTriangles||!contourPixels)return 60;
        const auto construction=ev::selection_outline::BuildGrid(gallery,{0,32,0},1);
        if(construction.kind!=ev::selection_outline::Kind::Grid||construction.edgePixels<100)return 61;
        std::cout<<"HORIZON_EDITOR_GRID PASS actual gallery camera world XZ plane Y=32 pixels="<<construction.edgePixels<<"\n";
        std::cout<<"HORIZON_EDITOR_OUTLINE PASS real rocks="<<contours<<" triangles="<<contourTriangles<<" outer pixels="<<contourPixels<<"\n";
        unsigned picked=0;std::uint64_t totalTriangles=0;
        EntityHandle last{};
        for(const auto index:{1u,2u,3u,12u,40u,75u,100u}){
            if(index>=entities.size())continue;
            const auto& e=entities[index];const auto& mesh=*e.instance.mesh;
            bool matched=false;
            for(std::size_t sample=0;sample<12&&sample<mesh.indices.size()/3;++sample){
                const auto t=(sample*(mesh.indices.size()/3)/12)*3;
                auto a=ev::detail::Transform(ev::detail::Vertex(mesh.vertices[mesh.indices[t]]),e.instance.world);
                auto b=ev::detail::Transform(ev::detail::Vertex(mesh.vertices[mesh.indices[t+1]]),e.instance.world);
                auto c=ev::detail::Transform(ev::detail::Vertex(mesh.vertices[mesh.indices[t+2]]),e.instance.world);
                auto n=ev::detail::Unit(ev::detail::Cross(ev::detail::Sub(b,a),ev::detail::Sub(c,a)));if(!n)continue;
                const auto point=ev::detail::Mul(ev::detail::Add(ev::detail::Add(a,b),c),1./3);
                const ev::Ray ray{ev::detail::Add(point,ev::detail::Mul(*n,.05)),ev::detail::Mul(*n,-1),.1};
                const auto hit=ev::PickScene(scene,ray,cache);
                totalTriangles+=hit.stats.triangles;
                if(hit.status==ev::PickStatus::Hit&&hit.hit&&hit.hit->entity==e.handle){matched=true;last=e.handle;break;}
            }
            if(matched)++picked;
        }
        if(picked<3||!last){std::cerr<<"Exact Horizon picks="<<picked<<" tested triangles="<<totalTriangles<<"\n";return 33;}
        auto before=app::ReadEntity(scene,last);if(!before)return 34;
        const auto pivot=ev::GizmoPivot(before->world);
        Camera camera{};camera.position={float(pivot.x),float(pivot.y),float(pivot.z+10)};
        const ev::GizmoFrame frame{camera.View(),math::PerspectiveFovRH(1.05f,800.f/600.f,.1f,100.f),{0,0,800,600}};
        const auto start=ev::ProjectWorld(frame.view,frame.projection,frame.viewport,pivot);
        if(!start)return 34;
        const auto drag=ev::BeginGizmo(ev::GizmoMode::Translate,ev::GizmoHandle::Free,ev::GizmoSpace::World,before->world,frame,start->pixel);
        ev::LiveGizmoTransaction transaction;app::EntityEditHistoryV1 history;
        if(!drag||!transaction.Begin(scene,last,*drag)||transaction.Preview(scene,{start->pixel.x+30,start->pixel.y})!=app::EditorResult::Applied||
           transaction.Commit(scene,history)!=app::EditorResult::Applied||history.Size()!=1)return 35;
        const auto after=app::ReadEntity(scene,last);
        if(!after||after->world.values==before->world.values||!app::SameOwner(after->mesh,before->mesh))return 36;
        if(history.Undo(scene)!=app::EditorResult::Applied||app::ReadEntity(scene,last)->world.values!=before->world.values)return 37;
        if(history.Redo(scene)!=app::EditorResult::Applied||app::ReadEntity(scene,last)->world.values!=after->world.values)return 38;
        if(history.Undo(scene)!=app::EditorResult::Applied)return 39;
        const auto count=scene.Size();EntityHandle duplicate;
        if(history.Duplicate(scene,*before,{L"Horizon test copy",{}},duplicate)!=app::EditorResult::Applied||
           scene.Size()!=count+1||!app::SameOwner(scene.GetMesh(duplicate),before->mesh)||
           scene.IsBlackMeshLodEnabled(duplicate)!=scene.IsBlackMeshLodEnabled(last))return 40;
        const auto copy=app::ReadEntity(scene,duplicate);
        if(!copy||history.Delete(scene,*copy,{L"Horizon test copy",{}})!=app::EditorResult::Applied||
           scene.Size()!=count||scene.IsAlive(duplicate))return 41;
        if(history.Undo(scene)!=app::EditorResult::Applied||!history.LastCreated())return 42;
        const auto restored=app::ReadEntity(scene,history.LastCreated()->handle);
        if(!restored||restored->handle==duplicate||restored->world.values!=copy->world.values||
           !app::SameOwner(restored->mesh,copy->mesh)||scene.Size()!=count+1)return 42;
        if(history.Undo(scene)!=app::EditorResult::Applied||scene.Size()!=count||
           !app::SnapshotMatches(scene,*before))return 43;
        auto other=std::find_if(entities.begin(),entities.end(),[&](const auto& e){return e.handle!=last;});
        if(other==entities.end())return 44;
        const auto otherState=app::ReadEntity(scene,other->handle);if(!otherState)return 44;
        const std::array<app::EntityEditSnapshot,2> group{*before,*otherState};
        std::array<EntityHandle,2> groupCopies{};
        if(history.DuplicateGroup(scene,group,{{L"Horizon group A",{}},{L"Horizon group B",last}},groupCopies)!=app::EditorResult::Applied||
           scene.Size()!=count+2||history.LastCreatedGroup()[1].parent!=groupCopies[0])return 45;
        std::array<app::EntityEditSnapshot,2> copiedGroup{*app::ReadEntity(scene,groupCopies[0]),*app::ReadEntity(scene,groupCopies[1])};
        for(std::size_t i=0;i<group.size();++i)
            if(!app::SameOwner(group[i].mesh,copiedGroup[i].mesh))return 45;
        if(history.DeleteGroup(scene,copiedGroup,{{L"Horizon group A",{}},{L"Horizon group B",groupCopies[0]}})!=app::EditorResult::Applied||
           scene.Size()!=count)return 46;
        if(history.Undo(scene)!=app::EditorResult::Applied||scene.Size()!=count+2)return 47;
        const auto copyGroup=history.LastCreatedGroup();
        if(copyGroup.size()!=2||copyGroup[1].parent!=copyGroup[0].handle)return 47;
        for(std::size_t i=0;i<group.size();++i){
            const auto state=app::ReadEntity(scene,copyGroup[i].handle);
            if(!state||state->handle==groupCopies[i]||state->world.values!=copiedGroup[i].world.values||
               !app::SameOwner(state->mesh,copiedGroup[i].mesh))return 47;
        }
        if(history.Undo(scene)!=app::EditorResult::Applied||scene.Size()!=count||
           !app::SnapshotMatches(scene,*otherState)||!app::SnapshotMatches(scene,*before))return 48;
        // Save a real edited Horizon scene as reference-only bytes, open
        // using a freshly imported independent baseline, and verify all records.
        if(history.Redo(scene)!=app::EditorResult::Applied||scene.Size()!=count+2||!tree.Sync(scene))return 50;
        const auto saveGroup=history.LastCreatedGroup();
        if(saveGroup.size()!=2||!tree.Rename(scene,saveGroup[0].handle,L"Horizon Saved Parent")||
           !tree.Rename(scene,saveGroup[1].handle,L"Horizon Saved Child")||
           !tree.SetParents(scene,std::span{&saveGroup[1].handle,1},saveGroup[0].handle)||
           !tree.SetExpanded(scene,saveGroup[0].handle,false))return 50;
        const auto document=app::document::Capture(scene,tree,catalog);
        if(!document||document->objects.size()!=count+2){std::cerr<<"Horizon document capture refused\n";return 51;}
        const auto bytes=app::document::Encode(*document);if(!bytes)return 51;
        ProjectHorizonGame reopenedGame;Scene reopened;std::string reopenError;
        if(!reopenedGame.Load(reopened,fs::current_path(),reopenError,false,nullptr,true)||
           !LoadProjectHorizonBakedSky(reopened,fs::current_path()/"assets/horizon",reopenError)||!reopenedGame.CreatePlayer(reopened)){
            std::cerr<<reopenError;return 52;
        }
        app::document::SourceCatalog freshCatalog;app::EditorOutlinerV1 reopenedTree;
        if(!freshCatalog.Capture(reopened)||freshCatalog.Token()!=catalog.Token())return 53;
        auto parsed=app::document::Decode(*bytes,freshCatalog);
        if(!parsed||!app::document::Load(reopened,reopenedTree,freshCatalog,*parsed)||reopened.Size()!=count+2)return 54;
        // Recreated handles use the old free list in reverse order. Match each
        // source reference, exact matrix, LOD and name independently.
        auto roundtrip=app::document::Capture(reopened,reopenedTree,freshCatalog);if(!roundtrip)return 55;
        std::size_t matches=0;std::vector<bool> used(roundtrip->objects.size());
        for(const auto& item:document->objects){
            for(std::size_t j=0;j<roundtrip->objects.size();++j){
                const auto& actual=roundtrip->objects[j];
                if(used[j]||item.name!=actual.name||item.world.values!=actual.world.values||item.lod!=actual.lod||
                   item.expanded!=actual.expanded||document->variants[item.variant].source!=roundtrip->variants[actual.variant].source)continue;
                const auto parentName=[&](const auto& doc,const auto& object)->std::wstring_view{
                    return object.parent>=0?std::wstring_view(doc.objects[std::size_t(object.parent)].name):std::wstring_view{};
                };
                if(parentName(*document,item)!=parentName(*roundtrip,actual))continue;
                used[j]=true;++matches;break;
            }
        }
        if(matches!=document->objects.size())return 55;
        const auto hasSavedTransform=[&](std::wstring_view name,const math::Mat4& world){
            return std::any_of(roundtrip->objects.begin(),roundtrip->objects.end(),[&](const auto& object){
                return object.name==name&&object.world.values==world.values;
            });
        };
        if(!hasSavedTransform(L"Crate 1",movedCrate->world)||!hasSavedTransform(L"Crate 2",neighbor->world)||
           !hasSavedTransform(L"Toolbox 1",boxBefore->world))return 90;
        std::cout<<"HORIZON_EDITOR_PROP_DOCUMENT PASS moved crate and unchanged neighbor/toolbox survive independent reload\n";
        std::cout<<"HORIZON_EDITOR_DOCUMENT PASS independent full asset reload records="<<matches<<" source meshes="<<catalog.Size()<<" document bytes="<<bytes->size()<<"\n";
        std::cout<<"HORIZON_EDITOR_CPU PASS entities="<<entities.size()<<" exact picks="<<picked
                 <<" triangle checks="<<totalTriangles<<" actual transform/undo/redo and shared-asset single/group duplicate/delete/restore; original scene unchanged on disk\n";
        return 0;
    }
    static int VerifyFullEditorScene(bool portableProject=false){
        namespace ev=editor::viewport;
        ProjectHorizonGame game;Scene scene;std::string error;
        if(!game.Load(scene,fs::current_path(),error,false,nullptr,true,true)){std::cerr<<error<<"\n";return 101;}
        const auto names=game.EditorAssetNames();
        const auto authored=scene.Size();
        if(authored<3000||authored>4000||names.size()!=authored)return 102;
        if(!LoadProjectHorizonBakedSky(scene,fs::current_path()/"assets/horizon",error)||!game.CreatePlayer(scene))return 103;
        app::EditorOutlinerV1 tree;app::document::SourceCatalog catalog;
        if(!catalog.Capture(scene)||!app::asset_browser::SeedMetadata(scene,tree,names))return 104;
        std::size_t rocks=0,shrubs=0,grass=0,trees=0,componentBatches=0;
        std::vector<EntityHandle> solarA,solarB,chair,plant,rockPair,treePair,grassPair;
        std::map<std::string,std::pair<std::size_t,std::size_t>> splitTotals;
        for(const auto& [handle,name]:names){
            const auto part=name.find('#'),assembly=name.find('|');
            const auto mesh=scene.GetMesh(handle);if(!mesh)return 105;
            if(part!=std::string::npos){
                auto& counts=splitTotals[name.substr(0,part)];counts.first+=mesh->vertices.size();counts.second+=mesh->indices.size();
            }
            if(name.starts_with("textured/v32_high_density/rocks.glb#")){++rocks;if(rockPair.size()<2)rockPair.push_back(handle);}
            if(name.starts_with("external/v25_shrubs/asset.glb#"))++shrubs;
            if(name.starts_with("external/v16_grass/asset.glb#")){++grass;if(grassPair.size()<2)grassPair.push_back(handle);}
            if(name.starts_with("external/v20_forest_batches/")&&part!=std::string::npos){++trees;if(treePair.size()<2)treePair.push_back(handle);}
            if(assembly!=std::string::npos){
                const auto group=name.substr(assembly+1);
                if(group=="Solar panel 1")solarA.push_back(handle);
                if(group=="Solar panel 2")solarB.push_back(handle);
                if(group=="Chair 1")chair.push_back(handle);
                if(group=="Potted plant 1")plant.push_back(handle);
            }
        }
        // Every partition candidate is independently re-read from its original
        // asset. No triangles or vertices are lost across the complete layout.
        for(const auto& [path,counts]:splitTotals){
            MeshData original;
            if(!ImportGlbMeshV1((fs::current_path()/"artifacts/project-horizon"/path).wstring(),original,error))return 105;
            auto layout=horizon_editor_props::FullLayout(path,original);if(!layout)return 105;
            if(layout->groups.empty())continue; // a single authored material part in an assembly
            ++componentBatches;
            if(counts.first!=original.vertices.size()||counts.second!=original.indices.size())return 106;
            std::vector<horizon_editor_props::Part> parts;
            if(!horizon_editor_props::Split(original,*layout,parts))return 106;
            std::size_t corners=0;
            for(const auto& p:parts)corners+=p.mesh->indices.size();
            if(corners!=original.indices.size())return 106;
        }
        if(rocks!=225||shrubs!=120||grass!=1967||trees<25||solarA.size()!=2||solarB.size()!=2||
           chair.size()<4||plant.size()!=4||componentBatches<30){
            std::cerr<<"rocks="<<rocks<<" shrubs="<<shrubs<<" grass="<<grass<<" trees="<<trees
                <<" solar="<<solarA.size()<<","<<solarB.size()<<" chair="<<chair.size()<<" plant="<<plant.size()
                <<" batches="<<componentBatches<<"\n";return 107;
        }
        auto rootA=app::asset_browser::PickObject(tree,solarA.back());
        auto rootB=app::asset_browser::PickObject(tree,solarB.back());
        if(rootA==rootB||tree.Name(rootA)!=L"Assembly: Solar panel 1"||
           tree.Name(rootB)!=L"Assembly: Solar panel 2")return 108;
        const auto selection=tree.TransformGroup(scene,std::span{&rootA,1});
        if(!selection||selection->size()!=2)return 108;
        // Real ray picking over the complete 3,000+ entity scene, not a
        // filtered fixture. A hit on glass resolves to its own panel root.
        ev::PickBoundsCache pickCache;
        auto pickActual=[&](EntityHandle handle,EntityHandle expected){
            const auto state=app::ReadEntity(scene,handle);if(!state)return false;
            const auto& mesh=*state->mesh;
            const auto triangles=mesh.indices.size()/3;
            for(std::size_t sample=0;sample<(std::min)(triangles,std::size_t(24));++sample){
                const auto t=sample*triangles/(std::min)(triangles,std::size_t(24))*3;
                auto point=[&](auto v){return ev::detail::Transform(ev::detail::Vertex(mesh.vertices[v]),state->world);};
                const auto a=point(mesh.indices[t]),b=point(mesh.indices[t+1]),c=point(mesh.indices[t+2]);
                const auto normal=ev::detail::Unit(ev::detail::Cross(ev::detail::Sub(b,a),ev::detail::Sub(c,a)));if(!normal)continue;
                const auto center=ev::detail::Mul(ev::detail::Add(ev::detail::Add(a,b),c),1./3);
                const ev::Ray ray{ev::detail::Add(center,ev::detail::Mul(*normal,.0125)),ev::detail::Mul(*normal,-1),.025};
                const auto hit=ev::PickScene(scene,ray,pickCache);
                if(hit.status==ev::PickStatus::Hit&&hit.hit&&app::asset_browser::PickObject(tree,hit.hit->entity)==expected)return true;
            }
            return false;
        };
        if(!pickActual(solarA.front(),rootA)||!pickActual(solarB.front(),rootB)||
           !pickActual(rockPair[0],rockPair[0])||!pickActual(treePair[0],treePair[0])||
           !pickActual(grassPair[0],grassPair[0])){std::cerr<<"Full scene independent ray pick failed\n";return 116;}
        {
            // Compare actual gallery viewport rays against the existing exact
            // brute-force triangle oracle, under the same cutout policy.
            const auto view=math::LookAtRH({-10,39,-24},{-.2f,40,4},{0,1,0});
            const auto projection=math::PerspectiveFovRH(1.05f,1280.f/720.f,.1f,5000.f);
            const ev::Viewport extent{0,0,1280,720};
            ev::PickBoundsCache fast,reference;ev::PickBudget slow;slow.buildTriangles=0;slow.triangles=5000000;
            std::uint64_t fastTriangles=0,slowTriangles=0,buildTriangles=0;
            unsigned hits=0,compared=0;double fastMs=0,slowMs=0;
            for(double y:{.38,.55,.72,.88})for(double x:{.2,.5,.8}){
                const auto ray=ev::BuildViewportRay(view,projection,extent,{x*extent.width,y*extent.height});
                if(!ray)return 117;
                const auto a=ev::PickScene(scene,*ray,fast,{},ev::PickCoverage::AuthoredCutout);
                const auto b=ev::PickScene(scene,*ray,reference,slow,ev::PickCoverage::AuthoredCutout);
                if(a.status!=b.status||bool(a.hit)!=bool(b.hit)){
                    std::cerr<<"Gallery pick mismatch at "<<x<<","<<y<<" status="<<int(a.status)<<"/"<<int(b.status)<<" tests="<<a.stats.triangles<<"/"<<b.stats.triangles<<"\n";return 118;
                }
                if(a.hit){++hits;if(a.hit->entity!=b.hit->entity||a.hit->triangle!=b.hit->triangle||a.hit->distance!=b.hit->distance)return 118;}
                if(a.status==ev::PickStatus::Hit||a.status==ev::PickStatus::Miss)++compared;
                using Clock=std::chrono::steady_clock;
                auto start=Clock::now();
                const auto warm=ev::PickScene(scene,*ray,fast,{},ev::PickCoverage::AuthoredCutout);
                fastMs+=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
                start=Clock::now();
                const auto warmRef=ev::PickScene(scene,*ray,reference,slow,ev::PickCoverage::AuthoredCutout);
                slowMs+=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
                if(warm.status!=a.status||warmRef.status!=b.status||
                   (warm.hit&&(!a.hit||warm.hit->triangle!=a.hit->triangle||warm.hit->entity!=a.hit->entity)))return 119;
                fastTriangles+=warm.stats.triangles;slowTriangles+=warmRef.stats.triangles;buildTriangles+=a.stats.buildTriangles;
            }
            if(hits<3||compared<10||fastTriangles>=slowTriangles){
                std::cerr<<"Gallery acceleration insufficient: hits="<<hits<<" compared="<<compared<<" tests="<<slowTriangles<<" -> "<<fastTriangles<<"\n";return 119;
            }
            std::cout<<"HORIZON_PICK_ACCELERATION PASS gallery rays="<<compared<<" hits="<<hits
                <<" exact triangle tests "<<slowTriangles<<" -> "<<fastTriangles<<" lazy build triangles="<<buildTriangles
                <<" warm total ms="<<slowMs<<" -> "<<fastMs<<"\n";
        }
        auto moveGroup=[&](std::span<const EntityHandle> group,EntityHandle unaffected){
            std::vector<app::EntityEditSnapshot> before,after;
            const auto neighbor=app::ReadEntity(scene,unaffected);if(!neighbor)return false;
            for(auto h:group){auto s=app::ReadEntity(scene,h);if(!s)return false;before.push_back(*s);auto target=*s;target.world.at(3,0)+=1.25f;after.push_back(target);}
            if(app::ApplyTransformBatch(scene,scene.IdentityV1(),before,after)!=app::EditorResult::Applied)return false;
            app::EntityEditHistoryV1 history;
            if(!history.CommitGroup(scene.IdentityV1(),before,after)||!app::SnapshotMatches(scene,*neighbor))return false;
            if(history.Undo(scene)!=app::EditorResult::Applied||!app::SnapshotMatches(scene,*neighbor))return false;
            for(const auto& s:before)if(!app::SnapshotMatches(scene,s))return false;
            if(history.Redo(scene)!=app::EditorResult::Applied||!app::SnapshotMatches(scene,*neighbor))return false;
            for(const auto& s:after)if(!app::SnapshotMatches(scene,s))return false;
            return true;
        };
        if(!moveGroup(*selection,rootB)||!moveGroup(std::span{rockPair.data(),1},rockPair[1])||
           !moveGroup(std::span{treePair.data(),1},treePair[1])||!moveGroup(std::span{grassPair.data(),1},grassPair[1]))return 109;
        const auto chairRoot=app::asset_browser::PickObject(tree,chair.back());
        const auto plantRoot=app::asset_browser::PickObject(tree,plant.back());
        const auto chairGroup=tree.TransformGroup(scene,std::span{&chairRoot,1}),plantGroup=tree.TransformGroup(scene,std::span{&plantRoot,1});
        if(!chairGroup||chairGroup->size()!=chair.size()||!plantGroup||plantGroup->size()!=plant.size()||
           !moveGroup(*chairGroup,plantRoot)||!moveGroup(*plantGroup,chairRoot))return 110;
        const auto doc=app::document::Capture(scene,tree,catalog);if(!doc)return 111;
        const auto bytes=app::document::Encode(*doc);if(!bytes)return 111;
        if(portableProject){
            namespace pp=app::document::portable;
            std::vector<std::wstring> labels(catalog.Size());
            for(const auto& [handle,name]:names)if(auto id=catalog.Resolve(scene.GetMesh(handle));id&&labels[*id].empty())
                labels[*id]=fs::path(name).wstring();
            const auto started=std::chrono::steady_clock::now();
            const auto project=pp::EncodeProject(scene,tree,catalog,labels);
            const auto encodedAt=std::chrono::steady_clock::now();
            if(!project){std::cerr<<"HORIZON_PORTABLE_PROJECT could not encode the full scene under the current 512 MiB decoded cap or unsupported content\n";return 176;}
            const auto index=pp::InspectChunks(*project);if(!index)return 176;
            auto first=pp::ReadChunk(*project,*index,0);if(!first)return 176;
            std::uint32_t prefixBytes=0;std::memcpy(&prefixBytes,first->data()+4,4);
            if(prefixBytes>pp::kMaxNamedSemanticBytes)return 176;
            std::size_t directoryChunks=1,directoryStored=index->entries[0].storedBytes;
            while(first->size()<prefixBytes){auto chunk=pp::ReadChunk(*project,*index,directoryChunks);if(!chunk)return 176;
                first->append(*chunk);directoryStored+=index->entries[directoryChunks++].storedBytes;}
            const auto semantic=pp::InspectSemanticDirectory(*first,index->decodedBytes);
            if(!semantic||semantic->index.meshes.size()!=catalog.Size()||semantic->index.materials.empty())return 176;
            const auto lastId=catalog.Size()-1;const auto span=semantic->index.meshes[lastId].data;
            std::string selective;std::uint64_t pos=std::uint64_t(semantic->prefixBytes)+span.offset,end=pos+span.length;
            std::size_t chunksRead=directoryChunks,storedRead=directoryStored;
            while(pos<end){
                const auto ordinal=static_cast<std::size_t>(pos/pp::kChunkBytes);
                const auto chunk=pp::ReadChunk(*project,*index,ordinal);if(!chunk)return 176;
                const auto within=static_cast<std::size_t>(pos%pp::kChunkBytes);
                const auto n=static_cast<std::size_t>((std::min)(end-pos,std::uint64_t(chunk->size()-within)));
                selective.append(chunk->data()+within,n);pos+=n;++chunksRead;storedRead+=index->entries[ordinal].storedBytes;
            }
            pp::Writer expectedMesh;const auto id=semantic->index.meshes[lastId].materialId;
            expectedMesh.Scalar(id?id-1:UINT32_MAX);pp::MeshFields(expectedMesh,*catalog.Base(lastId));
            if(!expectedMesh.ok||expectedMesh.bytes!=selective||chunksRead>=index->entries.size())return 176;
            std::cout<<"HORIZON_SEMANTIC_INDEX PASS sources="<<semantic->index.meshes.size()<<" materials="<<semantic->index.materials.size()
                <<" texture slots="<<semantic->index.materials.size()*4<<" directory bytes="<<semantic->prefixBytes
                <<" last mesh exact bytes="<<selective.size()<<" chunks read="<<chunksRead<<" stored bytes="<<storedRead<<"\n";
            std::size_t compressed=0;
            for(const auto& entry:index->entries)compressed+=entry.codec==pp::ChunkCodec::Lz;
            if(!compressed||project->size()>=index->decodedBytes)return 176;
            pp::ChunkWriteStats reuse;
            const auto resaveStart=std::chrono::steady_clock::now();
            {
                const auto reused=pp::EncodeProject(scene,tree,catalog,labels,pp::ProjectFormatVersion::CurrentV5,*project,&reuse);
                if(!reused||*reused!=*project||reuse.total!=index->entries.size()||reuse.reused!=reuse.total)return 176;
            }
            const auto resaveEnd=std::chrono::steady_clock::now();
            std::cout<<"HORIZON_PORTABLE_REUSE PASS "<<reuse.reused<<"/"<<reuse.total<<" exact chunks reused; encode ms="
                <<std::chrono::duration<double,std::milli>(encodedAt-started).count()<<" resave ms="
                <<std::chrono::duration<double,std::milli>(resaveEnd-resaveStart).count()<<"\n";
            Scene cold;app::EditorOutlinerV1 coldTree;app::document::SourceCatalog coldCatalog;std::vector<pp::AssetRecord> records;
            if(!pp::DecodeProject(*project,cold,coldTree,coldCatalog,&records)||cold.Size()!=scene.Size()||coldCatalog.Token()!=catalog.Token()||
                records.size()!=catalog.Size()||cold.WeatherV1()!=scene.WeatherV1())return 176;
            std::size_t named=0;
            for(std::size_t i=0;i<records.size();++i){
                if(records[i].id!=i+1||records[i].label!=pp::SafeAssetLabel(labels[i])||semantic->index.labels.size()!=records.size()||semantic->index.labels[i]!=records[i].label)return 176;
                if(!records[i].label.empty())++named;
            }
            if(named<3000)return 176;
            const auto captured=app::document::Capture(cold,coldTree,coldCatalog);
            if(!captured||app::document::Encode(*captured)!=bytes||cold.LightingV1()!=scene.LightingV1()||
                cold.AtmosphereV1()!=scene.AtmosphereV1()||!std::equal(cold.LocalLightsV1().begin(),cold.LocalLightsV1().end(),scene.LocalLightsV1().begin(),scene.LocalLightsV1().end()))return 176;
            const auto decodedAt=std::chrono::steady_clock::now();
            std::cout<<"HORIZON_PORTABLE_PROJECT_V5 PASS embedded full scene objects="<<cold.Size()<<" sources="<<coldCatalog.Size()
                <<" raw V5 bytes="<<index->decodedBytes<<" V5 bytes="<<project->size()<<" compressed chunks="<<compressed<<"/"<<index->entries.size()
                <<" labels="<<named<<" encode ms="<<std::chrono::duration<double,std::milli>(encodedAt-started).count()
                <<" decode+validation ms="<<std::chrono::duration<double,std::milli>(decodedAt-resaveEnd).count()
                <<" exact reference document, lighting, atmosphere, weather and texture catalog\n";
            // Two real full Horizon scenes sharing all geometry but differing
            // in authored sun illuminance, a fixed-size field in the payload.
            namespace pm=app::document::project;
            auto alternateLight=cold.LightingV1();alternateLight.sun.directional.illuminanceLux*=.9f;
            if(alternateLight==cold.LightingV1()||!cold.SetLightingV1(alternateLight))return 176;
            auto alternate=pp::EncodeProject(cold,coldTree,coldCatalog,labels,pp::ProjectFormatVersion::CurrentV5,*project);
            if(!alternate||*alternate==*project)return 176;
            pm::Manifest managed{L"Horizon lighting variants",1,{}};
            if(!pm::Add(managed,L"Original",std::make_shared<const std::string>(*project))||
               !pm::Add(managed,L"Alternate sunlight",std::make_shared<const std::string>(std::move(*alternate))))return 176;
            std::size_t oldBytes=0;{const auto v6=pm::EncodeV6(managed);if(!v6)return 176;oldBytes=v6->size();}
            pm::StorageStats stats;const auto v7=pm::Encode(managed,&stats);
            if(!v7||v7->size()>=oldBytes||stats.uniqueChunks>=stats.chunkRefs)return 176;
            const auto recovered=pm::Decode(*v7);
            if(!recovered||*recovered->Find(1)->bytes!=*managed.Find(1)->bytes||*recovered->Find(2)->bytes!=*managed.Find(2)->bytes)return 176;
            std::cout<<"HORIZON_V7_SHARED_STORAGE PASS two real lighting variants V6 bytes="<<oldBytes<<" V7 bytes="<<v7->size()
                <<" chunk refs="<<stats.chunkRefs<<" unique="<<stats.uniqueChunks<<" exact independent V5 reconstruction\n";
            // Change the length of authored metadata so fixed chunk alignment
            // shifts even though all embedded geometry/material bytes remain.
            const auto objects=cold.Enumerate();if(objects.empty()||!coldTree.Rename(cold,objects.front().handle,L"Horizon metadata with a changed length -- semantic sharing"))return 176;
            auto shifted=pp::EncodeProject(cold,coldTree,coldCatalog,labels,pp::ProjectFormatVersion::CurrentV5,*project);if(!shifted)return 176;
            managed.scenes[1].bytes=std::make_shared<const std::string>(std::move(*shifted));
            std::size_t shiftedV7=0;{const auto packed=pm::Encode(managed);if(!packed)return 176;shiftedV7=packed->size();}
            pm::SemanticStats semanticStats;const auto optimized=pm::EncodeSemantic(managed,&semanticStats);
            if(!optimized||optimized->size()>=shiftedV7)return 176;
            const auto sharedOuter=std::make_shared<const std::string>(*optimized);
            const auto eagerStart=std::chrono::steady_clock::now();
            auto semanticRecovered=pm::Decode(*sharedOuter);
            if(!semanticRecovered||*semanticRecovered->Find(1)->bytes!=*managed.Find(1)->bytes||*semanticRecovered->Find(2)->bytes!=*managed.Find(2)->bytes||
                !pm::DecodeScene(*semanticRecovered,1,cold,coldTree,coldCatalog))return 176;
            const auto eagerEnd=std::chrono::steady_clock::now();semanticRecovered.reset();
            const auto eagerReference=app::document::Capture(cold,coldTree,coldCatalog);
            if(!eagerReference||app::document::Encode(*eagerReference)!=bytes)return 176;
            const auto lazyStart=std::chrono::steady_clock::now();
            auto lazy=pm::OpenLazy(sharedOuter);
            if(!lazy||lazy->Find(1)->bytes||lazy->Find(2)->bytes||!pm::DecodeScene(*lazy,lazy->startup,cold,coldTree,coldCatalog)||
                lazy->Find(1)->bytes||lazy->Find(2)->bytes)return 176;
            const auto lazyEnd=std::chrono::steady_clock::now();
            const auto lazyReference=app::document::Capture(cold,coldTree,coldCatalog);
            if(!lazyReference||app::document::Encode(*lazyReference)!=bytes||cold.LightingV1()!=scene.LightingV1()||cold.WeatherV1()!=scene.WeatherV1())return 176;
            std::cout<<"HORIZON_LAZY_OPEN PASS eager all archives + startup ms="<<std::chrono::duration<double,std::milli>(eagerEnd-eagerStart).count()
                <<" lazy startup only ms="<<std::chrono::duration<double,std::milli>(lazyEnd-lazyStart).count()
                <<" inactive reconstructed=0 active recompressed=0 exact startup reference\n";
            const auto activeObjects=cold.Enumerate();
            if(activeObjects.empty()||!coldTree.Rename(cold,activeObjects.front().handle,L"Incremental save metadata edit"))return 176;
            const auto direct=pp::EncodeLogicalV5(cold,coldTree,coldCatalog,labels);if(!direct)return 176;
            pm::LogicalOverride change{1,*direct};pm::IncrementalStats incrementalStats;
            const auto incrementalStart=std::chrono::steady_clock::now();
            const auto incremental=pm::EncodeSemanticIncremental(*lazy,&change,&incrementalStats);
            const auto incrementalEnd=std::chrono::steady_clock::now();
            if(!incremental||incrementalStats.deferredScenes!=1||incrementalStats.logicalOverrides!=1||incrementalStats.reusedFragments<=incrementalStats.newFragments)return 176;
            const auto rebuildStart=std::chrono::steady_clock::now();
            auto rebuilt=*lazy;auto modified=pp::PackChunks(*direct,{},nullptr,true,true);if(!modified)return 176;
            rebuilt.scenes[0].bytes=std::make_shared<const std::string>(std::move(*modified));
            if(!pm::MaterializeAll(rebuilt))return 176;
            const auto fullyEncoded=pm::EncodeSemantic(rebuilt);
            const auto rebuildEnd=std::chrono::steady_clock::now();
            if(!fullyEncoded||*fullyEncoded!=*incremental)return 176;
            std::cout<<"HORIZON_INCREMENTAL_SAVE PASS eager rebuild ms="<<std::chrono::duration<double,std::milli>(rebuildEnd-rebuildStart).count()
                <<" incremental ms="<<std::chrono::duration<double,std::milli>(incrementalEnd-incrementalStart).count()
                <<" reused fragments="<<incrementalStats.reusedFragments<<" new fragments="<<incrementalStats.newFragments
                <<" deferred scenes="<<incrementalStats.deferredScenes<<" exact output parity\n";
            std::cout<<"HORIZON_V8_SEMANTIC PASS variable-length metadata variants V7 bytes="<<shiftedV7<<" V8 bytes="<<optimized->size()
                <<" refs="<<semanticStats.refs<<" unique fragments="<<semanticStats.unique<<" exact independent V5 reconstruction\n";
            return 0;
        }
        ProjectHorizonGame reopenedGame;Scene reopened;std::string reopenError;
        if(!reopenedGame.Load(reopened,fs::current_path(),reopenError,false,nullptr,true,true)||
           !LoadProjectHorizonBakedSky(reopened,fs::current_path()/"assets/horizon",reopenError)||!reopenedGame.CreatePlayer(reopened)){
            std::cerr<<reopenError<<"\n";return 112;
        }
        app::document::SourceCatalog fresh;app::EditorOutlinerV1 reopenedTree;
        if(!fresh.Capture(reopened)||fresh.Token()!=catalog.Token())return 113;
        const auto parsed=app::document::Decode(*bytes,fresh);
        if(!parsed||!app::document::Load(reopened,reopenedTree,fresh,*parsed)||reopened.Size()!=scene.Size())return 114;
        const auto roundtrip=app::document::Capture(reopened,reopenedTree,fresh);if(!roundtrip)return 114;
        // Match every saved source reference, name, transform and parent by
        // source index, not transient runtime handles.
        std::map<std::pair<std::size_t,std::wstring>,std::vector<std::size_t>> bySource;
        for(std::size_t i=0;i<roundtrip->objects.size();++i){
            const auto& o=roundtrip->objects[i];bySource[{roundtrip->variants[o.variant].source,o.name}].push_back(i);
        }
        std::vector<bool> used(roundtrip->objects.size());
        for(const auto& o:doc->objects){
            auto& candidates=bySource[{doc->variants[o.variant].source,o.name}];bool found=false;
            for(auto i:candidates){
                if(used[i])continue;
                const auto& b=roundtrip->objects[i];
                auto parentName=[](const auto& d,const auto& object)->std::wstring_view{
                    return object.parent>=0?std::wstring_view(d.objects[std::size_t(object.parent)].name):std::wstring_view{};
                };
                if(o.world.values==b.world.values&&o.expanded==b.expanded&&o.lod==b.lod&&parentName(*doc,o)==parentName(*roundtrip,b)){used[i]=true;found=true;break;}
            }
            if(!found)return 115;
        }
        std::cout<<"HORIZON_FULL_EDITOR PASS authored="<<authored<<" total="<<scene.Size()<<" sources="<<catalog.Size()
            <<" partitions="<<componentBatches<<" grass="<<grass<<" shrubs="<<shrubs<<" rocks="<<rocks<<" trees="<<trees
            <<" chair parts="<<chair.size()<<" plant parts="<<plant.size()<<" solar parts="<<solarA.size()
            <<" document bytes="<<bytes->size()<<" all transforms and parent relationships match\n";
        return 0;
    }
    static int VerifyEditorLightingSync(){
        std::cout<<std::unitbuf;
        _putenv_s("BLACK_ENGINE_D3D12_OFFLINE_SHADERS","1");
        auto hwnd=rhi_test::CreateHiddenWindow(L"Editor coherent lighting");
        if(!hwnd)return 120;
        struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
        ProjectHorizonGame game;Scene scene;std::string error;
        auto material=ProjectHorizonGame::Material({.65f,.58f,.45f,1},.05f,.65f);
        auto box=ProjectHorizonGame::BoxMesh(material);
        MeshInstance ground{box};ground.world.at(0,0)=8;ground.world.at(1,1)=.2f;ground.world.at(2,2)=8;
        ground.world.at(3,1)=-.1f;
        MeshInstance caster{box};caster.world.at(3,1)=.5f;
        const auto groundId=scene.Add(ground);if(!groundId)return 121;
        const auto id=scene.Add(caster);if(!id)return 121;
        auto sky=scene.AtmosphereV1();sky.enabled=true;
        if(!scene.SetAtmosphereV1(sky)||!scene.SetSunAnglesV1(.35f,.67f))return 121;
        auto lighting=scene.LightingV1();lighting.sun.enabled=true;lighting.sun.directional.illuminanceLux=9;
        if(!scene.SetLightingV1(lighting))return 121;
        horizon::LocalLightV1 light;light.position={-1,2,1};light.radius=6;light.intensityCandela=15;
        if(!scene.SetLocalLightsV1(std::span{&light,1}))return 121;
        Renderer r;r.SetGpuHint("warp");r.SetVsync(false);r.SetEditorFrameCompletionV1(true);r.SetVerificationReadbackEnabled(true);
        auto options=game.RendererOptions();options.nativeShadowPageTexelsV1=128;
        options.verifyLinearHdr=true;options.verifyWeatherHdr=true;
        if(!r.Initialize(hwnd,321,181,rhi::Api::Direct3D,options)){std::cerr<<r.LastError()<<"\n";return 122;}
        if(!r.SetLocalLightPolicyV1(LocalLightPolicyV1::Clustered))return 122;
        r.SetProjection(math::PerspectiveFovRH(.85f,321.f/181,.1f,100.f));
        r.SetView(math::LookAtRH({3,2.5f,5},{0,.5f,0},{0,1,0}));
        if(!r.SetWeatherTimeSecondsV1(0))return 122;
        auto capture=[&](std::vector<std::uint8_t>& pixels){
            if(!r.Render(scene)||!r.LastVerificationFramePixels(pixels)){std::cerr<<r.LastError()<<"\n";return false;}
            return pixels.size()==321u*181u*4u;
        };
        std::vector<std::uint8_t> original,moved,cold,restored,lit,baked,edited;
        if(!capture(original))return 123;
        const auto initialDepth=r.LastEditorDepthFrameV1();
        auto tightDepth=[](const EditorDepthFrameV1& d){
            std::vector<float> result;
            if(!d.pixels||d.width!=321||d.height!=181||d.rowFloats<d.width)return result;
            for(unsigned y=0;y<d.height;++y)
                result.insert(result.end(),d.pixels->begin()+std::size_t(y)*d.rowFloats,
                    d.pixels->begin()+std::size_t(y)*d.rowFloats+d.width);
            return result;
        };
        const auto depthBaseline=tightDepth(initialDepth);
        if(depthBaseline.size()!=321u*181u||initialDepth.serial!=r.Diagnostics().frameSerial||
           std::count_if(depthBaseline.begin(),depthBaseline.end(),[](float v){return std::isfinite(v)&&v>=0&&v<.99999f;})<1000)return 132;
        // A/B on actual native Horizon shadow passes. Three independent
        // entities happen to share the same world and immutable mesh owner.
        std::array<EntityHandle,3> copies{};
        for(auto& h:copies){h=scene.Add(caster);if(!h)return 133;}
        std::vector<std::uint8_t> reused,reference;
        r.InvalidateSunShadowCacheV1();if(!capture(reused))return 133;
        const auto reuseDiag=r.Diagnostics();
        r.SetEditorShadowBindingReuseV1(false);r.InvalidateSunShadowCacheV1();
        if(!capture(reference)||reference!=reused)return 134;
        const auto refDiag=r.Diagnostics();
        if(!reuseDiag.editorShadowMatrixReusesV1||refDiag.editorShadowMatrixReusesV1||
           reuseDiag.editorShadowMatrixWritesV1+reuseDiag.editorShadowMatrixReusesV1!=refDiag.editorShadowMatrixWritesV1||
           reuseDiag.sunShadowDraws!=refDiag.sunShadowDraws||reuseDiag.sunShadowSubmittedTriangles!=refDiag.sunShadowSubmittedTriangles)return 134;
        r.SetEditorShadowBindingReuseV1(true);
        for(auto h:copies)if(!scene.Remove(h))return 134;
        r.InvalidateSunShadowCacheV1();if(!capture(restored)||restored!=original||tightDepth(r.LastEditorDepthFrameV1())!=depthBaseline)return 134;
        std::cout<<"EDITOR_SHADOW_BINDINGS PASS exact pixels="<<reference.size()<<" matrix writes "<<refDiag.editorShadowMatrixWritesV1
                 <<" -> "<<reuseDiag.editorShadowMatrixWritesV1<<", buffer reuses="<<reuseDiag.editorShadowBufferReusesV1
                 <<" draws="<<reuseDiag.sunShadowDraws<<" triangles="<<reuseDiag.sunShadowSubmittedTriangles<<"\n";
        // Capture can be disabled without changing rendering or retaining a
        // stale frame. The old published snapshot retains its valid pixels.
        r.SetEditorDepthCaptureV1(false);
        if(!capture(restored)||restored!=original||r.LastEditorDepthFrameV1().pixels||tightDepth(initialDepth)!=depthBaseline)return 132;
        r.SetEditorDepthCaptureV1(true);
        if(!capture(restored)||restored!=original||tightDepth(r.LastEditorDepthFrameV1())!=depthBaseline)return 132;
        std::cout<<"EDITOR_LIGHT_SYNC baseline complete, native scene depth valid before weather/tone map\n";
        auto transform=caster.world;transform.at(3,0)=1.25f;
        if(!scene.UpdateTransform(id,transform)||!capture(moved)||moved==original||!r.Diagnostics().sunClipmapPagesDrawn)return 124;
        if(tightDepth(r.LastEditorDepthFrameV1())==depthBaseline)return 132;
        r.InvalidateSunShadowCacheV1();
        if(!capture(cold)||cold!=moved)return 125;
        if(!scene.UpdateTransform(id,caster.world)||!capture(restored)||restored!=original)return 126;
        if(tightDepth(r.LastEditorDepthFrameV1())!=depthBaseline)return 132;
        std::cout<<"EDITOR_LIGHT_SYNC moved and cold-rebuilt sun shadows match\n";
        // A native non-caster is intentionally excluded from the compact
        // directional plan. The exact same geometry must cast the same
        // shadow regardless of that glass object's position in Scene order.
        // Put it behind the camera so it contributes no surface pixels.
        auto glassMaterial=std::make_shared<horizon::MaterialAssetV1>(
            *ProjectHorizonGame::Material({.5f,.7f,.8f,.3f},0.f,.2f));
        glassMaterial->alphaMode=horizon::AlphaModeV1::Blend;
        glassMaterial->doubleSided=true;glassMaterial->nativeThinGlassV1=true;
        if(!horizon::ValidateMaterialAssetV1(*glassMaterial))return 151;
        MeshInstance glass{ProjectHorizonGame::BoxMesh(glassMaterial)};
        glass.world.at(3,0)=20.f;glass.world.at(3,1)=1.f;glass.world.at(3,2)=20.f;
        Scene glassAfter,glassBefore;
        auto sameEnvironment=[&](Scene& target){
            return target.SetAtmosphereV1(scene.AtmosphereV1())&&target.SetLightingV1(scene.LightingV1())&&
                target.SetLocalLightsV1(scene.LocalLightsV1());
        };
        if(!sameEnvironment(glassAfter)||!sameEnvironment(glassBefore)||!glassAfter.Add(ground))return 151;
        const auto afterCaster=glassAfter.Add(caster);
        if(!afterCaster||!glassAfter.Add(glass)||!glassBefore.Add(ground)||!glassBefore.Add(glass))return 151;
        const auto beforeCaster=glassBefore.Add(caster);
        if(!beforeCaster||afterCaster.index==beforeCaster.index)return 151;
        auto captureShadowFixture=[&](const Scene& fixture,std::vector<std::uint8_t>& color,std::vector<float>& depth){
            if(!r.Render(fixture)||!r.LastVerificationFramePixels(color)){std::cerr<<r.LastError()<<'\n';return false;}
            depth=tightDepth(r.LastEditorDepthFrameV1());
            return color.size()==321u*181u*4u&&depth.size()==321u*181u;
        };
        std::vector<std::uint8_t> glassAfterPixels,glassBeforePixels,glassMovedAfter,glassMovedBefore,glassCold;
        std::vector<float> glassAfterDepth,glassBeforeDepth,glassMovedAfterDepth,glassMovedBeforeDepth,glassColdDepth;
        if(!captureShadowFixture(glassAfter,glassAfterPixels,glassAfterDepth)||glassAfterPixels!=original||
            glassAfterDepth!=depthBaseline)return 152; // off-camera glass really is invisible
        if(!captureShadowFixture(glassBefore,glassBeforePixels,glassBeforeDepth)||glassBeforeDepth!=glassAfterDepth)return 153;
        if(glassBeforePixels!=glassAfterPixels){
            std::size_t changed=0;for(std::size_t n=0;n<glassBeforeDepth.size();++n)
                if(!std::equal(glassBeforePixels.begin()+4*n,glassBeforePixels.begin()+4*n+3,glassAfterPixels.begin()+4*n))++changed;
            std::cerr<<"EDITOR_SHADOW_CASTER_IDENTITY FAIL same opaque depth, order-dependent color pixels="<<changed<<"\n";
            return 154;
        }
        // Warm movement in the glass-before scene, then a cold shadow rebuild;
        // compare both to the same moved opaque geometry with glass last.
        if(!glassBefore.UpdateTransform(beforeCaster,transform)||
            !captureShadowFixture(glassBefore,glassMovedBefore,glassMovedBeforeDepth)||
            glassMovedBefore==glassBeforePixels)return 155;
        r.InvalidateSunShadowCacheV1();
        if(!captureShadowFixture(glassBefore,glassCold,glassColdDepth)||glassCold!=glassMovedBefore||
            glassColdDepth!=glassMovedBeforeDepth)return 155;
        if(!glassAfter.UpdateTransform(afterCaster,transform)||
            !captureShadowFixture(glassAfter,glassMovedAfter,glassMovedAfterDepth)||
            glassMovedAfter!=glassMovedBefore||glassMovedAfterDepth!=glassMovedBeforeDepth)return 156;
        // Unchanged visible surface depth excludes the moved box itself.
        // Count actual changed RGB on retained ground/receiver pixels.
        std::size_t receiverChanges=0;
        for(std::size_t n=0;n<glassAfterDepth.size();++n)
            if(std::isfinite(glassAfterDepth[n])&&glassAfterDepth[n]<.99999f&&
                glassAfterDepth[n]==glassMovedAfterDepth[n]&&
                !std::equal(glassAfterPixels.begin()+4*n,glassAfterPixels.begin()+4*n+3,glassMovedAfter.begin()+4*n))
                ++receiverChanges;
        if(receiverChanges<8){std::cerr<<"No measurable moved shadow on stable receiver depth: "<<receiverChanges<<'\n';return 157;}
        if(!glassBefore.UpdateTransform(beforeCaster,caster.world)||
            !captureShadowFixture(glassBefore,glassCold,glassColdDepth)||glassCold!=glassBeforePixels||glassColdDepth!=glassBeforeDepth||
            !capture(restored)||restored!=original||tightDepth(r.LastEditorDepthFrameV1())!=depthBaseline)return 158;
        // A tag filter can leave only non-casting glass. This is a valid
        // empty directional caster plan, not a render failure.
        Scene glassOnly;
        if(!sameEnvironment(glassOnly)||!glassOnly.Add(glass)||!captureShadowFixture(glassOnly,glassCold,glassColdDepth)||
           r.Diagnostics().sunShadowDraws!=0||!capture(restored)||restored!=original)return 159;
        std::cout<<"EDITOR_SHADOW_CASTER_IDENTITY PASS order-independent shadow RGBA bytes="<<glassBeforePixels.size()
            <<" moved/cold/restored exact, stable receiver RGB changes="<<receiverChanges<<"\n";
        // Native Horizon visibility must also update directional caster
        // submissions and local lighting. All-hidden is a valid scene, not
        // an error, and restoring cannot change any authored revision.
        const auto visibilityRevision=scene.Revision();
        std::vector<std::uint8_t> casterHidden,allHidden;
        if(!r.SetEditorHiddenEntitiesV1(scene,std::span{&id,1})||!capture(casterHidden)||
           casterHidden==original||scene.Revision()!=visibilityRevision)return 160;
        auto casterHiddenDepth=tightDepth(r.LastEditorDepthFrameV1());if(casterHiddenDepth.size()!=depthBaseline.size())return 160;
        std::size_t receiverChanged=0;
        for(std::size_t n=0;n<depthBaseline.size();++n)
            if(depthBaseline[n]<.99999f&&depthBaseline[n]==casterHiddenDepth[n]&&
               !std::equal(original.begin()+4*n,original.begin()+4*n+3,casterHidden.begin()+4*n))++receiverChanged;
        if(receiverChanged<8)return 161;
        const std::array<EntityHandle,2> all{groundId,id};
        if(!r.SetEditorHiddenEntitiesV1(scene,all)||!capture(allHidden)||r.Diagnostics().sunShadowDraws!=0||
           scene.Revision()!=visibilityRevision)return 162;
        const auto emptyDepth=tightDepth(r.LastEditorDepthFrameV1());
        if(emptyDepth.size()!=depthBaseline.size()||
           std::any_of(emptyDepth.begin(),emptyDepth.end(),[](float v){return !std::isfinite(v)||v<.99999f;}))return 162;
        if(!r.SetEditorHiddenEntitiesV1(scene,{})||!capture(restored)||restored!=original||
           tightDepth(r.LastEditorDepthFrameV1())!=depthBaseline||scene.Revision()!=visibilityRevision)return 163;
        std::cout<<"EDITOR_NATIVE_VISIBILITY_PROBE PASS no Scene mutation, hidden caster changes "<<receiverChanged
            <<" receiver pixels, all-hidden zero shadow draws, exact restore "<<restored.size()<<" bytes\n";
        auto bright=light;bright.intensityCandela*=4;
        if(!scene.SetLocalLightsV1(std::span{&bright,1})||!capture(lit)||lit==original||
           !scene.SetLocalLightsV1(std::span{&light,1})||!capture(restored)||restored!=original)return 127;
        std::cout<<"EDITOR_LIGHT_SYNC local light edit and restore match\n";
        // Use a controlled nonzero cloud delta across every cubemap face.
        // The real sky has clear directions where cloud contrast legitimately
        // changes no visible pixel; this atlas makes the oracle unambiguous.
        r.SetView(math::LookAtRH({3,2.5f,5},{0,4.f,0},{0,1,0}));
        if(!capture(original))return 128;
        auto atlas=std::make_shared<horizon::MaterialImageRgba8V1>();
        atlas->width=3072;atlas->height=4096;atlas->encoding=horizon::ColorEncodingV1::Linear;
        atlas->rgba.resize(std::size_t(atlas->width)*atlas->height*4);
        for(std::size_t i=0;i<atlas->rgba.size();i+=4){
            const bool cloud=i>=atlas->rgba.size()/2;
            atlas->rgba[i]=cloud?180:45;atlas->rgba[i+1]=cloud?160:75;atlas->rgba[i+2]=cloud?140:105;atlas->rgba[i+3]=255;
        }
        horizon::BakedSkyLayerV1 initialSky;initialSky.enabled=true;initialSky.atlas=atlas;initialSky.windRadiansPerSecond=0;
        if(!scene.SetBakedSkyLayerV1(initialSky)||!capture(baked)||baked==original)return 128;
        const auto originalSky=scene.BakedSkyLayerV1();auto next=originalSky;
        next.cloudContrast=.25f;
        const auto rev=scene.BakedSkyRevisionV1();
        if(!scene.SetBakedSkyLayerV1(next)||scene.BakedSkyRevisionV1()!=rev+1||!capture(edited)||edited==baked)return 129;
        if(!scene.SetBakedSkyLayerV1(originalSky)||!capture(restored)||restored!=baked)return 130;
        next=originalSky;next.enabled=false;
        if(!scene.SetBakedSkyLayerV1(next)||!capture(restored)||restored!=original)return 131;
        std::cout<<"EDITOR_LIGHT_SYNC PASS WARP transform shadow warm/cold byte-exact, local-light change/restore, baked-sky edit/restore/toggle pixels="<<restored.size()<<"\n";
        return 0;
    }
    // Optional real-scene hidden-window capture, not part of the CPU CTest.
    static int Capture() {
        ProjectHorizonGame game;Scene scene;std::string error;
        if(!game.Load(scene,fs::current_path(),error)){std::cerr<<error;return 20;}
        auto hwnd=rhi_test::CreateHiddenWindow(L"Project Horizon contact qualification");
        if(!hwnd)return 21;
        struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
        Renderer r;r.SetGpuHint("nvidia");r.SetVsync(false);r.SetVerificationReadbackEnabled(true);
        auto options=game.RendererOptions();options.verifyLinearHdr=true;options.verifyWeatherHdr=true;
        const char* bias=std::getenv("BLACK_HORIZON_CONTACT_BIAS");
        if(bias)options.nativeShadowReceiverBiasV1=std::stof(bias);
        const bool cold=std::getenv("BLACK_HORIZON_CONTACT_COLD")!=nullptr;
        const std::string suffix=(bias?std::string("_bias")+bias:"")+(cold?std::string("_cold"):"");
        std::cout<<"receiver bias="<<options.nativeShadowReceiverBiasV1<<"\n";
        if(!r.Initialize(hwnd,960,540,rhi::Api::Vulkan,options)){std::cerr<<r.LastError();return 22;}
        if(game.HasLights()&&!r.SetLocalLightPolicyV1(LocalLightPolicyV1::Clustered))return 23;
        const auto p=game.position_;
        r.SetProjection(math::PerspectiveFovRH(55.f*.01745329252f,960.f/540.f,.12f,100000.f));
        r.SetView(math::LookAtRH({p.x-3.8f,p.y+2.1f,p.z+3.1f},{p.x,p.y+.85f,p.z},{0,1,0}));
        auto capture=[&](const char* name){
            std::vector<std::uint8_t> rgba;
            if(!r.Render(scene)||!r.LastVerificationFramePixels(rgba)||rgba.size()!=960*540*4){std::cerr<<r.LastError();return false;}
            const auto diag=r.Diagnostics();
            std::cout<<name<<" pages="<<diag.sunClipmapPagesDrawn<<" triangles="<<diag.sunShadowSubmittedTriangles<<"\n";
            auto path=fs::path("artifacts/project-horizon/captures")/(std::string(name)+suffix);
            std::ofstream out(path,std::ios::binary);
            out.write(reinterpret_cast<const char*>(rgba.data()),static_cast<std::streamsize>(rgba.size()));
            return bool(out);
        };
        if(!cold&&!capture("dec08_batch3_contact_empty"))return 24;
        if(!game.CreatePlayer(scene)||!CheckPose(game,scene,"real terrain spawn"))return 25;
        if(!capture("dec08_batch3_contact_player"))return 26;
        return 0;
    }
    static bool NumericSceneValidation() {
        const std::array<float,11> good{2.2f,34.31f,-.2f,7.5f,33.8f,1.f,70.f,.12f,105.f,28.f,20.f};
        if(!horizon_assets::ValidSceneHeader(good))return false;
        for(std::size_t n=0;n<good.size();++n) {
            for(float invalid:{std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity()}) {
                auto header=good;header[n]=invalid;
                if(horizon_assets::ValidSceneHeader(header))return false;
            }
        }
        for(const auto& [index,value]:std::array<std::pair<std::size_t,float>,7>{
            {{6u,0.f},{6u,180.f},{7u,0.f},{7u,-1.f},{9u,91.f},{9u,-91.f},{10u,-1.f}}}) {
            auto header=good;header[index]=value;
            if(horizon_assets::ValidSceneHeader(header))return false;
        }
        ProjectHorizonGame::TerrainSampler sampler;
        ProjectHorizonGame::Item item;
        auto plane=Surface(-5.f,5.f,0.f,3.f);
        float y=0;
        if(!sampler.Build(plane,item)||!sampler.Sample(0,0,y)||y!=3.f)return false;
        constexpr float huge=(std::numeric_limits<float>::max)();
        const float nan=std::numeric_limits<float>::quiet_NaN();
        y=123.f;
        if(sampler.Sample(huge,0,y)||sampler.Sample(0,-huge,y)||sampler.Sample(nan,0,y)||y!=123.f)return false;
        auto oversized=plane;oversized.vertices[0].position[0]=-huge;oversized.vertices[1].position[0]=huge;
        if(sampler.Build(oversized,item)||sampler.Sample(0,0,y)||y!=123.f)return false;
        auto nonfinite=plane;nonfinite.vertices[0].position[1]=nan;
        if(sampler.Build(nonfinite,item))return false;
        auto longStrip=Surface(0.f,2000000.f,0.f,3.f);
        if(!sampler.Build(longStrip,item)||sampler.cells_.size()>600000||
           !sampler.Sample(1000000.f,0,y)||std::abs(y-3.f)>1e-5f)return false;
        if(!sampler.Build(plane,item)||!sampler.Sample(0,0,y)||y!=3.f)return false;
        std::cout<<"HORIZON_NUMERIC_VALIDATION PASS 11 fields, 29 invalid header cases, bounded terrain and sampling\n";
        return true;
    }
    static bool PreviewPolicyValidation() {
        namespace fs=std::filesystem;
        const auto root=fs::absolute(fs::path("runtime-test-root"));
        const auto exeDir=root/"build"/"Release";
        unsigned visits=0;
        if(app::FindRuntimeAncestor(exeDir,[&](const auto& candidate){++visits;return candidate==root;})!=root||visits!=3)return false;
        visits=0;
        if(!app::FindRuntimeAncestor(fs::path("relative"),[&](const auto&){++visits;return true;}).empty()||visits)return false;
        auto deep=root;for(unsigned i=0;i<9;++i)deep/="sub";
        visits=0;if(!app::FindRuntimeAncestor(deep,[&](const auto& candidate){++visits;return candidate==root;}).empty()||visits!=8)return false;
        if(!app::ResolveRuntimeHorizonRoot({},L"relative").root.empty()||
           app::ResolveRuntimeHorizonRoot({},root.wstring()).root!=root||
           !app::ResolveRuntimeSkinAsset({}).empty())return false;
        std::cout<<"RUNTIME_ROOT_POLICY PASS bounded executable-relative search, explicit absolute override, no relative fallback\n";
        for(const auto scalar:{std::string("\xc2\xa2"),std::string("\xe2\x82\xac"),std::string("\xf0\x9f\x8c\x8d")}){
            for(std::size_t inside=1;inside<scalar.size();++inside){
                const auto prefix=16384-inside;
                const auto text=std::string(prefix,'x')+scalar+"z";
                if(app::Utf8PrefixLength(text,16384)!=prefix)return false;
            }
            const auto text=std::string(16384-scalar.size(),'x')+scalar+"z";
            if(app::Utf8PrefixLength(text,16384)!=16384||
               app::Utf8PrefixLength(scalar,0)!=0||
               app::Utf8PrefixLength(scalar,100)!=scalar.size())return false;
        }
        std::cout<<"UTF8_DIAGNOSTIC PASS 2/3/4 byte boundary cases\n";
        std::uint64_t value=123;
        for(auto raw:{L"",L"-1",L"+1",L"1x",L" 1",L"1 ",L"4294967296",L"18446744073709551616"})
            if(app::ParseBoundedUnsigned(raw,UINT32_MAX,value)||value!=123)return false;
        if(!app::ParseBoundedUnsigned(L"4294967295",UINT32_MAX,value)||value!=UINT32_MAX||
           !app::ParseBoundedUnsigned(L"00032",32,value)||value!=32||
           app::ParseBoundedUnsigned(L"33",32,value)||value!=32||
           !app::ParseBoundedUnsigned(L"0",0,value)||value!=0||
           app::ParseBoundedUnsigned(L"1",0,value)||value!=0)return false;
        app::PreviewTitleCadence caption;
        using namespace std::chrono;
        const auto start=app::PreviewTitleCadence::Clock::time_point{};
        unsigned updates=0;
        for(int ms=0;ms<1000;++ms)updates+=caption.Due(start+milliseconds(ms));
        if(updates!=4||!caption.Due(start+seconds(20))||caption.Due(start+seconds(20)))return false;
        if(app::PreviewFrameWaitMs(start,start)!=8||
           app::PreviewFrameWaitMs(start,start+milliseconds(3))!=5||
           app::PreviewFrameWaitMs(start,start+milliseconds(8))!=0||
           app::PreviewFrameWaitMs(start,start+milliseconds(17))!=0)return false;
        std::cout<<"PREVIEW_POLICY PASS bounded numeric fields, 4 caption updates/1000 ticks, no extra wait for paced frame\n";
        return true;
    }
    static int Run() {
        if(!NumericSceneValidation())return 164;
        if(!PreviewPolicyValidation())return 165;
        if(black::ParseEnvFlag("1")!=true||black::ParseEnvFlag("0")!=false||
           black::ParseEnvFlag("yes")||black::ParseEnvFloat("nan",0,10)||
           black::ParseEnvFloat("3junk",0,10)||black::ParseEnvFloat("11",0,10)||
           black::ParseEnvFloat("4.25",0,10)!=4.25f)return 52;
        app::InputState input;
        using app::Action;
        if(input.Handle('W',true)||input.Down(Action::Forward))return 41;
        input.Focus(true);
        if(!input.Handle('W',true)||!input.Down(Action::Forward))return 42;
        input.Focus(false);
        if(input.Down(Action::Forward)||input.Handle('W',true))return 43;
        input.Focus(true);
        if(input.Down(Action::Forward))return 44;
        input.Handle('W',true);input.Compose(true);
        if(input.Down(Action::Forward)||input.Handle('W',true))return 45;
        input.Compose(false);
        if(input.Down(Action::Forward))return 46;
        if(!input.Configure("forward=UP;look_up=W")||input.Configure("forward=R")||
           input.Configure("forward=LEFT"))return 47;
        if(!input.Handle(0x26,true)||!input.Down(Action::Forward)||input.Down(Action::LookUp))return 48;
        input.Handle(0x26,false);
        if(input.Any())return 49;
        input.Pad({true,9000,10000,-10000,10000,true,false,true});
        if(!input.Down(Action::Forward)||!input.Down(Action::Right)||!input.Down(Action::LookUp)||
           !input.Down(Action::LookLeft)||!input.Down(Action::Rise)||!input.Down(Action::Sprint))return 50;
        input.Pad({});
        if(input.Any())return 51;
        std::cout<<"Message-owned remapped input, focus/IME release and gamepad mapping checks passed\n";
        const auto args=app::ParseArguments(L"  --verify-horizon-assets --no-dialog  \t");
        if(!args.valid||!args.verifyHorizon||!args.noDialogs||app::ParseArguments(L"--typo").valid||
           !app::ParseArguments(L"--verify-render-retry ").verifyRenderRetry)return 39;
        if(app::MouseY((std::numeric_limits<int>::min)(),true)!=(std::numeric_limits<int>::max)()||
           app::MouseY(25,true)!=-25||app::MouseY(-25,false)!=-25)return 40;
        using app::SelectBackend;
        if(!SelectBackend(L"",true).valid||SelectBackend(L"",true).api!=rhi::Api::Vulkan||
           SelectBackend(L"",false).api!=rhi::Api::Direct3D||
           SelectBackend(L"D3D11",true).generation.major!=11||
           SelectBackend(L"d3d9",false).generation.major!=9||
           SelectBackend(L"opengl",true).api!=rhi::Api::OpenGL||
           !SelectBackend(L"direct3d",false).valid||
           SelectBackend(L"vuklan",false).valid)return 32;
        app::RenderRetry retry;
        const auto now=app::RenderRetry::Clock::now();
        if(!retry.Ready(now))return 33;
        retry.Failure(now);
        if(retry.Ready(now)||retry.WaitMs(now,1000)!=250||
           !retry.Ready(now+std::chrono::milliseconds(250)))return 34;
        retry.Failure(now+std::chrono::milliseconds(250));
        if(retry.Ready(now+std::chrono::milliseconds(749))||
           !retry.Ready(now+std::chrono::milliseconds(750)))return 35;
        retry.Failure(now+std::chrono::milliseconds(750));
        if(!retry.Exhausted()||retry.Ready(now+std::chrono::seconds(2)))return 36;
        retry.Reset();
        if(retry.Failures()||!retry.Ready(now))return 37;
        // A simulated screen lock lasting 20 seconds must not exhaust the
        // ordinary three-frame retry budget, nor poll faster than 250 ms.
        for(unsigned i=0;i<80;++i) {
            const auto tick=now+std::chrono::milliseconds(i*250);
            if(retry.AwaitD3D9Recovery(tick)!=(i==0)||retry.Exhausted()||
               retry.Ready(tick)||retry.WaitMs(tick,1000)!=250||
               !retry.Ready(tick+std::chrono::milliseconds(250)))return 90;
        }
        retry.Failure(now+std::chrono::seconds(20));
        if(retry.Failures()!=1||retry.Exhausted())return 91;
        retry.Reset();
        if(!retry.Ready(now))return 92;
        std::cout<<"D3D9 extended transient retry clock oracle passed\n";
        const auto path=app::BootLogPath(fs::path(L"C:/Users/Test/AppData/Local"),123);
        if(path.filename()!=L"project_horizon_boot-123.log"||
           path.parent_path().filename()!=L"Logs"||!app::BootLogPath(fs::path("relative"),123).empty())return 38;
        std::cout<<"Backend selection, bounded render retry and private boot log policy passed\n";
        // The editor model manipulates the same validated Scene as the
        // renderer, preserving shared immutable meshes and generation checks.
        Scene editable;
        auto editMesh=std::make_shared<MeshData>();
        editMesh->vertices={{{0,0,0},{1,0,0}},{{1,0,0},{1,0,0}},{{0,1,0},{1,0,0}}};
        editMesh->indices={0,1,2};
        editMesh->material=std::make_shared<horizon::MaterialAssetV1>();
        const auto ea=editable.Add({editMesh}),eb=editable.Add({editMesh});
        auto snapshot=app::ReadEntity(editable,ea);
        if(!ea||!eb||!snapshot)return 53;
        auto values=app::ReadEdit(*snapshot);values.translation[0]=1;
        if(app::ApplyEntityEdit(editable,*snapshot,values)!=app::EditorResult::Applied||
           editable.GetMesh(ea)!=editable.GetMesh(eb))return 54;
        if(app::ApplyEntityEdit(editable,*snapshot,values)!=app::EditorResult::Stale)return 55;
        snapshot=app::ReadEntity(editable,ea);values=app::ReadEdit(*snapshot);
        values.material.roughness=2;
        const auto revBefore=editable.Revision();
        if(app::ApplyEntityEdit(editable,*snapshot,values)!=app::EditorResult::Invalid||editable.Revision()!=revBefore)return 56;
        values.material.roughness=.7f;values.material.color[0]=.2f;
        if(app::ApplyEntityEdit(editable,*snapshot,values)!=app::EditorResult::Applied||
           editable.GetMesh(ea)==editable.GetMesh(eb)||editable.GetMesh(eb)->material->baseColorFactor[0]!=1.f)return 57;
        snapshot=app::ReadEntity(editable,ea);
        if(!editable.Remove(ea)||!editable.Add({editMesh})||
           app::ApplyEntityEdit(editable,*snapshot,app::ReadEdit(*snapshot))!=app::EditorResult::Stale)return 58;
        const auto priorSky=app::ReadSky(editable);
        auto skyEdit=priorSky;skyEdit.miePhase=2;
        if(app::ApplySkyEdit(editable,priorSky,skyEdit)!=app::EditorResult::Invalid||
           app::ReadSky(editable)!=priorSky)return 59;
        skyEdit.miePhase=.5f;skyEdit.groundY=3;skyEdit.atmosphereEnabled=true;
        if(app::ApplySkyEdit(editable,priorSky,skyEdit)!=app::EditorResult::Applied||
           app::ReadSky(editable)!=skyEdit||app::ApplySkyEdit(editable,priorSky,skyEdit)!=app::EditorResult::Stale)return 60;
        // Scene-wide editor undo/redo is transactional, bounded and refuses
        // to overwrite changes made by gameplay or another editor path.
        Scene historyScene;
        auto historyMesh=std::make_shared<MeshData>();
        historyMesh->vertices={{{0,0,0},{1,1,1}},{{1,0,0},{1,1,1}},{{0,1,0},{1,1,1}}};
        historyMesh->indices={0,1,2};
        historyMesh->material=std::make_shared<horizon::MaterialAssetV1>();
        const auto historyHandle=historyScene.Add({historyMesh});
        auto historyBefore=app::ReadEntity(historyScene,historyHandle);
        if(!historyBefore)return 61;
        auto historyValues=app::ReadEdit(*historyBefore);
        historyValues.translation[0]=2.f;
        if(app::ApplyEntityEdit(historyScene,*historyBefore,historyValues)!=app::EditorResult::Applied)return 62;
        auto historyAfter=app::ReadEntity(historyScene,historyHandle);
        app::EntityEditHistoryV1 history;
        if(!historyAfter||!history.Commit(*historyBefore,*historyAfter)||!history.CanUndo()||history.CanRedo())return 63;
        if(history.Undo(historyScene)!=app::EditorResult::Applied||history.CanUndo()||!history.CanRedo())return 64;
        math::Mat4 historyWorld{};
        if(!historyScene.GetTransform(historyHandle,historyWorld)||historyWorld.at(3,0)!=0.f||
           historyScene.GetMesh(historyHandle)!=historyMesh)return 65;
        if(history.Redo(historyScene)!=app::EditorResult::Applied||!historyScene.GetTransform(historyHandle,historyWorld)||
           historyWorld.at(3,0)!=2.f||!history.CanUndo()||history.CanRedo())return 66;
        historyBefore=app::ReadEntity(historyScene,historyHandle);
        historyValues=app::ReadEdit(*historyBefore);
        historyValues.material.color[0]=.25f;
        if(app::ApplyEntityEdit(historyScene,*historyBefore,historyValues)!=app::EditorResult::Applied)return 67;
        historyAfter=app::ReadEntity(historyScene,historyHandle);
        if(!historyAfter||!history.Commit(*historyBefore,*historyAfter)||
           historyScene.GetMesh(historyHandle)==historyMesh)return 68;
        const auto editedMesh=historyScene.GetMesh(historyHandle);
        if(history.Undo(historyScene)!=app::EditorResult::Applied||historyScene.GetMesh(historyHandle)!=historyMesh||
           history.Redo(historyScene)!=app::EditorResult::Applied||historyScene.GetMesh(historyHandle)!=editedMesh)return 69;
        if(history.Undo(historyScene)!=app::EditorResult::Applied)return 70;
        historyBefore=app::ReadEntity(historyScene,historyHandle);
        historyValues=app::ReadEdit(*historyBefore);
        historyValues.translation[1]=3.f;
        if(app::ApplyEntityEdit(historyScene,*historyBefore,historyValues)!=app::EditorResult::Applied)return 71;
        historyAfter=app::ReadEntity(historyScene,historyHandle);
        if(!historyAfter||!history.Commit(*historyBefore,*historyAfter)||history.CanRedo())return 72;
        if(historyScene.GetTransform(historyHandle,historyWorld)==false)return 73;
        historyWorld.at(3,2)=4.f;
        if(!historyScene.UpdateTransform(historyHandle,historyWorld)||
           history.Undo(historyScene)!=app::EditorResult::Stale||history.Size()!=0)return 74;
        std::cout<<"Editor scene transform/material/sky validation, owner isolation, stale handles and transactional undo/redo passed\n";
        ProjectHorizonGame game;Scene scene;
        ProjectHorizonGame::Item item{};
        if(!game.terrain_.Build(Surface(10,30,0,10),item)||
           !game.cliffTerrain_.Build(Surface(30,60,.2f,10),item))return 1;
        if(std::abs(game.GroundAt(20,0)-10)>.001f||
           std::abs(game.GroundAt(40,0)-12)>.001f)return 2;
        game.position_={20,10,0};game.grounded_=true;
        if(!game.CreatePlayer(scene))return 3;
        for(float yaw:{0.f,1.f,3.14159265f}) {
            game.playerYaw_=yaw;
            if(!CheckPose(game,scene,"flat idle"))return 4;
        }
        game.position_={40,12,0};
        for(float yaw:{0.f,1.f,3.14159265f}) {
            game.playerYaw_=yaw;
            if(!CheckPose(game,scene,"cliff slope idle"))return 5;
            game.moveBlend_=1;game.sprintBlend_=.5f;
            for(float phase:{0.f,.7f,1.57f,3.14f,4.71f})
                {game.walkPhase_=phase;if(!CheckPose(game,scene,"cliff locomotion"))return 6;}
            game.moveBlend_=game.sprintBlend_=0;
        }
        const float initial=game.position_.y;
        game.Update(scene,.016f,false,false,false,false,false,true,0);
        if(game.grounded_||game.position_.y<=initial)return 7;
        for(int i=0;i<120&&!game.grounded_;++i)
            game.Update(scene,.016f,false,false,false,false,false,false,0);
        if(!game.grounded_||std::abs(game.position_.y-initial)>.001f||
           !CheckPose(game,scene,"landing"))return 8;
        const math::Vec3 target{20,11.36f,0}, direction{1,0,0};
        if(std::abs(game.CameraDistance(target,direction)-4.35f)>.001f)return 9;
        game.obstacles_.push_back({22,23,-1,1,10,14,0,0,0,false});
        const float box=game.CameraDistance(target,direction);
        if(box<1.70f||box>1.79f)return 10;
        if(std::abs(game.CameraDistance(target,{-1,0,0})-4.35f)>.001f)return 11;
        game.obstacles_.clear();
        game.obstacles_.push_back({0,0,0,0,10,14,22,0,.4f,true});
        const float tree=game.CameraDistance(target,direction);
        if(tree<1.30f||tree>1.39f)return 12;
        game.obstacles_.clear();
        const float ground=game.CameraDistance(target,{0,-1,0});
        if(ground<1.13f||ground>1.15f)return 13;
        const auto limb=game.LimbMesh(game.Material({1,1,1,1},0,.5f),.4f,.12f,.08f,.01f);
        if(!limb||!ValidateMeshAttributeStreams(*limb))return 14;
        if(limb->normals[4*17][1]>=0||limb->normals[155][1]!=1.f||limb->normals[172][1]!=-1.f)return 15;
        ProjectHorizonGame cliff;Scene cliffScene;
        if(!cliff.terrain_.Build(Surface(10,30,0,10),item)||
           !cliff.cliffTerrain_.Build(Surface(30,60,0,20),item))return 16;
        cliff.position_={29.9f,10.15f,0};cliff.grounded_=false;cliff.verticalVelocity_=3.f;
        if(!cliff.CreatePlayer(cliffScene))return 17;
        cliff.Update(cliffScene,.05f,false,false,false,true,false,false,0);
        if(cliff.position_.x>=30||cliff.position_.y>=20||cliff.grounded_)return 18;
        // A genuine jump from above the ledge still crosses and lands on it.
        cliff.position_={29.9f,20.2f,0};cliff.verticalVelocity_=-1.f;cliff.grounded_=false;
        cliff.Update(cliffScene,.05f,false,false,false,true,false,false,0);
        if(cliff.position_.x<=30||cliff.position_.y<20)return 19;
        for(int i=0;i<120&&!cliff.grounded_;++i)
            cliff.Update(cliffScene,.016f,false,false,false,false,false,false,0);
        if(!cliff.grounded_||std::abs(cliff.position_.y-20)>.001f)return 31;
        std::cout<<"Airborne cliff blocked; cleared ledge crossed and landed\n";
        std::cout<<"Camera collision and limb normal checks passed\n";
        std::cout<<"Grounding checks passed\n";return 0;
    }
};
}
int main(int argc,char** argv){
    if(argc==2&&std::string(argv[1])=="--editor-light-sync")return black::ProjectHorizonGroundingTest::VerifyEditorLightingSync();
    if(argc==2&&std::string(argv[1])=="--editor-full-scene")return black::ProjectHorizonGroundingTest::VerifyFullEditorScene();
    if(argc==2&&std::string(argv[1])=="--editor-portable-full-scene")return black::ProjectHorizonGroundingTest::VerifyFullEditorScene(true);
    if(argc==2&&std::string(argv[1])=="--editor-scene")return black::ProjectHorizonGroundingTest::VerifyEditorScene();
    if(argc==3&&std::string(argv[1])=="--validate-assets") {
        std::size_t count=0,failed=0;
        for(const auto& entry:std::filesystem::directory_iterator(argv[2])) {
            if(!entry.is_regular_file()||entry.path().extension()!=".glb")continue;
            ++count;
            black::MeshData mesh;std::string error;
            if(!black::ImportGlbMeshV1(entry.path().wstring(),mesh,error)||!mesh.material||
               mesh.normals.size()!=mesh.vertices.size()||mesh.texcoords0.size()!=mesh.vertices.size()||
               !black::ValidateMeshAttributeStreams(mesh)){
                ++failed;std::cerr<<"FAIL "<<entry.path().filename().string()<<" "<<error<<"\n";
            } else std::cout<<"PASS "<<entry.path().filename().string()<<" "<<mesh.indices.size()/3<<" triangles\n";
        }
        std::cout<<"Asset import: "<<(count-failed)<<"/"<<count<<" passed\n";
        return count&&failed==0?0:30;
    }
    return argc==2&&std::string(argv[1])=="--capture"?black::ProjectHorizonGroundingTest::Capture():black::ProjectHorizonGroundingTest::Run();
}
