#include "black_mesh_lod_transition.h"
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
    black::MeshData reverseA,reverseB;
    const auto reverse=StitchLodBoundaries(fine,coarse,reverseA,reverseB);
    Check(static_cast<bool>(reverse) && reverse.tJunctionsAfter==0,
          "stitch is symmetric when the finer mesh is passed first");
    Check(reverse.insertedVerticesA==0 && reverse.insertedVerticesB==1,
          "reverse call splits only the coarse second mesh");

    auto distant=fine;
    for(auto& vertex:distant.vertices) vertex.position[0]+=10.0f;
    black::MeshData noSharedA,noSharedB;
    const auto noShared=StitchLodBoundaries(coarse,distant,noSharedA,noSharedB);
    Check(!noShared && noShared.error==LodTransitionError::noSharedBoundary,
          "unrelated boundaries are not treated as a stitch");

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

    auto invalidOptions=LodTransitionOptions{};
    invalidOptions.positionTolerance=0;
    const auto bad=StitchLodBoundaries(coarse,fine,unchangedA,unchangedB,invalidOptions);
    Check(!bad && bad.error==LodTransitionError::invalidOptions,"invalid tolerance rejected");

    if(failures){std::cerr<<failures<<" LOD transition test(s) failed\n";return 1;}
    std::cout<<"PASS: mixed-LOD boundary T-junction detection, symmetric edge splitting, exact seam matching, transactional failure\n";
    return 0;
}
