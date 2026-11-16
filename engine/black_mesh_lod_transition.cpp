#include "black_mesh_lod_transition.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <iterator>
#include <map>
#include <set>
#include <vector>

namespace black::mesh {
namespace {
using EdgeKey = std::uint64_t;
using PositionKey = std::array<std::uint32_t,3>;

EdgeKey MakeEdge(std::uint32_t a,std::uint32_t b) {
    if(a>b) std::swap(a,b);
    return (static_cast<EdgeKey>(a)<<32)|b;
}
PositionKey PositionBits(const MeshVertex& v) {
    return {std::bit_cast<std::uint32_t>(v.position[0]),
            std::bit_cast<std::uint32_t>(v.position[1]),
            std::bit_cast<std::uint32_t>(v.position[2])};
}
bool ValidMesh(const MeshData& mesh) {
    if(mesh.vertices.empty() || mesh.indices.empty() || mesh.indices.size()%3) return false;
    for(const auto& v:mesh.vertices) for(int c=0;c<3;++c)
        if(!std::isfinite(v.position[c]) || !std::isfinite(v.color[c])) return false;
    for(auto i:mesh.indices) if(i>=mesh.vertices.size()) return false;
    return true;
}
std::map<EdgeKey,std::uint32_t> EdgeCounts(const MeshData& mesh) {
    std::map<EdgeKey,std::uint32_t> counts;
    for(std::size_t i=0;i<mesh.indices.size();i+=3) {
        const auto a=mesh.indices[i],b=mesh.indices[i+1],c=mesh.indices[i+2];
        ++counts[MakeEdge(a,b)]; ++counts[MakeEdge(b,c)]; ++counts[MakeEdge(c,a)];
    }
    return counts;
}
std::vector<std::uint32_t> BoundaryVertices(const MeshData& mesh) {
    const auto counts=EdgeCounts(mesh);
    std::set<std::uint32_t> unique;
    for(const auto& [edge,count]:counts) if(count==1) {
        unique.insert(static_cast<std::uint32_t>(edge>>32));
        unique.insert(static_cast<std::uint32_t>(edge));
    }
    return {unique.begin(),unique.end()};
}
bool CollinearOverlap(const MeshVertex& a,const MeshVertex& b,
                       const MeshVertex& c,const MeshVertex& d,double tolerance) {
    double ab[3]{},ac[3]{},ad[3]{};
    double length2=0.0;
    for(int i=0;i<3;++i) { ab[i]=b.position[i]-a.position[i]; ac[i]=c.position[i]-a.position[i]; ad[i]=d.position[i]-a.position[i]; length2+=ab[i]*ab[i]; }
    const double length=std::sqrt(length2);
    if(length<=tolerance) return false;
    double crossC[3]{ab[1]*ac[2]-ab[2]*ac[1],ab[2]*ac[0]-ab[0]*ac[2],ab[0]*ac[1]-ab[1]*ac[0]};
    double crossD[3]{ab[1]*ad[2]-ab[2]*ad[1],ab[2]*ad[0]-ab[0]*ad[2],ab[0]*ad[1]-ab[1]*ad[0]};
    const double distC=std::sqrt(crossC[0]*crossC[0]+crossC[1]*crossC[1]+crossC[2]*crossC[2])/length;
    const double distD=std::sqrt(crossD[0]*crossD[0]+crossD[1]*crossD[1]+crossD[2]*crossD[2])/length;
    if(distC>tolerance || distD>tolerance) return false;
    const double tc=(ac[0]*ab[0]+ac[1]*ab[1]+ac[2]*ab[2])/length2;
    const double td=(ad[0]*ab[0]+ad[1]*ab[1]+ad[2]*ab[2])/length2;
    const double overlap=std::min(1.0,std::max(tc,td))-std::max(0.0,std::min(tc,td));
    return overlap*length>tolerance;
}

bool PointOnSegment(const MeshVertex& p,const MeshVertex& a,const MeshVertex& b,
                    double tolerance,double& t) {
    double ab[3]{},ap[3]{};
    double length2=0.0,dot=0.0;
    for(int c=0;c<3;++c) {
        ab[c]=static_cast<double>(b.position[c])-a.position[c];
        ap[c]=static_cast<double>(p.position[c])-a.position[c];
        length2+=ab[c]*ab[c]; dot+=ap[c]*ab[c];
    }
    if(length2<=tolerance*tolerance) return false;
    t=dot/length2;
    if(t<=0.0 || t>=1.0) return false;
    double distance2=0.0;
    for(int c=0;c<3;++c) {
        const double delta=ap[c]-t*ab[c];
        distance2+=delta*delta;
    }
    return distance2<=tolerance*tolerance;
}
std::uint32_t CountTJunctions(const MeshData& edgeMesh,const MeshData& pointMesh,double tolerance) {
    const auto counts=EdgeCounts(edgeMesh);
    const auto points=BoundaryVertices(pointMesh);
    std::uint32_t result=0;
    for(const auto& [edge,count]:counts) if(count==1) {
        const auto a=static_cast<std::uint32_t>(edge>>32),b=static_cast<std::uint32_t>(edge);
        for(auto point:points) {
            double t=0.0;
            if(PointOnSegment(pointMesh.vertices[point],edgeMesh.vertices[a],edgeMesh.vertices[b],tolerance,t))
                ++result;
        }
    }
    return result;
}
bool SplitOneSide(const MeshData& target,const MeshData& other,double positionTolerance,
                  double colorTolerance,MeshData& output,std::uint32_t& inserted) {
    MeshData candidate=target;
    const auto targetEdges=EdgeCounts(target);
    const auto otherBoundary=BoundaryVertices(other);
    std::map<EdgeKey,std::vector<std::pair<double,std::uint32_t>>> splits;
    std::map<PositionKey,std::uint32_t> existing;
    for(std::uint32_t i=0;i<candidate.vertices.size();++i)
        existing.emplace(PositionBits(candidate.vertices[i]),i);

    for(const auto& [edge,count]:targetEdges) if(count==1) {
        const auto a=static_cast<std::uint32_t>(edge>>32),b=static_cast<std::uint32_t>(edge);
        for(auto otherIndex:otherBoundary) {
            const auto& point=other.vertices[otherIndex];
            double t=0.0;
            if(!PointOnSegment(point,target.vertices[a],target.vertices[b],positionTolerance,t)) continue;
            const auto key=PositionBits(point);
            std::uint32_t localIndex=0;
            const auto found=existing.find(key);
            if(found!=existing.end()) {
                localIndex=found->second;
                for(int c=0;c<3;++c)
                    if(std::abs(candidate.vertices[localIndex].color[c]-point.color[c])>colorTolerance) return false;
            } else {
                MeshVertex insertedVertex{};
                for(int c=0;c<3;++c) {
                    insertedVertex.position[c]=point.position[c];
                    const double interpolated=(1.0-t)*target.vertices[a].color[c]+t*target.vertices[b].color[c];
                    if(std::abs(interpolated-point.color[c])>colorTolerance) return false;
                    insertedVertex.color[c]=static_cast<float>(interpolated);
                }
                localIndex=static_cast<std::uint32_t>(candidate.vertices.size());
                candidate.vertices.push_back(insertedVertex);
                existing.emplace(key,localIndex);
                ++inserted;
            }
            splits[edge].push_back({t,localIndex});
        }
    }

    if(splits.empty()) { output=target; return true; }
    std::vector<std::uint32_t> newIndices;
    newIndices.reserve(target.indices.size()+splits.size()*6);
    for(std::size_t tri=0;tri<target.indices.size();tri+=3) {
        const std::array<std::uint32_t,3> v{target.indices[tri],target.indices[tri+1],target.indices[tri+2]};
        std::vector<std::uint32_t> perimeter;
        for(int side=0;side<3;++side) {
            const auto a=v[side],b=v[(side+1)%3];
            perimeter.push_back(a);
            const auto found=splits.find(MakeEdge(a,b));
            if(found==splits.end()) continue;
            auto ordered=found->second;
            std::sort(ordered.begin(),ordered.end(),[](const auto& x,const auto& y){return x.first<y.first;});
            ordered.erase(std::unique(ordered.begin(),ordered.end(),[](const auto& x,const auto& y){return x.second==y.second;}),ordered.end());
            if(a<b) {
                for(const auto& [t,index]:ordered) { (void)t; perimeter.push_back(index); }
            } else {
                for(auto it=ordered.rbegin();it!=ordered.rend();++it) perimeter.push_back(it->second);
            }
        }
        if(perimeter.size()==3) {
            newIndices.insert(newIndices.end(),perimeter.begin(),perimeter.end());
            continue;
        }
        MeshVertex center{};
        for(int c=0;c<3;++c) {
            center.position[c]=(candidate.vertices[v[0]].position[c]+candidate.vertices[v[1]].position[c]+candidate.vertices[v[2]].position[c])/3.0f;
            center.color[c]=(candidate.vertices[v[0]].color[c]+candidate.vertices[v[1]].color[c]+candidate.vertices[v[2]].color[c])/3.0f;
        }
        const auto centerIndex=static_cast<std::uint32_t>(candidate.vertices.size());
        candidate.vertices.push_back(center);
        for(std::size_t i=0;i<perimeter.size();++i) {
            const auto a=perimeter[i],b=perimeter[(i+1)%perimeter.size()];
            if(a==b || a==centerIndex || b==centerIndex) return false;
            newIndices.insert(newIndices.end(),{centerIndex,a,b});
        }
    }
    candidate.indices=std::move(newIndices);
    if(!ValidMesh(candidate)) return false;
    const auto after=EdgeCounts(candidate);
    for(const auto& [edge,count]:after) { (void)edge; if(count>2) return false; }
    output=std::move(candidate);
    return true;
}
std::set<std::pair<PositionKey,PositionKey>> BoundaryEdgePositions(const MeshData& mesh) {
    std::set<std::pair<PositionKey,PositionKey>> result;
    for(const auto& [edge,count]:EdgeCounts(mesh)) if(count==1) {
        auto a=PositionBits(mesh.vertices[static_cast<std::uint32_t>(edge>>32)]);
        auto b=PositionBits(mesh.vertices[static_cast<std::uint32_t>(edge)]);
        if(b<a) std::swap(a,b);
        result.insert({a,b});
    }
    return result;
}
bool SharedBoundarySegmentsMatch(const MeshData& a,const MeshData& b,double tolerance) {
    const auto edgesA=EdgeCounts(a),edgesB=EdgeCounts(b);
    std::uint32_t overlaps=0;
    for(const auto& [edgeA,countA]:edgesA) if(countA==1) {
        const auto a0=static_cast<std::uint32_t>(edgeA>>32),a1=static_cast<std::uint32_t>(edgeA);
        auto ka0=PositionBits(a.vertices[a0]),ka1=PositionBits(a.vertices[a1]);
        if(ka1<ka0) std::swap(ka0,ka1);
        for(const auto& [edgeB,countB]:edgesB) if(countB==1) {
            const auto b0=static_cast<std::uint32_t>(edgeB>>32),b1=static_cast<std::uint32_t>(edgeB);
            if(!CollinearOverlap(a.vertices[a0],a.vertices[a1],b.vertices[b0],b.vertices[b1],tolerance)) continue;
            ++overlaps;
            auto kb0=PositionBits(b.vertices[b0]),kb1=PositionBits(b.vertices[b1]);
            if(kb1<kb0) std::swap(kb0,kb1);
            if(ka0!=kb0 || ka1!=kb1) return false;
        }
    }
    return overlaps>0;
}
} // namespace

LodTransitionResult StitchLodBoundaries(const MeshData& a,const MeshData& b,
                                        MeshData& stitchedA,MeshData& stitchedB,
                                        const LodTransitionOptions& options) {
    LodTransitionResult result;
    if(!std::isfinite(options.positionTolerance) || options.positionTolerance<=0.0 ||
       !std::isfinite(options.colorTolerance) || options.colorTolerance<0.0) {
        result.error=LodTransitionError::invalidOptions; return result;
    }
    if(!ValidMesh(a) || !ValidMesh(b)) { result.error=LodTransitionError::invalidMesh; return result; }
    const auto originalA=a,originalB=b;
    result.tJunctionsBefore=CountTJunctions(originalA,originalB,options.positionTolerance)+
                            CountTJunctions(originalB,originalA,options.positionTolerance);
    MeshData candidateA,candidateB;
    if(!SplitOneSide(originalA,originalB,options.positionTolerance,options.colorTolerance,
                     candidateA,result.insertedVerticesA) ||
       !SplitOneSide(originalB,originalA,options.positionTolerance,options.colorTolerance,
                     candidateB,result.insertedVerticesB)) {
        result.error=LodTransitionError::incompatibleBoundaryAttributes; return result;
    }
    result.tJunctionsAfter=CountTJunctions(candidateA,candidateB,options.positionTolerance)+
                           CountTJunctions(candidateB,candidateA,options.positionTolerance);
    const auto edgesA=BoundaryEdgePositions(candidateA),edgesB=BoundaryEdgePositions(candidateB);
    std::vector<std::pair<PositionKey,PositionKey>> shared;
    std::set_intersection(edgesA.begin(),edgesA.end(),edgesB.begin(),edgesB.end(),
                          std::back_inserter(shared));
    result.sharedBoundaryEdges=static_cast<std::uint32_t>(shared.size());
    if(result.sharedBoundaryEdges==0) { result.error=LodTransitionError::noSharedBoundary; return result; }
    if(result.tJunctionsAfter!=0 ||
       !SharedBoundarySegmentsMatch(candidateA,candidateB,options.positionTolerance)) {
        result.error=LodTransitionError::crackRemains; return result;
    }
    stitchedA=std::move(candidateA);
    stitchedB=std::move(candidateB);
    return result;
}

const char* LodTransitionErrorMessage(LodTransitionError error) noexcept {
    switch(error) {
    case LodTransitionError::none: return "no error";
    case LodTransitionError::invalidOptions: return "invalid LOD transition options";
    case LodTransitionError::invalidMesh: return "invalid input mesh";
    case LodTransitionError::incompatibleBoundaryAttributes: return "shared boundary vertices have incompatible attributes";
    case LodTransitionError::noSharedBoundary: return "meshes have no matching shared boundary";
    case LodTransitionError::crackRemains: return "T-junctions remain after boundary stitching";
    }
    return "unknown LOD transition error";
}

} // namespace black::mesh
