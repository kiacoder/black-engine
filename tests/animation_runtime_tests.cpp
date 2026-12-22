#include "animation_runtime.h"
#include "gltf_skin_import.h"
#include "skin_deform.h"
#include <filesystem>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>
using namespace black;

namespace {
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
bool near(double a,double b,double tolerance=1e-5){return std::abs(a-b)<=tolerance;}
math::Mat4 identity(){math::Mat4 m{};for(int i=0;i<4;++i)m.at(i,i)=1;return m;}
math::Mat4 translate(float x,float y,float z){auto m=identity();m.at(3,0)=x;m.at(3,1)=y;m.at(3,2)=z;return m;}
math::Mat4 rotateZ(double angle){auto m=identity();m.at(0,0)=m.at(1,1)=float(std::cos(angle));m.at(0,1)=float(std::sin(angle));m.at(1,0)=-m.at(0,1);return m;}
math::Mat4 mul(const math::Mat4&a,const math::Mat4&b){math::Mat4 m{};for(int i=0;i<4;++i)for(int j=0;j<4;++j)for(int k=0;k<4;++k)m.at(i,j)+=a.at(i,k)*b.at(k,j);return m;}
std::vector<ImportedMotionNodeV1> pose(float x,double angle=0,float y=0){
    // Parent intentionally later in vector; constant geometry-local offset.
    std::vector<ImportedMotionNodeV1> p(3);
    p[0].name="child";p[0].sourceId=15;p[0].parentIndex=1;p[0].bone=true;
    p[1].name="root";p[1].sourceId=21;p[1].parentIndex=2;p[1].bone=true;
    p[2].name="scene";p[2].sourceId=9;
    p[2].local=p[2].world=p[2].geometryWorld=translate(10,0,0);
    p[1].local=mul(rotateZ(angle),translate(x,y,0));
    p[1].world=mul(p[1].local,p[2].world);p[1].geometryWorld=p[1].world;
    p[0].local=translate(0,2,0);p[0].world=mul(p[0].local,p[1].world);
    p[0].geometryWorld=mul(translate(0,0,3),p[0].world);
    return p;
}
void blendTests(){
    std::string e;std::vector<ImportedMotionNodeV1> out;
    constexpr double rad=std::numbers::pi/180.0;
    auto a=pose(0,170*rad),b=pose(4,-170*rad);
    require(BlendImportedPosesV1(a,b,.5,out,e),"valid blend");
    require(near(out[1].local.at(0,0),-1)&&near(out[1].local.at(0,1),0),"shortest quaternion arc through 180");
    require(near(out[0].world.at(3,0),12)&&near(out[0].world.at(3,1),-2),"compose child from blended parent");
    require(near(out[0].geometryWorld.at(3,2),3),"preserve geometry offset");
    require(BlendImportedPosesV1(a,b,0,out,e)&&near(out[1].local.at(3,0),0),"blend endpoint A");
    require(BlendImportedPosesV1(a,b,1,out,e)&&near(out[1].local.at(3,0),4),"blend endpoint B");
    auto scale=pose(4);auto mirrored=pose(6);
    for(int r=0;r<3;++r){scale[1].local.at(r,r)=float(r+2);mirrored[1].local.at(r,r)=float(r+4);}
    for(auto* p:{&scale,&mirrored}){
        (*p)[1].world=mul((*p)[1].local,(*p)[2].world);(*p)[1].geometryWorld=(*p)[1].world;
        (*p)[0].world=mul((*p)[0].local,(*p)[1].world);(*p)[0].geometryWorld=mul(translate(0,0,3),(*p)[0].world);
    }
    require(BlendImportedPosesV1(scale,mirrored,.5,out,e)&&near(out[1].local.at(1,1),4),"nonuniform scale blend");
    const auto reflect=[](auto p){
        p[1].local.at(0,0)=-p[1].local.at(0,0);
        p[1].world=mul(p[1].local,p[2].world);p[1].geometryWorld=p[1].world;
        p[0].world=mul(p[0].local,p[1].world);p[0].geometryWorld=mul(translate(0,0,3),p[0].world);
        return p;
    };
    auto reflectedA=reflect(scale),reflectedB=reflect(mirrored);
    require(BlendImportedPosesV1(reflectedA,reflectedB,.5,out,e)&&near(out[1].local.at(0,0),-3),"reflected scale blend");
    require(!BlendImportedPosesV1(scale,reflectedA,.5,out,e),"opposite reflection rejects singular interpolant");
    // A very small geometry offset must not be rounded to identity.
    auto tinyA=pose(0),tinyB=pose(2);
    for(auto* p:{&tinyA,&tinyB})(*p)[0].geometryWorld=mul(translate(0,0,.0001f),(*p)[0].world);
    require(BlendImportedPosesV1(tinyA,tinyB,.5,out,e)&&near(out[0].geometryWorld.at(3,2),.0001,1e-7),"small geometry offset retained");
    require(BlendImportedPosesV1(a,b,1,out,e)&&out[0].world.values==b[0].world.values&&out[0].geometryWorld.values==b[0].geometryWorld.values,"exact endpoint");
    auto old=out;
    b[0].parentIndex=0;
    require(!BlendImportedPosesV1(a,b,.5,out,e)&&out[1].world.values==old[1].world.values,"parent mismatch preserves output");
    b=a;b[1].local.at(0,1)+=.25f;b[1].world=mul(b[1].local,b[2].world);b[1].geometryWorld=b[1].world;
    b[0].world=mul(b[0].local,b[1].world);b[0].geometryWorld=mul(translate(0,0,3),b[0].world);
    require(!BlendImportedPosesV1(a,b,.5,out,e),"shear fails closed");
    require(!BlendImportedPosesV1(a,a,std::numeric_limits<double>::quiet_NaN(),out,e),"invalid alpha");
    b=a;b[0].parentIndex=0;
    require(!BlendImportedPosesV1(b,b,.5,out,e),"cycle fails closed");
}
void graphTests(){
    std::string e;AnimationRuntimeV1 r;AnimationFrameV1 f;
    const auto rest=pose(0);const std::vector<ImportedMotionClipV1> clips={{"idle",0,2},{"walk",0,2},{"run",0,2}};
    const std::vector<AnimationStateV1> states={{"Idle",0,1,true},{"Walk",1,1,true},{"Run",2,1,false}};
    const std::vector<AnimationTransitionV1> edges={{0,1,1},{1,2,.5},{2,0,0}};
    const AnimationPoseSamplerV1 sampler=[](std::size_t clip,double t,std::vector<ImportedMotionNodeV1>& p,std::string&){const float speed=clip==0?0.f:clip==1?2.f:6.f;p=pose(float(speed*t),0,float(clip));return true;};
    require(r.Configure(rest,clips,states,edges,{1,true,false,false},0,e),"configure");
    require(!r.RequestState(2,e),"disallowed transition");
    require(r.Tick(.75,sampler,f,e)&&near(f.rootDelta.x,0),"idle");
    require(r.RequestState(1,e),"idle to walk");
    require(r.Tick(.5,sampler,f,e)&&f.transitioning&&near(f.blend,.5),"fade progress");
    require(near(f.rootDelta.x,.25)&&near(f.pose[1].local.at(3,0),0)&&near(f.pose[1].local.at(3,1),.5),"fade root delta, strip x only and blend y");
    require(near(f.pose[0].world.at(3,0),10),"root removal preserves child hierarchy");
    require(!r.RequestState(2,e)&&r.Transitioning(),"cannot interrupt fade");
    require(r.RequestState(1,e),"repeat target is idempotent");
    require(r.Tick(1,sampler,f,e)&&!f.transitioning&&f.state==1&&near(f.seconds,1.5),"fade finishes, leftover tick advances destination");
    require(near(f.rootDelta.x,1.75),"split fade root integration");
    require(r.Tick(1,sampler,f,e)&&near(f.seconds,.5)&&near(f.rootDelta.x,2),"wrap root displacement");
    require(r.Tick(4,sampler,f,e)&&near(f.seconds,.5)&&near(f.rootDelta.x,8),"multiple root wraps");
    require(r.RequestState(2,e),"walk to run");
    require(r.Tick(.5,sampler,f,e)&&f.state==2&&near(f.rootDelta.x,2),"run blend motion");
    require(r.Tick(4,sampler,f,e)&&near(f.rootDelta.x,9)&&f.ended&&near(f.seconds,2),"nonloop clamp");
    require(r.Tick(3,sampler,f,e)&&near(f.rootDelta.x,0)&&f.ended,"stopped root motion");
    require(r.RequestState(0,e)&&r.Tick(0,sampler,f,e)&&near(f.rootDelta.x,0)&&f.state==0,"instant transition resets");
    require(r.RequestState(1,e),"second fade");
    const auto before=f;
    const AnimationPoseSamplerV1 broken=[](std::size_t clip,double,std::vector<ImportedMotionNodeV1>& p,std::string&){if(clip==1)return false;p=pose(0);return true;};
    require(!r.Tick(.25,broken,f,e)&&f.pose[1].world.values==before.pose[1].world.values,"failed sampling preserves last output");
    require(r.Tick(.25,sampler,f,e)&&near(f.blend,.25),"failed tick preserves transport");
    require(!r.Tick(-1,sampler,f,e),"invalid elapsed");
    auto invalid=states;invalid[1].clip=999;
    require(!r.Configure(rest,clips,invalid,edges,{},0,e)&&r.Transitioning(),"invalid reconfigure leaves current graph");
    AnimationRuntimeV1 zero;const std::vector<ImportedMotionClipV1> zeroClips={{"still",0,0}};
    require(zero.Configure(rest,zeroClips,std::span(states).first(1),{}, {},0,e),"zero duration configured");
    require(zero.Tick(5,sampler,f,e)&&near(f.seconds,0),"zero duration loop");
}

void importedLocomotionTests(){
    GltfSkinSourceV1 asset;std::string e;
    const auto path=std::filesystem::path(BLACK_ENGINE_SOURCE_DIR)/"tests/assets/interchange_skin/blender_locomotion.glb";
    require(asset.Load(path.wstring(),e),"real locomotion fixture load");
    require(asset.RestPose().size()>12&&asset.RestPose()[12].name=="ReferenceWalkerRig","fixture rig identity");
    require(asset.Clips().size()==3&&asset.Clips()[0].name=="Idle"&&asset.Clips()[1].name=="Walk"&&asset.Clips()[2].name=="Run","three locomotion clips");
    require(near(asset.Clips()[0].durationSeconds,2)&&near(asset.Clips()[1].durationSeconds,2)&&near(asset.Clips()[2].durationSeconds,1),"authored clip durations");
    const std::vector<AnimationStateV1> states={{"Idle",0,1,true},{"Walk",1,1,true},{"Run",2,1,true}};
    const std::vector<AnimationTransitionV1> edges={{0,1,.4},{1,2,.2},{2,0,.4}};
    AnimationRuntimeV1 r;AnimationFrameV1 f;
    require(r.Configure(asset.RestPose(),asset.Clips(),states,edges,{12,true,false,true},0,e),"real locomotion configure");
    const AnimationPoseSamplerV1 sampler=[&](std::size_t clip,double t,std::vector<ImportedMotionNodeV1>& p,std::string& err){return asset.SamplePose(clip,t,p,err);};
    require(r.Tick(.6,sampler,f,e)&&near(f.rootDelta.z,0,1e-4),"real idle");
    require(r.RequestState(1,e),"real idle to walk");
    require(r.Tick(.2,sampler,f,e)&&f.transitioning&&near(f.blend,.5)&&near(f.rootDelta.z,-.0325,1e-4),"real fade first half");
    require(r.Tick(.2,sampler,f,e)&&!f.transitioning&&f.state==1&&near(f.rootDelta.z,-.0975,1e-4),"real fade second half");
    require(r.Tick(2.1,sampler,f,e)&&near(f.seconds,.5)&&near(f.rootDelta.z,-1.365,1e-4),"real walk wrap displacement");
    require(near(f.pose[12].local.at(3,2),asset.RestPose()[12].local.at(3,2)),"real in-place root");
    std::vector<DeformedSkinPartV1> raw;
    if(!asset.SampleDeformed(1,.5,raw,e))throw std::runtime_error("real authored motion deformation: "+e);
    require(raw.size()==asset.Parts().size(),"real authored motion part count");
    std::size_t vertexCount=0;double maxError=0;
    for(std::size_t i=0;i<asset.Parts().size();++i){
        const auto& part=asset.Parts()[i];const auto& skin=asset.Skins()[part.skinIndex];
        std::vector<math::Mat4> palette;MeshData mesh;
        require(BuildSkinPaletteWorldV1(f.pose,skin.joints,skin.inverseBind,palette,e)&&DeformSkinMeshWorldV1(part.bindMesh,palette,mesh,e),"real in-place palette/deform");
        require(mesh.vertices.size()==raw[i].worldMesh.vertices.size(),"real deformation vertex parity");
        vertexCount+=mesh.vertices.size();
        for(std::size_t v=0;v<mesh.vertices.size();++v){
            const auto& a=mesh.vertices[v];const auto& b=raw[i].worldMesh.vertices[v];
            for(int axis=0;axis<3;++axis)maxError=std::max(maxError,std::abs(double(b.position[axis])-a.position[axis]-(axis==2?-.325:0)));
        }
    }
    require(vertexCount>1000&&maxError<5e-5,"all imported vertices remove precisely root translation");
    require(r.RequestState(2,e),"real walk to run");
    require(r.Tick(.1,sampler,f,e)&&f.transitioning&&near(f.blend,.5),"real walk/run mid-crossfade");
    // Confirm blended pose is consumable by the skinning runtime.
    for(const auto& part:asset.Parts()){
        const auto& skin=asset.Skins()[part.skinIndex];std::vector<math::Mat4> palette;MeshData mesh;
        require(BuildSkinPaletteWorldV1(f.pose,skin.joints,skin.inverseBind,palette,e)&&DeformSkinMeshWorldV1(part.bindMesh,palette,mesh,e),"real blended pose skin");
    }
    require(r.Tick(.1,sampler,f,e)&&!f.transitioning&&f.state==2,"real run completion");
    require(r.Tick(2,sampler,f,e)&&near(f.seconds,.2)&&near(f.rootDelta.z,-4.2,1e-4),"real run multiple loop root displacement");
    require(r.RequestState(0,e)&&r.Tick(.4,sampler,f,e)&&f.state==0&&!f.transitioning,"real run to idle");
    require(r.Tick(.2,sampler,f,e)&&near(f.rootDelta.z,0),"real idle after transition");
    std::cout<<"imported locomotion, "<<vertexCount<<" vertices, max in-place root error "<<maxError<<" m\n";
}
}
int main(){try{blendTests();graphTests();importedLocomotionTests();std::cout<<"animation runtime TRS, graph, root motion passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
