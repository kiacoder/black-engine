#include "black_mesh_lod_hierarchy.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace black::mesh {
namespace {

bool ValidMesh(const MeshData& mesh) noexcept {
    if(mesh.indices.empty() || mesh.indices.size()%3!=0 ||
       !mesh.jointIndices1.empty() || !mesh.jointWeights1.empty()) return false;
    for(const auto& vertex:mesh.vertices) {
        for(float value:vertex.position) if(!std::isfinite(value)) return false;
        for(float value:vertex.color) if(!std::isfinite(value)) return false;
    }
    for(auto index:mesh.indices) if(index>=mesh.vertices.size()) return false;
    return true;
}

bool BuildIdentityCoverage(const ClusteredMesh& geometry,std::uint32_t triangleCount,
                           std::vector<std::uint32_t>& ids) {
    ids.clear();
    ids.reserve(triangleCount);
    for(const auto& cluster:geometry.clusters) {
        if(cluster.vertexCount==0 || cluster.triangleCount==0 ||
           cluster.indexCount!=static_cast<std::size_t>(cluster.triangleCount)*3 ||
           cluster.vertexOffset>geometry.vertices.size() ||
           cluster.vertexCount>geometry.vertices.size()-cluster.vertexOffset ||
           cluster.indexOffset>geometry.indices.size() ||
           cluster.indexCount>geometry.indices.size()-cluster.indexOffset ||
           cluster.sourceTriangleOffset>geometry.sourceTriangleIds.size() ||
           cluster.triangleCount>geometry.sourceTriangleIds.size()-cluster.sourceTriangleOffset)
            return false;
        for(std::uint32_t i=0;i<cluster.vertexCount;++i) {
            const auto& vertex=geometry.vertices[cluster.vertexOffset+i];
            for(float value:vertex.position) if(!std::isfinite(value)) return false;
            for(float value:vertex.color) if(!std::isfinite(value)) return false;
        }
        if(!std::isfinite(cluster.bounds.geometricError) || cluster.bounds.geometricError<0.0f)
            return false;
        for(std::uint32_t i=0;i<cluster.indexCount;++i)
            if(geometry.indices[cluster.indexOffset+i]>=cluster.vertexCount) return false;
        for(std::uint32_t i=0;i<cluster.triangleCount;++i)
            ids.push_back(geometry.sourceTriangleIds[cluster.sourceTriangleOffset+i]);
    }
    std::sort(ids.begin(),ids.end());
    if(ids.size()!=triangleCount) return false;
    for(std::uint32_t i=0;i<triangleCount;++i)
        if(ids[i]!=i) return false;
    return true;
}

bool RoundUpFloat(double value,float& output) noexcept {
    if(!std::isfinite(value) || value<0.0 ||
       value>static_cast<double>((std::numeric_limits<float>::max)())) return false;
    output=static_cast<float>(value);
    if(static_cast<double>(output)<value)
        output=std::nextafter(output,(std::numeric_limits<float>::infinity)());
    return std::isfinite(output);
}

bool MarkCumulativeError(ClusteredMesh& geometry,double error) noexcept {
    float stored=0.0f;
    if(!RoundUpFloat(error,stored)) return false;
    for(auto& cluster:geometry.clusters)
        cluster.bounds.geometricError=stored;
    return true;
}

bool SameSourceOwnership(const std::vector<std::uint32_t>& a,
                         const std::vector<std::uint32_t>& b) noexcept {
    return a==b;
}

} // namespace

bool ValidateRecursiveLodChain(const MeshData& source,
                               const ClusteredMesh& losslessLeaves,
                               const RecursiveLodChain& chain) {
    if(!ValidMesh(source) || losslessLeaves.RequiresExtendedSkinning() || losslessLeaves.clusters.empty() || chain.levels.empty() ||
       chain.levels.size()>8 || source.indices.size()/3>UINT32_MAX ||
       chain.baseTriangleCount!=source.indices.size()/3 ||
       chain.baseClusterCount!=losslessLeaves.clusters.size()) return false;
    std::vector<std::uint32_t> expected;
    if(!BuildIdentityCoverage(losslessLeaves,chain.baseTriangleCount,expected) ||
       !SameSourceOwnership(expected,chain.representedSourceTriangleIds)) return false;

    const ClusteredMesh* previousGeometry=&losslessLeaves;
    double previousError=0.0;
    std::uint32_t previousTriangles=chain.baseTriangleCount;
    for(std::size_t levelIndex=0;levelIndex<chain.levels.size();++levelIndex) {
        const auto& level=chain.levels[levelIndex];
        const auto& rep=level.representation;
        if(level.level!=levelIndex+1 ||
           !ValidMesh(rep.parentMesh) || rep.parentMesh.indices.size()%3!=0 ||
           rep.parentMesh.indices.size()/3>=previousTriangles ||
           rep.simplification.inputTriangles!=previousTriangles ||
           rep.simplification.outputTriangles!=rep.parentMesh.indices.size()/3 ||
           !rep.simplification.targetReached ||
           !std::isfinite(rep.geometricErrorUpperBound) || rep.geometricErrorUpperBound<0.0 ||
           !std::isfinite(level.cumulativeGeometricErrorUpperBoundMeshUnits) ||
           level.cumulativeGeometricErrorUpperBoundMeshUnits<previousError ||
           level.cumulativeGeometricErrorUpperBoundMeshUnits<
               previousError+rep.geometricErrorUpperBound ||
           !SameSourceOwnership(level.representedSourceTriangleIds,expected) ||
           rep.representedSourceTriangleIds.size()!=previousTriangles ||
           rep.childClusterIds.size()!=previousGeometry->clusters.size())
            return false;
        for(std::size_t i=0;i<rep.childClusterIds.size();++i)
            if(rep.childClusterIds[i]!=i) return false;
        for(std::uint32_t i=0;i<previousTriangles;++i)
            if(rep.representedSourceTriangleIds[i]!=i) return false;
        std::vector<std::uint32_t> parentCoverage;
        if(rep.parentGeometry.RequiresExtendedSkinning() || rep.parentGeometry.clusters.empty() ||
           !BuildIdentityCoverage(rep.parentGeometry,
               static_cast<std::uint32_t>(rep.parentMesh.indices.size()/3),parentCoverage))
            return false;
        for(const auto& cluster:rep.parentGeometry.clusters)
            if(static_cast<double>(cluster.bounds.geometricError)<
               level.cumulativeGeometricErrorUpperBoundMeshUnits) return false;
        previousTriangles=static_cast<std::uint32_t>(rep.parentMesh.indices.size()/3);
        previousError=level.cumulativeGeometricErrorUpperBoundMeshUnits;
        previousGeometry=&rep.parentGeometry;
    }
    return true;
}

RecursiveLodResult BuildRecursiveLodChain(
    const MeshData& source,const ClusteredMesh& losslessLeaves,
    RecursiveLodChain& output,const RecursiveLodOptions& options) {
    RecursiveLodResult result;
    if(options.maximumLevels==0 || options.maximumLevels>8 ||
       options.minimumTriangles==0 ||
       !std::isfinite(options.targetTriangleRatio) ||
       options.targetTriangleRatio<=0.0 || options.targetTriangleRatio>=1.0 ||
       options.parent.maximumSourceTriangles==0 ||
       options.parent.maximumSourceTriangles>256) {
        result.error=RecursiveLodError::invalidOptions;
        return result;
    }
    if(!ValidMesh(source) || source.indices.size()/3>UINT32_MAX ||
       losslessLeaves.RequiresExtendedSkinning() || losslessLeaves.clusters.empty()) {
        result.error=RecursiveLodError::invalidBaseMesh;
        return result;
    }

    RecursiveLodChain candidate;
    candidate.baseTriangleCount=static_cast<std::uint32_t>(source.indices.size()/3);
    candidate.baseClusterCount=static_cast<std::uint32_t>(losslessLeaves.clusters.size());
    if(!BuildIdentityCoverage(losslessLeaves,candidate.baseTriangleCount,
                              candidate.representedSourceTriangleIds)) {
        result.error=RecursiveLodError::incompleteBaseCoverage;
        return result;
    }

    MeshData currentMesh=source;
    ClusteredMesh currentGeometry=losslessLeaves;
    double accumulatedError=0.0;
    std::uint32_t currentTriangles=candidate.baseTriangleCount;
    for(std::uint32_t levelIndex=0;levelIndex<options.maximumLevels;++levelIndex) {
        if(currentTriangles<=options.minimumTriangles) break;
        const double scaled=std::floor(static_cast<double>(currentTriangles)*
                                       options.targetTriangleRatio);
        if(scaled<1.0 || scaled>=currentTriangles) break;
        const auto target=static_cast<std::uint32_t>((std::max)(
            static_cast<double>(options.minimumTriangles),scaled));
        if(target>=currentTriangles) break;

        ParentRepresentationOptions parentOptions=options.parent;
        parentOptions.simplification.targetTriangleCount=target;
        std::vector<std::uint32_t> childIds(currentGeometry.clusters.size());
        std::iota(childIds.begin(),childIds.end(),0u);
        ParentRepresentation representation;
        const auto parentResult=BuildParentRepresentation(
            currentMesh,currentGeometry,childIds,representation,parentOptions);
        if(!parentResult) {
            result.error=RecursiveLodError::parentBuildFailed;
            result.offendingLevel=levelIndex+1;
            result.parentError=parentResult.error;
            return result;
        }

        const double sum=accumulatedError+representation.geometricErrorUpperBound;
        if(!std::isfinite(sum)) {
            result.error=RecursiveLodError::cumulativeErrorOverflow;
            result.offendingLevel=levelIndex+1;
            return result;
        }
        const double cumulative=sum==0.0?0.0:
            std::nextafter(sum,(std::numeric_limits<double>::infinity)());
        if(!MarkCumulativeError(representation.parentGeometry,cumulative)) {
            result.error=RecursiveLodError::cumulativeErrorOverflow;
            result.offendingLevel=levelIndex+1;
            return result;
        }

        RecursiveLodLevel level;
        level.level=levelIndex+1;
        level.representation=std::move(representation);
        level.representedSourceTriangleIds=candidate.representedSourceTriangleIds;
        level.cumulativeGeometricErrorUpperBoundMeshUnits=cumulative;
        currentMesh=level.representation.parentMesh;
        currentGeometry=level.representation.parentGeometry;
        currentTriangles=static_cast<std::uint32_t>(currentMesh.indices.size()/3);
        accumulatedError=cumulative;
        candidate.levels.push_back(std::move(level));
    }

    if(candidate.levels.empty()) {
        result.error=RecursiveLodError::invalidOptions;
        return result;
    }
    if(!ValidateRecursiveLodChain(source,losslessLeaves,candidate)) {
        result.error=RecursiveLodError::invalidGeneratedChain;
        return result;
    }
    result.levelsBuilt=static_cast<std::uint32_t>(candidate.levels.size());
    output=std::move(candidate);
    return result;
}

const char* RecursiveLodErrorMessage(RecursiveLodError error) noexcept {
    switch(error) {
    case RecursiveLodError::none: return "no error";
    case RecursiveLodError::invalidOptions: return "invalid recursive LOD options or no level could be generated";
    case RecursiveLodError::invalidBaseMesh: return "invalid source mesh or empty lossless leaves";
    case RecursiveLodError::incompleteBaseCoverage: return "lossless leaf clusters do not cover every source triangle exactly once";
    case RecursiveLodError::parentBuildFailed: return "a recursive parent representation failed";
    case RecursiveLodError::cumulativeErrorOverflow: return "cumulative geometric error cannot be represented safely";
    case RecursiveLodError::invalidGeneratedChain: return "generated recursive LOD chain failed structural validation";
    }
    return "unknown recursive LOD error";
}

} // namespace black::mesh
