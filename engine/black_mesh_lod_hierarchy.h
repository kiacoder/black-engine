#pragma once

#include "black_mesh_parent_representation.h"

#include <cstdint>
#include <vector>

namespace black::mesh {

// A complete coarse representation of the entire input mesh at one LOD level.
// This first recursive builder deliberately creates one whole-mesh parent per
// level; it does not yet partition large scenes into independent spatial groups.
struct RecursiveLodLevel {
    std::uint32_t level = 0; // 1 is the first coarse level; level 0 is the source.
    ParentRepresentation representation;
    // Triangle provenance is expressed in the original source mesh, not the
    // immediately preceding simplified mesh.
    std::vector<std::uint32_t> representedSourceTriangleIds;
    // Triangle-inequality accumulation across every simplification in the chain.
    double cumulativeGeometricErrorUpperBoundMeshUnits = 0.0;
};

struct RecursiveLodChain {
    std::uint32_t baseTriangleCount = 0;
    std::uint32_t baseClusterCount = 0;
    std::vector<std::uint32_t> representedSourceTriangleIds;
    std::vector<RecursiveLodLevel> levels;
};

struct RecursiveLodOptions {
    ParentRepresentationOptions parent{};
    std::uint32_t maximumLevels = 3;
    std::uint32_t minimumTriangles = 8;
    // Each level targets floor(previousLevelTriangles * ratio).
    double targetTriangleRatio = 0.5;
};

enum class RecursiveLodError : std::uint8_t {
    none,
    invalidOptions,
    invalidBaseMesh,
    incompleteBaseCoverage,
    parentBuildFailed,
    cumulativeErrorOverflow,
    invalidGeneratedChain,
};

struct RecursiveLodResult {
    RecursiveLodError error = RecursiveLodError::none;
    std::uint32_t offendingLevel = 0;
    ParentBuildError parentError = ParentBuildError::none;
    std::uint32_t levelsBuilt = 0;
    explicit operator bool() const noexcept { return error == RecursiveLodError::none; }
};

// Builds a deterministic whole-mesh LOD chain. Each new parent is simplified
// from the immediately previous level, not repeatedly from the original mesh.
// Per-level errors are accumulated with the triangle inequality. The output
// is unchanged on failure. Input is deliberately bounded by ParentRepresentationOptions.
RecursiveLodResult BuildRecursiveLodChain(
    const MeshData& source,
    const ClusteredMesh& losslessLeaves,
    RecursiveLodChain& output,
    const RecursiveLodOptions& options = {});

// Structural/provenance validation for serialized or externally supplied chains.
bool ValidateRecursiveLodChain(
    const MeshData& source,
    const ClusteredMesh& losslessLeaves,
    const RecursiveLodChain& chain);

const char* RecursiveLodErrorMessage(RecursiveLodError error) noexcept;

} // namespace black::mesh
