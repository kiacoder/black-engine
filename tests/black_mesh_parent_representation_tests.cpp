#include "black_mesh_parent_representation.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <map>
#include <utility>
#include <vector>

namespace {
int failures=0;
void Check(bool ok,const char* message) {
    if(!ok) { std::cerr<<"FAIL: "<<message<<'\n'; ++failures; }
}

black::MeshData MakeSubdividedOctahedron(std::uint32_t levels) {
    black::MeshData mesh;
    mesh.vertices={
        {{1,0,0},{1,1,1}},{{0,1,0},{1,1,1}},{{-1,0,0},{1,1,1}},
        {{0,-1,0},{1,1,1}},{{0,0,1},{1,1,1}},{{0,0,-1},{1,1,1}}
    };
    mesh.indices={4,0,1,4,1,2,4,2,3,4,3,0,
                  5,1,0,5,2,1,5,3,2,5,0,3};
    for(std::uint32_t level=0;level<levels;++level) {
        std::map<std::pair<std::uint32_t,std::uint32_t>,std::uint32_t> midpoints;
        auto midpoint=[&](std::uint32_t a,std::uint32_t b) {
            if(a>b) std::swap(a,b);
            const auto key=std::make_pair(a,b);
            const auto found=midpoints.find(key);
            if(found!=midpoints.end()) return found->second;
            const auto& va=mesh.vertices[a]; const auto& vb=mesh.vertices[b];
            double x=(va.position[0]+vb.position[0])*0.5;
            double y=(va.position[1]+vb.position[1])*0.5;
            double z=(va.position[2]+vb.position[2])*0.5;
            const double length=std::sqrt(x*x+y*y+z*z);
            x/=length; y/=length; z/=length;
            const auto index=static_cast<std::uint32_t>(mesh.vertices.size());
            mesh.vertices.push_back({{static_cast<float>(x),static_cast<float>(y),static_cast<float>(z)},
                                     {1,1,1}});
            midpoints.emplace(key,index);
            return index;
        };
        std::vector<std::uint32_t> refined;
        refined.reserve(mesh.indices.size()*4);
        for(std::size_t i=0;i<mesh.indices.size();i+=3) {
            const auto a=mesh.indices[i],b=mesh.indices[i+1],c=mesh.indices[i+2];
            const auto ab=midpoint(a,b),bc=midpoint(b,c),ca=midpoint(c,a);
            refined.insert(refined.end(),{a,ab,ca,ab,b,bc,ca,bc,c,ab,bc,ca});
        }
        mesh.indices.swap(refined);
    }
    return mesh;
}

bool SameMesh(const black::MeshData& a,const black::MeshData& b) {
    if(a.indices!=b.indices || a.vertices.size()!=b.vertices.size()) return false;
    for(std::size_t i=0;i<a.vertices.size();++i)
        for(int c=0;c<3;++c)
            if(a.vertices[i].position[c]!=b.vertices[i].position[c] ||
               a.vertices[i].color[c]!=b.vertices[i].color[c]) return false;
    return true;
}

bool SameGeometry(const black::mesh::ClusteredMesh& a,const black::mesh::ClusteredMesh& b) {
    if(a.indices!=b.indices || a.sourceTriangleIds!=b.sourceTriangleIds ||
       a.vertices.size()!=b.vertices.size() || a.clusters.size()!=b.clusters.size()) return false;
    for(std::size_t i=0;i<a.vertices.size();++i)
        for(int c=0;c<3;++c)
            if(a.vertices[i].position[c]!=b.vertices[i].position[c] ||
               a.vertices[i].color[c]!=b.vertices[i].color[c]) return false;
    for(std::size_t i=0;i<a.clusters.size();++i) {
        const auto& x=a.clusters[i]; const auto& y=b.clusters[i];
        if(x.vertexOffset!=y.vertexOffset || x.vertexCount!=y.vertexCount ||
           x.indexOffset!=y.indexOffset || x.indexCount!=y.indexCount ||
           x.sourceTriangleOffset!=y.sourceTriangleOffset ||
           x.triangleCount!=y.triangleCount) return false;
    }
    return true;
}
}

int main() {
    using namespace black::mesh;
    const auto source=MakeSubdividedOctahedron(2);
    ClusterBuildOptions leafOptions;
    leafOptions.maxTrianglesPerCluster=32;
    ClusteredMesh leaves;
    auto clusterResult=BuildClusters(source,leaves,leafOptions);
    Check(static_cast<bool>(clusterResult) && leaves.clusters.size()==4,
          "source sphere builds four lossless child clusters");

    std::vector<std::uint32_t> childIds={3,1,0,2};
    ParentRepresentationOptions options;
    options.simplification.targetTriangleCount=64;
    options.parentClustering.maxTrianglesPerCluster=32;
    options.geometricError.maximumTrianglesPerMesh=128;
    options.geometricError.subdivisionDepth=2;
    ParentRepresentation parent;
    auto result=BuildParentRepresentation(source,leaves,childIds,parent,options);
    Check(static_cast<bool>(result),"all child clusters combine into a valid parent representation");
    Check(result.sourceTriangleCount==128 && result.parentTriangleCount==64,
          "parent reduces the complete represented source by fifty percent");
    Check(result.childClusterCount==4 && result.parentClusterCount==2,
          "parent records all four children and emits two bounded parent clusters");
    Check(parent.childClusterIds==std::vector<std::uint32_t>({0,1,2,3}),
          "child cluster IDs are canonicalized for deterministic output");
    Check(parent.parentMesh.indices.size()/3==64 &&
          parent.parentMesh.indices.size()%3==0 &&
          !parent.parentMesh.vertices.empty(),
          "parent retains the exact simplified mesh topology for recursive construction");
    Check(parent.representedSourceTriangleIds.size()==128,
          "parent records every represented source triangle");
    Check(std::is_sorted(parent.representedSourceTriangleIds.begin(),
                         parent.representedSourceTriangleIds.end()),
          "represented source triangle provenance is sorted");
    Check(std::isfinite(parent.geometricErrorUpperBound) &&
          parent.geometricErrorUpperBound>0.0,
          "parent stores a finite conservative geometric-error upper bound");

    ParentRepresentation repeated;
    std::reverse(childIds.begin(),childIds.end());
    const auto repeatedResult=BuildParentRepresentation(source,leaves,childIds,repeated,options);
    Check(static_cast<bool>(repeatedResult) &&
          parent.childClusterIds==repeated.childClusterIds &&
          parent.representedSourceTriangleIds==repeated.representedSourceTriangleIds &&
          SameMesh(parent.parentMesh,repeated.parentMesh) &&
          SameGeometry(parent.parentGeometry,repeated.parentGeometry) &&
          parent.geometricErrorUpperBound==repeated.geometricErrorUpperBound,
          "parent representation is deterministic regardless of child input order");

    // Explicit extended pipeline opt-in: lossless child sidecars must match
    // the source corner exactly, and QEM's reduced parent must preserve them.
    auto eightSource=source;
    eightSource.jointIndices.assign(source.vertices.size(),{0,1,2,3});
    eightSource.jointWeights.assign(source.vertices.size(),{.125f,.125f,.125f,.125f});
    eightSource.jointIndices1.assign(source.vertices.size(),{4,5,6,7});
    eightSource.jointWeights1.assign(source.vertices.size(),{.125f,.125f,.125f,.125f});
    eightSource.dualQuaternionSkinning=true;
    auto eightLeafOptions=leafOptions;
    eightLeafOptions.preserveSecondarySkinning=true;
    auto eightOptions=options;
    eightOptions.parentClustering.preserveSecondarySkinning=true;
    ClusteredMesh eightLeaves;
    const auto eightBuilt=BuildClusters(eightSource,eightLeaves,eightLeafOptions);
    ParentRepresentation eightParent;
    const auto eightResult=BuildParentRepresentation(eightSource,eightLeaves,childIds,eightParent,eightOptions);
    Check(eightBuilt&&eightResult&&eightResult.parentTriangleCount==64&&
          eightParent.parentMesh.dualQuaternionSkinning&&eightParent.parentGeometry.dualQuaternionSkinning&&
          black::ValidateMeshAttributeStreams(eightParent.parentMesh),
          "extended parent opt-in reduces 128 to 64 and carries skinning policy");
    const auto& pm=eightParent.parentMesh;
    const auto& pg=eightParent.parentGeometry;
    if(eightResult&&pg.jointIndices1.size()==pg.vertices.size()&&pg.jointWeights1.size()==pg.vertices.size()&&
       pm.jointIndices1.size()==pm.vertices.size()&&pm.jointWeights1.size()==pm.vertices.size()) {
        for(const auto& cluster:pg.clusters) {
            for(std::size_t t=0;t<cluster.triangleCount;++t) {
                const auto tri=pg.sourceTriangleIds[cluster.sourceTriangleOffset+t];
                for(std::size_t c=0;c<3;++c) {
                    const auto src=pm.indices[tri*3+c];
                    const auto dst=cluster.vertexOffset+pg.indices[cluster.indexOffset+t*3+c];
                    Check(pg.jointIndices[dst]==pm.jointIndices[src]&&pg.jointWeights[dst]==pm.jointWeights[src]&&
                          pg.jointIndices1[dst]==pm.jointIndices1[src]&&pg.jointWeights1[dst]==pm.jointWeights1[src]&&
                          pg.jointWeights1[dst]==black::MeshJointWeights{.125f,.125f,.125f,.125f},
                          "parent clustered corner preserves all eight weights");
                }
            }
        }
        Check(!pg.indices.empty(),"parent clustered corner proof executed");
    } else Check(false,"eight-slot parent arrays aligned");
    ParentRepresentation eightSentinel;eightSentinel.childClusterIds={777};
    Check(BuildParentRepresentation(eightSource,eightLeaves,childIds,eightSentinel,options).error==
          ParentBuildError::invalidSourceMesh&&eightSentinel.childClusterIds==std::vector<std::uint32_t>{777},
          "legacy parent mode refuses extended source without publication");
    if(eightBuilt&&!eightLeaves.jointIndices1.empty()) {
        auto wrongCorner=eightLeaves;
        wrongCorner.jointIndices1[0][0]=42;
        Check(BuildParentRepresentation(eightSource,wrongCorner,childIds,eightSentinel,eightOptions).error==
              ParentBuildError::invalidChildCluster&&eightSentinel.childClusterIds==std::vector<std::uint32_t>{777},
              "mismatched extended child corner rejected transactionally");
        auto missingSidecar=eightLeaves;missingSidecar.jointWeights1.pop_back();
        Check(BuildParentRepresentation(eightSource,missingSidecar,childIds,eightSentinel,eightOptions).error==
              ParentBuildError::invalidChildCluster&&eightSentinel.childClusterIds==std::vector<std::uint32_t>{777},
              "misaligned secondary parent input rejected transactionally");
    }
    ParentRepresentation sentinel;
    sentinel.childClusterIds={777};
    auto extendedChild=leaves;
    extendedChild.jointIndices1.assign(extendedChild.vertices.size(),{8,9,10,11});
    extendedChild.jointWeights1.assign(extendedChild.vertices.size(),{0,0,0,0});
    result=BuildParentRepresentation(source,extendedChild,childIds,sentinel,options);
    Check(result.error==ParentBuildError::invalidChildCluster&&
          sentinel.childClusterIds==std::vector<std::uint32_t>{777},
          "parent conversion refuses unsupported secondary sidecars without publication");
    auto invalidChildren=std::vector<std::uint32_t>{0,0};
    result=BuildParentRepresentation(source,leaves,invalidChildren,sentinel,options);
    Check(result.error==ParentBuildError::invalidChildCluster &&
          sentinel.childClusterIds==std::vector<std::uint32_t>{777},
          "duplicate child IDs fail without modifying output");
    invalidChildren={0,99};
    result=BuildParentRepresentation(source,leaves,invalidChildren,sentinel,options);
    Check(result.error==ParentBuildError::invalidChildCluster &&
          sentinel.childClusterIds==std::vector<std::uint32_t>{777},
          "out-of-range child ID fails without modifying output");

    auto corruptChildGeometry=leaves;
    corruptChildGeometry.indices[corruptChildGeometry.clusters[0].indexOffset]=
        static_cast<std::uint16_t>(corruptChildGeometry.clusters[0].vertexCount);
    result=BuildParentRepresentation(source,corruptChildGeometry,{0,1,2,3},sentinel,options);
    Check(result.error==ParentBuildError::invalidChildCluster,
          "out-of-range child-local index is rejected");

    auto overlapping=leaves;
    overlapping.sourceTriangleIds[overlapping.clusters[1].sourceTriangleOffset]=
        overlapping.sourceTriangleIds[overlapping.clusters[0].sourceTriangleOffset];
    result=BuildParentRepresentation(source,overlapping,{0,1,2,3},sentinel,options);
    Check(result.error==ParentBuildError::overlappingSourceTriangles,
          "overlapping child source-triangle ownership is rejected");

    auto tooLarge=options;
    tooLarge.maximumSourceTriangles=64;
    result=BuildParentRepresentation(source,leaves,{0,1,2,3},sentinel,tooLarge);
    Check(result.error==ParentBuildError::sourceGroupTooLarge,
          "source-group triangle budget is enforced");

    auto invalidSource=source;
    invalidSource.indices[0]=static_cast<std::uint32_t>(invalidSource.vertices.size()+1);
    result=BuildParentRepresentation(invalidSource,leaves,{0,1,2,3},sentinel,options);
    Check(result.error==ParentBuildError::invalidSourceMesh,
          "invalid source indices are rejected");

    auto invalidOptions=options;
    invalidOptions.simplification.targetTriangleCount=0;
    result=BuildParentRepresentation(source,leaves,{0,1,2,3},sentinel,invalidOptions);
    Check(result.error==ParentBuildError::invalidOptions,
          "invalid simplification settings are rejected");

    black::MeshData tinyPatch;
    tinyPatch.vertices = {
        {{0.0f,0.0f,0.0f},{1.0f,1.0f,1.0f}},
        {{1.0f,0.0f,0.0f},{1.0f,1.0f,1.0f}},
        {{0.0f,1.0f,0.0f},{1.0f,1.0f,1.0f}}
    };
    tinyPatch.indices = {0,1,2};
    ClusteredMesh tinyLeaves;
    ClusterBuildOptions tinyClusterOptions;
    tinyClusterOptions.maxTrianglesPerCluster = 8;
    const auto tinyClustered = BuildClusters(tinyPatch, tinyLeaves, tinyClusterOptions);
    Check(static_cast<bool>(tinyClustered), "single-triangle all-boundary patch clusters");

    ParentRepresentationOptions strictTinyOptions;
    strictTinyOptions.simplification.targetTriangleCount = 1;
    strictTinyOptions.maximumSourceTriangles = 8;
    strictTinyOptions.parentClustering.maxTrianglesPerCluster = 8;
    strictTinyOptions.geometricError.maximumTrianglesPerMesh = 8;
    ParentRepresentation tinyParent;
    const auto strictTiny = BuildParentRepresentation(
        tinyPatch, tinyLeaves, {0}, tinyParent, strictTinyOptions);
    Check(strictTiny.error == ParentBuildError::simplificationTargetNotReached,
          "strict parent builds still reject a patch with no possible reduction");

    auto partialTinyOptions = strictTinyOptions;
    partialTinyOptions.allowPartialReduction = true;
    const auto partialTiny = BuildParentRepresentation(
        tinyPatch, tinyLeaves, {0}, tinyParent, partialTinyOptions);
    Check(static_cast<bool>(partialTiny) && SameMesh(tinyPatch, tinyParent.parentMesh),
          "spatial partial-reduction mode preserves an irreducible all-boundary patch exactly");
    Check(!tinyParent.simplification.targetReached &&
          tinyParent.simplification.inputTriangles == 1 &&
          tinyParent.simplification.outputTriangles == 1 &&
          tinyParent.geometricErrorUpperBound == 0.0,
          "identity fallback reports unchanged triangle count and zero geometric error");
    std::cout<<"Parent geometry: "<<parent.simplification.inputTriangles<<" source triangles -> "
             <<parent.simplification.outputTriangles<<" parent triangles; conservative error "
             <<parent.geometricErrorUpperBound<<" mesh-space units\n";
    std::cout<<(failures?"Black-Mesh parent-representation tests FAILED\n":
                          "Black-Mesh parent-representation tests passed\n");
    return failures?EXIT_FAILURE:EXIT_SUCCESS;
}
