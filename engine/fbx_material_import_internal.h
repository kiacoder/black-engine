#pragma once
// Shared static/skinned FBX material decoder. Never requests ufbx external loading.
#include "mesh.h"
#include "jpeg_image.h"
#include "png_image.h"
#include "ufbx.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <span>
#include <string_view>
#include <vector>

namespace black::fbx_detail {
inline bool finite(ufbx_real x) {return std::isfinite(x)&&std::abs(x)<=std::numeric_limits<float>::max();}
inline bool finite(ufbx_vec3 v) {return finite(v.x)&&finite(v.y)&&finite(v.z);}
inline float clamp01(ufbx_real f) {return static_cast<float>(std::clamp(f,ufbx_real(0),ufbx_real(1)));}
constexpr std::size_t MaxTextureBytes=16u*1024u*1024u;
constexpr std::size_t MaxDecodedTextureBytes=128u*1024u*1024u;

inline std::string_view view(ufbx_string value) {
    return value.length ? std::string_view(value.data,value.length) : std::string_view{};
}

inline bool readRelativeTexture(ufbx_string filename, const std::filesystem::path& fbxPath,
                         std::vector<std::uint8_t>& bytes, std::string& error) {
    std::string relative(view(filename));
    if (relative.empty() || relative.size()>4096 || relative.find(':')!=std::string::npos ||
        relative.find('\0')!=std::string::npos) {
        error="FBX requires a local relative texture filename"; return false;
    }
    std::replace(relative.begin(),relative.end(),'\\','/');
    for (unsigned char ch:relative) {
        if(ch<32u||ch==127u||ch=='?'||ch=='*'||ch=='"'||
           ch=='<'||ch=='>'||ch=='|') {
            error="FBX invalid relative texture filename"; return false;
        }
    }
    const std::u8string utf8(relative.begin(),relative.end());
    const std::filesystem::path path(utf8);
    if (path.has_root_path()) {error="FBX absolute texture paths are forbidden"; return false;}
    for (const auto& component : path) {
        if (component=="..") {error="FBX texture parent traversal is forbidden"; return false;}
    }
    std::error_code ec;
    const auto root=std::filesystem::canonical(std::filesystem::absolute(fbxPath).parent_path(),ec);
    if (ec) {error="FBX cannot resolve texture root"; return false;}
    const auto file=std::filesystem::canonical(root/path,ec);
    if (ec) {error="FBX relative texture is missing"; return false;}
    auto actual=file.begin();
    for (const auto& expected : root) {
        if (actual==file.end() || *actual!=expected) {
            error="FBX texture resolves outside the asset folder"; return false;
        }
        ++actual;
    }
    if (actual==file.end() || !std::filesystem::is_regular_file(file,ec) || ec) {
        error="FBX texture must be a regular file"; return false;
    }
    std::ifstream input(file,std::ios::binary|std::ios::ate);
    const auto size=input.tellg();
    if (!input || size<=0 || static_cast<std::uint64_t>(size)>MaxTextureBytes) {
        error="FBX texture missing, empty, or larger than 16 MiB"; return false;
    }
    bytes.resize(static_cast<std::size_t>(size));
    input.seekg(0);
    if (!input.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()))) {
        error="FBX texture read failed"; return false;
    }
    return true;
}

inline bool loadTexture(const ufbx_texture& texture, const std::filesystem::path& fbxPath,
                 horizon::MaterialImageRgba8V1& image, horizon::ColorEncodingV1 encoding,
                 horizon::TextureAddressV1& u, horizon::TextureAddressV1& v,
                 std::size_t& decodedBytes, std::string& error) {
    if (texture.type!=UFBX_TEXTURE_FILE || texture.shader || texture.has_uv_transform ||
        (texture.wrap_u!=UFBX_WRAP_REPEAT && texture.wrap_u!=UFBX_WRAP_CLAMP) ||
        (texture.wrap_v!=UFBX_WRAP_REPEAT && texture.wrap_v!=UFBX_WRAP_CLAMP)) {
        error="FBX layered, procedural, or transformed texture is unsupported";
        return false;
    }
    std::vector<std::uint8_t> local;
    std::span<const std::uint8_t> encoded;
    if (texture.content.size) {
        if (!texture.content.data || texture.content.size>MaxTextureBytes) {
            error="FBX embedded image exceeds 16 MiB"; return false;
        }
        encoded={static_cast<const std::uint8_t*>(texture.content.data),texture.content.size};
    } else {
        if (!readRelativeTexture(texture.relative_filename,fbxPath,local,error)) return false;
        encoded=local;
    }
    DecodedImageRgba8V1 decoded;
    if (!DecodeAssetImageRgba8V1(encoded,decoded,error)) {
        error="FBX texture must be a supported PNG or JPEG: "+error; return false;
    }
    if (decoded.rgba.size()>MaxDecodedTextureBytes-decodedBytes) {
        error="FBX scene exceeds decoded texture budget"; return false;
    }
    decodedBytes+=decoded.rgba.size();
    image={decoded.width,decoded.height,encoding,std::move(decoded.rgba)};
    u=texture.wrap_u==UFBX_WRAP_REPEAT?horizon::TextureAddressV1::Repeat:
                                       horizon::TextureAddressV1::Clamp;
    v=texture.wrap_v==UFBX_WRAP_REPEAT?horizon::TextureAddressV1::Repeat:
                                       horizon::TextureAddressV1::Clamp;
    return true;
}


using MaterialCache=std::map<const ufbx_material*,std::shared_ptr<const horizon::MaterialAssetV1>>;
inline bool ReadMaterial(const ufbx_material& source,const ufbx_mesh& mesh,bool hasBasis,
                         const std::filesystem::path& filePath,MeshData& candidate,
                         MaterialCache& materials,std::size_t& decodedBytes,std::string& error) {
    auto fail=[&](const char* msg){error=msg;return false;};
    ufbx_vec3 one{};one.x=one.y=one.z=1;
    const auto& pbr=source.pbr;
    const std::array maps{&pbr.base_color,&pbr.emission_color,&pbr.normal_map};
    // Require explicit FBX channel mappings. A shared file can serve
    // multiple channels, but the raw property still must be supported.
    std::array<const ufbx_texture*,3> textures{};
    for (const auto& entry : source.textures) {
        const auto prop=view(entry.material_prop);
        std::size_t channel=maps.size();
        if (prop=="DiffuseColor"||prop=="BaseColor") channel=0;
        if (prop=="EmissiveColor"||prop=="Emissive") channel=1;
        if (prop=="NormalMap") channel=2;
        if (channel==maps.size() || textures[channel] || !entry.texture ||
            maps[channel]->texture!=entry.texture || !maps[channel]->texture_enabled ||
            maps[channel]->feature_disabled)
            return fail("FBX unsupported or ambiguous material texture channel");
        textures[channel]=entry.texture;
        if (!mesh.vertex_uv.exists ||
            (!view(entry.texture->uv_set).empty() && (!mesh.uv_sets.count ||
                view(mesh.uv_sets.data[0].name)!=view(entry.texture->uv_set))))
            return fail("FBX texture requires the first UV set");
    }
    for (std::size_t channel=0;channel<maps.size();++channel)
        if (maps[channel]->texture!=textures[channel])
            return fail("FBX unsupported or ambiguous material texture mapping");
    if (textures[2]&&!hasBasis)
        return fail("FBX normal texture requires authored UV0 tangents and bitangents");
    if (const auto cached=materials.find(&source);cached!=materials.end()) {
        candidate.material=cached->second;
        candidate.pbrMetallic=candidate.material->metallicFactor;
        candidate.pbrRoughness=std::max(0.045f,candidate.material->roughnessFactor);
    } else {
        auto mat=std::make_shared<horizon::MaterialAssetV1>();

        using horizon::ColorEncodingV1;
        if ((textures[0] && !loadTexture(*textures[0],filePath,mat->baseColor,
                ColorEncodingV1::SRGB,mat->wrapU,mat->wrapV,decodedBytes,error)) ||
            (textures[1] && !loadTexture(*textures[1],filePath,mat->emissive,
                ColorEncodingV1::SRGB,mat->emissiveWrapU,mat->emissiveWrapV,
                decodedBytes,error)) ||
            (textures[2] && !loadTexture(*textures[2],filePath,mat->normalMap,
                ColorEncodingV1::Linear,mat->normalWrapU,mat->normalWrapV,
                decodedBytes,error)))
            return false;
        if (textures[2]) {
            // Imported UV0 reverses V, so preserve the source +B
            // direction by inverting the tangent-space Y channel.
            auto& rgba=mat->normalMap.rgba;
            for (std::size_t i=1;i<rgba.size();i+=4)
                rgba[i]=static_cast<std::uint8_t>(255u-rgba[i]);
        }
        const auto color=pbr.base_color.value_vec3;
        const auto factor=pbr.base_factor.value_real;
        if (!finite(color)||!finite(factor)||!finite(pbr.metalness.value_real)||
            !finite(pbr.roughness.value_real)||!finite(pbr.opacity.value_real))
            return fail("FBX nonfinite material");
        if (pbr.base_color.has_value) {
            mat->baseColorFactor={clamp01(color.x*factor),clamp01(color.y*factor),
                                  clamp01(color.z*factor),1.0f};
        }
        if (pbr.metalness.has_value) mat->metallicFactor=clamp01(pbr.metalness.value_real);
        if (pbr.roughness.has_value) mat->roughnessFactor=std::max(0.045f,clamp01(pbr.roughness.value_real));
        if (pbr.opacity.has_value) {
            mat->baseColorFactor[3]=clamp01(pbr.opacity.value_real);
            if (mat->baseColorFactor[3]<1.0f) mat->alphaMode=horizon::AlphaModeV1::Blend;
        }
        if (pbr.emission_color.has_value || textures[1]) {
            const auto emission=pbr.emission_color.has_value
                ?pbr.emission_color.value_vec3:one;
            const auto strength=pbr.emission_factor.has_value
                ?pbr.emission_factor.value_real:ufbx_real{1};
            if (!finite(emission)||!finite(strength))
                return fail("FBX nonfinite emissive material");
            const std::array channels{emission.x*strength,emission.y*strength,
                                      emission.z*strength};
            for (std::size_t c=0;c<channels.size();++c) {
                if (!finite(channels[c])||channels[c]<0||channels[c]>1)
                    return fail("FBX emissive factors outside the supported [0,1] range");
                mat->emissiveFactor[c]=float(channels[c]);
            }
        }
        candidate.pbrMetallic=mat->metallicFactor;
        candidate.pbrRoughness=std::max(0.045f,mat->roughnessFactor);
        candidate.material=std::move(mat);
        materials.emplace(&source,candidate.material);
    }
    if(!candidate.material||!horizon::ValidateMaterialAssetV1(*candidate.material))
        return fail("FBX invalid decoded material");
    return true;
}
}
