#include "black_mesh_parent_representation.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <map>
#include <set>
#include <limits>

namespace black::mesh {
namespace {

bool ValidSource(const MeshData& source,bool preserveExtended) {
    if(source.indices.empty() || source.indices.size()%3!=0 ||
       (!preserveExtended&&(!source.jointIndices1.empty()||!source.jointWeights1.empty()))||
       !ValidateMeshAttributeStreams(source)) return false;
    for(const auto& vertex:source.vertices) {
        for(float value:vertex.position) if(!std::isfinite(value)) return false;
        for(float value:vertex.color) if(!std::isfinite(value)) return false;
    }
    for(auto index:source.indices) if(index>=source.vertices.size()) return false;
    return true;
}

} // namespace

ParentBuildResult BuildParentRepresentation(
    const MeshData& source,const ClusteredMesh& childGeometry,
    const std::vector<std::uint32_t>& childClusterIds,ParentRepresentation& output,
    const ParentRepresentationOptions& options,
    const std::vector<std::vector<std::uint32_t>>* sourceTriangleAncestry) {
    ParentBuildResult result;
    if(options.maximumSourceTriangles==0 || options.maximumSourceTriangles>256 ||
       options.simplification.targetTriangleCount==0 ||
       options.parentClustering.maxTrianglesPerCluster==0 ||
       options.parentClustering.maxTrianglesPerCluster>126 ||
       options.geometricError.maximumTrianglesPerMesh==0 ||
       options.geometricError.maximumTrianglesPerMesh>256 ||
       options.geometricError.subdivisionDepth>5 ||
       options.geometricError.maximumPointTriangleTests==0) {
        result.error=ParentBuildError::invalidOptions;
        return result;
    }
    if(source.indices.empty()) {
        result.error=ParentBuildError::emptySource;
        return result;
    }
    const bool preserveExtended=options.parentClustering.preserveSecondarySkinning;
    if(!ValidSource(source,preserveExtended)) {
        result.error=ParentBuildError::invalidSourceMesh;
        return result;
    }
    if(childClusterIds.empty()) {
        result.error=ParentBuildError::emptyChildSet;
        return result;
    }
    if((!preserveExtended&&childGeometry.RequiresExtendedSkinning()) ||
       childGeometry.sourceTriangleIds.empty()) {
        result.error=ParentBuildError::invalidChildCluster;
        return result;
    }

    // Extended child clusters must carry both exact source sidecars and the
    // policy flags. Reject mismatches before building any output topology.
    if(preserveExtended) {
        const auto aligned=[&](std::size_t count,bool present) {
            return count==(present?childGeometry.vertices.size():0u);
        };
        if(!aligned(childGeometry.jointIndices.size(),!source.jointIndices.empty())||
           !aligned(childGeometry.jointWeights.size(),!source.jointWeights.empty())||
           !aligned(childGeometry.jointIndices1.size(),!source.jointIndices1.empty())||
           !aligned(childGeometry.jointWeights1.size(),!source.jointWeights1.empty())||
           childGeometry.jointInverseTransposeNormals!=source.jointInverseTransposeNormals||
           childGeometry.dualQuaternionSkinning!=source.dualQuaternionSkinning) {
            result.error=ParentBuildError::invalidChildCluster;
            return result;
        }
    }

    const bool profile = std::getenv("BLACK_MESH_PROFILE") != nullptr;
    const auto profileBegin = std::chrono::steady_clock::now();
    std::int64_t simplifyMs = 0;
    std::int64_t errorMs = 0;
    std::int64_t clusterMs = 0;
    std::uint64_t errorTests = 0;

    std::vector<std::uint32_t> sortedChildren=childClusterIds;
    std::sort(sortedChildren.begin(),sortedChildren.end());
    if(std::adjacent_find(sortedChildren.begin(),sortedChildren.end())!=sortedChildren.end()) {
        result.error=ParentBuildError::invalidChildCluster;
        return result;
    }

    if(source.indices.size()/3>std::numeric_limits<std::uint32_t>::max()) {
        result.error=ParentBuildError::invalidSourceMesh;
        return result;
    }
    const std::uint32_t sourceTriangleTotal=static_cast<std::uint32_t>(source.indices.size()/3);
    std::vector<std::uint32_t> represented;
    for(auto childId:sortedChildren) {
        if(childId>=childGeometry.clusters.size()) {
            result.error=ParentBuildError::invalidChildCluster;
            result.offendingElement=childId;
            return result;
        }
        const auto& cluster=childGeometry.clusters[childId];
        if(cluster.triangleCount==0 ||
           cluster.indexCount!=static_cast<std::size_t>(cluster.triangleCount)*3 ||
           cluster.sourceTriangleOffset>childGeometry.sourceTriangleIds.size() ||
           cluster.triangleCount>childGeometry.sourceTriangleIds.size()-cluster.sourceTriangleOffset ||
           cluster.vertexOffset>childGeometry.vertices.size() ||
           cluster.vertexCount>childGeometry.vertices.size()-cluster.vertexOffset ||
           cluster.indexOffset>childGeometry.indices.size() ||
           cluster.indexCount>childGeometry.indices.size()-cluster.indexOffset) {
            result.error=ParentBuildError::invalidChildCluster;
            result.offendingElement=childId;
            return result;
        }
        for(std::uint32_t i=0;i<cluster.indexCount;++i) {
            if(childGeometry.indices[cluster.indexOffset+i]>=cluster.vertexCount) {
                result.error=ParentBuildError::invalidChildCluster;
                result.offendingElement=childId;
                return result;
            }
        }
        for(std::uint32_t i=0;i<cluster.triangleCount;++i) {
            const auto sourceTriangle=childGeometry.sourceTriangleIds[cluster.sourceTriangleOffset+i];
            if(sourceTriangle>=sourceTriangleTotal) {
                result.error=ParentBuildError::invalidChildCluster;
                result.offendingElement=childId;
                return result;
            }
            if(preserveExtended&&!source.jointIndices.empty()) {
                for(std::uint32_t corner=0;corner<3;++corner) {
                    const auto src=source.indices[static_cast<std::size_t>(sourceTriangle)*3+corner];
                    const auto dst=static_cast<std::size_t>(cluster.vertexOffset)+
                        childGeometry.indices[static_cast<std::size_t>(cluster.indexOffset)+3u*i+corner];
                    if(childGeometry.jointIndices[dst]!=source.jointIndices[src]||
                       childGeometry.jointWeights[dst]!=source.jointWeights[src]||
                       (!source.jointIndices1.empty()&&
                        (childGeometry.jointIndices1[dst]!=source.jointIndices1[src]||
                         childGeometry.jointWeights1[dst]!=source.jointWeights1[src]))) {
                        result.error=ParentBuildError::invalidChildCluster;
                        result.offendingElement=childId;
                        return result;
                    }
                }
            }
            represented.push_back(sourceTriangle);
        }
    }
    std::sort(represented.begin(),represented.end());
    if(std::adjacent_find(represented.begin(),represented.end())!=represented.end()) {
        result.error=ParentBuildError::overlappingSourceTriangles;
        return result;
    }
    if(represented.empty() || represented.size()>options.maximumSourceTriangles) {
        result.error=ParentBuildError::sourceGroupTooLarge;
        return result;
    }
    if(options.simplification.targetTriangleCount>=represented.size() && !options.allowPartialReduction) {
        result.error=ParentBuildError::simplificationTargetNotReached;
        result.sourceTriangleCount=static_cast<std::uint32_t>(represented.size());
        return result;
    }
    if(represented.size()>options.geometricError.maximumTrianglesPerMesh) {
        result.error=ParentBuildError::invalidOptions;
        return result;
    }

    if (sourceTriangleAncestry && sourceTriangleAncestry->size()!=sourceTriangleTotal) {
        result.error=ParentBuildError::invalidOptions;
        return result;
    }
    MeshData group;
    if(preserveExtended) {
        group.jointInverseTransposeNormals=source.jointInverseTransposeNormals;
        group.dualQuaternionSkinning=source.dualQuaternionSkinning;
    }
    std::vector<std::vector<std::uint32_t>> groupAncestry;
    std::map<std::uint32_t,std::uint32_t> remap;
    group.indices.reserve(represented.size()*3);
    if(!source.triangleMaterialIds.empty())
        group.triangleMaterialIds.reserve(represented.size());
    for(auto triangleId:represented) {
        if (sourceTriangleAncestry) {
            const auto& ancestry=(*sourceTriangleAncestry)[triangleId];
            if (ancestry.empty() || !std::is_sorted(ancestry.begin(),ancestry.end()) ||
                std::adjacent_find(ancestry.begin(),ancestry.end())!=ancestry.end()) {
                result.error=ParentBuildError::invalidOptions;
                return result;
            }
            groupAncestry.push_back(ancestry);
        } else {
            groupAncestry.push_back({triangleId});
        }
        if(!source.triangleMaterialIds.empty())
            group.triangleMaterialIds.push_back(source.triangleMaterialIds[triangleId]);
        for(std::uint32_t corner=0;corner<3;++corner) {
            const auto sourceVertex=source.indices[static_cast<std::size_t>(triangleId)*3+corner];
            auto found=remap.find(sourceVertex);
            if(found==remap.end()) {
                const auto local=static_cast<std::uint32_t>(group.vertices.size());
                group.vertices.push_back(source.vertices[sourceVertex]);
                if(!source.normals.empty()) group.normals.push_back(source.normals[sourceVertex]);
                if(!source.tangents.empty()) group.tangents.push_back(source.tangents[sourceVertex]);
                if(!source.texcoords0.empty()) group.texcoords0.push_back(source.texcoords0[sourceVertex]);
                if(!source.jointIndices.empty()) {
                    group.jointIndices.push_back(source.jointIndices[sourceVertex]);
                    group.jointWeights.push_back(source.jointWeights[sourceVertex]);
                    if(!source.jointIndices1.empty()) {
                        group.jointIndices1.push_back(source.jointIndices1[sourceVertex]);
                        group.jointWeights1.push_back(source.jointWeights1[sourceVertex]);
                    }
                }
                found=remap.emplace(sourceVertex,local).first;
            }
            group.indices.push_back(found->second);
        }
    }

    MeshData simplified;
    std::vector<std::vector<std::uint32_t>> parentTriangleAncestry;
    SimplificationResult simplify;
    bool useIdentityFallback = represented.size() < 2;
    if (useIdentityFallback && !options.allowPartialReduction) {
        result.error = ParentBuildError::simplificationTargetNotReached;
        result.sourceTriangleCount = static_cast<std::uint32_t>(represented.size());
        return result;
    }
    if (!useIdentityFallback) {
        const auto simplifyStart = std::chrono::steady_clock::now();
        simplify = SimplifyMeshQem(group, simplified, options.simplification,
                                   &parentTriangleAncestry, &groupAncestry);
        simplifyMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - simplifyStart).count();
        if (!simplify) {
            // A connected spatial group can still form a bow-tie vertex when
            // its boundary wraps around a shared source vertex. The original
            // source remains valid, but this subset is not a legal QEM input.
            // In partial-reduction mode preserve this patch exactly while
            // allowing neighboring manifold patches to simplify normally.
            if (options.allowPartialReduction &&
                simplify.error == SimplificationError::nonManifoldInput) {
                useIdentityFallback = true;
            } else {
                result.error=ParentBuildError::simplificationFailed;
                result.simplificationError=simplify.error;
                result.offendingElement=simplify.offendingElement;
                result.sourceTriangleCount=static_cast<std::uint32_t>(represented.size());
                result.parentTriangleCount=simplify.stats.outputTriangles;
                return result;
            }
        }
        if (!useIdentityFallback) {
            const auto outputTriangles = simplified.indices.size() / 3;
            if (!simplify.stats.targetReached && outputTriangles >= represented.size()) {
                if (options.allowPartialReduction) useIdentityFallback = true;
                else {
                    result.error=ParentBuildError::simplificationTargetNotReached;
                    result.sourceTriangleCount=static_cast<std::uint32_t>(represented.size());
                    result.parentTriangleCount=simplify.stats.outputTriangles;
                    return result;
                }
            }
        }
    }
    if (useIdentityFallback) {
        // Some spatial patches have no legal QEM collapse (for example, a
        // tiny all-boundary island). Preserve that patch exactly while other
        // patches continue reducing at this level.
        simplified = group;
        parentTriangleAncestry = groupAncestry;
        simplify.stats = {};
        simplify.stats.inputTriangles = static_cast<std::uint32_t>(represented.size());
        simplify.stats.outputTriangles = static_cast<std::uint32_t>(represented.size());
        simplify.stats.targetReached = false;
    }
    if (simplified.indices.empty() ||
        (simplified.indices.size() / 3 >= represented.size() && !options.allowPartialReduction)) {
        result.error=ParentBuildError::simplificationTargetNotReached;
        result.sourceTriangleCount=static_cast<std::uint32_t>(represented.size());
        result.parentTriangleCount=static_cast<std::uint32_t>(simplified.indices.size()/3);
        return result;
    }
    if(simplified.indices.size()/3>options.geometricError.maximumTrianglesPerMesh) {
        result.error=ParentBuildError::invalidOptions;
        return result;
    }

    double errorUpperBound = 0.0;
    if (!useIdentityFallback) {
        const auto errorStart = std::chrono::steady_clock::now();
        const auto error=EstimateConservativeMeshErrorUpperBound(group,simplified,options.geometricError);
        errorMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - errorStart).count();
        errorTests = error.pointTriangleTests;
        if(!error) {
            result.error=ParentBuildError::geometricErrorFailed;
            result.offendingElement=static_cast<std::uint32_t>(error.status);
            return result;
        }
        errorUpperBound = error.upperBoundMeshUnits;
    }

    ClusteredMesh parentClusters;
    const auto clusterStart = std::chrono::steady_clock::now();
    const auto cluster=BuildClusters(simplified,parentClusters,options.parentClustering);
    clusterMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - clusterStart).count();
    if(!cluster || parentClusters.clusters.empty()) {
        result.error=ParentBuildError::parentClusteringFailed;
        result.offendingElement=cluster.offendingIndex;
        return result;
    }

    ParentRepresentation candidate;
    candidate.childClusterIds=std::move(sortedChildren);
    candidate.representedSourceTriangleIds=std::move(represented);
    candidate.parentMesh=std::move(simplified);
    candidate.parentTriangleSourceIds=std::move(parentTriangleAncestry);
    candidate.parentGeometry=std::move(parentClusters);
    candidate.simplification=simplify.stats;
    candidate.geometricErrorUpperBound=errorUpperBound;

    result.sourceTriangleCount=simplify.stats.inputTriangles;
    result.parentTriangleCount=simplify.stats.outputTriangles;
    result.childClusterCount=static_cast<std::uint32_t>(candidate.childClusterIds.size());
    result.parentClusterCount=static_cast<std::uint32_t>(candidate.parentGeometry.clusters.size());
    result.geometricErrorUpperBound=errorUpperBound;
    output=std::move(candidate);
    result.error=ParentBuildError::none;
    if (profile) {
        const auto totalMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - profileBegin).count();
        std::cerr << "BLACK_MESH_PROFILE parent input=" << result.sourceTriangleCount
                  << " output=" << result.parentTriangleCount
                  << " identity=" << (useIdentityFallback ? 1 : 0)
                  << " simplify=" << simplifyMs << " ms"
                  << " error=" << errorMs << " ms"
                  << " error_tests=" << errorTests
                  << " cluster=" << clusterMs << " ms"
                  << " total=" << totalMs << " ms\n";
    }
    return result;
}

const char* ParentBuildErrorMessage(ParentBuildError error) noexcept {
    switch(error) {
    case ParentBuildError::none: return "no error";
    case ParentBuildError::invalidOptions: return "invalid parent-build options";
    case ParentBuildError::emptySource: return "empty source mesh";
    case ParentBuildError::invalidSourceMesh: return "invalid source mesh";
    case ParentBuildError::emptyChildSet: return "empty child-cluster set";
    case ParentBuildError::invalidChildCluster: return "invalid child cluster";
    case ParentBuildError::overlappingSourceTriangles: return "child clusters overlap in source triangles";
    case ParentBuildError::sourceGroupTooLarge: return "source group exceeds the configured triangle budget";
    case ParentBuildError::simplificationFailed: return "source-group simplification failed";
    case ParentBuildError::simplificationTargetNotReached: return "simplification target was not reached";
    case ParentBuildError::geometricErrorFailed: return "conservative geometric-error evaluation failed";
    case ParentBuildError::parentClusteringFailed: return "parent geometry clustering failed";
    }
    return "unknown parent-build error";
}

} // namespace black::mesh
