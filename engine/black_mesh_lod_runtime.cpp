#include "black_mesh_lod_runtime.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <new>
#include <utility>

namespace black::mesh {
namespace {

bool ValidSource(const MeshData& mesh) noexcept {
    if (mesh.vertices.empty() || mesh.indices.empty() || mesh.indices.size() % 3 != 0)
        return false;
    for (const auto& vertex : mesh.vertices) {
        for (float value : vertex.position) if (!std::isfinite(value)) return false;
        for (float value : vertex.color) if (!std::isfinite(value)) return false;
    }
    for (const auto index : mesh.indices) if (index >= mesh.vertices.size()) return false;
    return true;
}

void Include(double x, double y, double z,
             double& minX, double& minY, double& minZ,
             double& maxX, double& maxY, double& maxZ) noexcept {
    minX = (std::min)(minX, x); minY = (std::min)(minY, y); minZ = (std::min)(minZ, z);
    maxX = (std::max)(maxX, x); maxY = (std::max)(maxY, y); maxZ = (std::max)(maxZ, z);
}

double Distance(math::Vec3 a, math::Vec3 b) noexcept {
    const double x = static_cast<double>(a.x) - b.x;
    const double y = static_cast<double>(a.y) - b.y;
    const double z = static_cast<double>(a.z) - b.z;
    return std::sqrt(x*x + y*y + z*z);
}

bool SameFrontier(const std::vector<RecursiveSpatialLodFrontierGroup>& a,
                  const std::vector<RecursiveSpatialLodFrontierGroup>& b) noexcept {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (a[i].level != b[i].level || a[i].groupId != b[i].groupId) return false;
    return true;
}

} // namespace

BlackMeshLodRuntimeResult BlackMeshLodRuntime::Initialize(
    std::shared_ptr<const MeshData> source,
    const BlackMeshLodRuntimeOptions& options) {
    BlackMeshLodRuntimeResult result;
    ready_ = false;
    source_.reset();
    selectedMesh_.reset();
    hierarchy_ = {};
    links_.clear();
    groupBounds_.clear();
    views_.clear();
    states_.clear();
    frontier_.clear();

    if (!source || !ValidSource(*source)) {
        result.error = BlackMeshLodRuntimeError::invalidSourceMesh;
        return result;
    }
    RecursiveSpatialLodHierarchy hierarchy;
    const auto built = BuildRecursiveSpatialLodHierarchy(*source, hierarchy, options.hierarchy);
    if (!built) {
        result.error = BlackMeshLodRuntimeError::hierarchyBuildFailed;
        result.hierarchyError = built.error;
        result.spatialError = built.spatialError;
        result.parentError = built.parentError;
        result.simplificationError = built.simplificationError;
        result.offendingLevel = built.offendingLevel;
        result.failedGroupSourceTriangles = built.failedGroupSourceTriangles;
        result.failedGroupParentTriangles = built.failedGroupParentTriangles;
        return result;
    }
    std::vector<RecursiveSpatialLodGroupLink> links;
    const auto linked = BuildRecursiveSpatialLodGroupLinks(hierarchy, links);
    if (!linked) {
        result.error = BlackMeshLodRuntimeError::groupLinkBuildFailed;
        return result;
    }

    source_ = std::move(source);
    hierarchy_ = std::move(hierarchy);
    links_ = std::move(links);
    options_ = options;
    if (!BuildGroupBounds()) {
        result.error = BlackMeshLodRuntimeError::invalidSourceMesh;
        source_.reset();
        hierarchy_ = {};
        links_.clear();
        return result;
    }

    views_.resize(hierarchy_.levels.size());
    states_.resize(hierarchy_.levels.size());
    for (std::size_t level = 0; level < hierarchy_.levels.size(); ++level) {
        const auto count = hierarchy_.levels[level].groups.size();
        views_[level].resize(count);
        states_[level].assign(count, RepresentationState::parent);
    }
    selectedMesh_ = source_;
    ready_ = true;
    return result;
}

bool BlackMeshLodRuntime::BuildGroupBounds() {
    groupBounds_.clear();
    groupBounds_.resize(hierarchy_.levels.size());
    for (std::size_t levelIndex = 0; levelIndex < hierarchy_.levels.size(); ++levelIndex) {
        const auto& level = hierarchy_.levels[levelIndex];
        const ClusteredMesh& childGeometry = levelIndex == 0
            ? hierarchy_.baseGeometry : hierarchy_.levels[levelIndex - 1].mergedGeometry;
        auto& output = groupBounds_[levelIndex];
        output.reserve(level.groups.size());
        for (const auto& group : level.groups) {
            double minX = std::numeric_limits<double>::infinity();
            double minY = minX, minZ = minX;
            double maxX = -minX, maxY = -minX, maxZ = -minX;
            for (const auto& vertex : group.representation.parentMesh.vertices)
                Include(vertex.position[0], vertex.position[1], vertex.position[2],
                        minX, minY, minZ, maxX, maxY, maxZ);
            for (const auto clusterId : group.representation.childClusterIds) {
                if (clusterId >= childGeometry.clusters.size()) return false;
                const auto& bounds = childGeometry.clusters[clusterId].bounds;
                Include(bounds.min[0], bounds.min[1], bounds.min[2],
                        minX, minY, minZ, maxX, maxY, maxZ);
                Include(bounds.max[0], bounds.max[1], bounds.max[2],
                        minX, minY, minZ, maxX, maxY, maxZ);
            }
            if (!std::isfinite(minX) || !std::isfinite(minY) || !std::isfinite(minZ) ||
                !std::isfinite(maxX) || !std::isfinite(maxY) || !std::isfinite(maxZ))
                return false;
            GroupBounds bounds;
            bounds.center = {
                static_cast<float>((minX + maxX) * 0.5),
                static_cast<float>((minY + maxY) * 0.5),
                static_cast<float>((minZ + maxZ) * 0.5)};
            const double dx = (maxX - minX) * 0.5;
            const double dy = (maxY - minY) * 0.5;
            const double dz = (maxZ - minZ) * 0.5;
            bounds.radius = std::sqrt(dx*dx + dy*dy + dz*dz);
            if (!std::isfinite(bounds.radius)) return false;
            output.push_back(bounds);
        }
    }
    return true;
}

bool BlackMeshLodRuntime::BuildCameraState(
    const math::Mat4& view, const math::Mat4& projection,
    std::uint32_t viewportHeightPixels, math::Vec3& cameraPosition,
    double& verticalFov, double& nearPlane) const noexcept {
    if (viewportHeightPixels == 0) return false;
    return ComputeCameraState(view, projection, cameraPosition, verticalFov, nearPlane);
}

bool BlackMeshLodRuntime::ComputeCameraState(
    const math::Mat4& view, const math::Mat4& projection,
    math::Vec3& cameraPosition, double& verticalFov, double& nearPlane) noexcept {
    const double a00=view.at(0,0), a01=view.at(0,1), a02=view.at(0,2);
    const double a10=view.at(1,0), a11=view.at(1,1), a12=view.at(1,2);
    const double a20=view.at(2,0), a21=view.at(2,1), a22=view.at(2,2);
    const double determinant =
        a00*(a11*a22-a12*a21)-a01*(a10*a22-a12*a20)+a02*(a10*a21-a11*a20);
    if (!std::isfinite(determinant) || std::abs(determinant) < 1.0e-12) return false;
    const double invDet = 1.0 / determinant;
    const double inverse[3][3] = {
        {(a11*a22-a12*a21)*invDet, (a02*a21-a01*a22)*invDet, (a01*a12-a02*a11)*invDet},
        {(a12*a20-a10*a22)*invDet, (a00*a22-a02*a20)*invDet, (a02*a10-a00*a12)*invDet},
        {(a10*a21-a11*a20)*invDet, (a01*a20-a00*a21)*invDet, (a00*a11-a01*a10)*invDet}
    };
    const double tx=view.at(3,0), ty=view.at(3,1), tz=view.at(3,2);
    cameraPosition = {
        static_cast<float>(-(tx*inverse[0][0]+ty*inverse[1][0]+tz*inverse[2][0])),
        static_cast<float>(-(tx*inverse[0][1]+ty*inverse[1][1]+tz*inverse[2][1])),
        static_cast<float>(-(tx*inverse[0][2]+ty*inverse[1][2]+tz*inverse[2][2]))};

    const double yScale = projection.at(1,1);
    const double depthScale = projection.at(2,2);
    const double depthOffset = projection.at(3,2);
    if (!std::isfinite(yScale) || yScale <= 0.0 ||
        !std::isfinite(depthScale) || std::abs(depthScale) < 1.0e-12 ||
        !std::isfinite(depthOffset)) return false;
    verticalFov = 2.0 * std::atan(1.0 / yScale);
    nearPlane = depthOffset / depthScale;
    return std::isfinite(cameraPosition.x) && std::isfinite(cameraPosition.y) &&
        std::isfinite(cameraPosition.z) && std::isfinite(verticalFov) &&
        verticalFov > 0.0 && verticalFov < 3.14159265358979323846 &&
        std::isfinite(nearPlane) && nearPlane > 0.0;
}

bool BlackMeshLodRuntime::BuildNextStates(
    const std::vector<RecursiveSpatialLodFrontierGroup>& frontier,
    std::vector<std::vector<RepresentationState>>& output) const {
    output.resize(hierarchy_.levels.size());
    for (std::size_t level = 0; level < hierarchy_.levels.size(); ++level)
        output[level].assign(hierarchy_.levels[level].groups.size(), RepresentationState::parent);
    for (const auto& selected : frontier) {
        if (selected.level > hierarchy_.levels.size()) return false;
        std::uint32_t childLevel = selected.level;
        std::uint32_t childGroup = selected.groupId;
        if (selected.level == 0) {
            if (childGroup >= output[0].size()) return false;
            output[0][childGroup] = RepresentationState::children;
            childLevel = 1;
        } else {
            if (childGroup >= output[selected.level - 1].size()) return false;
            output[selected.level - 1][childGroup] = RepresentationState::parent;
        }
        while (childLevel < hierarchy_.levels.size()) {
            const auto link = std::find_if(links_.begin(), links_.end(),
                [&](const RecursiveSpatialLodGroupLink& item) {
                    return item.childLevel == childLevel && item.childGroupId == childGroup;
                });
            if (link == links_.end()) return false;
            childGroup = link->parentGroupId;
            ++childLevel;
            if (childGroup >= output[childLevel - 1].size()) return false;
            output[childLevel - 1][childGroup] = RepresentationState::children;
        }
    }
    return true;
}

BlackMeshLodRuntimeResult BlackMeshLodRuntime::Update(
    const math::Mat4& world, const math::Mat4& view,
    const math::Mat4& projection, std::uint32_t viewportHeightPixels) {
    BlackMeshLodRuntimeResult result;
    if (!ready_ || !source_) {
        result.error = BlackMeshLodRuntimeError::invalidSourceMesh;
        return result;
    }
    math::Vec3 cameraPosition{};
    double verticalFov = 0.0, nearPlane = 0.0;
    if (!BuildCameraState(view, projection, viewportHeightPixels,
                          cameraPosition, verticalFov, nearPlane)) {
        result.error = BlackMeshLodRuntimeError::invalidCamera;
        return result;
    }
    // The conservative linear scale and sphere bound require affine world
    // transforms. Reject a projective/invalid world instead of publishing a
    // frontier selected from undefined homogeneous points.
    for (float value : world.values) {
        if (!std::isfinite(value)) {
            result.error = BlackMeshLodRuntimeError::invalidCamera;
            return result;
        }
    }
    if (world.at(0,3)!=0.0f || world.at(1,3)!=0.0f ||
        world.at(2,3)!=0.0f || world.at(3,3)!=1.0f) {
        result.error = BlackMeshLodRuntimeError::invalidCamera;
        return result;
    }
    double maximumRowSum = 0.0;
    double maximumColumnSum = 0.0;
    for (int row = 0; row < 3; ++row) {
        double rowSum = 0.0;
        double columnSum = 0.0;
        for (int column = 0; column < 3; ++column) {
            rowSum += std::abs(static_cast<double>(world.at(row, column)));
            columnSum += std::abs(static_cast<double>(world.at(column, row)));
        }
        maximumRowSum = (std::max)(maximumRowSum, rowSum);
        maximumColumnSum = (std::max)(maximumColumnSum, columnSum);
    }
    // sqrt(||A||_1 * ||A||_infinity) bounds the spectral norm while
    // remaining exact for identity and diagonal scale matrices.
    const double worldScale = std::sqrt(maximumRowSum * maximumColumnSum);
    if (!std::isfinite(worldScale) || worldScale <= 0.0) {
        result.error = BlackMeshLodRuntimeError::invalidCamera;
        return result;
    }

    for (std::size_t level = 0; level < groupBounds_.size(); ++level) {
        for (std::size_t group = 0; group < groupBounds_[level].size(); ++group) {
            const auto& bounds = groupBounds_[level][group];
            math::Vec3 worldCenter{};
            if (!math::TryTransformPoint(bounds.center, world, worldCenter)) {
                result.error = BlackMeshLodRuntimeError::invalidCamera;
                return result;
            }
            const double distance = Distance(worldCenter, cameraPosition);
            if (!std::isfinite(distance)) {
                result.error = BlackMeshLodRuntimeError::invalidCamera;
                return result;
            }
            auto& input = views_[level][group];
            input.worldSpaceErrorScale = worldScale;
            input.cameraDistanceToBoundsCenter = distance;
            input.boundsRadius = bounds.radius * worldScale;
            input.verticalFovRadians = verticalFov;
            input.viewportHeightPixels = viewportHeightPixels;
            input.nearPlane = nearPlane;
        }
    }

    std::vector<RecursiveSpatialLodFrontierGroup> nextFrontier;
    const auto selected = SelectRecursiveSpatialLodFrontier(
        hierarchy_, links_, views_, states_, options_.frontier, nextFrontier);
    if (!selected) {
        result.error = BlackMeshLodRuntimeError::selectionFailed;
        result.frontierError = selected.error;
        return result;
    }
    if (SameFrontier(frontier_, nextFrontier) && selectedMesh_) {
        result.selectedGroupCount = static_cast<std::uint32_t>(frontier_.size());
        result.sourceLeafCount = static_cast<std::uint32_t>(std::count_if(
            frontier_.begin(), frontier_.end(), [](const auto& item) { return item.level == 0; }));
        result.simplifiedGroupCount = result.selectedGroupCount - result.sourceLeafCount;
        result.triangleCount = static_cast<std::uint32_t>(selectedMesh_->indices.size() / 3);
        return result;
    }

    std::vector<MeshData> stitched;
    const auto stitch = StitchRecursiveSpatialLodFrontier(
        hierarchy_, nextFrontier, selected, stitched);
    if (!stitch) {
        result.error = BlackMeshLodRuntimeError::stitchFailed;
        result.stitchError = stitch.error;
        return result;
    }
    MeshData merged;
    const auto merge = MergeRecursiveSpatialLodFrontierMeshes(nextFrontier, stitched, merged);
    if (!merge) {
        result.error = BlackMeshLodRuntimeError::mergeFailed;
        result.mergeError = merge.error;
        return result;
    }
    std::vector<std::vector<RepresentationState>> nextStates;
    if (!BuildNextStates(nextFrontier, nextStates)) {
        result.error = BlackMeshLodRuntimeError::selectionFailed;
        result.frontierError = RecursiveSpatialLodFrontierError::invalidState;
        return result;
    }
    try {
        auto nextMesh = std::make_shared<MeshData>(std::move(merged));
        selectedMesh_ = std::move(nextMesh);
    } catch (const std::bad_alloc&) {
        result.error = BlackMeshLodRuntimeError::allocationFailed;
        return result;
    }
    frontier_ = std::move(nextFrontier);
    states_ = std::move(nextStates);
    result.geometryChanged = true;
    result.selectedGroupCount = static_cast<std::uint32_t>(frontier_.size());
    result.sourceLeafCount = static_cast<std::uint32_t>(std::count_if(
        frontier_.begin(), frontier_.end(), [](const auto& item) { return item.level == 0; }));
    result.simplifiedGroupCount = result.selectedGroupCount - result.sourceLeafCount;
    result.triangleCount = static_cast<std::uint32_t>(selectedMesh_->indices.size() / 3);
    return result;
}

const char* BlackMeshLodRuntimeErrorMessage(BlackMeshLodRuntimeError error) noexcept {
    switch (error) {
    case BlackMeshLodRuntimeError::none: return "no error";
    case BlackMeshLodRuntimeError::invalidSourceMesh: return "invalid Black-Mesh source mesh or group bounds";
    case BlackMeshLodRuntimeError::hierarchyBuildFailed: return "Black-Mesh runtime hierarchy build failed";
    case BlackMeshLodRuntimeError::groupLinkBuildFailed: return "Black-Mesh runtime group-link build failed";
    case BlackMeshLodRuntimeError::invalidCamera: return "invalid view, projection, viewport, or object transform";
    case BlackMeshLodRuntimeError::selectionFailed: return "Black-Mesh runtime frontier selection failed";
    case BlackMeshLodRuntimeError::stitchFailed: return "Black-Mesh runtime frontier seam stitching failed";
    case BlackMeshLodRuntimeError::mergeFailed: return "Black-Mesh runtime frontier mesh merge failed";
    case BlackMeshLodRuntimeError::allocationFailed: return "Black-Mesh runtime geometry allocation failed";
    }
    return "unknown Black-Mesh runtime error";
}

} // namespace black::mesh
