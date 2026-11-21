#include "mesh_obj_import.h"
#include "black_mesh_asset.h"
#include "black_mesh_gpu_lod.h"
#include "black_mesh_lod_runtime.h"
#include "black_mesh_page_residency.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <set>
#include <string>

#ifndef BLACK_ENGINE_SOURCE_DIR
#error BLACK_ENGINE_SOURCE_DIR must be defined for mesh_obj_import_tests
#endif

int main() {
    int failures = 0;
    const auto check = [&](bool value, const char* message) {
        if (!value) {
            std::cerr << "FAIL: " << message << '\n';
            ++failures;
        }
    };

    const std::filesystem::path fixture =
        std::filesystem::path(BLACK_ENGINE_SOURCE_DIR) /
        "tests" / "assets" / "black_mesh_representative.obj";

    black::MeshData imported;
    std::string error;
    const auto importedResult =
        black::ImportObjMesh(fixture.wstring(), imported, error);
    if (!importedResult)
        std::cerr << "OBJ import error at line "
                  << importedResult.line << ": " << error << '\n';
    check(static_cast<bool>(importedResult),
          "representative OBJ imports successfully");
    if (!importedResult)
        return EXIT_FAILURE;

    check(imported.vertices.size() == 825u &&
          imported.indices.size() == 4608u,
          "OBJ importer fan-triangulates the 32x24 quad fixture into 1,536 indexed triangles");
    check(imported.normals.size() == imported.vertices.size() &&
          imported.texcoords0.size() == imported.vertices.size() &&
          imported.tangents.empty() &&
          imported.jointIndices.empty() &&
          imported.jointWeights.empty(),
          "OBJ importer preserves complete normal/UV streams without inventing absent tangent/skinning data");
    check(imported.triangleMaterialIds.size() == 1536u,
          "OBJ importer emits one material ID per triangle");
    const std::set<std::uint32_t> materials(
        imported.triangleMaterialIds.begin(),
        imported.triangleMaterialIds.end());
    check(materials.size() == 3u &&
          *materials.begin() == 0u &&
          *materials.rbegin() == 2u,
          "usemtl names map deterministically to three first-use material IDs");
    check(black::ValidateMeshAttributeStreams(imported),
          "imported OBJ satisfies the MeshData production sidecar contract");

    auto source =
        std::make_shared<const black::MeshData>(imported);
    black::mesh::BlackMeshLodRuntime preprocess;
    const auto preprocessResult = preprocess.Initialize(source);
    if (!preprocessResult) {
        std::cerr << "LOD preprocess error: "
                  << black::mesh::BlackMeshLodRuntimeErrorMessage(
                         preprocessResult.error)
                  << " level=" << preprocessResult.offendingLevel
                  << " source=" << preprocessResult.failedGroupSourceTriangles
                  << " parent=" << preprocessResult.failedGroupParentTriangles
                  << '\n';
    }
    check(static_cast<bool>(preprocessResult),
          "imported OBJ passes Black-Mesh recursive LOD preprocessing");
    if (!preprocessResult)
        return EXIT_FAILURE;

    black::mesh::GpuLodHierarchy hierarchy;
    const auto hierarchyResult =
        black::mesh::BuildGpuLodHierarchy(
            preprocess.Hierarchy(), preprocess.Links(), hierarchy);
    check(static_cast<bool>(hierarchyResult) &&
          black::mesh::ValidateGpuLodHierarchy(hierarchy),
          "imported OBJ builds a validated flattened GPU LOD hierarchy");
    if (!hierarchyResult)
        return EXIT_FAILURE;

    black::mesh::BlackMeshPageLayout layout;
    black::mesh::BlackMeshPageLayoutOptions layoutOptions;
    layoutOptions.targetPageBytes = 2048u;
    const auto layoutResult =
        black::mesh::BuildBlackMeshPageLayout(
            hierarchy, layout, layoutOptions);
    check(static_cast<bool>(layoutResult) &&
          !layout.pages.empty() &&
          layout.clusterToPage.size() ==
              hierarchy.geometry.clusters.size(),
          "imported OBJ hierarchy packs into deterministic virtual-geometry pages");
    if (!layoutResult)
        return EXIT_FAILURE;

    const auto assetPath =
        std::filesystem::temp_directory_path() /
        "black_mesh_representative_import.bsx";
    std::error_code removeError;
    std::filesystem::remove(assetPath, removeError);

    const auto writeResult =
        black::mesh::WriteBlackMeshAsset(
            assetPath.wstring(), imported,
            hierarchy, error, &layout);
    check(static_cast<bool>(writeResult),
          "imported OBJ serializes as a paged Black-Mesh BSX asset");
    if (!writeResult) {
        std::cerr << "BSX write error: " << error << '\n';
        return EXIT_FAILURE;
    }

    black::MappedBsxAsset mapped;
    check(mapped.Open(assetPath.wstring(), error),
          "representative imported BSX maps successfully");
    if (!mapped.IsOpen()) {
        std::filesystem::remove(assetPath, removeError);
        return EXIT_FAILURE;
    }

    black::mesh::BlackMeshRuntimeAsset runtimeAsset;
    const auto runtimeLoaded =
        black::mesh::LoadBlackMeshRuntimeAsset(
            mapped, runtimeAsset, error);
    check(static_cast<bool>(runtimeLoaded) && runtimeAsset,
          "imported BSX reconstructs a runtime-ready Black-Mesh asset");
    if (runtimeAsset) {
        check(runtimeAsset.sourceMesh->normals == imported.normals &&
              runtimeAsset.sourceMesh->texcoords0 == imported.texcoords0 &&
              runtimeAsset.sourceMesh->triangleMaterialIds ==
                  imported.triangleMaterialIds,
              "runtime BSX source preserves imported normals/UVs/material IDs exactly");
        check(runtimeAsset.pageLayout &&
              runtimeAsset.pageLayout->pages.size() ==
                  layout.pages.size(),
              "runtime BSX restores the imported asset page layout");
    }

    bool everyPageRich = true;
    for (std::uint32_t page = 0u;
         page < layout.pages.size(); ++page) {
        black::mesh::BlackMeshPagePayload payload;
        const auto loaded =
            black::mesh::LoadBlackMeshPagePayload(
                mapped, layout, page, payload, error);
        if (!loaded ||
            payload.geometry.normals.size() !=
                payload.geometry.vertices.size() ||
            payload.geometry.texcoords0.size() !=
                payload.geometry.vertices.size() ||
            payload.geometry.triangleMaterialIds.size() !=
                payload.geometry.sourceTriangleIds.size()) {
            everyPageRich = false;
            break;
        }
        for (const auto materialId :
             payload.geometry.triangleMaterialIds) {
            if (materialId > 2u) {
                everyPageRich = false;
                break;
            }
        }
        if (!everyPageRich) break;
    }
    check(everyPageRich,
          "every decoded virtual page preserves imported normal/UV/material sidecars");

    mapped.Close();
    std::filesystem::remove(assetPath, removeError);

    std::cout << (failures
        ? "OBJ import / Black-Mesh acceptance FAILED\n"
        : "OBJ import / Black-Mesh acceptance passed\n");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
