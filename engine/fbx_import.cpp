#include "fbx_import.h"
#include "ufbx.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <memory>
#include <tuple>
#include <vector>

namespace black {
namespace {
constexpr std::size_t MaxFile=128u*1024u*1024u;
constexpr std::size_t MaxCorners=3'000'000;
constexpr std::size_t MaxFaceCorners=4096;
constexpr std::size_t MaxParserMemory=256u*1024u*1024u;
bool finite(ufbx_real f) {return std::isfinite(f) && std::abs(f)<=std::numeric_limits<float>::max();}
bool finite(ufbx_vec3 v) {return finite(v.x)&&finite(v.y)&&finite(v.z);}
float clamp01(ufbx_real f) {return static_cast<float>(std::clamp(f,ufbx_real(0),ufbx_real(1)));}
}
FbxImportResult ImportFbxMesh(const std::wstring& path, MeshData& output, std::string& error) {
    const auto fail=[&](const char* reason){ error=reason; return FbxImportResult{}; };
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
        opts.ignore_embedded=true;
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
        if (scene->metadata.file_format!=UFBX_FILE_FORMAT_FBX || scene->meshes.count!=1)
            return fail("FBX static subset requires exactly one mesh");
        const auto& mesh=*scene->meshes.data[0];
        if (mesh.instances.count!=1 || mesh.all_deformers.count)
            return fail("FBX mesh instances/deformers are unsupported");
        if (!mesh.vertex_position.exists || !mesh.vertex_normal.exists ||
            !mesh.num_triangles || mesh.num_triangles>MaxCorners/3 ||
            mesh.num_indices>MaxCorners || mesh.max_face_triangles>MaxFaceCorners-2 ||
            mesh.num_empty_faces || mesh.num_point_faces || mesh.num_line_faces)
            return fail("FBX unsupported or excessive geometry");
        const auto& node=*mesh.instances.data[0];
        if (node.materials.count>1)
            return fail("FBX multiple materials require material splitting");
        MeshData candidate;
        if (node.materials.count==1 && node.materials.data[0]) {
            const auto& source=*node.materials.data[0];
            if (source.textures.count)
                return fail("FBX textures are not yet supported");
            auto mat=std::make_shared<horizon::MaterialAssetV1>();
            const auto& pbr=source.pbr;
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
        }
        const auto determinant=ufbx_matrix_determinant(&node.geometry_to_world);
        if (!finite(determinant)||std::abs(determinant)<1e-18) return fail("FBX singular transform");
        const auto normals=ufbx_matrix_for_normals(&node.geometry_to_world);
        std::vector<uint32_t> triangulated(mesh.max_face_triangles*3);
        using Key=std::tuple<uint32_t,uint32_t,uint32_t>;
        std::map<Key,uint32_t> vertices;
        candidate.indices.reserve(mesh.num_triangles*3);
        for (size_t faceIndex=0;faceIndex<mesh.faces.count;++faceIndex) {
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
                    if(determinant<0) {normal.x=-normal.x; normal.y=-normal.y; normal.z=-normal.z;}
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
            if(node.materials.count==1)
                candidate.triangleMaterialIds.insert(candidate.triangleMaterialIds.end(),tris,0u);
        }
        if(candidate.indices.size()!=mesh.num_triangles*3||!ValidateMeshAttributeStreams(candidate))
            return fail("FBX inconsistent output streams");
        output=std::move(candidate); error.clear(); return {true};
    } catch (const std::exception&) {
        return fail("FBX import allocation or I/O failed");
    }
}
}
