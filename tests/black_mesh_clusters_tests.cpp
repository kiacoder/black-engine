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
