#include "gltf_import.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

void AppendU32(std::vector<std::uint8_t>& bytes,std::uint32_t value) {
    bytes.push_back(static_cast<std::uint8_t>(value));
    bytes.push_back(static_cast<std::uint8_t>(value>>8u));
    bytes.push_back(static_cast<std::uint8_t>(value>>16u));
    bytes.push_back(static_cast<std::uint8_t>(value>>24u));
}
void WriteU16(std::vector<std::uint8_t>& bytes,std::size_t at,std::uint16_t value) {
    bytes[at]=static_cast<std::uint8_t>(value);
    bytes[at+1u]=static_cast<std::uint8_t>(value>>8u);
}
void WriteF32(std::vector<std::uint8_t>& bytes,std::size_t at,float value) {
    const auto bits=std::bit_cast<std::uint32_t>(value);
    bytes[at]=static_cast<std::uint8_t>(bits);
    bytes[at+1u]=static_cast<std::uint8_t>(bits>>8u);
    bytes[at+2u]=static_cast<std::uint8_t>(bits>>16u);
    bytes[at+3u]=static_cast<std::uint8_t>(bits>>24u);
}

constexpr std::array<std::uint8_t,84> kBaseColorPng{
    0x89,0x50,0x4e,0x47,0x0d,0x0a,0x1a,0x0a,0x00,0x00,0x00,0x0d,
    0x49,0x48,0x44,0x52,0x00,0x00,0x00,0x02,0x00,0x00,0x00,0x02,
    0x08,0x06,0x00,0x00,0x00,0x72,0xb6,0x0d,0x24,0x00,0x00,0x00,0x1b,
    0x49,0x44,0x41,0x54,0x78,0x9c,0x63,0xe0,0x12,0x91,0xfb,0x7f,
    0x22,0xc5,0xe8,0x3f,0x03,0xc3,0x7f,0x87,0x86,0xff,0x0c,0x07,
    0xfe,0x03,0x00,0x3e,0x18,0x08,0x16,0x1d,0x49,0x2f,0x3b,0x00,
    0x00,0x00,0x00,0x49,0x45,0x4e,0x44,0xae,0x42,0x60,0x82};
constexpr std::array<std::uint8_t,16> kBaseColorPixels{
    10,20,30,255, 200,100,50,255,
    0,255,64,128, 255,0,192,255};

std::string MakeJson(std::uint32_t wrapS=33071u,std::uint32_t wrapT=10497u,
                     std::uint32_t texCoord=0u,bool outOfRangeIndex=false) {
    (void)outOfRangeIndex;
    const auto binBytes=104u+static_cast<std::uint32_t>(kBaseColorPng.size());
    std::string json=R"JSON({
"asset":{"version":"2.0"},
"buffers":[{"byteLength":)JSON";
    json+=std::to_string(binBytes);
    json+=R"JSON(}],
"bufferViews":[
{"buffer":0,"byteOffset":0,"byteLength":36},
{"buffer":0,"byteOffset":36,"byteLength":36},
{"buffer":0,"byteOffset":72,"byteLength":24},
{"buffer":0,"byteOffset":96,"byteLength":6},
{"buffer":0,"byteOffset":104,"byteLength":)JSON";
    json+=std::to_string(kBaseColorPng.size());
    json+=R"JSON(}
],
"accessors":[
{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},
{"bufferView":1,"componentType":5126,"count":3,"type":"VEC3"},
{"bufferView":2,"componentType":5126,"count":3,"type":"VEC2"},
{"bufferView":3,"componentType":5123,"count":3,"type":"SCALAR"}
],
"meshes":[{"primitives":[{"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2},"indices":3,"material":0}]}],
"materials":[{"pbrMetallicRoughness":{
"baseColorFactor":[0.5,0.25,1.0,1.0],
"metallicFactor":0.7,
"roughnessFactor":0.0,
"baseColorTexture":{"index":0,"texCoord":)JSON";
    json+=std::to_string(texCoord);
    json+=R"JSON(},
"metallicRoughnessTexture":{"index":1,"texCoord":0}
},"emissiveFactor":[0.25,0.5,1.0],
"emissiveTexture":{"index":2,"texCoord":0},
"alphaMode":"MASK","alphaCutoff":0.375,"doubleSided":true}],
"textures":[{"sampler":0,"source":0},{"sampler":1,"source":0},{"sampler":2,"source":0}],
"samplers":[{"wrapS":)JSON";
    json+=std::to_string(wrapS);
    json+=R"JSON(,"wrapT":)JSON";
    json+=std::to_string(wrapT);
    json+=R"JSON(},{"wrapS":10497,"wrapT":33071},{"wrapS":33071,"wrapT":33071}],
"images":[{"bufferView":4,"mimeType":"image/png"}]
})JSON";
    return json;
}

std::vector<std::uint8_t> MakeGlb(const std::string& json,bool outOfRangeIndex=false,
                                  bool extraUv1=false) {
    std::vector<std::uint8_t> bin(104u+kBaseColorPng.size()+(extraUv1?24u:0u),0u);
    constexpr std::array<float,9> positions{
        -0.75f,-0.5f,0.0f, 0.75f,-0.5f,0.0f, 0.0f,0.75f,0.0f};
    constexpr std::array<float,9> normals{
        0,0,1, 0,0,1, 0,0,1};
    // Constant authored UV hits the center of the top-left texel exactly;
    // this also makes the same fixture suitable for native renderer parity.
    constexpr std::array<float,6> uvs{
        0.25f,0.25f, 0.25f,0.25f, 0.25f,0.25f};
    for(std::size_t i=0;i<positions.size();++i) WriteF32(bin,i*4u,positions[i]);
    for(std::size_t i=0;i<normals.size();++i) WriteF32(bin,36u+i*4u,normals[i]);
    for(std::size_t i=0;i<uvs.size();++i) WriteF32(bin,72u+i*4u,uvs[i]);
    WriteU16(bin,96u,0u);
    WriteU16(bin,98u,1u);
    WriteU16(bin,100u,outOfRangeIndex?9u:2u);
    std::copy(kBaseColorPng.begin(),kBaseColorPng.end(),bin.begin()+104u);
    if(extraUv1) for(std::size_t i=0;i<3u;++i) {
        WriteF32(bin,188u+i*8u,.75f);
        WriteF32(bin,192u+i*8u,.125f);
    }

    std::vector<std::uint8_t> jsonBytes(json.begin(),json.end());
    while(jsonBytes.size()%4u) jsonBytes.push_back(' ');
    while(bin.size()%4u) bin.push_back(0u);
    const std::uint32_t total=static_cast<std::uint32_t>(
        12u+8u+jsonBytes.size()+8u+bin.size());

    std::vector<std::uint8_t> glb;
    glb.reserve(total);
    AppendU32(glb,0x46546c67u);
    AppendU32(glb,2u);
    AppendU32(glb,total);
    AppendU32(glb,static_cast<std::uint32_t>(jsonBytes.size()));
    AppendU32(glb,0x4e4f534au);
    glb.insert(glb.end(),jsonBytes.begin(),jsonBytes.end());
    AppendU32(glb,static_cast<std::uint32_t>(bin.size()));
    AppendU32(glb,0x004e4942u);
    glb.insert(glb.end(),bin.begin(),bin.end());
    return glb;
}

std::string MakeNormalJson(bool includeTangent=true,
                           std::uint32_t normalTexCoord=0u,
                           float normalScale=-0.75f) {
    const auto binBytes=152u+static_cast<std::uint32_t>(kBaseColorPng.size());
    std::string json=R"JSON({
"asset":{"version":"2.0"},
"buffers":[{"byteLength":)JSON";
    json+=std::to_string(binBytes);
    json+=R"JSON(}],
"bufferViews":[
{"buffer":0,"byteOffset":0,"byteLength":36},
{"buffer":0,"byteOffset":36,"byteLength":36},
{"buffer":0,"byteOffset":72,"byteLength":48},
{"buffer":0,"byteOffset":120,"byteLength":24},
{"buffer":0,"byteOffset":144,"byteLength":6},
{"buffer":0,"byteOffset":152,"byteLength":)JSON";
    json+=std::to_string(kBaseColorPng.size());
    json+=R"JSON(}
],
"accessors":[
{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},
{"bufferView":1,"componentType":5126,"count":3,"type":"VEC3"},
{"bufferView":2,"componentType":5126,"count":3,"type":"VEC4"},
{"bufferView":3,"componentType":5126,"count":3,"type":"VEC2"},
{"bufferView":4,"componentType":5123,"count":3,"type":"SCALAR"}
],
"meshes":[{"primitives":[{"attributes":{"POSITION":0,"NORMAL":1,)JSON";
    if(includeTangent) json+="\"TANGENT\":2,";
    json+=R"JSON("TEXCOORD_0":3},"indices":4,"material":0}]}],
"materials":[{"pbrMetallicRoughness":{
"baseColorFactor":[0.4,0.6,0.8,1.0],
"metallicFactor":0.2,
"roughnessFactor":0.6
},"normalTexture":{"index":0,"texCoord":)JSON";
    json+=std::to_string(normalTexCoord);
    json+=R"JSON(,"scale":)JSON";
    json+=std::to_string(normalScale);
    json+=R"JSON(}}],
"textures":[{"sampler":0,"source":0}],
"samplers":[{"wrapS":33071,"wrapT":33071}],
"images":[{"bufferView":5,"mimeType":"image/png"}]
})JSON";
    return json;
}

std::vector<std::uint8_t> MakeNormalGlb(
    const std::string& json,float tangentW=-1.0f) {
    std::vector<std::uint8_t> bin(
        152u+kBaseColorPng.size(),0u);
    constexpr std::array<float,9> positions{
        -0.75f,-0.5f,0.0f, 0.75f,-0.5f,0.0f, 0.0f,0.75f,0.0f};
    constexpr std::array<float,9> normals{
        0,0,1, 0,0,1, 0,0,1};
    constexpr std::array<float,6> uvs{
        0.25f,0.25f, 0.25f,0.25f, 0.25f,0.25f};
    for(std::size_t i=0;i<positions.size();++i)
        WriteF32(bin,i*4u,positions[i]);
    for(std::size_t i=0;i<normals.size();++i)
        WriteF32(bin,36u+i*4u,normals[i]);
    for(std::size_t vertex=0;vertex<3;++vertex) {
        WriteF32(bin,72u+vertex*16u+0u,1.0f);
        WriteF32(bin,72u+vertex*16u+4u,0.0f);
        WriteF32(bin,72u+vertex*16u+8u,0.0f);
        WriteF32(bin,72u+vertex*16u+12u,tangentW);
    }
    for(std::size_t i=0;i<uvs.size();++i)
        WriteF32(bin,120u+i*4u,uvs[i]);
    WriteU16(bin,144u,0u);
    WriteU16(bin,146u,1u);
    WriteU16(bin,148u,2u);
    std::copy(kBaseColorPng.begin(),kBaseColorPng.end(),bin.begin()+152u);

    std::vector<std::uint8_t> jsonBytes(json.begin(),json.end());
    while(jsonBytes.size()%4u) jsonBytes.push_back(' ');
    while(bin.size()%4u) bin.push_back(0u);
    const std::uint32_t total=static_cast<std::uint32_t>(
        12u+8u+jsonBytes.size()+8u+bin.size());
    std::vector<std::uint8_t> glb;
    glb.reserve(total);
    AppendU32(glb,0x46546c67u);
    AppendU32(glb,2u);
    AppendU32(glb,total);
    AppendU32(glb,static_cast<std::uint32_t>(jsonBytes.size()));
    AppendU32(glb,0x4e4f534au);
    glb.insert(glb.end(),jsonBytes.begin(),jsonBytes.end());
    AppendU32(glb,static_cast<std::uint32_t>(bin.size()));
    AppendU32(glb,0x004e4942u);
    glb.insert(glb.end(),bin.begin(),bin.end());
    return glb;
}

bool WriteFixture(const std::filesystem::path& path,const std::vector<std::uint8_t>& bytes) {
    std::ofstream out(path,std::ios::binary|std::ios::trunc);
    if(!out) return false;
    out.write(reinterpret_cast<const char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
    return static_cast<bool>(out);
}

bool Close(float a,float b) {
    return std::abs(a-b)<1.0e-6f;
}

} // namespace

int main() {
    int failures=0;
    const auto check=[&](bool condition,const char* label) {
        if(!condition) {
            ++failures;
            std::cerr<<"FAIL: "<<label<<"\n";
        }
    };

    const auto temp=std::filesystem::temp_directory_path()/"black_engine_h1_0c1";
    std::error_code ec;
    std::filesystem::create_directories(temp,ec);
    const auto validPath=temp/"material.glb";
    check(WriteFixture(validPath,MakeGlb(MakeJson())),
          "generated GLB fixture written");

    black::MeshData mesh;
    std::string error;
    const auto result=black::ImportGlbMeshV1(validPath.wstring(),mesh,error);
    check(result && error.empty(),"valid first-party GLB imports");
    check(mesh.vertices.size()==3 && mesh.indices==std::vector<std::uint32_t>({0,1,2}),
          "indexed triangle geometry imported");
    check(mesh.normals.size()==3 && mesh.texcoords0.size()==3 &&
          mesh.normals[1][2]==1.0f && mesh.texcoords0[2][0]==.25f &&
          mesh.texcoords0[2][1]==.25f,
          "NORMAL and TEXCOORD_0 remain vertex aligned");
    check(mesh.triangleMaterialIds==std::vector<std::uint32_t>({0u}),
          "primitive material maps to per-triangle material id");
    check(mesh.material && Close(mesh.material->baseColorFactor[0],.5f) &&
          Close(mesh.material->baseColorFactor[1],.25f) &&
          Close(mesh.material->metallicFactor,.7f) &&
          mesh.material->roughnessFactor==0.0f,
          "glTF PBR factors preserved including authored zero roughness");
    check(mesh.material &&
          mesh.material->wrapU==black::horizon::TextureAddressV1::Clamp &&
          mesh.material->wrapV==black::horizon::TextureAddressV1::Repeat,
          "glTF base-color sampler wrapS/wrapT map independently");
    check(mesh.material &&
          mesh.material->metallicRoughnessWrapU==
              black::horizon::TextureAddressV1::Repeat &&
          mesh.material->metallicRoughnessWrapV==
              black::horizon::TextureAddressV1::Clamp,
          "glTF metallic-roughness sampler remains independently authored");
    check(mesh.material &&
          mesh.material->emissiveWrapU==
              black::horizon::TextureAddressV1::Clamp &&
          mesh.material->emissiveWrapV==
              black::horizon::TextureAddressV1::Clamp,
          "glTF emissive sampler remains independently authored");
    check(mesh.pbrRoughness==.045f && mesh.material->roughnessFactor==0.0f,
          "runtime GGX floor does not overwrite authored roughness");
    check(result.baseColorImage.mimeType=="image/png" &&
          result.baseColorImage.bytes==
              std::vector<std::uint8_t>(kBaseColorPng.begin(),kBaseColorPng.end()),
          "embedded PNG payload remains available for diagnostics/ownership");
    check(mesh.material && mesh.material->baseColor.width==2 &&
          mesh.material->baseColor.height==2 &&
          mesh.material->baseColor.encoding==black::horizon::ColorEncodingV1::SRGB &&
          mesh.material->baseColor.rgba==
              std::vector<std::uint8_t>(kBaseColorPixels.begin(),kBaseColorPixels.end()),
          "H1.0C.2 decodes embedded glTF base-color PNG as authored sRGB RGBA8");
    check(mesh.material && mesh.material->metallicRoughness.width==2 &&
          mesh.material->metallicRoughness.height==2 &&
          mesh.material->metallicRoughness.encoding==
              black::horizon::ColorEncodingV1::Linear &&
          mesh.material->metallicRoughness.rgba==
              std::vector<std::uint8_t>(kBaseColorPixels.begin(),kBaseColorPixels.end()) &&
          result.metallicRoughnessImage.bytes==
              std::vector<std::uint8_t>(kBaseColorPng.begin(),kBaseColorPng.end()),
          "H1.0C.3 decodes packed metallic-roughness PNG as linear RGBA8");
    check(mesh.material &&
          mesh.material->alphaMode==black::horizon::AlphaModeV1::Mask &&
          Close(mesh.material->alphaCutoff,0.375f) &&
          mesh.material->doubleSided,
          "H1.0F.1 preserves core glTF MASK cutoff and doubleSided metadata");
    check(mesh.material &&
          mesh.material->emissiveFactor==
              std::array<float,3>{0.25f,0.5f,1.0f} &&
          mesh.material->emissive.width==2 &&
          mesh.material->emissive.height==2 &&
          mesh.material->emissive.encoding==
              black::horizon::ColorEncodingV1::SRGB &&
          mesh.material->emissive.rgba==
              std::vector<std::uint8_t>(kBaseColorPixels.begin(),kBaseColorPixels.end()) &&
          result.emissiveImage.bytes==
              std::vector<std::uint8_t>(kBaseColorPng.begin(),kBaseColorPng.end()),
          "H1.0E.1 preserves linear emissiveFactor and decodes emissiveTexture as sRGB");
    check(mesh.material && black::horizon::ValidateMaterialAssetV1(*mesh.material),
          "decoded GLB material feeds the existing validated MaterialAssetV1 contract");
    check(black::ValidateMeshAttributeStreams(mesh),
          "imported GLB satisfies MeshData attribute contract");

    const auto normalPath=temp/"normal-map.glb";
    check(WriteFixture(normalPath,MakeNormalGlb(MakeNormalJson())),
          "H1.0D.1 normal-map GLB fixture written");
    black::MeshData normalMesh;
    const auto normalResult=
        black::ImportGlbMeshV1(normalPath.wstring(),normalMesh,error);
    check(normalResult && error.empty(),
          "H1.0D.1 authored-tangent normal-map GLB imports");
    check(normalMesh.tangents.size()==3 &&
          normalMesh.tangents[0]==black::MeshTangent{1,0,0,-1} &&
          normalMesh.tangents[2]==black::MeshTangent{1,0,0,-1},
          "glTF TANGENT VEC4 xyz/handedness preserved");
    check(normalMesh.material &&
          Close(normalMesh.material->normalScale,-0.75f) &&
          normalMesh.material->normalWrapU==
              black::horizon::TextureAddressV1::Clamp &&
          normalMesh.material->normalWrapV==
              black::horizon::TextureAddressV1::Clamp,
          "normalTexture scale and independent sampler preserved");
    check(normalMesh.material &&
          normalMesh.material->normalMap.width==2 &&
          normalMesh.material->normalMap.height==2 &&
          normalMesh.material->normalMap.encoding==
              black::horizon::ColorEncodingV1::Linear &&
          normalMesh.material->normalMap.rgba==
              std::vector<std::uint8_t>(
                  kBaseColorPixels.begin(),kBaseColorPixels.end()) &&
          normalResult.normalImage.bytes==
              std::vector<std::uint8_t>(
                  kBaseColorPng.begin(),kBaseColorPng.end()),
          "normalTexture PNG is decoded as linear RGBA8 with encoded ownership");
    check(black::ValidateMeshAttributeStreams(normalMesh),
          "normal-mapped imported mesh satisfies tangent/material contract");

    // glTF defaults are metallic=1, roughness=1 when the PBR object/factors
    // are absent. Remove the material payload but keep primitive material.
    std::string defaults=MakeJson();
    const auto pbrStart=defaults.find("\"pbrMetallicRoughness\"");
    check(pbrStart!=std::string::npos,"fixture PBR key found");
    if(pbrStart!=std::string::npos) {
        // Construct a simpler valid default-material document directly.
        defaults=R"JSON({
"asset":{"version":"2.0"},"buffers":[{"byteLength":188}],
"bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":36},{"buffer":0,"byteOffset":72,"byteLength":24},{"buffer":0,"byteOffset":96,"byteLength":6},{"buffer":0,"byteOffset":104,"byteLength":84}],
"accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},{"bufferView":1,"componentType":5126,"count":3,"type":"VEC3"},{"bufferView":2,"componentType":5126,"count":3,"type":"VEC2"},{"bufferView":3,"componentType":5123,"count":3,"type":"SCALAR"}],
"meshes":[{"primitives":[{"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2},"indices":3,"material":0}]}],
"materials":[{}]
})JSON";
        const auto defaultPath=temp/"defaults.glb";
        check(WriteFixture(defaultPath,MakeGlb(defaults)),
              "default-material GLB written");
        black::MeshData defaultMesh;
        const auto defaultResult=
            black::ImportGlbMeshV1(defaultPath.wstring(),defaultMesh,error);
        check(defaultResult && defaultMesh.material &&
              defaultMesh.material->metallicFactor==1.0f &&
              defaultMesh.material->roughnessFactor==1.0f &&
              defaultMesh.material->baseColorFactor==
                  std::array<float,4>{1,1,1,1} &&
              defaultMesh.material->alphaMode==
                  black::horizon::AlphaModeV1::Opaque &&
              Close(defaultMesh.material->alphaCutoff,0.5f) &&
              !defaultMesh.material->doubleSided,
              "glTF metallic-roughness and alpha/raster defaults honored");
    }

    // Fail-closed and transactional: unsupported mirrored repeat must not
    // mutate an existing mesh or leak the pending image payload.
    black::MeshData sentinel;
    sentinel.vertices.resize(1);
    sentinel.vertices[0].position[0]=42.0f;
    const auto missingTangentPath=temp/"normal-no-tangent.glb";
    check(WriteFixture(
              missingTangentPath,
              MakeNormalGlb(MakeNormalJson(false))),
          "normal-map fixture without authored TANGENT written");
    const auto missingTangent=
        black::ImportGlbMeshV1(missingTangentPath.wstring(),sentinel,error);
    check(!missingTangent &&
          missingTangent.error==black::GlbImportError::unsupportedFeature &&
          sentinel.vertices.size()==1 &&
          sentinel.vertices[0].position[0]==42.0f,
          "normalTexture without authored tangent basis fails transactionally");

    const auto badTangentPath=temp/"normal-bad-tangent-w.glb";
    check(WriteFixture(
              badTangentPath,
              MakeNormalGlb(MakeNormalJson(),0.0f)),
          "invalid tangent handedness fixture written");
    const auto badTangent=
        black::ImportGlbMeshV1(badTangentPath.wstring(),sentinel,error);
    check(!badTangent &&
          badTangent.error==black::GlbImportError::inconsistentAttributes &&
          sentinel.vertices[0].position[0]==42.0f,
          "TANGENT w outside +/-1 fails transactionally");

    const auto normalUv1Path=temp/"normal-uv1.glb";
    check(WriteFixture(
              normalUv1Path,
              MakeNormalGlb(MakeNormalJson(true,1u))),
          "normalTexture TEXCOORD_1 fixture written");
    const auto normalUv1=
        black::ImportGlbMeshV1(normalUv1Path.wstring(),sentinel,error);
    check(!normalUv1 &&
          normalUv1.error==black::GlbImportError::inconsistentAttributes &&
          sentinel.vertices[0].position[0]==42.0f,
          "normalTexture selecting absent TEXCOORD_1 fails transactionally");

    std::string badEmissiveFactorJson=MakeJson();
    const std::string emissiveFactorMarker=
        "\"emissiveFactor\":[0.25,0.5,1.0]";
    const auto emissiveFactorAt=
        badEmissiveFactorJson.find(emissiveFactorMarker);
    check(emissiveFactorAt!=std::string::npos,
          "emissiveFactor fixture marker found");
    if(emissiveFactorAt!=std::string::npos)
        badEmissiveFactorJson.replace(
            emissiveFactorAt,emissiveFactorMarker.size(),
            "\"emissiveFactor\":[1.25,0.5,1.0]");
    const auto badEmissiveFactorPath=temp/"bad-emissive-factor.glb";
    check(WriteFixture(
              badEmissiveFactorPath,MakeGlb(badEmissiveFactorJson)),
          "out-of-range emissiveFactor fixture written");
    const auto badEmissiveFactor=black::ImportGlbMeshV1(
        badEmissiveFactorPath.wstring(),sentinel,error);
    check(!badEmissiveFactor &&
          badEmissiveFactor.error==black::GlbImportError::malformedJson &&
          sentinel.vertices[0].position[0]==42.0f,
          "core emissiveFactor outside [0,1] fails transactionally");

    std::string emissiveUv1Json=MakeJson();
    const std::string emissiveTextureMarker=
        "\"emissiveTexture\":{\"index\":2,\"texCoord\":0}";
    const auto emissiveTextureAt=
        emissiveUv1Json.find(emissiveTextureMarker);
    check(emissiveTextureAt!=std::string::npos,
          "emissiveTexture fixture marker found");
    if(emissiveTextureAt!=std::string::npos)
        emissiveUv1Json.replace(
            emissiveTextureAt,emissiveTextureMarker.size(),
            "\"emissiveTexture\":{\"index\":2,\"texCoord\":1}");
    const auto emissiveUv1Path=temp/"emissive-uv1.glb";
    check(WriteFixture(emissiveUv1Path,MakeGlb(emissiveUv1Json)),
          "emissiveTexture TEXCOORD_1 fixture written");
    const auto emissiveUv1=black::ImportGlbMeshV1(
        emissiveUv1Path.wstring(),sentinel,error);
    check(!emissiveUv1 &&
          emissiveUv1.error==black::GlbImportError::unsupportedFeature &&
          sentinel.vertices[0].position[0]==42.0f,
          "emissiveTexture TEXCOORD_1 fails transactionally");

    std::string blendJson=MakeJson();
    const std::string maskModeMarker="\"alphaMode\":\"MASK\"";
    const auto blendAt=blendJson.find(maskModeMarker);
    check(blendAt!=std::string::npos,"alphaMode MASK fixture marker found");
    if(blendAt!=std::string::npos)
        blendJson.replace(blendAt,maskModeMarker.size(),
                          "\"alphaMode\":\"BLEND\"");
    const std::string doubleTrueMarker="\"doubleSided\":true";
    const auto doubleFalseAt=blendJson.find(doubleTrueMarker);
    if(doubleFalseAt!=std::string::npos)
        blendJson.replace(doubleFalseAt,doubleTrueMarker.size(),
                          "\"doubleSided\":false");
    const auto blendPath=temp/"blend-material.glb";
    check(WriteFixture(blendPath,MakeGlb(blendJson)),
          "BLEND alpha fixture written");
    black::MeshData blendMesh;
    const auto blendResult=black::ImportGlbMeshV1(
        blendPath.wstring(),blendMesh,error);
    check(blendResult && blendMesh.material &&
          blendMesh.material->alphaMode==black::horizon::AlphaModeV1::Blend &&
          !blendMesh.material->doubleSided &&
          Close(blendMesh.material->alphaCutoff,0.375f),
          "H1.0F.1 BLEND mode and single-sided metadata import");

    std::string badAlphaModeJson=MakeJson();
    const auto badModeAt=badAlphaModeJson.find(maskModeMarker);
    if(badModeAt!=std::string::npos)
        badAlphaModeJson.replace(badModeAt,maskModeMarker.size(),
                                 "\"alphaMode\":\"DISSOLVE\"");
    const auto badAlphaModePath=temp/"bad-alpha-mode.glb";
    check(WriteFixture(badAlphaModePath,MakeGlb(badAlphaModeJson)),
          "invalid alphaMode fixture written");
    const auto badAlphaMode=black::ImportGlbMeshV1(
        badAlphaModePath.wstring(),sentinel,error);
    check(!badAlphaMode &&
          badAlphaMode.error==black::GlbImportError::malformedJson &&
          sentinel.vertices[0].position[0]==42.0f,
          "unknown core alphaMode fails transactionally");

    std::string badCutoffJson=MakeJson();
    const std::string cutoffMarker="\"alphaCutoff\":0.375";
    const auto cutoffAt=badCutoffJson.find(cutoffMarker);
    if(cutoffAt!=std::string::npos)
        badCutoffJson.replace(cutoffAt,cutoffMarker.size(),
                              "\"alphaCutoff\":1.25");
    const auto badCutoffPath=temp/"bad-alpha-cutoff.glb";
    check(WriteFixture(badCutoffPath,MakeGlb(badCutoffJson)),
          "out-of-range alphaCutoff fixture written");
    const auto badCutoff=black::ImportGlbMeshV1(
        badCutoffPath.wstring(),sentinel,error);
    check(!badCutoff &&
          badCutoff.error==black::GlbImportError::malformedJson &&
          sentinel.vertices[0].position[0]==42.0f,
          "alphaCutoff outside bounded [0,1] contract fails transactionally");

    std::string badDoubleJson=MakeJson();
    const auto badDoubleAt=badDoubleJson.find(doubleTrueMarker);
    if(badDoubleAt!=std::string::npos)
        badDoubleJson.replace(badDoubleAt,doubleTrueMarker.size(),
                              "\"doubleSided\":1");
    const auto badDoublePath=temp/"bad-double-sided.glb";
    check(WriteFixture(badDoublePath,MakeGlb(badDoubleJson)),
          "non-boolean doubleSided fixture written");
    const auto badDouble=black::ImportGlbMeshV1(
        badDoublePath.wstring(),sentinel,error);
    check(!badDouble &&
          badDouble.error==black::GlbImportError::malformedJson &&
          sentinel.vertices[0].position[0]==42.0f,
          "non-boolean doubleSided fails transactionally");

    const auto mirroredPath=temp/"mirrored.glb";
    check(WriteFixture(mirroredPath,MakeGlb(MakeJson(33648u,10497u))),
          "mirrored-repeat fixture written");
    const auto mirrored=
        black::ImportGlbMeshV1(mirroredPath.wstring(),sentinel,error);
    check(!mirrored &&
          mirrored.error==black::GlbImportError::unsupportedFeature &&
          sentinel.vertices.size()==1 && sentinel.vertices[0].position[0]==42.0f &&
          !mirrored.baseColorImage,
          "unsupported mirrored repeat fails without output mutation");

    const auto uv1Path=temp/"uv1.glb";
    check(WriteFixture(uv1Path,MakeGlb(MakeJson(33071u,10497u,1u))),
          "TEXCOORD_1 fixture written");
    const auto uv1=black::ImportGlbMeshV1(uv1Path.wstring(),sentinel,error);
    check(!uv1 && uv1.error==black::GlbImportError::unsupportedFeature &&
          sentinel.vertices[0].position[0]==42.0f,
          "unsupported baseColor TEXCOORD_1 fails transactionally");

    // KHR_texture_transform: scale, then rotate, then offset. All sampled
    // maps deliberately use one chart and one mapping in this native lane.
    const std::string transformMarker="\"texCoord\":0";
    const auto withTextureTransform=[&](std::string json,const std::string& transform,
                                        bool required=true,bool declared=true) {
        if(declared)json.insert(json.find('{')+1u,
            required ? R"("extensionsUsed":["KHR_texture_transform"],"extensionsRequired":["KHR_texture_transform"],)"
                     : R"("extensionsUsed":["KHR_texture_transform"],)");
        const std::string extension=",\"extensions\":{\"KHR_texture_transform\":"+transform+"}";
        std::size_t at=0;
        while((at=json.find(transformMarker,at))!=std::string::npos) {
            at+=transformMarker.size();json.insert(at,extension);at+=extension.size();
        }
        return json;
    };
    const auto transformPath=temp/"texture-transform.glb";
    const auto importTransform=[&](const std::string& json,black::MeshData& target,
                                    bool extraUv1=false) {
        return WriteFixture(transformPath,MakeGlb(json,false,extraUv1))&&
               bool(black::ImportGlbMeshV1(transformPath.wstring(),target,error));
    };
    black::MeshData transformedMesh;
    const auto commonTransform=R"({"offset":[0.125,0.25],"scale":[2,-4],"rotation":1.5707963267948966})";
    auto commonJson=withTextureTransform(MakeJson(),commonTransform);
    check(importTransform(commonJson,transformedMesh)&&transformedMesh.texcoords0.size()==3u&&
          std::all_of(transformedMesh.texcoords0.begin(),transformedMesh.texcoords0.end(),
                      [](const auto& uv){return Close(uv[0],1.125f)&&Close(uv[1],.75f);})&&
          transformedMesh.material&&transformedMesh.material->baseColor.width==2&&
          transformedMesh.material->metallicRoughness.width==2&&
          transformedMesh.material->emissive.width==2,
          "shared texture transform composes signed scale, CCW rotation and offset for all maps");
    check(importTransform(withTextureTransform(MakeJson(),"{}",false),transformedMesh)&&
          transformedMesh.texcoords0[0]==black::MeshTexcoord{.25f,.25f},
          "optional extension uses identity defaults when fields are absent");

    const auto addSecondUv=[&](std::string json) {
        const auto sizeAt=json.find("\"byteLength\":188");
        check(sizeAt!=std::string::npos,"secondary UV binary size marker");
        if(sizeAt!=std::string::npos)json.replace(sizeAt,16u,"\"byteLength\":212");
        const auto viewAt=json.find("],",json.find("\"bufferViews\""));
        json.insert(viewAt,R"(,{"buffer":0,"byteOffset":188,"byteLength":24})");
        const auto accessorAt=json.find("],",json.find("\"accessors\""));
        json.insert(accessorAt,R"(,{"bufferView":5,"componentType":5126,"count":3,"type":"VEC2"})");
        const std::string uv0="\"TEXCOORD_0\":2";
        const auto attrAt=json.find(uv0);
        json.insert(attrAt+uv0.size(),",\"TEXCOORD_1\":4");
        return json;
    };
    auto coreSecondUv=addSecondUv(MakeJson());
    std::size_t chartAt=0;
    while ((chartAt=coreSecondUv.find(transformMarker,chartAt))!=std::string::npos) {
        coreSecondUv.replace(chartAt,transformMarker.size(),"\"texCoord\":1");
        chartAt+=transformMarker.size();
    }
    check(importTransform(coreSecondUv,transformedMesh,true)&&
          transformedMesh.texcoords0[0]==black::MeshTexcoord{.75f,.125f},
          "core textureInfo selects authored TEXCOORD_1 chart without extension, validates unused UV0");
    auto secondUvJson=addSecondUv(withTextureTransform(MakeJson(),
        R"({"texCoord":1,"scale":[2,1],"offset":[0.125,0.25]})",false));
    check(importTransform(secondUvJson,transformedMesh,true)&&
          Close(transformedMesh.texcoords0[0][0],1.625f)&&
          Close(transformedMesh.texcoords0[0][1],.375f),
          "extension overrides core TEXCOORD_0 and bakes independent TEXCOORD_1 data");
    auto missingFallback=secondUvJson;
    const std::string fallbackAttr="\"TEXCOORD_0\":2,";
    missingFallback.erase(missingFallback.find(fallbackAttr),fallbackAttr.size());
    check(!importTransform(missingFallback,sentinel,true)&&sentinel.vertices[0].position[0]==42.f,
          "optional extension without its declared fallback chart is rejected transactionally");
    auto requiredNoFallback=addSecondUv(withTextureTransform(MakeJson(),
        R"({"texCoord":1,"scale":[2,1],"offset":[0.125,0.25]})",true));
    requiredNoFallback.erase(requiredNoFallback.find(fallbackAttr),fallbackAttr.size());
    check(importTransform(requiredNoFallback,transformedMesh,true)&&
          Close(transformedMesh.texcoords0[0][0],1.625f),
          "required extension can omit unavailable legacy fallback chart");

    auto divergent=commonJson;
    const auto lastTransform=divergent.rfind(commonTransform);
    divergent.replace(lastTransform,std::string(commonTransform).size(),R"({"offset":[0,0]})");
    check(!importTransform(divergent,sentinel)&&sentinel.vertices[0].position[0]==42.f,
          "different per-map transforms are rejected without dropping material fidelity");
    for(const std::string bad:{R"({"scale":[1]})",R"({"rotation":"not-a-number"})",
                               R"({"texCoord":2})",R"({"scale":[1e300,1]})"}) {
        check(!importTransform(withTextureTransform(MakeJson(),bad),sentinel)&&
              sentinel.vertices[0].position[0]==42.f,
              "malformed, unsupported or overflowing texture transforms fail transactionally");
    }
    check(!importTransform(withTextureTransform(MakeJson(),"{}",false,false),sentinel)&&
          sentinel.vertices[0].position[0]==42.f,
          "used texture transform must be declared");

    // For a normal map this is only a UV sampling transform. Preserve the
    // source-authored tangent basis, exactly as runtime shader sampling would.
    const auto normalTransformPath=temp/"normal-transform.glb";
    check(WriteFixture(normalTransformPath,MakeNormalGlb(withTextureTransform(
        MakeNormalJson(),commonTransform)))&&
        black::ImportGlbMeshV1(normalTransformPath.wstring(),transformedMesh,error)&&
        !transformedMesh.tangents.empty()&&
        transformedMesh.tangents.front()==black::MeshTangent{1.f,0.f,0.f,-1.f}&&
        transformedMesh.material&&transformedMesh.material->normalMap.width==2u,
        "normal texture transform affects sampling without rewriting the authored TBN frame");

    const auto badIndexPath=temp/"bad-index.glb";
    check(WriteFixture(badIndexPath,MakeGlb(MakeJson(),true)),
          "bad-index fixture written");
    const auto badIndex=
        black::ImportGlbMeshV1(badIndexPath.wstring(),sentinel,error);
    check(!badIndex &&
          badIndex.error==black::GlbImportError::inconsistentAttributes &&
          sentinel.vertices[0].position[0]==42.0f,
          "out-of-range primitive index fails transactionally");

    std::string jpegJson=MakeJson();
    const auto mimeAt=jpegJson.find("image/png");
    check(mimeAt!=std::string::npos,"PNG mime fixture marker found");
    if(mimeAt!=std::string::npos) jpegJson.replace(mimeAt,9u,"image/jpeg");
    const auto jpegPath=temp/"jpeg-not-yet.glb";
    check(WriteFixture(jpegPath,MakeGlb(jpegJson)),"JPEG fixture written");
    const auto jpegResult=
        black::ImportGlbMeshV1(jpegPath.wstring(),sentinel,error);
    check(!jpegResult &&
          jpegResult.error==black::GlbImportError::invalidReference &&
          sentinel.vertices[0].position[0]==42.0f,
          "MIME mismatch must not decode PNG bytes as JPEG");

    std::string colorJson=MakeJson();
    const std::string positionMarker="\"POSITION\":0,";
    const auto colorAt=colorJson.find(positionMarker);
    check(colorAt!=std::string::npos,"attribute fixture marker found");
    if(colorAt!=std::string::npos)
        colorJson.insert(colorAt+positionMarker.size(),"\"TEXCOORD_1\":0,");
    const auto colorPath=temp/"unsupported-semantic.glb";
    check(WriteFixture(colorPath,MakeGlb(colorJson)),"unsupported TEXCOORD_1 fixture written");
    const auto colorResult=
        black::ImportGlbMeshV1(colorPath.wstring(),sentinel,error);
    check(!colorResult &&
          colorResult.error==black::GlbImportError::unsupportedFeature &&
          sentinel.vertices[0].position[0]==42.0f,
          "unsupported vertex semantic is never silently ignored");

    std::string aoJson=MakeJson();
    const auto aoAt=aoJson.find(positionMarker);
    check(aoAt!=std::string::npos,"AO attribute fixture marker");
    aoJson.insert(aoAt+positionMarker.size(),"\"_BLACK_AO\":1,");
    const auto aoBadPath=temp/"invalid-vertex-ao.glb";
    check(WriteFixture(aoBadPath,MakeGlb(aoJson)),"invalid AO fixture");
    check(!black::ImportGlbMeshV1(aoBadPath.wstring(),sentinel,error)&&
          sentinel.vertices[0].position[0]==42.0f,"non-grayscale AO rejected transactionally");
    auto aoGlb=MakeGlb(aoJson);
    const auto jsonSize=std::size_t(aoGlb[12])|(std::size_t(aoGlb[13])<<8)|
        (std::size_t(aoGlb[14])<<16)|(std::size_t(aoGlb[15])<<24);
    for(unsigned i=0;i<9;++i)WriteF32(aoGlb,28+jsonSize+36+i*4,.577350269f);
    const auto aoPath=temp/"vertex-ao.glb";
    check(WriteFixture(aoPath,aoGlb),"valid AO fixture");
    black::MeshData aoMesh;
    check(bool(black::ImportGlbMeshV1(aoPath.wstring(),aoMesh,error))&&
          aoMesh.material&&aoMesh.material->bakedVertexOcclusionV1&&
          aoMesh.vertices.size()==3&&aoMesh.vertices[0].color[0]==.577350269f,
          "valid custom AO stream imported");
    auto corruptPng=MakeGlb(MakeJson());
    const auto pngAt=std::search(corruptPng.begin(),corruptPng.end(),
        kBaseColorPng.begin(),kBaseColorPng.end());
    check(pngAt!=corruptPng.end(),"embedded PNG located in GLB fixture");
    if(pngAt!=corruptPng.end()) *(pngAt+50)^=0x01u;
    const auto corruptPngPath=temp/"corrupt-png.glb";
    check(WriteFixture(corruptPngPath,corruptPng),"corrupt PNG fixture written");
    const auto corruptPngResult=
        black::ImportGlbMeshV1(corruptPngPath.wstring(),sentinel,error);
    check(!corruptPngResult &&
          corruptPngResult.error==black::GlbImportError::malformedContainer &&
          sentinel.vertices[0].position[0]==42.0f &&
          !corruptPngResult.baseColorImage,
          "embedded PNG checksum failure is transactional");

    auto misalignedChunk=MakeGlb(MakeJson());
    misalignedChunk[12u]=static_cast<std::uint8_t>(misalignedChunk[12u]+1u);
    const auto misalignedPath=temp/"misaligned-chunk.glb";
    check(WriteFixture(misalignedPath,misalignedChunk),"misaligned chunk fixture written");
    const auto misalignedResult=
        black::ImportGlbMeshV1(misalignedPath.wstring(),sentinel,error);
    check(!misalignedResult &&
          misalignedResult.error==black::GlbImportError::malformedContainer &&
          sentinel.vertices[0].position[0]==42.0f,
          "misaligned GLB chunk length rejected before parsing payload");

    auto badHeader=MakeGlb(MakeJson());
    badHeader[0]=0;
    const auto badHeaderPath=temp/"bad-header.glb";
    check(WriteFixture(badHeaderPath,badHeader),"bad-header fixture written");
    const auto badHeaderResult=
        black::ImportGlbMeshV1(badHeaderPath.wstring(),sentinel,error);
    check(!badHeaderResult &&
          badHeaderResult.error==black::GlbImportError::malformedContainer,
          "corrupt GLB header rejected");

    auto textualJson=MakeJson();
    const auto binMarker=textualJson.find("\"byteLength\"");
    textualJson.insert(binMarker,"\"uri\":\"mesh%20payload.bin\",");
    const auto embedded=MakeGlb(MakeJson());
    const std::size_t jsonLength=std::size_t(embedded[12])|
        (std::size_t(embedded[13])<<8)|(std::size_t(embedded[14])<<16)|
        (std::size_t(embedded[15])<<24);
    const std::vector<std::uint8_t> sidecar(embedded.begin()+28+jsonLength,embedded.end());
    check(WriteFixture(temp/"mesh payload.bin",sidecar),"glTF local BIN fixture");
    const auto textualPath=temp/"external.gltf";
    auto writeJson=[&](const std::string& json) {
        return WriteFixture(textualPath,{json.begin(),json.end()});
    };
    check(writeJson(textualJson),"glTF local URI fixture");
    black::MeshData textualMesh;
    const auto textualResult=black::ImportGltfMeshV1(textualPath.wstring(),textualMesh,error);
    check(bool(textualResult)&&textualMesh.indices.size()==3&&textualMesh.material&&
          textualMesh.material->baseColor.rgba.size()==16,
          "text glTF preserves geometry and bufferView PNG");
    check(WriteFixture(temp/"test.png",{kBaseColorPng.begin(),kBaseColorPng.end()}),
          "glTF local PNG fixture");
    const std::string embeddedImage="\"bufferView\":4,\"mimeType\":\"image/png\"";
    const auto imageAt=textualJson.find(embeddedImage);
    textualJson.replace(imageAt,embeddedImage.size(),"\"uri\":\"test.png\"");
    check(writeJson(textualJson),"glTF standalone PNG fixture");
    check(bool(black::ImportGltfMeshV1(textualPath.wstring(),textualMesh,error))&&
          textualMesh.material->baseColor.rgba[0]==10,
          "text glTF supports a local PNG URI");
    auto base64=[](const std::vector<std::uint8_t>& bytes) {
        constexpr char table[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string out;
        for(std::size_t i=0;i<bytes.size();i+=3) {
            const unsigned b=bytes[i], c=i+1<bytes.size()?bytes[i+1]:0u,
                d=i+2<bytes.size()?bytes[i+2]:0u;
            out+=table[b>>2]; out+=table[((b&3u)<<4)|(c>>4)];
            out+=i+1<bytes.size()?table[((c&15u)<<2)|(d>>6)]:'=';
            out+=i+2<bytes.size()?table[d&63u]:'=';
        }
        return out;
    };
    auto dataJson=textualJson;
    dataJson.replace(dataJson.find("test.png"),8,
        "data:image/png;base64,"+base64({kBaseColorPng.begin(),kBaseColorPng.end()}));
    // GLB image dependencies obey the same root-contained resolver as JSON glTF.
    auto glbImageJson=MakeJson();
    const auto glbImageAt=glbImageJson.find(embeddedImage);
    check(glbImageAt!=std::string::npos,"GLB external image marker");
    if(glbImageAt!=std::string::npos) {
        const auto imageGlbPath=temp/"external-image.glb";
        auto local=glbImageJson;
        local.replace(glbImageAt,embeddedImage.size(),"\"uri\":\"test.png\"");
        check(WriteFixture(imageGlbPath,MakeGlb(local))&&
              bool(black::ImportGlbMeshV1(imageGlbPath.wstring(),textualMesh,error))&&
              textualMesh.material&&textualMesh.material->baseColor.rgba[0]==10,
              "GLB accepts local PNG URI");
        auto embeddedData=glbImageJson;
        embeddedData.replace(glbImageAt,embeddedImage.size(),
            "\"uri\":\"data:image/png;base64,"+base64({kBaseColorPng.begin(),kBaseColorPng.end()})+"\"");
        check(WriteFixture(imageGlbPath,MakeGlb(embeddedData))&&
              bool(black::ImportGlbMeshV1(imageGlbPath.wstring(),textualMesh,error))&&
              textualMesh.material&&textualMesh.material->baseColor.rgba[0]==10,
              "GLB accepts PNG data URI");
        auto escaping=glbImageJson;
        escaping.replace(glbImageAt,embeddedImage.size(),"\"uri\":\"../test.png\"");
        check(WriteFixture(imageGlbPath,MakeGlb(escaping))&&
              !black::ImportGlbMeshV1(imageGlbPath.wstring(),sentinel,error)&&
              sentinel.vertices[0].position[0]==42.0f,
              "GLB escaping image rejected without publishing mesh");
    }
    const std::string relativeBin="mesh%20payload.bin";
    dataJson.replace(dataJson.find(relativeBin),relativeBin.size(),
        "data:application/octet-stream;base64,"+base64(sidecar));
    check(writeJson(dataJson),"glTF data URI fixture");
    check(bool(black::ImportGltfMeshV1(textualPath.wstring(),textualMesh,error))&&
          textualMesh.indices.size()==3&&textualMesh.material->baseColor.rgba[0]==10,
          "text glTF supports base64 mesh and image data");
    for(const std::string invalidUri:{"../mesh.bin","%2e%2e/mesh.bin","https://example.invalid/mesh.bin",
                                      "data:application/octet-stream;base64,AB=="}) {
        auto invalid=textualJson;
        invalid.replace(invalid.find(relativeBin),relativeBin.size(),invalidUri);
        check(writeJson(invalid),"invalid dependency URI fixture");
        check(!black::ImportGltfMeshV1(textualPath.wstring(),sentinel,error)&&
              sentinel.vertices[0].position[0]==42.0f,
              "invalid glTF dependency fails transactionally");
    }

    // Exercise recursive member storage via both container entry points.
    // Unknown extras are syntactically parsed, but do not alter mesh data.
    const std::string nestedExtras=R"JSON("extras":{"nested":[{"same":1},{"same":2},{"object":{"leaf":[true,null,"value"]}}]},)JSON";
    auto addRootMember=[](std::string json,const std::string& member) {
        json.insert(json.find('{')+1u,member);
        return json;
    };
    const auto nestedGlbPath=temp/"nested-object.glb";
    const auto nestedGltf=addRootMember(textualJson,nestedExtras);
    check(WriteFixture(nestedGlbPath,MakeGlb(addRootMember(MakeJson(),nestedExtras))),
          "nested object GLB fixture");
    check(bool(black::ImportGlbMeshV1(nestedGlbPath.wstring(),textualMesh,error))&&
          textualMesh.indices.size()==3,"nested object/array GLB parses");
    check(writeJson(nestedGltf)&&
          bool(black::ImportGltfMeshV1(textualPath.wstring(),textualMesh,error))&&
          textualMesh.indices.size()==3,"nested object/array glTF parses");

    // GLB JSON and text glTF both require well-formed UTF-8. Unknown
    // metadata is still JSON, and both raw and escaped Unicode are accepted.
    const auto unicodeGlb=temp/"unicode-metadata.glb";
    const std::string validUnicode=std::string("\"extras\":{\"")+ "\xc3\xa9"+
        "\":\"\xd8\xb3\xe2\x98\x83\xf0\x9f\x8c\x8d\",\"escaped\":\"\\u00e9\\ud83c\\udf0d\"},";
    check(WriteFixture(unicodeGlb,MakeGlb(addRootMember(MakeJson(),validUnicode)))&&
          bool(black::ImportGlbMeshV1(unicodeGlb.wstring(),textualMesh,error))&&textualMesh.indices.size()==3,
          "raw and escaped multilingual GLB metadata accepted");
    check(writeJson(addRootMember(textualJson,validUnicode))&&
          bool(black::ImportGltfMeshV1(textualPath.wstring(),textualMesh,error))&&textualMesh.indices.size()==3,
          "raw and escaped multilingual text glTF metadata accepted");
    // A few small encoding mistakes in ordinary metadata. Both public
    // import paths reject the malformed JSON without replacing caller data.
    const std::array<std::string,7> invalidText{
        std::string(1,static_cast<char>(0xe9)), // legacy single-byte accented character
        std::string("\xe2\x98",2), // truncated multibyte character
        std::string("\x80",1), // stray continuation
        std::string("\xc2",1)+"A", // incomplete sequence before ASCII
        std::string("\xc1\x81",2), // non-shortest encoding
        std::string("\xed\xa0\x80",3), // not a Unicode scalar value
        std::string("\xf4\x90\x80\x80",4) // outside Unicode range
    };
    for(const auto& invalid:invalidText)for(bool asKey:{false,true}){
        const auto extras=asKey?"\"extras\":{\""+invalid+"\":\"label\"},"
                               :"\"extras\":{\"label\":\""+invalid+"\"},";
        check(WriteFixture(unicodeGlb,MakeGlb(addRootMember(MakeJson(),extras))),
              "invalid encoding GLB fixture written");
        auto glbTarget=sentinel;
        const auto badGlb=black::ImportGlbMeshV1(unicodeGlb.wstring(),glbTarget,error);
        check(!badGlb&&badGlb.error==black::GlbImportError::malformedJson&&
              glbTarget.vertices[0].position[0]==42.f,"invalid UTF-8 GLB metadata rejected transactionally");
        check(writeJson(addRootMember(textualJson,extras)),"invalid encoding text fixture written");
        auto textTarget=sentinel;
        const auto badText=black::ImportGltfMeshV1(textualPath.wstring(),textTarget,error);
        check(!badText&&badText.error==black::GlbImportError::malformedJson&&
              textTarget.vertices[0].position[0]==42.f,"invalid UTF-8 glTF metadata rejected transactionally");
    }

    // An unsupported optional declaration is not a silent full-fidelity
    // success; a valid core fallback imports with a bounded warning.
    const std::string optional=R"JSON("extensionsUsed":["VENDOR_test_optional"],"extensions":{"VENDOR_test_optional":{}},)JSON";
    const std::string required=R"JSON("extensionsUsed":["VENDOR_test_optional"],"extensionsRequired":["VENDOR_test_optional"],"extensions":{"VENDOR_test_optional":{}},)JSON";
    const auto warningGlb=temp/"warning-fallback.glb";
    const auto requiredGlb=temp/"required-unsupported.glb";
    check(WriteFixture(warningGlb,MakeGlb(addRootMember(MakeJson(),optional)))&&
          WriteFixture(requiredGlb,MakeGlb(addRootMember(MakeJson(),required))),
          "optional and required extension fixtures written");
    black::MeshData fallback;
    const auto clean=black::ImportGlbMeshV1(nestedGlbPath.wstring(),fallback,error);
    const auto cleanIndices=fallback.indices;
    const auto warned=black::ImportGlbMeshV1(warningGlb.wstring(),fallback,error);
    const auto warningMatches=[](const std::vector<black::AssetImportWarningV1>& warnings){
        return warnings.size()==1u&&
               warnings[0].code==black::AssetImportWarningCodeV1::IgnoredOptionalGltfExtension&&
               warnings[0].extension=="VENDOR_test_optional";
    };
    check(clean&&clean.warnings.empty()&&warned&&warningMatches(warned.warnings)&&
          fallback.indices==cleanIndices&&error.empty(),
          "GLB optional fallback returns structured warning and retained geometry");
    check(writeJson(addRootMember(textualJson,optional)),"optional textual fixture written");
    const auto warnedText=black::ImportGltfMeshV1(textualPath.wstring(),fallback,error);
    check(warnedText&&warningMatches(warnedText.warnings)&&fallback.indices==cleanIndices,
          "text glTF optional fallback returns same warning");
    const auto requiredResult=black::ImportGlbMeshV1(requiredGlb.wstring(),sentinel,error);
    check(!requiredResult&&requiredResult.error==black::GlbImportError::unsupportedFeature&&
          requiredResult.warnings.empty()&&sentinel.vertices[0].position[0]==42.f,
          "unknown required extension still fails transactionally, without fallback warning");
    auto badFallback=addRootMember(MakeJson(),optional);
    const auto badAttr=badFallback.find("\"POSITION\":0");
    check(badAttr!=std::string::npos,"fallback fixture position attribute found");
    if(badAttr!=std::string::npos) {
        badFallback.replace(badAttr,std::string("\"POSITION\":0").size(),"\"POSITION\":99");
        check(WriteFixture(warningGlb,MakeGlb(badFallback)),"invalid optional fallback fixture");
        const auto invalidFallback=black::ImportGlbMeshV1(warningGlb.wstring(),sentinel,error);
        check(!invalidFallback&&invalidFallback.warnings.empty()&&sentinel.vertices[0].position[0]==42.f,
              "optional declaration cannot bypass invalid fallback or publish a warning on failure");
    }

    const std::string duplicate=R"JSON("extras":{"deep":[{"same":1,"same":2}]},)JSON";
    const auto duplicateGlb=temp/"duplicate-key.glb";
    check(WriteFixture(duplicateGlb,MakeGlb(addRootMember(MakeJson(),duplicate))),
          "duplicate object GLB fixture");
    const auto duplicateResult=black::ImportGlbMeshV1(duplicateGlb.wstring(),sentinel,error);
    check(!duplicateResult&&duplicateResult.error==black::GlbImportError::malformedJson&&
          sentinel.vertices[0].position[0]==42.0f,
          "nested duplicate GLB keys rejected transactionally");
    check(writeJson(addRootMember(textualJson,duplicate)),"duplicate object glTF fixture");
    const auto duplicateText=black::ImportGltfMeshV1(textualPath.wstring(),sentinel,error);
    check(!duplicateText&&duplicateText.error==black::GlbImportError::malformedJson&&
          sentinel.vertices[0].position[0]==42.0f,
          "nested duplicate glTF keys rejected transactionally");

    // Repeated textured nodes share immutable PBR data, not transformed mesh
    // storage. Compare every decoded texel and authored sampler/factor to the
    // independently decoded single-mesh path and retain instance winding.
    const auto repeatedPath=temp/"repeated-textured.glb";
    const std::string repeatedNodes=R"JSON("nodes":[{"mesh":0},{"mesh":0,"translation":[0,0,7]},{"mesh":0,"scale":[-1,1,1]}],"scenes":[{"nodes":[0,1,2]}],"scene":0,)JSON";
    const auto repeatedJson=addRootMember(MakeJson(),repeatedNodes);
    check(WriteFixture(repeatedPath,MakeGlb(repeatedJson)),"repeated textured GLB fixture");
    black::MeshData singleMaterial;
    const auto singleResult=black::ImportGlbMeshV1(repeatedPath.wstring(),singleMaterial,error);
    std::vector<black::ImportedStaticPart> repeatedParts;
    check(singleResult&&black::ImportGltfStaticParts(repeatedPath.wstring(),repeatedParts,error)&&
          repeatedParts.size()==3,"textured instances and single mesh decoded");
    if(singleResult&&singleMaterial.material&&repeatedParts.size()==3) {
        const auto& reference=*singleMaterial.material;
        const auto shared=repeatedParts[0].mesh.material;
        check(shared&&shared==repeatedParts[1].mesh.material&&shared==repeatedParts[2].mesh.material,
              "exact repeated source primitive shares immutable material");
        if(shared) {
            check(shared->baseColor.rgba==reference.baseColor.rgba&&
                  shared->metallicRoughness.rgba==reference.metallicRoughness.rgba&&
                  shared->emissive.rgba==reference.emissive.rgba&&
                  shared->baseColorFactor==reference.baseColorFactor&&
                  shared->metallicFactor==reference.metallicFactor&&
                  shared->roughnessFactor==reference.roughnessFactor&&
                  shared->emissiveFactor==reference.emissiveFactor&&
                  shared->wrapU==reference.wrapU&&shared->wrapV==reference.wrapV&&
                  shared->metallicRoughnessWrapU==reference.metallicRoughnessWrapU&&
                  shared->metallicRoughnessWrapV==reference.metallicRoughnessWrapV&&
                  shared->emissiveWrapU==reference.emissiveWrapU&&
                  shared->emissiveWrapV==reference.emissiveWrapV&&
                  shared->alphaMode==reference.alphaMode&&shared->alphaCutoff==reference.alphaCutoff&&
                  shared->doubleSided==reference.doubleSided,
                  "cached PBR image bytes, factors and sampler metadata equal single decode");
        }
        check(repeatedParts[0].mesh.indices==singleMaterial.indices&&
              repeatedParts[1].mesh.indices==singleMaterial.indices&&
              repeatedParts[2].mesh.indices==std::vector<std::uint32_t>{0,2,1}&&
              repeatedParts[0].mesh.vertices[0].position[2]==0.f&&
              repeatedParts[1].mesh.vertices[0].position[2]==7.f&&
              repeatedParts[2].mesh.vertices[0].position[0]==.75f&&
              repeatedParts[0].mesh.triangleMaterialIds==singleMaterial.triangleMaterialIds&&
              repeatedParts[1].mesh.triangleMaterialIds==singleMaterial.triangleMaterialIds&&
              repeatedParts[2].mesh.triangleMaterialIds==singleMaterial.triangleMaterialIds,
              "cache preserves separate transforms, winding and triangle material ids");
        auto invalidRepeated=repeatedJson;
        invalidRepeated.replace(invalidRepeated.find("[-1,1,1]"),8,"[0,1,1]");
        check(WriteFixture(repeatedPath,MakeGlb(invalidRepeated))&&
              !black::ImportGltfStaticParts(repeatedPath.wstring(),repeatedParts,error)&&
              repeatedParts.size()==3&&repeatedParts[0].mesh.material==shared,
              "late failed cached instance preserves previous complete output");
        auto changedRepeated=repeatedJson;
        changedRepeated.replace(changedRepeated.find("[0.5,0.25,1.0,1.0]"),std::string("[0.5,0.25,1.0,1.0]").size(),"[0.2,0.25,1.0,1.0]");
        check(WriteFixture(repeatedPath,MakeGlb(changedRepeated))&&
              black::ImportGltfStaticParts(repeatedPath.wstring(),repeatedParts,error)&&
              repeatedParts.size()==3&&repeatedParts[0].mesh.material!=shared&&
              repeatedParts[0].mesh.material->baseColorFactor[0]==.2f&&
              repeatedParts[0].mesh.material==repeatedParts[2].mesh.material&&
              shared->baseColorFactor[0]==.5f,
              "cache lifetime is one import with independently owned old assets");
    }

    auto sceneJson=MakeJson();
    const auto meshBegin=sceneJson.find("\"meshes\":");
    const auto materialBegin=sceneJson.find("\"materials\":",meshBegin);
    sceneJson.replace(meshBegin,materialBegin-meshBegin,R"JSON(
"meshes":[{"primitives":[
    {"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2},"indices":3,"material":0},
    {"attributes":{"POSITION":0,"NORMAL":1}}
]}, {"primitives":[{"attributes":{"POSITION":0},"indices":3}]}],
"nodes":[
    {"translation":[10,0,0],"children":[1]},
    {"name":"Mirrored","mesh":0,"scale":[-2,3,1]},
    {"name":"Translated","mesh":1,"matrix":[1,0,0,0,0,1,0,0,0,0,1,0,4,0,0,1]},
    {"name":"Another instance","mesh":1,"translation":[0,0,7]},
    {"mesh":1,"translation":[0,0,99]}
],
"scenes":[{"nodes":[4]},{"nodes":[0,2,3]}],
"scene":1,
)JSON");
    const auto staticGlb=temp/"static-parts.glb";
    check(WriteFixture(staticGlb,MakeGlb(sceneJson)),"multi-part GLB fixture");
    std::vector<black::ImportedStaticPart> parts;
    check(black::ImportGltfStaticParts(staticGlb.wstring(),parts,error)&&parts.size()==4,
          "default scene selection, multi-mesh and multi-primitive GLB");
    if(parts.size()==4) {
        check(parts[0].name=="node_1:Mirrored/prim_0" &&
              parts[0].mesh.vertices[0].position[0]==11.5f &&
              parts[0].mesh.vertices[0].position[1]==-1.5f &&
              parts[0].mesh.normals[0][2]==1.f &&
              parts[0].mesh.indices==std::vector<std::uint32_t>{0,2,1},
              "nested TRS, inverse transpose normal and mirrored triangle winding");
        check(parts[1].mesh.indices==std::vector<std::uint32_t>{0,2,1} &&
              parts[0].mesh.material->baseColorFactor[0]==.5f &&
              parts[1].mesh.material->baseColorFactor[0]==1.f,
              "non-indexed part converted to indices and material partitions retained");
        check(parts[2].mesh.vertices[0].position[0]==3.25f &&
              parts[3].mesh.vertices[0].position[2]==7.f,
              "column-major matrix and separate mesh instances retained");
    }
    check(!black::ImportGlbMeshV1(staticGlb.wstring(),sentinel,error) &&
          sentinel.vertices[0].position[0]==42.f,"legacy GLB scope unchanged");
    auto staticText=sceneJson;
    staticText.insert(staticText.find("\"byteLength\""),"\"uri\":\"mesh%20payload.bin\",");
    check(writeJson(staticText)&&
          black::ImportGltfStaticParts(textualPath.wstring(),parts,error)&&parts.size()==4,
          "same multi-part fixture imports through textual glTF");

    std::vector<black::AssetImportWarningV1> partsWarnings;
    check(writeJson(addRootMember(staticText,optional))&&
          black::ImportGltfStaticParts(textualPath.wstring(),parts,error,&partsWarnings)&&
          parts.size()==4&&warningMatches(partsWarnings),
          "multi-part scene forwards optional fallback warning");
    check(writeJson(addRootMember(staticText,required))&&
          !black::ImportGltfStaticParts(textualPath.wstring(),parts,error,&partsWarnings)&&
          parts.size()==4&&warningMatches(partsWarnings),
          "failed scene keeps existing parts and diagnostic inventory");
    check(writeJson(staticText)&&
          black::ImportGltfStaticParts(textualPath.wstring(),parts,error,&partsWarnings)&&
          partsWarnings.empty(),"successful clean scene clears stale warnings");
    const std::string rootChildren="\"children\":[1]";
    auto cycle=staticText;
    cycle.replace(cycle.find(rootChildren),rootChildren.size(),"\"children\":[0,1]");
    check(writeJson(cycle)&&!black::ImportGltfStaticParts(textualPath.wstring(),parts,error)&&
          parts.size()==4,"cycle rejected without replacing output");
    auto singular=staticText;
    singular.replace(singular.find("[-2,3,1]"),8,"[0,3,1]");
    check(writeJson(singular)&&!black::ImportGltfStaticParts(textualPath.wstring(),parts,error)&&
          parts.size()==4,"singular transform rejected without replacing output");
    auto badSecond=staticText;
    badSecond.replace(badSecond.find("\"mesh\":1"),8,"\"mesh\":8");
    check(writeJson(badSecond)&&!black::ImportGltfStaticParts(textualPath.wstring(),parts,error)&&
          parts.size()==4,"late invalid reference does not publish earlier parts");

    auto withBuffers=[](std::string json,const std::string& table) {
        const auto first=json.find("\"buffers\"");
        const auto last=json.find("\"accessors\"",first);
        json.replace(first,last-first,table+R"JSON(
"bufferViews":[
{"buffer":0,"byteOffset":0,"byteLength":36},
{"buffer":1,"byteOffset":0,"byteLength":36},
{"buffer":1,"byteOffset":36,"byteLength":24},
{"buffer":1,"byteOffset":60,"byteLength":6},
{"buffer":2,"byteOffset":0,"byteLength":84}
],
)JSON");
        return json;
    };
    const std::string externalBuffers=R"JSON("buffers":[
{"uri":"positions.bin","byteLength":37},
{"uri":"attrs.bin","byteLength":68},
{"uri":"data:application/gltf-buffer;base64,)JSON"+
        base64({kBaseColorPng.begin(),kBaseColorPng.end()})+
        R"JSON(","byteLength":84}],)JSON";
    std::vector<std::uint8_t> secondBuffer(sidecar.begin()+36,sidecar.begin()+104);
    check(WriteFixture(temp/"attrs.bin",secondBuffer),"multiple-buffer normal/UV/index sidecar");
    check(WriteFixture(temp/"positions.bin",{sidecar.begin(),sidecar.begin()+37}),
          "odd-sized first buffer sidecar");
    const auto multiText=withBuffers(MakeJson(),externalBuffers);
    check(writeJson(multiText),"text glTF multiple-buffer fixture");
    check(bool(black::ImportGltfMeshV1(textualPath.wstring(),textualMesh,error))&&
          textualMesh.normals[0][2]==1.f&&textualMesh.texcoords0[0][0]==.25f&&
          textualMesh.material->baseColor.rgba[0]==10,
          "text glTF uses original buffer alignment and decodes texture buffer");
    auto multiScene=withBuffers(sceneJson,externalBuffers);
    check(writeJson(multiScene)&&
          black::ImportGltfStaticParts(textualPath.wstring(),parts,error)&&parts.size()==4,
          "static scene supports multiple buffers");
    const std::string glbBuffers=R"JSON("buffers":[
{"byteLength":36},{"uri":"attrs.bin","byteLength":68},
{"uri":"data:application/octet-stream;base64,)JSON"+
        base64({kBaseColorPng.begin(),kBaseColorPng.end()})+
        R"JSON(","byteLength":84}],)JSON";
    auto mixedGlb=MakeGlb(withBuffers(sceneJson,glbBuffers));
    const std::size_t mixedJson=std::size_t(mixedGlb[12])|
        (std::size_t(mixedGlb[13])<<8)|(std::size_t(mixedGlb[14])<<16)|
        (std::size_t(mixedGlb[15])<<24);
    mixedGlb.resize(28u+mixedJson+36u);
    auto writeU32=[](auto& bytes,std::size_t start,std::uint32_t value) {
        for(unsigned i=0;i<4;++i)
            bytes[start+i]=static_cast<std::uint8_t>(value>>(i*8u));
    };
    writeU32(mixedGlb,8u,static_cast<std::uint32_t>(mixedGlb.size()));
    writeU32(mixedGlb,20u+mixedJson,36u);
    const auto mixedPath=temp/"mixed-buffers.glb";
    check(WriteFixture(mixedPath,mixedGlb)&&
          black::ImportGltfStaticParts(mixedPath.wstring(),parts,error)&&parts.size()==4,
          "GLB BIN plus local and base64 buffers");
    for(const auto& [before,after] :
        std::array<std::pair<std::string,std::string>,4>{{
            {"\"buffer\":2","\"buffer\":3"},
            {"\"byteOffset\":60","\"byteOffset\":66"},
            {"attrs.bin","../attrs.bin"},
            {"\"byteLength\":68},","\"byteLength\":134217728},"}
        }}) {
        auto invalid=multiText;
        const auto at=invalid.find(before);
        check(at!=std::string::npos,"invalid multibuffer mutation located");
        if(at!=std::string::npos) invalid.replace(at,before.size(),after);
        check(writeJson(invalid)&&!black::ImportGltfMeshV1(textualPath.wstring(),sentinel,error)&&
              sentinel.vertices[0].position[0]==42.f,
              "invalid multi-buffer reference/length/escape rejected transactionally");
    }
    const std::string floatUv="\"bufferView\":2,\"componentType\":5126";
    for(const auto component:{5121u,5123u}) {
        auto packed=secondBuffer;
        for(std::size_t vertex=0;vertex<3;++vertex) {
            if(component==5121u) {
                packed[36u+vertex*2u]=64u;
                packed[37u+vertex*2u]=255u;
            } else {
                WriteU16(packed,36u+vertex*4u,16384u);
                WriteU16(packed,38u+vertex*4u,65535u);
            }
        }
        check(WriteFixture(temp/"attrs.bin",packed),"packed integer UV buffer fixture");
        auto normalized=multiText;
        normalized.replace(normalized.find(floatUv),floatUv.size(),
            "\"bufferView\":2,\"normalized\":true,\"componentType\":"+std::to_string(component));
        const float expect=component==5121u?64.f/255.f:16384.f/65535.f;
        check(writeJson(normalized)&&
              bool(black::ImportGltfMeshV1(textualPath.wstring(),textualMesh,error))&&
              textualMesh.texcoords0.back()[0]==expect&&textualMesh.texcoords0.back()[1]==1.f,
              "core normalized U8/U16 UV conversion");
    }

    // Two overlays in separate index/value views, with missing POSITION
    // base and dense primitive indices respectively. A multiple-buffer input
    // ensures each sparse pointer uses the view's own buffer bytes.
    check(WriteFixture(temp/"attrs.bin",secondBuffer),"restore float attribute sidecar");
    auto sparseJson=multiText;
    const auto bufEnd=sparseJson.find("],",sparseJson.find("\"buffers\""));
    sparseJson.insert(bufEnd,R"JSON(,{"uri":"sparse-indices.bin","byteLength":12},
{"uri":"sparse-values.bin","byteLength":32})JSON");
    const auto viewEnd=sparseJson.find("],",sparseJson.find("\"bufferViews\""));
    sparseJson.insert(viewEnd,R"JSON(,{"buffer":3,"byteOffset":0,"byteLength":8},
{"buffer":4,"byteOffset":0,"byteLength":24},
{"buffer":3,"byteOffset":8,"byteLength":4},
{"buffer":4,"byteOffset":24,"byteLength":8})JSON");
    const std::string positionDense="\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"";
    const std::string positionSparse=R"JSON("componentType":5126,"count":3,"type":"VEC3",
"sparse":{"count":2,"indices":{"bufferView":5,"componentType":5125},
"values":{"bufferView":6}})JSON";
    sparseJson.replace(sparseJson.find(positionDense),positionDense.size(),positionSparse);
    const std::string indexDense="\"bufferView\":3,\"componentType\":5123,\"count\":3,\"type\":\"SCALAR\"";
    const std::string indexSparse=indexDense+R"JSON(,"sparse":{"count":1,
"indices":{"bufferView":7,"byteOffset":2,"componentType":5123},
"values":{"bufferView":8,"byteOffset":2}})JSON";
    sparseJson.replace(sparseJson.find(indexDense),indexDense.size(),indexSparse);
    std::vector<std::uint8_t> sparseIndices(12u),sparseValues(32u);
    writeU32(sparseIndices,4u,2u);
    WriteU16(sparseIndices,10u,2u);
    WriteF32(sparseValues,0u,-.75f);
    WriteF32(sparseValues,4u,-.5f);
    WriteF32(sparseValues,16u,.75f);
    WriteU16(sparseValues,26u,0u);
    auto writeSparse=[&]() {
        return WriteFixture(temp/"sparse-indices.bin",sparseIndices) &&
               WriteFixture(temp/"sparse-values.bin",sparseValues) && writeJson(sparseJson);
    };
    check(writeSparse()&&bool(black::ImportGltfMeshV1(textualPath.wstring(),textualMesh,error))&&
          textualMesh.vertices[0].position[0]==-.75f&&textualMesh.vertices[1].position[0]==0.f&&
          textualMesh.vertices[2].position[1]==.75f&&
          textualMesh.indices==std::vector<std::uint32_t>{0,1,0},
          "sparse FLOAT positions on implicit zero base and sparse U16 dense index overlay");
    auto sparseGlbJson=sparseJson;
    const std::string firstBufferUri="\"uri\":\"positions.bin\",";
    sparseGlbJson.erase(sparseGlbJson.find(firstBufferUri),firstBufferUri.size());
    const std::string oddLength="\"byteLength\":37";
    sparseGlbJson.replace(sparseGlbJson.find(oddLength),oddLength.size(),"\"byteLength\":36");
    auto sparseGlb=MakeGlb(sparseGlbJson);
    const std::size_t glbJsonSize=std::size_t(sparseGlb[12])|
        (std::size_t(sparseGlb[13])<<8)|(std::size_t(sparseGlb[14])<<16)|
        (std::size_t(sparseGlb[15])<<24);
    sparseGlb.resize(28u+glbJsonSize+36u);
    writeU32(sparseGlb,8u,static_cast<std::uint32_t>(sparseGlb.size()));
    writeU32(sparseGlb,20u+glbJsonSize,36u);
    const auto sparseGlbPath=temp/"sparse.glb";
    check(WriteFixture(sparseGlbPath,sparseGlb)&&
          black::ImportGltfStaticParts(sparseGlbPath.wstring(),parts,error)&&parts.size()==1&&
          parts[0].mesh.vertices[1].position[0]==0.f&&parts[0].mesh.indices[2]==0,
          "sparse GLB goes through public static parts path");
    for(const auto invalidIndex:{0u,3u}) {
        writeU32(sparseIndices,4u,invalidIndex);
        check(writeSparse()&&!black::ImportGltfMeshV1(textualPath.wstring(),sentinel,error)&&
              sentinel.vertices[0].position[0]==42.f,
              "duplicate or out-of-range sparse index rejected transactionally");
    }
    writeU32(sparseIndices,0u,2u);
    writeU32(sparseIndices,4u,0u);
    check(writeSparse()&&!black::ImportGltfMeshV1(textualPath.wstring(),sentinel,error),
          "descending unique sparse index list rejected");
    writeU32(sparseIndices,0u,0u);
    writeU32(sparseIndices,4u,2u);
    check(writeSparse(),"restore sparse fixtures");
    for(const auto& [before,after] :
        std::array<std::pair<std::string,std::string>,4>{{
            {"\"bufferView\":6}", "\"bufferView\":6,\"byteOffset\":1}"},
            {"\"buffer\":4,\"byteOffset\":0,\"byteLength\":24", "\"buffer\":4,\"byteOffset\":0,\"byteLength\":23"},
            {"\"buffer\":4,\"byteOffset\":0,\"byteLength\":24", "\"buffer\":4,\"byteOffset\":0,\"byteLength\":24,\"byteStride\":12"},
            {"\"buffer\":3,\"byteOffset\":0,\"byteLength\":8", "\"buffer\":3,\"byteOffset\":0,\"byteLength\":8,\"target\":34963"}
        }}) {
        auto invalid=sparseJson;
        const auto at=invalid.find(before);
        check(at!=std::string::npos,"invalid sparse mutation located");
        if(at!=std::string::npos) invalid.replace(at,before.size(),after);
        check(writeJson(invalid)&&!black::ImportGltfMeshV1(textualPath.wstring(),sentinel,error)&&
              sentinel.vertices[0].position[0]==42.f,
              "invalid sparse view length, offset, stride or target rejected");
    }

    const std::string colorAttrs="\"TEXCOORD_0\":2";
    auto createColorJson=[&](std::uint32_t component,const std::string& type,
                             std::size_t size,bool hasAo=false) {
        auto json=multiText;
        auto at=json.find("],",json.find("\"buffers\""));
        json.insert(at,",{\"uri\":\"colors.bin\",\"byteLength\":"+std::to_string(size)+"}");
        at=json.find("],",json.find("\"bufferViews\""));
        json.insert(at,",{\"buffer\":3,\"byteLength\":"+std::to_string(size)+"}");
        at=json.find("],",json.find("\"accessors\""));
        json.insert(at,",{\"bufferView\":5,\"componentType\":"+std::to_string(component)+
            (component==5126u?"":",\"normalized\":true")+",\"count\":3,\"type\":\""+type+"\"}");
        at=json.find(colorAttrs)+colorAttrs.size();
        json.insert(at,hasAo?",\"COLOR_0\":4,\"_BLACK_AO\":1":",\"COLOR_0\":4");
        return json;
    };
    for(const auto component:{5126u,5121u,5123u}) {
        for(const auto* type:{"VEC3","VEC4"}) {
            const bool rgba=std::string(type)=="VEC4";
            const std::size_t lane=component==5126u?4u:component==5123u?2u:1u;
            const std::size_t channels=rgba?4u:3u;
            std::vector<std::uint8_t> vertexColors(lane*channels*3u);
            for(std::size_t i=0;i<3u;++i) {
                const auto offset=i*lane*channels;
                if(component==5126u) {
                    WriteF32(vertexColors,offset,.125f);
                    WriteF32(vertexColors,offset+4u,.5f);
                    WriteF32(vertexColors,offset+8u,.75f);
                    if(rgba) WriteF32(vertexColors,offset+12u,1.f);
                } else if(component==5123u) {
                    WriteU16(vertexColors,offset,8192u);
                    WriteU16(vertexColors,offset+2u,32768u);
                    WriteU16(vertexColors,offset+4u,49152u);
                    if(rgba) WriteU16(vertexColors,offset+6u,65535u);
                } else {
                    vertexColors[offset]=32u;
                    vertexColors[offset+1u]=128u;
                    vertexColors[offset+2u]=192u;
                    if(rgba) vertexColors[offset+3u]=255u;
                }
            }
            const auto json=createColorJson(component,type,vertexColors.size());
            const float expected=component==5126u?.5f:component==5123u?32768.f/65535.f:128.f/255.f;
            check(WriteFixture(temp/"colors.bin",vertexColors)&&writeJson(json)&&
                  bool(black::ImportGltfMeshV1(textualPath.wstring(),textualMesh,error))&&
                  textualMesh.vertices[2].color[1]==expected&&
                  textualMesh.vertices[0].color[0]<expected&&textualMesh.vertices[0].color[2]>expected,
                  "FLOAT or normalized COLOR_0 RGB retained for VEC3 and opaque VEC4");
            if(rgba) {
                if(component==5126u) WriteF32(vertexColors,12u,.5f);
                else vertexColors[channels*lane-1u]=127u;
                check(WriteFixture(temp/"colors.bin",vertexColors)&&writeJson(json)&&
                      !black::ImportGltfMeshV1(textualPath.wstring(),sentinel,error)&&
                      sentinel.vertices[0].position[0]==42.f,
                      "nonopaque per-vertex alpha rejected rather than discarded");
            } else if(component==5126u) {
                check(writeJson(createColorJson(component,type,vertexColors.size(),true))&&
                      !black::ImportGltfMeshV1(textualPath.wstring(),sentinel,error)&&
                      sentinel.vertices[0].position[0]==42.f,
                      "COLOR_0 and custom vertex AO cannot compete for MeshVertex.color");
            }
        }
    }

    std::filesystem::remove_all(temp,ec);

    if(failures) {
        std::cerr<<"H1.0D.1 GLB/PBR importer: "<<failures<<" failure(s)\n";
        return EXIT_FAILURE;
    }
    std::cout<<"H1.0D.1 GLB/PBR: geometry, tangents, PNG, base/MR/normal "
                "textures and samplers PASS\n";
    return EXIT_SUCCESS;
}
