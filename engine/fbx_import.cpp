#include "fbx_import.h"
#include "png_image.h"
#include "ufbx.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <memory>
#include <string_view>
#include <tuple>
#include <vector>

namespace black {
namespace {
constexpr std::size_t MaxFile=128u*1024u*1024u;
constexpr std::size_t MaxCorners=3'000'000;
constexpr std::size_t MaxFaceCorners=4096;
constexpr std::size_t MaxParts=4096;
constexpr std::size_t MaxParserMemory=256u*1024u*1024u;
bool finite(ufbx_real f) {return std::isfinite(f) && std::abs(f)<=std::numeric_limits<float>::max();}
bool finite(ufbx_vec3 v) {return finite(v.x)&&finite(v.y)&&finite(v.z);}
float clamp01(ufbx_real f) {return static_cast<float>(std::clamp(f,ufbx_real(0),ufbx_real(1)));}
constexpr std::size_t MaxPngBytes=16u*1024u*1024u;
constexpr std::size_t MaxDecodedTextureBytes=128u*1024u*1024u;

std::string_view view(ufbx_string value) {
    return value.length ? std::string_view(value.data,value.length) : std::string_view{};
}

bool readRelativeTexture(ufbx_string filename, const std::filesystem::path& fbxPath,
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
    if (!input || size<=0 || static_cast<std::uint64_t>(size)>MaxPngBytes) {
        error="FBX texture missing, empty, or larger than 16 MiB"; return false;
    }
    bytes.resize(static_cast<std::size_t>(size));
    input.seekg(0);
    if (!input.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()))) {
        error="FBX texture read failed"; return false;
    }
    return true;
}

bool loadBaseColor(const ufbx_texture& texture, const std::filesystem::path& fbxPath,
                   horizon::MaterialAssetV1& material, std::size_t& decodedBytes,
                   std::string& error) {
    if (texture.type!=UFBX_TEXTURE_FILE || texture.shader || texture.has_uv_transform ||
        (texture.wrap_u!=UFBX_WRAP_REPEAT && texture.wrap_u!=UFBX_WRAP_CLAMP) ||
        (texture.wrap_v!=UFBX_WRAP_REPEAT && texture.wrap_v!=UFBX_WRAP_CLAMP)) {
        error="FBX layered, procedural, or transformed base-color texture is unsupported";
        return false;
    }
    std::vector<std::uint8_t> local;
    std::span<const std::uint8_t> encoded;
    if (texture.content.size) {
        if (!texture.content.data || texture.content.size>MaxPngBytes) {
            error="FBX embedded PNG exceeds 16 MiB"; return false;
        }
        encoded={static_cast<const std::uint8_t*>(texture.content.data),texture.content.size};
    } else {
        if (!readRelativeTexture(texture.relative_filename,fbxPath,local,error)) return false;
        encoded=local;
    }
    DecodedImageRgba8V1 decoded;
    if (!DecodePngRgba8V1(encoded,decoded,error)) {
        error="FBX base color must be a supported PNG: "+error; return false;
    }
    if (decoded.rgba.size()>MaxDecodedTextureBytes-decodedBytes) {
        error="FBX scene exceeds decoded texture budget"; return false;
    }
    decodedBytes+=decoded.rgba.size();
    material.baseColor={decoded.width,decoded.height,horizon::ColorEncodingV1::SRGB,
                        std::move(decoded.rgba)};
    material.wrapU=texture.wrap_u==UFBX_WRAP_REPEAT?horizon::TextureAddressV1::Repeat:
                                                        horizon::TextureAddressV1::Clamp;
    material.wrapV=texture.wrap_v==UFBX_WRAP_REPEAT?horizon::TextureAddressV1::Repeat:
                                                        horizon::TextureAddressV1::Clamp;
    return true;
}

}
bool ImportFbxStaticParts(const std::wstring& path,
                          std::vector<ImportedStaticPart>& output, std::string& error) {
    const auto fail=[&](const char* reason){ error=reason; return false; };
    try {
        std::ifstream file(std::filesystem::path(path),std::ios::binary|std::ios::ate);
        const auto size=file.tellg();
        if (!file || size<=0 || static_cast<std::uint64_t>(size)>MaxFile)
            return fail("FBX missing, empty, or larger than 128 MiB");
        std::vector<char> bytes(static_cast<std::size_t>(size));
        file.seekg(0);
        if (!file.read(bytes.data(),static_cast<std::streamsize>(bytes.size())))
            return fail("FBX read failed");
        ufbx_load_opts opts{};
        opts.file_format=UFBX_FILE_FORMAT_FBX;
        opts.load_external_files=false;
        opts.ignore_embedded=false;
        opts.ignore_animation=true;
        opts.index_error_handling=UFBX_INDEX_ERROR_HANDLING_ABORT_LOADING;
        opts.node_depth_limit=128;
        opts.temp_allocator.memory_limit=MaxParserMemory;
        opts.result_allocator.memory_limit=MaxParserMemory;
        opts.target_axes=ufbx_axes_right_handed_y_up;
        opts.target_unit_meters=1.0;
        opts.generate_missing_normals=true;
        opts.use_blender_pbr_material=true;
        ufbx_error parseError{};
        std::unique_ptr<ufbx_scene,decltype(&ufbx_free_scene)> scene(
            ufbx_load_memory(bytes.data(),bytes.size(),&opts,&parseError),&ufbx_free_scene);
        if (!scene) {
            char diagnostic[512]{};
            ufbx_format_error(diagnostic,sizeof(diagnostic),&parseError);
            error=std::string("FBX parser: ")+diagnostic;
            return {};
        }
        if (scene->metadata.file_format!=UFBX_FILE_FORMAT_FBX || !scene->meshes.count)
            return fail("FBX contains no mesh geometry");
        using Key=std::tuple<uint32_t,uint32_t,uint32_t>;
        struct PartBuild {
            ImportedStaticPart part;
            std::map<Key,uint32_t> vertices;
        };
        std::vector<ImportedStaticPart> candidateParts;
        std::size_t totalCorners=0;
        std::size_t decodedBytes=0;
        std::map<const ufbx_material*,std::shared_ptr<const horizon::MaterialAssetV1>> materials;
        for (const auto* meshPtr : scene->meshes) {
            const auto& mesh=*meshPtr;
            if (!mesh.instances.count || mesh.all_deformers.count)
                return fail("FBX orphan meshes and deformers are unsupported");
            if (!mesh.vertex_position.exists || !mesh.vertex_normal.exists ||
                !mesh.num_triangles || mesh.num_triangles>MaxCorners/3 ||
                mesh.num_indices>MaxCorners || mesh.max_face_triangles>MaxFaceCorners-2 ||
                mesh.num_empty_faces || mesh.num_point_faces || mesh.num_line_faces ||
                (mesh.face_material.count && mesh.face_material.count!=mesh.faces.count) ||
                (mesh.face_hole.count && mesh.face_hole.count!=mesh.faces.count))
                return fail("FBX unsupported or excessive geometry");
            std::vector<uint32_t> triangulated(mesh.max_face_triangles*3);
            for (const auto* nodePtr : mesh.instances) {
                if (mesh.num_triangles*3>MaxCorners-totalCorners)
                    return fail("FBX scene exceeds combined triangle limit");
                totalCorners+=mesh.num_triangles*3;
                const auto& node=*nodePtr;
                const auto determinant=ufbx_matrix_determinant(&node.geometry_to_world);
                if (!finite(determinant)||std::abs(determinant)<1e-18)
                    return fail("FBX singular transform");
                const auto normals=ufbx_matrix_for_normals(&node.geometry_to_world);
                std::map<uint32_t,PartBuild> builds;
                std::size_t nodeCorners=0;
                for (std::size_t faceIndex=0;faceIndex<mesh.faces.count;++faceIndex) {
                    const auto slot=mesh.face_material.count?mesh.face_material.data[faceIndex]:0u;
                    if ((node.materials.count && slot>=node.materials.count) ||
                        (!node.materials.count && slot!=0u))
                        return fail("FBX invalid material slot");
                    auto existing=builds.find(slot);
                    if (existing==builds.end() && builds.size()+candidateParts.size()>=MaxParts)
                        return fail("FBX scene exceeds material part limit");
                    auto [build, isNew]=builds.try_emplace(slot);
                    auto& candidate=build->second.part.mesh;
                    auto& vertices=build->second.vertices;
                    if (isNew) {
                        auto& name=build->second.part.name;
                        if (node.name.length) name.assign(node.name.data,node.name.length);
                        if (name.empty()) name="Mesh";
                        // Stable, unambiguous even with repeated FBX node names.
                        name+="/"+std::to_string(node.typed_id)+"/"+std::to_string(slot);
                        if (node.materials.count && node.materials.data[slot]) {
                            const auto& source=*node.materials.data[slot];
                            const auto& pbr=source.pbr;
                            const auto* texture=pbr.base_color.texture;
                            if (source.textures.count) {
                                if (source.textures.count!=1 || !texture ||
                                    source.textures.data[0].texture!=texture ||
                                    !pbr.base_color.texture_enabled || pbr.base_color.feature_disabled)
                                    return fail("FBX supports only a file PNG on the base-color channel");
                                if (!mesh.vertex_uv.exists ||
                                    (!view(texture->uv_set).empty() && (!mesh.uv_sets.count ||
                                        view(mesh.uv_sets.data[0].name)!=view(texture->uv_set))))
                                    return fail("FBX base-color PNG requires the first UV set");
                            } else if (texture) {
                                return fail("FBX ambiguous base-color texture");
                            }
                            if (const auto cached=materials.find(&source);cached!=materials.end()) {
                                candidate.material=cached->second;
                                candidate.pbrMetallic=candidate.material->metallicFactor;
                                candidate.pbrRoughness=std::max(0.045f,candidate.material->roughnessFactor);
                            } else {
                                auto mat=std::make_shared<horizon::MaterialAssetV1>();
                                if (texture && !loadBaseColor(*texture,std::filesystem::path(path),
                                                              *mat,decodedBytes,error))
                                    return false;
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
                                candidate.pbrMetallic=mat->metallicFactor;
                                candidate.pbrRoughness=std::max(0.045f,mat->roughnessFactor);
                                candidate.material=std::move(mat);
                                materials.emplace(&source,candidate.material);
                            }
                        }
                    }
                    if (mesh.face_hole.count && mesh.face_hole.data[faceIndex]) return fail("FBX face holes unsupported");
                    const auto face=mesh.faces.data[faceIndex];
                    if (face.num_indices<3 || face.num_indices>MaxFaceCorners ||
                        face.index_begin>mesh.num_indices || face.num_indices>mesh.num_indices-face.index_begin)
                        return fail("FBX invalid polygon");
                    const auto tris=ufbx_triangulate_face(triangulated.data(),triangulated.size(),&mesh,face);
                    if (tris!=face.num_indices-2 || tris>triangulated.size()/3)
                        return fail("FBX triangulation failed");
                    for (size_t j=0;j<tris*3;++j) {
                        auto k=j;
                        if(determinant<0) {if(j%3==1) ++k; else if(j%3==2) --k;}
                        const auto corner=triangulated[k];
                        if (corner>=mesh.vertex_position.indices.count||corner>=mesh.vertex_normal.indices.count||
                            (mesh.vertex_uv.exists&&corner>=mesh.vertex_uv.indices.count))
                            return fail("FBX invalid corner");
                        const auto pi=mesh.vertex_position.indices.data[corner],ni=mesh.vertex_normal.indices.data[corner];
                        const auto ui=mesh.vertex_uv.exists?mesh.vertex_uv.indices.data[corner]:0u;
                        if (pi>=mesh.vertex_position.values.count||ni>=mesh.vertex_normal.values.count||
                            (mesh.vertex_uv.exists&&ui>=mesh.vertex_uv.values.count))
                            return fail("FBX invalid attribute");
                        const Key key{pi,ni,ui};
                        auto itr=vertices.find(key);
                        if(itr==vertices.end()) {
                            auto pos=ufbx_transform_position(&node.geometry_to_world,mesh.vertex_position.values.data[pi]);
                            auto normal=ufbx_vec3_normalize(ufbx_transform_direction(&normals,mesh.vertex_normal.values.data[ni]));
                            if(!finite(pos)||!finite(normal)) return fail("FBX invalid vertex");
                            const auto id=static_cast<uint32_t>(candidate.vertices.size());
                            candidate.vertices.push_back({{float(pos.x),float(pos.y),float(pos.z)},{1,1,1}});
                            candidate.normals.push_back({float(normal.x),float(normal.y),float(normal.z)});
                            if(mesh.vertex_uv.exists) {
                                auto uv=mesh.vertex_uv.values.data[ui];
                                if(!finite(uv.x)||!finite(1.0-uv.y)) return fail("FBX invalid UV");
                                candidate.texcoords0.push_back({float(uv.x),float(1.0-uv.y)});
                            }
                            itr=vertices.emplace(key,id).first;
                        }
                        candidate.indices.push_back(itr->second);
                    }
                    if(candidate.material)
                        candidate.triangleMaterialIds.insert(candidate.triangleMaterialIds.end(),tris,0u);
                    nodeCorners+=tris*3;
                }
                if (nodeCorners!=mesh.num_triangles*3)
                    return fail("FBX inconsistent triangle count");
                for (auto& [slot, build] : builds) {
                    if (build.part.mesh.indices.empty() ||
                        !ValidateMeshAttributeStreams(build.part.mesh))
                        return fail("FBX inconsistent output streams");
                    candidateParts.push_back(std::move(build.part));
                }
            }
        }
        if (candidateParts.empty()) return fail("FBX contains no drawable parts");
        output=std::move(candidateParts); error.clear(); return true;
    } catch (const std::exception&) {
        return fail("FBX import allocation or I/O failed");
    }
}
FbxImportResult ImportFbxMesh(const std::wstring& path, MeshData& output, std::string& error) {
    std::vector<ImportedStaticPart> parts;
    if (!ImportFbxStaticParts(path,parts,error)) return {};
    if (parts.size()!=1) {
        error="FBX has multiple static parts; use ImportFbxStaticParts";
        return {};
    }
    output=std::move(parts.front().mesh);
    return {true};
}

}
