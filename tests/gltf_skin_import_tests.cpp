#include "gltf_skin_import.h"
#include "gltf_import.h"
#include "skin_deform.h"
#include <cmath>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <vector>
namespace {
int failures=0;
void check(bool result,const char* label) {if(!result){std::cerr<<"FAIL: "<<label<<'\n';++failures;}}
bool near(float a,float b,float tolerance=1e-4f) {return std::abs(a-b)<tolerance;}
bool point(const black::MeshVertex& v,float x,float y,float z,float tolerance=1e-4f) {
    return near(v.position[0],x,tolerance)&&near(v.position[1],y,tolerance)&&near(v.position[2],z,tolerance);
}
}
int main() {
    const auto root=std::filesystem::path(BLACK_ENGINE_SOURCE_DIR)/"tests/assets/interchange_skin";
    for(const auto file:{"ribbon.gltf","ribbon.glb","quantized.gltf"}) {
        black::GltfSkinSourceV1 skin;
        std::string error;
        if(!skin.Load((root/file).wstring(),error)) {std::cerr<<error<<'\n';++failures;continue;}
        check(skin.Skins().size()==1&&skin.Skins()[0].joints.size()==2&&skin.Skins()[0].inverseBind.size()==2,
              "joint and bind matrix metadata");
        check(skin.RestPose().size()==3&&skin.RestPose()[0].bone&&skin.RestPose()[1].bone,"joint identity flags");
        check(skin.Clips().size()==1&&skin.Parts().size()==1,"clip and mesh binding");
        if(skin.Parts().size()!=1) {++failures;continue;}
        const auto& bind=skin.Parts()[0].bindMesh;
        check(bind.jointIndices.size()==4&&bind.jointWeights.size()==4&&bind.indices.size()==6,"bind mesh streams");
        std::vector<black::DeformedSkinPartV1> output;
        check(skin.DeformRest(output,error),"rest deformation");
        if(output.size()!=1) {++failures;continue;}
        check(point(output[0].worldMesh.vertices[1],0,2,0),"inverse bind cancels joint rest translation");
        check(point(output[0].worldMesh.vertices[0],0,0,0),"skin ignores mesh node translation");
        check(skin.SampleDeformed(0,1,output,error),"midpoint skin");
        check(point(output[0].worldMesh.vertices[1],1-.70710678f,1+.70710678f,0),"half-turn weighted joint position");
        check(skin.SampleDeformed(0,2,output,error),"end skin");
        const auto& mesh=output[0].worldMesh;
        check(point(mesh.vertices[0],2,0,0)&&point(mesh.vertices[1],1,1,0),"root propagation and elbow bend");
        const float blend=std::string_view(file)=="quantized.gltf"?2.f+1.f/255.f:2.f;
        check(point(mesh.vertices[2],blend,2,0),"mixed weight vertex deforms between joints");
        check(near(mesh.normals[1][2],1)&&near(mesh.tangents[1][0],0)&&near(mesh.tangents[1][1],1),
              "normal and tangent follow deformation");
        check(mesh.indices==bind.indices&&mesh.texcoords0==bind.texcoords0&&mesh.material==bind.material&&
              mesh.jointIndices.empty()&&mesh.jointWeights.empty(),"static output topology/material preserved without double skin");
        check(!skin.SampleDeformed(0,-1,output,error)&&point(output[0].worldMesh.vertices[1],1,1,0),"failed time atomic");
        check(!skin.SampleDeformed(0,std::numeric_limits<double>::quiet_NaN(),output,error)&&
              point(output[0].worldMesh.vertices[1],1,1,0),"NaN time atomic");
        for(const auto invalid:{"bad_weights.gltf","bad_joints.gltf","extra_influences.gltf","duplicate_joints.gltf","bad_bind.gltf","bad_skeleton.gltf","missing_joint_scene.gltf"}) {
            check(!skin.Load((root/invalid).wstring(),error)&&!error.empty(),invalid);
            check(skin.SampleDeformed(0,2,output,error)&&point(output[0].worldMesh.vertices[1],1,1,0),"failed load preserves source");
        }
        // Static import may not silently discard the authored skin.
        std::vector<black::ImportedStaticPart> staticParts;
        check(!black::ImportGltfStaticParts((root/file).wstring(),staticParts,error),"static skin rejects");
        // Generic deform rejects singular normal matrix and preserves sentinel.
        auto palette=skin.Skins()[0].inverseBind;
        palette[0].values={0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1};
        black::MeshData sentinel=bind;
        check(!black::DeformSkinMeshWorldV1(bind,palette,sentinel,error)&&sentinel.jointIndices.size()==4,
              "singular normal fails without changing output");
    }
    // Inverse transpose and tangent Gram-Schmidt under nonuniform/reflected
    // palette: compare analytic normal, not only rigid rotation.
    black::MeshData input;
    input.vertices={{{0,0,0},{1,1,1}},{{1,0,0},{1,1,1}},{{0,1,0},{1,1,1}}};
    input.indices={0,1,2};
    input.normals.assign(3,{.577350269f,.577350269f,.577350269f});
    input.tangents.assign(3,{.707106781f,-.707106781f,0,1});
    input.jointIndices.assign(3,{0,0,0,0});
    input.jointWeights.assign(3,{1,0,0,0});
    black::math::Mat4 affine;
    affine.values={2,0,0,0,0,3,0,0,0,0,4,0,5,0,0,1};
    black::MeshData deformed;
    std::string analyticError;
    check(black::DeformSkinMeshWorldV1(input,std::span(&affine,1),deformed,analyticError),"nonuniform affine deformation");
    if(deformed.normals.size()==3) {
        const auto n=deformed.normals[0];
        const auto tangent=deformed.tangents[0];
        const auto denom=std::hypot(.5,1.0/3,.25);
        check(near(n[0],float(.5/denom))&&near(n[1],float((1.0/3)/denom))&&near(n[2],float(.25/denom)),
              "analytic inverse transpose");
        check(near(n[0]*tangent[0]+n[1]*tangent[1]+n[2]*tangent[2],0),"orthogonal tangent");
        check(point(deformed.vertices[1],7,0,0),"nonuniform position and translation");
    }
    affine.at(0,0)=-2;
    check(black::DeformSkinMeshWorldV1(input,std::span(&affine,1),deformed,analyticError)&&
          deformed.tangents[0][3]==-1&&deformed.normals[0][0]<0&&point(deformed.vertices[1],3,0,0),
          "reflection transforms normal and tangent sign");
    affine.at(0,3)=1;
    check(!black::DeformSkinMeshWorldV1(input,std::span(&affine,1),deformed,analyticError)&&
          point(deformed.vertices[1],3,0,0),"nonaffine palette preserves prior output");
    black::GltfSkinSourceV1 restOnly;
    std::string error;
    check(restOnly.Load((root/"rest_only.gltf").wstring(),error)&&restOnly.Clips().empty(),"skin with no animation");
    std::vector<black::DeformedSkinPartV1> rest;
    check(restOnly.DeformRest(rest,error)&&rest.size()==1,"rest-only deformation");
    black::GltfSkinSourceV1 identity;
    check(identity.Load((root/"identity_bind.gltf").wstring(),error),"absent inverse binds use identity");
    std::vector<black::DeformedSkinPartV1> identityRest;
    check(identity.DeformRest(identityRest,error)&&identityRest.size()==1&&
          point(identityRest[0].worldMesh.vertices[1],0,3,0),"identity bind correctly applies rest joint translation");
    black::GltfSkinSourceV1 instances;
    check(instances.Load((root/"instances.gltf").wstring(),error),"multiple node instances");
    std::vector<black::DeformedSkinPartV1> instanced;
    check(instances.SampleDeformed(0,2,instanced,error)&&instanced.size()==2&&
          instanced[0].nodeIndex!=instanced[1].nodeIndex&&
          point(instanced[0].worldMesh.vertices[1],1,1,0)&&
          point(instanced[1].worldMesh.vertices[1],1,1,0),"multiple mesh nodes retain source identities");
    // A skinned character scene also owns its rigid props. A rigid node
    // animated under an animated joint hierarchy accumulates both transforms.
    black::GltfSkinSourceV1 mixed;
    check(mixed.Load((root/"mixed_rigid.gltf").wstring(),error),"mixed skin/rigid load");
    check(mixed.Parts().size()==3&&mixed.Skins().size()==1,"all three mixed mesh instances retained");
    if(mixed.Parts().size()==3) {
        const auto& moving=mixed.Parts()[1];const auto& stationary=mixed.Parts()[2];
        check(moving.nodeIndex==3&&stationary.nodeIndex==4&&moving.skinIndex==UINT32_MAX&&
              stationary.skinIndex==UINT32_MAX&&moving.bindMesh.jointIndices.empty()&&
              stationary.bindMesh.jointWeights.empty(),"rigid nodes retain identities without synthetic weights");
        std::vector<black::DeformedSkinPartV1> out;
        check(mixed.DeformRest(out,error)&&out.size()==3,"all mixed rest meshes");
        if(out.size()==3) {
            check(point(out[1].worldMesh.vertices[2],-1,4,0)&&
                  point(out[2].worldMesh.vertices[0],7,3,0),"rigid rest world transforms");
            check(out[1].worldMesh.indices==std::vector<std::uint32_t>{0,2,1,0,3,2}&&
                  out[1].worldMesh.tangents[0][3]==-1&&near(out[1].worldMesh.normals[0][2],1),
                  "rigid mirrored winding and tangent sign");
            check(out[1].worldMesh.texcoords0==moving.bindMesh.texcoords0&&
                  out[1].worldMesh.material==moving.bindMesh.material&&
                  out[1].worldMesh.jointIndices.empty(),"rigid UV/material retained without a skin");
        }
        check(mixed.SampleDeformed(0,1,out,error)&&out.size()==3&&
              point(out[1].worldMesh.vertices[0],2,0,0)&&
              point(out[2].worldMesh.vertices[0],7,3,0),"rigid midpoint inherits parent and own animation");
        check(mixed.SampleDeformed(0,2,out,error)&&out.size()==3&&
              point(out[1].worldMesh.vertices[2],3,4,0)&&
              point(out[2].worldMesh.vertices[0],7,3,0),"rigid animated and static mesh end");
        check(!mixed.Load((root/"bad_mixed_rigid.gltf").wstring(),error)&&!error.empty(),
              "invalid rigid geometry rejects entire character");
        check(mixed.SampleDeformed(0,2,out,error)&&out.size()==3&&
              point(out[1].worldMesh.vertices[2],3,4,0),"failed mixed load preserves previous source");
    }
    // Independent two- and three-joint palettes with disjoint skeleton roots:
    // a second root translates on Z while its tip lifts locally on Y.
    black::GltfSkinSourceV1 multi;
    check(multi.Load((root/"multi_armature.gltf").wstring(),error),"independent multi-armature skin load");
    check(multi.Skins().size()==2&&multi.Parts().size()==2&&multi.Clips().size()==1,
          "both independent skin palettes and mesh parts retained");
    if(multi.Skins().size()==2&&multi.Parts().size()==2) {
        const auto& a=multi.Skins()[0];const auto& b=multi.Skins()[1];
        const auto& p=multi.Parts()[0];const auto& q=multi.Parts()[1];
        check(a.skeletonNode==0&&b.skeletonNode==3&&
              a.joints==std::vector<std::uint32_t>{0,1}&&
              b.joints==std::vector<std::uint32_t>{3,4,5}&&
              a.inverseBind.size()==2&&b.inverseBind.size()==3&&
              b.inverseBind[2].at(3,1)==-3.f,
              "separate roots, joint order and inverse bind metadata");
        check(p.nodeIndex==2&&q.nodeIndex==6&&p.skinIndex==0&&q.skinIndex==1&&
              q.bindMesh.jointIndices[2][0]==2&&q.bindMesh.jointWeights[3][1]==.5f&&
              p.bindMesh.material&&q.bindMesh.material&&
              near(p.bindMesh.material->baseColorFactor[2],.8f)&&
              near(q.bindMesh.material->baseColorFactor[0],.8f),
              "per-part skin index, third influence, distinct material");
        std::vector<black::DeformedSkinPartV1> out;
        check(multi.DeformRest(out,error)&&out.size()==2&&
              point(out[0].worldMesh.vertices[0],0,0,0)&&
              point(out[1].worldMesh.vertices[2],11,2,0),
              "independent skin rest positions ignore mesh-node transform");
        check(multi.SampleDeformed(0,1,out,error)&&out.size()==2&&
              point(out[0].worldMesh.vertices[1],1-.70710678f,1+.70710678f,0)&&
              point(out[1].worldMesh.vertices[0],10,0,1.5f)&&
              point(out[1].worldMesh.vertices[1],10,2,1.5f)&&
              point(out[1].worldMesh.vertices[2],11,3,1.5f)&&
              point(out[1].worldMesh.vertices[3],11,.5f,1.5f),
              "separate pose palettes at midpoint");
        check(multi.SampleDeformed(0,2,out,error)&&out.size()==2&&
              point(out[0].worldMesh.vertices[1],1,1,0)&&
              point(out[1].worldMesh.vertices[2],11,4,3)&&
              point(out[1].worldMesh.vertices[3],11,1,3)&&
              out[1].worldMesh.indices==q.bindMesh.indices&&
              out[1].worldMesh.texcoords0==q.bindMesh.texcoords0&&
              out[1].worldMesh.material==q.bindMesh.material&&
              out[1].worldMesh.jointIndices.empty(),
              "separate animated palette end, topology/UV/material preserved");
        for(const auto invalid:{"bad_multi_armature_palette.gltf","bad_multi_armature_scene.gltf",
                                "bad_multi_armature_skeleton.gltf"}) {
            check(!multi.Load((root/invalid).wstring(),error)&&!error.empty(),invalid);
            check(multi.SampleDeformed(0,2,out,error)&&out.size()==2&&
                  point(out[1].worldMesh.vertices[2],11,4,3),
                  "invalid second skin never corrupts previous accepted scene");
        }
    }
    // Authored Blender sleeve: compare native CPU deformation against every
    // evaluated Blender mesh vertex, independent of exporter vertex ordering.
    black::GltfSkinSourceV1 blender;
    if(!blender.Load((root/"blender_sleeve.glb").wstring(),error)) {
        std::cerr<<"Blender: "<<error<<'\n';return 1;
    }
    check(blender.Skins().size()==1&&blender.Skins()[0].joints.size()==2&&blender.Clips().size()==1,"Blender sleeve rig");
    if(blender.Clips().size()!=1) return 1;
    std::ifstream reference(root/"blender_sleeve_reference.txt");
    for(int sample=0;sample<3;++sample) {
        int frame=0; std::size_t count=0;
        if(!(reference>>frame>>count)||count==0||count>1000) return 1;
        std::vector<std::array<float,3>> positions(count);
        for(auto& pos:positions) if(!(reference>>pos[0]>>pos[1]>>pos[2])) return 1;
        const double seconds=sample==2?blender.Clips()[0].durationSeconds:double(frame)/24.0;
        std::vector<black::DeformedSkinPartV1> output;
        if(!blender.SampleDeformed(0,seconds,output,error)) {
            std::cerr<<"Blender sample: "<<error<<'\n';return 1;
        }
        std::vector<bool> matched(count);
        for(const auto& part:output) for(const auto& v:part.worldMesh.vertices) {
            bool found=false;
            for(std::size_t j=0;j<count;++j) {
                if(point(v,positions[j][0],positions[j][1],positions[j][2],2e-3f)) {
                    matched[j]=true;found=true;break;
                }
            }
            check(found,"Blender evaluated vertex agrees");
        }
        for(bool seen:matched) check(seen,"Blender reference vertex represented");
    }
    black::GltfSkinSourceV1 walker;
    if(!walker.Load((root/"blender_walker.glb").wstring(),error)) {
        std::cerr<<"Walker: "<<error<<'\n';return 1;
    }
    check(walker.Skins().size()==1&&walker.Skins()[0].joints.size()==11&&walker.Clips().size()==1,
          "Blender eleven-joint walker");
    if(walker.Clips().size()!=1)return 1;
    std::ifstream walkerRef(root/"blender_walker_reference.txt");
    double maxError=0;
    for(int sample=0;sample<5;++sample) {
        int frame=0;std::size_t count=0;
        if(!(walkerRef>>frame>>count)||count==0||count>2000)return 1;
        std::vector<std::array<float,3>> positions(count);
        for(auto& pos:positions)if(!(walkerRef>>pos[0]>>pos[1]>>pos[2]))return 1;
        std::vector<black::DeformedSkinPartV1> output;
        const double seconds=sample==4?walker.Clips()[0].durationSeconds:double(frame)/24.0;
        if(!walker.SampleDeformed(0,seconds,output,error)) {std::cerr<<error<<'\n';return 1;}
        std::vector<std::array<float,3>> native;
        for(const auto& part:output)for(const auto& v:part.worldMesh.vertices)
            native.push_back({v.position[0],v.position[1],v.position[2]});
        const auto directed=[](const auto& a,const auto& b) {
            double worst=0;
            for(const auto& v:a) {
                double best=1e30;
                for(const auto& w:b)best=std::min(best,std::hypot(double(v[0])-w[0],double(v[1])-w[1],double(v[2])-w[2]));
                worst=std::max(worst,best);
            }
            return worst;
        };
        maxError=std::max(maxError,std::max(directed(native,positions),directed(positions,native)));
        check(!native.empty()&&maxError<2e-3,"Walker native CPU vertex parity");
        std::cout<<"Walker reference frame "<<frame<<": "<<native.size()<<" native vertices, cumulative max error "<<maxError<<" m\n";
    }
    return failures?1:0;
}
