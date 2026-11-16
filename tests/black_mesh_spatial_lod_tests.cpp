#include "black_mesh_spatial_lod.h"
#include "black_mesh_lod_transition.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <map>
#include <set>
#include <vector>

namespace {
int failures = 0;
void Check(bool ok, const char* message) {
    if (!ok) { std::cerr << "FAIL: " << message << '\n'; ++failures; }
}

black::MeshData MakeGrid(std::uint32_t width, std::uint32_t height) {
    black::MeshData mesh;
    for (std::uint32_t y = 0; y <= height; ++y)
        for (std::uint32_t x = 0; x <= width; ++x)
            mesh.vertices.push_back({{static_cast<float>(x), static_cast<float>(y), 0.0f},
                                     {0.2f, 0.6f, 0.9f}});
    const auto stride = width + 1;
    for (std::uint32_t y = 0; y < height; ++y)
        for (std::uint32_t x = 0; x < width; ++x) {
            const auto a = y * stride + x, b = a + 1, c = a + stride, d = c + 1;
            mesh.indices.insert(mesh.indices.end(), {a, b, d, a, d, c});
        }
    return mesh;
}


black::MeshData ExtractGroupSourceMesh(
    const black::MeshData& source,
    const black::mesh::ClusteredMesh& leaves,
    const black::mesh::SpatialParentGroup& group) {
    black::MeshData result;
    std::map<std::uint32_t,std::uint32_t> remap;
    for (const auto clusterId : group.representation.childClusterIds) {
        const auto& cluster = leaves.clusters[clusterId];
        for (std::uint32_t i = 0; i < cluster.triangleCount; ++i) {
            const auto triangle = leaves.sourceTriangleIds[cluster.sourceTriangleOffset + i];
            for (std::uint32_t corner = 0; corner < 3; ++corner) {
                const auto sourceIndex = source.indices[static_cast<std::size_t>(triangle) * 3 + corner];
                auto found = remap.find(sourceIndex);
                if (found == remap.end()) {
                    const auto local = static_cast<std::uint32_t>(result.vertices.size());
                    result.vertices.push_back(source.vertices[sourceIndex]);
                    found = remap.emplace(sourceIndex, local).first;
                }
                result.indices.push_back(found->second);
            }
        }
    }
    return result;
}

bool SameMesh(const black::MeshData& a, const black::MeshData& b) {
    if (a.indices != b.indices || a.vertices.size() != b.vertices.size()) return false;
    for (std::size_t i = 0; i < a.vertices.size(); ++i)
        for (int c = 0; c < 3; ++c)
            if (a.vertices[i].position[c] != b.vertices[i].position[c] ||
                a.vertices[i].color[c] != b.vertices[i].color[c]) return false;
    return true;
}
}

int main() {
    using namespace black::mesh;
    const auto source = MakeGrid(8, 8);
    ClusteredMesh leaves;
    ClusterBuildOptions clusterOptions;
    clusterOptions.maxTrianglesPerCluster = 16;
    Check(static_cast<bool>(BuildClusters(source, leaves, clusterOptions)),
          "lossless cluster build");

    SpatialLodOptions options;
    options.maximumTrianglesPerGroup = 32;
    options.targetTriangleRatio = 0.5;
    options.parent.parentClustering.maxTrianglesPerCluster = 16;
    options.parent.geometricError.subdivisionDepth = 2;

    std::vector<SpatialParentGroup> first, second;
    const auto built = BuildSpatialParentGroups(source, leaves, first, options);
    Check(static_cast<bool>(built), "spatial parent groups build");
    if (built) {
        Check(first.size() > 1, "more than one independent spatial parent group");
        Check(built.seamEdgesValidated > 0, "cross-group seams were validated");
        Check(built.groupsBuilt == first.size(), "group count is reported");
        std::set<std::uint32_t> children;
        for (const auto& group : first) {
            Check(!group.representation.childClusterIds.empty(), "group has child clusters");
            Check(group.representation.simplification.outputTriangles <
                  group.representation.simplification.inputTriangles,
                  "each parent group reduces triangles");
            Check(group.boundaryEdgeCount > 0, "group records preserved seam edges");
            for (auto child : group.representation.childClusterIds)
                Check(children.insert(child).second, "child cluster belongs to one parent group");
        }

        Check(children.size() == leaves.clusters.size(), "all leaf clusters are assigned exactly once");

        // Build the real group-neighbor graph from triangle/cluster ownership,
        // then test a mixed-LOD pair: one side uses its simplified parent while
        // the adjacent side deliberately remains at source resolution.
        std::vector<SpatialLodNeighbor> neighbors;
        const auto graph = BuildSpatialLodNeighborGraph(source, leaves, first, neighbors);
        Check(static_cast<bool>(graph), "actual spatial parent neighbor graph builds");
        Check(!neighbors.empty(), "neighbor graph finds adjacent parent groups");
        Check(graph.sharedEdgeCount > 0, "neighbor graph records source seam edges");
        if (graph && !neighbors.empty()) {
            const auto& neighbor = neighbors.front();
            const auto coarse = first[neighbor.groupA].representation.parentMesh;
            const auto fine = ExtractGroupSourceMesh(source, leaves, first[neighbor.groupB]);
            black::MeshData stitchedCoarse, stitchedFine;
            const auto mixed = StitchLodBoundaries(coarse, fine, stitchedCoarse, stitchedFine);
            Check(static_cast<bool>(mixed), "real hierarchy parent/source mixed-LOD seam stitches");
            if (mixed) {
                Check(mixed.sharedBoundaryEdges == neighbor.sharedEdges.size(),
                      "stitcher verifies every graph-reported shared seam edge");
                Check(mixed.tJunctionsAfter == 0, "real mixed-LOD seam has no remaining T-junctions");
            }
            black::MeshData reverseCoarse, reverseFine;
            const auto reverseMixed = StitchLodBoundaries(fine, coarse, reverseCoarse, reverseFine);
            Check(static_cast<bool>(reverseMixed), "real mixed-LOD seam is independent of argument order");
        }
        auto invalidGroups = first;
        invalidGroups.push_back(first.front());
        std::vector<SpatialLodNeighbor> preservedNeighbors(1);
        preservedNeighbors[0].groupA = 91;
        const auto invalidGraph = BuildSpatialLodNeighborGraph(source, leaves, invalidGroups, preservedNeighbors);
        Check(!invalidGraph && invalidGraph.error == SpatialLodNeighborError::invalidGroupCoverage,
              "duplicate child ownership is rejected by neighbor graph");
        Check(preservedNeighbors.size() == 1 && preservedNeighbors[0].groupA == 91,
              "neighbor graph output is transactional on failure");
        const auto again = BuildSpatialParentGroups(source, leaves, second, options);
        Check(static_cast<bool>(again), "deterministic rebuild succeeds");
        Check(first.size() == second.size(), "deterministic group count");
        if (first.size() == second.size())
            for (std::size_t i = 0; i < first.size(); ++i) {
                Check(first[i].representation.childClusterIds == second[i].representation.childClusterIds,
                      "deterministic child partition");
                Check(SameMesh(first[i].representation.parentMesh, second[i].representation.parentMesh),
                      "deterministic parent mesh");
            }
    }

    // A Morton cluster can contain disconnected islands. Refuse it rather
    // than pretending that the cluster graph is a truly connected spatial group.
    black::MeshData islands;
    islands.vertices = {
        {{0,0,0},{1,1,1}}, {{1,0,0},{1,1,1}}, {{1,1,0},{1,1,1}}, {{0,1,0},{1,1,1}},
        {{4,0,0},{1,1,1}}, {{5,0,0},{1,1,1}}, {{5,1,0},{1,1,1}}, {{4,1,0},{1,1,1}}
    };
    islands.indices = {0,1,2,0,2,3,4,5,6,4,6,7};
    ClusteredMesh islandLeaves;
    ClusterBuildOptions islandOptions;
    islandOptions.maxTrianglesPerCluster = 16;
    Check(static_cast<bool>(BuildClusters(islands, islandLeaves, islandOptions)),
          "disconnected island cluster fixture builds");
    std::vector<SpatialParentGroup> islandOutput;
    const auto disconnected = BuildSpatialParentGroups(islands, islandLeaves, islandOutput, options);
    Check(!disconnected && disconnected.error == SpatialLodError::disconnectedCluster,
          "disconnected triangles inside one cluster are rejected");
    Check(islandOutput.empty(), "disconnected-cluster failure leaves output unchanged");

    std::vector<SpatialParentGroup> preserved(1);
    preserved[0].groupId = 77;
    auto invalid = options;
    invalid.maximumTrianglesPerGroup = 0;
    const auto rejected = BuildSpatialParentGroups(source, leaves, preserved, invalid);
    Check(!rejected && rejected.error == SpatialLodError::invalidOptions,
          "invalid options are rejected");
    Check(preserved.size() == 1 && preserved[0].groupId == 77,
          "output remains unchanged on failure");

    if (failures) {
        std::cerr << failures << " spatial LOD test(s) failed\n";
        return 1;
    }
    std::cout << "PASS: topology-aware spatial LOD grouping, seam preservation, provenance, determinism, transactional failure\n";
    return 0;
}
