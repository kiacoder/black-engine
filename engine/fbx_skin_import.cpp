#include "fbx_skin_import.h"
#include "skin_deform.h"
#include "ufbx.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <set>
#include <string_view>
#include <utility>

namespace black {
namespace {
constexpr std::size_t MaxFile=128u*1024u*1024u, MaxMemory=256u*1024u*1024u;
constexpr std::size_t MaxCorners=3'000'000, MaxFaceCorners=4096, MaxParts=4096,
    MaxVertices=2'000'000, MaxJoints=8192, MaxSkinWeights=8'000'000;
using Key=std::array<std::uint32_t,6>;
using Scene=std::unique_ptr<ufbx_scene,decltype(&ufbx_free_scene)>;
struct Weight {
    MeshJointIndices joints{};
    MeshJointWeights weights{};
};
struct DraftPart {
    ImportedFbxSkinPartV1 part;
    std::map<Key,std::uint32_t> corners;
};
bool FitFloat(double f) {
    return std::isfinite(f)&&std::abs(f)<=std::numeric_limits<float>::max();
}
bool FitFloat(ufbx_vec3 v) { return FitFloat(v.x)&&FitFloat(v.y)&&FitFloat(v.z); }
bool Matrix(const ufbx_matrix& src,math::Mat4& dest) {
    dest.values={};
    for(std::size_t i=0;i<4;++i) {
        const auto col=src.cols[i];
        if(!FitFloat(col)) return false;
        dest.at(static_cast<int>(i),0)=static_cast<float>(col.x);
        dest.at(static_cast<int>(i),1)=static_cast<float>(col.y);
        dest.at(static_cast<int>(i),2)=static_cast<float>(col.z);
    }
    dest.at(3,3)=1.0f;
    return true;
}
bool MatrixEquals(const math::Mat4& a,const math::Mat4& b) {
    for(std::size_t i=0;i<a.values.size();++i)
        if(std::abs(a.values[i]-b.values[i])>1e-5f*(1.f+std::abs(a.values[i]))) return false;
    return true;
}
bool Affine(const math::Mat4& m) {
    return std::all_of(m.values.begin(),m.values.end(),[](float v){return std::isfinite(v);})&&
        m.at(0,3)==0&&m.at(1,3)==0&&m.at(2,3)==0&&m.at(3,3)==1;
}
bool Fail(std::string& error,const char* msg) {
    error=msg;
    return false;
}
template<class Attr>
bool Index(const Attr& attr,std::uint32_t corner,std::uint32_t& result) {
    if(!attr.exists) {result=0;return true;}
    if(corner>=attr.indices.count) return false;
    result=attr.indices.data[corner];
    return result<attr.values.count;
}
double Dot(ufbx_vec3 a,ufbx_vec3 b) {return a.x*b.x+a.y*b.y+a.z*b.z;}
ufbx_vec3 Cross(ufbx_vec3 a,ufbx_vec3 b) {ufbx_vec3 result{};result.x=a.y*b.z-a.z*b.y;result.y=a.z*b.x-a.x*b.z;result.z=a.x*b.y-a.y*b.x;return result;}
bool Tangent(ufbx_vec3 n,ufbx_vec3 t,ufbx_vec3 b,MeshTangent& out) {
    if(!FitFloat(t)||!FitFloat(b)) return false;
    t=ufbx_vec3_normalize(t); b=ufbx_vec3_normalize(b);
    const auto along=Dot(n,t);
    t.x-=along*n.x;t.y-=along*n.y;t.z-=along*n.z;
    if(Dot(t,t)<1e-12) return false;
    t=ufbx_vec3_normalize(t);
    const auto sign=Dot(Cross(n,t),b);
    if(!std::isfinite(sign)||std::abs(sign)<1e-6) return false;
    out={float(t.x),float(t.y),float(t.z),sign>0?-1.f:1.f}; // negate W for top-left V
    return true;
}
float Clamp01(double x) {return static_cast<float>(std::clamp(x,0.0,1.0));}
bool Material(const ufbx_material& source,MeshData& mesh,std::string& error) {
    if(source.textures.count)
        return Fail(error,"FBX skin v1 does not import textured materials");
    const auto& pbr=source.pbr;
    auto dst=std::make_shared<horizon::MaterialAssetV1>();
    if(pbr.base_color.has_value) {
        const auto c=pbr.base_color.value_vec3;
        const auto f=pbr.base_factor.value_real;
        if(!FitFloat(c)||!FitFloat(f)) return Fail(error,"Invalid FBX skin base color");
        dst->baseColorFactor={Clamp01(c.x*f),Clamp01(c.y*f),Clamp01(c.z*f),1};
    }
    if(!FitFloat(pbr.metalness.value_real)||!FitFloat(pbr.roughness.value_real)||
       !FitFloat(pbr.opacity.value_real)) return Fail(error,"Invalid FBX skin material factors");
    if(pbr.metalness.has_value) dst->metallicFactor=Clamp01(pbr.metalness.value_real);
    if(pbr.roughness.has_value) dst->roughnessFactor=std::max(0.045f,Clamp01(pbr.roughness.value_real));
    if(pbr.opacity.has_value) {
        dst->baseColorFactor[3]=Clamp01(pbr.opacity.value_real);
        if(dst->baseColorFactor[3]<1) dst->alphaMode=horizon::AlphaModeV1::Blend;
    }
    if(pbr.emission_color.has_value) {
        const auto c=pbr.emission_color.value_vec3;
        const double f=pbr.emission_factor.has_value?pbr.emission_factor.value_real:1;
        if(!FitFloat(c)||!FitFloat(f)) return Fail(error,"Invalid FBX skin emissive factors");
        const std::array rgb{c.x*f,c.y*f,c.z*f};
        for(std::size_t k=0;k<rgb.size();++k) {
            if(rgb[k]<0||rgb[k]>1) return Fail(error,"FBX skin emissive value outside [0,1]");
            dst->emissiveFactor[k]=static_cast<float>(rgb[k]);
        }
    }
    mesh.pbrMetallic=dst->metallicFactor;
    mesh.pbrRoughness=dst->roughnessFactor;
    mesh.material=std::move(dst);
    return true;
}
bool ReadWeights(const ufbx_mesh& mesh,const ufbx_skin_deformer& skin,
                 const std::map<std::uint32_t,std::size_t>& nodeIds,
                 ImportedFbxSkinV1& dest,std::vector<Weight>& weights,
                 std::size_t& totalWeights,std::string& error) {
    if(skin.skinning_method!=UFBX_SKINNING_METHOD_LINEAR || skin.num_dq_weights)
        return Fail(error,"FBX skeletal importer supports linear-blend skinning only");
    if(skin.clusters.count==0||skin.clusters.count>MaxJoints||
       skin.vertices.count!=mesh.num_vertices||skin.weights.count>MaxSkinWeights-totalWeights||
       skin.name.length>4096)
        return Fail(error,"FBX skin joint or weight budget is invalid");
    totalWeights+=skin.weights.count;
    dest.sourceId=skin.typed_id;
    if(skin.name.length) dest.name.assign(skin.name.data,skin.name.length);
    std::set<std::uint32_t> seen;
    std::size_t rawWeightCount=0;
    for(const auto* cluster:skin.clusters) {
        if(!cluster||!cluster->bone_node||!nodeIds.contains(cluster->bone_node->typed_id)||
           !seen.emplace(cluster->bone_node->typed_id).second||
           cluster->num_weights>MaxSkinWeights-rawWeightCount||
           cluster->vertices.count!=cluster->num_weights||cluster->weights.count!=cluster->num_weights)
            return Fail(error,"FBX duplicate or malformed skin cluster");
        math::Mat4 bind;
        const auto determinant=ufbx_matrix_determinant(&cluster->geometry_to_bone);
        if(!std::isfinite(determinant)||determinant==0||!Matrix(cluster->geometry_to_bone,bind))
            return Fail(error,"FBX inverse bind matrix is singular or invalid");
        dest.joints.push_back(static_cast<std::uint32_t>(nodeIds.at(cluster->bone_node->typed_id)));
        dest.jointSourceIds.push_back(cluster->bone_node->typed_id);
        dest.clusters.push_back(cluster->typed_id);
        dest.inverseBind.push_back(bind);
        rawWeightCount+=cluster->num_weights;
        for(std::size_t i=0;i<cluster->num_weights;++i)
            if(cluster->vertices.data[i]>=mesh.num_vertices||
               !std::isfinite(cluster->weights.data[i])||cluster->weights.data[i]<0)
                return Fail(error,"FBX cluster contains a negative or invalid vertex weight");
    }
    weights.resize(mesh.num_vertices);
    for(std::size_t i=0;i<weights.size();++i) {
        const auto& source=skin.vertices.data[i];
        if(source.weight_begin>skin.weights.count||source.num_weights>skin.weights.count-source.weight_begin)
            return Fail(error,"FBX vertex skin weight range is invalid");
        auto& dst=weights[i];
        std::array<double,4> raw{};
        std::size_t k=0;
        double sum=0;
        for(std::size_t j=0;j<source.num_weights;++j) {
            const auto& influence=skin.weights.data[source.weight_begin+j];
            if(influence.cluster_index>=skin.clusters.count||
               !std::isfinite(influence.weight)||influence.weight<0)
                return Fail(error,"FBX invalid skeletal influence");
            if(influence.weight==0) continue;
            if(k==4) return Fail(error,"FBX vertex has more than four positive skin influences");
            for(std::size_t p=0;p<k;++p)
                if(dst.joints[p]==influence.cluster_index)
                    return Fail(error,"FBX vertex repeats a skin joint");
            dst.joints[k]=static_cast<std::uint16_t>(influence.cluster_index);
            raw[k++]=influence.weight;
            sum+=influence.weight;
        }
        if(!std::isfinite(sum)||sum<=0)
            return Fail(error,"FBX skeletal mesh contains an unweighted vertex");
        for(std::size_t j=0;j<k;++j) {
            dst.weights[j]=static_cast<float>(raw[j]/sum);
            if(dst.weights[j]<=0) return Fail(error,"FBX skin influence underflows engine precision");
        }
    }
    return true;
}
bool BuildMesh(const ufbx_mesh& mesh,const ufbx_node& node,std::uint32_t nodeIndex,
               std::uint32_t skinIndex,const std::vector<Weight>& weights,
               std::vector<ImportedFbxSkinPartV1>& output,std::size_t& vertices,
               std::string& error) {
    const bool basis=mesh.vertex_tangent.exists;
    std::map<std::uint32_t,DraftPart> drafts;
    std::vector<std::uint32_t> triangles(mesh.max_face_triangles*3);
    std::size_t count=0;
    for(std::size_t i=0;i<mesh.faces.count;++i) {
        const auto face=mesh.faces.data[i];
        if(face.num_indices<3||face.num_indices>MaxFaceCorners||
           face.index_begin>mesh.num_indices||face.num_indices>mesh.num_indices-face.index_begin||
           (mesh.face_hole.count&&mesh.face_hole.data[i]))
            return Fail(error,"FBX invalid or unsupported skinned polygon");
        const auto slot=mesh.face_material.count?mesh.face_material.data[i]:0u;
        if((node.materials.count&&slot>=node.materials.count)||(!node.materials.count&&slot!=0))
            return Fail(error,"FBX skinned material slot is invalid");
        auto match=drafts.find(slot);
        if(match==drafts.end()) {
            if(drafts.size()+output.size()>=MaxParts)
                return Fail(error,"FBX skin mesh part limit exceeded");
            match=drafts.try_emplace(slot).first;
            auto& dst=match->second.part;
            dst.nodeIndex=nodeIndex;dst.meshIndex=mesh.typed_id;
            dst.primitiveIndex=slot;dst.skinIndex=skinIndex;
            if(node.materials.count&&node.materials.data[slot]&&
               !Material(*node.materials.data[slot],dst.bindMesh,error)) return false;
        }
        auto& draft=match->second;
        auto& bind=draft.part.bindMesh;
        const auto n=ufbx_triangulate_face(triangles.data(),triangles.size(),&mesh,face);
        if(n!=face.num_indices-2||n>triangles.size()/3)
            return Fail(error,"FBX skinned polygon triangulation failed");
        count+=n*3;
        for(std::size_t j=0;j<n*3;++j) {
            const auto corner=triangles[j];
            Key key{};
            if(!Index(mesh.vertex_position,corner,key[0])||!Index(mesh.vertex_normal,corner,key[1])||
               !Index(mesh.vertex_uv,corner,key[2])||!Index(mesh.vertex_color,corner,key[3])||
               !Index(mesh.vertex_tangent,corner,key[4])||!Index(mesh.vertex_bitangent,corner,key[5])||
               corner>=mesh.vertex_indices.count)
                return Fail(error,"FBX skinned polygon corner is invalid");
            // vertex_position follows the same logical source control-point
            // mapping as vertex_indices; detect any inconsistent import data.
            const auto control=mesh.vertex_indices.data[corner];
            if(control!=key[0]||control>=weights.size()) return Fail(error,"FBX invalid control point index");
            auto it=draft.corners.find(key);
            if(it==draft.corners.end()) {
                if(vertices>=MaxVertices) return Fail(error,"FBX skinned vertex budget exceeded");
                ++vertices;
                const auto p=mesh.vertex_position.values.data[key[0]];
                const auto sourceN=mesh.vertex_normal.values.data[key[1]];
                if(!FitFloat(p)||!FitFloat(sourceN)||Dot(sourceN,sourceN)<=0)
                    return Fail(error,"FBX invalid skinned position or normal");
                const auto normal=ufbx_vec3_normalize(sourceN);
                MeshVertex v{{float(p.x),float(p.y),float(p.z)},{1,1,1}};
                if(mesh.vertex_color.exists) {
                    const auto c=mesh.vertex_color.values.data[key[3]];
                    if(!FitFloat(c.x)||!FitFloat(c.y)||!FitFloat(c.z))
                        return Fail(error,"FBX invalid skinned RGB color");
                    v.color[0]=float(c.x); v.color[1]=float(c.y); v.color[2]=float(c.z);
                }
                if(mesh.vertex_uv.exists) {
                    const auto uv=mesh.vertex_uv.values.data[key[2]];
                    if(!FitFloat(uv.x)||!FitFloat(1-uv.y)) return Fail(error,"FBX invalid skinned UV");
                    bind.texcoords0.push_back({float(uv.x),float(1-uv.y)});
                }
                if(basis) {
                    MeshTangent tangent{};
                    if(!Tangent(normal,mesh.vertex_tangent.values.data[key[4]],
                        mesh.vertex_bitangent.values.data[key[5]],tangent))
                        return Fail(error,"FBX invalid skinned tangent frame");
                    bind.tangents.push_back(tangent);
                }
                it=draft.corners.emplace(key,static_cast<std::uint32_t>(bind.vertices.size())).first;
                bind.vertices.push_back(v);
                bind.normals.push_back({float(normal.x),float(normal.y),float(normal.z)});
                bind.jointIndices.push_back(weights[control].joints);
                bind.jointWeights.push_back(weights[control].weights);
            }
            bind.indices.push_back(it->second);
        }
        if(bind.material) bind.triangleMaterialIds.insert(bind.triangleMaterialIds.end(),n,0u);
    }
    if(count!=mesh.num_triangles*3) return Fail(error,"FBX invalid skinned triangle count");
    for(auto& [slot,draft]:drafts) {
        if(!ValidateMeshAttributeStreams(draft.part.bindMesh))
            return Fail(error,"FBX inconsistent skinned mesh vertex streams");
        output.push_back(std::move(draft.part));
    }
    return true;
}
}
struct FbxSkinSourceV1::Impl {
    FbxMotionSourceV1 motion;
    std::vector<ImportedFbxSkinV1> skins;
    std::vector<ImportedFbxSkinPartV1> parts;
    std::map<std::uint32_t,std::size_t> nodeIds;
};
bool FbxSkinSourceV1::Load(const std::wstring& path,std::string& error) {
    try {
        std::ifstream input(std::filesystem::path(path),std::ios::binary|std::ios::ate);
        const auto length=input.tellg();
        if(!input||length<=0||static_cast<std::uint64_t>(length)>MaxFile)
            return Fail(error,"FBX skin source missing, empty, or too large");
        std::vector<char> bytes(static_cast<std::size_t>(length));
        input.seekg(0);
        if(!input.read(bytes.data(),static_cast<std::streamsize>(bytes.size())))
            return Fail(error,"FBX skin source read failed");
        ufbx_load_opts opts{};
        opts.file_format=UFBX_FILE_FORMAT_FBX;
        opts.ignore_embedded=true;
        opts.ignore_animation=true; // retained separately in FbxMotionSourceV1
        opts.load_external_files=false;
        opts.node_depth_limit=128;
        opts.temp_allocator.memory_limit=MaxMemory;
        opts.result_allocator.memory_limit=MaxMemory;
        opts.index_error_handling=UFBX_INDEX_ERROR_HANDLING_ABORT_LOADING;
        opts.target_axes=ufbx_axes_right_handed_y_up;
        opts.target_unit_meters=1.0;
        opts.generate_missing_normals=true;
        opts.use_blender_pbr_material=true;
        ufbx_error e{};
        Scene scene(ufbx_load_memory(bytes.data(),bytes.size(),&opts,&e),&ufbx_free_scene);
        if(!scene) {
            char diagnostic[512]{};
            ufbx_format_error(diagnostic,sizeof(diagnostic),&e);
            error=std::string("FBX skin parser: ")+diagnostic;
            return false;
        }
        if(!scene->skin_deformers.count||scene->metadata.file_format!=UFBX_FILE_FORMAT_FBX)
            return Fail(error,"FBX contains no skeletal rigs");
        auto next=std::make_shared<Impl>();
        if(!next->motion.Load(path,error)) return false;
        const auto& rest=next->motion.RestPose();
        if(rest.size()!=scene->nodes.count)
            return Fail(error,"FBX motion and skin source hierarchies differ");
        for(std::size_t i=0;i<rest.size();++i)
            if(!next->nodeIds.emplace(rest[i].sourceId,i).second)
                return Fail(error,"FBX skin duplicate node identity");
        for(const auto* node:scene->nodes) {
            const auto found=next->nodeIds.find(node->typed_id);
            const auto parent=node->parent?next->nodeIds.find(node->parent->typed_id):next->nodeIds.end();
            if(found==next->nodeIds.end()||(node->parent&&parent==next->nodeIds.end()))
                return Fail(error,"FBX skin hierarchy contains missing node identity");
            const auto& motionNode=rest[found->second];
            math::Mat4 world;
            const auto parentIndex=parent!=next->nodeIds.end()?static_cast<std::uint32_t>(parent->second):UINT32_MAX;
            if(!Matrix(node->node_to_world,world)||!MatrixEquals(world,motionNode.world)||
               motionNode.parentIndex!=parentIndex||
               (node->name.length && motionNode.name!=std::string_view(node->name.data,node->name.length)))
                return Fail(error,"FBX skin and motion base poses differ");
        }
        std::size_t totalCorners=0,totalVertices=0,totalWeights=0;
        for(const auto* mesh:scene->meshes) {
            if(!mesh->skin_deformers.count) continue;
            if(mesh->skin_deformers.count!=1||mesh->all_deformers.count!=1||!mesh->instances.count)
                return Fail(error,"FBX skin requires one LBS deformer per mesh without morph or cache");
            if(!mesh->num_triangles||mesh->num_triangles>MaxCorners/3||
               mesh->num_vertices>MaxVertices||mesh->num_indices>MaxCorners||
               mesh->max_face_triangles>MaxFaceCorners-2||
               mesh->num_empty_faces||mesh->num_point_faces||mesh->num_line_faces||
               (mesh->face_material.count&&mesh->face_material.count!=mesh->faces.count)||
               (mesh->face_hole.count&&mesh->face_hole.count!=mesh->faces.count)||
               !mesh->vertex_position.exists||!mesh->vertex_normal.exists||
               mesh->uv_sets.count>1||mesh->color_sets.count>1||
               mesh->vertex_tangent.exists!=mesh->vertex_bitangent.exists||
               (mesh->vertex_tangent.exists&&!mesh->vertex_uv.exists))
                return Fail(error,"FBX unsupported or excessive skinned geometry");
            const auto skinIndex=static_cast<std::uint32_t>(next->skins.size());
            ImportedFbxSkinV1 skin;
            std::vector<Weight> weights;
            if(!ReadWeights(*mesh,*mesh->skin_deformers.data[0],next->nodeIds,
                            skin,weights,totalWeights,error)) return false;
            next->skins.push_back(std::move(skin));
            for(const auto* node:mesh->instances) {
                if(mesh->num_triangles*3>MaxCorners-totalCorners)
                    return Fail(error,"FBX skinned scene triangle budget exceeded");
                totalCorners+=mesh->num_triangles*3;
                const auto found=next->nodeIds.find(node->typed_id);
                if(found==next->nodeIds.end()) return Fail(error,"FBX skin instance node is missing");
                if(!BuildMesh(*mesh,*node,static_cast<std::uint32_t>(found->second),skinIndex,
                              weights,next->parts,totalVertices,error)) return false;
            }
        }
        if(next->parts.empty()) return Fail(error,"FBX contains no drawable skinned geometry");
        impl_=std::move(next); error.clear(); return true;
    } catch(const std::exception&) {
        return Fail(error,"FBX skin import allocation or file access failed");
    }
}
const std::vector<ImportedMotionNodeV1>& FbxSkinSourceV1::RestPose() const noexcept {
    static const std::vector<ImportedMotionNodeV1> empty;
    return impl_?impl_->motion.RestPose():empty;
}
const std::vector<ImportedMotionClipV1>& FbxSkinSourceV1::Clips() const noexcept {
    static const std::vector<ImportedMotionClipV1> empty;
    return impl_?impl_->motion.Clips():empty;
}
const std::vector<ImportedFbxSkinV1>& FbxSkinSourceV1::Skins() const noexcept {
    static const std::vector<ImportedFbxSkinV1> empty;
    return impl_?impl_->skins:empty;
}
const std::vector<ImportedFbxSkinPartV1>& FbxSkinSourceV1::Parts() const noexcept {
    static const std::vector<ImportedFbxSkinPartV1> empty;
    return impl_?impl_->parts:empty;
}
bool FbxSkinSourceV1::SamplePose(std::size_t clip,double seconds,
    std::vector<ImportedMotionNodeV1>& output,std::string& error) const {
    if(!impl_) return Fail(error,"FBX skeletal source is not loaded");
    return impl_->motion.Sample(clip,seconds,output,error);
}
bool FbxSkinSourceV1::DeformRest(std::vector<DeformedSkinPartV1>& output,std::string& error) const {
    return DeformPose(RestPose(),output,error);
}
bool FbxSkinSourceV1::DeformPose(std::span<const ImportedMotionNodeV1> pose,
    std::vector<DeformedSkinPartV1>& output,std::string& error) const {
    try {
        const auto& rest=RestPose();
        if(!impl_||pose.size()!=rest.size()) return Fail(error,"FBX invalid skinned source pose size");
        for(std::size_t i=0;i<pose.size();++i)
            if(pose[i].sourceId!=rest[i].sourceId||pose[i].parentIndex!=rest[i].parentIndex||
               !Affine(pose[i].world))
                return Fail(error,"FBX invalid skinned source pose identity or transform");
        std::vector<std::vector<math::Mat4>> palettes;
        palettes.reserve(impl_->skins.size());
        for(const auto& skin:impl_->skins) {
            auto& palette=palettes.emplace_back();
            // The bind matrix includes mesh geometry offsets.
            if(!BuildSkinPaletteWorldV1(pose,skin.joints,skin.inverseBind,palette,error))
                return false;
        }
        std::vector<DeformedSkinPartV1> draft;
        draft.reserve(impl_->parts.size());
        for(const auto& p:impl_->parts) {
            DeformedSkinPartV1 d{p.nodeIndex,p.meshIndex,p.primitiveIndex,p.skinIndex,{}};
            if(!DeformSkinMeshWorldV1(p.bindMesh,palettes[p.skinIndex],d.worldMesh,error)) return false;
            draft.push_back(std::move(d));
        }
        output=std::move(draft); error.clear(); return true;
    } catch(const std::exception&) {
        return Fail(error,"FBX skin output allocation failed");
    }
}
bool FbxSkinSourceV1::SampleDeformed(std::size_t clip,double seconds,
    std::vector<DeformedSkinPartV1>& output,std::string& error) const {
    std::vector<ImportedMotionNodeV1> pose;
    return SamplePose(clip,seconds,pose,error)&&DeformPose(pose,output,error);
}
}
