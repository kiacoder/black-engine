#include "asset_import.h"
#include "engine_limits.h"
#include <chrono>
#include <fstream>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <limits>
#include <string>

int main() {
    namespace fs = std::filesystem;
    const auto root = fs::path(BLACK_ENGINE_SOURCE_DIR)/"tests/assets/interchange_quad";
    int failures = 0;

    {
        // Small generated OBJ: 4097 unique groups share one triangle/material.
        // Unique temp file, no new repository tree, deterministic cleanup.
        const auto path=fs::temp_directory_path()/("black-limit-parts-"+std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count())+".obj");
        struct Cleanup {fs::path p;~Cleanup(){std::error_code ec;fs::remove(p,ec);}} cleanup{path};
        std::ofstream out(path);
        out<<"v 0 0 0\nv 1 0 0\nv 0 1 0\nusemtl shared\n";
        const auto maximum=black::limits::Maximum(black::limits::Kind::ObjPartitions);
        for(std::uint64_t i=0;i<=maximum;++i)out<<"g limit_"<<i<<"\nf 1 2 3\n";
        out.close();
        std::vector<black::ImportedStaticPart> preserved(1);
        preserved.front().name="sentinel";
        std::string error;
        const auto before=black::limits::Snapshot(black::limits::Kind::ObjPartitions);
        const bool imported=black::ImportStaticAssetParts(path.wstring(),preserved,error);
        const auto after=black::limits::Snapshot(black::limits::Kind::ObjPartitions);
        if(imported||preserved.size()!=1||preserved.front().name!="sentinel"||
           after.rejections!=before.rejections+1||after.largestRejected.observed<maximum+1) {
            std::cerr<<"OBJ partition limit fixture failed: "<<error<<'\n';++failures;
        } else std::cout<<"OBJ 4097 partitions refused transactionally with telemetry\n";
    }

    for (const auto* name : {"quad.glb","quad.gltf","quad.obj","quad.fbx"}) {
        black::MeshData mesh;
        std::string error;
        auto result = black::ImportStaticAsset((root/name).wstring(), mesh, error);
        if (!result) {
            std::cerr << name << ": " << error << '\n';
            ++failures; continue;
        }
        float low[3]{INFINITY,INFINITY,INFINITY};
        float high[3]{-INFINITY,-INFINITY,-INFINITY};
        for (const auto& v : mesh.vertices) for (int i=0;i<3;++i) {
            low[i] = std::min(low[i], v.position[i]);
            high[i] = std::max(high[i], v.position[i]);
        }
        const bool geometry = mesh.indices.size()==6 &&
            std::abs(low[0])<0.001f && std::abs(high[0]-2)<0.001f &&
            std::abs(low[1])<0.001f && std::abs(high[1])<0.001f &&
            std::abs(low[2]+1)<0.001f && std::abs(high[2])<0.001f;
        const bool streams = mesh.normals.size()==mesh.vertices.size() &&
            mesh.texcoords0.size()==mesh.vertices.size();
        bool orientation=streams;
        if (streams) for (const auto& normal:mesh.normals)
            orientation=orientation && std::abs(normal[0])<0.001f &&
                std::abs(normal[1]-1)<0.001f && std::abs(normal[2])<0.001f;
        if (!geometry || !streams || !orientation || !mesh.material) {
            std::cerr << name << ": mismatch " << mesh.vertices.size() << " vertices "
                      << mesh.indices.size()/3 << " triangles bounds "
                      << low[0] << ',' << low[1] << ',' << low[2] << " to "
                      << high[0] << ',' << high[1] << ',' << high[2]
                      << " normals=" << mesh.normals.size()
                      << " UVs=" << mesh.texcoords0.size()
                      << " material=" << bool(mesh.material) << '\n';
            ++failures;
        } else std::cout << name << ": 2x1 meters, two triangles, normals, UVs and material\n";
        // Wrong extension must not mutate a previously loaded mesh.
        const auto count=mesh.vertices.size(), indices=mesh.indices.size();
        const auto material=mesh.material;
        if (black::ImportStaticAsset((root/"quad.mtl").wstring(), mesh,error) ||
            mesh.vertices.size()!=count || mesh.indices.size()!=indices || mesh.material!=material)
            ++failures;
    }
    // Actual Blender two-node scene, with two material primitives on the
    // first mesh and a rotated/nonuniformly scaled second mesh.
    const auto partsRoot=fs::path(BLACK_ENGINE_SOURCE_DIR)/"tests/assets/interchange_parts";
    for (const auto* name:{"panels.glb","panels.gltf","panels.obj","panels.fbx"}) {
        std::vector<black::ImportedStaticPart> parts;
        std::string error;
        if(!black::ImportStaticAssetParts((partsRoot/name).wstring(),parts,error)) {
            std::cerr << name << ": " << error << '\n'; ++failures; continue;
        }
        float low[3]{INFINITY,INFINITY,INFINITY};
        float high[3]{-INFINITY,-INFINITY,-INFINITY};
        std::size_t triangles=0,materials=0;
        bool streams=true, normals=true;
        for(const auto& part:parts) {
            const auto& m=part.mesh;
            triangles+=m.indices.size()/3u;
            materials+=m.material?1u:0u;
            streams=streams&&m.normals.size()==m.vertices.size()&&m.texcoords0.size()==m.vertices.size();
            for(const auto& n:m.normals) normals=normals&&std::abs(n[0])<0.001f&&
                std::abs(n[1]-1)<0.001f&&std::abs(n[2])<0.001f;
            for(const auto& v:m.vertices) for(int i=0;i<3;++i) {
                low[i]=std::min(low[i],v.position[i]); high[i]=std::max(high[i],v.position[i]);
            }
        }
        const bool bounds=std::abs(low[0])<0.001f&&std::abs(high[0]-4)<0.001f&&
            std::abs(low[1])<0.001f&&std::abs(high[1])<0.001f&&
            std::abs(low[2]+4)<0.001f&&std::abs(high[2])<0.001f;
        if(parts.size()!=3u||triangles!=4u||materials!=3u||!bounds||!streams||!normals) {
            std::cerr << name << ": " << parts.size() << " parts, " << triangles << " triangles, "
                      << materials << " materials; bounds " << low[0] << ',' << low[1] << ',' << low[2]
                      << " to " << high[0] << ',' << high[1] << ',' << high[2]
                      << " streams=" << streams << " normals=" << normals << '\n';
            ++failures;
        } else std::cout << name << ": 3 material parts, 4 triangles, matched world bounds and normals\n";
        // Wrong extension must not replace the valid scene.
        const auto count=parts.size();
        const auto preserved=parts.empty()?std::shared_ptr<const black::horizon::MaterialAssetV1>{}:parts.front().mesh.material;
        if(black::ImportStaticAssetParts((partsRoot/"panels.mtl").wstring(),parts,error)||
           parts.size()!=count||(!parts.empty()&&parts.front().mesh.material!=preserved))
            ++failures;
    }
    // A single material label must not collapse distinct OBJ objects/groups.
    const auto grouped=partsRoot/"object_groups.obj";
    std::vector<black::ImportedStaticPart> objectParts;
    black::MeshData groupedMesh;
    std::string groupError;
    const auto groupResult=black::ImportStaticAsset(grouped.wstring(),groupedMesh,groupError);
    if(!groupResult||groupResult.objObjectNames.size()!=3||
       groupResult.objGroupSets.size()!=3||groupResult.objFaceSpans.size()!=3||
       !black::ImportStaticAssetParts(grouped.wstring(),objectParts,groupError)||
       objectParts.size()!=3) {
        std::cerr<<"OBJ object/group partition failed: "<<groupError<<'\n'; ++failures;
    } else {
        for(const auto& part:objectParts)
            if(part.mesh.indices.size()!=3||part.mesh.normals.size()!=3) ++failures;
        if(!objectParts[0].name.starts_with("PanelA/Front/Common")||
           !objectParts[1].name.starts_with("PanelA/Back/Common")||
           !objectParts[2].name.starts_with("PanelB/Front/Common")) ++failures;
        else std::cout<<"OBJ distinct object/group partitions with one shared material: PASS\n";
    }
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
