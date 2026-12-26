#include "black_mesh_lod_hierarchy.h"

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

black::MeshData MakeSphere(std::uint32_t levels) {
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
}

int main() {
    using namespace black::mesh;
    const auto source=MakeSphere(2);
    ClusteredMesh leaves;
    const auto cluster=BuildClusters(source,leaves,{32,true});
    Check(static_cast<bool>(cluster) && leaves.clusters.size()==4,
          "128-triangle source becomes four lossless leaf clusters");

    RecursiveLodOptions options;
    options.maximumLevels=2;
    options.minimumTriangles=8;
    options.targetTriangleRatio=0.5;
    options.parent.maximumSourceTriangles=128;
    options.parent.parentClustering.maxTrianglesPerCluster=32;
    options.parent.geometricError.maximumTrianglesPerMesh=128;
    options.parent.geometricError.subdivisionDepth=2;

    RecursiveLodChain chain;
    auto result=BuildRecursiveLodChain(source,leaves,chain,options);
    Check(static_cast<bool>(result),"two recursive whole-mesh LOD levels build successfully");
    Check(result.levelsBuilt==2 && chain.levels.size()==2,
          "builder emits exactly two requested coarse levels");
    if(chain.levels.size()==2) {
        const auto& l1=chain.levels[0];
        const auto& l2=chain.levels[1];
        Check(chain.baseTriangleCount==128 && chain.baseClusterCount==4,
              "base mesh and lossless cluster counts are recorded");
        Check(l1.representation.parentMesh.indices.size()/3==64 &&
              l2.representation.parentMesh.indices.size()/3==32,
              "triangle counts halve recursively: 128 -> 64 -> 32");
        Check(l1.representation.simplification.inputTriangles==128 &&
              l1.representation.simplification.outputTriangles==64 &&
              l2.representation.simplification.inputTriangles==64 &&
              l2.representation.simplification.outputTriangles==32,
              "each level simplifies the immediately preceding representation");
        Check(l1.representation.childClusterIds.size()==4 &&
              l2.representation.childClusterIds.size()==2,
              "each parent level records all clusters from its immediate child level");
        Check(l1.representedSourceTriangleIds.size()==128 &&
              l2.representedSourceTriangleIds==l1.representedSourceTriangleIds,
              "original source-triangle ownership survives every recursive level");
        Check(l1.representation.geometricErrorUpperBound>0 &&
              l2.representation.geometricErrorUpperBound>0 &&
              l2.cumulativeGeometricErrorUpperBoundMeshUnits>
                  l1.cumulativeGeometricErrorUpperBoundMeshUnits,
              "local errors accumulate monotonically using the triangle inequality");
        Check(l1.cumulativeGeometricErrorUpperBoundMeshUnits>=
                  l1.representation.geometricErrorUpperBound &&
              l2.cumulativeGeometricErrorUpperBoundMeshUnits>=
                  l1.cumulativeGeometricErrorUpperBoundMeshUnits+
                  l2.representation.geometricErrorUpperBound,
              "cumulative bound encloses the sum of per-level conservative errors");
        Check(!l1.representation.parentMesh.vertices.empty() &&
              std::all_of(l1.representation.parentMesh.indices.begin(),
                          l1.representation.parentMesh.indices.end(),
                          [&](std::uint32_t index) {
                              return index<l1.representation.parentMesh.vertices.size();
                          }),
              "exact simplified parent mesh is retained with valid topology for recursion");
        for(const auto& level:chain.levels) {
            Check(!level.representation.parentGeometry.clusters.empty(),
                  "each LOD level has renderable parent clusters");
            for(const auto& c:level.representation.parentGeometry.clusters)
                Check(static_cast<double>(c.bounds.geometricError)>=
                      level.cumulativeGeometricErrorUpperBoundMeshUnits,
                      "each parent cluster stores outward-rounded cumulative error");
        }
    }
    Check(ValidateRecursiveLodChain(source,leaves,chain),
          "generated chain passes independent structural/provenance validation");
    auto extendedLeaves=leaves;
    extendedLeaves.jointIndices1.assign(extendedLeaves.vertices.size(),{8,9,10,11});
    extendedLeaves.jointWeights1.assign(extendedLeaves.vertices.size(),{0,0,0,0});
    Check(!ValidateRecursiveLodChain(source,extendedLeaves,chain),
          "legacy recursive chain validator rejects extended base sidecars");

    auto skinned=source;
    skinned.jointIndices.assign(skinned.vertices.size(),{0,1,2,3});
    skinned.jointWeights.assign(skinned.vertices.size(),{0.125f,0.125f,0.125f,0.125f});
    skinned.jointIndices1.assign(skinned.vertices.size(),{4,5,6,7});
    skinned.jointWeights1.assign(skinned.vertices.size(),{0.125f,0.125f,0.125f,0.125f});
    skinned.dualQuaternionSkinning=true;
    auto skinOptions=options;
    skinOptions.parent.parentClustering.preserveSecondarySkinning=true;
    ClusteredMesh skinnedLeaves;
    Check(static_cast<bool>(BuildClusters(skinned,skinnedLeaves,skinOptions.parent.parentClustering)),
          "build exact eight-influence base clusters");
    RecursiveLodChain skinnedChain;
    skinnedChain.baseTriangleCount=777;
    Check(!BuildRecursiveLodChain(skinned,skinnedLeaves,skinnedChain,options) &&
          skinnedChain.baseTriangleCount==777,"default chain rejects extended skinning transactionally");
    Check(static_cast<bool>(BuildRecursiveLodChain(skinned,skinnedLeaves,skinnedChain,skinOptions)) &&
          skinnedChain.levels.size()==2,"opt-in recursive skinning builds two parent levels");
    Check(ValidateRecursiveLodChain(skinned,skinnedLeaves,skinnedChain),
          "independent validation accepts exact extended chain");
    if(skinnedChain.levels.size()==2) {
        Check(skinnedChain.levels[0].representation.parentMesh.indices.size()/3==64 &&
              skinnedChain.levels[1].representation.parentMesh.indices.size()/3==32,
              "extended hierarchy actually reduces 128 -> 64 -> 32");
        for(const auto& level:skinnedChain.levels) {
            const auto& mesh=level.representation.parentMesh;
            const auto& geo=level.representation.parentGeometry;
            Check(mesh.dualQuaternionSkinning && geo.dualQuaternionSkinning &&
                  mesh.jointIndices1.size()==mesh.vertices.size() &&
                  geo.jointIndices1.size()==geo.vertices.size() &&
                  black::ValidateMeshAttributeStreams(mesh),"both parent skin streams and policy survive");
            for(std::size_t i=0;i<mesh.vertices.size();++i)
                Check(mesh.jointIndices[i]==skinned.jointIndices[0] &&
                      mesh.jointWeights[i]==skinned.jointWeights[0] &&
                      mesh.jointIndices1[i]==skinned.jointIndices1[0] &&
                      mesh.jointWeights1[i]==skinned.jointWeights1[0],
                      "all eight equal influences survive each reduction");
        }
        auto bad=skinnedChain;
        bad.levels[1].representation.parentGeometry.jointIndices1[0][0]=42;
        Check(!ValidateRecursiveLodChain(skinned,skinnedLeaves,bad),
              "validator detects altered secondary parent corner");
        bad=skinnedChain;
        bad.levels[1].representation.parentMesh.dualQuaternionSkinning=false;
        Check(!ValidateRecursiveLodChain(skinned,skinnedLeaves,bad),
              "validator detects dropped deformation policy");
        auto badLeaves=skinnedLeaves;
        badLeaves.jointIndices1[0][0]=42;
        Check(!BuildRecursiveLodChain(skinned,badLeaves,bad,skinOptions) &&
              bad.levels.size()==2 && !bad.levels[1].representation.parentMesh.dualQuaternionSkinning,
              "invalid extended base leaves output unchanged");
    }

    RecursiveLodChain repeated;
    result=BuildRecursiveLodChain(source,leaves,repeated,options);
    bool deterministic=static_cast<bool>(result) && repeated.levels.size()==chain.levels.size();
    for(std::size_t i=0;deterministic && i<chain.levels.size();++i) {
        const auto& a=chain.levels[i]; const auto& b=repeated.levels[i];
        deterministic=a.representation.childClusterIds==b.representation.childClusterIds &&
            a.representedSourceTriangleIds==b.representedSourceTriangleIds &&
            SameMesh(a.representation.parentMesh,b.representation.parentMesh) &&
            a.cumulativeGeometricErrorUpperBoundMeshUnits==
                b.cumulativeGeometricErrorUpperBoundMeshUnits;
    }
    Check(deterministic,"recursive chain is deterministic across complete builds");

    RecursiveLodChain sentinel;
    sentinel.baseTriangleCount=777;
    auto invalidLeaves=leaves;
    invalidLeaves.sourceTriangleIds[invalidLeaves.clusters[1].sourceTriangleOffset]=
        invalidLeaves.sourceTriangleIds[invalidLeaves.clusters[0].sourceTriangleOffset];
    result=BuildRecursiveLodChain(source,invalidLeaves,sentinel,options);
    Check(result.error==RecursiveLodError::incompleteBaseCoverage &&
          sentinel.baseTriangleCount==777,
          "duplicate or missing base provenance is rejected transactionally");

    auto invalidOptions=options;
    invalidOptions.targetTriangleRatio=1.0;
    result=BuildRecursiveLodChain(source,leaves,sentinel,invalidOptions);
    Check(result.error==RecursiveLodError::invalidOptions &&
          sentinel.baseTriangleCount==777,
          "invalid recursion settings leave caller output unchanged");

    auto tampered=chain;
    if(!tampered.levels.empty())
        tampered.levels[0].cumulativeGeometricErrorUpperBoundMeshUnits=0.0;
    Check(!ValidateRecursiveLodChain(source,leaves,tampered),
          "validator rejects understated cumulative geometric error");
    tampered=chain;
    if(!tampered.levels.empty() && !tampered.levels[0].representation.parentGeometry.indices.empty())
        tampered.levels[0].representation.parentGeometry.indices[0]=
            static_cast<std::uint16_t>(tampered.levels[0].representation.parentGeometry.clusters[0].vertexCount);
    Check(!ValidateRecursiveLodChain(source,leaves,tampered),
          "validator rejects corrupt parent cluster-local indices");
    tampered=chain;
    if(tampered.levels.size()>1 && !tampered.levels[1].representation.childClusterIds.empty())
        tampered.levels[1].representation.childClusterIds[0]=99;
    Check(!ValidateRecursiveLodChain(source,leaves,tampered),
          "validator rejects missing or invalid refinement-child references");

    std::cout<<"Recursive LOD: "<<chain.baseTriangleCount<<" -> ";
    for(const auto& level:chain.levels)
        std::cout<<level.representation.parentMesh.indices.size()/3<<" -> ";
    std::cout<<" triangles; levels="<<chain.levels.size();
    if(!chain.levels.empty())
        std::cout<<"; cumulative error="<<
            chain.levels.back().cumulativeGeometricErrorUpperBoundMeshUnits
            <<" mesh-space units";
    std::cout<<'\n';
    std::cout<<(failures?"Black-Mesh recursive LOD tests FAILED\n":
                          "Black-Mesh recursive LOD tests passed\n");
    return failures?EXIT_FAILURE:EXIT_SUCCESS;
}
