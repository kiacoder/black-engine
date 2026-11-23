#pragma once

#include <array>
#include <bit>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace gltf_render_fixture {

inline void AppendU32(std::vector<std::uint8_t>& bytes,std::uint32_t value) {
    bytes.push_back(static_cast<std::uint8_t>(value));
    bytes.push_back(static_cast<std::uint8_t>(value>>8u));
    bytes.push_back(static_cast<std::uint8_t>(value>>16u));
    bytes.push_back(static_cast<std::uint8_t>(value>>24u));
}
inline void WriteU16(std::vector<std::uint8_t>& bytes,std::size_t at,
                     std::uint16_t value) {
    bytes[at]=static_cast<std::uint8_t>(value);
    bytes[at+1u]=static_cast<std::uint8_t>(value>>8u);
}
inline void WriteF32(std::vector<std::uint8_t>& bytes,std::size_t at,float value) {
    const auto bits=std::bit_cast<std::uint32_t>(value);
    bytes[at]=static_cast<std::uint8_t>(bits);
    bytes[at+1u]=static_cast<std::uint8_t>(bits>>8u);
    bytes[at+2u]=static_cast<std::uint8_t>(bits>>16u);
    bytes[at+3u]=static_cast<std::uint8_t>(bits>>24u);
}

inline constexpr std::array<std::uint8_t,84> kBaseColorPng{
    0x89,0x50,0x4e,0x47,0x0d,0x0a,0x1a,0x0a,0x00,0x00,0x00,0x0d,
    0x49,0x48,0x44,0x52,0x00,0x00,0x00,0x02,0x00,0x00,0x00,0x02,
    0x08,0x06,0x00,0x00,0x00,0x72,0xb6,0x0d,0x24,0x00,0x00,0x00,0x1b,
    0x49,0x44,0x41,0x54,0x78,0x9c,0x63,0xe0,0x12,0x91,0xfb,0x7f,
    0x22,0xc5,0xe8,0x3f,0x03,0xc3,0x7f,0x87,0x86,0xff,0x0c,0x07,
    0xfe,0x03,0x00,0x3e,0x18,0x08,0x16,0x1d,0x49,0x2f,0x3b,0x00,
    0x00,0x00,0x00,0x49,0x45,0x4e,0x44,0xae,0x42,0x60,0x82};
inline constexpr std::array<std::uint8_t,16> kBaseColorPixels{
    10,20,30,255, 200,100,50,255,
    0,255,64,128, 255,0,192,255};

inline std::vector<std::uint8_t> BuildGlb() {
    std::string json=R"JSON({
"asset":{"version":"2.0"},
"buffers":[{"byteLength":188}],
"bufferViews":[
{"buffer":0,"byteOffset":0,"byteLength":36},
{"buffer":0,"byteOffset":36,"byteLength":36},
{"buffer":0,"byteOffset":72,"byteLength":24},
{"buffer":0,"byteOffset":96,"byteLength":6},
{"buffer":0,"byteOffset":104,"byteLength":84}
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
"roughnessFactor":0.8,
"baseColorTexture":{"index":0,"texCoord":0},
"metallicRoughnessTexture":{"index":1,"texCoord":0}
}}],
"textures":[{"sampler":0,"source":0},{"sampler":1,"source":0}],
"samplers":[{"wrapS":33071,"wrapT":10497},{"wrapS":10497,"wrapT":33071}],
"images":[{"bufferView":4,"mimeType":"image/png"}]
})JSON";

    std::vector<std::uint8_t> bin(188u,0u);
    constexpr std::array<float,9> positions{
        -0.75f,-0.5f,0.0f, 0.75f,-0.5f,0.0f, 0.0f,0.75f,0.0f};
    constexpr std::array<float,9> normals{
        0,0,1, 0,0,1, 0,0,1};
    // Exact top-left texel center for deterministic cross-backend sampling.
    constexpr std::array<float,6> uvs{
        0.25f,0.25f, 0.25f,0.25f, 0.25f,0.25f};
    for(std::size_t i=0;i<positions.size();++i) WriteF32(bin,i*4u,positions[i]);
    for(std::size_t i=0;i<normals.size();++i) WriteF32(bin,36u+i*4u,normals[i]);
    for(std::size_t i=0;i<uvs.size();++i) WriteF32(bin,72u+i*4u,uvs[i]);
    WriteU16(bin,96u,0u); WriteU16(bin,98u,1u); WriteU16(bin,100u,2u);
    std::copy(kBaseColorPng.begin(),kBaseColorPng.end(),bin.begin()+104u);

    std::vector<std::uint8_t> jsonBytes(json.begin(),json.end());
    while(jsonBytes.size()%4u) jsonBytes.push_back(' ');
    while(bin.size()%4u) bin.push_back(0u);
    const auto total=static_cast<std::uint32_t>(
        12u+8u+jsonBytes.size()+8u+bin.size());
    std::vector<std::uint8_t> glb;
    glb.reserve(total);
    AppendU32(glb,0x46546c67u); AppendU32(glb,2u); AppendU32(glb,total);
    AppendU32(glb,static_cast<std::uint32_t>(jsonBytes.size()));
    AppendU32(glb,0x4e4f534au);
    glb.insert(glb.end(),jsonBytes.begin(),jsonBytes.end());
    AppendU32(glb,static_cast<std::uint32_t>(bin.size()));
    AppendU32(glb,0x004e4942u);
    glb.insert(glb.end(),bin.begin(),bin.end());
    return glb;
}


inline bool WriteGlb(const std::filesystem::path& path) {
    const auto bytes=BuildGlb();
    std::ofstream out(path,std::ios::binary|std::ios::trunc);
    if(!out) return false;
    out.write(reinterpret_cast<const char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
    return static_cast<bool>(out);
}


// H1.0E.2b: core emissive GLB fixture. Base/MR/emissive deliberately share
// encoded PNG bytes so color-space ownership is semantic; UVs hit BR texel.
inline std::vector<std::uint8_t> BuildEmissiveGlb() {
    std::string json=R"JSON({
"asset":{"version":"2.0"},
"buffers":[{"byteLength":188}],
"bufferViews":[
{"buffer":0,"byteOffset":0,"byteLength":36},
{"buffer":0,"byteOffset":36,"byteLength":36},
{"buffer":0,"byteOffset":72,"byteLength":24},
{"buffer":0,"byteOffset":96,"byteLength":6},
{"buffer":0,"byteOffset":104,"byteLength":84}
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
"roughnessFactor":0.8,
"baseColorTexture":{"index":0,"texCoord":0},
"metallicRoughnessTexture":{"index":1,"texCoord":0}
},"emissiveFactor":[0.25,0.5,1.0],
"emissiveTexture":{"index":2,"texCoord":0}}],
"textures":[{"sampler":0,"source":0},{"sampler":1,"source":0},
{"sampler":2,"source":0}],
"samplers":[{"wrapS":33071,"wrapT":10497},{"wrapS":10497,"wrapT":33071},
{"wrapS":10497,"wrapT":10497}],
"images":[{"bufferView":4,"mimeType":"image/png"}]
})JSON";

    std::vector<std::uint8_t> bin(188u,0u);
    constexpr std::array<float,9> positions{
        -0.75f,-0.5f,0.0f, 0.75f,-0.5f,0.0f, 0.0f,0.75f,0.0f};
    // E.2 emissive isolation: keep CCW geometry front-facing while the
    // authored shading normal faces away from the direct light.
    constexpr std::array<float,9> normals{
        0,0,-1, 0,0,-1, 0,0,-1};
    constexpr std::array<float,6> uvs{
        0.75f,0.75f, 0.75f,0.75f, 0.75f,0.75f};
    for(std::size_t i=0;i<positions.size();++i) WriteF32(bin,i*4u,positions[i]);
    for(std::size_t i=0;i<normals.size();++i) WriteF32(bin,36u+i*4u,normals[i]);
    for(std::size_t i=0;i<uvs.size();++i) WriteF32(bin,72u+i*4u,uvs[i]);
    WriteU16(bin,96u,0u); WriteU16(bin,98u,1u); WriteU16(bin,100u,2u);
    std::copy(kBaseColorPng.begin(),kBaseColorPng.end(),bin.begin()+104u);

    std::vector<std::uint8_t> jsonBytes(json.begin(),json.end());
    while(jsonBytes.size()%4u) jsonBytes.push_back(' ');
    while(bin.size()%4u) bin.push_back(0u);
    const auto total=static_cast<std::uint32_t>(
        12u+8u+jsonBytes.size()+8u+bin.size());
    std::vector<std::uint8_t> glb;
    glb.reserve(total);
    AppendU32(glb,0x46546c67u); AppendU32(glb,2u); AppendU32(glb,total);
    AppendU32(glb,static_cast<std::uint32_t>(jsonBytes.size()));
    AppendU32(glb,0x4e4f534au);
    glb.insert(glb.end(),jsonBytes.begin(),jsonBytes.end());
    AppendU32(glb,static_cast<std::uint32_t>(bin.size()));
    AppendU32(glb,0x004e4942u);
    glb.insert(glb.end(),bin.begin(),bin.end());
    return glb;
}

inline bool WriteEmissiveGlb(const std::filesystem::path& path) {
    const auto bytes=BuildEmissiveGlb();
    std::ofstream out(path,std::ios::binary|std::ios::trunc);
    if(!out) return false;
    out.write(reinterpret_cast<const char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
    return static_cast<bool>(out);
}

// H1.0D.2: separate fixture so the accepted C.3 pixel remains an immutable
// regression. All three images deliberately share encoded bytes while glTF
// semantics make baseColor sRGB and MR/normal linear.
inline std::vector<std::uint8_t> BuildNormalMappedGlb() {
    std::string json=R"JSON({
"asset":{"version":"2.0"},
"buffers":[{"byteLength":236}],
"bufferViews":[
{"buffer":0,"byteOffset":0,"byteLength":36},
{"buffer":0,"byteOffset":36,"byteLength":36},
{"buffer":0,"byteOffset":72,"byteLength":24},
{"buffer":0,"byteOffset":96,"byteLength":48},
{"buffer":0,"byteOffset":144,"byteLength":6},
{"buffer":0,"byteOffset":152,"byteLength":84}
],
"accessors":[
{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},
{"bufferView":1,"componentType":5126,"count":3,"type":"VEC3"},
{"bufferView":2,"componentType":5126,"count":3,"type":"VEC2"},
{"bufferView":3,"componentType":5126,"count":3,"type":"VEC4"},
{"bufferView":4,"componentType":5123,"count":3,"type":"SCALAR"}
],
"meshes":[{"primitives":[{"attributes":{"POSITION":0,"NORMAL":1,
"TEXCOORD_0":2,"TANGENT":3},"indices":4,"material":0}]}],
"materials":[{"pbrMetallicRoughness":{
"baseColorFactor":[0.5,0.25,1.0,1.0],
"metallicFactor":0.7,
"roughnessFactor":0.8,
"baseColorTexture":{"index":0,"texCoord":0},
"metallicRoughnessTexture":{"index":1,"texCoord":0}
},"normalTexture":{"index":2,"texCoord":0,"scale":0.5}}],
"textures":[{"sampler":0,"source":0},{"sampler":1,"source":0},
{"sampler":2,"source":0}],
"samplers":[{"wrapS":33071,"wrapT":10497},{"wrapS":10497,"wrapT":33071},
{"wrapS":10497,"wrapT":10497}],
"images":[{"bufferView":5,"mimeType":"image/png"}]
})JSON";

    std::vector<std::uint8_t> bin(236u,0u);
    constexpr std::array<float,9> positions{
        -0.75f,-0.5f,0.0f, 0.75f,-0.5f,0.0f, 0.0f,0.75f,0.0f};
    constexpr std::array<float,9> normals{
        0,0,1, 0,0,1, 0,0,1};
    constexpr std::array<float,6> uvs{
        0.75f,0.75f, 0.75f,0.75f, 0.75f,0.75f};
    constexpr std::array<float,12> tangents{
        1,0,0,1, 1,0,0,1, 1,0,0,1};
    for(std::size_t i=0;i<positions.size();++i) WriteF32(bin,i*4u,positions[i]);
    for(std::size_t i=0;i<normals.size();++i) WriteF32(bin,36u+i*4u,normals[i]);
    for(std::size_t i=0;i<uvs.size();++i) WriteF32(bin,72u+i*4u,uvs[i]);
    for(std::size_t i=0;i<tangents.size();++i) WriteF32(bin,96u+i*4u,tangents[i]);
    WriteU16(bin,144u,0u); WriteU16(bin,146u,1u); WriteU16(bin,148u,2u);
    std::copy(kBaseColorPng.begin(),kBaseColorPng.end(),bin.begin()+152u);

    std::vector<std::uint8_t> jsonBytes(json.begin(),json.end());
    while(jsonBytes.size()%4u) jsonBytes.push_back(' ');
    while(bin.size()%4u) bin.push_back(0u);
    const auto total=static_cast<std::uint32_t>(
        12u+8u+jsonBytes.size()+8u+bin.size());
    std::vector<std::uint8_t> glb;
    glb.reserve(total);
    AppendU32(glb,0x46546c67u); AppendU32(glb,2u); AppendU32(glb,total);
    AppendU32(glb,static_cast<std::uint32_t>(jsonBytes.size()));
    AppendU32(glb,0x4e4f534au);
    glb.insert(glb.end(),jsonBytes.begin(),jsonBytes.end());
    AppendU32(glb,static_cast<std::uint32_t>(bin.size()));
    AppendU32(glb,0x004e4942u);
    glb.insert(glb.end(),bin.begin(),bin.end());
    return glb;
}

inline bool WriteNormalMappedGlb(const std::filesystem::path& path) {
    const auto bytes=BuildNormalMappedGlb();
    std::ofstream out(path,std::ios::binary|std::ios::trunc);
    if(!out) return false;
    out.write(reinterpret_cast<const char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
    return static_cast<bool>(out);
}

} // namespace gltf_render_fixture
