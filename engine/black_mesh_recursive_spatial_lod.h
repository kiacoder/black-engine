#pragma once

#include "black_mesh_spatial_lod.h"
#include "black_mesh_lod_selection.h"
#include "black_mesh_lod_transition.h"

#include <array>
#include <cstdint>
#include <vector>

namespace black::mesh {

struct RecursiveSpatialLodLevel {
    std::uint32_t level = 0;
    std::uint32_t inputTriangleCount = 0;
    std::uint32_t inputClusterCount = 0;
    std::uint32_t outputTriangleCount = 0;
    std::vector<SpatialParentGroup> groups;
    MeshData mergedMesh;
    ClusteredMesh mergedGeometry;
    // One sorted original-source triangle ancestry set per merged triangle.
    std::vector<std::vector<std::uint32_t>> triangleSourceAncestry;
    double cumulativeGeometricErrorUpperBoundMeshUnits = 0.0;
};

struct RecursiveSpatialLodHierarchy {
    std::uint32_t baseTriangleCount = 0;
    ClusteredMesh baseGeometry;
    // For each original source triangle, the triangle across each of its three
    // directed edges, or UINT32_MAX for a boundary edge.
    std::vector<std::array<std::uint32_t, 3>> baseTriangleNeighbors;
    std::vector<RecursiveSpatialLodLevel> levels;
};

struct RecursiveSpatialLodOptions {
    SpatialLodOptions spatial{};
    // Connected bounded clusters keep leaves spatially useful and ensure each
    // cluster is one edge-connected component at every recursive level.
    // Extended CPU skinning requires explicit preserveSecondarySkinning on
    // both this option and spatial.parent.parentClustering. This does not
    // enable extended BSX serialization or GPU-streamed deformation.
    ClusterBuildOptions mergedClustering{16, true};
    std::uint32_t maximumLevels = 3;
    std::uint32_t minimumTriangles = 8;
};

enum class RecursiveSpatialLodError : std::uint8_t {
    none,
    invalidOptions,
    invalidBaseMesh,
    baseClusteringFailed,
    groupBuildFailed,
    mergeFailed,
    ancestryInvalid,
    noTriangleReduction,
};

struct RecursiveSpatialLodResult {
    RecursiveSpatialLodError error = RecursiveSpatialLodError::none;
    std::uint32_t offendingLevel = 0;
    SpatialLodError spatialError = SpatialLodError::none;
    ParentBuildError parentError = ParentBuildError::none;
    SimplificationError simplificationError = SimplificationError::none;
    std::uint32_t failedGroupSourceTriangles = 0;
    std::uint32_t failedGroupParentTriangles = 0;
    std::uint32_t levelsBuilt = 0;
    explicit operator bool() const noexcept { return error == RecursiveSpatialLodError::none; }
};

// Repeatedly builds bounded spatial parents, welds exactly matching seam
// vertices into one global level mesh, re-clusters that mesh, and propagates
// original triangle ancestry through every QEM face collapse.
RecursiveSpatialLodResult BuildRecursiveSpatialLodHierarchy(
    const MeshData& source,
    RecursiveSpatialLodHierarchy& output,
    const RecursiveSpatialLodOptions& options = {});

bool ValidateRecursiveSpatialLodHierarchy(
    const MeshData& source,
    const RecursiveSpatialLodHierarchy& hierarchy);


struct RecursiveSpatialLodGroupLink {
    std::uint32_t childLevel = 0;
    std::uint32_t childGroupId = 0;
    std::uint32_t parentLevel = 0;
    std::uint32_t parentGroupId = 0;
};

enum class RecursiveSpatialLodGroupLinkError : std::uint8_t {
    none,
    invalidHierarchy,
    invalidGroupCoverage,
    nonNestedGroups,
};

struct RecursiveSpatialLodGroupLinkResult {
    RecursiveSpatialLodGroupLinkError error = RecursiveSpatialLodGroupLinkError::none;
    std::uint32_t offendingLevel = 0;
    std::uint32_t offendingGroup = 0;
    std::uint32_t linksBuilt = 0;
    explicit operator bool() const noexcept { return error == RecursiveSpatialLodGroupLinkError::none; }
};

// Builds persistent parent/child region links from exact original-source
// triangle ownership. Every child group must be wholly contained by one
// parent group at the next coarser level; split/non-nested regions fail closed.
RecursiveSpatialLodGroupLinkResult BuildRecursiveSpatialLodGroupLinks(
    const RecursiveSpatialLodHierarchy& hierarchy,
    std::vector<RecursiveSpatialLodGroupLink>& output);


struct RecursiveSpatialLodGroupView {
    // Conservative upper bound on the object's linear transform scale
    // (e.g. maximum singular value), used to convert mesh-space error to world.
    double worldSpaceErrorScale = 1.0;
    double cameraDistanceToBoundsCenter = 0.0;
    double boundsRadius = 0.0;
    double verticalFovRadians = 0.0;
    std::uint32_t viewportHeightPixels = 0;
    double nearPlane = 0.0;
};

struct RecursiveSpatialLodFrontierOptions {
    double refineThresholdPixels = 2.0;
    double coarsenThresholdPixels = 1.0;
};

struct RecursiveSpatialLodFrontierGroup {
    std::uint32_t level = 0;
    std::uint32_t groupId = 0;
};

struct RecursiveSpatialLodFrontierSeam {
    std::uint32_t frontierGroupA = 0;
    std::uint32_t frontierGroupB = 0;
    std::uint32_t sharedSourceEdgeCount = 0;
};

enum class RecursiveSpatialLodFrontierError : std::uint8_t {
    none,
    invalidHierarchy,
    invalidLinks,
    invalidOptions,
    invalidView,
    invalidState,
    projectedErrorFailed,
    coverageInvalid,
    neighborBalanceFailed,
};

struct RecursiveSpatialLodFrontierResult {
    RecursiveSpatialLodFrontierError error = RecursiveSpatialLodFrontierError::none;
    std::uint32_t offendingLevel = 0;
    std::uint32_t offendingGroup = 0;
    std::uint32_t balanceRefinements = 0;
    std::uint32_t maximumNeighborLevelDelta = 0;
    std::vector<RecursiveSpatialLodFrontierSeam> transitionSeams;
    explicit operator bool() const noexcept { return error == RecursiveSpatialLodFrontierError::none; }
};

// CPU reference frontier selector. Build links once with BuildRecursiveSpatialLodGroupLinks;
// views/states are indexed by [level-1][group].
// It applies projected-error hysteresis, refines coarse neighbors until the
// frontier is 2:1 balanced, validates exact source coverage, and reports the
// mixed-level seams that the caller must stitch before rendering.
RecursiveSpatialLodFrontierResult SelectRecursiveSpatialLodFrontier(
    const RecursiveSpatialLodHierarchy& hierarchy,
    const std::vector<RecursiveSpatialLodGroupLink>& links,
    const std::vector<std::vector<RecursiveSpatialLodGroupView>>& views,
    const std::vector<std::vector<RepresentationState>>& currentStates,
    const RecursiveSpatialLodFrontierOptions& options,
    std::vector<RecursiveSpatialLodFrontierGroup>& output);


enum class RecursiveSpatialLodFrontierStitchError : std::uint8_t {
    none,
    invalidFrontier,
    invalidSeam,
    stitchFailed,
};

struct RecursiveSpatialLodFrontierStitchResult {
    RecursiveSpatialLodFrontierStitchError error = RecursiveSpatialLodFrontierStitchError::none;
    LodTransitionError transitionError = LodTransitionError::none;
    std::uint32_t offendingSeam = 0;
    std::uint32_t sharedBoundaryEdges = 0;
    std::uint32_t insertedVertices = 0;
    std::uint32_t tJunctionsBefore = 0;
    std::uint32_t tJunctionsAfter = 0;
    explicit operator bool() const noexcept { return error == RecursiveSpatialLodFrontierStitchError::none; }
};

// Applies the selector's reported mixed-level seams to the chosen parent
// meshes. The returned meshes align with frontier order; publication is
// transactional across the complete seam set.
RecursiveSpatialLodFrontierStitchResult StitchRecursiveSpatialLodFrontier(
    const RecursiveSpatialLodHierarchy& hierarchy,
    const std::vector<RecursiveSpatialLodFrontierGroup>& frontier,
    const RecursiveSpatialLodFrontierResult& selection,
    std::vector<MeshData>& stitchedMeshes,
    const LodTransitionOptions& options = {});


enum class RecursiveSpatialLodFrontierMeshError : std::uint8_t {
    none,
    invalidFrontier,
    tooManyVertices,
    tooManyIndices,
};

struct RecursiveSpatialLodFrontierMeshResult {
    RecursiveSpatialLodFrontierMeshError error = RecursiveSpatialLodFrontierMeshError::none;
    std::uint32_t offendingMesh = 0;
    std::uint32_t vertexCount = 0;
    std::uint32_t triangleCount = 0;
    explicit operator bool() const noexcept { return error == RecursiveSpatialLodFrontierMeshError::none; }
};

// Merges the stitched selected meshes into one indexed MeshData payload that
// can be submitted through Scene and the existing Renderer GPU-culling path.
// Boundary vertices remain duplicated across patches; their positions are
// already matched by the seam stitcher.
RecursiveSpatialLodFrontierMeshResult MergeRecursiveSpatialLodFrontierMeshes(
    const std::vector<RecursiveSpatialLodFrontierGroup>& frontier,
    const std::vector<MeshData>& stitchedMeshes,
    MeshData& output);

const char* RecursiveSpatialLodFrontierMeshErrorMessage(
    RecursiveSpatialLodFrontierMeshError error) noexcept;

const char* RecursiveSpatialLodFrontierStitchErrorMessage(
    RecursiveSpatialLodFrontierStitchError error) noexcept;

const char* RecursiveSpatialLodFrontierErrorMessage(
    RecursiveSpatialLodFrontierError error) noexcept;

const char* RecursiveSpatialLodGroupLinkErrorMessage(
    RecursiveSpatialLodGroupLinkError error) noexcept;

const char* RecursiveSpatialLodErrorMessage(RecursiveSpatialLodError error) noexcept;

} // namespace black::mesh
