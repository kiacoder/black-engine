#include "black_mesh_culling.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <vector>

namespace {
int failures = 0;
void Check(bool ok, const char* message) {
    if (!ok) { std::cerr << "FAIL: " << message << '\n'; ++failures; }
}

black::mesh::ClusterFrustum Box(double minX, double minY, double minZ,
                                double maxX, double maxY, double maxZ) {
    black::mesh::ClusterFrustum f{};
    f.planes = {{
        {{1, 0, 0}, -minX}, {{-1, 0, 0}, maxX},
        {{0, 1, 0}, -minY}, {{0,-1, 0}, maxY},
        {{0, 0, 1}, -minZ}, {{0, 0,-1}, maxZ}
    }};
    return f;
}

black::mesh::ClusteredMesh MakeLeaves(std::uint32_t count, float spacing = 10.0f) {
    black::mesh::ClusteredMesh out;
    for (std::uint32_t i = 0; i < count; ++i) {
        black::mesh::MeshCluster c{};
        c.vertexOffset = static_cast<std::uint32_t>(out.vertices.size());
        c.indexOffset = static_cast<std::uint32_t>(out.indices.size());
        c.sourceTriangleOffset = static_cast<std::uint32_t>(out.sourceTriangleIds.size());
        c.vertexCount = 3; c.indexCount = 3; c.triangleCount = 1;
        const float x = static_cast<float>(i) * spacing;
        out.vertices.push_back({{x,0,0},{1,1,1}});
        out.vertices.push_back({{x+1,0,0},{1,1,1}});
        out.vertices.push_back({{x,1,0},{1,1,1}});
        out.indices.insert(out.indices.end(), {0,1,2});
        out.sourceTriangleIds.push_back(i);
        c.bounds.min[0] = x; c.bounds.max[0] = x+1;
        c.bounds.min[1] = 0; c.bounds.max[1] = 1;
        c.bounds.min[2] = c.bounds.max[2] = 0;
        c.bounds.sphereCenter[0] = x+0.5f; c.bounds.sphereCenter[1] = 0.5f;
        c.bounds.sphereRadius = 0.707107f;
        out.clusters.push_back(c);
    }
    return out;
}

void CompareOracle(const black::mesh::ClusteredMesh& leaves,
                   const black::mesh::ClusterHierarchy& hierarchy,
                   const black::mesh::ClusterFrustum& frustum,
                   const char* message) {
    std::vector<std::uint32_t> flat, tree;
    const auto a = black::mesh::CullClustersFlat(leaves, frustum, flat);
    const auto b = black::mesh::CullClustersHierarchy(leaves, hierarchy, frustum, tree);
    if (!a || !b) std::cerr << "cull errors flat=" << ClusterCullErrorMessage(a.error)
                              << " hierarchy=" << ClusterCullErrorMessage(b.error) << '\n';
    Check(static_cast<bool>(a) && static_cast<bool>(b), message);
    Check(flat == tree, "hierarchy output exactly matches conservative flat oracle");
    Check(std::is_sorted(tree.begin(), tree.end()), "visible cluster output remains deterministic source order");
}
}

int main() {
    using namespace black::mesh;
    auto leaves = MakeLeaves(257);
    for (std::uint32_t fanout : {2u,3u,4u,8u,16u}) {
        ClusterHierarchy hierarchy;
        const auto built = BuildClusterHierarchy(leaves, hierarchy, fanout);
        Check(static_cast<bool>(built), "build hierarchy for culling");
        CompareOracle(leaves, hierarchy, Box(50, -1, -1, 120, 2, 1),
                      "hierarchical culling succeeds for each fanout");

        std::vector<std::uint32_t> visible;
        const auto stats = CullClustersHierarchy(leaves, hierarchy,
            Box(50, -1, -1, 120, 2, 1), visible);
        Check(stats.stats.nodeTests > 0, "hierarchical path tests internal nodes");
        Check(stats.stats.visibleLeaves == visible.size(), "visible counter matches output");
        Check(stats.stats.leafTests + stats.stats.rejectedNodes <=
              leaves.clusters.size() + hierarchy.nodes.size(),
              "traversal visits bounded node/leaf work");
    }

    ClusterHierarchy h;
    auto built = BuildClusterHierarchy(leaves, h, 4);
    Check(static_cast<bool>(built), "build primary hierarchy");
    CompareOracle(leaves, h, Box(0, -1, -1, 2560, 2, 1),
                  "fully visible frustum matches flat oracle");
    CompareOracle(leaves, h, Box(1.0, 0.0, 0.0, 1.0, 0.0, 0.0),
                  "frustum tangent to point/edge retains contact");
    CompareOracle(leaves, h, Box(1.0001, 2, 1, 1.0002, 3, 2),
                  "fully outside narrow frustum matches oracle");

    auto single = MakeLeaves(1);
    ClusterHierarchy singleHierarchy;
    built = BuildClusterHierarchy(single, singleHierarchy, 4);
    Check(static_cast<bool>(built), "build single leaf hierarchy");
    CompareOracle(single, singleHierarchy, Box(-1,-1,-1,2,2,1),
                  "single leaf root is directly culled");

    auto degenerate = MakeLeaves(8, 0.0f);
    for (auto& vertex : degenerate.vertices) {
        vertex.position[0] = 4; vertex.position[1] = -2; vertex.position[2] = 7;
    }
    for (auto& cluster : degenerate.clusters) {
        for (int axis = 0; axis < 3; ++axis) {
            const float p = axis == 0 ? 4.0f : axis == 1 ? -2.0f : 7.0f;
            cluster.bounds.min[axis] = cluster.bounds.max[axis] = p;
        }
    }
    ClusterHierarchy degenerateHierarchy;
    built = BuildClusterHierarchy(degenerate, degenerateHierarchy, 3);
    Check(static_cast<bool>(built), "build degenerate hierarchy");
    CompareOracle(degenerate, degenerateHierarchy, Box(4,-2,7,4,-2,7),
                  "degenerate geometry on frustum boundary remains visible");
    CompareOracle(degenerate, degenerateHierarchy, Box(4.01,-2,7,5,-1,8),
                  "degenerate geometry outside frustum is rejected");

    auto disconnected = MakeLeaves(32, 1.0e7f);
    ClusterHierarchy disconnectedHierarchy;
    built = BuildClusterHierarchy(disconnected, disconnectedHierarchy, 4);
    Check(static_cast<bool>(built), "build disconnected hierarchy");
    CompareOracle(disconnected, disconnectedHierarchy, Box(0,-1,-1,5.0e7,2,1),
                  "disconnected geometry culling matches flat oracle");

    auto extreme = MakeLeaves(3, 1.0f);
    for (std::size_t i = 0; i < extreme.clusters.size(); ++i) {
        auto& c = extreme.clusters[i];
        const float x = 1.0e30f + static_cast<float>(i)*1.0e24f;
        c.bounds.min[0] = x; c.bounds.max[0] = x+1.0e24f;
        c.bounds.min[1] = -1.0e30f; c.bounds.max[1] = -1.0e30f+1.0e24f;
        c.bounds.min[2] = 0; c.bounds.max[2] = 1.0e24f;
        auto& v0 = extreme.vertices[c.vertexOffset];
        auto& v1 = extreme.vertices[c.vertexOffset+1];
        auto& v2 = extreme.vertices[c.vertexOffset+2];
        v0.position[0]=c.bounds.min[0]; v0.position[1]=c.bounds.min[1]; v0.position[2]=0;
        v1.position[0]=c.bounds.max[0]; v1.position[1]=c.bounds.min[1]; v1.position[2]=0;
        v2.position[0]=c.bounds.min[0]; v2.position[1]=c.bounds.max[1]; v2.position[2]=c.bounds.max[2];
    }
    ClusterHierarchy extremeHierarchy;
    built = BuildClusterHierarchy(extreme, extremeHierarchy, 3);
    Check(static_cast<bool>(built), "build extreme-coordinate hierarchy");
    CompareOracle(extreme, extremeHierarchy,
        Box(1.0e30, -1.0e30, -1, 1.0000005e30, -9.999995e29, 2.0e24),
        "extreme-coordinate culling matches flat oracle");

    std::vector<std::uint32_t> output{99};
    auto invalid = Box(-1,-1,-1,1,1,1);
    invalid.planes[0].normal[0] = std::numeric_limits<double>::quiet_NaN();
    auto cull = CullClustersFlat(leaves, invalid, output);
    Check(cull.error == ClusterCullError::invalidFrustum && output.size()==1 && output[0]==99,
          "non-finite plane rejected transactionally");
    invalid = Box(-1,-1,-1,1,1,1);
    invalid.planes[0].normal[0] = invalid.planes[0].normal[1] =
        invalid.planes[0].normal[2] = 0;
    cull = CullClustersFlat(leaves, invalid, output);
    Check(cull.error == ClusterCullError::invalidFrustum, "zero-normal plane rejected");

    auto corrupt = h;
    corrupt.nodes[corrupt.root.index].childCount = 1;
    cull = CullClustersHierarchy(leaves, corrupt, Box(-1,-1,-1,3000,2,1), output);
    Check(cull.error == ClusterCullError::invalidHierarchy && output.size()==1 && output[0]==99,
          "corrupt hierarchy rejected without publishing partial output");
    corrupt = h;
    corrupt.nodes[corrupt.root.index].firstChild = 0xffffffffu;
    cull = CullClustersHierarchy(leaves, corrupt, Box(-1,-1,-1,3000,2,1), output);
    Check(cull.error == ClusterCullError::invalidHierarchy && output.size()==1 && output[0]==99,
          "out-of-range child span rejected transactionally");
    corrupt = h;
    auto& rootBounds = corrupt.nodes[corrupt.root.index].bounds;
    rootBounds.min[0] = rootBounds.max[0] = 1.0e6f;
    cull = CullClustersHierarchy(leaves, corrupt, Box(-1,-1,-1,3000,2,1), output);
    Check(cull.error == ClusterCullError::invalidBounds && output.size()==1 && output[0]==99,
          "non-conservative parent bounds rejected before subtree culling");

    // A zero-vertex leaf must report a real failure, not return error=none
    // while silently retaining the caller's stale output.
    const auto allVisible = Box(-1,-1,-1,3000,2,1);
    auto emptyLeaf = leaves;
    emptyLeaf.clusters[0].vertexCount = 0;
    output = {99};
    cull = CullClustersFlat(emptyLeaf, allVisible, output);
    Check(cull.error == ClusterCullError::invalidHierarchy && output == std::vector<std::uint32_t>{99},
          "flat zero-vertex leaf rejected transactionally");
    cull = CullClustersHierarchy(emptyLeaf, h, allVisible, output);
    Check(cull.error == ClusterCullError::invalidHierarchy && output == std::vector<std::uint32_t>{99},
          "hierarchical zero-vertex leaf rejected transactionally");
    auto emptySingle = single;
    emptySingle.clusters[0].vertexCount = 0;
    cull = CullClustersHierarchy(emptySingle, singleHierarchy, allVisible, output);
    Check(cull.error == ClusterCullError::invalidHierarchy && output == std::vector<std::uint32_t>{99},
          "single root zero-vertex leaf rejected transactionally");

    auto invalidBounds = leaves;
    invalidBounds.clusters[0].bounds.min[0] = std::numeric_limits<float>::infinity();
    cull = CullClustersFlat(invalidBounds, Box(-1,-1,-1,3000,2,1), output);
    Check(cull.error == ClusterCullError::nonFiniteBounds, "non-finite leaf bounds rejected");
    invalidBounds = leaves;
    invalidBounds.clusters[0].bounds.min[0] = 2;
    invalidBounds.clusters[0].bounds.max[0] = 1;
    cull = CullClustersFlat(invalidBounds, Box(-1,-1,-1,3000,2,1), output);
    Check(cull.error == ClusterCullError::invalidBounds, "inverted leaf bounds rejected");

    // Exercise the complete Spike-A -> Spike-B -> Spike-C representation path.
    black::MeshData sourceMesh;
    constexpr std::uint32_t side = 8;
    for (std::uint32_t y = 0; y <= side; ++y)
        for (std::uint32_t x = 0; x <= side; ++x)
            sourceMesh.vertices.push_back({{static_cast<float>(x),static_cast<float>(y),0.25f},{1,1,1}});
    for (std::uint32_t y = 0; y < side; ++y)
        for (std::uint32_t x = 0; x < side; ++x) {
            const std::uint32_t a = y*(side+1)+x, b = a+1, c = a+side+1, d = c+1;
            sourceMesh.indices.insert(sourceMesh.indices.end(), {a,b,d,a,d,c});
        }
    ClusteredMesh spikeALeaves;
    const auto clusterBuild = BuildClusters(sourceMesh, spikeALeaves, {8,true});
    ClusterHierarchy spikeBHierarchy;
    const auto hierarchyBuild = BuildClusterHierarchy(spikeALeaves, spikeBHierarchy, 4);
    Check(static_cast<bool>(clusterBuild) && static_cast<bool>(hierarchyBuild),
          "actual Spike-A output builds Spike-B hierarchy for Spike-C");
    CompareOracle(spikeALeaves, spikeBHierarchy, Box(2,2,-1,5,5,1),
                  "actual Spike-A leaves cull identically through hierarchy and flat oracle");

    ClusteredMesh empty;
    cull = CullClustersFlat(empty, Box(-1,-1,-1,1,1,1), output);
    Check(static_cast<bool>(cull) && output.empty(), "empty flat mesh returns no visible clusters");
    cull = CullClustersHierarchy(empty, {}, Box(-1,-1,-1,1,1,1), output);
    Check(cull.error == ClusterCullError::invalidHierarchy, "empty hierarchy input rejected");

    if (failures) {
        std::cerr << failures << " failure(s)\n";
        return EXIT_FAILURE;
    }
    std::cout << "Black-Mesh culling tests passed\n";
    return EXIT_SUCCESS;
}
