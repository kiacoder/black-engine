#include "black_mesh_lod_transition.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <vector>
namespace {
int failures=0;
void Check(bool value,const char* message){if(!value){std::cerr<<"FAIL: "<<message<<'\n';++failures;}}
black::MeshVertex V(float x,float y,float z=0.0f,float r=1.0f,float g=1.0f,float b=1.0f){
    return {{x,y,z},{r,g,b}};
}
black::MeshData CoarseSide(){
    black::MeshData m;
    m.vertices={V(0,0),V(0,2),V(-1,1)};
    m.indices={0,1,2};
    return m;
}
black::MeshData FineSide(){
    black::MeshData m;
    m.vertices={V(0,0),V(0,1),V(0,2),V(1,0),V(1,1),V(1,2)};
    m.indices={0,3,4, 0,4,1, 1,4,5, 1,5,2};
    return m;
}
black::MeshData SliverCoarseSide(){
    black::MeshData m;
    // Roughly 20,000:1 aspect ratio, but still wider than the default 1e-5
    // seam-position tolerance so the feature is contractually distinct.
    m.vertices={V(0,0),V(0,2),V(-1.0e-4f,1)};
    m.indices={0,1,2};
    return m;
}
black::MeshData DegenerateCoarseSide(){
    black::MeshData m;
    m.vertices={V(0,0),V(0,2),V(0,1)};
    m.indices={0,1,2};
    return m;
}
black::MeshData QuantizedLargeOrigin(black::MeshData mesh){
    constexpr float scale=1.0f/1024.0f;
    for(auto& vertex:mesh.vertices){
        vertex.position[0]=4096.0f+vertex.position[0]*scale;
        vertex.position[1]=-2048.0f+vertex.position[1]*scale;
        vertex.position[2]=vertex.position[2]*scale;
    }
    return mesh;
}
black::MeshData ReverseWinding(black::MeshData mesh){
    for(std::size_t i=0;i+2<mesh.indices.size();i+=3)
        std::swap(mesh.indices[i+1],mesh.indices[i+2]);
    return mesh;
}
black::MeshData CurvedFineSide(){
    black::MeshData m;
    // Same seam endpoints as CoarseSide, but the fine boundary takes a
    // shallow 3D bend instead of lying on the coarse chord.
    m.vertices={V(0,0,0),V(0.2f,1,0.2f),V(0,2,0),
                V(1,0,0),V(1,1,0.2f),V(1,2,0)};
    m.indices={0,3,4, 0,4,1, 1,4,5, 1,5,2};
    return m;
}
black::MeshData LongDetourFineSide(){
    black::MeshData m;
    // Same endpoints, but this path is far too long to be interpreted as the
    // same seam under the default bounded-morph policy.
    m.vertices={V(0,0,0),V(3,1,0),V(0,2,0),
                V(4,0,0),V(4,1,0),V(4,2,0)};
    m.indices={0,3,4, 0,4,1, 1,4,5, 1,5,2};
    return m;
}
black::MeshData NearCoincidentFineSide(float offset=5.0e-6f){
    auto m=FineSide();
    // Offset only the shared seam. The endpoints and midpoint are within the
    // default 1e-5 tolerance but are not bit-identical to CoarseSide.
    for(const std::uint32_t i : {0u,1u,2u})
        m.vertices[i].position[0]+=offset;
    return m;
}
black::MeshData CoarseRingWithHole(){
    black::MeshData m;
    // Outer square plus an inner square hole. The four inner boundary edges
    // are intentionally coarse and will be split by FineHoleFill.
    m.vertices={
        V(-2,-2),V(2,-2),V(2,2),V(-2,2),
        V(-1,-1),V(1,-1),V(1,1),V(-1,1)
    };
    m.indices={
        0,1,5, 0,5,4,
        1,2,6, 1,6,5,
        2,3,7, 2,7,6,
        3,0,4, 3,4,7
    };
    return m;
}
black::MeshData FineHoleFill(){
    black::MeshData m;
    // 3x3 grid filling the hole. Each side contributes one midpoint, so the
    // coarse ring must gain four vertices and expose eight matching segments.
    m.vertices={
        V(-1,-1),V(0,-1),V(1,-1),
        V(-1,0), V(0,0), V(1,0),
        V(-1,1), V(0,1), V(1,1)
    };
    m.indices={
        0,1,4, 0,4,3,
        1,2,5, 1,5,4,
        3,4,7, 3,7,6,
        4,5,8, 4,8,7
    };
    return m;
}
black::MeshData FineAsymmetricHoleFill(){
    black::MeshData m;
    // Same square boundary as FineHoleFill, but intentionally uneven
    // subdivision counts around the loop: 2/1/2/1 additional vertices.
    // A center fan keeps the fill manifold while stressing arbitrary boundary
    // distributions rather than a regular grid.
    m.vertices={
        V(-1,-1),V(-0.5f,-1),V(0.25f,-1),V(1,-1),
        V(1,-0.2f),V(1,1),V(0.4f,1),V(-0.4f,1),
        V(-1,1),V(-1,0.5f),V(0,0)
    };
    constexpr std::uint32_t center=10;
    for(std::uint32_t i=0;i<10;++i){
        const auto next=(i+1)%10;
        m.indices.insert(m.indices.end(),{center,i,next});
    }
    return m;
}
void AppendTranslated(black::MeshData& dst,const black::MeshData& src,float dx,float dy){
    const auto base=static_cast<std::uint32_t>(dst.vertices.size());
    dst.vertices.reserve(dst.vertices.size()+src.vertices.size());
    for(auto vertex:src.vertices){
        vertex.position[0]+=dx;
        vertex.position[1]+=dy;
        dst.vertices.push_back(vertex);
    }
    dst.indices.reserve(dst.indices.size()+src.indices.size());
    for(const auto index:src.indices) dst.indices.push_back(base+index);
}
black::MeshData CoarseConnectedDoubleHole(){
    black::MeshData m;
    const auto ring=CoarseRingWithHole();
    AppendTranslated(m,ring,-3.0f,0.0f);
    const auto rightBase=static_cast<std::uint32_t>(m.vertices.size());
    AppendTranslated(m,ring,3.0f,0.0f);

    // Join the two rings with a rectangular bridge between their outer
    // boundaries. The result is one connected manifold surface containing two
    // independent inner boundary loops.
    m.indices.insert(m.indices.end(),{
        1,rightBase+0,rightBase+3,
        1,rightBase+3,2
    });
    return m;
}
black::MeshData FineDoubleHoleFill(){
    black::MeshData m;
    const auto fill=FineHoleFill();
    AppendTranslated(m,fill,-3.0f,0.0f);
    AppendTranslated(m,fill,3.0f,0.0f);
    return m;
}
black::MeshData NonManifoldEdgeSide(){
    black::MeshData m;
    m.vertices={V(0,0),V(0,2),V(-1,1),V(1,1),V(0,1,1)};
    // Edge 0-1 is owned by three triangles.
    m.indices={0,1,2, 1,0,3, 0,1,4};
    return m;
}
black::MeshData BranchingBoundarySide(){
    black::MeshData m;
    // The intended coarse-edge endpoints are vertices 0 and 2, but the only
    // short curved boundary route between them passes through vertex 1. Two
    // separate triangles touch at vertex 1, giving that boundary vertex four
    // neighbors. The curved-path stitcher must refuse to choose a branch.
    m.vertices={
        V(0,0,0),V(0.2f,1,0.2f),V(0,2,0),
        V(-1,0,0),V(-1,1,0),
        V(1,1,0),V(1,2,0)
    };
    m.indices={0,3,4, 0,4,1, 1,5,6, 1,6,2};
    return m;
}
bool SameMesh(const black::MeshData& a,const black::MeshData& b){
    const auto sameVertex=[](const black::MeshVertex& left,const black::MeshVertex& right){
        for(int i=0;i<3;++i)
            if(left.position[i]!=right.position[i]||left.color[i]!=right.color[i]) return false;
        return true;
    };
    return std::equal(a.vertices.begin(),a.vertices.end(),b.vertices.begin(),b.vertices.end(),sameVertex)&&
           a.indices==b.indices&&a.normals==b.normals&&a.tangents==b.tangents&&a.texcoords0==b.texcoords0&&
           a.jointIndices==b.jointIndices&&a.jointWeights==b.jointWeights&&
           a.jointIndices1==b.jointIndices1&&a.jointWeights1==b.jointWeights1&&
           a.triangleMaterialIds==b.triangleMaterialIds&&a.material==b.material&&
           a.pbrMetallic==b.pbrMetallic&&a.pbrRoughness==b.pbrRoughness&&
           a.jointInverseTransposeNormals==b.jointInverseTransposeNormals&&
           a.dualQuaternionSkinning==b.dualQuaternionSkinning;
}
void AddStaticAttributes(black::MeshData& mesh,std::uint32_t materialBase){
    mesh.normals.resize(mesh.vertices.size(),{0.0f,0.0f,1.0f});
    mesh.tangents.resize(mesh.vertices.size(),{1.0f,0.0f,0.0f,1.0f});
    mesh.texcoords0.resize(mesh.vertices.size());
    for(std::size_t i=0;i<mesh.vertices.size();++i)
        mesh.texcoords0[i]={
            mesh.vertices[i].position[0],
            mesh.vertices[i].position[1]*0.5f};
    mesh.triangleMaterialIds.resize(mesh.indices.size()/3);
    for(std::uint32_t face=0;face<mesh.triangleMaterialIds.size();++face)
        mesh.triangleMaterialIds[face]=materialBase+face;
}
void AddAttributes(black::MeshData& mesh,std::uint32_t materialBase){
    AddStaticAttributes(mesh,materialBase);
    mesh.jointIndices.resize(mesh.vertices.size());
    mesh.jointWeights.resize(mesh.vertices.size());
    for(std::size_t i=0;i<mesh.vertices.size();++i) {
        const float joint0=0.8f-0.2f*mesh.vertices[i].position[1];
        mesh.jointIndices[i]={0u,1u,0u,0u};
        mesh.jointWeights[i]={joint0,1.0f-joint0,0.0f,0.0f};
    }
}
}
int main(){
    using namespace black::mesh;
    const auto coarse=CoarseSide(),fine=FineSide();
    black::MeshData stitchedCoarse,stitchedFine;
    const auto result=StitchLodBoundaries(coarse,fine,stitchedCoarse,stitchedFine);
    Check(static_cast<bool>(result),"coarse/fine boundary stitch succeeds");
    if(result){
        Check(result.tJunctionsBefore==1,"detects one original T-junction");
        Check(result.tJunctionsAfter==0,"removes all T-junctions");
        Check(result.insertedVerticesA==1,"inserts fine midpoint into coarse boundary");
        Check(result.insertedVerticesB==0,"does not perturb already finer boundary");
        Check(result.sharedBoundaryEdges==2,"both seam segments match exactly");
        Check(stitchedCoarse.indices.size()/3==4,"coarse boundary triangle is safely re-triangulated");
    }

    const auto sliverCoarse=SliverCoarseSide();
    black::MeshData sliverA,sliverB;
    const auto sliverResult=StitchLodBoundaries(
        sliverCoarse,fine,sliverA,sliverB);
    Check(static_cast<bool>(sliverResult) &&
          sliverResult.tJunctionsAfter==0 &&
          sliverResult.sharedBoundaryEdges==2,
          "extremely thin but nonzero-area coarse triangle still stitches exactly");

    const auto degenerateCoarse=DegenerateCoarseSide();
    black::MeshData degenerateA=coarse,degenerateB=fine;
    const auto degenerateResult=StitchLodBoundaries(
        degenerateCoarse,fine,degenerateA,degenerateB);
    Check(!degenerateResult &&
          degenerateResult.error==LodTransitionError::invalidMesh,
          "exact zero-area transition triangle is rejected before stitching");
    Check(degenerateA.indices==coarse.indices &&
          degenerateB.indices==fine.indices,
          "zero-area transition rejection is transactional");

    const auto quantizedCoarse=QuantizedLargeOrigin(coarse);
    const auto quantizedFine=QuantizedLargeOrigin(fine);
    black::MeshData quantizedA,quantizedB;
    const auto quantizedResult=StitchLodBoundaries(
        quantizedCoarse,quantizedFine,quantizedA,quantizedB);
    Check(static_cast<bool>(quantizedResult) &&
          quantizedResult.tJunctionsBefore==1 &&
          quantizedResult.tJunctionsAfter==0 &&
          quantizedResult.sharedBoundaryEdges==2,
          "large-origin quantized seam preserves exact split topology");

    // Rich sidecar attributes follow the same seam repair. The inserted
    // coarse midpoint must exactly adopt the compatible fine-side attributes,
    // while every fan triangle retains the source coarse face material.
    auto attributedCoarse=coarse,attributedFine=fine;
    AddAttributes(attributedCoarse,7u);
    AddAttributes(attributedFine,20u);
    black::MeshData attributedCoarseOut,attributedFineOut;
    const auto attributedResult=StitchLodBoundaries(
        attributedCoarse,attributedFine,attributedCoarseOut,attributedFineOut);
    Check(static_cast<bool>(attributedResult),
          "normal/tangent/UV/material seam stitch succeeds");
    if(attributedResult){
        Check(attributedCoarseOut.normals.size()==attributedCoarseOut.vertices.size() &&
              attributedCoarseOut.tangents.size()==attributedCoarseOut.vertices.size() &&
              attributedCoarseOut.texcoords0.size()==attributedCoarseOut.vertices.size() &&
              attributedCoarseOut.jointIndices.size()==attributedCoarseOut.vertices.size() &&
              attributedCoarseOut.jointWeights.size()==attributedCoarseOut.vertices.size(),
              "retriangulated coarse side keeps all vertex/deformation sidecars aligned");
        Check(attributedCoarseOut.triangleMaterialIds.size()==
                  attributedCoarseOut.indices.size()/3 &&
              attributedFineOut.triangleMaterialIds==attributedFine.triangleMaterialIds,
              "stitch keeps per-face material IDs aligned and preserves untouched fine materials");
        for(const auto material:attributedCoarseOut.triangleMaterialIds)
            Check(material==7u,"all coarse fan triangles inherit their source face material");
        bool foundAttributedMidpoint=false;
        for(std::size_t i=0;i<attributedCoarseOut.vertices.size();++i){
            const auto& vertex=attributedCoarseOut.vertices[i];
            if(std::abs(vertex.position[0])<1.0e-7f &&
               std::abs(vertex.position[1]-1.0f)<1.0e-7f &&
               std::abs(vertex.position[2])<1.0e-7f){
                foundAttributedMidpoint=true;
                Check(attributedCoarseOut.normals[i]==attributedFine.normals[1] &&
                      attributedCoarseOut.tangents[i]==attributedFine.tangents[1] &&
                      attributedCoarseOut.texcoords0[i]==attributedFine.texcoords0[1] &&
                      attributedCoarseOut.jointIndices[i]==attributedFine.jointIndices[1] &&
                      attributedCoarseOut.jointWeights[i]==attributedFine.jointWeights[1],
                      "inserted coarse midpoint exactly adopts compatible fine-side attributes and skinning");
            }
        }
        Check(foundAttributedMidpoint,"attribute-aware stitch inserts the expected seam midpoint");
    }

    // Linear spatial skin weights give an independent exact interpolation
    // oracle for each original, inserted edge and generated fan-center vertex.
    auto eightCoarse=attributedCoarse,eightFine=attributedFine;
    const auto addEight=[](black::MeshData& mesh) {
        mesh.dualQuaternionSkinning=true;
        mesh.jointIndices.assign(mesh.vertices.size(),{0,1,2,3});
        mesh.jointWeights.assign(mesh.vertices.size(),{.125f,.125f,.125f,.125f});
        mesh.jointIndices1.assign(mesh.vertices.size(),{4,5,6,7});
        mesh.jointWeights1.resize(mesh.vertices.size());
        for(std::size_t i=0;i<mesh.vertices.size();++i) {
            const float dy=.03125f*mesh.vertices[i].position[1];
            mesh.jointWeights1[i]={.125f+dy,.125f-dy,.125f,.125f};
        }
    };
    addEight(eightCoarse);addEight(eightFine);
    eightCoarse.material=std::make_shared<const black::horizon::MaterialAssetV1>();
    eightCoarse.pbrMetallic=.2f;eightCoarse.pbrRoughness=.7f;
    eightFine.material=std::make_shared<const black::horizon::MaterialAssetV1>();
    eightFine.pbrMetallic=.5f;eightFine.pbrRoughness=.6f;
    // Equivalent weight moved across the primary/secondary boundary must
    // canonicalize by joint identity, not slot index.
    std::swap(eightFine.jointIndices[0][0],eightFine.jointIndices1[0][0]);
    std::swap(eightFine.jointWeights[0][0],eightFine.jointWeights1[0][0]);
    black::MeshData eightA,eightB;
    const auto eightCoarseBefore=eightCoarse,eightFineBefore=eightFine;
    const auto eightResult=StitchLodBoundaries(eightCoarse,eightFine,eightA,eightB);
    Check(SameMesh(eightCoarse,eightCoarseBefore)&&SameMesh(eightFine,eightFineBefore),
          "stitch preserves both original meshes and all authored sidecars");
    if(eightResult){
        // In-place results are supported: no output can change an input before
        // both sides have finished reading it.
        auto inplaceA=eightCoarse,inplaceB=eightFine;
        const auto inplace=StitchLodBoundaries(inplaceA,inplaceB,inplaceA,inplaceB);
        Check(inplace&&inplace.tJunctionsBefore==eightResult.tJunctionsBefore&&
              inplace.tJunctionsAfter==eightResult.tJunctionsAfter&&
              inplace.insertedVerticesA==eightResult.insertedVerticesA&&
              inplace.insertedVerticesB==eightResult.insertedVerticesB&&
              inplace.sharedBoundaryEdges==eightResult.sharedBoundaryEdges&&
              SameMesh(inplaceA,eightA)&&SameMesh(inplaceB,eightB),
              "in-place stitch matches detached output including all material and skin sidecars");
        // Two matching single-edge triangles with canonical eight-slot
        // weights exercise the unsplit path independently of retriangulation.
        auto matchedA=eightCoarse,matchedB=eightCoarse;
        matchedB.vertices[2].position[0]=1.f;
        matchedB.texcoords0[2][0]=1.f;
        for(auto* mesh:{&matchedA,&matchedB})
            mesh->jointWeights1.assign(mesh->vertices.size(),{.125f,.125f,.125f,.125f});
        black::MeshData alreadyA,alreadyB;
        const auto already=StitchLodBoundaries(matchedA,matchedB,alreadyA,alreadyB);
        Check(already&&already.insertedVerticesA==0&&already.insertedVerticesB==0&&
              already.tJunctionsBefore==0&&already.tJunctionsAfter==0&&
              already.sharedBoundaryEdges==1&&SameMesh(alreadyA,matchedA)&&SameMesh(alreadyB,matchedB),
              "already matched attributed seams preserve whole meshes without further splits");
    }
    Check(eightResult&&eightResult.insertedVerticesA==1&&eightResult.tJunctionsAfter==0&&
          eightA.dualQuaternionSkinning&&eightB.dualQuaternionSkinning&&
          black::ValidateMeshAttributeStreams(eightA)&&black::ValidateMeshAttributeStreams(eightB),
          "eight-influence seam canonicalizes reordered slots and eliminates the T-junction");
    const auto exactSkin=[](const black::MeshData& mesh) {
        if(mesh.jointIndices.size()!=mesh.vertices.size()||mesh.jointWeights.size()!=mesh.vertices.size()||
           mesh.jointIndices1.size()!=mesh.vertices.size()||mesh.jointWeights1.size()!=mesh.vertices.size())
            return false;
        for(std::size_t i=0;i<mesh.vertices.size();++i) {
            std::array<double,8> weights{};
            for(std::size_t k=0;k<4;++k) {
                const auto j0=mesh.jointIndices[i][k],j1=mesh.jointIndices1[i][k];
                if(j0>=8||j1>=8) return false;
                weights[j0]+=mesh.jointWeights[i][k];weights[j1]+=mesh.jointWeights1[i][k];
            }
            const double dy=.03125*mesh.vertices[i].position[1];
            for(std::size_t j=0;j<8;++j) {
                const double expected=.125+(j==4?dy:j==5?-dy:0.);
                if(std::abs(weights[j]-expected)>1e-6||weights[j]<=0.) return false;
            }
        }
        return !mesh.vertices.empty();
    };
    Check(exactSkin(eightA)&&exactSkin(eightB),"both stitched meshes preserve all eight analytic weight fields");
    auto secondaryConflict=eightFine;
    secondaryConflict.jointWeights1[1][0]+=.03125f;
    secondaryConflict.jointWeights1[1][1]-=.03125f;
    auto eightUnchangedA=eightCoarse,eightUnchangedB=eightFine;
    const auto rejectedSecondary=StitchLodBoundaries(eightCoarse,secondaryConflict,eightUnchangedA,eightUnchangedB);
    Check(rejectedSecondary.error==LodTransitionError::incompatibleBoundaryAttributes&&
          eightUnchangedA.indices==eightCoarse.indices&&eightUnchangedB.indices==eightFine.indices&&
          eightUnchangedA.jointWeights1==eightCoarse.jointWeights1&&eightUnchangedB.jointWeights1==eightFine.jointWeights1,
          "secondary-only midpoint incompatibility rejects without mutating outputs");
    auto policyConflict=eightFine;policyConflict.dualQuaternionSkinning=false;
    Check(StitchLodBoundaries(eightCoarse,policyConflict,eightUnchangedA,eightUnchangedB).error==
          LodTransitionError::incompatibleBoundaryAttributes,
          "mismatched skin deformation policy rejected");
    auto malformedEight=eightFine;malformedEight.jointWeights1.pop_back();
    Check(StitchLodBoundaries(eightCoarse,malformedEight,eightUnchangedA,eightUnchangedB).error==
          LodTransitionError::invalidMesh,"malformed secondary seam rejected");
    std::cout<<"Eight-influence parent seam fixture: exact analytic weights and rollback\n";
    auto endpointNormalConflict=attributedFine;
    endpointNormalConflict.normals[0]={1.0f,0.0f,0.0f};
    black::MeshData preservedAttrA=attributedCoarse,preservedAttrB=attributedFine;
    const auto endpointRejected=StitchLodBoundaries(
        attributedCoarse,endpointNormalConflict,preservedAttrA,preservedAttrB);
    Check(!endpointRejected &&
          endpointRejected.error==LodTransitionError::incompatibleBoundaryAttributes,
          "exact-position seam endpoint with incompatible normal is rejected");
    Check(preservedAttrA.indices==attributedCoarse.indices &&
          preservedAttrB.indices==attributedFine.indices,
          "endpoint attribute rejection is transactional");

    auto midpointUvConflict=attributedFine;
    midpointUvConflict.texcoords0[1][0]+=0.25f;
    preservedAttrA=attributedCoarse;
    preservedAttrB=attributedFine;
    const auto uvRejected=StitchLodBoundaries(
        attributedCoarse,midpointUvConflict,preservedAttrA,preservedAttrB);
    Check(!uvRejected &&
          uvRejected.error==LodTransitionError::incompatibleBoundaryAttributes,
          "inserted seam vertex with incompatible UV is rejected transactionally");

    auto reorderedSkin=attributedFine;
    std::swap(reorderedSkin.jointIndices[0][0],reorderedSkin.jointIndices[0][1]);
    std::swap(reorderedSkin.jointWeights[0][0],reorderedSkin.jointWeights[0][1]);
    black::MeshData reorderedA,reorderedB;
    const auto reorderedResult=StitchLodBoundaries(
        attributedCoarse,reorderedSkin,reorderedA,reorderedB);
    Check(static_cast<bool>(reorderedResult),
          "equivalent skin weights with reordered influence slots canonicalize successfully");

    auto midpointSkinConflict=attributedFine;
    midpointSkinConflict.jointWeights[1]={0.9f,0.1f,0.0f,0.0f};
    preservedAttrA=attributedCoarse;
    preservedAttrB=attributedFine;
    const auto skinRejected=StitchLodBoundaries(
        attributedCoarse,midpointSkinConflict,preservedAttrA,preservedAttrB);
    Check(!skinRejected &&
          skinRejected.error==LodTransitionError::incompatibleBoundaryAttributes,
          "inserted seam vertex with incompatible skin weights is rejected transactionally");

    auto missingNormalSide=attributedFine;
    missingNormalSide.normals.clear();
    const auto layoutRejected=StitchLodBoundaries(
        attributedCoarse,missingNormalSide,preservedAttrA,preservedAttrB);
    Check(!layoutRejected &&
          layoutRejected.error==LodTransitionError::incompatibleBoundaryAttributes,
          "mismatched optional attribute layouts are rejected explicitly");

    black::MeshData reverseA,reverseB;
    const auto reverse=StitchLodBoundaries(fine,coarse,reverseA,reverseB);
    Check(static_cast<bool>(reverse) && reverse.tJunctionsAfter==0,
          "stitch is symmetric when the finer mesh is passed first");
    Check(reverse.insertedVerticesA==0 && reverse.insertedVerticesB==1,
          "reverse call splits only the coarse second mesh");

    // Triangle winding must not affect topological seam matching. Exercise
    // each side independently and both sides together; the stitcher should
    // preserve each input's orientation while still producing the exact same
    // two shared seam segments with no T-junctions.
    for(const auto& windingCase : std::vector<std::pair<black::MeshData,black::MeshData>>{
            {ReverseWinding(coarse), fine},
            {coarse, ReverseWinding(fine)},
            {ReverseWinding(coarse), ReverseWinding(fine)}}) {
        black::MeshData windingA,windingB;
        const auto windingResult=StitchLodBoundaries(
            windingCase.first,windingCase.second,windingA,windingB);
        Check(static_cast<bool>(windingResult),
              "reversed triangle winding does not break boundary stitching");
        if(windingResult) {
            Check(windingResult.tJunctionsAfter==0 &&
                  windingResult.sharedBoundaryEdges==2,
                  "reversed winding preserves exact crack-free seam segmentation");
        }
    }

    const auto curvedFine=CurvedFineSide();
    black::MeshData curvedCoarseOut,curvedFineOut;
    const auto curved=StitchLodBoundaries(
        coarse,curvedFine,curvedCoarseOut,curvedFineOut);
    Check(static_cast<bool>(curved),
          "curved/non-planar fine boundary stitches against coarse chord");
    if(curved){
        Check(curved.insertedVerticesA==1 && curved.insertedVerticesB==0,
              "curved seam inserts the fine bend point only into the coarse side");
        Check(curved.sharedBoundaryEdges==2,
              "curved seam becomes two exactly shared boundary segments");
        Check(curved.tJunctionsAfter==0,
              "curved seam leaves no conventional T-junctions");
        bool foundBend=false;
        for(const auto& vertex:curvedCoarseOut.vertices)
            if(std::abs(vertex.position[0]-0.2f)<1.0e-6f &&
               std::abs(vertex.position[1]-1.0f)<1.0e-6f &&
               std::abs(vertex.position[2]-0.2f)<1.0e-6f)
                foundBend=true;
        Check(foundBend,
              "coarse boundary adopts the exact curved fine-boundary point");
    }
    black::MeshData curvedReverseA,curvedReverseB;
    const auto curvedReverse=StitchLodBoundaries(
        curvedFine,coarse,curvedReverseA,curvedReverseB);
    Check(static_cast<bool>(curvedReverse) &&
          curvedReverse.insertedVerticesA==0 &&
          curvedReverse.insertedVerticesB==1,
          "curved boundary stitch remains symmetric");

    auto curvedIncompatible=curvedFine;
    curvedIncompatible.vertices[1].color[0]=0.0f;
    black::MeshData preservedCurvedA=coarse,preservedCurvedB=curvedFine;
    const auto curvedRejected=StitchLodBoundaries(
        coarse,curvedIncompatible,preservedCurvedA,preservedCurvedB);
    Check(!curvedRejected &&
          curvedRejected.error==LodTransitionError::incompatibleBoundaryAttributes,
          "curved boundary morph rejects incompatible interpolated attributes");
    Check(preservedCurvedA.indices==coarse.indices &&
          preservedCurvedB.indices==curvedFine.indices,
          "failed curved boundary morph is transactional");

    const auto longDetour=LongDetourFineSide();
    black::MeshData detourA,detourB;
    const auto detourRejected=StitchLodBoundaries(
        coarse,longDetour,detourA,detourB);
    Check(!detourRejected && detourRejected.error==LodTransitionError::noSharedBoundary,
          "long unrelated boundary detour is rejected by the stretch bound");

    const auto nearCoincident=NearCoincidentFineSide();
    black::MeshData nearA,nearB;
    const auto nearResult=StitchLodBoundaries(
        coarse,nearCoincident,nearA,nearB);
    Check(static_cast<bool>(nearResult),
          "near-coincident boundary vertices canonicalize within position tolerance");
    if(nearResult){
        Check(nearResult.tJunctionsAfter==0 && nearResult.sharedBoundaryEdges==2,
              "near-coincident seam becomes two exact shared boundary segments");
        bool foundCanonicalStartA=false,foundCanonicalStartB=false;
        for(const auto& vertex:nearA.vertices)
            if(std::abs(vertex.position[0]-2.5e-6f)<1.0e-8f &&
               std::abs(vertex.position[1])<1.0e-7f)
                foundCanonicalStartA=true;
        for(const auto& vertex:nearB.vertices)
            if(std::abs(vertex.position[0]-2.5e-6f)<1.0e-8f &&
               std::abs(vertex.position[1])<1.0e-7f)
                foundCanonicalStartB=true;
        Check(foundCanonicalStartA && foundCanonicalStartB,
              "reciprocal near endpoints share one exact midpoint canonical position");
    }

    const auto holeRing=CoarseRingWithHole();
    const auto holeFill=FineHoleFill();
    black::MeshData holeRingOut,holeFillOut;
    const auto holeResult=StitchLodBoundaries(
        holeRing,holeFill,holeRingOut,holeFillOut);
    Check(static_cast<bool>(holeResult),
          "manifold inner-hole boundary stitches against a finer fill loop");
    if(holeResult){
        Check(holeResult.tJunctionsBefore==4 && holeResult.tJunctionsAfter==0,
              "four hole-loop T-junctions are removed");
        Check(holeResult.insertedVerticesA==4 && holeResult.insertedVerticesB==0,
              "hole stitch inserts exactly one midpoint on each coarse inner edge");
        Check(holeResult.sharedBoundaryEdges==8,
              "hole loop becomes eight exact shared boundary segments");
    }
    black::MeshData holeReverseA,holeReverseB;
    const auto holeReverse=StitchLodBoundaries(
        ReverseWinding(holeFill),ReverseWinding(holeRing),
        holeReverseA,holeReverseB);
    Check(static_cast<bool>(holeReverse) &&
          holeReverse.tJunctionsAfter==0 &&
          holeReverse.sharedBoundaryEdges==8,
          "hole-loop stitching survives reversed winding and argument order");

    auto asymmetricHoleRing=CoarseRingWithHole();
    auto asymmetricHoleFill=FineAsymmetricHoleFill();
    AddStaticAttributes(asymmetricHoleRing,300u);
    AddStaticAttributes(asymmetricHoleFill,400u);
    black::MeshData asymmetricHoleA,asymmetricHoleB;
    const auto asymmetricHoleResult=StitchLodBoundaries(
        asymmetricHoleRing,asymmetricHoleFill,
        asymmetricHoleA,asymmetricHoleB);
    Check(static_cast<bool>(asymmetricHoleResult),
          "uneven fine-hole boundary distribution stitches transactionally");
    if(asymmetricHoleResult){
        Check(asymmetricHoleResult.tJunctionsBefore==6 &&
              asymmetricHoleResult.tJunctionsAfter==0,
              "asymmetric hole removes all six uneven boundary T-junctions");
        Check(asymmetricHoleResult.insertedVerticesA==6 &&
              asymmetricHoleResult.insertedVerticesB==0,
              "asymmetric hole inserts every distinct fine boundary split");
        Check(asymmetricHoleResult.sharedBoundaryEdges==10,
              "asymmetric hole produces the exact ten shared boundary segments");
        Check(asymmetricHoleA.triangleMaterialIds.size()==
                  asymmetricHoleA.indices.size()/3 &&
              asymmetricHoleB.triangleMaterialIds==
                  asymmetricHoleFill.triangleMaterialIds,
              "asymmetric hole preserves material stream alignment");
    }

    // Multiple-hole regression: one connected coarse surface owns two inner
    // loops, while the fine side contains two disconnected fill islands. Both
    // loops must be repaired in one transaction without cross-loop confusion.
    auto doubleHoleCoarse=CoarseConnectedDoubleHole();
    auto doubleHoleFine=FineDoubleHoleFill();
    AddStaticAttributes(doubleHoleCoarse,100u);
    AddStaticAttributes(doubleHoleFine,200u);
    black::MeshData doubleHoleCoarseOut,doubleHoleFineOut;
    const auto doubleHoleResult=StitchLodBoundaries(
        doubleHoleCoarse,doubleHoleFine,doubleHoleCoarseOut,doubleHoleFineOut);
    Check(static_cast<bool>(doubleHoleResult),
          "two independent manifold hole loops stitch in one transaction");
    if(doubleHoleResult){
        Check(doubleHoleResult.tJunctionsBefore==8 &&
              doubleHoleResult.tJunctionsAfter==0,
              "double-hole stitch removes all eight original T-junctions");
        Check(doubleHoleResult.insertedVerticesA==8 &&
              doubleHoleResult.insertedVerticesB==0,
              "double-hole stitch inserts one midpoint on every coarse hole edge");
        Check(doubleHoleResult.sharedBoundaryEdges==16,
              "double-hole stitch produces sixteen exact shared boundary segments");
        Check(doubleHoleCoarseOut.normals.size()==doubleHoleCoarseOut.vertices.size() &&
              doubleHoleCoarseOut.tangents.size()==doubleHoleCoarseOut.vertices.size() &&
              doubleHoleCoarseOut.texcoords0.size()==doubleHoleCoarseOut.vertices.size() &&
              doubleHoleCoarseOut.triangleMaterialIds.size()==
                  doubleHoleCoarseOut.indices.size()/3,
              "double-hole retriangulation keeps static attribute streams aligned");
        Check(doubleHoleFineOut.triangleMaterialIds==
                  doubleHoleFine.triangleMaterialIds,
              "double-hole stitching preserves untouched fine-side material IDs");
    }
    black::MeshData doubleHoleReverseA,doubleHoleReverseB;
    const auto doubleHoleReverse=StitchLodBoundaries(
        ReverseWinding(doubleHoleFine),ReverseWinding(doubleHoleCoarse),
        doubleHoleReverseA,doubleHoleReverseB);
    Check(static_cast<bool>(doubleHoleReverse) &&
          doubleHoleReverse.tJunctionsAfter==0 &&
          doubleHoleReverse.sharedBoundaryEdges==16,
          "double-hole stitching survives reversed winding and argument order");

    black::MeshData nearReverseA,nearReverseB;
    const auto nearReverse=StitchLodBoundaries(
        nearCoincident,coarse,nearReverseA,nearReverseB);
    Check(static_cast<bool>(nearReverse) &&
          nearReverse.tJunctionsAfter==0 &&
          nearReverse.sharedBoundaryEdges==2,
          "near-coincident canonicalization is symmetric under argument reversal");

    const auto beyondTolerance=NearCoincidentFineSide(5.0e-5f);
    black::MeshData beyondA,beyondB;
    const auto beyondResult=StitchLodBoundaries(
        coarse,beyondTolerance,beyondA,beyondB);
    Check(!beyondResult,
          "boundary offsets beyond position tolerance are not silently snapped");

    auto nearColorConflict=nearCoincident;
    nearColorConflict.vertices[0].color[0]=0.0f;
    black::MeshData preservedNearA=coarse,preservedNearB=nearCoincident;
    const auto nearColorRejected=StitchLodBoundaries(
        coarse,nearColorConflict,preservedNearA,preservedNearB);
    Check(!nearColorRejected &&
          nearColorRejected.error==LodTransitionError::incompatibleBoundaryAttributes,
          "near-coincident canonicalization rejects incompatible endpoint attributes");
    Check(preservedNearA.indices==coarse.indices &&
          preservedNearB.indices==nearCoincident.indices,
          "failed near-coincident canonicalization is transactional");

    auto distant=fine;
    for(auto& vertex:distant.vertices) vertex.position[0]+=10.0f;
    black::MeshData noSharedA,noSharedB;
    const auto noShared=StitchLodBoundaries(coarse,distant,noSharedA,noSharedB);
    Check(!noShared && noShared.error==LodTransitionError::noSharedBoundary,
          "unrelated boundaries are not treated as a stitch");

    black::MeshData invalidTopologyA=coarse,invalidTopologyB=fine;
    const auto nonManifoldEdge=NonManifoldEdgeSide();
    const auto nonManifoldRejected=StitchLodBoundaries(
        nonManifoldEdge,fine,invalidTopologyA,invalidTopologyB);
    Check(!nonManifoldRejected &&
          nonManifoldRejected.error==LodTransitionError::invalidMesh,
          "transition stitching rejects an edge owned by more than two triangles");
    Check(invalidTopologyA.indices==coarse.indices &&
          invalidTopologyB.indices==fine.indices,
          "non-manifold edge rejection is transactional");

    const auto branchingBoundary=BranchingBoundarySide();
    invalidTopologyA=coarse;
    invalidTopologyB=branchingBoundary;
    const auto branchingRejected=StitchLodBoundaries(
        coarse,branchingBoundary,invalidTopologyA,invalidTopologyB);
    Check(!branchingRejected &&
          branchingRejected.error==LodTransitionError::noSharedBoundary,
          "curved seam traversal refuses an ambiguous branching boundary vertex");
    Check(invalidTopologyA.indices==coarse.indices &&
          invalidTopologyB.indices==branchingBoundary.indices,
          "ambiguous branching-seam rejection is transactional");

    black::MeshData unchangedA=coarse,unchangedB=fine;
    auto incompatible=fine;
    incompatible.vertices[1].color[0]=0.0f;
    incompatible.vertices[1].color[1]=0.0f;
    incompatible.vertices[1].color[2]=0.0f;
    const auto rejected=StitchLodBoundaries(coarse,incompatible,unchangedA,unchangedB);
    Check(!rejected && rejected.error==LodTransitionError::incompatibleBoundaryAttributes,
          "attribute mismatch is rejected");
    Check(unchangedA.indices==coarse.indices && unchangedB.indices==fine.indices,
          "failed stitch preserves both output meshes");

    auto failedInPlaceA=attributedCoarse,failedInPlaceB=attributedFine;
    failedInPlaceB.vertices[1].color[0]=0.f;
    const auto failedBeforeA=failedInPlaceA,failedBeforeB=failedInPlaceB;
    const auto inplaceRejected=StitchLodBoundaries(failedInPlaceA,failedInPlaceB,failedInPlaceA,failedInPlaceB);
    Check(!inplaceRejected&&inplaceRejected.error==LodTransitionError::incompatibleBoundaryAttributes&&
          SameMesh(failedInPlaceA,failedBeforeA)&&SameMesh(failedInPlaceB,failedBeforeB),
          "failed aliased stitch preserves every input and output stream");

    auto invalidOptions=LodTransitionOptions{};
    invalidOptions.positionTolerance=0;
    const auto bad=StitchLodBoundaries(coarse,fine,unchangedA,unchangedB,invalidOptions);
    Check(!bad && bad.error==LodTransitionError::invalidOptions,"invalid tolerance rejected");
    invalidOptions=LodTransitionOptions{};
    invalidOptions.maxBoundaryPathStretch=0.99;
    const auto badStretch=StitchLodBoundaries(
        coarse,fine,unchangedA,unchangedB,invalidOptions);
    Check(!badStretch && badStretch.error==LodTransitionError::invalidOptions,
          "invalid curved-boundary path stretch rejected");

    if(failures){std::cerr<<failures<<" LOD transition test(s) failed\n";return 1;}
    std::cout<<"PASS: mixed-LOD boundary T-junction detection, symmetric edge splitting, exact seam matching, transactional failure\n";
    return 0;
}
