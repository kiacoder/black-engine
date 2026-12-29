// Standalone CPU regression for the real Scene editor viewport helper.
// No Win32 UI, renderer, GPU device or second scene-editing model.
#include "apps/engine/scene_editor_viewport_math.h"
#include "apps/engine/scene_editor_model.h"
#include "camera.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <memory>
#include <vector>

using namespace black;
using namespace black::editor::viewport;

namespace {
unsigned checks=0;
void Check(bool ok,const char* message) {
    ++checks;if(!ok){std::cerr<<"FAIL: "<<message<<'\n';std::exit(1);}
}
bool Near(double a,double b,double epsilon=1e-5) {return std::abs(a-b)<=epsilon;}
math::Mat4 Translate(float x,float y,float z) {
    auto m=math::Identity();m.at(3,0)=x;m.at(3,1)=y;m.at(3,2)=z;return m;
}
std::shared_ptr<MeshData> TriangleMesh() {
    auto mesh=std::make_shared<MeshData>();
    mesh->vertices={{{-1,-1,0},{1,0,0}},{{1,-1,0},{0,1,0}},{{0,1,0},{0,0,1}}};
    mesh->indices={0,1,2};return mesh;
}
SceneEntity Entity(std::uint32_t slot,std::uint32_t generation,const std::shared_ptr<const MeshData>& mesh,math::Mat4 world) {
    return {{slot,generation},{mesh,world}};
}
Ray RayAt(const math::Mat4& view,const math::Mat4& projection,Viewport vp,Point3 point) {
    const auto pixel=ProjectWorld(view,projection,vp,point);
    Check(pixel.has_value(),"project visible point");
    const auto ray=BuildViewportRay(view,projection,vp,pixel->pixel);
    Check(ray.has_value(),"unproject viewport pixel");
    return *ray;
}
void CheckOnRay(const Ray& r,Point3 p) {
    const double x=p.x-r.origin.x,y=p.y-r.origin.y,z=p.z-r.origin.z;
    const double t=x*r.direction.x+y*r.direction.y+z*r.direction.z;
    Check(t>=0&&t<=r.length,"point is in near/far segment");
    Check(std::hypot(x-t*r.direction.x,y-t*r.direction.y,z-t*r.direction.z)<1e-5,
          "project/unproject world round-trip");
}
}
int main() {
    Camera camera{};camera.position={0,0,4};
    const auto view=camera.View();const auto projection=math::PerspectiveFovRH(1.05f,800.f/600.f,.1f,1000.f);
    const Viewport viewport{23,41,800,600};
    const Pixel center{423,341};
    const auto ray=BuildViewportRay(view,projection,viewport,center);
    Check(ray.has_value(),"center ray");
    Check(Near(ray->origin.x,0)&&Near(ray->origin.y,0)&&Near(ray->origin.z,3.9),"origin at near clip");
    Check(Near(ray->direction.x,0)&&Near(ray->direction.y,0)&&Near(ray->direction.z,-1),"right-handed center ray");
    CheckOnRay(*ray,{0,0,0});
    Check(!BuildViewportRay(view,projection,viewport,{822.999+1,341}),"exclude viewport right edge");
    Check(!BuildViewportRay(view,projection,{0,0,0,600},center),"zero viewport");
    Check(!BuildViewportRay(view,math::Mat4{},viewport,center),"singular projection");
    Check(!BuildViewportRay(view,projection,viewport,{std::numeric_limits<double>::quiet_NaN(),0}),"invalid cursor");
    Check(!ProjectWorld(view,projection,viewport,{0,0,5}),"reject point behind eye");
    Check(!ProjectWorld(view,projection,viewport,{0,0,-2000}),"reject point beyond far plane");
    const auto off=RayAt(view,projection,viewport,{.9,.9,0});
    CheckOnRay(off,{.9,.9,0});
    camera.position={3,2,7};camera.yaw=.31f;camera.pitch=-.22f;
    const auto tiltedView=camera.View();
    const auto forward=camera.Forward();
    const Point3 target{3+forward.x*20+.1,2+forward.y*20+.2,7+forward.z*20+.3};
    CheckOnRay(RayAt(tiltedView,projection,viewport,target),target);
    // Canonical viewport mapping uses the same top-left screen point for all
    // renderer APIs; Vulkan clip reflection is not fed into this helper.
    CheckOnRay(RayAt(view,projection,{100,100,800,600},{-.5,.2,0}),{-.5,.2,0});

    auto mesh=TriangleMesh();
    PickBoundsCache cache;
    std::vector<SceneEntity> entities{Entity(9,1,mesh,Translate(0,0,-1)),Entity(3,4,mesh,Translate(0,0,1))};
    auto pick=PickEntities(entities,*ray,cache);
    Check(pick.status==PickStatus::Hit&&pick.hit&&pick.hit->entity==EntityHandle{3,4},"nearest geometry not list order");
    Check(pick.hit->triangle==0&&Near(pick.hit->world.z,1)&&Near(pick.hit->distance,2.9),"exact triangle point and distance");
    Check(pick.stats.vertices==3&&pick.stats.cacheHits==1,"shared immutable CPU owner bounds reused");
    auto second=PickEntities(entities,*ray,cache);
    Check(second.hit&&second.stats.vertices==0&&second.stats.cacheHits==2,"persistent cache across clicks");
    std::swap(entities[0],entities[1]);second=PickEntities(entities,*ray,cache);
    Check(second.hit&&second.hit->entity==EntityHandle{3,4},"nearest independent of enumeration");
    entities={Entity(9,1,mesh,Translate(0,0,0)),Entity(3,4,mesh,Translate(0,0,0))};
    pick=PickEntities(entities,*ray,cache);
    Check(pick.hit&&pick.hit->entity==EntityHandle{3,4},"deterministic equal-depth tie");
    entities={Entity(9,1,mesh,Translate(0,0,0))};
    Check(PickEntities(entities,off,cache).status==PickStatus::Miss,"AABB false positive is not selected");
    auto mirrored=Translate(0,0,0);mirrored.at(0,0)=-2;mirrored.at(1,1)=.5f;mirrored.at(2,2)=0;
    entities={Entity(8,1,mesh,mirrored)};
    Check(PickEntities(entities,*ray,cache).status==PickStatus::Hit,"mirrored, nonuniform singular affine triangle");
    entities={Entity(1,1,mesh,Translate(0,0,5)),Entity(2,1,mesh,Translate(0,0,-2000))};
    pick=PickEntities(entities,*ray,cache);
    Check(pick.status==PickStatus::Miss&&pick.stats.boundsRejected==2,"near/far clipping and bounds rejection");
    auto twins=TriangleMesh();twins->indices={0,1,2,0,1,2};
    entities={Entity(1,1,twins,Translate(0,0,0))};
    Check(PickEntities(entities,*ray,cache,{10,100,1}).status==PickStatus::Incomplete,"budget never returns partial authoritative hit");
    auto bad=TriangleMesh();bad->indices[2]=99;entities={Entity(1,1,bad,Translate(0,0,0))};
    Check(PickEntities(entities,*ray,cache).status==PickStatus::Incomplete,"bad index refused");
    auto skinned=TriangleMesh();skinned->jointIndices.resize(3);entities={Entity(1,1,skinned,Translate(0,0,0))};
    Check(PickEntities(entities,*ray,cache).status==PickStatus::Incomplete,"deformed meshes not falsely picked from bind pose");
    auto invalid=Translate(0,0,0);invalid.at(0,3)=1;entities={Entity(1,1,mesh,invalid)};
    Check(PickEntities(entities,*ray,cache).status==PickStatus::Incomplete,"projective world not misinterpreted as affine");
    cache.Clear();entities={Entity(1,1,mesh,Translate(0,0,0))};
    Check(PickEntities(entities,*ray,cache,{10,2,100}).status==PickStatus::Incomplete,"vertex budget bound");
    Check(PickEntities(entities,*ray,cache).status==PickStatus::Hit,"cache reusable after incomplete");
    const auto oldUse=mesh.use_count();(void)PickEntities(entities,*ray,cache);
    Check(mesh.use_count()==oldUse,"cache retains no strong mesh owner");
    {
        PickBudget reference;reference.buildTriangles=0;reference.triangles=1;
        auto farMesh=TriangleMesh();farMesh->indices.clear();
        for(unsigned i=0;i<1000;++i)farMesh->indices.insert(farMesh->indices.end(),{0,1,2});
        std::vector<SceneEntity> ordered{Entity(12,1,farMesh,Translate(0,0,-1)),Entity(13,1,mesh,Translate(0,0,1))};
        PickBoundsCache c;
        const auto nearest=PickEntities(ordered,*ray,c,reference);
        Check(nearest.hit&&nearest.hit->entity==EntityHandle{13,1}&&nearest.stats.triangles==1,"far mesh cannot exhaust nearer object's triangle budget");
    }
    {
        auto grid=std::make_shared<MeshData>();
        for(int y=-32;y<32;++y)for(int x=-32;x<32;++x){
            const auto v=static_cast<std::uint32_t>(grid->vertices.size());
            grid->vertices.push_back({{float(x),float(y),0},{1,1,1}});
            grid->vertices.push_back({{float(x+1),float(y),0},{1,1,1}});
            grid->vertices.push_back({{float(x+1),float(y+1),0},{1,1,1}});
            grid->vertices.push_back({{float(x),float(y+1),0},{1,1,1}});
            grid->indices.insert(grid->indices.end(),{v,v+1,v+2,v,v+2,v+3});
        }
        auto matrix=Translate(1,-2,0);matrix.at(0,0)=-1.3f;matrix.at(1,1)=.8f;matrix.at(0,1)=.1f;
        const std::array<SceneEntity,1> actual{Entity(91,4,grid,matrix)};
        PickBoundsCache fast,slow;PickBudget brute;brute.buildTriangles=0;
        PickBudget tight;tight.triangles=64;
        std::uint64_t fastTriangles=0,slowTriangles=0;
        for(int i=0;i<15;++i){
            const auto p=detail::Transform({double(i)-7.35,double(i%5)-2.27,0},matrix);
            const Ray rayAt{{p.x,p.y,5},{0,0,-1},10};
            const auto a=PickEntities(actual,rayAt,fast,tight),b=PickEntities(actual,rayAt,slow,brute);
            Check(a.hit&&b.hit&&a.hit->triangle==b.hit->triangle&&a.hit->distance==b.hit->distance,"accelerated mirrored/sheared world triangle matches reference");
            Check(a.stats.triangles<64&&b.stats.triangles==8192,"BVH avoids thousands of exact tests");
            if(i==0)Check(a.stats.buildTriangles==8192,"bounded lazy construction");
            else Check(a.stats.buildTriangles==0&&a.stats.treeHits==1,"cached tree reused without rebuild");
            fastTriangles+=a.stats.triangles;slowTriangles+=b.stats.triangles;
        }
        Check(fastTriangles*100<slowTriangles,"over 100x fewer exact triangle tests in grid fixture");
        Check(grid.use_count()==2,"BVH does not retain mesh ownership");
        std::cout<<"PICK_ACCELERATION grid exact triangle tests "<<slowTriangles<<" -> "<<fastTriangles<<'\n';
    }
    {
        auto leaf=TriangleMesh();auto material=std::make_shared<horizon::MaterialAssetV1>();
        material->alphaMode=horizon::AlphaModeV1::Mask;material->alphaCutoff=.5f;
        material->wrapU=material->wrapV=horizon::TextureAddressV1::Clamp;
        material->baseColor.width=2;material->baseColor.height=2;
        material->baseColor.rgba={255,255,255,0,255,255,255,255,255,255,255,0,255,255,255,255};
        leaf->material=material;leaf->texcoords0.assign(3,MeshTexcoord{.25f,.25f});
        PickBoundsCache c;
        std::array<SceneEntity,2> layers{Entity(21,1,leaf,Translate(0,0,1)),Entity(22,1,mesh,Translate(0,0,0))};
        const auto geom=PickEntities(layers,*ray,c),visible=PickEntities(layers,*ray,c,{},PickCoverage::AuthoredCutout);
        Check(geom.hit&&geom.hit->entity.index==21&&visible.hit&&visible.hit->entity.index==22&&visible.stats.alphaRejected==1,"pick through transparent cutout to actual geometry");
        auto opaque=std::make_shared<MeshData>(*leaf);opaque->texcoords0.assign(3,MeshTexcoord{.75f,.25f});
        layers[0].instance.mesh=opaque;
        const auto solid=PickEntities(layers,*ray,c,{},PickCoverage::AuthoredCutout);
        Check(solid.hit&&solid.hit->entity.index==21,"visible texel selects foreground mesh");
        auto repeated=std::make_shared<MeshData>(*leaf);auto repeating=std::make_shared<horizon::MaterialAssetV1>(*material);
        repeating->wrapU=horizon::TextureAddressV1::Repeat;repeated->material=repeating;repeated->texcoords0.assign(3,MeshTexcoord{1.25f,.25f});
        layers[0].instance.mesh=repeated;
        Check(PickEntities(layers,*ray,c,{},PickCoverage::AuthoredCutout).hit->entity.index==22,"repeat addressing uses correct transparent texel");
        auto clamped=std::make_shared<MeshData>(*repeated);clamped->material=material;layers[0].instance.mesh=clamped;
        Check(PickEntities(layers,*ray,c,{},PickCoverage::AuthoredCutout).hit->entity.index==21,"clamp addressing picks solid edge texel");
        auto seam=std::make_shared<MeshData>(*leaf);seam->texcoords0.assign(3,MeshTexcoord{.5f,.25f});layers[0].instance.mesh=seam;
        Check(PickEntities(layers,*ray,c,{},PickCoverage::AuthoredCutout).hit->entity.index==21,"bilinear alpha equal to cutoff remains visible");
        const auto blend=std::make_shared<MeshData>(*leaf);auto blendMat=std::make_shared<horizon::MaterialAssetV1>(*material);
        blendMat->alphaMode=horizon::AlphaModeV1::Blend;blend->material=blendMat;layers[0].instance.mesh=blend;
        Check(PickEntities(layers,*ray,c,{},PickCoverage::AuthoredCutout).hit->entity.index==21,"blended glass remains selectable");
    }


    auto world=Translate(0,0,0);
    const auto xp=ProjectWorld(view,projection,viewport,{.6,0,0});
    const auto yp=ProjectWorld(view,projection,viewport,{0,.6,0});
    Check(xp&&yp,"axis endpoints project");
    const auto xhit=HitTestTranslationAxes(view,projection,viewport,xp->pixel,world,AxisSpace::World,1);
    const auto yhit=HitTestTranslationAxes(view,projection,viewport,yp->pixel,world,AxisSpace::World,1);
    Check(xhit&&xhit->axis==Axis::X&&yhit&&yhit->axis==Axis::Y,"nearest screen-space axis");
    Check(!HitTestTranslationAxes(view,projection,viewport,center,world,AxisSpace::World,1),"pivot does not spuriously select axis");
    // Local X rotated to +Y; preserve shear/scale/orientation in preview.
    world.at(0,0)=0;world.at(0,1)=2;world.at(1,0)=-3;world.at(1,1)=0;
    auto localX=AxisDirection(Axis::X,AxisSpace::Local,world);
    Check(localX&&Near(localX->x,0)&&Near(localX->y,1),"normalized local axis from real Mat4 basis");
    const auto start=RayAt(view,projection,viewport,{.3,0,0});
    const auto move=RayAt(view,projection,viewport,{1.17,0,0});
    const auto drag=BeginTranslationDrag(42,{7,9},world,{1,0,0},start);
    Check(drag.has_value(),"frozen world-axis drag");
    const auto unsnapped=PreviewTranslation(*drag,move);
    const auto snapped=PreviewTranslation(*drag,move,.25);
    Check(unsnapped&&Near(unsnapped->at(3,0),.87)&&snapped&&Near(snapped->at(3,0),.75),"no jump and relative positive snapping");
    const auto negative=PreviewTranslation(*drag,RayAt(view,projection,viewport,{-.23,0,0}),.25);
    Check(negative&&Near(negative->at(3,0),-.5),"relative negative snapping");
    const auto same=PreviewTranslation(*drag,start,.25);
    Check(same&&same->values==world.values,"same ray restores original bit-exactly");
    for(std::size_t i=0;i<16;++i)if(i!=12)Check(snapped->values[i]==world.values[i],"translation preserves non-edited transform components");
    Check(!PreviewTranslation(*drag,move,-1),"invalid snap refused");
    Check(!PreviewTranslation(*drag,move,0,.1),"maximum displacement refused");
    Check(!BeginTranslationDrag(42,{7,9},world,{0,0,1},*ray),"reject parallel axis drag");
    Check(!BeginTranslationDrag(0,{7,9},world,{1,0,0},start),"invalid scene identity refused");
    Check(OriginalStillCurrent(*drag,42,{7,9},world),"commit matches original real entity");
    Check(!OriginalStillCurrent(*drag,42,{7,10},world),"recycled entity rejected");
    Check(!OriginalStillCurrent(*drag,43,{7,9},world),"different scene rejected");
    Check(!OriginalStillCurrent(*drag,42,{7,9},*snapped),"external transform edit rejected");
    // Exercise the actual Scene methods, not a stand-in model: the renderer
    // sees the same entity, and the picker/preview never changes scene state.
    Scene realScene;
    const auto realNear=realScene.Add({mesh,Translate(0,0,1)});
    const auto realFar=realScene.Add({mesh,Translate(0,0,-1)});
    Check(realNear&&realFar&&realScene.Size()==2,"real Scene validated entity creation");
    const auto realRevision=realScene.Revision();
    const auto realHit=PickScene(realScene,*ray,cache);
    Check(realHit.hit&&realHit.hit->entity==realNear&&realScene.Revision()==realRevision,"real Scene picking is read-only");
    const auto realStart=RayAt(view,projection,viewport,{.3,0,1});
    auto realDrag=BeginTranslationDrag(realScene,realNear,{1,0,0},realStart);
    Check(realDrag&&CanCommitTranslation(realScene,*realDrag),"real Scene original entity and mesh identity");
    auto realPreview=PreviewTranslation(*realDrag,RayAt(view,projection,viewport,{1.0,0,1}),.25);
    Check(realPreview&&Near(realPreview->at(3,0),.75)&&realScene.Revision()==realRevision,"preview does not mutate real Scene");
    Check(realScene.UpdateTransform(realNear,*realPreview),"existing Scene owns transform edit");
    Check(!CanCommitTranslation(realScene,*realDrag),"real Scene external transform mutation rejected");
    Check(realScene.UpdateTransform(realNear,realDrag->original),"restore fixture original");
    const auto newOwner=TriangleMesh();
    Check(realScene.Update(realNear,{newOwner,realDrag->original}),"real Scene mesh replacement");
    Check(!CanCommitTranslation(realScene,*realDrag),"real Scene changed immutable mesh owner rejected");
    const auto newDrag=BeginTranslationDrag(realScene,realNear,{1,0,0},realStart);
    Check(newDrag&&CanCommitTranslation(realScene,*newDrag),"fresh drag after mesh replacement");
    Check(realScene.Remove(realNear),"remove original entity");
    const auto recycled=realScene.Add({newOwner,Translate(0,0,1)});
    Check(recycled&&recycled.index==realNear.index&&recycled.generation!=realNear.generation,"real slot reuse changes generation");
    Check(!CanCommitTranslation(realScene,*newDrag),"reject recycled real Scene entity");
    Scene otherScene;const auto otherEntity=otherScene.Add({mesh,Translate(0,0,1)});
    Check(otherEntity&&!CanCommitTranslation(otherScene,*newDrag),"reject different real Scene lifetime");
    // Deliberately use the existing editor model and bounded edit history for
    // the final translation: no extra edit/history class in this helper.
    Scene editorScene;const auto editHandle=editorScene.Add({mesh,Translate(0,0,1)});
    const auto before=black::app::ReadEntity(editorScene,editHandle);
    const auto editorDrag=BeginTranslationDrag(editorScene,editHandle,{1,0,0},realStart);
    Check(before&&editorDrag&&CanCommitTranslation(editorScene,*editorDrag),"real inspector read and viewport drag share entity");
    const auto candidate=PreviewTranslation(*editorDrag,RayAt(view,projection,viewport,{1.0,0,1}),.25);
    Check(candidate.has_value(),"candidate for existing inspector transaction");
    auto edit=black::app::ReadEdit(*before);
    for(int i=0;i<3;++i)edit.translation[static_cast<std::size_t>(i)]=candidate->at(3,i);
    black::app::EntityEditHistoryV1 history;
    Check(black::app::ApplyEntityEdit(editorScene,*before,edit)==black::app::EditorResult::Applied,"existing ApplyEntityEdit commits drag");
    const auto after=black::app::ReadEntity(editorScene,editHandle);
    Check(after&&after->world.values==candidate->values&&black::app::SameOwner(before->mesh,after->mesh),
          "committed actual Mat4 without cloning mesh");
    Check(history.Commit(*before,*after)&&history.Size()==1,"existing history stores one drag transaction");
    Check(history.Undo(editorScene)==black::app::EditorResult::Applied,"existing undo restores drag");
    math::Mat4 current{};Check(editorScene.GetTransform(editHandle,current)&&current.values==before->world.values,
          "actual undo matrix matches original");
    Check(history.Redo(editorScene)==black::app::EditorResult::Applied,"existing redo restores drag");
    Check(editorScene.GetTransform(editHandle,current)&&current.values==candidate->values,
          "actual redo matrix matches preview");
    Check(black::app::SameOwner(editorScene.GetMesh(editHandle),mesh),"undo/redo preserves immutable shared geometry");
    std::cout<<"PASS: "<<checks<<" viewport ray, exact static picking, budget/cache, projected axes, snapping and stale-edit checks\n";
}
