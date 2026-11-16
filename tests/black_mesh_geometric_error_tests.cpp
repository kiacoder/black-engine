#include "black_mesh_geometric_error.h"
#include "black_mesh_simplification.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <map>
#include <utility>
#include <vector>

namespace {
int failures=0;
void Check(bool ok,const char* message) {
    if(!ok) { std::cerr<<"FAIL: "<<message<<'\n'; ++failures; }
}

black::MeshData MakeOctahedron() {
    black::MeshData mesh;
    mesh.vertices={
        {{1,0,0},{1,1,1}},{{0,1,0},{1,1,1}},{{-1,0,0},{1,1,1}},
        {{0,-1,0},{1,1,1}},{{0,0,1},{1,1,1}},{{0,0,-1},{1,1,1}}
    };
    mesh.indices={4,0,1,4,1,2,4,2,3,4,3,0,
                  5,1,0,5,2,1,5,3,2,5,0,3};
    return mesh;
}

black::MeshData MakeSubdividedOctahedron(std::uint32_t levels) {
    auto mesh=MakeOctahedron();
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
}

int main() {
    using namespace black::mesh;
    auto octa=MakeOctahedron();
    GeometricErrorOptions options;
    options.subdivisionDepth=0;
    auto exact=EstimateConservativeMeshErrorUpperBound(octa,octa,options);
    Check(static_cast<bool>(exact),"identical valid meshes are accepted");
    Check(exact.sampledMaximumMeshUnits==0.0,
          "identical meshes have zero sampled point-to-surface distance");
    Check(exact.upperBoundMeshUnits>0.0 &&
          exact.upperBoundMeshUnits==exact.maximumCoveringDiameterMeshUnits,
          "conservative bound adds the source-triangle covering diameter");

    options.subdivisionDepth=3;
    auto refined=EstimateConservativeMeshErrorUpperBound(octa,octa,options);
    Check(static_cast<bool>(refined) && refined.upperBoundMeshUnits<exact.upperBoundMeshUnits,
          "uniform subdivision tightens the conservative bound on identical surfaces");
    Check(refined.pointTriangleTests>0 &&
          refined.pointTriangleTests<=options.maximumPointTriangleTests,
          "point-to-triangle work is counted and remains within the configured cap");

    auto source=MakeSubdividedOctahedron(2);
    black::MeshData simplified;
    SimplificationOptions simplifyOptions;
    simplifyOptions.targetTriangleCount=64;
    const auto simplify=SimplifyMeshQem(source,simplified,simplifyOptions);
    Check(static_cast<bool>(simplify) && simplify.stats.targetReached,
          "curved source fixture simplifies to 64 triangles");
    options.maximumTrianglesPerMesh=128;
    options.subdivisionDepth=2;
    auto measured=EstimateConservativeMeshErrorUpperBound(source,simplified,options);
    Check(static_cast<bool>(measured),"bounded symmetric geometric error evaluates for the curved fixture");
    Check(std::isfinite(measured.upperBoundMeshUnits) &&
          measured.upperBoundMeshUnits>=measured.sampledMaximumMeshUnits,
          "conservative upper bound is finite and no smaller than its sampled maximum");

    auto shifted=octa;
    for(auto& vertex:shifted.vertices) vertex.position[0]+=3.0f;
    auto separated=EstimateConservativeMeshErrorUpperBound(octa,shifted,options);
    Check(static_cast<bool>(separated) && separated.sampledMaximumMeshUnits>1.0,
          "bidirectional metric detects spatial separation");

    auto invalid=octa;
    invalid.indices[0]=static_cast<std::uint32_t>(invalid.vertices.size()+1);
    Check(EstimateConservativeMeshErrorUpperBound(invalid,octa,options).status==
          GeometricErrorStatus::indexOutOfRange,"out-of-range indices are rejected");
    invalid=octa;
    invalid.vertices[0].position[0]=std::numeric_limits<float>::infinity();
    Check(EstimateConservativeMeshErrorUpperBound(invalid,octa,options).status==
          GeometricErrorStatus::nonFinitePosition,"non-finite positions are rejected");
    invalid=octa;
    invalid.indices[1]=invalid.indices[0];
    Check(EstimateConservativeMeshErrorUpperBound(invalid,octa,options).status==
          GeometricErrorStatus::degenerateTriangle,"degenerate triangles are rejected");
    invalid=octa;
    invalid.indices.pop_back();
    Check(EstimateConservativeMeshErrorUpperBound(invalid,octa,options).status==
          GeometricErrorStatus::incompleteTriangleList,"incomplete triangle lists are rejected");

    auto limited=options;
    limited.maximumPointTriangleTests=1;
    Check(EstimateConservativeMeshErrorUpperBound(source,simplified,limited).status==
          GeometricErrorStatus::workLimitExceeded,"excessive evaluation work is rejected before execution");
    limited=options;
    limited.maximumTrianglesPerMesh=4;
    Check(EstimateConservativeMeshErrorUpperBound(octa,octa,limited).status==
          GeometricErrorStatus::tooManyTriangles,"mesh triangle cap is enforced");
    limited=options;
    limited.subdivisionDepth=6;
    Check(EstimateConservativeMeshErrorUpperBound(octa,octa,limited).status==
          GeometricErrorStatus::invalidOptions,"subdivision depth is bounded");

    std::cout<<"Conservative sphere error upper bound: "<<measured.upperBoundMeshUnits
             <<" mesh-space units (sampled maximum "<<measured.sampledMaximumMeshUnits<<")\n";
    std::cout<<(failures?"Black-Mesh geometric-error tests FAILED\n":
                          "Black-Mesh geometric-error tests passed\n");
    return failures?EXIT_FAILURE:EXIT_SUCCESS;
}
