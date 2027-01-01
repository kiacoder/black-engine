#include "black_mesh_gpu_lod.h"
#include "black_mesh_triangle_coverage.h"
#include "black_mesh_lod_selection.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <new>
#include <utility>

namespace black::mesh {
namespace {

bool ValidClusteredMesh(const ClusteredMesh& mesh,bool preserveExtended) noexcept {
    if ((!preserveExtended && mesh.RequiresExtendedSkinning()) || mesh.vertices.empty() || mesh.indices.empty() || mesh.indices.size() % 3 != 0 ||
        mesh.clusters.empty() || mesh.sourceTriangleIds.empty()) return false;
    if ((!mesh.normals.empty() && mesh.normals.size()!=mesh.vertices.size()) ||
        (!mesh.tangents.empty() && mesh.tangents.size()!=mesh.vertices.size()) ||
        (!mesh.texcoords0.empty() && mesh.texcoords0.size()!=mesh.vertices.size()) ||
        (!mesh.jointIndices.empty() && mesh.jointIndices.size()!=mesh.vertices.size()) ||
        (!mesh.jointWeights.empty() && mesh.jointWeights.size()!=mesh.vertices.size()) ||
        (mesh.jointIndices.empty()!=mesh.jointWeights.empty()) ||
        (!mesh.jointIndices1.empty() && mesh.jointIndices1.size()!=mesh.vertices.size()) ||
        (!mesh.jointWeights1.empty() && mesh.jointWeights1.size()!=mesh.vertices.size()) ||
        (mesh.jointIndices1.empty()!=mesh.jointWeights1.empty()) ||
        (!mesh.jointIndices1.empty() && mesh.jointIndices.empty()) ||
        (mesh.jointInverseTransposeNormals && (mesh.jointIndices.empty() || mesh.normals.empty())) ||
        (mesh.dualQuaternionSkinning && (mesh.jointIndices.empty() || mesh.jointInverseTransposeNormals)) ||
        (!mesh.triangleMaterialIds.empty() &&
         mesh.triangleMaterialIds.size()!=mesh.sourceTriangleIds.size())) return false;
    if(preserveExtended) {
        for(std::size_t i=0;i<mesh.jointWeights.size();++i) {
            double sum=0.0;
            const auto add=[&](const MeshJointWeights& weights) {
                for(float value:weights) {
                    if(!std::isfinite(value) || value<0.0f || value>1.0f) return false;
                    sum+=value;
                }
                return true;
            };
            if(!add(mesh.jointWeights[i]) ||
               (!mesh.jointWeights1.empty() && !add(mesh.jointWeights1[i])) ||
               !std::isfinite(sum) || std::abs(sum-1.0)>1.0e-4) return false;
        }
    }
    for (const auto& normal : mesh.normals)
        for(float value:normal) if(!std::isfinite(value)) return false;
    for (const auto& tangent : mesh.tangents)
        for(float value:tangent) if(!std::isfinite(value)) return false;
    for (const auto& uv : mesh.texcoords0)
        for(float value:uv) if(!std::isfinite(value)) return false;
    for (const auto& vertex : mesh.vertices) {
        for (float value : vertex.position) if (!std::isfinite(value)) return false;
        for (float value : vertex.color) if (!std::isfinite(value)) return false;
    }
    for (const auto& cluster : mesh.clusters) {
        if (cluster.vertexCount == 0 || cluster.indexCount == 0 || cluster.indexCount % 3 != 0 ||
            static_cast<std::uint64_t>(cluster.vertexOffset) + cluster.vertexCount > mesh.vertices.size() ||
            static_cast<std::uint64_t>(cluster.indexOffset) + cluster.indexCount > mesh.indices.size() ||
            static_cast<std::uint64_t>(cluster.sourceTriangleOffset) + cluster.triangleCount >
                mesh.sourceTriangleIds.size() ||
            static_cast<std::uint64_t>(cluster.indexCount) != static_cast<std::uint64_t>(cluster.triangleCount) * 3u) return false;
        for (std::uint32_t i = 0; i < cluster.indexCount; ++i)
            if (mesh.indices[cluster.indexOffset + i] >= cluster.vertexCount) return false;
        for (int axis = 0; axis < 3; ++axis) {
            if (!std::isfinite(cluster.bounds.min[axis]) ||
                !std::isfinite(cluster.bounds.max[axis]) ||
                cluster.bounds.min[axis] > cluster.bounds.max[axis]) return false;
        }
        if (!std::isfinite(cluster.bounds.sphereRadius) || cluster.bounds.sphereRadius < 0.0f)
            return false;
    }
    return true;
}

bool AppendClusteredMesh(const ClusteredMesh& source, ClusteredMesh& destination,
                         std::vector<std::uint32_t>& clusterIds,bool preserveExtended) {
    if (!ValidClusteredMesh(source,preserveExtended)) return false;
    const std::uint64_t vertexBase = destination.vertices.size();
    const std::uint64_t indexBase = destination.indices.size();
    const std::uint64_t triangleBase = destination.sourceTriangleIds.size();
    const std::uint64_t clusterBase = destination.clusters.size();
    if (vertexBase + source.vertices.size() > UINT32_MAX ||
        indexBase + source.indices.size() > UINT32_MAX ||
        triangleBase + source.sourceTriangleIds.size() > UINT32_MAX ||
        clusterBase + source.clusters.size() > UINT32_MAX) return false;

    if(!destination.vertices.empty() &&
       (destination.normals.empty()!=source.normals.empty() ||
        destination.tangents.empty()!=source.tangents.empty() ||
        destination.texcoords0.empty()!=source.texcoords0.empty() ||
        destination.jointIndices.empty()!=source.jointIndices.empty() ||
        destination.jointWeights.empty()!=source.jointWeights.empty() ||
        destination.jointIndices1.empty()!=source.jointIndices1.empty() ||
        destination.jointWeights1.empty()!=source.jointWeights1.empty() ||
        destination.jointInverseTransposeNormals!=source.jointInverseTransposeNormals ||
        destination.dualQuaternionSkinning!=source.dualQuaternionSkinning ||
        destination.triangleMaterialIds.empty()!=source.triangleMaterialIds.empty()))
        return false;
    if(destination.vertices.empty()) {
        destination.jointInverseTransposeNormals=source.jointInverseTransposeNormals;
        destination.dualQuaternionSkinning=source.dualQuaternionSkinning;
    }
    destination.vertices.insert(destination.vertices.end(), source.vertices.begin(), source.vertices.end());
    if(!source.normals.empty())
        destination.normals.insert(destination.normals.end(),source.normals.begin(),source.normals.end());
    if(!source.tangents.empty())
        destination.tangents.insert(destination.tangents.end(),source.tangents.begin(),source.tangents.end());
    if(!source.texcoords0.empty())
        destination.texcoords0.insert(destination.texcoords0.end(),source.texcoords0.begin(),source.texcoords0.end());
    if(!source.jointIndices.empty()) {
        destination.jointIndices.insert(destination.jointIndices.end(),
            source.jointIndices.begin(),source.jointIndices.end());
        destination.jointWeights.insert(destination.jointWeights.end(),
            source.jointWeights.begin(),source.jointWeights.end());
    }
    if(!source.jointIndices1.empty()) {
        destination.jointIndices1.insert(destination.jointIndices1.end(),
            source.jointIndices1.begin(),source.jointIndices1.end());
        destination.jointWeights1.insert(destination.jointWeights1.end(),
            source.jointWeights1.begin(),source.jointWeights1.end());
    }
    destination.indices.insert(destination.indices.end(), source.indices.begin(), source.indices.end());
    destination.sourceTriangleIds.insert(destination.sourceTriangleIds.end(),
        source.sourceTriangleIds.begin(), source.sourceTriangleIds.end());
    if(!source.triangleMaterialIds.empty())
        destination.triangleMaterialIds.insert(destination.triangleMaterialIds.end(),
            source.triangleMaterialIds.begin(),source.triangleMaterialIds.end());
    clusterIds.clear();
    clusterIds.reserve(source.clusters.size());
    for (std::uint32_t i = 0; i < source.clusters.size(); ++i) {
        MeshCluster cluster = source.clusters[i];
        cluster.vertexOffset += static_cast<std::uint32_t>(vertexBase);
        cluster.indexOffset += static_cast<std::uint32_t>(indexBase);
        cluster.sourceTriangleOffset += static_cast<std::uint32_t>(triangleBase);
        destination.clusters.push_back(cluster);
        clusterIds.push_back(static_cast<std::uint32_t>(clusterBase + i));
    }
    return true;
}

bool AppendDirectClusterAncestry(
    const ClusteredMesh& source,
    std::uint32_t sourceTriangleCount,
    GpuLodHierarchy& destination) {
    if (destination.clusterSourceTriangleOffsets.empty())
        destination.clusterSourceTriangleOffsets.push_back(0u);
    for (const auto& cluster : source.clusters) {
        const std::uint64_t end =
            static_cast<std::uint64_t>(cluster.sourceTriangleOffset) +
            cluster.triangleCount;
        if (end > source.sourceTriangleIds.size()) return false;
        for (std::uint32_t i = 0; i < cluster.triangleCount; ++i) {
            const auto triangle =
                source.sourceTriangleIds[cluster.sourceTriangleOffset + i];
            if (triangle >= sourceTriangleCount) return false;
            destination.clusterSourceTriangleIds.push_back(triangle);
        }
        destination.clusterSourceTriangleOffsets.push_back(
            static_cast<std::uint64_t>(
                destination.clusterSourceTriangleIds.size()));
    }
    return true;
}

bool AppendMappedClusterAncestry(
    const ClusteredMesh& source,
    const std::vector<std::vector<std::uint32_t>>& parentTriangleSourceIds,
    std::uint32_t sourceTriangleCount,
    GpuLodHierarchy& destination) {
    if (destination.clusterSourceTriangleOffsets.empty())
        destination.clusterSourceTriangleOffsets.push_back(0u);
    for (const auto& cluster : source.clusters) {
        const std::uint64_t end =
            static_cast<std::uint64_t>(cluster.sourceTriangleOffset) +
            cluster.triangleCount;
        if (end > source.sourceTriangleIds.size()) return false;
        for (std::uint32_t i = 0; i < cluster.triangleCount; ++i) {
            const auto parentTriangle =
                source.sourceTriangleIds[cluster.sourceTriangleOffset + i];
            if (parentTriangle >= parentTriangleSourceIds.size()) return false;
            const auto& ancestry = parentTriangleSourceIds[parentTriangle];
            if (ancestry.empty()) return false;
            for (const auto triangle : ancestry) {
                if (triangle >= sourceTriangleCount) return false;
                destination.clusterSourceTriangleIds.push_back(triangle);
            }
        }
        destination.clusterSourceTriangleOffsets.push_back(
            static_cast<std::uint64_t>(
                destination.clusterSourceTriangleIds.size()));
    }
    return true;
}

void IncludeBounds(const ClusterBounds& source, double& minX, double& minY, double& minZ,
                   double& maxX, double& maxY, double& maxZ) noexcept {
    minX = (std::min)(minX, static_cast<double>(source.min[0]));
    minY = (std::min)(minY, static_cast<double>(source.min[1]));
    minZ = (std::min)(minZ, static_cast<double>(source.min[2]));
    maxX = (std::max)(maxX, static_cast<double>(source.max[0]));
    maxY = (std::max)(maxY, static_cast<double>(source.max[1]));
    maxZ = (std::max)(maxZ, static_cast<double>(source.max[2]));
}

} // namespace

GpuLodHierarchyBuildResult BuildGpuLodHierarchy(
    const RecursiveSpatialLodHierarchy& source,
    const std::vector<RecursiveSpatialLodGroupLink>& links,
    GpuLodHierarchy& output,bool preserveExtended) {
    GpuLodHierarchyBuildResult result;
    try {
    if (source.baseTriangleCount == 0 || source.levels.empty() ||
        source.baseGeometry.clusters.empty() ||
        !ValidClusteredMesh(source.baseGeometry,preserveExtended)) {
        result.error = GpuLodHierarchyError::invalidHierarchy;
        return result;
    }

    GpuLodHierarchy candidate;
    candidate.sourceTriangleCount = source.baseTriangleCount;
    std::vector<std::uint32_t> baseClusterIds;
    if (!AppendClusteredMesh(source.baseGeometry, candidate.geometry, baseClusterIds,preserveExtended)) {
        result.error = GpuLodHierarchyError::invalidClusterGeometry;
        return result;
    }
    candidate.baseClusterCount = static_cast<std::uint32_t>(baseClusterIds.size());
    if (!AppendDirectClusterAncestry(
            source.baseGeometry, source.baseTriangleCount, candidate)) {
        result.error = GpuLodHierarchyError::invalidGroupCoverage;
        return result;
    }
    if (source.baseGeometry.sourceTriangleIds.size() != source.baseTriangleCount) {
        result.error = GpuLodHierarchyError::invalidGroupCoverage;
        return result;
    }
    std::vector<std::uint8_t> sourceTriangleCoverage(source.baseTriangleCount, 0u);
    for (const auto triangleId : source.baseGeometry.sourceTriangleIds) {
        if (triangleId >= source.baseTriangleCount || sourceTriangleCoverage[triangleId] != 0u) {
            result.error = GpuLodHierarchyError::invalidGroupCoverage;
            result.offendingGroup = triangleId;
            return result;
        }
        sourceTriangleCoverage[triangleId] = 1u;
    }

    std::vector<std::vector<std::uint32_t>> nodeIds(source.levels.size());
    std::uint64_t nodeTotal = 0;
    for (std::size_t level = 0; level < source.levels.size(); ++level) {
        const auto& inputLevel = source.levels[level];
        if (inputLevel.level != level + 1 || inputLevel.groups.empty()) {
            result.error = GpuLodHierarchyError::invalidHierarchy;
            result.offendingLevel = static_cast<std::uint32_t>(level + 1);
            return result;
        }
        nodeTotal += inputLevel.groups.size();
        if (nodeTotal > UINT32_MAX) {
            result.error = GpuLodHierarchyError::numericOverflow;
            result.offendingLevel = static_cast<std::uint32_t>(level + 1);
            return result;
        }
        nodeIds[level].resize(inputLevel.groups.size());
        for (std::uint32_t group = 0; group < inputLevel.groups.size(); ++group) {
            const auto& representation = inputLevel.groups[group].representation;
            if (inputLevel.groups[group].groupId != group ||
                !std::isfinite(representation.geometricErrorUpperBound) ||
                representation.geometricErrorUpperBound < 0.0 ||
                !ValidClusteredMesh(representation.parentGeometry,preserveExtended) ||
                (preserveExtended && !ValidateClusterSkinningAgainstMesh(
                    representation.parentMesh,representation.parentGeometry))) {
                result.error = GpuLodHierarchyError::invalidHierarchy;
                result.offendingLevel = static_cast<std::uint32_t>(level + 1);
                result.offendingGroup = group;
                return result;
            }
            std::vector<std::uint32_t> mappedClusters;
            if (!AppendClusteredMesh(representation.parentGeometry, candidate.geometry, mappedClusters,preserveExtended)) {
                result.error = GpuLodHierarchyError::invalidClusterGeometry;
                result.offendingLevel = static_cast<std::uint32_t>(level + 1);
                result.offendingGroup = group;
                return result;
            }
            if (!AppendMappedClusterAncestry(
                    representation.parentGeometry,
                    representation.parentTriangleSourceIds,
                    source.baseTriangleCount, candidate)) {
                result.error = GpuLodHierarchyError::invalidGroupCoverage;
                result.offendingLevel = static_cast<std::uint32_t>(level + 1);
                result.offendingGroup = group;
                return result;
            }
            const std::uint32_t nodeIndex = static_cast<std::uint32_t>(candidate.nodes.size());
            nodeIds[level][group] = nodeIndex;
            GpuLodHierarchyNode node;
            node.level = inputLevel.level;
            node.localGeometricError = representation.geometricErrorUpperBound;
            node.coarseClusterIds = std::move(mappedClusters);
            candidate.nodeSourceGroups.emplace_back(inputLevel.level, group);
            candidate.nodes.push_back(std::move(node));
        }
    }

    std::vector<std::vector<std::uint32_t>> parentOfChild(source.levels.size());
    std::vector<std::vector<std::vector<std::uint32_t>>> children(source.levels.size());
    for (std::size_t level = 0; level < source.levels.size(); ++level) {
        parentOfChild[level].assign(source.levels[level].groups.size(), UINT32_MAX);
        children[level].resize(source.levels[level].groups.size());
    }
    for (const auto& link : links) {
        if (link.childLevel == 0 || link.parentLevel != link.childLevel + 1 ||
            link.parentLevel > source.levels.size() ||
            link.childGroupId >= source.levels[link.childLevel - 1].groups.size() ||
            link.parentGroupId >= source.levels[link.parentLevel - 1].groups.size()) {
            result.error = GpuLodHierarchyError::invalidLinks;
            result.offendingLevel = link.parentLevel;
            result.offendingGroup = link.parentGroupId;
            return result;
        }
        auto& parent = parentOfChild[link.childLevel - 1][link.childGroupId];
        if (parent != UINT32_MAX) {
            result.error = GpuLodHierarchyError::invalidLinks;
            result.offendingLevel = link.childLevel;
            result.offendingGroup = link.childGroupId;
            return result;
        }
        parent = link.parentGroupId;
        children[link.parentLevel - 1][link.parentGroupId].push_back(link.childGroupId);
    }

    for (std::size_t level = 0; level + 1 < source.levels.size(); ++level) {
        if (std::find(parentOfChild[level].begin(), parentOfChild[level].end(), UINT32_MAX) !=
            parentOfChild[level].end()) {
            result.error = GpuLodHierarchyError::invalidLinks;
            result.offendingLevel = static_cast<std::uint32_t>(level + 1);
            return result;
        }
    }
    for (std::size_t level = 1; level < source.levels.size(); ++level) {
        for (std::uint32_t group = 0; group < children[level].size(); ++group) {
            if (children[level][group].empty()) {
                result.error = GpuLodHierarchyError::invalidLinks;
                result.offendingLevel = static_cast<std::uint32_t>(level + 1);
                result.offendingGroup = group;
                return result;
            }
        }
    }

    std::vector<std::uint32_t> baseClusterOwners(candidate.baseClusterCount, UINT32_MAX);
    for (std::uint32_t group = 0; group < source.levels[0].groups.size(); ++group) {
        const auto& groupInput = source.levels[0].groups[group];
        auto& node = candidate.nodes[nodeIds[0][group]];
        for (const std::uint32_t childCluster : groupInput.representation.childClusterIds) {
            if (childCluster >= candidate.baseClusterCount || baseClusterOwners[childCluster] != UINT32_MAX) {
                result.error = GpuLodHierarchyError::invalidGroupCoverage;
                result.offendingLevel = 1;
                result.offendingGroup = group;
                return result;
            }
            baseClusterOwners[childCluster] = group;
            node.children.push_back({childCluster, HierarchyChildKind::cluster});
        }
        if (node.children.empty()) {
            result.error = GpuLodHierarchyError::invalidGroupCoverage;
            result.offendingLevel = 1;
            result.offendingGroup = group;
            return result;
        }
    }
    if (std::find(baseClusterOwners.begin(), baseClusterOwners.end(), UINT32_MAX) !=
        baseClusterOwners.end()) {
        result.error = GpuLodHierarchyError::invalidGroupCoverage;
        result.offendingLevel = 1;
        return result;
    }

    for (std::size_t level = 1; level < source.levels.size(); ++level) {
        for (std::uint32_t group = 0; group < source.levels[level].groups.size(); ++group) {
            auto& node = candidate.nodes[nodeIds[level][group]];
            for (const std::uint32_t childGroup : children[level][group]) {
                if (childGroup >= nodeIds[level - 1].size()) {
                    result.error = GpuLodHierarchyError::invalidLinks;
                    result.offendingLevel = static_cast<std::uint32_t>(level + 1);
                    result.offendingGroup = group;
                    return result;
                }
                node.children.push_back({nodeIds[level - 1][childGroup], HierarchyChildKind::node});
            }
            if (node.children.empty()) {
                result.error = GpuLodHierarchyError::invalidLinks;
                result.offendingLevel = static_cast<std::uint32_t>(level + 1);
                result.offendingGroup = group;
                return result;
            }
        }
    }

    // Compute conservative inherited error from fine to coarse.
    for (std::size_t level = 0; level < source.levels.size(); ++level) {
        for (std::uint32_t group = 0; group < source.levels[level].groups.size(); ++group) {
            auto& node = candidate.nodes[nodeIds[level][group]];
            double inherited = 0.0;
            if (level > 0) {
                for (const auto childGroup : children[level][group])
                    inherited = (std::max)(inherited,
                        candidate.nodes[nodeIds[level - 1][childGroup]].cumulativeGeometricError);
            }
            node.cumulativeGeometricError = inherited + node.localGeometricError;
            if (!std::isfinite(node.cumulativeGeometricError) ||
                node.cumulativeGeometricError > std::numeric_limits<float>::max()) {
                result.error = GpuLodHierarchyError::numericOverflow;
                result.offendingLevel = static_cast<std::uint32_t>(level + 1);
                result.offendingGroup = group;
                return result;
            }
        }
    }

    // Bounds enclose both the coarse representation and every finer child.
    for (std::size_t level = 0; level < source.levels.size(); ++level) {
        for (std::uint32_t group = 0; group < source.levels[level].groups.size(); ++group) {
            auto& node = candidate.nodes[nodeIds[level][group]];
            double minX = std::numeric_limits<double>::infinity();
            double minY = minX, minZ = minX;
            double maxX = -minX, maxY = -minX, maxZ = -minX;
            for (const auto clusterId : node.coarseClusterIds)
                IncludeBounds(candidate.geometry.clusters[clusterId].bounds,
                    minX, minY, minZ, maxX, maxY, maxZ);
            for (const auto& child : node.children) {
                if (child.kind == HierarchyChildKind::cluster) {
                    IncludeBounds(candidate.geometry.clusters[child.index].bounds,
                        minX, minY, minZ, maxX, maxY, maxZ);
                } else {
                    const auto& childBounds = candidate.nodes[child.index].bounds;
                    minX = (std::min)(minX, static_cast<double>(childBounds.min[0]));
                    minY = (std::min)(minY, static_cast<double>(childBounds.min[1]));
                    minZ = (std::min)(minZ, static_cast<double>(childBounds.min[2]));
                    maxX = (std::max)(maxX, static_cast<double>(childBounds.max[0]));
                    maxY = (std::max)(maxY, static_cast<double>(childBounds.max[1]));
                    maxZ = (std::max)(maxZ, static_cast<double>(childBounds.max[2]));
                }
            }
            if (!std::isfinite(minX) || !std::isfinite(minY) || !std::isfinite(minZ) ||
                !std::isfinite(maxX) || !std::isfinite(maxY) || !std::isfinite(maxZ)) {
                result.error = GpuLodHierarchyError::invalidBounds;
                result.offendingLevel = static_cast<std::uint32_t>(level + 1);
                result.offendingGroup = group;
                return result;
            }
            node.bounds.min[0] = static_cast<float>(minX);
            node.bounds.min[1] = static_cast<float>(minY);
            node.bounds.min[2] = static_cast<float>(minZ);
            node.bounds.max[0] = static_cast<float>(maxX);
            node.bounds.max[1] = static_cast<float>(maxY);
            node.bounds.max[2] = static_cast<float>(maxZ);
            const double cx = (minX + maxX) * 0.5;
            const double cy = (minY + maxY) * 0.5;
            const double cz = (minZ + maxZ) * 0.5;
            node.bounds.sphereCenter[0] = static_cast<float>(cx);
            node.bounds.sphereCenter[1] = static_cast<float>(cy);
            node.bounds.sphereCenter[2] = static_cast<float>(cz);
            const double dx = maxX - cx, dy = maxY - cy, dz = maxZ - cz;
            const double radius = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (!std::isfinite(radius) || radius > std::numeric_limits<float>::max()) {
                result.error = GpuLodHierarchyError::invalidBounds;
                result.offendingLevel = static_cast<std::uint32_t>(level + 1);
                result.offendingGroup = group;
                return result;
            }
            node.bounds.sphereRadius = static_cast<float>(radius);
            node.bounds.geometricError = static_cast<float>(node.cumulativeGeometricError);
        }
    }

    const std::size_t topLevel = source.levels.size() - 1;
    for (std::uint32_t group = 0; group < nodeIds[topLevel].size(); ++group)
        candidate.rootNodes.push_back(nodeIds[topLevel][group]);

    if (!ValidateGpuLodHierarchy(candidate,preserveExtended)) {
        result.error = GpuLodHierarchyError::invalidHierarchy;
        return result;
    }
    output = std::move(candidate);
    return result;
    } catch (const std::bad_alloc&) {
        result.error = GpuLodHierarchyError::allocationFailed;
        return result;
    }
}

bool ValidateGpuLodHierarchy(const GpuLodHierarchy& hierarchy,bool preserveExtended) {
    if (hierarchy.baseClusterCount == 0 ||
        hierarchy.baseClusterCount > hierarchy.geometry.clusters.size() ||
        hierarchy.nodes.empty() || hierarchy.rootNodes.empty() ||
        hierarchy.sourceTriangleCount == 0u ||
        hierarchy.clusterSourceTriangleOffsets.size() !=
            hierarchy.geometry.clusters.size() + 1u ||
        hierarchy.clusterSourceTriangleOffsets.empty() ||
        hierarchy.clusterSourceTriangleOffsets.front() != 0u ||
        hierarchy.clusterSourceTriangleOffsets.back() !=
            hierarchy.clusterSourceTriangleIds.size() ||
        !ValidClusteredMesh(hierarchy.geometry,preserveExtended)) return false;

    detail::ExactTriangleCoverage baseAncestryCoverage(hierarchy.sourceTriangleCount);
    for (std::size_t cluster = 0;
         cluster < hierarchy.geometry.clusters.size(); ++cluster) {
        const auto first = hierarchy.clusterSourceTriangleOffsets[cluster];
        const auto last = hierarchy.clusterSourceTriangleOffsets[cluster + 1u];
        if (first > last ||
            last > hierarchy.clusterSourceTriangleIds.size() ||
            first == last)
            return false;
        for (std::uint64_t i = first; i < last; ++i) {
            const auto triangle =
                hierarchy.clusterSourceTriangleIds[static_cast<std::size_t>(i)];
            if (triangle >= hierarchy.sourceTriangleCount) return false;
            if (cluster < hierarchy.baseClusterCount &&
                !baseAncestryCoverage.Visit(triangle)) return false;
        }
        if (cluster < hierarchy.baseClusterCount &&
            last - first != hierarchy.geometry.clusters[cluster].triangleCount)
            return false;
    }
    if (!baseAncestryCoverage.Complete()) return false;

    const auto contains = [](const ClusterBounds& outer, const ClusterBounds& inner) noexcept {
        constexpr double epsilon = 1.0e-4;
        for (int axis = 0; axis < 3; ++axis) {
            if (outer.min[axis] > static_cast<double>(inner.min[axis]) + epsilon ||
                outer.max[axis] < static_cast<double>(inner.max[axis]) - epsilon) return false;
        }
        return true;
    };

    std::vector<std::uint32_t> parentCounts(hierarchy.nodes.size(), 0u);
    std::vector<std::uint32_t> baseClusterCounts(hierarchy.baseClusterCount, 0u);
    std::vector<std::uint32_t> coarseClusterCounts(hierarchy.geometry.clusters.size(), 0u);
    std::vector<std::uint8_t> isRoot(hierarchy.nodes.size(), 0u);
    std::uint32_t rootLevel = 0;
    for (const auto root : hierarchy.rootNodes) {
        if (root >= hierarchy.nodes.size() || isRoot[root]) return false;
        isRoot[root] = 1u;
        const auto level = hierarchy.nodes[root].level;
        if (rootLevel == 0) rootLevel = level;
        else if (rootLevel != level) return false;
    }

    for (std::size_t nodeIndex = 0; nodeIndex < hierarchy.nodes.size(); ++nodeIndex) {
        const auto& node = hierarchy.nodes[nodeIndex];
        if (node.level == 0 || node.children.empty() || node.coarseClusterIds.empty() ||
            !std::isfinite(node.localGeometricError) || node.localGeometricError < 0.0 ||
            !std::isfinite(node.cumulativeGeometricError) ||
            node.cumulativeGeometricError < node.localGeometricError ||
            std::abs(static_cast<double>(node.bounds.geometricError) -
                     node.cumulativeGeometricError) > 1.0e-4) return false;

        for (int axis = 0; axis < 3; ++axis) {
            if (!std::isfinite(node.bounds.min[axis]) || !std::isfinite(node.bounds.max[axis]) ||
                !std::isfinite(node.bounds.sphereCenter[axis]) ||
                node.bounds.min[axis] > node.bounds.max[axis]) return false;
        }
        if (!std::isfinite(node.bounds.sphereRadius) || node.bounds.sphereRadius < 0.0f)
            return false;
        const double radius = node.bounds.sphereRadius + 1.0e-4;
        for (std::uint32_t corner = 0; corner < 8; ++corner) {
            double distanceSquared = 0.0;
            for (int axis = 0; axis < 3; ++axis) {
                const double coordinate = (corner & (1u << axis))
                    ? node.bounds.max[axis] : node.bounds.min[axis];
                const double delta = coordinate - node.bounds.sphereCenter[axis];
                distanceSquared += delta * delta;
            }
            if (distanceSquared > radius * radius) return false;
        }

        double maximumChildError = 0.0;
        for (const auto clusterId : node.coarseClusterIds) {
            if (clusterId < hierarchy.baseClusterCount ||
                clusterId >= hierarchy.geometry.clusters.size()) return false;
            ++coarseClusterCounts[clusterId];
            if (!contains(node.bounds, hierarchy.geometry.clusters[clusterId].bounds)) return false;
        }
        for (const auto& child : node.children) {
            if (child.kind == HierarchyChildKind::cluster) {
                if (node.level != 1 || child.index >= hierarchy.baseClusterCount) return false;
                ++baseClusterCounts[child.index];
                if (!contains(node.bounds, hierarchy.geometry.clusters[child.index].bounds)) return false;
            } else {
                if (node.level <= 1 || child.index >= hierarchy.nodes.size() ||
                    child.index == nodeIndex) return false;
                const auto& childNode = hierarchy.nodes[child.index];
                if (childNode.level + 1 != node.level ||
                    !contains(node.bounds, childNode.bounds)) return false;
                maximumChildError = (std::max)(maximumChildError, childNode.cumulativeGeometricError);
                ++parentCounts[child.index];
            }
        }
        if (std::abs(node.cumulativeGeometricError -
                     (node.localGeometricError + maximumChildError)) > 1.0e-6) return false;
    }

    for (const auto count : baseClusterCounts) if (count != 1u) return false;
    for (std::size_t cluster = hierarchy.baseClusterCount;
         cluster < coarseClusterCounts.size(); ++cluster)
        if (coarseClusterCounts[cluster] != 1u) return false;
    for (std::size_t node = 0; node < hierarchy.nodes.size(); ++node) {
        if (isRoot[node]) {
            if (parentCounts[node] != 0u) return false;
        } else if (parentCounts[node] != 1u) return false;
    }

    // Reject detached cycles as well as malformed parent counts.
    std::vector<std::uint8_t> visited(hierarchy.nodes.size(), 0u);
    std::vector<std::uint32_t> pending(hierarchy.rootNodes.begin(), hierarchy.rootNodes.end());
    while (!pending.empty()) {
        const auto nodeIndex = pending.back();
        pending.pop_back();
        if (nodeIndex >= hierarchy.nodes.size() || visited[nodeIndex]) return false;
        visited[nodeIndex] = 1u;
        for (const auto& child : hierarchy.nodes[nodeIndex].children)
            if (child.kind == HierarchyChildKind::node) pending.push_back(child.index);
    }
    return std::find(visited.begin(), visited.end(), 0u) == visited.end();
}
bool ValidateGpuLodHierarchySource(const MeshData& source,
                                   const GpuLodHierarchy& hierarchy,
                                   bool preserveExtended) noexcept {
    try {
        const auto& g = hierarchy.geometry;
        if (source.indices.empty() || source.indices.size() % 3u ||
            source.indices.size() / 3u != hierarchy.sourceTriangleCount ||
            !ValidateMeshAttributeStreams(source) ||
            !ValidateGpuLodHierarchy(hierarchy, preserveExtended) ||
            source.normals.empty() != g.normals.empty() ||
            source.tangents.empty() != g.tangents.empty() ||
            source.texcoords0.empty() != g.texcoords0.empty() ||
            source.jointIndices.empty() != g.jointIndices.empty() ||
            source.jointWeights.empty() != g.jointWeights.empty() ||
            source.jointIndices1.empty() != g.jointIndices1.empty() ||
            source.jointWeights1.empty() != g.jointWeights1.empty() ||
            source.triangleMaterialIds.empty() != g.triangleMaterialIds.empty() ||
            source.jointInverseTransposeNormals != g.jointInverseTransposeNormals ||
            source.dualQuaternionSkinning != g.dualQuaternionSkinning)
            return false;
        // ValidateGpuLodHierarchy already proves a complete unique base ancestry.
        // Bind every geometry triangle to that same ancestry ID in corner order.
        const auto equalStream = [](const auto& a, const auto& b,
                                    std::size_t i, std::size_t j) {
            return a.empty() || a[i] == b[j];
        };
        for (std::size_t cid = 0; cid < hierarchy.baseClusterCount; ++cid) {
            const auto& c = g.clusters[cid];
            const auto first = hierarchy.clusterSourceTriangleOffsets[cid];
            for (std::size_t t = 0; t < c.triangleCount; ++t) {
                const auto slot = std::size_t(c.sourceTriangleOffset) + t;
                const auto tri = g.sourceTriangleIds[slot];
                if (tri != hierarchy.clusterSourceTriangleIds[std::size_t(first)+t] ||
                    !equalStream(source.triangleMaterialIds,g.triangleMaterialIds,tri,slot))
                    return false;
                for (std::size_t k = 0; k < 3u; ++k) {
                    const auto src = source.indices[std::size_t(tri)*3u+k];
                    const auto dst = std::size_t(c.vertexOffset) +
                        g.indices[std::size_t(c.indexOffset)+t*3u+k];
                    if (src >= source.vertices.size()) return false;
                    const auto& a = source.vertices[src];
                    const auto& b = g.vertices[dst];
                    for (std::size_t axis=0; axis<3u; ++axis)
                        if (a.position[axis]!=b.position[axis] ||
                            a.color[axis]!=b.color[axis]) return false;
                    if (!equalStream(source.normals,g.normals,src,dst) ||
                        !equalStream(source.tangents,g.tangents,src,dst) ||
                        !equalStream(source.texcoords0,g.texcoords0,src,dst) ||
                        !equalStream(source.jointIndices,g.jointIndices,src,dst) ||
                        !equalStream(source.jointWeights,g.jointWeights,src,dst) ||
                        !equalStream(source.jointIndices1,g.jointIndices1,src,dst) ||
                        !equalStream(source.jointWeights1,g.jointWeights1,src,dst))
                        return false;
                }
            }
        }
        return true;
    } catch (const std::bad_alloc&) {
        return false;
    }
}

namespace {
// Key all authored corner attributes, not merely position. In particular,
// UV/normal splits are separate source boundary edges rather than silently
// welded seams. Signed zero is the sole canonicalization, matching the
// existing numerical equality contract of exact source triangles.
using PbrCornerKey=std::array<std::uint32_t,15>;
struct PbrEdgeOccurrence {
    PbrCornerKey a{},b{};
    bool forward=false;
    bool operator==(const PbrEdgeOccurrence&)const noexcept=default;
};
std::uint32_t PbrCornerBits(float value)noexcept{
    return value==0.f?0u:std::bit_cast<std::uint32_t>(value);
}
template<class Geometry>
PbrCornerKey MakePbrCornerKey(const Geometry& mesh,std::size_t vertex)noexcept{
    PbrCornerKey key{};
    const auto& v=mesh.vertices[vertex];
    for(std::size_t i=0;i<3;++i){
        key[i]=PbrCornerBits(v.position[i]);
        key[3+i]=PbrCornerBits(v.color[i]);
        key[6+i]=PbrCornerBits(mesh.normals[vertex][i]);
    }
    if(!mesh.tangents.empty())for(std::size_t i=0;i<4;++i)
        key[9+i]=PbrCornerBits(mesh.tangents[vertex][i]);
    key[13]=PbrCornerBits(mesh.texcoords0[vertex][0]);
    key[14]=PbrCornerBits(mesh.texcoords0[vertex][1]);
    return key;
}
bool SameCornerPosition(const PbrCornerKey& a,const PbrCornerKey& b)noexcept{
    return a[0]==b[0]&&a[1]==b[1]&&a[2]==b[2];
}
template<class Geometry>
bool AppendPbrTriangleEdges(const Geometry& mesh,std::size_t a,std::size_t b,std::size_t c,
                            std::vector<PbrEdgeOccurrence>& edges){
    const PbrCornerKey keys[3]={MakePbrCornerKey(mesh,a),MakePbrCornerKey(mesh,b),MakePbrCornerKey(mesh,c)};
    // Reject a repeated geometric endpoint even if its attributes differ.
    for(std::size_t i=0;i<3;++i){
        const auto& u=keys[i];const auto& v=keys[(i+1)%3];
        if(SameCornerPosition(u,v))return false;
        const bool forward=u<v;
        edges.push_back(forward?PbrEdgeOccurrence{u,v,true}:PbrEdgeOccurrence{v,u,false});
    }
    // Collinear faces have no reliable oriented surface boundary.
    const auto& p=mesh.vertices[a];const auto& q=mesh.vertices[b];const auto& r=mesh.vertices[c];
    const double ux=double(q.position[0])-p.position[0],uy=double(q.position[1])-p.position[1],uz=double(q.position[2])-p.position[2];
    const double vx=double(r.position[0])-p.position[0],vy=double(r.position[1])-p.position[1],vz=double(r.position[2])-p.position[2];
    const double x=uy*vz-uz*vy,y=uz*vx-ux*vz,z=ux*vy-uy*vx;
    return std::isfinite(x)&&std::isfinite(y)&&std::isfinite(z)&&(x!=0.0||y!=0.0||z!=0.0);
}
bool CompactOrientedPbrBoundary(std::vector<PbrEdgeOccurrence>& edges){
    const auto less=[](const auto& a,const auto& b){
        return a.a!=b.a?a.a<b.a:a.b<b.b;
    };
    const auto same=[](const auto& a,const auto& b){return a.a==b.a&&a.b==b.b;};
    std::sort(edges.begin(),edges.end(),less);
    std::size_t boundary=0;
    for(std::size_t i=0;i<edges.size();){
        std::size_t j=i+1;
        while(j<edges.size()&&same(edges[i],edges[j]))++j;
        if(j-i==1)edges[boundary++]=edges[i];
        else if(j-i!=2||edges[i].forward==edges[i+1].forward)return false;
        i=j;
    }
    edges.resize(boundary);
    return true;
}
}

bool CertifyGpuLodStaticPbrNodeBoundariesV1(const MeshData& source,
    const GpuLodHierarchy& hierarchy,std::vector<NativePbrNodeBoundaryProofV1>& output,
    const NativePbrBoundaryLimitsV1& limits) noexcept {
    try{
        if(!limits.maxComparedTrianglesPerNode||limits.maxComparedTrianglesPerNode>16384||
           !limits.maxComparedTrianglesTotal||limits.maxComparedTrianglesTotal>262144||
           source.normals.empty()||source.texcoords0.empty()||
           !source.jointIndices.empty()||!source.jointWeights.empty()||
           !source.jointIndices1.empty()||!source.jointWeights1.empty()||
           !source.triangleMaterialIds.empty()||
           !ValidateGpuLodHierarchySource(source,hierarchy))return false;
        std::vector<NativePbrNodeBoundaryProofV1> candidate(hierarchy.nodes.size());
        const auto& g=hierarchy.geometry;
        std::uint64_t total=0;
        for(std::size_t i=0;i<hierarchy.nodes.size();++i){
            auto& proof=candidate[i];
            const auto& node=hierarchy.nodes[i];
            std::uint64_t sourceCount=0,coarseCount=0;
            for(const auto cid:node.coarseClusterIds){
                sourceCount+=hierarchy.clusterSourceTriangleOffsets[cid+1]-hierarchy.clusterSourceTriangleOffsets[cid];
                coarseCount+=g.clusters[cid].triangleCount;
            }
            if(sourceCount>UINT32_MAX||coarseCount>UINT32_MAX||
               sourceCount+coarseCount>limits.maxComparedTrianglesPerNode||
               sourceCount+coarseCount>limits.maxComparedTrianglesTotal-total)continue;
            total+=sourceCount+coarseCount;
            proof.sourceTriangles=static_cast<std::uint32_t>(sourceCount);
            proof.coarseTriangles=static_cast<std::uint32_t>(coarseCount);
            std::vector<std::uint32_t> ancestry;
            ancestry.reserve(static_cast<std::size_t>(sourceCount));
            for(const auto cid:node.coarseClusterIds){
                const auto first=hierarchy.clusterSourceTriangleOffsets[cid];
                const auto end=hierarchy.clusterSourceTriangleOffsets[cid+1];
                for(auto j=first;j<end;++j)ancestry.push_back(hierarchy.clusterSourceTriangleIds[static_cast<std::size_t>(j)]);
            }
            std::sort(ancestry.begin(),ancestry.end());
            if(std::adjacent_find(ancestry.begin(),ancestry.end())!=ancestry.end())return false;
            std::vector<PbrEdgeOccurrence> sourceEdges,coarseEdges;
            sourceEdges.reserve(3u*ancestry.size());
            coarseEdges.reserve(static_cast<std::size_t>(3u*coarseCount));
            bool valid=true;
            for(const auto triangle:ancestry){
                const auto j=std::size_t(triangle)*3u;
                if(!AppendPbrTriangleEdges(source,source.indices[j],source.indices[j+1],source.indices[j+2],sourceEdges)){
                    valid=false;break;
                }
            }
            if(valid)for(const auto cid:node.coarseClusterIds){
                const auto& c=g.clusters[cid];
                for(std::size_t j=0;j<c.indexCount;j+=3u){
                    const auto first=std::size_t(c.indexOffset)+j;
                    const auto offset=std::size_t(c.vertexOffset);
                    if(!AppendPbrTriangleEdges(g,offset+g.indices[first],offset+g.indices[first+1],offset+g.indices[first+2],coarseEdges)){
                        valid=false;break;
                    }
                }
                if(!valid)break;
            }
            if(!valid||!CompactOrientedPbrBoundary(sourceEdges)||!CompactOrientedPbrBoundary(coarseEdges)){
                proof.status=NativePbrNodeBoundaryStatusV1::nonManifoldOrDegenerate;continue;
            }
            proof.sourceBoundaryEdges=static_cast<std::uint32_t>(sourceEdges.size());
            proof.coarseBoundaryEdges=static_cast<std::uint32_t>(coarseEdges.size());
            proof.status=sourceEdges==coarseEdges?NativePbrNodeBoundaryStatusV1::exact:
                NativePbrNodeBoundaryStatusV1::boundaryMismatch;
        }
        output=std::move(candidate);
        return true;
    }catch(const std::bad_alloc&){return false;}
}

bool SelectCertifiedPbrFrontierV1(const GpuLodHierarchy& hierarchy,
    std::span<const NativePbrNodeBoundaryProofV1> certificates,
    std::span<const double> projected,std::span<const std::uint8_t> previous,
    double refine,double coarsen,CertifiedPbrFrontierV1& output) noexcept{
    try{
        constexpr std::size_t limit=262144;
        const auto count=hierarchy.nodes.size(),clusters=hierarchy.geometry.clusters.size();
        if(!count||count>limit||!clusters||clusters>limit||
           !hierarchy.sourceTriangleCount||hierarchy.sourceTriangleCount>limit||
           !hierarchy.baseClusterCount||hierarchy.baseClusterCount>clusters||
           hierarchy.rootNodes.empty()||hierarchy.rootNodes.size()>count||
           hierarchy.clusterSourceTriangleOffsets.size()!=clusters+1||
           certificates.size()!=count||projected.size()!=count||previous.size()!=count||
           !std::isfinite(refine)||!std::isfinite(coarsen)||coarsen<0.0||refine<=coarsen)return false;
        for(std::size_t i=0;i<count;++i)
            if(!std::isfinite(projected[i])||projected[i]<0.0||previous[i]>1)return false;
        CertifiedPbrFrontierV1 candidate;
        candidate.coarseStates.assign(previous.begin(),previous.end());
        std::vector<std::uint8_t> visited(count,0);
        std::vector<std::uint32_t> stack(hierarchy.rootNodes.begin(),hierarchy.rootNodes.end());
        while(!stack.empty()){
            const auto id=stack.back();stack.pop_back();
            if(id>=count||visited[id])return false;
            visited[id]=1;
            const auto& node=hierarchy.nodes[id];
            if(node.children.empty()||node.coarseClusterIds.empty())return false;
            const auto decision=DecideLodTransition(projected[id],refine,coarsen,
                previous[id]?RepresentationState::parent:RepresentationState::children);
            if(!decision)return false;
            const bool select=certificates[id]&&(previous[id]?
                decision.transition!=LodTransition::refineToChildren:
                decision.transition==LodTransition::coarsenToParent);
            candidate.coarseStates[id]=select?1u:0u;
            if(select){
                if(node.coarseClusterIds.size()>clusters-candidate.clusters.size())return false;
                for(auto cluster:node.coarseClusterIds){
                    if(cluster<hierarchy.baseClusterCount||cluster>=clusters)return false;
                    candidate.clusters.push_back(cluster);
                }
                ++candidate.coarseNodes;
            }else{
                for(const auto& child:node.children){
                    if(child.kind==HierarchyChildKind::node){
                        if(child.index>=count||stack.size()>=count)return false;
                        stack.push_back(child.index);
                    }else if(child.kind==HierarchyChildKind::cluster){
                        if(child.index>=hierarchy.baseClusterCount||candidate.clusters.size()>=clusters)return false;
                        candidate.clusters.push_back(child.index);++candidate.baseClusters;
                    }else return false;
                }
            }
        }
        if(candidate.clusters.empty())return false;
        std::sort(candidate.clusters.begin(),candidate.clusters.end());
        if(std::adjacent_find(candidate.clusters.begin(),candidate.clusters.end())!=candidate.clusters.end())return false;
        std::vector<std::uint8_t> covered(hierarchy.sourceTriangleCount,0);
        std::size_t coveredCount=0;
        for(const auto cid:candidate.clusters){
            const auto first=hierarchy.clusterSourceTriangleOffsets[cid],end=hierarchy.clusterSourceTriangleOffsets[cid+1];
            if(first>=end||end>hierarchy.clusterSourceTriangleIds.size())return false;
            for(auto j=first;j<end;++j){
                const auto source=hierarchy.clusterSourceTriangleIds[static_cast<std::size_t>(j)];
                if(source>=covered.size()||covered[source])return false;
                covered[source]=1;++coveredCount;
            }
            candidate.selectedTriangles+=hierarchy.geometry.clusters[cid].triangleCount;
        }
        if(coveredCount!=covered.size())return false;
        output=std::move(candidate);return true;
    }catch(const std::bad_alloc&){return false;}
}

static bool ValidateCertifiedPbrFrontierClusters(const GpuLodHierarchy& hierarchy,
    std::span<const NativePbrNodeBoundaryProofV1> certificates,
    std::span<const std::uint32_t> proposed,
    std::span<const std::uint8_t> previous,
    CertifiedPbrFrontierV1& output,
    const CertifiedPbrGpuSelectionInputV1* input) noexcept{
    try{
        constexpr std::size_t limit=262144;
        const auto count=hierarchy.nodes.size(),clusters=hierarchy.geometry.clusters.size();
        if(!count||count>limit||!clusters||clusters>limit||
           !hierarchy.sourceTriangleCount||hierarchy.sourceTriangleCount>limit||
           !hierarchy.baseClusterCount||hierarchy.baseClusterCount>clusters||
           hierarchy.rootNodes.empty()||hierarchy.rootNodes.size()>count||
           hierarchy.clusterSourceTriangleOffsets.size()!=clusters+1||
           certificates.size()!=count||previous.size()!=count||
           proposed.empty()||proposed.size()>clusters)return false;
        if(std::any_of(previous.begin(),previous.end(),[](auto v){return v>1;}))return false;
        // A selected ID is consumed exactly once, by a whole certified node
        // or a lossless child. An otherwise complete ancestry partition is
        // insufficient when it contains only part of a certified node.
        std::vector<std::uint8_t> membership(clusters,0);
        for(auto id:proposed){
            if(id>=clusters||membership[id])return false;
            membership[id]=1;
        }
        CertifiedPbrFrontierV1 candidate;
        candidate.coarseStates.assign(previous.begin(),previous.end());
        std::vector<std::uint8_t> visited(count,0);
        std::vector<std::uint32_t> stack(hierarchy.rootNodes.begin(),hierarchy.rootNodes.end());
        std::size_t consumed=0;
        auto consume=[&](std::uint32_t id){
            if(id>=clusters||membership[id]!=1)return false;
            membership[id]=2;++consumed;return true;
        };
        while(!stack.empty()){
            const auto id=stack.back();stack.pop_back();
            if(id>=count||visited[id])return false;
            visited[id]=1;
            const auto& node=hierarchy.nodes[id];
            if(node.children.empty()||node.coarseClusterIds.empty()||
               node.coarseClusterIds.size()>clusters||node.children.size()>clusters+count)return false;
            bool coarse=false;
            for(auto cid:node.coarseClusterIds){
                if(cid<hierarchy.baseClusterCount||cid>=clusters)return false;
                if(membership[cid])coarse=true;
            }
            if(input){
                const auto& key=input->nodes[id];
                const bool wasCoarse=previous[id]!=0;
                const auto high=wasCoarse?input->refineHigh:input->coarsenHigh;
                const auto low=wasCoarse?input->refineLow:input->coarsenLow;
                const bool below=key.errorHigh<high||(key.errorHigh==high&&key.errorLow<low);
                const bool equal=key.errorHigh==high&&key.errorLow==low;
                const bool expected=certificates[id]&&(below||(wasCoarse&&equal));
                if(coarse!=expected)return false;
            }
            candidate.coarseStates[id]=coarse?1u:0u;
            if(coarse){
                if(!certificates[id])return false;
                for(auto cid:node.coarseClusterIds)if(!consume(cid))return false;
                ++candidate.coarseNodes;
            }else{
                for(const auto& child:node.children){
                    if(child.kind==HierarchyChildKind::node){
                        if(child.index>=count||stack.size()>=count)return false;
                        stack.push_back(child.index);
                    }else if(child.kind==HierarchyChildKind::cluster){
                        if(child.index>=hierarchy.baseClusterCount||!consume(child.index))return false;
                        ++candidate.baseClusters;
                    }else return false;
                }
            }
        }
        if(consumed!=proposed.size())return false;
        candidate.clusters.assign(proposed.begin(),proposed.end());
        std::sort(candidate.clusters.begin(),candidate.clusters.end());
        std::vector<std::uint8_t> covered(hierarchy.sourceTriangleCount,0);
        std::size_t coveredCount=0;
        for(auto cid:candidate.clusters){
            const auto first=hierarchy.clusterSourceTriangleOffsets[cid],end=hierarchy.clusterSourceTriangleOffsets[cid+1];
            if(first>=end||end>hierarchy.clusterSourceTriangleIds.size())return false;
            for(auto j=first;j<end;++j){
                const auto source=hierarchy.clusterSourceTriangleIds[static_cast<std::size_t>(j)];
                if(source>=covered.size()||covered[source])return false;
                covered[source]=1;++coveredCount;
            }
            candidate.selectedTriangles+=hierarchy.geometry.clusters[cid].triangleCount;
        }
        if(coveredCount!=covered.size())return false;
        output=std::move(candidate);return true;
    }catch(const std::bad_alloc&){return false;}
}

bool ValidateCertifiedPbrFrontierClustersV1(const GpuLodHierarchy& hierarchy,
    std::span<const NativePbrNodeBoundaryProofV1> certificates,
    std::span<const std::uint32_t> proposed,
    std::span<const std::uint8_t> previous,
    CertifiedPbrFrontierV1& output) noexcept{
    return ValidateCertifiedPbrFrontierClusters(hierarchy,certificates,proposed,previous,output,nullptr);
}

bool AdmitCertifiedPbrGpuFrontierV1(const GpuLodHierarchy& hierarchy,
    std::span<const NativePbrNodeBoundaryProofV1> certificates,
    std::span<const std::uint8_t> previous,
    const CertifiedPbrGpuSelectionInputV1& input,
    std::span<const std::uint32_t> flags,
    CertifiedPbrFrontierV1& output) noexcept{
    if(input.nodes.size()!=hierarchy.nodes.size()||flags.size()!=hierarchy.geometry.clusters.size()||
       flags.size()>262144)return false;
    try{
        std::vector<std::uint32_t> proposed;
        proposed.reserve(flags.size());
        for(std::size_t cluster=0;cluster<flags.size();++cluster){
            if(flags[cluster]>1u)return false;
            if(flags[cluster])proposed.push_back(static_cast<std::uint32_t>(cluster));
        }
        return ValidateCertifiedPbrFrontierClusters(hierarchy,certificates,proposed,previous,output,&input);
    }catch(const std::bad_alloc&){return false;}
}

bool BuildCertifiedPbrGpuSelectionInputV1(const GpuLodHierarchy& hierarchy,
    std::span<const NativePbrNodeBoundaryProofV1> certificates,
    std::span<const double> projected,
    std::span<const std::uint8_t> previous,
    double refine,double coarsen,CertifiedPbrGpuSelectionInputV1& output) noexcept{
    static_assert(sizeof(double)==8&&std::numeric_limits<double>::is_iec559);
    try{
        constexpr std::size_t limit=262144;
        const auto count=hierarchy.nodes.size(),clusters=hierarchy.geometry.clusters.size();
        if(!count||count>limit||!clusters||clusters>limit||
           !hierarchy.baseClusterCount||hierarchy.baseClusterCount>clusters||
           hierarchy.rootNodes.empty()||hierarchy.rootNodes.size()>count||
           certificates.size()!=count||projected.size()!=count||previous.size()!=count||
           !std::isfinite(refine)||!std::isfinite(coarsen)||coarsen<0.0||refine<=coarsen)return false;
        auto words=[](double n,std::uint32_t& lo,std::uint32_t& hi){
            const auto bits=std::bit_cast<std::uint64_t>(n==0.0?0.0:n);
            lo=static_cast<std::uint32_t>(bits);hi=static_cast<std::uint32_t>(bits>>32);
        };
        CertifiedPbrGpuSelectionInputV1 candidate;
        candidate.nodes.resize(count);candidate.clusters.resize(clusters);
        words(refine,candidate.refineLow,candidate.refineHigh);
        words(coarsen,candidate.coarsenLow,candidate.coarsenHigh);
        std::vector<std::uint8_t> seen(count,0);
        std::vector<std::pair<std::uint32_t,std::uint32_t>> frontier;
        frontier.reserve(count);
        for(auto root:hierarchy.rootNodes){
            if(root>=count||seen[root])return false;
            seen[root]=1;frontier.emplace_back(root,1u);
        }
        auto owner=[&](std::uint32_t c,std::uint32_t n,bool coarse){
            if(c>=clusters||(coarse?c<hierarchy.baseClusterCount:c>=hierarchy.baseClusterCount)||
               candidate.clusters[c].owner!=UINT32_MAX)return false;
            candidate.clusters[c]={n,coarse?1u:0u};return true;
        };
        for(std::size_t slot=0;slot<frontier.size();++slot){
            const auto [id,depth]=frontier[slot];
            const auto& node=hierarchy.nodes[id];
            if(node.children.empty()||node.coarseClusterIds.empty()||
               node.children.size()>clusters+count||node.coarseClusterIds.size()>clusters||
               !std::isfinite(projected[id])||projected[id]<0.0||previous[id]>1)return false;
            auto& packed=candidate.nodes[id];
            packed.flags=(certificates[id]?1u:0u)|(previous[id]?2u:0u);
            words(projected[id],packed.errorLow,packed.errorHigh);
            for(auto c:node.coarseClusterIds)if(!owner(c,id,true))return false;
            for(const auto& child:node.children){
                if(child.kind==HierarchyChildKind::node){
                    if(child.index>=count||seen[child.index]||depth>=64)return false;
                    seen[child.index]=1;candidate.nodes[child.index].parent=id;
                    frontier.emplace_back(child.index,depth+1);
                }else if(child.kind==HierarchyChildKind::cluster){
                    if(!owner(child.index,id,false))return false;
                }else return false;
            }
        }
        if(frontier.size()!=count||std::any_of(candidate.clusters.begin(),candidate.clusters.end(),
            [](const auto& c){return c.owner==UINT32_MAX;}))return false;
        output=std::move(candidate);return true;
    }catch(const std::bad_alloc&){return false;}
}

const char* GpuLodHierarchyErrorMessage(GpuLodHierarchyError error) noexcept {
    switch (error) {
    case GpuLodHierarchyError::none: return "no error";
    case GpuLodHierarchyError::invalidHierarchy: return "invalid recursive LOD hierarchy";
    case GpuLodHierarchyError::invalidLinks: return "invalid or incomplete recursive LOD links";
    case GpuLodHierarchyError::invalidClusterGeometry: return "invalid clustered parent or base geometry";
    case GpuLodHierarchyError::invalidGroupCoverage: return "fine LOD groups do not cover every base cluster exactly once";
    case GpuLodHierarchyError::invalidBounds: return "GPU LOD node bounds are invalid";
    case GpuLodHierarchyError::numericOverflow: return "GPU LOD hierarchy exceeds supported numeric limits";
    case GpuLodHierarchyError::allocationFailed: return "GPU LOD hierarchy allocation failed";
    }
    return "unknown GPU LOD hierarchy error";
}

} // namespace black::mesh
