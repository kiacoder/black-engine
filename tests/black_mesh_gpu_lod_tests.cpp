#include "black_mesh_gpu_lod.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <vector>

namespace {
int failures = 0;
void Check(bool value, const char* message) {
    if (!value) { std::cerr << "FAIL: " << message << '\n'; ++failures; }
}

black::MeshData MakeGrid(std::uint32_t width, std::uint32_t height) {
    black::MeshData mesh;
    for (std::uint32_t y = 0; y <= height; ++y) {
        for (std::uint32_t x = 0; x <= width; ++x) {
            mesh.vertices.push_back({{static_cast<float>(x), static_cast<float>(y), 0.0f},
                                     {0.2f, 0.6f, 0.9f}});
        }
    }
    const std::uint32_t stride = width + 1;
    for (std::uint32_t y = 0; y < height; ++y) {
        for (std::uint32_t x = 0; x < width; ++x) {
            const std::uint32_t a = y * stride + x;
            const std::uint32_t b = a + 1;
            const std::uint32_t c = a + stride;
            const std::uint32_t d = c + 1;
            mesh.indices.insert(mesh.indices.end(), {a, b, d, a, d, c});
        }
    }
    mesh.normals.resize(mesh.vertices.size(), {0.0f,0.0f,1.0f});
    mesh.tangents.resize(mesh.vertices.size(), {1.0f,0.0f,0.0f,1.0f});
    mesh.texcoords0.resize(mesh.vertices.size());
    mesh.jointIndices.resize(mesh.vertices.size(), {2u,7u,0u,0u});
    mesh.jointWeights.resize(mesh.vertices.size(), {0.75f,0.25f,0.0f,0.0f});
    for(std::uint32_t y=0;y<=height;++y)
        for(std::uint32_t x=0;x<=width;++x) {
            const auto i=y*stride+x;
            mesh.texcoords0[i]={
                static_cast<float>(x)/static_cast<float>(width),
                static_cast<float>(y)/static_cast<float>(height)};
        }
    mesh.triangleMaterialIds.resize(mesh.indices.size()/3, 5u);
    return mesh;
}

bool Contains(const black::mesh::ClusterBounds& outer,
              const black::mesh::ClusterBounds& inner) {
    constexpr float epsilon = 1.0e-4f;
    for (int axis = 0; axis < 3; ++axis) {
        if (outer.min[axis] > inner.min[axis] + epsilon ||
            outer.max[axis] < inner.max[axis] - epsilon) return false;
    }
    return true;
}
}

int main() {
    using namespace black::mesh;
    const black::MeshData source = MakeGrid(16, 8);
    RecursiveSpatialLodOptions options;
    options.maximumLevels = 2;
    options.minimumTriangles = 8;
    options.mergedClustering.maxTrianglesPerCluster = 16;
    options.spatial.maximumTrianglesPerGroup = 32;
    options.spatial.targetTriangleRatio = 0.6;
    options.spatial.parent.parentClustering.maxTrianglesPerCluster = 16;
    options.spatial.parent.geometricError.subdivisionDepth = 2;

    RecursiveSpatialLodHierarchy recursive;
    const auto built = BuildRecursiveSpatialLodHierarchy(source, recursive, options);
    Check(static_cast<bool>(built), "recursive source and parent LOD hierarchy builds");
    if (!built) return 1;
    Check(recursive.baseGeometry.normals.size()==recursive.baseGeometry.vertices.size() &&
          recursive.baseGeometry.tangents.size()==recursive.baseGeometry.vertices.size() &&
          recursive.baseGeometry.texcoords0.size()==recursive.baseGeometry.vertices.size() &&
          recursive.baseGeometry.jointIndices.size()==recursive.baseGeometry.vertices.size() &&
          recursive.baseGeometry.jointWeights.size()==recursive.baseGeometry.vertices.size() &&
          recursive.baseGeometry.triangleMaterialIds.size()==
              recursive.baseGeometry.sourceTriangleIds.size(),
          "recursive base geometry preserves all optional attribute streams");
    for(const auto& level:recursive.levels)
        for(const auto& group:level.groups) {
            const auto& parent=group.representation.parentMesh;
            Check(parent.normals.size()==parent.vertices.size() &&
                  parent.tangents.size()==parent.vertices.size() &&
                  parent.texcoords0.size()==parent.vertices.size() &&
                  parent.jointIndices.size()==parent.vertices.size() &&
                  parent.jointWeights.size()==parent.vertices.size() &&
                  parent.triangleMaterialIds.size()==parent.indices.size()/3,
                  "recursive parent representation preserves aligned attributes");
            for(const auto material:parent.triangleMaterialIds)
                Check(material==5u,"recursive parent representation preserves material identity");
        }
    std::vector<RecursiveSpatialLodGroupLink> links;
    const auto linked = BuildRecursiveSpatialLodGroupLinks(recursive, links);
    Check(static_cast<bool>(linked), "recursive parent/child links build");
    if (!linked) return 1;

    GpuLodHierarchy gpu;
    const auto result = BuildGpuLodHierarchy(recursive, links, gpu);
    if (!result) {
        std::cerr << "BUILD ERROR: " << GpuLodHierarchyErrorMessage(result.error)
                  << " level=" << result.offendingLevel
                  << " group=" << result.offendingGroup << '\n';
    }
    Check(static_cast<bool>(result), "persistent GPU LOD cluster atlas builds");
    if (!result) return 1;
    Check(ValidateGpuLodHierarchy(gpu), "GPU LOD hierarchy validator accepts generated tree");
    // Until the GPU atlas streams are migrated, even a structurally valid
    // secondary sidecar must not disappear during atlas assembly/validation.
    {
        auto extended=recursive;
        auto& g=extended.baseGeometry;
        for(auto& w:g.jointWeights) for(auto& value:w) value*=.5f;
        g.jointIndices1.assign(g.vertices.size(),{8,9,10,11});
        g.jointWeights1.assign(g.vertices.size(),{.125f,.125f,.125f,.125f});
        GpuLodHierarchy untouched=gpu;
        Check(!BuildGpuLodHierarchy(extended,links,untouched)&&
              untouched.geometry.indices==gpu.geometry.indices&&
              untouched.geometry.jointIndices1.empty(),
              "GPU atlas refuses secondary streams rather than dropping them");
        auto injected=gpu;
        injected.geometry.jointIndices1.assign(injected.geometry.vertices.size(),{8,9,10,11});
        injected.geometry.jointWeights1.assign(injected.geometry.vertices.size(),{0,0,0,0});
        Check(!ValidateGpuLodHierarchy(injected),"GPU atlas validator rejects unsupported secondary sidecars");
    }
    Check(gpu.baseClusterCount == recursive.baseGeometry.clusters.size(),
          "base cluster range remains first and contiguous");
    Check(gpu.geometry.clusters.size() > gpu.baseClusterCount,
          "atlas includes simplified parent clusters in addition to source clusters");
    Check(gpu.geometry.normals.size()==gpu.geometry.vertices.size() &&
          gpu.geometry.tangents.size()==gpu.geometry.vertices.size() &&
          gpu.geometry.texcoords0.size()==gpu.geometry.vertices.size() &&
          gpu.geometry.jointIndices.size()==gpu.geometry.vertices.size() &&
          gpu.geometry.jointWeights.size()==gpu.geometry.vertices.size() &&
          gpu.geometry.triangleMaterialIds.size()==gpu.geometry.sourceTriangleIds.size(),
          "combined GPU LOD atlas preserves all optional attribute streams");
    for(const auto material:gpu.geometry.triangleMaterialIds)
        Check(material==5u,"GPU LOD atlas preserves material identity across base and parent clusters");
    Check(gpu.nodes.size() == recursive.levels[0].groups.size() +
                              recursive.levels[1].groups.size(),
          "one GPU node exists for every spatial parent group");
    Check(gpu.rootNodes.size() == recursive.levels.back().groups.size(),
          "all top-level spatial groups are exposed as roots");

    std::vector<std::uint32_t> baseCoverage(gpu.baseClusterCount, 0u);
    std::vector<std::uint32_t> parentCoverage(gpu.geometry.clusters.size(), 0u);
    for (const auto& node : gpu.nodes) {
        Check(!node.children.empty(), "every parent node has finer children");
        Check(!node.coarseClusterIds.empty(), "every parent node has a renderable coarse representation");
        Check(node.cumulativeGeometricError + 1.0e-9 >= node.localGeometricError,
              "cumulative error includes local simplification error");
        for (const auto cluster : node.coarseClusterIds) {
            Check(cluster >= gpu.baseClusterCount && cluster < gpu.geometry.clusters.size(),
                  "coarse representation points into appended parent cluster range");
            if (cluster < parentCoverage.size()) ++parentCoverage[cluster];
            if (cluster < gpu.geometry.clusters.size())
                Check(Contains(node.bounds, gpu.geometry.clusters[cluster].bounds),
                      "parent node bounds enclose its coarse clusters");
        }
        for (const auto& child : node.children) {
            if (child.kind == HierarchyChildKind::cluster) {
                Check(child.index < gpu.baseClusterCount,
                      "level-one node children reference only lossless base clusters");
                if (child.index < baseCoverage.size()) ++baseCoverage[child.index];
                if (child.index < gpu.geometry.clusters.size())
                    Check(Contains(node.bounds, gpu.geometry.clusters[child.index].bounds),
                          "parent node bounds enclose its base-cluster children");
            } else {
                Check(child.index < gpu.nodes.size(), "coarser node references a valid finer node");
                if (child.index < gpu.nodes.size()) {
                    Check(gpu.nodes[child.index].level + 1 == node.level,
                          "parent and child nodes are adjacent LOD levels");
                    Check(Contains(node.bounds, gpu.nodes[child.index].bounds),
                          "coarse node bounds enclose every finer child node");
                    Check(node.cumulativeGeometricError + 1.0e-9 >=
                              gpu.nodes[child.index].cumulativeGeometricError,
                          "coarse cumulative error never drops below child error");
                }
            }
        }
    }
    for (const auto count : baseCoverage)
        Check(count == 1u, "each lossless base cluster belongs to exactly one finest parent");
    for (std::size_t cluster = gpu.baseClusterCount; cluster < parentCoverage.size(); ++cluster)
        Check(parentCoverage[cluster] == 1u,
              "every simplified parent cluster is owned by exactly one LOD node");

    // Frontier-capacity invariant: if every active node descends, the number
    // of emitted node children is exactly the size of the next finer level.
    // This is what makes the renderer's per-level frontier allocations exact
    // rather than heuristic.
    std::uint32_t maximumLevel = 0;
    for (const auto& node : gpu.nodes) maximumLevel = (std::max)(maximumLevel, node.level);
    std::vector<std::uint32_t> nodesPerLevel(maximumLevel + 1u, 0u);
    std::vector<std::uint32_t> nodeChildrenPerLevel(maximumLevel + 1u, 0u);
    std::uint32_t finestBaseChildren = 0;
    for (const auto& node : gpu.nodes) {
        ++nodesPerLevel[node.level];
        for (const auto& child : node.children) {
            if (child.kind == HierarchyChildKind::node)
                ++nodeChildrenPerLevel[node.level];
            else if (child.kind == HierarchyChildKind::cluster)
                ++finestBaseChildren;
        }
    }
    Check(finestBaseChildren == gpu.baseClusterCount,
          "full finest-level descent emits exactly the base-cluster capacity");
    for (std::uint32_t level = 2; level <= maximumLevel; ++level)
        Check(nodeChildrenPerLevel[level] == nodesPerLevel[level - 1u],
              "full node descent exactly fits the next-frontier capacity");

    for (const auto root : gpu.rootNodes) {
        Check(root < gpu.nodes.size(), "root node index is valid");
        if (root < gpu.nodes.size())
            Check(gpu.nodes[root].level == recursive.levels.back().level,
                  "root nodes use the coarsest built LOD level");
    }

    // Adversarial validator coverage: malformed GPU records must fail closed
    // before any renderer/upload path can consume them.
    {
        auto malformed = gpu;
        malformed.rootNodes.front() = UINT32_MAX;
        Check(!ValidateGpuLodHierarchy(malformed),
              "out-of-range GPU LOD root is rejected");
    }
    {
        auto malformed = gpu;
        malformed.rootNodes.push_back(malformed.rootNodes.front());
        Check(!ValidateGpuLodHierarchy(malformed),
              "duplicate GPU LOD root is rejected");
    }
    {
        auto malformed = gpu;
        malformed.nodes.front().coarseClusterIds.front() = 0u;
        Check(!ValidateGpuLodHierarchy(malformed),
              "coarse node cannot reference the lossless base-cluster range");
    }
    {
        auto malformed = gpu;
        bool corrupted = false;
        for (auto& node : malformed.nodes) {
            if (node.level != 1) continue;
            for (auto& child : node.children) {
                if (child.kind != HierarchyChildKind::cluster) continue;
                child.index = malformed.baseClusterCount;
                corrupted = true;
                break;
            }
            if (corrupted) break;
        }
        Check(corrupted && !ValidateGpuLodHierarchy(malformed),
              "out-of-range finest-level base-cluster child is rejected");
    }
    {
        auto malformed = gpu;
        bool corrupted = false;
        for (std::uint32_t nodeIndex = 0; nodeIndex < malformed.nodes.size(); ++nodeIndex) {
            auto& node = malformed.nodes[nodeIndex];
            if (node.level <= 1) continue;
            for (auto& child : node.children) {
                if (child.kind != HierarchyChildKind::node) continue;
                child.index = nodeIndex;
                corrupted = true;
                break;
            }
            if (corrupted) break;
        }
        Check(corrupted && !ValidateGpuLodHierarchy(malformed),
              "self-referential GPU LOD node child is rejected");
    }

    GpuLodHierarchy deterministic;
    const auto rebuilt = BuildGpuLodHierarchy(recursive, links, deterministic);
    Check(static_cast<bool>(rebuilt), "deterministic GPU LOD atlas rebuild succeeds");
    Check(deterministic.geometry.vertices.size() == gpu.geometry.vertices.size() &&
          deterministic.geometry.indices.size() == gpu.geometry.indices.size() &&
          deterministic.geometry.clusters.size() == gpu.geometry.clusters.size() &&
          deterministic.nodes.size() == gpu.nodes.size(),
          "deterministic rebuild preserves atlas and hierarchy sizes");
    if (deterministic.nodes.size() == gpu.nodes.size()) {
        for (std::size_t i = 0; i < gpu.nodes.size(); ++i) {
            Check(deterministic.nodes[i].level == gpu.nodes[i].level &&
                  deterministic.nodes[i].children.size() == gpu.nodes[i].children.size() &&
                  deterministic.nodes[i].coarseClusterIds == gpu.nodes[i].coarseClusterIds &&
                  deterministic.nodes[i].cumulativeGeometricError ==
                      gpu.nodes[i].cumulativeGeometricError,
                  "deterministic rebuild preserves node topology and errors");
        }
    }

    auto invalidLinks = links;
    if (!invalidLinks.empty()) invalidLinks.front().parentGroupId = UINT32_MAX;
    const auto preservedNodeCount = gpu.nodes.size();
    const auto preservedClusterCount = gpu.geometry.clusters.size();
    const auto rejected = BuildGpuLodHierarchy(recursive, invalidLinks, gpu);
    Check(!rejected, "invalid parent link is rejected");
    Check(gpu.nodes.size() == preservedNodeCount &&
          gpu.geometry.clusters.size() == preservedClusterCount,
          "failed rebuild leaves the previous GPU LOD hierarchy untouched");

    auto incomplete = recursive;
    incomplete.levels[0].groups[0].representation.childClusterIds[0] =
        incomplete.levels[0].groups[1].representation.childClusterIds[0];
    GpuLodHierarchy rejectedCoverage;
    const auto coverageResult = BuildGpuLodHierarchy(incomplete, links, rejectedCoverage);
    Check(!coverageResult && coverageResult.error == GpuLodHierarchyError::invalidGroupCoverage,
          "duplicate base-cluster ownership is rejected before publication");

    auto invalidBaseTriangles = recursive;
    invalidBaseTriangles.baseGeometry.sourceTriangleIds[0] =
        invalidBaseTriangles.baseGeometry.sourceTriangleIds[1];
    GpuLodHierarchy rejectedTriangles;
    const auto triangleCoverageResult = BuildGpuLodHierarchy(
        invalidBaseTriangles, links, rejectedTriangles);
    Check(!triangleCoverageResult &&
          triangleCoverageResult.error == GpuLodHierarchyError::invalidGroupCoverage,
          "duplicate source-triangle ownership in the base atlas is rejected");

    if (failures) {
        std::cerr << failures << " GPU LOD hierarchy checks failed\n";
        return 1;
    }
    std::cout << "GPU LOD hierarchy: nodes=" << gpu.nodes.size()
              << " roots=" << gpu.rootNodes.size()
              << " baseClusters=" << gpu.baseClusterCount
              << " totalClusters=" << gpu.geometry.clusters.size()
              << " parentClusters=" << (gpu.geometry.clusters.size() - gpu.baseClusterCount)
              << " links=" << links.size() << '\n';
    std::cout << "All GPU LOD hierarchy checks passed\n";
    return 0;
}
