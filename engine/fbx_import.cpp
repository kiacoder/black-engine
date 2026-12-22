#include "fbx_import.h"
#include "fbx_material_import_internal.h"
#include "png_image.h"
#include "jpeg_image.h"
#include "ufbx.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <memory>
#include <string_view>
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
ufbx_real dot(ufbx_vec3 a, ufbx_vec3 b) {
    return a.x*b.x+a.y*b.y+a.z*b.z;
}
ufbx_vec3 makeVec3(ufbx_real x,ufbx_real y,ufbx_real z) {
    ufbx_vec3 v{};
    v.x=x; v.y=y; v.z=z;
    return v;
}
ufbx_vec3 cross(ufbx_vec3 a, ufbx_vec3 b) {
    return makeVec3(a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x);
}
bool tangentBasis(ufbx_vec3 n, ufbx_vec3 localT, ufbx_vec3 localB,
                  const ufbx_matrix& world, MeshTangent& out) {
    auto t=ufbx_transform_direction(&world,localT);
    auto b=ufbx_transform_direction(&world,localB);
    if (!finite(t)||!finite(b)||dot(n,n)<0.99) return false;
    t=ufbx_vec3_normalize(t);
    b=ufbx_vec3_normalize(b);
    const auto projection=dot(n,t);
    t=makeVec3(t.x-projection*n.x,t.y-projection*n.y,t.z-projection*n.z);
    if (dot(t,t)<1e-12) return false;
    t=ufbx_vec3_normalize(t);
    const auto handedness=dot(cross(n,t),b);
    if (!finite(handedness)||std::abs(handedness)<1e-6) return false;
    // UVs are stored with v=1-v. Handedness is derived from the transformed
    // vectors (it already includes negative-scale instances); flip for V once.
    out={float(t.x),float(t.y),float(t.z),handedness>0.0?-1.0f:1.0f};
    return true;
}

template<class Attribute>
bool cornerIndex(const Attribute& attribute, std::uint32_t corner, std::uint32_t& index) {
    if (!attribute.exists) { index=0; return true; }
    if (corner>=attribute.indices.count) return false;
    index=attribute.indices.data[corner];
    return index<attribute.values.count;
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
        if(scene->line_curves.count||scene->nurbs_curves.count||scene->nurbs_surfaces.count||
           scene->nurbs_trim_surfaces.count)
            return fail("FBX curve and NURBS geometry require a polygon mesh export");
        using Key=std::array<std::uint32_t,6>;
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
            if (mesh.uv_sets.count>1)
                return fail("FBX multiple UV sets cannot be represented; export a single UV set");
            if (mesh.color_sets.count>1)
                return fail("FBX multiple vertex color layers cannot be represented");
            if (mesh.vertex_tangent.exists!=mesh.vertex_bitangent.exists ||
                (mesh.vertex_tangent.exists&&!mesh.vertex_uv.exists))
                return fail("FBX authored tangent basis requires UV0 and both vectors");
            const bool hasBasis=mesh.vertex_tangent.exists;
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
                            if(!fbx_detail::ReadMaterial(source,mesh,hasBasis,std::filesystem::path(path),
                                    candidate,materials,decodedBytes,error))return false;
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
                        std::uint32_t pi,ni,ui,ci,ti,bi;
                        if (!cornerIndex(mesh.vertex_position,corner,pi) ||
                            !cornerIndex(mesh.vertex_normal,corner,ni) ||
                            !cornerIndex(mesh.vertex_uv,corner,ui) ||
                            !cornerIndex(mesh.vertex_color,corner,ci) ||
                            !cornerIndex(mesh.vertex_tangent,corner,ti) ||
                            !cornerIndex(mesh.vertex_bitangent,corner,bi))
                            return fail("FBX invalid corner attribute");
                        const Key key{pi,ni,ui,ci,ti,bi};
                        auto itr=vertices.find(key);
                        if(itr==vertices.end()) {
                            auto pos=ufbx_transform_position(&node.geometry_to_world,mesh.vertex_position.values.data[pi]);
                            auto normal=ufbx_vec3_normalize(ufbx_transform_direction(&normals,mesh.vertex_normal.values.data[ni]));
                            if(!finite(pos)||!finite(normal)) return fail("FBX invalid vertex");
                            const auto id=static_cast<uint32_t>(candidate.vertices.size());
                            MeshVertex vertex{{float(pos.x),float(pos.y),float(pos.z)},{1,1,1}};
                            if (mesh.vertex_color.exists) {
                                const auto rgba=mesh.vertex_color.values.data[ci];
                                if (!finite(rgba.x)||!finite(rgba.y)||!finite(rgba.z)||!finite(rgba.w)||std::abs(rgba.w-1.0)>1e-5)
                                    return fail("FBX invalid vertex RGB or unsupported nonopaque vertex alpha");
                                vertex.color[0]=float(rgba.x);
                                vertex.color[1]=float(rgba.y);
                                vertex.color[2]=float(rgba.z);
                            }
                            if (hasBasis) {
                                MeshTangent tangent{};
                                if (!tangentBasis(normal,mesh.vertex_tangent.values.data[ti],
                                      mesh.vertex_bitangent.values.data[bi],node.geometry_to_world,tangent))
                                    return fail("FBX degenerate authored tangent basis");
                                candidate.tangents.push_back(tangent);
                            }
                            candidate.vertices.push_back(vertex);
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
