#pragma once

#include "black_math.h"
#include "black_mesh_recursive_spatial_lod.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace black::mesh {

struct BlackMeshLodRuntimeOptions {
    BlackMeshLodRuntimeOptions() {
        hierarchy.maximumLevels = 5;
        hierarchy.minimumTriangles = 8;
        hierarchy.mergedClustering.maxTrianglesPerCluster = 16;
        hierarchy.spatial.maximumTrianglesPerGroup = 32;
        hierarchy.spatial.targetTriangleRatio = 0.6;
        hierarchy.spatial.parent.parentClustering.maxTrianglesPerCluster = 16;
        hierarchy.spatial.parent.geometricError.subdivisionDepth = 2;
    }

    RecursiveSpatialLodOptions hierarchy{};
    RecursiveSpatialLodFrontierOptions frontier{};
};

enum class BlackMeshLodRuntimeError : std::uint8_t {
    none,
    invalidSourceMesh,
    hierarchyBuildFailed,
    groupLinkBuildFailed,
    invalidCamera,
    selectionFailed,
    stitchFailed,
    mergeFailed,
    allocationFailed,
};

struct BlackMeshLodRuntimeResult {
    BlackMeshLodRuntimeError error = BlackMeshLodRuntimeError::none;
    RecursiveSpatialLodError hierarchyError = RecursiveSpatialLodError::none;
    SpatialLodError spatialError = SpatialLodError::none;
    ParentBuildError parentError = ParentBuildError::none;
    SimplificationError simplificationError = SimplificationError::none;
    std::uint32_t offendingLevel = 0;
    std::uint32_t failedGroupSourceTriangles = 0;
    std::uint32_t failedGroupParentTriangles = 0;
    RecursiveSpatialLodFrontierError frontierError = RecursiveSpatialLodFrontierError::none;
    RecursiveSpatialLodFrontierStitchError stitchError = RecursiveSpatialLodFrontierStitchError::none;
    RecursiveSpatialLodFrontierMeshError mergeError = RecursiveSpatialLodFrontierMeshError::none;
    bool geometryChanged = false;
    std::uint32_t selectedGroupCount = 0;
    std::uint32_t sourceLeafCount = 0;
    std::uint32_t simplifiedGroupCount = 0;
    std::uint32_t triangleCount = 0;
    explicit operator bool() const noexcept { return error == BlackMeshLodRuntimeError::none; }
};

// Per-entity CPU LOD runtime. The hierarchy and group bounds are built once;
// each Update evaluates the actual world/view/projection and preserves
// hysteresis state. Output geometry changes only when the selected frontier
// changes. The renderer owns GPU upload and fence-safe retirement.
class BlackMeshLodRuntime {
public:
    BlackMeshLodRuntime() = default;

    BlackMeshLodRuntimeResult Initialize(
        std::shared_ptr<const MeshData> source,
        const BlackMeshLodRuntimeOptions& options = {});

    BlackMeshLodRuntimeResult Update(
        const math::Mat4& world,
        const math::Mat4& view,
        const math::Mat4& projection,
        std::uint32_t viewportHeightPixels);

    const std::shared_ptr<const MeshData>& SelectedMesh() const noexcept { return selectedMesh_; }
    const std::shared_ptr<const MeshData>& SourceMesh() const noexcept { return source_; }
    const RecursiveSpatialLodHierarchy& Hierarchy() const noexcept { return hierarchy_; }
    const std::vector<RecursiveSpatialLodGroupLink>& Links() const noexcept { return links_; }
    const BlackMeshLodRuntimeOptions& Options() const noexcept { return options_; }
    const std::vector<RecursiveSpatialLodFrontierGroup>& Frontier() const noexcept { return frontier_; }
    bool Ready() const noexcept { return ready_; }

    // Camera-state extraction used by both the CPU runtime and the renderer's
    // GPU LOD-selection oracle, so both sides share one formula. Returns the
    // world-space camera position, vertical FOV radians and positive near plane.
    static bool ComputeCameraState(const math::Mat4& view, const math::Mat4& projection,
                                   math::Vec3& cameraPosition, double& verticalFov,
                                   double& nearPlane) noexcept;

private:
    struct GroupBounds {
        math::Vec3 center{};
        double radius = 0.0;
    };

    bool BuildGroupBounds();
    bool BuildCameraState(const math::Mat4& view, const math::Mat4& projection,
                          std::uint32_t viewportHeightPixels,
                          math::Vec3& cameraPosition, double& verticalFov,
                          double& nearPlane) const noexcept;
    bool BuildNextStates(const std::vector<RecursiveSpatialLodFrontierGroup>& frontier,
                         std::vector<std::vector<RepresentationState>>& output) const;

    std::shared_ptr<const MeshData> source_;
    std::shared_ptr<const MeshData> selectedMesh_;
    RecursiveSpatialLodHierarchy hierarchy_;
    std::vector<RecursiveSpatialLodGroupLink> links_;
    std::vector<std::vector<GroupBounds>> groupBounds_;
    std::vector<std::vector<RecursiveSpatialLodGroupView>> views_;
    std::vector<std::vector<RepresentationState>> states_;
    std::vector<RecursiveSpatialLodFrontierGroup> frontier_;
    BlackMeshLodRuntimeOptions options_{};
    bool ready_ = false;
};

const char* BlackMeshLodRuntimeErrorMessage(BlackMeshLodRuntimeError error) noexcept;

} // namespace black::mesh
