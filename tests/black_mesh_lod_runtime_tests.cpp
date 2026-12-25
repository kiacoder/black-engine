#include "black_mesh_lod_runtime.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <memory>

namespace {
void Check(bool value, const char* message, int& failures) {
    if (!value) { std::cerr << "FAIL: " << message << '\n'; ++failures; }
}

std::shared_ptr<black::MeshData> MakeGrid() {
    auto mesh = std::make_shared<black::MeshData>();
    constexpr std::uint32_t columns = 16, rows = 8;
    for (std::uint32_t y = 0; y <= rows; ++y) {
        for (std::uint32_t x = 0; x <= columns; ++x) {
            black::MeshVertex vertex{};
            const float px = (static_cast<float>(x) - 8.0f) * 0.25f;
            const float py = (static_cast<float>(y) - 4.0f) * 0.25f;
            vertex.position[0] = px;
            vertex.position[1] = py;
            vertex.position[2] = 0.0f;
            vertex.color[0] = 0.25f + 0.7f * static_cast<float>(x) / columns;
            vertex.color[1] = 0.3f + 0.6f * static_cast<float>(y) / rows;
            vertex.color[2] = 0.8f;
            mesh->vertices.push_back(vertex);
        }
    }
    for (std::uint32_t y = 0; y < rows; ++y) {
        for (std::uint32_t x = 0; x < columns; ++x) {
            const std::uint32_t a = y * (columns + 1) + x;
            const std::uint32_t b = a + 1;
            const std::uint32_t c = a + columns + 1;
            const std::uint32_t d = c + 1;
            mesh->indices.insert(mesh->indices.end(), {a,b,d, a,d,c});
        }
    }
    return mesh;
}
}

int main() {
    int failures = 0;
    auto source = MakeGrid();
    black::mesh::BlackMeshLodRuntime runtime;
    const auto initialized = runtime.Initialize(source);
    Check(static_cast<bool>(initialized), "runtime builds hierarchy and links once", failures);
    Check(runtime.Hierarchy().levels.size() == 4,
          "runtime default builds four recursive spatial levels", failures);
    bool observedPartialReduction = false;
    for (const auto& level : runtime.Hierarchy().levels) {
        for (const auto& group : level.groups) {
            const auto& stats = group.representation.simplification;
            if (!stats.targetReached) {
                if (stats.outputTriangles < stats.inputTriangles) {
                    observedPartialReduction = true;
                    Check(std::isfinite(group.representation.geometricErrorUpperBound) &&
                          group.representation.geometricErrorUpperBound >= 0.0,
                          "partial parent retains a finite conservative error bound", failures);
                } else {
                    Check(stats.inputTriangles > 0 &&
                          stats.outputTriangles == stats.inputTriangles,
                          "identity fallback preserves its source patch exactly", failures);
                    Check(group.representation.geometricErrorUpperBound == 0.0,
                          "identity fallback has zero geometric error", failures);
                }
            }
        }
    }
    Check(observedPartialReduction,
          "four-level hierarchy contains a safely accepted partial reduction", failures);
    // Exact identity fallback has a dedicated deterministic fixture in
    // black_mesh_parent_representation_tests. This runtime fixture still
    // validates any fallback it happens to emit above, but does not require
    // partitioning changes to manufacture one.
    Check(black::mesh::ValidateRecursiveSpatialLodHierarchy(*source, runtime.Hierarchy()),
          "four-level partial-reduction hierarchy passes full ancestry validation", failures);
    if (!initialized) {
        std::cerr << black::mesh::BlackMeshLodRuntimeErrorMessage(initialized.error)
                  << " hierarchy=" << black::mesh::RecursiveSpatialLodErrorMessage(initialized.hierarchyError)
                  << '\n';
        return EXIT_FAILURE;
    }

    const auto projection = black::math::PerspectiveFovRH(
        0.7853981634f, 1.0f, 0.1f, 10000.0f);
    const auto closeView = black::math::LookAtRH(
        {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f});
    auto close = runtime.Update(black::math::Identity(), closeView, projection, 720);
    Check(static_cast<bool>(close), "camera-near update succeeds", failures);
    Check(close.geometryChanged, "first update publishes a selected frontier", failures);
    Check(close.sourceLeafCount > 0, "near camera selects lossless source leaves", failures);
    Check(close.triangleCount == source->indices.size() / 3,
          "all-source frontier preserves exact input triangle count", failures);
    const auto nearMesh = runtime.SelectedMesh();

    auto repeated = runtime.Update(black::math::Identity(), closeView, projection, 720);
    Check(static_cast<bool>(repeated), "repeated camera update succeeds", failures);
    Check(!repeated.geometryChanged, "stable frontier does not rebuild output geometry", failures);
    Check(runtime.SelectedMesh() == nearMesh, "stable frontier retains selected mesh allocation", failures);

    const auto farView = black::math::LookAtRH(
        {0.0f, 0.0f, 1000.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f});
    auto far = runtime.Update(black::math::Identity(), farView, projection, 720);
    Check(static_cast<bool>(far), "camera-far update succeeds", failures);
    Check(far.geometryChanged, "far camera changes the selected frontier", failures);
    Check(far.triangleCount < close.triangleCount, "far camera reduces selected triangle count", failures);
    const auto farMesh = runtime.SelectedMesh();

    auto farRepeated = runtime.Update(black::math::Identity(), farView, projection, 720);
    Check(static_cast<bool>(farRepeated), "far repeated update succeeds", failures);
    Check(!farRepeated.geometryChanged && runtime.SelectedMesh() == farMesh,
          "far stable frontier avoids CPU mesh rebuild", failures);

    auto scaledWorld = black::math::Identity();
    scaledWorld.at(0,0) = 10.0f;
    scaledWorld.at(1,1) = 3.0f;
    auto scaled = runtime.Update(scaledWorld, farView, projection, 720);
    Check(static_cast<bool>(scaled), "non-uniform world scale update succeeds", failures);
    Check(scaled.geometryChanged, "non-uniform scale affects projected error and LOD", failures);
    Check(scaled.triangleCount >= far.triangleCount,
          "larger object scale does not select less detail", failures);

    const auto selectedBeforeInvalid = runtime.SelectedMesh();
    auto invalidWorld = black::math::Identity();
    invalidWorld.at(3,3)=0.0f;
    const auto badWorld=runtime.Update(invalidWorld,farView,projection,720);
    Check(!badWorld && badWorld.error==black::mesh::BlackMeshLodRuntimeError::invalidCamera &&
          runtime.SelectedMesh()==selectedBeforeInvalid, "invalid homogeneous world rejects without replacing selected mesh", failures);
    invalidWorld=black::math::Identity();
    invalidWorld.at(0,3)=0.1f;
    const auto projectiveWorld=runtime.Update(invalidWorld,farView,projection,720);
    Check(!projectiveWorld && runtime.SelectedMesh()==selectedBeforeInvalid, "non-affine bounds refused transactionally", failures);
    const auto recovered=runtime.Update(scaledWorld,farView,projection,720);
    Check(static_cast<bool>(recovered) && runtime.SelectedMesh()==selectedBeforeInvalid,
          "valid affine update recovers after refusal", failures);

    auto invalidProjection = projection;
    invalidProjection.at(1,1) = 0.0f;
    const auto beforeInvalid = runtime.SelectedMesh();
    const auto invalid = runtime.Update(black::math::Identity(), closeView, invalidProjection, 720);
    Check(!invalid && invalid.error == black::mesh::BlackMeshLodRuntimeError::invalidCamera,
          "invalid projection is rejected", failures);
    Check(runtime.SelectedMesh() == beforeInvalid,
          "invalid camera leaves last valid selected mesh intact", failures);

    black::mesh::BlackMeshLodRuntime invalidRuntime;
    auto invalidMesh = std::make_shared<black::MeshData>();
    const auto rejected = invalidRuntime.Initialize(invalidMesh);
    Check(!rejected && rejected.error == black::mesh::BlackMeshLodRuntimeError::invalidSourceMesh,
          "empty source mesh is rejected", failures);

    if (failures == 0)
        std::cout << "Black-Mesh runtime verified: LOD0 source leaves, far-camera coarsening, "
                     "stable frontier caching, non-uniform scale, invalid camera fail-closed\n";
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
