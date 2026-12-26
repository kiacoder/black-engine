#include "black_mesh_recursive_spatial_lod.h"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <numeric>
#include <set>

namespace black::mesh {
namespace {
using VertexKey = std::array<std::uint32_t, 3>;

VertexKey MakeVertexKey(const MeshVertex& vertex) {
    VertexKey key{};
    for (int i = 0; i < 3; ++i) key[i] = std::bit_cast<std::uint32_t>(vertex.position[i]);
    return key;
}

bool ValidClusterCoverage(const MeshData& source,const ClusteredMesh& geometry,
                          std::uint32_t triangleCount,bool extended) {
    if ((extended ? !ValidateClusterSkinningAgainstMesh(source,geometry) :
          geometry.RequiresExtendedSkinning() || !source.jointIndices1.empty()) || geometry.clusters.empty() ||
        geometry.sourceTriangleIds.size() != triangleCount) return false;
    std::vector<std::uint32_t> ownership(triangleCount, 0);
    for (const auto& cluster : geometry.clusters) {
        if (cluster.triangleCount == 0 || cluster.indexCount != cluster.triangleCount * 3ull ||
            cluster.vertexCount == 0 || cluster.vertexOffset > geometry.vertices.size() ||
            cluster.vertexCount > geometry.vertices.size() - cluster.vertexOffset ||
            cluster.indexOffset > geometry.indices.size() ||
            cluster.indexCount > geometry.indices.size() - cluster.indexOffset ||
            cluster.sourceTriangleOffset > geometry.sourceTriangleIds.size() ||
            cluster.triangleCount > geometry.sourceTriangleIds.size() - cluster.sourceTriangleOffset) return false;
        for (std::uint32_t i=0;i<cluster.indexCount;++i)
            if (geometry.indices[cluster.indexOffset+i] >= cluster.vertexCount) return false;
        for (std::uint32_t i=0;i<cluster.triangleCount;++i) {
            const auto triangle=geometry.sourceTriangleIds[cluster.sourceTriangleOffset+i];
            if (triangle >= triangleCount || ++ownership[triangle] != 1) return false;
        }
    }
    return std::all_of(ownership.begin(),ownership.end(),[](std::uint32_t count){return count==1;});
}

bool ValidMesh(const MeshData& mesh) {
    if (mesh.vertices.empty() || mesh.indices.empty() || mesh.indices.size() % 3 != 0 ||
        !ValidateMeshAttributeStreams(mesh))
        return false;
    for (const auto& vertex : mesh.vertices)
        for (int i = 0; i < 3; ++i)
            if (!std::isfinite(vertex.position[i]) || !std::isfinite(vertex.color[i])) return false;
    for (auto index : mesh.indices) if (index >= mesh.vertices.size()) return false;
    return true;
}

bool SameVertexAttributes(const MeshData& a,std::uint32_t ia,
                          const MeshData& b,std::uint32_t ib) {
    for(int c=0;c<3;++c)
        if(a.vertices[ia].color[c]!=b.vertices[ib].color[c]) return false;
    if(a.normals.empty()!=b.normals.empty() ||
       a.tangents.empty()!=b.tangents.empty() ||
       a.texcoords0.empty()!=b.texcoords0.empty()) return false;
    if(!a.normals.empty() && a.normals[ia]!=b.normals[ib]) return false;
    if(!a.tangents.empty() && a.tangents[ia]!=b.tangents[ib]) return false;
    if(!a.texcoords0.empty() && a.texcoords0[ia]!=b.texcoords0[ib]) return false;
    if(!a.jointIndices.empty() &&
       (a.jointIndices[ia]!=b.jointIndices[ib] ||
        a.jointWeights[ia]!=b.jointWeights[ib])) return false;
    if(!a.jointIndices1.empty() &&
       (a.jointIndices1[ia]!=b.jointIndices1[ib] ||
        a.jointWeights1[ia]!=b.jointWeights1[ib])) return false;
    return true;
}

bool SameAttributeLayout(const MeshData& a,const MeshData& b) {
    return a.normals.empty()==b.normals.empty() &&
           a.tangents.empty()==b.tangents.empty() &&
           a.texcoords0.empty()==b.texcoords0.empty() &&
           a.jointIndices.empty()==b.jointIndices.empty() &&
           a.jointWeights.empty()==b.jointWeights.empty() &&
           a.jointIndices1.empty()==b.jointIndices1.empty() &&
           a.jointWeights1.empty()==b.jointWeights1.empty() &&
           a.jointInverseTransposeNormals==b.jointInverseTransposeNormals &&
           a.dualQuaternionSkinning==b.dualQuaternionSkinning &&
           a.triangleMaterialIds.empty()==b.triangleMaterialIds.empty();
}

bool BuildBaseGroupMesh(
    const ClusteredMesh& baseGeometry,
    const std::vector<std::uint32_t>& childClusterIds,
    MeshData& output) {
    if (childClusterIds.empty()) return false;
    if ((!baseGeometry.normals.empty() &&
         baseGeometry.normals.size()!=baseGeometry.vertices.size()) ||
        (!baseGeometry.tangents.empty() &&
         baseGeometry.tangents.size()!=baseGeometry.vertices.size()) ||
        (!baseGeometry.texcoords0.empty() &&
         baseGeometry.texcoords0.size()!=baseGeometry.vertices.size()) ||
        (!baseGeometry.jointIndices.empty() &&
         baseGeometry.jointIndices.size()!=baseGeometry.vertices.size()) ||
        (!baseGeometry.jointWeights.empty() &&
         baseGeometry.jointWeights.size()!=baseGeometry.vertices.size()) ||
        (baseGeometry.jointIndices.empty()!=baseGeometry.jointWeights.empty()) ||
        (!baseGeometry.jointIndices1.empty() &&
         baseGeometry.jointIndices1.size()!=baseGeometry.vertices.size()) ||
        (!baseGeometry.jointWeights1.empty() &&
         baseGeometry.jointWeights1.size()!=baseGeometry.vertices.size()) ||
        (baseGeometry.jointIndices1.empty()!=baseGeometry.jointWeights1.empty()) ||
        (!baseGeometry.triangleMaterialIds.empty() &&
         baseGeometry.triangleMaterialIds.size()!=baseGeometry.sourceTriangleIds.size()))
        return false;
    MeshData candidate;
    candidate.jointInverseTransposeNormals=baseGeometry.jointInverseTransposeNormals;
    candidate.dualQuaternionSkinning=baseGeometry.dualQuaternionSkinning;
    std::uint64_t vertexCount = 0, indexCount = 0;
    for (const auto clusterId : childClusterIds) {
        if (clusterId >= baseGeometry.clusters.size()) return false;
        const auto& cluster = baseGeometry.clusters[clusterId];
        if (cluster.vertexCount == 0 || cluster.indexCount == 0 ||
            cluster.vertexOffset > baseGeometry.vertices.size() ||
            cluster.vertexCount > baseGeometry.vertices.size() - cluster.vertexOffset ||
            cluster.indexOffset > baseGeometry.indices.size() ||
            cluster.indexCount > baseGeometry.indices.size() - cluster.indexOffset) return false;
        vertexCount += cluster.vertexCount;
        indexCount += cluster.indexCount;
        if (vertexCount > UINT32_MAX || indexCount > UINT32_MAX) return false;
    }
    candidate.vertices.reserve(static_cast<std::size_t>(vertexCount));
    candidate.indices.reserve(static_cast<std::size_t>(indexCount));
    for (const auto clusterId : childClusterIds) {
        const auto& cluster = baseGeometry.clusters[clusterId];
        const auto baseVertex = static_cast<std::uint32_t>(candidate.vertices.size());
        candidate.vertices.insert(candidate.vertices.end(),
            baseGeometry.vertices.begin() + cluster.vertexOffset,
            baseGeometry.vertices.begin() + cluster.vertexOffset + cluster.vertexCount);
        if(!baseGeometry.normals.empty())
            candidate.normals.insert(candidate.normals.end(),
                baseGeometry.normals.begin()+cluster.vertexOffset,
                baseGeometry.normals.begin()+cluster.vertexOffset+cluster.vertexCount);
        if(!baseGeometry.tangents.empty())
            candidate.tangents.insert(candidate.tangents.end(),
                baseGeometry.tangents.begin()+cluster.vertexOffset,
                baseGeometry.tangents.begin()+cluster.vertexOffset+cluster.vertexCount);
        if(!baseGeometry.texcoords0.empty())
            candidate.texcoords0.insert(candidate.texcoords0.end(),
                baseGeometry.texcoords0.begin()+cluster.vertexOffset,
                baseGeometry.texcoords0.begin()+cluster.vertexOffset+cluster.vertexCount);
        if(!baseGeometry.jointIndices.empty()) {
            candidate.jointIndices.insert(candidate.jointIndices.end(),
                baseGeometry.jointIndices.begin()+cluster.vertexOffset,
                baseGeometry.jointIndices.begin()+cluster.vertexOffset+cluster.vertexCount);
            candidate.jointWeights.insert(candidate.jointWeights.end(),
                baseGeometry.jointWeights.begin()+cluster.vertexOffset,
                baseGeometry.jointWeights.begin()+cluster.vertexOffset+cluster.vertexCount);
        }
        if(!baseGeometry.jointIndices1.empty()) {
            candidate.jointIndices1.insert(candidate.jointIndices1.end(),
                baseGeometry.jointIndices1.begin()+cluster.vertexOffset,
                baseGeometry.jointIndices1.begin()+cluster.vertexOffset+cluster.vertexCount);
            candidate.jointWeights1.insert(candidate.jointWeights1.end(),
                baseGeometry.jointWeights1.begin()+cluster.vertexOffset,
                baseGeometry.jointWeights1.begin()+cluster.vertexOffset+cluster.vertexCount);
        }
        if(!baseGeometry.triangleMaterialIds.empty())
            candidate.triangleMaterialIds.insert(candidate.triangleMaterialIds.end(),
                baseGeometry.triangleMaterialIds.begin()+cluster.sourceTriangleOffset,
                baseGeometry.triangleMaterialIds.begin()+cluster.sourceTriangleOffset+
                    cluster.triangleCount);
        for (std::uint32_t i = 0; i < cluster.indexCount; ++i) {
            const auto local = baseGeometry.indices[cluster.indexOffset + i];
            if (local >= cluster.vertexCount) return false;
            candidate.indices.push_back(baseVertex + local);
        }
    }
    if (!ValidMesh(candidate)) return false;
    output = std::move(candidate);
    return true;
}
bool BuildBaseTriangleNeighbors(
    const MeshData& source,
    std::vector<std::array<std::uint32_t, 3>>& output) {
    const auto triangleCount = static_cast<std::uint32_t>(source.indices.size() / 3);
    const auto invalid = std::numeric_limits<std::uint32_t>::max();
    std::vector<std::array<std::uint32_t, 3>> candidate(
        triangleCount, std::array<std::uint32_t, 3>{invalid, invalid, invalid});
    struct EdgeUse { std::uint32_t triangle, edge; };
    std::map<std::uint64_t, std::vector<EdgeUse>> uses;
    const auto key = [](std::uint32_t a, std::uint32_t b) {
        if (a > b) std::swap(a, b);
        return (static_cast<std::uint64_t>(a) << 32) | b;
    };
    for (std::uint32_t triangle = 0; triangle < triangleCount; ++triangle) {
        const auto base = static_cast<std::size_t>(triangle) * 3;
        const std::uint32_t vertices[3] = {
            source.indices[base], source.indices[base + 1], source.indices[base + 2]};
        if (vertices[0] == vertices[1] || vertices[1] == vertices[2] ||
            vertices[2] == vertices[0]) return false;
        for (std::uint32_t edge = 0; edge < 3; ++edge)
            uses[key(vertices[edge], vertices[(edge + 1) % 3])].push_back({triangle, edge});
    }
    for (const auto& entry : uses) {
        const auto& edgeUses = entry.second;
        if (edgeUses.size() > 2 ||
            (edgeUses.size() == 2 && edgeUses[0].triangle == edgeUses[1].triangle))
            return false;
        if (edgeUses.size() == 2) {
            const auto a = edgeUses[0], b = edgeUses[1];
            candidate[a.triangle][a.edge] = b.triangle;
            candidate[b.triangle][b.edge] = a.triangle;
        }
    }
    output = std::move(candidate);
    return true;
}

bool MergeGroups(const std::vector<SpatialParentGroup>& groups, MeshData& merged,
                 std::vector<std::vector<std::uint32_t>>& ancestry) {
    MeshData candidate;
    std::vector<std::vector<std::uint32_t>> candidateAncestry;
    std::multimap<VertexKey, std::uint32_t> welded;
    for (const auto& group : groups) {
        const auto& mesh = group.representation.parentMesh;
        const auto& triangleAncestry = group.representation.parentTriangleSourceIds;
        if (!ValidMesh(mesh) || triangleAncestry.size() != mesh.indices.size() / 3)
            return false;
        if(!candidate.vertices.empty() && !SameAttributeLayout(candidate,mesh))
            return false;
        if(candidate.vertices.empty()) {
            candidate.jointInverseTransposeNormals=mesh.jointInverseTransposeNormals;
            candidate.dualQuaternionSkinning=mesh.dualQuaternionSkinning;
        }
        std::vector<std::uint32_t> remap(mesh.vertices.size());
        for (std::uint32_t i = 0; i < mesh.vertices.size(); ++i) {
            const auto key = MakeVertexKey(mesh.vertices[i]);
            const auto range = welded.equal_range(key);
            auto matching = range.second;
            for(auto it=range.first;it!=range.second;++it) {
                if(SameVertexAttributes(candidate,it->second,mesh,i)) {
                    matching=it;
                    break;
                }
            }
            if (matching != range.second) {
                remap[i] = matching->second;
            } else {
                const auto index = static_cast<std::uint32_t>(candidate.vertices.size());
                candidate.vertices.push_back(mesh.vertices[i]);
                if(!mesh.normals.empty()) candidate.normals.push_back(mesh.normals[i]);
                if(!mesh.tangents.empty()) candidate.tangents.push_back(mesh.tangents[i]);
                if(!mesh.texcoords0.empty()) candidate.texcoords0.push_back(mesh.texcoords0[i]);
                if(!mesh.jointIndices.empty()) {
                    candidate.jointIndices.push_back(mesh.jointIndices[i]);
                    candidate.jointWeights.push_back(mesh.jointWeights[i]);
                }
                if(!mesh.jointIndices1.empty()) {
                    candidate.jointIndices1.push_back(mesh.jointIndices1[i]);
                    candidate.jointWeights1.push_back(mesh.jointWeights1[i]);
                }
                welded.emplace(key, index);
                remap[i] = index;
            }
        }
        for (std::size_t triangle = 0; triangle < mesh.indices.size() / 3; ++triangle) {
            const auto a = remap[mesh.indices[triangle * 3]];
            const auto b = remap[mesh.indices[triangle * 3 + 1]];
            const auto c = remap[mesh.indices[triangle * 3 + 2]];
            if (a == b || b == c || c == a) return false;
            candidate.indices.insert(candidate.indices.end(), {a, b, c});
            if(!mesh.triangleMaterialIds.empty())
                candidate.triangleMaterialIds.push_back(mesh.triangleMaterialIds[triangle]);
            const auto& ids = triangleAncestry[triangle];
            if (ids.empty() || !std::is_sorted(ids.begin(), ids.end()) ||
                std::adjacent_find(ids.begin(), ids.end()) != ids.end()) return false;
            candidateAncestry.push_back(ids);
        }
    }
    if (!ValidMesh(candidate) || candidateAncestry.size() != candidate.indices.size() / 3)
        return false;
    merged = std::move(candidate);
    ancestry = std::move(candidateAncestry);
    return true;
}

bool ValidAncestry(const std::vector<std::vector<std::uint32_t>>& ancestry,
                   std::uint32_t sourceTriangles) {
    if (ancestry.empty()) return false;
    std::vector<std::uint32_t> ownership(sourceTriangles, 0);
    for (const auto& ids : ancestry) {
        if (ids.empty() || !std::is_sorted(ids.begin(), ids.end()) ||
            std::adjacent_find(ids.begin(), ids.end()) != ids.end()) return false;
        for (auto id : ids) {
            if (id >= sourceTriangles || ownership[id] == UINT32_MAX) return false;
            ++ownership[id];
        }
    }
    return std::all_of(ownership.begin(), ownership.end(), [](std::uint32_t count) { return count == 1; });
}

bool ValidManifoldEdges(const MeshData& mesh) {
    std::map<std::uint64_t, std::uint32_t> counts;
    const auto edgeKey=[](std::uint32_t a,std::uint32_t b) {
        if(a>b) std::swap(a,b);
        return (static_cast<std::uint64_t>(a)<<32)|b;
    };
    for(std::size_t i=0;i<mesh.indices.size();i+=3) {
        const auto a=mesh.indices[i],b=mesh.indices[i+1],c=mesh.indices[i+2];
        if(a==b || b==c || c==a) return false;
        if(++counts[edgeKey(a,b)]>2 || ++counts[edgeKey(b,c)]>2 || ++counts[edgeKey(c,a)]>2) return false;
    }
    return true;
}
} // namespace

bool ValidateRecursiveSpatialLodHierarchy(
    const MeshData& source, const RecursiveSpatialLodHierarchy& hierarchy) {
    const bool extended=hierarchy.baseGeometry.RequiresExtendedSkinning() ||
        !source.jointIndices1.empty();
    if (!ValidMesh(source) || source.indices.size() / 3 > UINT32_MAX ||
        hierarchy.baseTriangleCount != source.indices.size() / 3 ||
        hierarchy.levels.empty() || hierarchy.levels.size() > 8 ||
        hierarchy.baseTriangleNeighbors.size() != hierarchy.baseTriangleCount ||
        !ValidClusterCoverage(source,hierarchy.baseGeometry,hierarchy.baseTriangleCount,extended)) return false;
    std::vector<std::array<std::uint32_t, 3>> expectedNeighbors;
    if (!BuildBaseTriangleNeighbors(source, expectedNeighbors) ||
        expectedNeighbors != hierarchy.baseTriangleNeighbors) return false;
    const auto invalidNeighbor = std::numeric_limits<std::uint32_t>::max();
    for (std::uint32_t triangle = 0; triangle < hierarchy.baseTriangleCount; ++triangle) {
        for (const auto neighbor : hierarchy.baseTriangleNeighbors[triangle]) {
            if (neighbor == invalidNeighbor) continue;
            if (neighbor >= hierarchy.baseTriangleCount ||
                std::find(hierarchy.baseTriangleNeighbors[neighbor].begin(),
                          hierarchy.baseTriangleNeighbors[neighbor].end(), triangle) ==
                    hierarchy.baseTriangleNeighbors[neighbor].end()) return false;
        }
    }
    std::uint32_t previousTriangles = hierarchy.baseTriangleCount;
    std::uint32_t previousClusterCount = static_cast<std::uint32_t>(hierarchy.baseGeometry.clusters.size());
    double previousError = 0.0;
    for (std::size_t i = 0; i < hierarchy.levels.size(); ++i) {
        const auto& level = hierarchy.levels[i];
        if (level.level != i + 1 || level.inputTriangleCount != previousTriangles ||
            level.inputClusterCount != previousClusterCount ||
            !ValidMesh(level.mergedMesh) ||
            (extended && !SameAttributeLayout(source,level.mergedMesh)) ||
            level.outputTriangleCount != level.mergedMesh.indices.size() / 3 ||
            level.outputTriangleCount >= previousTriangles ||
            !ValidClusterCoverage(level.mergedMesh,level.mergedGeometry,level.outputTriangleCount,extended) ||
            level.triangleSourceAncestry.size() != level.outputTriangleCount ||
            !ValidAncestry(level.triangleSourceAncestry, hierarchy.baseTriangleCount) ||
            !ValidManifoldEdges(level.mergedMesh) || level.groups.empty() ||
            !std::isfinite(level.cumulativeGeometricErrorUpperBoundMeshUnits) ||
            level.cumulativeGeometricErrorUpperBoundMeshUnits < previousError) return false;
        double maximumLocalError = 0.0;
        std::set<std::uint32_t> childIds;
        std::vector<std::uint32_t> sourceTriangleOwnership(previousTriangles, 0);
        std::vector<std::vector<std::uint32_t>> flattenedAncestry;
        std::size_t mergedCorner=0;
        for (const auto& group : level.groups) {
            const auto& representation = group.representation;
            if (!ValidMesh(representation.parentMesh) ||
                (extended && !SameAttributeLayout(source,representation.parentMesh)) ||
                representation.parentTriangleSourceIds.size() != representation.parentMesh.indices.size() / 3 ||
                !ValidClusterCoverage(representation.parentMesh,representation.parentGeometry,
                    static_cast<std::uint32_t>(representation.parentMesh.indices.size() / 3),extended) ||
                representation.representedSourceTriangleIds.empty() ||
                !std::is_sorted(representation.representedSourceTriangleIds.begin(),
                                representation.representedSourceTriangleIds.end()) ||
                std::adjacent_find(representation.representedSourceTriangleIds.begin(),
                                   representation.representedSourceTriangleIds.end()) !=
                                   representation.representedSourceTriangleIds.end() ||
                !std::isfinite(representation.geometricErrorUpperBound) ||
                representation.geometricErrorUpperBound < 0.0) return false;
            if(extended) {
                for(const auto parentIndex:representation.parentMesh.indices) {
                    if(mergedCorner>=level.mergedMesh.indices.size()) return false;
                    const auto mergedIndex=level.mergedMesh.indices[mergedCorner++];
                    if(MakeVertexKey(level.mergedMesh.vertices[mergedIndex])!=
                           MakeVertexKey(representation.parentMesh.vertices[parentIndex]) ||
                       !SameVertexAttributes(level.mergedMesh,mergedIndex,
                                             representation.parentMesh,parentIndex)) return false;
                }
            }
            maximumLocalError = std::max(maximumLocalError, representation.geometricErrorUpperBound);
            for (const auto sourceTriangle : representation.representedSourceTriangleIds)
                if (sourceTriangle >= previousTriangles || ++sourceTriangleOwnership[sourceTriangle] != 1) return false;
            for (const auto& ancestry : representation.parentTriangleSourceIds)
                flattenedAncestry.push_back(ancestry);
            for (auto child : representation.childClusterIds)
                if (child >= level.inputClusterCount || !childIds.insert(child).second) return false;
        }
        if ((extended && mergedCorner!=level.mergedMesh.indices.size()) ||
            childIds.size() != level.inputClusterCount ||
            !std::all_of(sourceTriangleOwnership.begin(), sourceTriangleOwnership.end(),
                         [](std::uint32_t count) { return count == 1; }) ||
            flattenedAncestry != level.triangleSourceAncestry) return false;
        const double minimumCumulative = previousError + maximumLocalError;
        if (!std::isfinite(minimumCumulative) ||
            level.cumulativeGeometricErrorUpperBoundMeshUnits < minimumCumulative) return false;
        previousError = level.cumulativeGeometricErrorUpperBoundMeshUnits;
        previousTriangles = level.outputTriangleCount;
        previousClusterCount = static_cast<std::uint32_t>(level.mergedGeometry.clusters.size());
    }
    return true;
}

RecursiveSpatialLodResult BuildRecursiveSpatialLodHierarchy(
    const MeshData& source, RecursiveSpatialLodHierarchy& output,
    const RecursiveSpatialLodOptions& options) {
    RecursiveSpatialLodResult result;
    if (options.maximumLevels == 0 || options.maximumLevels > 8 ||
        options.minimumTriangles == 0 ||
        options.spatial.maximumTrianglesPerGroup < 2 ||
        options.spatial.maximumTrianglesPerGroup > 256 ||
        options.mergedClustering.maxTrianglesPerCluster == 0 ||
        options.mergedClustering.maxTrianglesPerCluster > 126) {
        result.error = RecursiveSpatialLodError::invalidOptions;
        return result;
    }
    const bool mergeExtended=options.mergedClustering.preserveSecondarySkinning;
    const bool parentExtended=options.spatial.parent.parentClustering.preserveSecondarySkinning;
    if (mergeExtended!=parentExtended) {
        result.error=RecursiveSpatialLodError::invalidOptions;
        return result;
    }
    if (!ValidMesh(source) || source.indices.size() / 3 > UINT32_MAX ||
        (!mergeExtended && !source.jointIndices1.empty())) {
        result.error = RecursiveSpatialLodError::invalidBaseMesh;
        return result;
    }

    const bool profile = std::getenv("BLACK_MESH_PROFILE") != nullptr;
    auto profileStart = std::chrono::steady_clock::now();
    const auto reportProfile = [&](const char* stage) {
        if (profile) {
            const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - profileStart).count();
            std::cerr << "BLACK_MESH_PROFILE " << stage << " " << elapsed << " ms\n";
        }
        profileStart = std::chrono::steady_clock::now();
    };
    RecursiveSpatialLodHierarchy candidate;
    candidate.baseTriangleCount = static_cast<std::uint32_t>(source.indices.size() / 3);
    if (!BuildBaseTriangleNeighbors(source, candidate.baseTriangleNeighbors)) {
        result.error = RecursiveSpatialLodError::invalidBaseMesh;
        return result;
    }
    reportProfile("base_triangle_neighbors");
    MeshData currentMesh = source;
    ClusteredMesh currentGeometry;
    auto clusterOptions = options.mergedClustering;
    // Parent grouping reasons about edge-connected leaf regions. Morton
    // chunking can place disconnected triangles in one cluster on larger
    // meshes, which invalidates the spatial hierarchy's topology contract.
    if (!BuildConnectedClusters(currentMesh, currentGeometry, clusterOptions)) {
        result.error = RecursiveSpatialLodError::baseClusteringFailed;
        return result;
    }
    reportProfile("base_connected_clusters");
    candidate.baseGeometry = currentGeometry;
    std::vector<std::vector<std::uint32_t>> currentAncestry(candidate.baseTriangleCount);
    for (std::uint32_t i = 0; i < candidate.baseTriangleCount; ++i)
        currentAncestry[i].push_back(i);

    for (std::uint32_t levelIndex = 0; levelIndex < options.maximumLevels; ++levelIndex) {
        const auto inputTriangles = static_cast<std::uint32_t>(currentMesh.indices.size() / 3);
        if (inputTriangles <= options.minimumTriangles) break;
        std::vector<SpatialParentGroup> groups;
        auto levelSpatialOptions = options.spatial;
        // As the hierarchy coarsens, allow larger parent groups to recover
        // enough interior topology for useful simplification.
        const auto scaledBudget = static_cast<std::uint64_t>(options.spatial.maximumTrianglesPerGroup) << (levelIndex * 3);
        levelSpatialOptions.maximumTrianglesPerGroup = static_cast<std::uint32_t>(
            std::min<std::uint64_t>(256, scaledBudget));

        // Recursive parents must be unions of complete regions from the
        // immediately finer level. MergeGroups emits parent triangles in
        // deterministic group order, so carry that exact region identity into
        // the next spatial grouping pass as a must-link constraint.
        std::vector<std::uint32_t> sourceTriangleRegionIds;
        const std::vector<std::uint32_t>* sourceTriangleRegionIdsPtr = nullptr;
        if (levelIndex > 0) {
            const auto& previousLevel = candidate.levels.back();
            sourceTriangleRegionIds.reserve(inputTriangles);
            for (std::uint32_t previousGroup = 0;
                 previousGroup < previousLevel.groups.size(); ++previousGroup) {
                const auto& representation =
                    previousLevel.groups[previousGroup].representation;
                const auto triangleCount = representation.parentMesh.indices.size() / 3;
                if (representation.parentTriangleSourceIds.size() != triangleCount) {
                    result.error = RecursiveSpatialLodError::ancestryInvalid;
                    result.offendingLevel = levelIndex;
                    return result;
                }
                sourceTriangleRegionIds.insert(
                    sourceTriangleRegionIds.end(), triangleCount, previousGroup);
            }
            if (sourceTriangleRegionIds.size() != inputTriangles) {
                result.error = RecursiveSpatialLodError::ancestryInvalid;
                result.offendingLevel = levelIndex;
                return result;
            }
            sourceTriangleRegionIdsPtr = &sourceTriangleRegionIds;
        }

        const auto built = BuildSpatialParentGroups(
            currentMesh, currentGeometry, groups, levelSpatialOptions,
            &currentAncestry, sourceTriangleRegionIdsPtr);
        reportProfile(levelIndex == 0 ? "spatial_parent_groups_level_1" : "spatial_parent_groups_level_2");
        if (!built) {
            // Reaching the requested depth is optional. If the remaining
            // parent groups cannot produce any further reduction, retain the
            // already validated hierarchy and stop at its last useful level.
            if (!candidate.levels.empty() &&
                built.parentError == ParentBuildError::simplificationTargetNotReached)
                break;
            result.error = RecursiveSpatialLodError::groupBuildFailed;
            result.offendingLevel = levelIndex + 1;
            result.spatialError = built.error;
            result.parentError = built.parentError;
            result.simplificationError = built.simplificationError;
            result.failedGroupSourceTriangles = built.failedGroupSourceTriangles;
            result.failedGroupParentTriangles = built.failedGroupParentTriangles;
            return result;
        }

        RecursiveSpatialLodLevel level;
        level.level = levelIndex + 1;
        level.inputTriangleCount = inputTriangles;
        level.inputClusterCount = static_cast<std::uint32_t>(currentGeometry.clusters.size());
        level.groups = std::move(groups);
        if (!MergeGroups(level.groups, level.mergedMesh, level.triangleSourceAncestry)) {
            result.error = RecursiveSpatialLodError::mergeFailed;
            result.offendingLevel = levelIndex + 1;
            return result;
        }
        level.outputTriangleCount = static_cast<std::uint32_t>(level.mergedMesh.indices.size() / 3);
        if (level.outputTriangleCount >= inputTriangles) {
            if (!candidate.levels.empty()) break;
            result.error = RecursiveSpatialLodError::noTriangleReduction;
            result.offendingLevel = levelIndex + 1;
            return result;
        }
        if (!ValidAncestry(level.triangleSourceAncestry, candidate.baseTriangleCount)) {
            result.error = RecursiveSpatialLodError::ancestryInvalid;
            result.offendingLevel = levelIndex + 1;
            return result;
        }
        double maximumLocalError = 0.0;
        for (const auto& group : level.groups)
            maximumLocalError = std::max(maximumLocalError, group.representation.geometricErrorUpperBound);
        const double accumulatedError = candidate.levels.empty() ? maximumLocalError :
            candidate.levels.back().cumulativeGeometricErrorUpperBoundMeshUnits + maximumLocalError;
        if (!std::isfinite(accumulatedError)) {
            result.error = RecursiveSpatialLodError::ancestryInvalid;
            result.offendingLevel = levelIndex + 1;
            return result;
        }
        level.cumulativeGeometricErrorUpperBoundMeshUnits = accumulatedError == 0.0 ? 0.0 :
            std::nextafter(accumulatedError, std::numeric_limits<double>::infinity());

        // Preserve the just-built spatial regions during re-clustering. A
        // connected cluster may span a welded seam geometrically, but allowing
        // that would couple two prior regions and can make the next recursive
        // parent impossible to represent as a nested union.
        std::vector<std::uint32_t> mergedTriangleRegionIds;
        mergedTriangleRegionIds.reserve(level.outputTriangleCount);
        for (std::uint32_t groupIndex = 0; groupIndex < level.groups.size(); ++groupIndex) {
            const auto triangleCount =
                level.groups[groupIndex].representation.parentMesh.indices.size() / 3;
            mergedTriangleRegionIds.insert(
                mergedTriangleRegionIds.end(), triangleCount, groupIndex);
        }
        if (mergedTriangleRegionIds.size() != level.outputTriangleCount) {
            result.error = RecursiveSpatialLodError::ancestryInvalid;
            result.offendingLevel = levelIndex + 1;
            return result;
        }
        if (!BuildConnectedClusters(
                level.mergedMesh, level.mergedGeometry, clusterOptions,
                &mergedTriangleRegionIds)) {
            result.error = RecursiveSpatialLodError::mergeFailed;
            result.offendingLevel = levelIndex + 1;
            return result;
        }
        currentMesh = level.mergedMesh;
        currentGeometry = level.mergedGeometry;
        currentAncestry = level.triangleSourceAncestry;
        candidate.levels.push_back(std::move(level));
    }

    if (candidate.levels.empty()) {
        result.error = RecursiveSpatialLodError::noTriangleReduction;
        return result;
    }
    if (!ValidateRecursiveSpatialLodHierarchy(source, candidate)) {
        result.error = RecursiveSpatialLodError::ancestryInvalid;
        return result;
    }
    result.levelsBuilt = static_cast<std::uint32_t>(candidate.levels.size());
    output = std::move(candidate);
    return result;
}


RecursiveSpatialLodGroupLinkResult BuildRecursiveSpatialLodGroupLinks(
    const RecursiveSpatialLodHierarchy& hierarchy,
    std::vector<RecursiveSpatialLodGroupLink>& output) {
    RecursiveSpatialLodGroupLinkResult result;
    if (hierarchy.baseTriangleCount == 0 || hierarchy.levels.empty()) {
        result.error = RecursiveSpatialLodGroupLinkError::invalidHierarchy;
        return result;
    }
    const auto invalid = std::numeric_limits<std::uint32_t>::max();
    const auto buildOwners = [&](const RecursiveSpatialLodLevel& level,
                                 std::vector<std::uint32_t>& owner) -> bool {
        if (level.groups.empty()) {
            result.error = RecursiveSpatialLodGroupLinkError::invalidHierarchy;
            result.offendingLevel = level.level;
            return false;
        }
        owner.assign(hierarchy.baseTriangleCount, invalid);
        for (std::uint32_t groupIndex = 0; groupIndex < level.groups.size(); ++groupIndex) {
            const auto& group = level.groups[groupIndex];
            std::vector<std::uint32_t> sourceIds;
            for (const auto& triangleAncestry : group.representation.parentTriangleSourceIds) {
                if (triangleAncestry.empty() ||
                    !std::is_sorted(triangleAncestry.begin(), triangleAncestry.end()) ||
                    std::adjacent_find(triangleAncestry.begin(), triangleAncestry.end()) != triangleAncestry.end()) {
                    result.error = RecursiveSpatialLodGroupLinkError::invalidGroupCoverage;
                    result.offendingLevel = level.level;
                    result.offendingGroup = groupIndex;
                    return false;
                }
                sourceIds.insert(sourceIds.end(), triangleAncestry.begin(), triangleAncestry.end());
            }
            std::sort(sourceIds.begin(), sourceIds.end());
            if (group.groupId != groupIndex || sourceIds.empty() ||
                std::adjacent_find(sourceIds.begin(), sourceIds.end()) != sourceIds.end()) {
                result.error = RecursiveSpatialLodGroupLinkError::invalidGroupCoverage;
                result.offendingLevel = level.level;
                result.offendingGroup = groupIndex;
                return false;
            }
            for (const auto sourceId : sourceIds) {
                if (sourceId >= hierarchy.baseTriangleCount || owner[sourceId] != invalid) {
                    result.error = RecursiveSpatialLodGroupLinkError::invalidGroupCoverage;
                    result.offendingLevel = level.level;
                    result.offendingGroup = groupIndex;
                    return false;
                }
                owner[sourceId] = groupIndex;
            }
        }
        if (std::find(owner.begin(), owner.end(), invalid) != owner.end()) {
            result.error = RecursiveSpatialLodGroupLinkError::invalidGroupCoverage;
            result.offendingLevel = level.level;
            return false;
        }
        return true;
    };

    std::vector<std::uint32_t> childOwners;
    const auto& firstLevel = hierarchy.levels.front();
    if (firstLevel.level != 1 || !buildOwners(firstLevel, childOwners)) {
        if (result.error == RecursiveSpatialLodGroupLinkError::none)
            result.error = RecursiveSpatialLodGroupLinkError::invalidHierarchy;
        return result;
    }

    std::vector<RecursiveSpatialLodGroupLink> candidate;
    for (std::size_t childLevelIndex = 0; childLevelIndex + 1 < hierarchy.levels.size(); ++childLevelIndex) {
        const auto& childLevel = hierarchy.levels[childLevelIndex];
        const auto& parentLevel = hierarchy.levels[childLevelIndex + 1];
        if (parentLevel.level != childLevel.level + 1) {
            result.error = RecursiveSpatialLodGroupLinkError::invalidHierarchy;
            result.offendingLevel = parentLevel.level;
            return result;
        }
        std::vector<std::uint32_t> parentOwners;
        if (!buildOwners(parentLevel, parentOwners)) return result;

        std::vector<std::uint32_t> parentForChild(childLevel.groups.size(), invalid);
        std::vector<std::uint32_t> parentChildCounts(parentLevel.groups.size(), 0);
        for (std::uint32_t triangle = 0; triangle < hierarchy.baseTriangleCount; ++triangle) {
            const auto childGroup = childOwners[triangle];
            const auto parentGroup = parentOwners[triangle];
            auto& mappedParent = parentForChild[childGroup];
            if (mappedParent == invalid) mappedParent = parentGroup;
            else if (mappedParent != parentGroup) {
                result.error = RecursiveSpatialLodGroupLinkError::nonNestedGroups;
                result.offendingLevel = parentLevel.level;
                result.offendingGroup = parentGroup;
                return result;
            }
        }
        for (std::uint32_t childGroup = 0; childGroup < parentForChild.size(); ++childGroup) {
            const auto parentGroup = parentForChild[childGroup];
            if (parentGroup == invalid || parentGroup >= parentChildCounts.size()) {
                result.error = RecursiveSpatialLodGroupLinkError::invalidGroupCoverage;
                result.offendingLevel = childLevel.level;
                result.offendingGroup = childGroup;
                return result;
            }
            ++parentChildCounts[parentGroup];
            candidate.push_back({childLevel.level, childGroup, parentLevel.level, parentGroup});
        }
        if (std::find(parentChildCounts.begin(), parentChildCounts.end(), 0u) != parentChildCounts.end()) {
            result.error = RecursiveSpatialLodGroupLinkError::invalidGroupCoverage;
            result.offendingLevel = parentLevel.level;
            return result;
        }
        childOwners = std::move(parentOwners);
    }
    result.linksBuilt = static_cast<std::uint32_t>(candidate.size());
    output = std::move(candidate);
    return result;
}

const char* RecursiveSpatialLodGroupLinkErrorMessage(
    RecursiveSpatialLodGroupLinkError error) noexcept {
    switch (error) {
    case RecursiveSpatialLodGroupLinkError::none: return "no error";
    case RecursiveSpatialLodGroupLinkError::invalidHierarchy: return "invalid recursive spatial LOD hierarchy";
    case RecursiveSpatialLodGroupLinkError::invalidGroupCoverage: return "spatial LOD groups do not partition source triangles exactly once";
    case RecursiveSpatialLodGroupLinkError::nonNestedGroups: return "a fine spatial group is split across multiple coarse parent groups";
    }
    return "unknown recursive spatial LOD group-link error";
}


RecursiveSpatialLodFrontierResult SelectRecursiveSpatialLodFrontier(
    const RecursiveSpatialLodHierarchy& hierarchy,
    const std::vector<RecursiveSpatialLodGroupLink>& links,
    const std::vector<std::vector<RecursiveSpatialLodGroupView>>& views,
    const std::vector<std::vector<RepresentationState>>& currentStates,
    const RecursiveSpatialLodFrontierOptions& options,
    std::vector<RecursiveSpatialLodFrontierGroup>& output) {
    RecursiveSpatialLodFrontierResult result;
    if (hierarchy.baseTriangleCount == 0 || hierarchy.levels.empty() ||
        hierarchy.baseTriangleNeighbors.size() != hierarchy.baseTriangleCount ||
        views.size() != hierarchy.levels.size() ||
        currentStates.size() != hierarchy.levels.size()) {
        result.error = RecursiveSpatialLodFrontierError::invalidHierarchy;
        return result;
    }
    const auto invalidNeighbor = std::numeric_limits<std::uint32_t>::max();
    for (std::uint32_t triangle = 0; triangle < hierarchy.baseTriangleCount; ++triangle) {
        for (const auto neighbor : hierarchy.baseTriangleNeighbors[triangle]) {
            if (neighbor == invalidNeighbor) continue;
            if (neighbor >= hierarchy.baseTriangleCount ||
                std::find(hierarchy.baseTriangleNeighbors[neighbor].begin(),
                          hierarchy.baseTriangleNeighbors[neighbor].end(), triangle) ==
                    hierarchy.baseTriangleNeighbors[neighbor].end()) {
                result.error = RecursiveSpatialLodFrontierError::invalidHierarchy;
                result.offendingGroup = triangle;
                return result;
            }
        }
    }
    if (!std::isfinite(options.refineThresholdPixels) || options.refineThresholdPixels <= 0.0 ||
        !std::isfinite(options.coarsenThresholdPixels) || options.coarsenThresholdPixels < 0.0 ||
        options.coarsenThresholdPixels >= options.refineThresholdPixels) {
        result.error = RecursiveSpatialLodFrontierError::invalidOptions;
        return result;
    }

    // BuildRecursiveSpatialLodGroupLinks is an offline validation step. The
    // per-frame selector validates the supplied graph structurally without
    // rebuilding source-triangle ownership arrays.

    const auto levelCount = hierarchy.levels.size();
    std::vector<std::vector<std::vector<std::uint32_t>>> children(levelCount);
    std::vector<std::vector<std::uint32_t>> parentOfChild(levelCount);
    for (std::size_t levelIndex = 0; levelIndex < levelCount; ++levelIndex) {
        const auto groupCount = hierarchy.levels[levelIndex].groups.size();
        if (views[levelIndex].size() != groupCount || currentStates[levelIndex].size() != groupCount) {
            result.error = RecursiveSpatialLodFrontierError::invalidView;
            result.offendingLevel = static_cast<std::uint32_t>(levelIndex + 1);
            return result;
        }
        children[levelIndex].resize(groupCount);
        parentOfChild[levelIndex].assign(groupCount, std::numeric_limits<std::uint32_t>::max());
        for (std::uint32_t group = 0; group < groupCount; ++group) {
            const auto& view = views[levelIndex][group];
            const ProjectedErrorInput viewValidation{
                0.0, view.cameraDistanceToBoundsCenter, view.boundsRadius,
                view.verticalFovRadians, view.viewportHeightPixels, view.nearPlane};
            if (!std::isfinite(view.worldSpaceErrorScale) || view.worldSpaceErrorScale < 0.0 ||
                !EstimateProjectedErrorPixels(viewValidation)) {
                result.error = RecursiveSpatialLodFrontierError::invalidView;
                result.offendingLevel = static_cast<std::uint32_t>(levelIndex + 1);
                result.offendingGroup = group;
                return result;
            }
            const auto state = currentStates[levelIndex][group];
            if (state != RepresentationState::parent && state != RepresentationState::children) {
                result.error = RecursiveSpatialLodFrontierError::invalidState;
                result.offendingLevel = static_cast<std::uint32_t>(levelIndex + 1);
                result.offendingGroup = group;
                return result;
            }
        }
    }
    for (const auto& link : links) {
        if (link.childLevel == 0 || link.parentLevel != link.childLevel + 1 ||
            link.parentLevel > levelCount ||
            link.childGroupId >= hierarchy.levels[link.childLevel - 1].groups.size() ||
            link.parentGroupId >= hierarchy.levels[link.parentLevel - 1].groups.size()) {
            result.error = RecursiveSpatialLodFrontierError::invalidLinks;
            result.offendingLevel = link.parentLevel;
            result.offendingGroup = link.parentGroupId;
            return result;
        }
        auto& parent = parentOfChild[link.childLevel - 1][link.childGroupId];
        if (parent != std::numeric_limits<std::uint32_t>::max()) {
            result.error = RecursiveSpatialLodFrontierError::invalidLinks;
            result.offendingLevel = link.childLevel;
            result.offendingGroup = link.childGroupId;
            return result;
        }
        parent = link.parentGroupId;
        children[link.parentLevel - 1][link.parentGroupId].push_back(link.childGroupId);
    }
    for (std::size_t levelIndex = 0; levelIndex + 1 < levelCount; ++levelIndex) {
        if (std::find(parentOfChild[levelIndex].begin(), parentOfChild[levelIndex].end(),
                      std::numeric_limits<std::uint32_t>::max()) != parentOfChild[levelIndex].end()) {
            result.error = RecursiveSpatialLodFrontierError::invalidLinks;
            result.offendingLevel = static_cast<std::uint32_t>(levelIndex + 1);
            return result;
        }
    }
    for (std::size_t levelIndex = 1; levelIndex < levelCount; ++levelIndex)
        for (std::uint32_t group = 0; group < children[levelIndex].size(); ++group)
            if (children[levelIndex][group].empty()) {
                result.error = RecursiveSpatialLodFrontierError::invalidLinks;
                result.offendingLevel = static_cast<std::uint32_t>(levelIndex + 1);
                result.offendingGroup = group;
                return result;
            }

    // Compute a path-specific conservative error for every group. The level
    // maximum is safe but unnecessarily pessimistic for groups with smaller
    // local simplification error.
    std::vector<std::vector<double>> groupErrors(levelCount);
    for (std::size_t levelIndex = 0; levelIndex < levelCount; ++levelIndex) {
        groupErrors[levelIndex].resize(hierarchy.levels[levelIndex].groups.size(), 0.0);
        for (std::uint32_t group = 0; group < hierarchy.levels[levelIndex].groups.size(); ++group) {
            const auto localError =
                hierarchy.levels[levelIndex].groups[group].representation.geometricErrorUpperBound;
            if (!std::isfinite(localError) || localError < 0.0) {
                result.error = RecursiveSpatialLodFrontierError::invalidHierarchy;
                result.offendingLevel = static_cast<std::uint32_t>(levelIndex + 1);
                result.offendingGroup = group;
                return result;
            }
            double inheritedError = 0.0;
            if (levelIndex > 0) {
                for (const auto child : children[levelIndex][group])
                    inheritedError = (std::max)(inheritedError, groupErrors[levelIndex - 1][child]);
            }
            const double combined = inheritedError + localError;
            if (!std::isfinite(combined)) {
                result.error = RecursiveSpatialLodFrontierError::invalidHierarchy;
                result.offendingLevel = static_cast<std::uint32_t>(levelIndex + 1);
                result.offendingGroup = group;
                return result;
            }
            groupErrors[levelIndex][group] = combined == 0.0 ? 0.0 :
                std::nextafter(combined, std::numeric_limits<double>::infinity());
        }
    }

    std::vector<RecursiveSpatialLodFrontierGroup> frontier;
    std::function<bool(std::uint32_t, std::uint32_t, std::vector<RecursiveSpatialLodFrontierGroup>&)> visit =
        [&](std::uint32_t levelIndex, std::uint32_t groupId,
            std::vector<RecursiveSpatialLodFrontierGroup>& target) -> bool {
            if (levelIndex >= levelCount || groupId >= hierarchy.levels[levelIndex].groups.size()) {
                result.error = RecursiveSpatialLodFrontierError::invalidLinks;
                return false;
            }
            const auto& view = views[levelIndex][groupId];
            const auto worldError =
                groupErrors[levelIndex][groupId] * view.worldSpaceErrorScale;
            const ProjectedErrorInput projectedInput{
                worldError, view.cameraDistanceToBoundsCenter, view.boundsRadius,
                view.verticalFovRadians, view.viewportHeightPixels, view.nearPlane};
            const auto projected = EstimateProjectedErrorPixels(projectedInput);
            if (!projected) {
                result.error = RecursiveSpatialLodFrontierError::projectedErrorFailed;
                result.offendingLevel = levelIndex + 1;
                result.offendingGroup = groupId;
                return false;
            }
            const auto state = currentStates[levelIndex][groupId];
            const auto decision = DecideLodTransition(
                projected.pixelError, options.refineThresholdPixels,
                options.coarsenThresholdPixels, state);
            if (!decision) {
                result.error = RecursiveSpatialLodFrontierError::invalidOptions;
                result.offendingLevel = levelIndex + 1;
                result.offendingGroup = groupId;
                return false;
            }
            const bool descend = state == RepresentationState::children
                ? decision.transition != LodTransition::coarsenToParent
                : decision.transition == LodTransition::refineToChildren;
            if (levelIndex == 0) {
                target.push_back({descend ? 0u : 1u, groupId});
                return true;
            }
            if (!descend) {
                target.push_back({levelIndex + 1, groupId});
                return true;
            }
            const auto& childGroups = children[levelIndex][groupId];
            if (childGroups.empty()) {
                result.error = RecursiveSpatialLodFrontierError::invalidLinks;
                result.offendingLevel = levelIndex + 1;
                result.offendingGroup = groupId;
                return false;
            }
            for (const auto child : childGroups)
                if (!visit(levelIndex - 1, child, target)) return false;
            return true;
        };

    const auto rootLevelIndex = static_cast<std::uint32_t>(levelCount - 1);
    for (std::uint32_t root = 0; root < hierarchy.levels.back().groups.size(); ++root)
        if (!visit(rootLevelIndex, root, frontier)) return result;

    const auto invalid = std::numeric_limits<std::uint32_t>::max();
    const auto buildFrontierOwners = [&](const std::vector<RecursiveSpatialLodFrontierGroup>& selected,
                                         std::vector<std::uint32_t>& owner) -> bool {
        owner.assign(hierarchy.baseTriangleCount, invalid);
        for (std::uint32_t selectedIndex = 0; selectedIndex < selected.size(); ++selectedIndex) {
            const auto& selectedGroup = selected[selectedIndex];
            if (selectedGroup.level > levelCount || selectedGroup.groupId >= hierarchy.levels[selectedGroup.level == 0 ? 0 : selectedGroup.level - 1].groups.size()) {
                result.error = RecursiveSpatialLodFrontierError::invalidLinks;
                result.offendingLevel = selectedGroup.level;
                result.offendingGroup = selectedGroup.groupId;
                return false;
            }
            std::vector<std::uint32_t> ancestry;
            if (selectedGroup.level == 0) {
                ancestry = hierarchy.levels[0].groups[selectedGroup.groupId]
                    .representation.representedSourceTriangleIds;
            } else {
                if (selectedGroup.groupId >= hierarchy.levels[selectedGroup.level - 1].groups.size()) {
                    result.error = RecursiveSpatialLodFrontierError::invalidLinks;
                    return false;
                }
                const auto& representation =
                    hierarchy.levels[selectedGroup.level - 1].groups[selectedGroup.groupId].representation;
                for (const auto& ids : representation.parentTriangleSourceIds) {
                    if (ids.empty() || !std::is_sorted(ids.begin(), ids.end()) ||
                        std::adjacent_find(ids.begin(), ids.end()) != ids.end()) {
                        result.error = RecursiveSpatialLodFrontierError::coverageInvalid;
                        result.offendingLevel = selectedGroup.level;
                        result.offendingGroup = selectedGroup.groupId;
                        return false;
                    }
                    ancestry.insert(ancestry.end(), ids.begin(), ids.end());
                }
            }
            std::sort(ancestry.begin(), ancestry.end());
            if (ancestry.empty() || std::adjacent_find(ancestry.begin(), ancestry.end()) != ancestry.end()) {
                result.error = RecursiveSpatialLodFrontierError::coverageInvalid;
                result.offendingLevel = selectedGroup.level;
                result.offendingGroup = selectedGroup.groupId;
                return false;
            }
            for (const auto triangle : ancestry) {
                if (triangle >= hierarchy.baseTriangleCount || owner[triangle] != invalid) {
                    result.error = RecursiveSpatialLodFrontierError::coverageInvalid;
                    result.offendingLevel = selectedGroup.level;
                    result.offendingGroup = selectedGroup.groupId;
                    return false;
                }
                owner[triangle] = selectedIndex;
            }
        }
        if (std::find(owner.begin(), owner.end(), invalid) != owner.end()) {
            result.error = RecursiveSpatialLodFrontierError::coverageInvalid;
            return false;
        }
        return true;
    };

    std::vector<std::uint32_t> owner;
    for (std::size_t pass = 0; pass <= levelCount; ++pass) {
        if (!buildFrontierOwners(frontier, owner)) return result;
        std::set<std::uint32_t> refine;
        std::uint32_t maximumDelta = 0;
        for (std::uint32_t triangle = 0; triangle < hierarchy.baseTriangleCount; ++triangle) {
            for (const auto neighbor : hierarchy.baseTriangleNeighbors[triangle]) {
                if (neighbor == invalid || neighbor <= triangle) continue;
                const auto a = owner[triangle], b = owner[neighbor];
                if (a == b) continue;
                const auto levelA = frontier[a].level, levelB = frontier[b].level;
                const auto delta = levelA > levelB ? levelA - levelB : levelB - levelA;
                maximumDelta = (std::max)(maximumDelta, delta);
                if (delta > 1) refine.insert(levelA > levelB ? a : b);
            }
        }
        result.maximumNeighborLevelDelta = maximumDelta;
        if (refine.empty()) break;
        if (pass == levelCount) {
            result.error = RecursiveSpatialLodFrontierError::neighborBalanceFailed;
            return result;
        }
        std::vector<RecursiveSpatialLodFrontierGroup> balanced;
        for (std::uint32_t selectedIndex = 0; selectedIndex < frontier.size(); ++selectedIndex) {
            const auto& selectedGroup = frontier[selectedIndex];
            if (!refine.contains(selectedIndex)) {
                balanced.push_back(selectedGroup);
                continue;
            }
            if (selectedGroup.level <= 1) {
                result.error = RecursiveSpatialLodFrontierError::neighborBalanceFailed;
                result.offendingLevel = selectedGroup.level;
                result.offendingGroup = selectedGroup.groupId;
                return result;
            }
            const auto& childGroups = children[selectedGroup.level - 1][selectedGroup.groupId];
            if (childGroups.empty()) {
                result.error = RecursiveSpatialLodFrontierError::neighborBalanceFailed;
                result.offendingLevel = selectedGroup.level;
                result.offendingGroup = selectedGroup.groupId;
                return result;
            }
            for (const auto child : childGroups)
                if (!visit(selectedGroup.level - 2, child, balanced)) return result;
            ++result.balanceRefinements;
        }
        frontier = std::move(balanced);
    }
    if (!buildFrontierOwners(frontier, owner)) return result;

    std::map<std::pair<std::uint32_t, std::uint32_t>, std::uint32_t> seamCounts;
    for (std::uint32_t triangle = 0; triangle < hierarchy.baseTriangleCount; ++triangle) {
        for (const auto neighbor : hierarchy.baseTriangleNeighbors[triangle]) {
            if (neighbor == invalid || neighbor <= triangle) continue;
            const auto a = owner[triangle], b = owner[neighbor];
            if (a == b || frontier[a].level == frontier[b].level) continue;
            const auto pair = std::minmax(a, b);
            ++seamCounts[{pair.first, pair.second}];
        }
    }
    for (const auto& [pair, count] : seamCounts)
        result.transitionSeams.push_back({pair.first, pair.second, count});
    output = std::move(frontier);
    return result;
}


RecursiveSpatialLodFrontierStitchResult StitchRecursiveSpatialLodFrontier(
    const RecursiveSpatialLodHierarchy& hierarchy,
    const std::vector<RecursiveSpatialLodFrontierGroup>& frontier,
    const RecursiveSpatialLodFrontierResult& selection,
    std::vector<MeshData>& stitchedMeshes,
    const LodTransitionOptions& options) {
    RecursiveSpatialLodFrontierStitchResult result;
    if (!selection || frontier.empty() || selection.maximumNeighborLevelDelta > 1) {
        result.error = RecursiveSpatialLodFrontierStitchError::invalidFrontier;
        return result;
    }
    std::vector<MeshData> candidate;
    candidate.reserve(frontier.size());
    for (const auto& selected : frontier) {
        if (selected.level > hierarchy.levels.size() || selected.groupId >= hierarchy.levels[selected.level == 0 ? 0 : selected.level - 1].groups.size()) {
            result.error = RecursiveSpatialLodFrontierStitchError::invalidFrontier;
            return result;
        }
        MeshData selectedMesh;
        if (selected.level == 0) {
            const auto& baseGroup = hierarchy.levels[0].groups[selected.groupId];
            if (!BuildBaseGroupMesh(hierarchy.baseGeometry,
                                    baseGroup.representation.childClusterIds, selectedMesh)) {
                result.error = RecursiveSpatialLodFrontierStitchError::invalidFrontier;
                return result;
            }
        } else {
            if (selected.groupId >= hierarchy.levels[selected.level - 1].groups.size()) {
                result.error = RecursiveSpatialLodFrontierStitchError::invalidFrontier;
                return result;
            }
            selectedMesh = hierarchy.levels[selected.level - 1]
                .groups[selected.groupId].representation.parentMesh;
        }
        if (!ValidMesh(selectedMesh)) {
            result.error = RecursiveSpatialLodFrontierStitchError::invalidFrontier;
            return result;
        }
        candidate.push_back(std::move(selectedMesh));
    }
    for (std::uint32_t seamIndex = 0; seamIndex < selection.transitionSeams.size(); ++seamIndex) {
        const auto& seam = selection.transitionSeams[seamIndex];
        if (seam.frontierGroupA >= candidate.size() || seam.frontierGroupB >= candidate.size() ||
            seam.frontierGroupA == seam.frontierGroupB || seam.sharedSourceEdgeCount == 0 ||
            frontier[seam.frontierGroupA].level == frontier[seam.frontierGroupB].level ||
            (frontier[seam.frontierGroupA].level > frontier[seam.frontierGroupB].level
                ? frontier[seam.frontierGroupA].level - frontier[seam.frontierGroupB].level
                : frontier[seam.frontierGroupB].level - frontier[seam.frontierGroupA].level) != 1) {
            result.error = RecursiveSpatialLodFrontierStitchError::invalidSeam;
            result.offendingSeam = seamIndex;
            return result;
        }
        MeshData stitchedA, stitchedB;
        const auto stitched = StitchLodBoundaries(
            candidate[seam.frontierGroupA], candidate[seam.frontierGroupB],
            stitchedA, stitchedB, options);
        if (!stitched) {
            result.error = RecursiveSpatialLodFrontierStitchError::stitchFailed;
            result.transitionError = stitched.error;
            result.offendingSeam = seamIndex;
            return result;
        }
        candidate[seam.frontierGroupA] = std::move(stitchedA);
        candidate[seam.frontierGroupB] = std::move(stitchedB);
        result.sharedBoundaryEdges += stitched.sharedBoundaryEdges;
        result.insertedVertices += stitched.insertedVerticesA + stitched.insertedVerticesB;
        result.tJunctionsBefore += stitched.tJunctionsBefore;
        result.tJunctionsAfter += stitched.tJunctionsAfter;
    }
    stitchedMeshes = std::move(candidate);
    return result;
}


RecursiveSpatialLodFrontierMeshResult MergeRecursiveSpatialLodFrontierMeshes(
    const std::vector<RecursiveSpatialLodFrontierGroup>& frontier,
    const std::vector<MeshData>& stitchedMeshes,
    MeshData& output) {
    RecursiveSpatialLodFrontierMeshResult result;
    if (frontier.empty() || frontier.size() != stitchedMeshes.size()) {
        result.error = RecursiveSpatialLodFrontierMeshError::invalidFrontier;
        return result;
    }
    std::uint64_t totalVertices = 0, totalIndices = 0;
    for (std::uint32_t meshIndex = 0; meshIndex < stitchedMeshes.size(); ++meshIndex) {
        const auto& mesh = stitchedMeshes[meshIndex];
        if (!ValidMesh(mesh)) {
            result.error = RecursiveSpatialLodFrontierMeshError::invalidFrontier;
            result.offendingMesh = meshIndex;
            return result;
        }
        totalVertices += mesh.vertices.size();
        totalIndices += mesh.indices.size();
        if (totalVertices > UINT32_MAX) {
            result.error = RecursiveSpatialLodFrontierMeshError::tooManyVertices;
            result.offendingMesh = meshIndex;
            return result;
        }
        if (totalIndices > UINT32_MAX) {
            result.error = RecursiveSpatialLodFrontierMeshError::tooManyIndices;
            result.offendingMesh = meshIndex;
            return result;
        }
    }
    MeshData candidate;
    candidate.vertices.reserve(static_cast<std::size_t>(totalVertices));
    candidate.indices.reserve(static_cast<std::size_t>(totalIndices));
    for (std::uint32_t meshIndex = 0; meshIndex < stitchedMeshes.size(); ++meshIndex) {
        const auto& mesh = stitchedMeshes[meshIndex];
        if(!candidate.vertices.empty() && !SameAttributeLayout(candidate,mesh)) {
            result.error = RecursiveSpatialLodFrontierMeshError::invalidFrontier;
            result.offendingMesh = meshIndex;
            return result;
        }
        if(candidate.vertices.empty()) {
            candidate.jointInverseTransposeNormals=mesh.jointInverseTransposeNormals;
            candidate.dualQuaternionSkinning=mesh.dualQuaternionSkinning;
        }
        const auto vertexOffset = static_cast<std::uint32_t>(candidate.vertices.size());
        candidate.vertices.insert(candidate.vertices.end(), mesh.vertices.begin(), mesh.vertices.end());
        if(!mesh.normals.empty())
            candidate.normals.insert(candidate.normals.end(),mesh.normals.begin(),mesh.normals.end());
        if(!mesh.tangents.empty())
            candidate.tangents.insert(candidate.tangents.end(),mesh.tangents.begin(),mesh.tangents.end());
        if(!mesh.texcoords0.empty())
            candidate.texcoords0.insert(candidate.texcoords0.end(),mesh.texcoords0.begin(),mesh.texcoords0.end());
        if(!mesh.jointIndices.empty()) {
            candidate.jointIndices.insert(candidate.jointIndices.end(),
                mesh.jointIndices.begin(),mesh.jointIndices.end());
            candidate.jointWeights.insert(candidate.jointWeights.end(),
                mesh.jointWeights.begin(),mesh.jointWeights.end());
        }
        if(!mesh.jointIndices1.empty()) {
            candidate.jointIndices1.insert(candidate.jointIndices1.end(),
                mesh.jointIndices1.begin(),mesh.jointIndices1.end());
            candidate.jointWeights1.insert(candidate.jointWeights1.end(),
                mesh.jointWeights1.begin(),mesh.jointWeights1.end());
        }
        for (const auto index : mesh.indices)
            candidate.indices.push_back(vertexOffset + index);
        if(!mesh.triangleMaterialIds.empty())
            candidate.triangleMaterialIds.insert(candidate.triangleMaterialIds.end(),
                mesh.triangleMaterialIds.begin(),mesh.triangleMaterialIds.end());
    }
    if(!ValidMesh(candidate)) {
        result.error=RecursiveSpatialLodFrontierMeshError::invalidFrontier;
        return result;
    }
    result.vertexCount = static_cast<std::uint32_t>(candidate.vertices.size());
    result.triangleCount = static_cast<std::uint32_t>(candidate.indices.size() / 3);
    output = std::move(candidate);
    return result;
}

const char* RecursiveSpatialLodFrontierMeshErrorMessage(
    RecursiveSpatialLodFrontierMeshError error) noexcept {
    switch (error) {
    case RecursiveSpatialLodFrontierMeshError::none: return "no error";
    case RecursiveSpatialLodFrontierMeshError::invalidFrontier: return "invalid frontier mesh array or invalid mesh";
    case RecursiveSpatialLodFrontierMeshError::tooManyVertices: return "merged frontier exceeds the 32-bit vertex limit";
    case RecursiveSpatialLodFrontierMeshError::tooManyIndices: return "merged frontier exceeds the 32-bit index limit";
    }
    return "unknown frontier mesh merge error";
}

const char* RecursiveSpatialLodFrontierStitchErrorMessage(
    RecursiveSpatialLodFrontierStitchError error) noexcept {
    switch (error) {
    case RecursiveSpatialLodFrontierStitchError::none: return "no error";
    case RecursiveSpatialLodFrontierStitchError::invalidFrontier: return "invalid selected LOD frontier or missing parent mesh";
    case RecursiveSpatialLodFrontierStitchError::invalidSeam: return "invalid mixed-level seam reference";
    case RecursiveSpatialLodFrontierStitchError::stitchFailed: return "one or more selected-frontier seams could not be stitched";
    }
    return "unknown selected-frontier stitch error";
}

const char* RecursiveSpatialLodFrontierErrorMessage(
    RecursiveSpatialLodFrontierError error) noexcept {
    switch (error) {
    case RecursiveSpatialLodFrontierError::none: return "no error";
    case RecursiveSpatialLodFrontierError::invalidHierarchy: return "invalid recursive spatial LOD hierarchy";
    case RecursiveSpatialLodFrontierError::invalidLinks: return "invalid recursive spatial LOD parent/child links";
    case RecursiveSpatialLodFrontierError::invalidOptions: return "invalid LOD frontier thresholds";
    case RecursiveSpatialLodFrontierError::invalidView: return "invalid per-group camera/view parameters";
    case RecursiveSpatialLodFrontierError::invalidState: return "invalid current representation state";
    case RecursiveSpatialLodFrontierError::projectedErrorFailed: return "projected geometric-error calculation failed";
    case RecursiveSpatialLodFrontierError::coverageInvalid: return "selected LOD frontier does not cover source triangles exactly once";
    case RecursiveSpatialLodFrontierError::neighborBalanceFailed: return "selected LOD frontier could not be balanced across neighbors";
    }
    return "unknown recursive spatial LOD frontier error";
}

const char* RecursiveSpatialLodErrorMessage(RecursiveSpatialLodError error) noexcept {
    switch (error) {
    case RecursiveSpatialLodError::none: return "no error";
    case RecursiveSpatialLodError::invalidOptions: return "invalid recursive spatial LOD options";
    case RecursiveSpatialLodError::invalidBaseMesh: return "invalid source mesh";
    case RecursiveSpatialLodError::baseClusteringFailed: return "base lossless clustering failed";
    case RecursiveSpatialLodError::groupBuildFailed: return "spatial parent group generation failed";
    case RecursiveSpatialLodError::mergeFailed: return "parent meshes could not be welded into a valid level mesh";
    case RecursiveSpatialLodError::ancestryInvalid: return "original source triangle ancestry is incomplete or invalid";
    case RecursiveSpatialLodError::noTriangleReduction: return "spatial LOD level did not reduce triangle count";
    }
    return "unknown recursive spatial LOD error";
}

} // namespace black::mesh
