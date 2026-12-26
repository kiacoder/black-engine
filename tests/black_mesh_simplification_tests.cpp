#include "black_mesh_simplification.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <map>
#include <utility>
#include <set>
#include <tuple>

namespace {
int failures=0;
void Check(bool ok,const char* message) {
    if(!ok) { std::cerr<<"FAIL: "<<message<<'\n'; ++failures; }
}

black::MeshData MakeGrid(std::uint32_t side) {
    black::MeshData mesh;
    for(std::uint32_t y=0;y<=side;++y)
        for(std::uint32_t x=0;x<=side;++x)
            mesh.vertices.push_back({{static_cast<float>(x),static_cast<float>(y),0.0f},
                                     {static_cast<float>(x)/side,static_cast<float>(y)/side,1.0f}});
    for(std::uint32_t y=0;y<side;++y) for(std::uint32_t x=0;x<side;++x) {
        const auto a=y*(side+1)+x,b=a+1,c=a+side+1,d=c+1;
        mesh.indices.insert(mesh.indices.end(),{a,b,d,a,d,c});
    }
    return mesh;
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

double MaxSphereCentroidError(const black::MeshData& mesh) {
    double maximum=0.0;
    for(std::size_t i=0;i<mesh.indices.size();i+=3) {
        const auto& a=mesh.vertices[mesh.indices[i]];
        const auto& b=mesh.vertices[mesh.indices[i+1]];
        const auto& c=mesh.vertices[mesh.indices[i+2]];
        const double x=(a.position[0]+b.position[0]+c.position[0])/3.0;
        const double y=(a.position[1]+b.position[1]+c.position[1])/3.0;
        const double z=(a.position[2]+b.position[2]+c.position[2])/3.0;
        maximum=(std::max)(maximum,std::abs(1.0-std::sqrt(x*x+y*y+z*z)));
    }
    return maximum;
}
std::set<std::tuple<float,float,float>> BoundaryPositions(const black::MeshData& mesh,
                                                          std::uint32_t side) {
    std::set<std::tuple<float,float,float>> result;
    for(const auto& v:mesh.vertices) {
        const auto x=v.position[0],y=v.position[1];
        if(x==0 || y==0 || x==static_cast<float>(side) || y==static_cast<float>(side))
            result.emplace(x,y,v.position[2]);
    }
    return result;
}

double SurfaceArea(const black::MeshData& mesh) {
    double total=0.0;
    for(std::size_t i=0;i<mesh.indices.size();i+=3) {
        const auto& a=mesh.vertices[mesh.indices[i]];
        const auto& b=mesh.vertices[mesh.indices[i+1]];
        const auto& c=mesh.vertices[mesh.indices[i+2]];
        const double ab[3]={b.position[0]-a.position[0],b.position[1]-a.position[1],b.position[2]-a.position[2]};
        const double ac[3]={c.position[0]-a.position[0],c.position[1]-a.position[1],c.position[2]-a.position[2]};
        const double x=ab[1]*ac[2]-ab[2]*ac[1];
        const double y=ab[2]*ac[0]-ab[0]*ac[2];
        const double z=ab[0]*ac[1]-ab[1]*ac[0];
        total+=0.5*std::sqrt(x*x+y*y+z*z);
    }
    return total;
}

double PointTriangleDistanceSquared(const double p[3], const double a[3],
                                    const double b[3], const double c[3]) {
    const auto dot=[](const double x[3],const double y[3]) {
        return x[0]*y[0]+x[1]*y[1]+x[2]*y[2];
    };
    double ab[3],ac[3],ap[3];
    for(int i=0;i<3;++i) { ab[i]=b[i]-a[i]; ac[i]=c[i]-a[i]; ap[i]=p[i]-a[i]; }
    const double d1=dot(ab,ap),d2=dot(ac,ap);
    if(d1<=0.0 && d2<=0.0) return dot(ap,ap);
    double bp[3]; for(int i=0;i<3;++i) bp[i]=p[i]-b[i];
    const double d3=dot(ab,bp),d4=dot(ac,bp);
    if(d3>=0.0 && d4<=d3) return dot(bp,bp);
    const double vc=d1*d4-d3*d2;
    if(vc<=0.0 && d1>=0.0 && d3<=0.0) {
        const double v=d1/(d1-d3); double q[3];
        for(int i=0;i<3;++i) q[i]=a[i]+v*ab[i];
        double delta[3]; for(int i=0;i<3;++i) delta[i]=p[i]-q[i];
        return dot(delta,delta);
    }
    double cp[3]; for(int i=0;i<3;++i) cp[i]=p[i]-c[i];
    const double d5=dot(ab,cp),d6=dot(ac,cp);
    if(d6>=0.0 && d5<=d6) return dot(cp,cp);
    const double vb=d5*d2-d1*d6;
    if(vb<=0.0 && d2>=0.0 && d6<=0.0) {
        const double w=d2/(d2-d6); double q[3];
        for(int i=0;i<3;++i) q[i]=a[i]+w*ac[i];
        double delta[3]; for(int i=0;i<3;++i) delta[i]=p[i]-q[i];
        return dot(delta,delta);
    }
    const double va=d3*d6-d5*d4;
    if(va<=0.0 && (d4-d3)>=0.0 && (d5-d6)>=0.0) {
        const double w=(d4-d3)/((d4-d3)+(d5-d6)); double q[3];
        for(int i=0;i<3;++i) q[i]=b[i]+w*(c[i]-b[i]);
        double delta[3]; for(int i=0;i<3;++i) delta[i]=p[i]-q[i];
        return dot(delta,delta);
    }
    const double denom=1.0/(va+vb+vc),v=vb*denom,w=vc*denom;
    double q[3],delta[3];
    for(int i=0;i<3;++i) { q[i]=a[i]+ab[i]*v+ac[i]*w; delta[i]=p[i]-q[i]; }
    return dot(delta,delta);
}

// Symmetric vertex-to-triangle sampling diagnostic. This is deliberately NOT
// a Hausdorff bound: points between samples may have greater deviation.
double SymmetricVertexSampleDeviation(const black::MeshData& a,const black::MeshData& b) {
    const auto directed=[](const black::MeshData& samples,const black::MeshData& surface) {
        double maximum=0.0;
        for(const auto& vertex:samples.vertices) {
            const double p[3]={vertex.position[0],vertex.position[1],vertex.position[2]};
            double nearest=std::numeric_limits<double>::infinity();
            for(std::size_t i=0;i<surface.indices.size();i+=3) {
                const auto& va=surface.vertices[surface.indices[i]];
                const auto& vb=surface.vertices[surface.indices[i+1]];
                const auto& vc=surface.vertices[surface.indices[i+2]];
                const double pa[3]={va.position[0],va.position[1],va.position[2]};
                const double pb[3]={vb.position[0],vb.position[1],vb.position[2]};
                const double pc[3]={vc.position[0],vc.position[1],vc.position[2]};
                nearest=(std::min)(nearest,PointTriangleDistanceSquared(p,pa,pb,pc));
            }
            maximum=(std::max)(maximum,std::sqrt(nearest));
        }
        return maximum;
    };
    return (std::max)(directed(a,b),directed(b,a));
}

std::uint32_t ConnectedComponentCount(const black::MeshData& mesh) {
    std::vector<std::uint32_t> parent(mesh.vertices.size());
    for(std::uint32_t i=0;i<parent.size();++i) parent[i]=i;
    const auto root=[&](std::uint32_t value) {
        while(parent[value]!=value) value=parent[value];
        return value;
    };
    for(std::size_t i=0;i<mesh.indices.size();i+=3) {
        const auto a=root(mesh.indices[i]),b=root(mesh.indices[i+1]),c=root(mesh.indices[i+2]);
        parent[b]=a; parent[c]=a;
    }
    std::set<std::uint32_t> roots;
    for(auto index:mesh.indices) roots.insert(root(index));
    return static_cast<std::uint32_t>(roots.size());
}

std::pair<std::uint32_t,std::uint32_t> EdgeCounts(const black::MeshData& mesh) {
    std::map<std::pair<std::uint32_t,std::uint32_t>,std::uint32_t> edges;
    for(std::size_t i=0;i<mesh.indices.size();i+=3) {
        const std::uint32_t tri[3]={mesh.indices[i],mesh.indices[i+1],mesh.indices[i+2]};
        for(int e=0;e<3;++e) {
            auto a=tri[e],b=tri[(e+1)%3];
            if(a>b) std::swap(a,b);
            ++edges[{a,b}];
        }
    }
    std::uint32_t boundary=0,nonManifold=0;
    for(const auto& [edge,count]:edges) {
        (void)edge;
        if(count==1) ++boundary;
        else if(count>2) ++nonManifold;
    }
    return {boundary,nonManifold};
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
    using black::MeshData;
    using namespace black::mesh;
    auto grid=MakeGrid(12);
    MeshData simplified,repeat;
    SimplificationOptions options;
    options.targetTriangleCount=180;
    auto extended=grid;
    extended.jointIndices.assign(grid.vertices.size(),{0,1,2,3});
    extended.jointWeights.assign(grid.vertices.size(),{.125f,.125f,.125f,.125f});
    extended.jointIndices1.assign(grid.vertices.size(),{4,5,6,7});
    extended.jointWeights1.assign(grid.vertices.size(),{.125f,.125f,.125f,.125f});
    extended.dualQuaternionSkinning=true;
    MeshData extendedOut,extendedRepeat;
    const auto extendedResult=SimplifyMeshQem(extended,extendedOut,options);
    const auto extendedAgain=SimplifyMeshQem(extended,extendedRepeat,options);
    Check(black::ValidateMeshAttributeStreams(extended)&&extendedResult&&extendedAgain&&
          extendedResult.stats.collapsedVertices>0&&extendedResult.stats.targetReached&&
          black::ValidateMeshAttributeStreams(extendedOut)&&extendedOut.dualQuaternionSkinning&&
          SameMesh(extendedOut,extendedRepeat)&&
          extendedOut.jointIndices==extendedRepeat.jointIndices&&
          extendedOut.jointWeights==extendedRepeat.jointWeights&&
          extendedOut.jointIndices1==extendedRepeat.jointIndices1&&
          extendedOut.jointWeights1==extendedRepeat.jointWeights1,
          "eight-influence QEM reduces topology, preserves skinning policy and is deterministic");
    Check(extendedOut.jointIndices1.size()==extendedOut.vertices.size()&&
          std::all_of(extendedOut.jointWeights1.begin(),extendedOut.jointWeights1.end(),
            [](const auto& w){return w==black::MeshJointWeights{.125f,.125f,.125f,.125f};})&&
          std::all_of(extendedOut.jointIndices1.begin(),extendedOut.jointIndices1.end(),
            [](const auto& j){return j==black::MeshJointIndices{4,5,6,7};}),
          "all eight positive influences survive homogeneous edge collapses");
    auto inverseTranspose=extended;
    inverseTranspose.dualQuaternionSkinning=false;
    inverseTranspose.jointInverseTransposeNormals=true;
    inverseTranspose.normals.assign(grid.vertices.size(),{0.f,1.f,0.f});
    auto noCollapse=options;
    noCollapse.targetTriangleCount=static_cast<std::uint32_t>(grid.indices.size()/3);
    MeshData untouchedSkin;
    const auto unchangedSkin=SimplifyMeshQem(inverseTranspose,untouchedSkin,noCollapse);
    Check(unchangedSkin&&unchangedSkin.stats.collapsedVertices==0&&
          black::ValidateMeshAttributeStreams(untouchedSkin)&&untouchedSkin.jointInverseTransposeNormals&&
          !untouchedSkin.dualQuaternionSkinning&&
          untouchedSkin.jointIndices1.size()==untouchedSkin.vertices.size()&&
          std::all_of(untouchedSkin.jointIndices1.begin(),untouchedSkin.jointIndices1.end(),
            [](const auto& j){return j==black::MeshJointIndices{4,5,6,7};}),
          "no-collapse compaction preserves eight-slot inverse-transpose normal policy");
    auto legacy=extended;
    legacy.dualQuaternionSkinning=false;
    legacy.jointIndices1.clear();legacy.jointWeights1.clear();
    legacy.jointWeights.assign(grid.vertices.size(),{.25f,.25f,.25f,.25f});
    MeshData legacyOut;
    const auto legacyResult=SimplifyMeshQem(legacy,legacyOut,options);
    Check(legacyResult&&legacyResult.stats.targetReached&&black::ValidateMeshAttributeStreams(legacyOut)&&
          legacyOut.jointIndices1.empty()&&legacyOut.jointWeights1.empty()&&
          std::all_of(legacyOut.jointWeights.begin(),legacyOut.jointWeights.end(),
            [](const auto& w){return w==black::MeshJointWeights{.25f,.25f,.25f,.25f};}),
          "legacy four-influence contract preserved without creating secondary streams");
    auto malformed=extended;
    malformed.jointWeights1.pop_back();
    auto rejectedOutput=extendedOut;
    Check(SimplifyMeshQem(malformed,rejectedOutput,options).error==SimplificationError::invalidAttributeData&&
          SameMesh(rejectedOutput,extendedOut)&&rejectedOutput.jointWeights1==extendedOut.jointWeights1&&
          rejectedOutput.jointIndices1==extendedOut.jointIndices1,
          "malformed secondary stream rejected without changing output");
    auto r=SimplifyMeshQem(grid,simplified,options);
    Check(static_cast<bool>(r),"QEM simplifier accepts a regular manifold grid");
    Check(r.stats.inputTriangles==288,"input triangle count reported");
    Check(r.stats.outputTriangles<r.stats.inputTriangles,"QEM reduces triangle count");
    Check(r.stats.targetReached,"grid target triangle count reached");
    Check(r.stats.protectedBoundaryVertices==48,"all open-grid boundary vertices protected");
    Check(r.stats.collapsedVertices>0,"successful edge collapses reported");
    Check(simplified.indices.size()==static_cast<std::size_t>(r.stats.outputTriangles)*3,
          "output index count matches triangle count");
    Check(BoundaryPositions(simplified,12)==BoundaryPositions(grid,12),
          "all original open-boundary positions survive unchanged");

    std::set<std::array<std::uint32_t,3>> uniqueFaces;
    for(std::size_t i=0;i<simplified.indices.size();i+=3) {
        auto a=simplified.indices[i],b=simplified.indices[i+1],c=simplified.indices[i+2];
        Check(a<simplified.vertices.size() && b<simplified.vertices.size() &&
              c<simplified.vertices.size(),"compacted output indices remain in range");
        Check(a!=b && b!=c && c!=a,"no degenerate output triangles");
        std::array<std::uint32_t,3> face={a,b,c};
        std::sort(face.begin(),face.end());
        Check(uniqueFaces.insert(face).second,"no duplicate output triangles");
    }
    Check(std::abs(SurfaceArea(simplified)-SurfaceArea(grid))<1e-9,
          "planar simplification preserves exact covered surface area");
    const auto topology=EdgeCounts(simplified);
    Check(topology.first==48 && topology.second==0,
          "simplified open grid has exactly its original boundary and no non-manifold edges");    for(const auto& v:simplified.vertices)
        for(int c=0;c<3;++c)
            Check(std::isfinite(v.position[c]) && std::isfinite(v.color[c]),
                  "output attributes remain finite");

    auto r2=SimplifyMeshQem(grid,repeat,options);
    Check(static_cast<bool>(r2) && SameMesh(simplified,repeat),
          "simplification output is deterministic");

    // A closed octahedron is allowed to simplify while retaining a valid surface.
    black::MeshData octa;
    octa.vertices={
        {{1,0,0},{1,1,1}},{{0,1,0},{1,1,1}},{{-1,0,0},{1,1,1}},
        {{0,-1,0},{1,1,1}},{{0,0,1},{1,1,1}},{{0,0,-1},{1,1,1}}
    };
    octa.indices={4,0,1,4,1,2,4,2,3,4,3,0,
                  5,1,0,5,2,1,5,3,2,5,0,3};
    MeshData octaOut;
    options.targetTriangleCount=6;
    r=SimplifyMeshQem(octa,octaOut,options);
    Check(static_cast<bool>(r) && r.stats.outputTriangles==6 && r.stats.targetReached,
          "closed octahedron simplifies by one valid manifold collapse");
    // A single collapse with disjoint secondary joints and shared primary
    // joints exercises the independent top-eight reduction and tie ordering.
    auto varied=octa;
    varied.jointIndices.assign(varied.vertices.size(),{0,1,2,3});
    varied.jointWeights.assign(varied.vertices.size(),{.125f,.125f,.125f,.125f});
    for(std::size_t i=0;i<varied.vertices.size();++i) {
        const auto first=static_cast<std::uint16_t>(4+4*i);
        varied.jointIndices1.push_back({first,static_cast<std::uint16_t>(first+1),
            static_cast<std::uint16_t>(first+2),static_cast<std::uint16_t>(first+3)});
        varied.jointWeights1.push_back({.125f,.125f,.125f,.125f});
    }
    MeshData variedOut;
    const auto variedResult=SimplifyMeshQem(varied,variedOut,options);
    Check(variedResult&&variedResult.stats.collapsedVertices==1&&
          black::ValidateMeshAttributeStreams(variedOut),"varied eight-influence rig collapses once");
    std::set<std::size_t> surviving;
    std::size_t changed=0,changedSource=varied.vertices.size();
    if(variedOut.jointIndices.size()==variedOut.vertices.size()&&
       variedOut.jointWeights.size()==variedOut.vertices.size()&&
       variedOut.jointWeights1.size()==variedOut.vertices.size()&&
       variedOut.jointIndices1.size()==variedOut.vertices.size()) {
        for(std::size_t i=0;i<variedOut.vertices.size();++i) {
            std::size_t old=varied.vertices.size();
            for(std::size_t j=0;j<varied.vertices.size();++j)
                if(std::equal(std::begin(variedOut.vertices[i].position),std::end(variedOut.vertices[i].position),
                    std::begin(varied.vertices[j].position))) {old=j;break;}
            Check(old<varied.vertices.size(),"endpoint position maps to original vertex");
            if(old==varied.vertices.size()) continue;
            surviving.insert(old);
            if(variedOut.jointWeights[i]!=varied.jointWeights[old]||
               variedOut.jointWeights1[i]!=varied.jointWeights1[old]) {
                ++changed;changedSource=old;
                for(std::size_t k=0;k<4;++k) {
                    Check(variedOut.jointIndices[i][k]==k&&
                          std::abs(variedOut.jointWeights[i][k]-1.f/6.f)<1e-6f&&
                          std::abs(variedOut.jointWeights1[i][k]-1.f/12.f)<1e-6f,
                          "shared and disjoint influences normalized jointly to independent oracle");
                }
            } else Check(variedOut.jointIndices1[i]==varied.jointIndices1[old],
                         "uncollapsed secondary joint IDs remain exact");
        }
    }
    std::size_t removed=varied.vertices.size();
    for(std::size_t i=0;i<varied.vertices.size();++i) if(!surviving.count(i)) removed=i;
    Check(changed==1&&changedSource<varied.vertices.size()&&removed<varied.vertices.size(),
          "exactly one endpoint's skinning changed");
    if(changed==1&&changedSource<varied.vertices.size()&&removed<varied.vertices.size()) {
        const auto& expected=varied.jointIndices1[(std::min)(changedSource,removed)];
        for(std::size_t i=0;i<variedOut.vertices.size();++i)
            if(std::equal(std::begin(variedOut.vertices[i].position),std::end(variedOut.vertices[i].position),
                          std::begin(varied.vertices[changedSource].position)))
                Check(variedOut.jointIndices1[i]==expected,"ties retain smaller joint IDs deterministically");
    }
    auto sphere=MakeSubdividedOctahedron(2);
    MeshData sphereOut;
    options.targetTriangleCount=64;
    r=SimplifyMeshQem(sphere,sphereOut,options);
    Check(static_cast<bool>(r) && r.stats.inputTriangles==128 &&
          r.stats.outputTriangles<=64 && r.stats.targetReached,
          "subdivided closed sphere simplifies to the requested triangle budget");
    const auto sphereTopology=EdgeCounts(sphereOut);
    Check(sphereTopology.first==0 && sphereTopology.second==0,
          "closed sphere remains closed and manifold after simplification");
    Check(MaxSphereCentroidError(sphereOut)<0.35,
          "curved-surface centroid deviation stays within fixture tolerance");
    const double sampledSphereDeviation=SymmetricVertexSampleDeviation(sphere,sphereOut);
    Check(std::isfinite(sampledSphereDeviation) && sampledSphereDeviation<0.45,
          "bidirectional vertex-to-triangle sample deviation stays within curved-fixture tolerance");

    // Spatially separate closed components must remain topologically separate.
    black::MeshData disconnected=octa;
    const auto secondBase=static_cast<std::uint32_t>(disconnected.vertices.size());
    for(const auto& vertex:octa.vertices) {
        auto copy=vertex;
        copy.position[0]+=5.0f;
        disconnected.vertices.push_back(copy);
    }
    for(auto index:octa.indices) disconnected.indices.push_back(index+secondBase);
    MeshData disconnectedOut;
    options.targetTriangleCount=12;
    r=SimplifyMeshQem(disconnected,disconnectedOut,options);
    Check(static_cast<bool>(r) && r.stats.targetReached,
          "two separated closed components simplify within the combined triangle budget");
    Check(ConnectedComponentCount(disconnectedOut)==2,
          "simplification does not weld or merge disconnected components");
    Check(EdgeCounts(disconnectedOut).second==0,
          "disconnected simplified output remains manifold");

    options.maximumQuadricCost=1.0e-20;
    MeshData costLimited;
    r=SimplifyMeshQem(sphere,costLimited,options);
    Check(static_cast<bool>(r) && !r.stats.targetReached &&
          r.stats.outputTriangles==128,
          "QEM cost cutoff refuses collapses above the configured budget");
    options.maximumQuadricCost=0.0;
    // A closed tetrahedron cannot be collapsed to a duplicate double-sided
    // triangle. The target is allowed to remain unmet rather than corrupting topology.
    black::MeshData tetra;
    tetra.vertices={
        {{1,1,1},{1,1,1}},{{-1,-1,1},{1,1,1}},
        {{-1,1,-1},{1,1,1}},{{1,-1,-1},{1,1,1}}
    };
    tetra.indices={0,2,1,0,1,3,0,3,2,1,2,3};
    MeshData tetraOut;
    options.targetTriangleCount=2;
    r=SimplifyMeshQem(tetra,tetraOut,options);
    Check(static_cast<bool>(r),"closed tetrahedron accepted");
    Check(r.stats.outputTriangles==4 && !r.stats.targetReached,
          "duplicate-face guard refuses invalid tetrahedron collapse");

    black::MeshData nonManifold;
    nonManifold.vertices={
        {{0,0,0},{1,1,1}},{{1,0,0},{1,1,1}},{{0,1,0},{1,1,1}},
        {{0,-1,0},{1,1,1}},{{0,0,1},{1,1,1}}
    };
    nonManifold.indices={0,1,2,1,0,3,0,1,4};
    MeshData untouched;
    untouched.vertices.push_back({{9,9,9},{1,1,1}});
    const auto oldSentinel=untouched.vertices[0].position[0];
    r=SimplifyMeshQem(nonManifold,untouched,options);
    Check(r.error==SimplificationError::nonManifoldInput,
          "three faces sharing an edge are rejected");
    Check(untouched.vertices.size()==1 && untouched.vertices[0].position[0]==oldSentinel,
          "output remains unchanged on topology validation failure");

    black::MeshData bowTie;
    bowTie.vertices={
        {{0,0,0},{1,1,1}},{{1,0,0},{1,1,1}},{{0,1,0},{1,1,1}},
        {{-1,0,0},{1,1,1}},{{0,-1,0},{1,1,1}}
    };
    bowTie.indices={0,1,2,0,3,4};
    r=SimplifyMeshQem(bowTie,untouched,options);
    Check(r.error==SimplificationError::nonManifoldInput,
          "disconnected bow-tie vertex links are rejected");
    black::MeshData empty;
    r=SimplifyMeshQem(empty,untouched,options);
    Check(r.error==SimplificationError::emptyMesh,"empty meshes are rejected");
    auto nonFinite=grid;
    nonFinite.vertices[0].position[0]=std::numeric_limits<float>::quiet_NaN();
    r=SimplifyMeshQem(nonFinite,untouched,options);
    Check(r.error==SimplificationError::nonFiniteVertex,
          "non-finite vertex attributes are rejected");
    auto invalid=grid;
    invalid.indices[0]=static_cast<std::uint32_t>(invalid.vertices.size()+1);
    r=SimplifyMeshQem(invalid,untouched,options);
    Check(r.error==SimplificationError::indexOutOfRange,
          "out-of-range indices are rejected");

    auto incomplete=grid;
    incomplete.indices.pop_back();
    r=SimplifyMeshQem(incomplete,untouched,options);
    Check(r.error==SimplificationError::incompleteTriangleList,
          "incomplete triangle lists are rejected");

    auto degenerate=grid;
    degenerate.indices[1]=degenerate.indices[0];
    r=SimplifyMeshQem(degenerate,untouched,options);
    Check(r.error==SimplificationError::degenerateTriangle,
          "degenerate triangles are rejected");

    options.maximumInputTriangles=32;
    r=SimplifyMeshQem(grid,untouched,options);
    Check(r.error==SimplificationError::invalidOptions,
          "configured CPU input cap is enforced");
    options.maximumInputTriangles=4096;
    options.targetTriangleCount=0;
    r=SimplifyMeshQem(grid,untouched,options);
    Check(r.error==SimplificationError::invalidOptions,
          "zero target triangle count is rejected");

    std::cout<<"Symmetric sphere vertex-sample deviation: "<<sampledSphereDeviation<<" world units\n";
    std::cout<<(failures?"Black-Mesh simplification tests FAILED\n":
                          "Black-Mesh simplification tests passed\n");
    return failures?EXIT_FAILURE:EXIT_SUCCESS;
}
