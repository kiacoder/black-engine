#include "black_mesh_clusters.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <unordered_set>

int main() {
    int failures = 0;
    auto check = [&](bool value, const char* message) {
        if (!value) { std::cerr << "FAIL: " << message << '\n'; ++failures; }
    };

    black::MeshData grid;
    constexpr std::uint32_t side = 48;
    for (std::uint32_t y=0; y<=side; ++y)
        for (std::uint32_t x=0; x<=side; ++x)
            grid.vertices.push_back({{static_cast<float>(x),static_cast<float>(y),0.0f},{1,1,1}});
    for (std::uint32_t y=0; y<side; ++y) for (std::uint32_t x=0; x<side; ++x) {
        const std::uint32_t a=y*(side+1)+x, b=a+1, c=a+side+1, d=c+1;
        grid.indices.insert(grid.indices.end(), {a,b,d,a,d,c});
    }

    black::mesh::ClusteredMesh clustered, second;
    auto result = black::mesh::BuildClusters(grid, clustered);
    check(static_cast<bool>(result), "build spatial clusters from grid");
    check(clustered.clusters.size() == (grid.indices.size()/3 + 63)/64, "cluster count obeys 64-triangle limit");
    check(clustered.sourceTriangleIds.size() == grid.indices.size()/3, "every source triangle is represented");
    check(clustered.indices.size() == grid.indices.size(), "lossless build preserves triangle index count");
    std::unordered_set<std::uint32_t> seen;
    for (const auto& cluster : clustered.clusters) {
        check(cluster.triangleCount <= 64, "cluster triangle cap");
        check(cluster.indexCount == cluster.triangleCount*3, "cluster index count");
        check(cluster.vertexCount <= 65535, "cluster local index range");
        check(cluster.bounds.geometricError == 0.0f, "lossless cluster has zero approximation error");
        check(cluster.bounds.sphereRadius >= 0.0f && std::isfinite(cluster.bounds.sphereRadius), "finite conservative sphere");
        for (std::uint32_t i=0; i<cluster.indexCount; ++i)
            check(clustered.indices[cluster.indexOffset+i] < cluster.vertexCount, "cluster-local index is in range");
        for (std::uint32_t i=0; i<cluster.triangleCount; ++i) {
            const std::uint32_t sourceTri = clustered.sourceTriangleIds[cluster.sourceTriangleOffset+i];
            check(seen.insert(sourceTri).second, "source triangle appears once");
            for (std::uint32_t corner=0; corner<3; ++corner) {
                const auto local = clustered.indices[cluster.indexOffset+i*3+corner];
                const auto& actual = clustered.vertices[cluster.vertexOffset+local];
                const auto& expected = grid.vertices[grid.indices[sourceTri*3+corner]];
                check(actual.position[0] == expected.position[0] &&
                      actual.position[1] == expected.position[1] &&
                      actual.position[2] == expected.position[2] &&
                      actual.color[0] == expected.color[0] &&
                      actual.color[1] == expected.color[1] &&
                      actual.color[2] == expected.color[2],
                      "local remap preserves source vertex order and triangle winding");
                for (int axis=0; axis<3; ++axis)
                    check(actual.position[axis] >= cluster.bounds.min[axis] &&
                          actual.position[axis] <= cluster.bounds.max[axis],
                          "cluster AABB contains every referenced vertex");
            }
        }
    }
    check(seen.size() == grid.indices.size()/3, "no source triangle omitted");

    result = black::mesh::BuildClusters(grid, second);
    check(static_cast<bool>(result) && second.sourceTriangleIds == clustered.sourceTriangleIds,
          "Morton ordering is deterministic");
    result = black::mesh::BuildClusters(grid, second, {64,false});
    check(static_cast<bool>(result) && second.sourceTriangleIds.front() == 0 &&
          second.sourceTriangleIds.back() == grid.indices.size()/3-1,
          "source-order mode preserves original triangle order");


    // Connected clustering is a deterministic alternative when spatial LOD
    // construction requires every leaf cluster to be one edge-connected patch.
    black::mesh::ClusteredMesh connected, connectedAgain;
    black::mesh::ClusterBuildOptions connectedOptions{16, true};
    auto connectedResult = black::mesh::BuildConnectedClusters(grid, connected, connectedOptions);
    check(static_cast<bool>(connectedResult), "build connected topology-aware clusters");
    check(connected.sourceTriangleIds.size() == grid.indices.size()/3,
          "connected clustering preserves every source triangle");
    check(connected.clusters.size() < grid.indices.size()/3,
          "connected clustering avoids one-triangle leaf explosion");
    connectedResult = black::mesh::BuildConnectedClusters(grid, connectedAgain, connectedOptions);
    check(static_cast<bool>(connectedResult) &&
          connected.sourceTriangleIds == connectedAgain.sourceTriangleIds,
          "connected cluster partition is deterministic");
    std::unordered_set<std::uint32_t> connectedSeen;
    for (const auto& cluster : connected.clusters) {
        check(cluster.triangleCount > 0 && cluster.triangleCount <= 16,
              "connected cluster respects its triangle budget");
        std::unordered_set<std::uint32_t> members;
        for (std::uint32_t i = 0; i < cluster.triangleCount; ++i) {
            const auto tri = connected.sourceTriangleIds[cluster.sourceTriangleOffset + i];
            check(connectedSeen.insert(tri).second, "connected source triangle appears once");
            members.insert(tri);
        }
        std::unordered_set<std::uint32_t> reached;
        std::vector<std::uint32_t> pending;
        if (!members.empty()) pending.push_back(*members.begin());
        while (!pending.empty()) {
            const auto tri = pending.back(); pending.pop_back();
            if (!reached.insert(tri).second) continue;
            const auto a = grid.indices[tri*3], b = grid.indices[tri*3+1], c = grid.indices[tri*3+2];
            for (const auto other : members) {
                if (reached.contains(other)) continue;
                const auto x = grid.indices[other*3], y = grid.indices[other*3+1], z = grid.indices[other*3+2];
                const auto shares = [&](std::uint32_t u, std::uint32_t v) {
                    return (u==x || u==y || u==z) && (v==x || v==y || v==z);
                };
                if (shares(a,b) || shares(b,c) || shares(c,a)) pending.push_back(other);
            }
        }
        check(reached.size() == members.size(), "every emitted connected cluster is edge-connected");
        check(cluster.bounds.geometricError == 0.0f, "connected leaves remain lossless");
    }
    check(connectedSeen.size() == grid.indices.size()/3,
          "connected clusters cover all source triangles exactly once");

    black::MeshData disconnected;
    disconnected.vertices = {
        {{0,0,0},{1,1,1}}, {{1,0,0},{1,1,1}}, {{1,1,0},{1,1,1}}, {{0,1,0},{1,1,1}},
        {{4,0,0},{1,1,1}}, {{5,0,0},{1,1,1}}, {{5,1,0},{1,1,1}}, {{4,1,0},{1,1,1}}
    };
    disconnected.indices = {0,1,2,0,2,3,4,5,6,4,6,7};
    black::mesh::ClusteredMesh disconnectedClusters;
    auto disconnectedResult = black::mesh::BuildConnectedClusters(disconnected, disconnectedClusters, {16,false});
    check(static_cast<bool>(disconnectedResult) && disconnectedClusters.clusters.size() == 2,
          "disconnected islands become separate connected clusters");

    black::MeshData nonManifold;
    nonManifold.vertices = {
        {{0,0,0},{1,1,1}}, {{1,0,0},{1,1,1}}, {{0,1,0},{1,1,1}},
        {{0,-1,0},{1,1,1}}, {{0,0,1},{1,1,1}}
    };
    nonManifold.indices = {0,1,2, 1,0,3, 0,1,4};
    const auto priorClusterCount = connected.clusters.size();
    const auto rejectedNonManifold = black::mesh::BuildConnectedClusters(nonManifold, connected, {16,false});
    check(rejectedNonManifold.error == black::mesh::ClusterBuildError::nonManifoldEdge,
          "non-manifold source edges are rejected");
    check(connected.clusters.size() == priorClusterCount,
          "connected clustering preserves prior output on failure");

    auto invalid = grid;
    invalid.indices[7] = static_cast<std::uint32_t>(invalid.vertices.size()+3);
    result = black::mesh::BuildClusters(invalid, second);
    check(result.error == black::mesh::ClusterBuildError::indexOutOfRange, "reject invalid index");
    invalid = grid;
    invalid.vertices[0].position[0] = std::numeric_limits<float>::quiet_NaN();
    result = black::mesh::BuildClusters(invalid, second);
    check(result.error == black::mesh::ClusterBuildError::nonFinitePosition, "reject non-finite position");
    result = black::mesh::BuildClusters(grid, second, {127});
    check(result.error == black::mesh::ClusterBuildError::invalidOptions, "reject oversized cluster limit");

    std::cout << (failures ? "Black-Mesh cluster tests FAILED\n" : "Black-Mesh cluster tests passed\n");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
