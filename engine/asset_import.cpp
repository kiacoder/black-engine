#include "asset_import.h"
#include "engine_limits.h"
#include "fbx_import.h"
#include "gltf_import.h"
#include "mesh_obj_import.h"

#include <filesystem>
#include <cmath>
#include <exception>
#include <utility>
#include <map>
#include <tuple>
#include <algorithm>
#include <limits>
namespace black {
namespace {
bool ValidateImportedMesh(const MeshData& candidate, std::string& error) {
    if (candidate.vertices.empty() || candidate.indices.empty() ||
        candidate.indices.size() % 3 || !ValidateMeshAttributeStreams(candidate)) {
        error = "Invalid imported mesh streams"; return false;
    }
    for (const auto& vertex : candidate.vertices) {
        for (float v : vertex.position) if (!std::isfinite(v)) {
            error = "Nonfinite position"; return false;
        }
        for (float v : vertex.color) if (!std::isfinite(v)) {
            error = "Nonfinite vertex color"; return false;
        }
    }
    for (auto index : candidate.indices) {
        if (index >= candidate.vertices.size()) { error = "Invalid imported index"; return false; }
    }
    return true;
}

bool ImportObjParts(const std::wstring& path,
                    std::vector<ImportedStaticPart>& parts, std::string& error) {
    MeshData source;
    const auto imported = ImportObjMesh(path, source, error);
    if (!imported || !ValidateImportedMesh(source, error)) return false;
    if (imported.materialSlots.empty()) {
        parts.push_back({"OBJ", std::move(source)});
        return true;
    }
    if (source.triangleMaterialIds.size()!=source.indices.size()/3u) {
        error="OBJ material table and triangle IDs do not align"; return false;
    }
    // Split by source object, group set and material. Sparse vertex remaps
    // avoid a potentially enormous vertexCount*partitionCount buffer.
    using PartKey=std::tuple<std::uint32_t,std::uint32_t,std::uint32_t>;
    struct PartBuilder {
        ImportedStaticPart part;
        std::map<std::uint32_t,std::uint32_t> remap;
    };
    std::map<PartKey,std::size_t> keys;
    std::vector<PartBuilder> builds;
    std::size_t nextTriangle=0;
    for(const auto& span:imported.faceSpans) {
        if(span.firstTriangle!=nextTriangle || span.triangleCount==0u ||
           span.triangleCount>source.triangleMaterialIds.size()-nextTriangle ||
           span.objectIndex>=imported.objectNames.size() ||
           span.groupSetIndex>=imported.groupSets.size()) {
            error="OBJ object/group spans are invalid"; return false;
        }
        const auto end=nextTriangle+span.triangleCount;
        for(std::size_t t=nextTriangle;t<end;++t) {
            const auto slot=source.triangleMaterialIds[t];
            if(slot>=imported.materialSlots.size()) {
                error="OBJ triangle material reference is out of range"; return false;
            }
            const PartKey key{span.objectIndex,span.groupSetIndex,slot};
            auto keyIt=keys.find(key);
            if(keyIt==keys.end()) {
                if(!limits::Within(limits::Kind::ObjPartitions,builds.size()+1ull)) {
                    error="OBJ object/group/material partition count exceeds "+std::to_string(limits::Maximum(limits::Kind::ObjPartitions)); return false;
                }
                PartBuilder build;
                const auto& sourceSlot=imported.materialSlots[slot];
                const auto& object=imported.objectNames[span.objectIndex];
                const auto& groups=imported.groupSets[span.groupSetIndex];
                build.part.name=object.empty()?"OBJ":object;
                for(const auto& group:groups) build.part.name+="/"+group;
                build.part.name+="/"+(sourceSlot.name.empty()?"default":sourceSlot.name);
                build.part.name+="/"+std::to_string(span.objectIndex)+
                    ":"+std::to_string(span.groupSetIndex)+":"+std::to_string(slot);
                build.part.mesh.material=sourceSlot.asset;
                if(sourceSlot.asset) {
                    build.part.mesh.pbrMetallic=sourceSlot.asset->metallicFactor;
                    build.part.mesh.pbrRoughness=std::max(0.045f,sourceSlot.asset->roughnessFactor);
                }
                const auto index=builds.size();
                builds.push_back(std::move(build));
                keyIt=keys.emplace(key,index).first;
            }
            auto& target=builds[keyIt->second].part.mesh;
            auto& remap=builds[keyIt->second].remap;
            for(std::size_t j=0;j<3;++j) {
                const auto v=source.indices[t*3+j];
                auto it=remap.find(v);
                if(it==remap.end()) {
                    if(target.vertices.size()>=std::numeric_limits<std::uint32_t>::max()) {
                        error="OBJ partition vertex limit exceeded"; return false;
                    }
                    const auto next=static_cast<std::uint32_t>(target.vertices.size());
                    target.vertices.push_back(source.vertices[v]);
                    if(!source.normals.empty()) target.normals.push_back(source.normals[v]);
                    if(!source.tangents.empty()) target.tangents.push_back(source.tangents[v]);
                    if(!source.texcoords0.empty()) target.texcoords0.push_back(source.texcoords0[v]);
                    if(!source.jointIndices.empty()) target.jointIndices.push_back(source.jointIndices[v]);
                    if(!source.jointWeights.empty()) target.jointWeights.push_back(source.jointWeights[v]);
                    if(!source.jointIndices1.empty()) target.jointIndices1.push_back(source.jointIndices1[v]);
                    if(!source.jointWeights1.empty()) target.jointWeights1.push_back(source.jointWeights1[v]);
                    it=remap.emplace(v,next).first;
                }
                target.indices.push_back(it->second);
            }
            target.triangleMaterialIds.push_back(0u);
        }
        nextTriangle=end;
    }
    if(nextTriangle!=source.triangleMaterialIds.size()) {
        error="OBJ object/group spans do not cover the mesh"; return false;
    }
    parts.reserve(builds.size());
    for(auto& build:builds) parts.push_back(std::move(build.part));
    return !parts.empty();
}
}

StaticAssetFormat StaticAssetFormatFromPath(const std::wstring& path) {
    auto ext = std::filesystem::path(path).extension().wstring();
    for (auto& ch : ext) if (ch >= L'A' && ch <= L'Z') ch += L'a' - L'A';
    if (ext == L".glb") return StaticAssetFormat::glb;
    if (ext == L".gltf") return StaticAssetFormat::gltf;
    if (ext == L".obj") return StaticAssetFormat::obj;
    if (ext == L".fbx") return StaticAssetFormat::fbx;
    return StaticAssetFormat::unsupported;
}
AssetRouteInfoV1 DiscoverAssetRouteV1(const std::wstring& path) {
    auto ext=std::filesystem::path(path).extension().wstring();
    for(auto& c:ext)if(c>=L'A'&&c<=L'Z')c=static_cast<wchar_t>(c+L'a'-L'A');
    using R=AssetInterchangeRouteV1;
    if(ext==L".glb"||ext==L".gltf")return {R::NativeStaticOrRig,"glTF","black_asset_inspect --parts or --skin; black_character_cook"};
    if(ext==L".fbx")return {R::NativeStaticOrRig,"FBX","black_asset_inspect --parts or --skin; black_character_cook"};
    if(ext==L".obj")return {R::NativeStaticOrRig,"OBJ","black_asset_inspect --parts; static cook only"};
    if(ext==L".mtl")return {R::NativeMaterialLibrary,"MTL","black_asset_inspect --materials"};
    if(ext==L".usd"||ext==L".usda"||ext==L".usdc"||ext==L".usdz")
        return {R::OpenUsdSdkBridge,"OpenUSD","Explicit optional tools/usd_import_bridge.py; dependency required"};
    if(ext==L".blend")return {R::BlenderTrustedLocalBridge,"Blender","Explicit optional trusted-local tools/blender_asset_bridge.py; installed Blender required"};
    if(ext==L".abc")return {R::AlembicOptionalSDK,"Alembic","Optional native SDK build: black_geometry_cache alembic-cook"};
    if(ext==L".bchar")return {R::NativeCookedCharacter,"Cooked Character","black_character_cook inspect; black_character_player"};
    if(ext==L".bgcache")return {R::NativeGeometryCache,"Geometry Cache","black_geometry_cache inspect or play"};
    return {};
}
const char* StaticAssetFormatName(StaticAssetFormat format) noexcept {
    switch (format) {
    case StaticAssetFormat::glb: return "GLB";
    case StaticAssetFormat::gltf: return "glTF";
    case StaticAssetFormat::obj: return "OBJ";
    case StaticAssetFormat::fbx: return "FBX";
    default: return "unsupported";
    }
}
StaticAssetImportResult ImportStaticAsset(const std::wstring& path, MeshData& output, std::string& error) {
    StaticAssetImportResult result;
    try {
        MeshData candidate;
        bool ok = false;
        result.format = StaticAssetFormatFromPath(path);
        switch (result.format) {
        case StaticAssetFormat::glb:
        case StaticAssetFormat::gltf: {
            auto imported=result.format==StaticAssetFormat::glb ? ImportGlbMeshV1(path,candidate,error)
                                                                : ImportGltfMeshV1(path,candidate,error);
            ok=bool(imported);
            if(ok) result.warnings=std::move(imported.warnings);
            break;
        }
        case StaticAssetFormat::obj: {
            auto imported = ImportObjMesh(path, candidate, error);
            ok = static_cast<bool>(imported);
            if(ok) {
                result.objMaterialSlots=std::move(imported.materialSlots);
                result.objObjectNames=std::move(imported.objectNames);
                result.objGroupSets=std::move(imported.groupSets);
                result.objFaceSpans=std::move(imported.faceSpans);
            }
            break;
        }
        case StaticAssetFormat::fbx: ok = static_cast<bool>(ImportFbxMesh(path, candidate, error)); break;
        default: error = "Unsupported static asset extension; MTL is loaded through OBJ"; return {};
        }
        if (!ok) return {};
        if (!ValidateImportedMesh(candidate,error)) return {};
        output = std::move(candidate);
        error.clear();
        result.success = true;
        return result;
    } catch (const std::exception&) {
        error = "Asset import failed while reading or allocating the asset";
        return {};
    }
}

bool ImportStaticAssetParts(const std::wstring& path, std::vector<ImportedStaticPart>& output,
                            std::string& error,std::vector<AssetImportWarningV1>* warnings) {
    try {
        std::vector<ImportedStaticPart> candidate;
        std::vector<AssetImportWarningV1> candidateWarnings;
        bool ok=false;
        switch (StaticAssetFormatFromPath(path)) {
        case StaticAssetFormat::glb:
        case StaticAssetFormat::gltf: ok=ImportGltfStaticParts(path,candidate,error,&candidateWarnings); break;
        case StaticAssetFormat::obj: ok=ImportObjParts(path,candidate,error); break;
        case StaticAssetFormat::fbx: ok=ImportFbxStaticParts(path,candidate,error); break;
        default: error="Unsupported static asset extension; MTL is loaded through OBJ"; return false;
        }
        if (!ok) return false;
        if (candidate.empty() || !limits::Within(limits::Kind::StaticParts,candidate.size())) {
            error="Static part count invalid or exceeds limit"; return false;
        }
        std::size_t vertices=0, indices=0;
        for (const auto& part:candidate) {
            if (!ValidateImportedMesh(part.mesh,error)) return false;
            if (!limits::Within(limits::Kind::StaticVertices, limits::SaturatingAdd(vertices,part.mesh.vertices.size())) ||
                !limits::Within(limits::Kind::StaticIndices, limits::SaturatingAdd(indices,part.mesh.indices.size()))) {
                error="Aggregate static scene geometry exceeds limit"; return false;
            }
            vertices+=part.mesh.vertices.size();
            indices+=part.mesh.indices.size();
        }
        output=std::move(candidate);
        if(warnings) *warnings=std::move(candidateWarnings);
        error.clear();
        return true;
    } catch (const std::exception&) {
        error="Asset parts import failed while reading or allocating the asset"; return false;
    }
}
}
