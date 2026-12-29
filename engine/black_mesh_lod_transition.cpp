#include "black_mesh_lod_transition.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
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
bool TriangleHasArea(const MeshVertex& a,const MeshVertex& b,const MeshVertex& c) {
    const double abx=static_cast<double>(b.position[0])-a.position[0];
    const double aby=static_cast<double>(b.position[1])-a.position[1];
    const double abz=static_cast<double>(b.position[2])-a.position[2];
    const double acx=static_cast<double>(c.position[0])-a.position[0];
    const double acy=static_cast<double>(c.position[1])-a.position[1];
    const double acz=static_cast<double>(c.position[2])-a.position[2];
    const double nx=aby*acz-abz*acy;
    const double ny=abz*acx-abx*acz;
    const double nz=abx*acy-aby*acx;
    const double areaSquared=nx*nx+ny*ny+nz*nz;
    return std::isfinite(areaSquared) &&
           areaSquared>std::numeric_limits<double>::min();
}
bool ValidMesh(const MeshData& mesh) {
    if(mesh.vertices.empty() || mesh.indices.empty() || mesh.indices.size()%3 ||
       !ValidateMeshAttributeStreams(mesh)) return false;
    for(const auto& v:mesh.vertices) for(int c=0;c<3;++c)
        if(!std::isfinite(v.position[c]) || !std::isfinite(v.color[c])) return false;
    for(std::size_t tri=0;tri<mesh.indices.size();tri+=3) {
        const auto a=mesh.indices[tri];
        const auto b=mesh.indices[tri+1];
        const auto c=mesh.indices[tri+2];
        if(a>=mesh.vertices.size() || b>=mesh.vertices.size() ||
           c>=mesh.vertices.size() || a==b || b==c || c==a ||
           !TriangleHasArea(mesh.vertices[a],mesh.vertices[b],mesh.vertices[c]))
            return false;
    }
    return true;
}

bool CompatibleAttributeLayout(const MeshData& a,const MeshData& b) {
    return a.normals.empty()==b.normals.empty() &&
           a.tangents.empty()==b.tangents.empty() &&
           a.texcoords0.empty()==b.texcoords0.empty() &&
           a.jointIndices.empty()==b.jointIndices.empty() &&
           a.jointWeights.empty()==b.jointWeights.empty() &&
           a.jointIndices1.empty()==b.jointIndices1.empty() &&
           a.jointWeights1.empty()==b.jointWeights1.empty() &&
           a.jointInverseTransposeNormals==b.jointInverseTransposeNormals &&
           a.dualQuaternionSkinning==b.dualQuaternionSkinning;
}

template<std::size_t N>
bool AttributesNear(const std::array<float,N>& a,const std::array<float,N>& b,
                    double tolerance) {
    for(std::size_t i=0;i<N;++i)
        if(std::abs(static_cast<double>(a[i])-b[i])>tolerance) return false;
    return true;
}

template<std::size_t N>
std::array<float,N> AverageAttribute(const std::array<float,N>& a,
                                     const std::array<float,N>& b) {
    std::array<float,N> result{};
    for(std::size_t i=0;i<N;++i)
        result[i]=static_cast<float>(
            (static_cast<double>(a[i])+static_cast<double>(b[i]))*0.5);
    return result;
}

void Normalize3(std::array<float,3>& value) {
    const double length=std::sqrt(
        static_cast<double>(value[0])*value[0]+
        static_cast<double>(value[1])*value[1]+
        static_cast<double>(value[2])*value[2]);
    if(length>1.0e-20 && std::isfinite(length))
        for(int c=0;c<3;++c) value[c]=static_cast<float>(value[c]/length);
}

void NormalizeTangent(MeshTangent& value) {
    std::array<float,3> xyz{value[0],value[1],value[2]};
    Normalize3(xyz);
    for(int c=0;c<3;++c) value[c]=xyz[c];
}

struct SkinSample {
    MeshJointIndices joints{},joints1{};
    MeshJointWeights weights{},weights1{};
    bool extended=false;
};

SkinSample SkinAt(const MeshData& mesh,std::size_t index) {
    SkinSample sample;
    sample.joints=mesh.jointIndices[index];
    sample.weights=mesh.jointWeights[index];
    sample.extended=!mesh.jointIndices1.empty();
    if(sample.extended) {
        sample.joints1=mesh.jointIndices1[index];
        sample.weights1=mesh.jointWeights1[index];
    }
    return sample;
}

void StoreSkinSample(MeshData& mesh,std::size_t index,const SkinSample& sample) {
    mesh.jointIndices[index]=sample.joints;
    mesh.jointWeights[index]=sample.weights;
    if(sample.extended) {
        mesh.jointIndices1[index]=sample.joints1;
        mesh.jointWeights1[index]=sample.weights1;
    }
}

void AppendSkinSample(MeshData& mesh,const SkinSample& sample) {
    mesh.jointIndices.push_back(sample.joints);
    mesh.jointWeights.push_back(sample.weights);
    if(sample.extended) {
        mesh.jointIndices1.push_back(sample.joints1);
        mesh.jointWeights1.push_back(sample.weights1);
    }
}

void AddSkinSample(std::map<std::uint16_t,double>& accumulated,
                   const SkinSample& sample,double scale) {
    for(int i=0;i<4;++i)
        if(sample.weights[i]>0.0f) accumulated[sample.joints[i]]+=scale*sample.weights[i];
    if(sample.extended)
        for(int i=0;i<4;++i)
            if(sample.weights1[i]>0.0f) accumulated[sample.joints1[i]]+=scale*sample.weights1[i];
}

SkinSample FinalizeSkinSample(const std::map<std::uint16_t,double>& accumulated,bool extended) {
    std::vector<std::pair<std::uint16_t,double>> influences(
        accumulated.begin(),accumulated.end());
    std::sort(influences.begin(),influences.end(),[](const auto& a,const auto& b) {
        if(a.second!=b.second) return a.second>b.second;
        return a.first<b.first;
    });
    SkinSample result;result.extended=extended;
    const auto count=(std::min<std::size_t>)(extended?8:4,influences.size());
    double sum=0.0;
    for(std::size_t i=0;i<count;++i) sum+=influences[i].second;
    if(sum<=0.0 || !std::isfinite(sum)) {
        result.joints[0]=0;
        result.weights[0]=1.0f;
        return result;
    }
    for(std::size_t i=0;i<count;++i) {
        if(i<4) {
            result.joints[i]=influences[i].first;
            result.weights[i]=static_cast<float>(influences[i].second/sum);
        } else {
            result.joints1[i-4]=influences[i].first;
            result.weights1[i-4]=static_cast<float>(influences[i].second/sum);
        }
    }
    return result;
}

SkinSample BlendSkinSamples(const SkinSample& a,const SkinSample& b,double t) {
    std::map<std::uint16_t,double> accumulated;
    AddSkinSample(accumulated,a,1.0-t);
    AddSkinSample(accumulated,b,t);
    return FinalizeSkinSample(accumulated,a.extended);
}

bool SkinSamplesNear(const SkinSample& a,const SkinSample& b,double tolerance) {
    if(a.extended!=b.extended) return false;
    std::map<std::uint16_t,double> delta;
    AddSkinSample(delta,a,1.0);
    AddSkinSample(delta,b,-1.0);
    for(const auto& [joint,value]:delta) {
        (void)joint;
        if(std::abs(value)>tolerance) return false;
    }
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
double PositionDistance(const MeshVertex& a,const MeshVertex& b) {
    double distance2=0.0;
    for(int c=0;c<3;++c) {
        const double delta=static_cast<double>(a.position[c])-b.position[c];
        distance2+=delta*delta;
    }
    return std::sqrt(distance2);
}
bool PositionsNear(const MeshVertex& a,const MeshVertex& b,double tolerance) {
    return PositionDistance(a,b)<=tolerance;
}
std::vector<std::vector<std::uint32_t>> BoundaryAdjacency(const MeshData& mesh) {
    std::vector<std::vector<std::uint32_t>> adjacency(mesh.vertices.size());
    for(const auto& [edge,count]:EdgeCounts(mesh)) if(count==1) {
        const auto a=static_cast<std::uint32_t>(edge>>32);
        const auto b=static_cast<std::uint32_t>(edge);
        adjacency[a].push_back(b);
        adjacency[b].push_back(a);
    }
    for(auto& neighbors:adjacency)
        std::sort(neighbors.begin(),neighbors.end());
    return adjacency;
}

bool ValidTransitionTopology(const MeshData& mesh) {
    // An edge owned by three or more triangles is unambiguously non-manifold
    // and cannot participate in a deterministic two-surface seam repair.
    // Do not reject the whole mesh merely because its boundary graph branches:
    // recursive patch meshes can legitimately contain such vertices away from
    // the seam being repaired. The curved-path walker itself refuses to cross
    // a branching boundary vertex.
    const auto edgeCounts=EdgeCounts(mesh);
    for(const auto& [edge,count]:edgeCounts) {
        (void)edge;
        if(count>2u) return false;
    }
    return true;
}

bool CanonicalizeNearBoundaryPairs(
    MeshData& a,MeshData& b,double positionTolerance,double colorTolerance,
    double normalTolerance,double tangentTolerance,double texcoordTolerance,
    double skinWeightTolerance) {
    const auto boundaryA=BoundaryVertices(a);
    const auto boundaryB=BoundaryVertices(b);
    std::vector<std::int32_t> matchA(a.vertices.size(),-1);
    std::vector<std::int32_t> matchB(b.vertices.size(),-1);

    for(const auto ia:boundaryA) {
        std::int32_t found=-1;
        bool ambiguous=false;
        for(const auto ib:boundaryB) {
            if(!PositionsNear(a.vertices[ia],b.vertices[ib],positionTolerance)) continue;
            if(found!=-1) { ambiguous=true; break; }
            found=static_cast<std::int32_t>(ib);
        }
        if(!ambiguous) matchA[ia]=found;
    }
    for(const auto ib:boundaryB) {
        std::int32_t found=-1;
        bool ambiguous=false;
        for(const auto ia:boundaryA) {
            if(!PositionsNear(a.vertices[ia],b.vertices[ib],positionTolerance)) continue;
            if(found!=-1) { ambiguous=true; break; }
            found=static_cast<std::int32_t>(ia);
        }
        if(!ambiguous) matchB[ib]=found;
    }

    for(const auto ia:boundaryA) {
        const auto ibSigned=matchA[ia];
        if(ibSigned<0) continue;
        const auto ib=static_cast<std::uint32_t>(ibSigned);
        if(matchB[ib]!=static_cast<std::int32_t>(ia)) continue;

        for(int c=0;c<3;++c)
            if(std::abs(static_cast<double>(a.vertices[ia].color[c])-
                        b.vertices[ib].color[c])>colorTolerance)
                return false;
        if(!a.normals.empty() &&
           !AttributesNear(a.normals[ia],b.normals[ib],normalTolerance))
            return false;
        if(!a.tangents.empty()) {
            if(!AttributesNear(a.tangents[ia],b.tangents[ib],tangentTolerance) ||
               ((a.tangents[ia][3]>=0.0f)!=(b.tangents[ib][3]>=0.0f)))
                return false;
        }
        if(!a.texcoords0.empty() &&
           !AttributesNear(a.texcoords0[ia],b.texcoords0[ib],texcoordTolerance))
            return false;
        if(!a.jointIndices.empty() &&
           !SkinSamplesNear(SkinAt(a,ia),SkinAt(b,ib),skinWeightTolerance))
            return false;

        MeshVertex canonical=a.vertices[ia];
        for(int c=0;c<3;++c) {
            canonical.position[c]=static_cast<float>(
                (static_cast<double>(a.vertices[ia].position[c])+
                 static_cast<double>(b.vertices[ib].position[c]))*0.5);
            canonical.color[c]=static_cast<float>(
                (static_cast<double>(a.vertices[ia].color[c])+
                 static_cast<double>(b.vertices[ib].color[c]))*0.5);
        }
        a.vertices[ia]=canonical;
        b.vertices[ib]=canonical;
        if(!a.normals.empty()) {
            auto normal=AverageAttribute(a.normals[ia],b.normals[ib]);
            Normalize3(normal);
            a.normals[ia]=normal; b.normals[ib]=normal;
        }
        if(!a.tangents.empty()) {
            auto tangent=AverageAttribute(a.tangents[ia],b.tangents[ib]);
            NormalizeTangent(tangent);
            a.tangents[ia]=tangent; b.tangents[ib]=tangent;
        }
        if(!a.texcoords0.empty()) {
            const auto uv=AverageAttribute(a.texcoords0[ia],b.texcoords0[ib]);
            a.texcoords0[ia]=uv; b.texcoords0[ib]=uv;
        }
        if(!a.jointIndices.empty()) {
            const auto sample=BlendSkinSamples(SkinAt(a,ia),SkinAt(b,ib),0.5);
            StoreSkinSample(a,ia,sample);
            StoreSkinSample(b,ib,sample);
        }
    }
    return true;
}
// Finds a deterministic short boundary polyline in 'mesh' from the position
// of coarseA to coarseB. A direct matching edge means no morph is needed.
// Branching/non-manifold boundary vertices are deliberately rejected.
bool FindBoundedBoundaryPath(
    const MeshData& mesh,
    const std::vector<std::vector<std::uint32_t>>& adjacency,
    const MeshVertex& coarseA,
    const MeshVertex& coarseB,
    double tolerance,
    double maxStretch,
    std::vector<std::pair<double,std::uint32_t>>& interior) {
    interior.clear();
    const double chord=PositionDistance(coarseA,coarseB);
    if(chord<=tolerance) return false;
    const double maxLength=chord*maxStretch+tolerance;
    double bestLength=std::numeric_limits<double>::infinity();
    std::vector<std::uint32_t> bestPath;
    bool directMatch=false;

    for(std::uint32_t start=0;start<mesh.vertices.size();++start) {
        if(!PositionsNear(mesh.vertices[start],coarseA,tolerance) ||
           adjacency[start].empty() || adjacency[start].size()>2) continue;
        for(const std::uint32_t first:adjacency[start]) {
            if(PositionsNear(mesh.vertices[first],coarseB,tolerance)) {
                directMatch=true;
                continue;
            }
            std::vector<std::uint8_t> visited(mesh.vertices.size(),0u);
            std::vector<std::uint32_t> path{start,first};
            visited[start]=visited[first]=1u;
            std::uint32_t previous=start,current=first;
            double length=PositionDistance(mesh.vertices[start],mesh.vertices[first]);
            if(length>maxLength) continue;

            for(std::size_t steps=0;steps<mesh.vertices.size();++steps) {
                if(PositionsNear(mesh.vertices[current],coarseB,tolerance)) {
                    if(path.size()>2 &&
                       (length<bestLength-tolerance ||
                        (std::abs(length-bestLength)<=tolerance &&
                         (bestPath.empty() || path<bestPath)))) {
                        bestLength=length;
                        bestPath=path;
                    }
                    break;
                }
                const auto& neighbors=adjacency[current];
                if(neighbors.empty() || neighbors.size()>2) break;
                std::uint32_t next=UINT32_MAX;
                for(const std::uint32_t candidate:neighbors) {
                    if(candidate!=previous) {
                        next=candidate;
                        break;
                    }
                }
                if(next==UINT32_MAX || next==start || visited[next]) break;
                const double segment=
                    PositionDistance(mesh.vertices[current],mesh.vertices[next]);
                if(!std::isfinite(segment) || length+segment>maxLength) break;
                length+=segment;
                previous=current;
                current=next;
                visited[current]=1u;
                path.push_back(current);
            }
        }
    }

    if(directMatch || bestPath.size()<3 || !std::isfinite(bestLength) ||
       bestLength>maxLength) return false;

    double cumulative=0.0;
    for(std::size_t i=1;i+1<bestPath.size();++i) {
        cumulative+=PositionDistance(
            mesh.vertices[bestPath[i-1]],mesh.vertices[bestPath[i]]);
        interior.push_back({cumulative/bestLength,bestPath[i]});
    }
    return !interior.empty();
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
                  double colorTolerance,double normalTolerance,double tangentTolerance,
                  double texcoordTolerance,double skinWeightTolerance,
                  double maxBoundaryPathStretch,
                  MeshData& output,std::uint32_t& inserted) {
    MeshData candidate=target;
    const auto targetEdges=EdgeCounts(target);
    const auto otherBoundary=BoundaryVertices(other);
    const auto otherBoundaryAdjacency=BoundaryAdjacency(other);
    std::map<EdgeKey,std::vector<std::pair<double,std::uint32_t>>> splits;
    std::map<PositionKey,std::uint32_t> existing;
    for(std::uint32_t i=0;i<candidate.vertices.size();++i)
        existing.emplace(PositionBits(candidate.vertices[i]),i);

    const auto addSplit=[&](EdgeKey edge,std::uint32_t a,std::uint32_t b,
                            double t,std::uint32_t otherIndex)->bool {
        const MeshVertex& point=other.vertices[otherIndex];
        const auto key=PositionBits(point);
        std::uint32_t localIndex=0;
        const auto found=existing.find(key);
        if(found!=existing.end()) {
            localIndex=found->second;
            for(int c=0;c<3;++c)
                if(std::abs(candidate.vertices[localIndex].color[c]-point.color[c])>
                   colorTolerance) return false;
            if(!candidate.normals.empty() &&
               !AttributesNear(candidate.normals[localIndex],other.normals[otherIndex],
                               normalTolerance)) return false;
            if(!candidate.tangents.empty() &&
               (!AttributesNear(candidate.tangents[localIndex],other.tangents[otherIndex],
                                tangentTolerance) ||
                ((candidate.tangents[localIndex][3]>=0.0f)!=
                 (other.tangents[otherIndex][3]>=0.0f)))) return false;
            if(!candidate.texcoords0.empty() &&
               !AttributesNear(candidate.texcoords0[localIndex],other.texcoords0[otherIndex],
                               texcoordTolerance)) return false;
            if(!candidate.jointIndices.empty() &&
               !SkinSamplesNear(SkinAt(candidate,localIndex),SkinAt(other,otherIndex),
                                skinWeightTolerance)) return false;
        } else {
            MeshVertex insertedVertex{};
            for(int c=0;c<3;++c) {
                insertedVertex.position[c]=point.position[c];
                const double interpolated=
                    (1.0-t)*target.vertices[a].color[c]+t*target.vertices[b].color[c];
                if(std::abs(interpolated-point.color[c])>colorTolerance) return false;
                insertedVertex.color[c]=point.color[c];
            }

            MeshNormal normal{};
            if(!candidate.normals.empty()) {
                for(int c=0;c<3;++c)
                    normal[c]=static_cast<float>(
                        (1.0-t)*target.normals[a][c]+t*target.normals[b][c]);
                Normalize3(normal);
                if(!AttributesNear(normal,other.normals[otherIndex],normalTolerance))
                    return false;
            }

            MeshTangent tangent{};
            if(!candidate.tangents.empty()) {
                if((target.tangents[a][3]>=0.0f)!=(target.tangents[b][3]>=0.0f))
                    return false;
                for(int c=0;c<4;++c)
                    tangent[c]=static_cast<float>(
                        (1.0-t)*target.tangents[a][c]+t*target.tangents[b][c]);
                NormalizeTangent(tangent);
                if(!AttributesNear(tangent,other.tangents[otherIndex],tangentTolerance) ||
                   ((tangent[3]>=0.0f)!=(other.tangents[otherIndex][3]>=0.0f)))
                    return false;
            }

            MeshTexcoord uv{};
            if(!candidate.texcoords0.empty()) {
                for(int c=0;c<2;++c)
                    uv[c]=static_cast<float>(
                        (1.0-t)*target.texcoords0[a][c]+t*target.texcoords0[b][c]);
                if(!AttributesNear(uv,other.texcoords0[otherIndex],texcoordTolerance))
                    return false;
            }

            if(!candidate.jointIndices.empty()) {
                const auto interpolated=BlendSkinSamples(SkinAt(target,a),SkinAt(target,b),t);
                if(!SkinSamplesNear(interpolated,SkinAt(other,otherIndex),skinWeightTolerance))
                    return false;
            }

            localIndex=static_cast<std::uint32_t>(candidate.vertices.size());
            candidate.vertices.push_back(insertedVertex);
            if(!candidate.normals.empty())
                candidate.normals.push_back(other.normals[otherIndex]);
            if(!candidate.tangents.empty())
                candidate.tangents.push_back(other.tangents[otherIndex]);
            if(!candidate.texcoords0.empty())
                candidate.texcoords0.push_back(other.texcoords0[otherIndex]);
            if(!candidate.jointIndices.empty())
                AppendSkinSample(candidate,SkinAt(other,otherIndex));
            existing.emplace(key,localIndex);
            ++inserted;
        }
        splits[edge].push_back({t,localIndex});
        return true;
    };

    for(const auto& [edge,count]:targetEdges) if(count==1) {
        const auto a=static_cast<std::uint32_t>(edge>>32);
        const auto b=static_cast<std::uint32_t>(edge);
        for(auto otherIndex:otherBoundary) {
            const auto& point=other.vertices[otherIndex];
            double t=0.0;
            if(!PointOnSegment(point,target.vertices[a],target.vertices[b],
                               positionTolerance,t)) continue;
            if(!addSplit(edge,a,b,t,otherIndex)) return false;
        }

        // If the fine side connects the same endpoints through a short
        // piecewise boundary path, adopt those intermediate points even when
        // they leave the coarse chord. This is the bounded curved/non-planar
        // morph; exact edge equality is still required after retriangulation.
        std::vector<std::pair<double,std::uint32_t>> pathInterior;
        if(FindBoundedBoundaryPath(
               other,otherBoundaryAdjacency,target.vertices[a],target.vertices[b],
               positionTolerance,maxBoundaryPathStretch,pathInterior)) {
            for(const auto& [pathT,otherIndex]:pathInterior)
                if(!addSplit(edge,a,b,pathT,otherIndex)) return false;
        }
    }

    // No split was requested, so candidate is still the exact target copy.
    if(splits.empty()) { output=std::move(candidate); return true; }
    std::vector<std::uint32_t> newIndices;
    std::vector<std::uint32_t> newMaterialIds;
    newIndices.reserve(target.indices.size()+splits.size()*6);
    if(!target.triangleMaterialIds.empty())
        newMaterialIds.reserve(target.triangleMaterialIds.size()+splits.size()*2);
    for(std::size_t tri=0;tri<target.indices.size();tri+=3) {
        const std::size_t sourceFace=tri/3;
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
            if(!target.triangleMaterialIds.empty())
                newMaterialIds.push_back(target.triangleMaterialIds[sourceFace]);
            continue;
        }
        MeshVertex center{};
        for(int c=0;c<3;++c) {
            center.position[c]=(candidate.vertices[v[0]].position[c]+candidate.vertices[v[1]].position[c]+candidate.vertices[v[2]].position[c])/3.0f;
            center.color[c]=(candidate.vertices[v[0]].color[c]+candidate.vertices[v[1]].color[c]+candidate.vertices[v[2]].color[c])/3.0f;
        }
        const auto centerIndex=static_cast<std::uint32_t>(candidate.vertices.size());
        candidate.vertices.push_back(center);
        if(!candidate.normals.empty()) {
            MeshNormal normal{};
            for(int c=0;c<3;++c)
                normal[c]=(candidate.normals[v[0]][c]+candidate.normals[v[1]][c]+
                           candidate.normals[v[2]][c])/3.0f;
            Normalize3(normal);
            candidate.normals.push_back(normal);
        }
        if(!candidate.tangents.empty()) {
            MeshTangent tangent{};
            const bool sameHandedness=
                ((candidate.tangents[v[0]][3]>=0.0f)==
                 (candidate.tangents[v[1]][3]>=0.0f)) &&
                ((candidate.tangents[v[0]][3]>=0.0f)==
                 (candidate.tangents[v[2]][3]>=0.0f));
            if(!sameHandedness) return false;
            for(int c=0;c<4;++c)
                tangent[c]=(candidate.tangents[v[0]][c]+candidate.tangents[v[1]][c]+
                            candidate.tangents[v[2]][c])/3.0f;
            NormalizeTangent(tangent);
            candidate.tangents.push_back(tangent);
        }
        if(!candidate.texcoords0.empty()) {
            MeshTexcoord uv{};
            for(int c=0;c<2;++c)
                uv[c]=(candidate.texcoords0[v[0]][c]+candidate.texcoords0[v[1]][c]+
                       candidate.texcoords0[v[2]][c])/3.0f;
            candidate.texcoords0.push_back(uv);
        }
        if(!candidate.jointIndices.empty()) {
            std::map<std::uint16_t,double> accumulated;
            AddSkinSample(accumulated,SkinAt(candidate,v[0]),1.0/3.0);
            AddSkinSample(accumulated,SkinAt(candidate,v[1]),1.0/3.0);
            AddSkinSample(accumulated,SkinAt(candidate,v[2]),1.0/3.0);
            AppendSkinSample(candidate,FinalizeSkinSample(accumulated,!candidate.jointIndices1.empty()));
        }
        for(std::size_t i=0;i<perimeter.size();++i) {
            const auto a=perimeter[i],b=perimeter[(i+1)%perimeter.size()];
            if(a==b || a==centerIndex || b==centerIndex) return false;
            newIndices.insert(newIndices.end(),{centerIndex,a,b});
            if(!target.triangleMaterialIds.empty())
                newMaterialIds.push_back(target.triangleMaterialIds[sourceFace]);
        }
    }
    candidate.indices=std::move(newIndices);
    if(!target.triangleMaterialIds.empty())
        candidate.triangleMaterialIds=std::move(newMaterialIds);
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
       !std::isfinite(options.colorTolerance) || options.colorTolerance<0.0 ||
       !std::isfinite(options.normalTolerance) || options.normalTolerance<0.0 ||
       !std::isfinite(options.tangentTolerance) || options.tangentTolerance<0.0 ||
       !std::isfinite(options.texcoordTolerance) || options.texcoordTolerance<0.0 ||
       !std::isfinite(options.skinWeightTolerance) || options.skinWeightTolerance<0.0 ||
       !std::isfinite(options.maxBoundaryPathStretch) ||
       options.maxBoundaryPathStretch<1.0) {
        result.error=LodTransitionError::invalidOptions; return result;
    }
    if(!ValidMesh(a) || !ValidMesh(b) ||
       !ValidTransitionTopology(a) || !ValidTransitionTopology(b)) {
        result.error=LodTransitionError::invalidMesh; return result;
    }
    if(!CompatibleAttributeLayout(a,b)) {
        if(std::getenv("BLACK_MESH_TRACE_TRANSITION"))
            std::cerr<<"LOD_TRANSITION_ATTR_FAIL layout"
                     <<" A(v="<<a.vertices.size()<<",n="<<a.normals.size()
                     <<",t="<<a.tangents.size()<<",uv="<<a.texcoords0.size()
                     <<",m="<<a.triangleMaterialIds.size()<<")"
                     <<" B(v="<<b.vertices.size()<<",n="<<b.normals.size()
                     <<",t="<<b.tangents.size()<<",uv="<<b.texcoords0.size()
                     <<",m="<<b.triangleMaterialIds.size()<<")\n";
        result.error=LodTransitionError::incompatibleBoundaryAttributes; return result;
    }
    // Inputs stay read-only until both candidate meshes are fully verified.
    // Count directly from them, even when a caller aliases input and output.
    result.tJunctionsBefore=CountTJunctions(a,b,options.positionTolerance)+
                            CountTJunctions(b,a,options.positionTolerance);
    MeshData normalizedA=a,normalizedB=b;
    if(!CanonicalizeNearBoundaryPairs(
           normalizedA,normalizedB,options.positionTolerance,options.colorTolerance,
           options.normalTolerance,options.tangentTolerance,options.texcoordTolerance,
           options.skinWeightTolerance)) {
        if(std::getenv("BLACK_MESH_TRACE_TRANSITION"))
            std::cerr<<"LOD_TRANSITION_ATTR_FAIL canonicalize\n";
        result.error=LodTransitionError::incompatibleBoundaryAttributes; return result;
    }
    MeshData candidateA,candidateB;
    if(!SplitOneSide(normalizedA,normalizedB,options.positionTolerance,options.colorTolerance,
                     options.normalTolerance,options.tangentTolerance,options.texcoordTolerance,
                     options.skinWeightTolerance,options.maxBoundaryPathStretch,
                     candidateA,result.insertedVerticesA)) {
        if(std::getenv("BLACK_MESH_TRACE_TRANSITION"))
            std::cerr<<"LOD_TRANSITION_ATTR_FAIL splitA\n";
        result.error=LodTransitionError::incompatibleBoundaryAttributes; return result;
    }
    if(!SplitOneSide(normalizedB,normalizedA,options.positionTolerance,options.colorTolerance,
                     options.normalTolerance,options.tangentTolerance,options.texcoordTolerance,
                     options.skinWeightTolerance,options.maxBoundaryPathStretch,
                     candidateB,result.insertedVerticesB)) {
        if(std::getenv("BLACK_MESH_TRACE_TRANSITION"))
            std::cerr<<"LOD_TRANSITION_ATTR_FAIL splitB\n";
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
