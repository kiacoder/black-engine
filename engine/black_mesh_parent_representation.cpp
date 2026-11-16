#include "black_mesh_parent_representation.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <limits>

namespace black::mesh {
namespace {

bool ValidSource(const MeshData& source) {
    if(source.indices.empty() || source.indices.size()%3!=0) return false;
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
    if(!ValidSource(source)) {
        result.error=ParentBuildError::invalidSourceMesh;
        return result;
    }
    if(childClusterIds.empty()) {
        result.error=ParentBuildError::emptyChildSet;
        return result;
    }
    if(childGeometry.sourceTriangleIds.empty()) {
        result.error=ParentBuildError::invalidChildCluster;
        return result;
    }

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
    std::vector<std::vector<std::uint32_t>> groupAncestry;
    std::map<std::uint32_t,std::uint32_t> remap;
    group.indices.reserve(represented.size()*3);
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
        for(std::uint32_t corner=0;corner<3;++corner) {
            const auto sourceVertex=source.indices[static_cast<std::size_t>(triangleId)*3+corner];
            auto found=remap.find(sourceVertex);
            if(found==remap.end()) {
                const auto local=static_cast<std::uint32_t>(group.vertices.size());
                group.vertices.push_back(source.vertices[sourceVertex]);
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
        simplify = SimplifyMeshQem(group, simplified, options.simplification,
                                   &parentTriangleAncestry, &groupAncestry);
        if (!simplify) {
            result.error=ParentBuildError::simplificationFailed;
            result.offendingElement=simplify.offendingElement;
            return result;
        }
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
        const auto error=EstimateConservativeMeshErrorUpperBound(group,simplified,options.geometricError);
        if(!error) {
            result.error=ParentBuildError::geometricErrorFailed;
            result.offendingElement=static_cast<std::uint32_t>(error.status);
            return result;
        }
        errorUpperBound = error.upperBoundMeshUnits;
    }

    ClusteredMesh parentClusters;
    const auto cluster=BuildClusters(simplified,parentClusters,options.parentClustering);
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
