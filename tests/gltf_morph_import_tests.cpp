#include "gltf_skin_import.h"
#include "gltf_import.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <vector>
namespace {
int errors=0;
void check(bool valid,const char* label) {if(!valid) {std::cerr<<"FAIL "<<label<<'\n';++errors;}}
bool near(float a,float b,float eps=1e-5f) {return std::abs(a-b)<=eps;}
bool point(const black::MeshVertex& v,float x,float y,float z) {
    return near(v.position[0],x)&&near(v.position[1],y)&&near(v.position[2],z);
}
}
int main() {
    namespace fs=std::filesystem;
    const auto root=fs::path(BLACK_ENGINE_SOURCE_DIR)/"tests/assets/interchange_morph";
    std::string error;
    black::GltfSkinSourceV1 face;
    if(!face.Load((root/"face.gltf").wstring(),error)) {std::cerr<<error<<'\n';return 1;}
    check(face.Skins().empty()&&face.Parts().size()==2&&face.Clips().size()==3,"standalone morph-only source");
    if(face.Parts().size()!=2||face.Clips().size()!=3) return 1;
    const auto& part=face.Parts()[0];
    check(part.skinIndex==UINT32_MAX&&part.morphTargets.size()==2&&part.morphTargets[0].name=="Smile"&&
          part.morphTargets[1].name=="Blink","named morph semantics");
    check(face.RestMorphWeights()==black::MorphWeightsV1{{.2f,.3f},{.5f,-.25f}},"mesh defaults and node overrides");
    std::vector<black::DeformedSkinPartV1> out;
    if(!face.DeformRest(out,error)||out.size()!=2) {std::cerr<<error<<'\n';return 1;}
    check(point(out[0].worldMesh.vertices[1],3.6f,0,.1f)&&
          point(out[1].worldMesh.vertices[1],-1.5f,0,.25f),"sparse signed morph and instance transforms");
    check(out[0].worldMesh.indices==part.bindMesh.indices&&out[0].worldMesh.material==part.bindMesh.material&&
          out[0].worldMesh.jointIndices.empty(),"morph preserves topology/material");
    for(std::size_t clip=0;clip<3;++clip) {
        black::MorphWeightsV1 sampled;
        check(face.SampleMorphWeights(clip,.5,sampled,error),"weight channel sample");
        const float u=clip==0?.25f:clip==1?0.f:.15625f;
        check(sampled.size()==2&&sampled[0].size()==2&&near(sampled[0][0],u)&&near(sampled[0][1],u*.5f)&&
              sampled[1]==face.RestMorphWeights()[1],"LINEAR STEP CUBICSPLINE exact weights and inactive node");
        check(face.SampleDeformed(clip,.5,out,error),"animated morph deformation");
        check(point(out[0].worldMesh.vertices[1],3+u,0,u*.5f),"independent interpolation oracle geometry");
        const auto n=out[0].worldMesh.normals[1];const auto t=out[0].worldMesh.tangents[1];
        const float normalLength=std::hypot(u,1.f);
        check(near(n[0],0)&&near(n[1],u/normalLength)&&near(n[2],1/normalLength)&&
              near(n[0]*t[0]+n[1]*t[1]+n[2]*t[2],0)&&near(std::hypot(t[0],t[1],t[2]),1)&&
              t[3]==-1,"normal/tangent delta normalized and orthogonal, w preserved");
        check(face.SampleDeformed(clip,2,out,error)&&point(out[0].worldMesh.vertices[1],4,0,.5f),"last key");
    }
    black::MorphWeightsV1 a,b,blended;
    check(face.SampleMorphWeights(0,0,a,error)&&face.SampleMorphWeights(0,2,b,error)&&
          black::BlendMorphWeightsV1(a,b,.25f,blended,error),"blend weights");
    check(blended==black::MorphWeightsV1{{.25f,.125f},{.5f,-.25f}},"blend result");
    std::vector<black::ImportedMotionNodeV1> pose;
    check(face.SamplePose(0,1,pose,error)&&face.DeformPose(pose,blended,out,error)&&
          point(out[0].worldMesh.vertices[1],3.25f,0,.125f),"externally blended pose and weights");
    check(!black::BlendMorphWeightsV1(a,b,1.1f,blended,error)&&near(blended[0][0],.25f),"bad blend atomic");
    check(!face.SampleMorphWeights(0,-1,blended,error)&&near(blended[0][0],.25f),"bad sample atomic");
    auto invalid=blended;invalid[0][0]=std::numeric_limits<float>::quiet_NaN();
    check(!face.DeformPose(pose,invalid,out,error)&&point(out[0].worldMesh.vertices[1],3.25f,0,.125f),"bad weights atomic");
    black::MeshData bind;
    const std::array<float,2> weights{1,.5f};
    check(black::MorphBindMeshV1(part,weights,bind,error)&&point(bind.vertices[1],2,0,.5f),"bind-space morph API");
    const std::array<float,1> shortWeights{0};
    check(!black::MorphBindMeshV1(part,shortWeights,bind,error)&&point(bind.vertices[1],2,0,.5f),"bind output atomic");
    for(const auto* file:{"bad_defaults.gltf","bad_weight_count.gltf","bad_delta_count.gltf",
                           "bad_semantic.gltf","bad_target_counts.gltf","duplicate_weight_channel.gltf"}) {
        check(!face.Load((root/file).wstring(),error)&&!error.empty(),file);
        check(face.SampleDeformed(0,2,out,error)&&point(out[0].worldMesh.vertices[1],4,0,.5f),"failed load atomic");
    }
    black::GltfSkinSourceV1 staticFace;
    check(staticFace.Load((root/"face_static.gltf").wstring(),error)&&staticFace.Clips().empty()&&
          staticFace.DeformRest(out,error)&&point(out[0].worldMesh.vertices[1],3.6f,0,.1f),"static morph weights");
    std::vector<black::ImportedStaticPart> staticParts;
    check(!black::ImportGltfStaticParts((root/"face_static.gltf").wstring(),staticParts,error),"static legacy importer cannot discard morphs");

    // Independent Blender-evaluated skinned face with simultaneous head
    // transform and smile/blink shape keys, compared bidirectionally.
    black::GltfSkinSourceV1 blender;
    if(!blender.Load((root/"blender_face.glb").wstring(),error)) {std::cerr<<"Blender: "<<error<<'\n';return 1;}
    check(blender.Skins().size()==1&&blender.Parts().size()==1&&blender.Clips().size()==3&&
          blender.Parts()[0].morphTargets.size()==2,"Blender combined morph and skin");
    if(blender.Clips().size()!=3)return 1;
    std::ifstream references(root/"blender_face_reference.txt");
    double maximum=0;
    for(int sample=0;sample<5;++sample) {
        int frame=0;std::size_t count=0;
        if(!(references>>frame>>count)||count==0||count>10000) return 1;
        std::vector<std::array<float,3>> positions(count);
        for(auto& p:positions) if(!(references>>p[0]>>p[1]>>p[2])) return 1;
        const double seconds=sample==4?blender.Clips()[2].durationSeconds:double(frame)/24.0;
        if(!blender.SampleDeformed(2,seconds,out,error)){std::cerr<<error<<'\n';return 1;}
        std::vector<std::array<float,3>> native;
        for(const auto& partOut:out)for(const auto& v:partOut.worldMesh.vertices)
            native.push_back({v.position[0],v.position[1],v.position[2]});
        const auto directed=[](const auto& a,const auto& b) {
            double worst=0;
            for(const auto& v:a) {
                double best=1e30;
                for(const auto& w:b) best=std::min(best,std::hypot(double(v[0])-w[0],double(v[1])-w[1],double(v[2])-w[2]));
                worst=std::max(worst,best);
            }
            return worst;
        };
        maximum=std::max(maximum,std::max(directed(native,positions),directed(positions,native)));
        check(!native.empty()&&maximum<2e-3,"Blender shape-key plus rig source parity");
        std::cout<<"Face frame "<<frame<<": "<<native.size()<<" native vertices, cumulative max error "<<maximum<<" m\n";
    }
    return errors?1:0;
}
