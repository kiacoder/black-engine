#include "gltf_skin_import.h"
#include "gltf_import.h"
#include "skin_deform.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <chrono>
#include <fstream>
#include <iterator>
#include <string>
#include <filesystem>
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
    const auto root=fs::path(BLACK_ENGINE_SOURCE_DIR)/"tests/assets/interchange_skin8";
    std::string error;

    // The pinned fixture is self-contained; inject only an optional root
    // declaration into a disposable test file so the decoded rig stays exact.
    {
        const auto path=fs::temp_directory_path()/("black-skin-warning-"+
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".gltf");
        std::ifstream input(root/"eight_float.gltf",std::ios::binary);
        std::string json((std::istreambuf_iterator<char>(input)),{});
        check(!json.empty(),"skin warning test fixture");
        if(!json.empty()) {
            json.insert(json.find('{')+1,R"JSON("extensionsUsed":["VENDOR_test_optional"],"extensions":{"VENDOR_test_optional":{}},)JSON");
            const auto write=[&](const std::string& value){
                std::ofstream out(path,std::ios::binary|std::ios::trunc);
                out<<value;return bool(out);
            };
            black::GltfSkinSourceV1 src;
            check(write(json)&&src.Load(path.wstring(),error)&&src.Warnings().size()==1u&&
                  src.Warnings()[0].extension=="VENDOR_test_optional"&&src.Parts().size()==1u,
                  "skin optional fallback publishes warning with rig");
            auto invalid=json;
            invalid.insert(invalid.find('{')+1,R"JSON("extensionsRequired":["VENDOR_test_optional"],)JSON");
            check(write(invalid)&&!src.Load(path.wstring(),error)&&src.Warnings().size()==1u&&
                  src.Parts().size()==1u,"skin required extension fails without replacing rig/warnings");
            check(src.Load((root/"eight_float.gltf").wstring(),error)&&src.Warnings().empty(),
                  "clean skin reload clears old warnings");
        }
        std::error_code ec;fs::remove(path,ec);
    }
    // Independent weighted translation oracle. Joint7 alone moves by 7 m.
    const std::array<float,5> rests{3.5f,965.f/255.f,7.f,0.f,3.5f};
    const std::array<float,5> sums7{.125f,55.f/255.f,1.f,0.f,.125f};
    const char* files[]={"eight_float.gltf","eight_quantized.gltf","zero_primary.gltf",
                         "zero_secondary.gltf","eight_morph.gltf"};
    for(std::size_t k=0;k<rests.size();++k) {
        black::GltfSkinSourceV1 src;
        if(!src.Load((root/files[k]).wstring(),error)) {std::cerr<<files[k]<<": "<<error<<'\n';++errors;continue;}
        check(src.Skins().size()==1&&src.Skins()[0].joints.size()==8&&src.Parts().size()==1&&
              src.Clips().size()==1,"8-joint binding and animated clip");
        if(src.Parts().size()!=1) {++errors;continue;}
        const auto& part=src.Parts()[0];
        const auto& bind=part.bindMesh;
        check(bind.jointIndices.size()==3&&bind.jointWeights.size()==3&&bind.jointIndices1.size()==3&&
              bind.jointWeights1.size()==3&&black::ValidateMeshAttributeStreams(bind),"two vertex aligned normalized pairs");
        check(bind.jointIndices1[0]==black::MeshJointIndices{4,5,6,7}&&near(bind.jointWeights1[0][3],sums7[k]),"secondary joint and weight fidelity");
        check(bind.material&&bind.material->baseColor.width==4&&bind.material->baseColor.height==4,"original checker texture retained");
        std::vector<black::DeformedSkinPartV1> out;
        const float restZ=k==4?.125f:0.f;
        check(src.DeformRest(out,error)&&out.size()==1&&point(out[0].worldMesh.vertices[0],rests[k],0,restZ),"rest exact weighted sum");
        if(out.size()!=1) continue;
        for(float sec:{0.f,1.f,2.f}) {
            if(!src.SampleDeformed(0,sec,out,error)) {std::cerr<<error<<'\n';++errors;break;}
            const auto& mesh=out[0].worldMesh;
            const float expected=rests[k]+sec*.5f*7.f*sums7[k];
            const float z=k==4?.25f*sec:0.f;
            check(point(mesh.vertices[0],expected,0,z)&&point(mesh.vertices[1],expected+1.f,0,z),"all eight influences in animated CPU deformation");
            check(mesh.jointIndices.empty()&&mesh.jointWeights.empty()&&mesh.jointIndices1.empty()&&mesh.jointWeights1.empty()&&
                  mesh.indices==bind.indices&&mesh.material==bind.material&&mesh.texcoords0==bind.texcoords0&&
                  near(mesh.normals[0][2],1)&&near(mesh.tangents[0][0],1),"static output retains geometry/material and no skin streams");
        }
        check(!src.SampleDeformed(0,-1,out,error)&&point(out[0].worldMesh.vertices[0],rests[k]+7.f*sums7[k],0,k==4?.5f:0.f),"failed time leaves output");
        if(k==0) {
            for(const auto* name:{"bad_duplicate.gltf","bad_joint.gltf","bad_joint_zero.gltf",
                                   "bad_missing.gltf","bad_sum.gltf","bad_negative.gltf","bad_third_set.gltf"}) {
                check(!src.Load((root/name).wstring(),error)&&!error.empty(),name);
                check(src.SampleDeformed(0,2,out,error)&&point(out[0].worldMesh.vertices[0],4.375f,0,0),"failed load leaves original");
            }
        }
        auto malformed=bind;
        malformed.jointWeights1.clear();
        check(!black::ValidateMeshAttributeStreams(malformed),"reject missing secondary pair");
        malformed=bind;malformed.jointIndices.clear();malformed.jointWeights.clear();
        check(!black::ValidateMeshAttributeStreams(malformed),"reject missing primary pair");
        malformed=bind;malformed.jointWeights1[0][0]=std::numeric_limits<float>::quiet_NaN();
        check(!black::ValidateMeshAttributeStreams(malformed),"reject invalid secondary weight");
        malformed=bind;malformed.jointIndices1[0][3]=65535;
        black::MeshData previous=bind;
        black::math::Mat4 identity;identity.values={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
        const std::vector<black::math::Mat4> palette(8,identity);
        check(!black::DeformSkinMeshWorldV1(malformed,palette,previous,error)&&
              previous.jointIndices1==bind.jointIndices1,"invalid second palette index fails transactionally");
        std::vector<black::ImportedStaticPart> staticParts;
        check(!black::ImportGltfStaticParts((root/files[k]).wstring(),staticParts,error),"static importer cannot discard 8-influence rig");
    }
    // Ratified KHR_mesh_quantization: integer geometry semantics are
    // decoded without guessed scales, then authored node/inverse-bind
    // transforms supply the dequantization in their normal lanes.
    const auto qr=root.parent_path()/"interchange_quantization";
    std::vector<black::ImportedStaticPart> qparts;
    check(black::ImportGltfStaticParts((qr/"quantized_scene.gltf").wstring(),qparts,error)&&
          qparts.size()==1,"quantized static scene");
    if(qparts.size()==1) {
        const auto& m=qparts[0].mesh;
        check(point(m.vertices[0],1,0,0)&&point(m.vertices[1],3,0,0)&&point(m.vertices[2],2,1,0),
              "signed SHORT position with authored parent translation and leaf scale");
        check(near(m.normals[0][1],64.f/std::hypot(64.f,110.f))&&m.tangents[0][3]==-1&&
              near(m.texcoords0[0][0],-1)&&near(m.texcoords0[0][1],1)&&
              near(m.texcoords0[1][1],16384.f/32767.f),"signed normalized normal tangent UV and minimum clamping");
    }
    black::MeshData rawQuantized;
    check(black::ImportGltfMeshV1((qr/"quantized_raw.gltf").wstring(),rawQuantized,error)&&
          point(rawQuantized.vertices[1],1,0,0)&&near(rawQuantized.texcoords0[0][0],2)&&
          near(rawQuantized.texcoords0[0][1],4),"unsigned normalized POSITION and raw integer UV");
    check(!black::ImportGltfMeshV1((qr/"quantized_scene.gltf").wstring(),rawQuantized,error)&&
          point(rawQuantized.vertices[1],1,0,0),"raw mesh cannot discard dequantization node scale");
    for(const auto* name:{"bad_no_declaration.gltf","bad_optional_quantization.gltf",
                           "bad_undeclared_required.gltf","bad_unknown_required.gltf","bad_normal_type.gltf",
                           "bad_zero_normal.gltf","bad_tangent_sign.gltf","bad_normal_normalized.gltf",
                           "bad_stride.gltf","bad_offset.gltf"}) {
        check(!black::ImportGltfStaticParts((qr/name).wstring(),qparts,error)&&!error.empty(),name);
        check(qparts.size()==1&&point(qparts[0].mesh.vertices[1],3,0,0),"quantization rejected atomically");
    }
    black::GltfSkinSourceV1 quantizedSkin;
    if(!quantizedSkin.Load((qr/"quantized_skin_morph.gltf").wstring(),error)) {
        std::cerr<<error<<'\n';++errors;
    } else {
        std::vector<black::DeformedSkinPartV1> qdeformed;
        check(quantizedSkin.DeformRest(qdeformed,error)&&qdeformed.size()==1&&
              point(qdeformed[0].worldMesh.vertices[0],1,0,.125f),"quantized inverse bind and default morph");
        check(quantizedSkin.SampleDeformed(0,1,qdeformed,error)&&
              point(qdeformed[0].worldMesh.vertices[0],2,0,.25f),"animated quantized signed morph before skin");
        check(quantizedSkin.SampleDeformed(0,2,qdeformed,error)&&
              point(qdeformed[0].worldMesh.vertices[0],3,0,.5f),"quantized rig end oracle");
        if(qdeformed.size()==1) {
            const auto& m=qdeformed[0].worldMesh;
            check(near(m.normals[0][1],64.f/std::hypot(64.f,110.f))&&
                  near(m.normals[1][1],80.f/std::hypot(80.f,110.f))&&m.tangents[1][3]==-1,
                  "sparse quantized morph direction, normalized after additive blend");
        }
    }
    const auto max=rests[0]+7.f*sums7[0];
    std::cout<<"8-influence animated fixture end vertex X = "<<max<<" metres\n";
    return errors?1:0;
}
