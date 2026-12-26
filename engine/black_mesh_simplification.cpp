#include "black_mesh_simplification.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <map>
#include <set>
#include <utility>
#include <vector>

namespace black::mesh {
namespace {

struct Quadric {
    // Symmetric 4x4 matrix: xx,xy,xz,xw,yy,yz,yw,zz,zw,ww.
    std::array<double,10> q{};

    void AddPlane(double a,double b,double c,double d,double weight) noexcept {
        q[0]+=a*a*weight; q[1]+=a*b*weight; q[2]+=a*c*weight; q[3]+=a*d*weight;
        q[4]+=b*b*weight; q[5]+=b*c*weight; q[6]+=b*d*weight;
        q[7]+=c*c*weight; q[8]+=c*d*weight; q[9]+=d*d*weight;
    }

    Quadric& operator+=(const Quadric& other) noexcept {
        for(std::size_t i=0;i<q.size();++i) q[i]+=other.q[i];
        return *this;
    }

    double Evaluate(const float p[3]) const noexcept {
        const double x=p[0],y=p[1],z=p[2];
        return q[0]*x*x+2.0*q[1]*x*y+2.0*q[2]*x*z+2.0*q[3]*x+
               q[4]*y*y+2.0*q[5]*y*z+2.0*q[6]*y+
               q[7]*z*z+2.0*q[8]*z+q[9];
    }
};

struct EdgeInfo {
    std::uint32_t count=0;
    std::uint32_t opposite[2]{};
};

struct Candidate {
    std::uint64_t key=0;
    std::uint32_t keep=0;
    std::uint32_t remove=0;
    double cost=0.0;
};

using FaceKey=std::array<std::uint32_t,3>;

std::uint64_t EdgeKey(std::uint32_t a,std::uint32_t b) noexcept {
    if(a>b) std::swap(a,b);
    return (static_cast<std::uint64_t>(a)<<32)|b;
}

FaceKey MakeFaceKey(std::uint32_t a,std::uint32_t b,std::uint32_t c) {
    FaceKey key={a,b,c};
    std::sort(key.begin(),key.end());
    return key;
}

bool FiniteVertex(const MeshVertex& v) noexcept {
    for(int i=0;i<3;++i)
        if(!std::isfinite(v.position[i]) || !std::isfinite(v.color[i])) return false;
    return true;
}

void Cross(const float a[3],const float b[3],const float c[3],double out[3]) noexcept {
    const double abx=static_cast<double>(b[0])-a[0];
    const double aby=static_cast<double>(b[1])-a[1];
    const double abz=static_cast<double>(b[2])-a[2];
    const double acx=static_cast<double>(c[0])-a[0];
    const double acy=static_cast<double>(c[1])-a[1];
    const double acz=static_cast<double>(c[2])-a[2];
    out[0]=aby*acz-abz*acy;
    out[1]=abz*acx-abx*acz;
    out[2]=abx*acy-aby*acx;
}

double Length3(const float a[3],const float b[3]) noexcept {
    const double x=static_cast<double>(a[0])-b[0];
    const double y=static_cast<double>(a[1])-b[1];
    const double z=static_cast<double>(a[2])-b[2];
    return std::sqrt(x*x+y*y+z*z);
}

void BlendDirection3(std::array<float,3>& kept,const std::array<float,3>& removed) noexcept {
    const double x=static_cast<double>(kept[0])+removed[0];
    const double y=static_cast<double>(kept[1])+removed[1];
    const double z=static_cast<double>(kept[2])+removed[2];
    const double length=std::sqrt(x*x+y*y+z*z);
    if(std::isfinite(length) && length>1.0e-20) {
        kept[0]=static_cast<float>(x/length);
        kept[1]=static_cast<float>(y/length);
        kept[2]=static_cast<float>(z/length);
    }
}

void BlendSkinning(MeshJointIndices& keptJoints,MeshJointWeights& keptWeights,
                  const MeshJointIndices& removedJoints,
                  const MeshJointWeights& removedWeights,
                  MeshJointIndices* keptJoints1=nullptr,MeshJointWeights* keptWeights1=nullptr,
                  const MeshJointIndices* removedJoints1=nullptr,
                  const MeshJointWeights* removedWeights1=nullptr) {
    const bool extended=keptJoints1 && keptWeights1 && removedJoints1 && removedWeights1;
    std::map<std::uint16_t,double> accumulated;
    for(int i=0;i<4;++i) {
        if(keptWeights[i]>0.0f) accumulated[keptJoints[i]]+=0.5*keptWeights[i];
        if(removedWeights[i]>0.0f) accumulated[removedJoints[i]]+=0.5*removedWeights[i];
    }
    if(extended) {
        for(int i=0;i<4;++i) {
            if((*keptWeights1)[i]>0.0f) accumulated[(*keptJoints1)[i]]+=0.5*(*keptWeights1)[i];
            if((*removedWeights1)[i]>0.0f) accumulated[(*removedJoints1)[i]]+=0.5*(*removedWeights1)[i];
        }
    }
    std::vector<std::pair<std::uint16_t,double>> influences(
        accumulated.begin(),accumulated.end());
    std::sort(influences.begin(),influences.end(),[](const auto& a,const auto& b) {
        if(a.second!=b.second) return a.second>b.second;
        return a.first<b.first;
    });
    keptJoints={0,0,0,0};
    keptWeights={0.0f,0.0f,0.0f,0.0f};
    if(extended) {
        *keptJoints1={0,0,0,0};
        *keptWeights1={0.0f,0.0f,0.0f,0.0f};
    }
    const auto count=(std::min<std::size_t>)(extended?8:4,influences.size());
    double sum=0.0;
    for(std::size_t i=0;i<count;++i) sum+=influences[i].second;
    if(sum<=0.0 || !std::isfinite(sum)) {
        keptJoints[0]=0;
        keptWeights[0]=1.0f;
        return;
    }
    for(std::size_t i=0;i<count;++i) {
        if(i<4) {
            keptJoints[i]=influences[i].first;
            keptWeights[i]=static_cast<float>(influences[i].second/sum);
        } else {
            (*keptJoints1)[i-4]=influences[i].first;
            (*keptWeights1)[i-4]=static_cast<float>(influences[i].second/sum);
        }
    }
}

void BlendTangent(MeshTangent& kept,const MeshTangent& removed) noexcept {
    const double x=static_cast<double>(kept[0])+removed[0];
    const double y=static_cast<double>(kept[1])+removed[1];
    const double z=static_cast<double>(kept[2])+removed[2];
    const double length=std::sqrt(x*x+y*y+z*z);
    if(std::isfinite(length) && length>1.0e-20) {
        kept[0]=static_cast<float>(x/length);
        kept[1]=static_cast<float>(y/length);
        kept[2]=static_cast<float>(z/length);
    }
    const bool sameHandedness=(kept[3]>=0.0f)==(removed[3]>=0.0f);
    if(sameHandedness) kept[3]=(kept[3]+removed[3])*0.5f;
}

bool FacePlane(const MeshData& mesh,std::uint32_t ia,std::uint32_t ib,std::uint32_t ic,
               double plane[4],double& area) noexcept {
    const auto& a=mesh.vertices[ia];
    const auto& b=mesh.vertices[ib];
    const auto& c=mesh.vertices[ic];
    double n[3]{};
    Cross(a.position,b.position,c.position,n);
    const double length=std::sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);
    if(!std::isfinite(length) || length<=std::numeric_limits<double>::min()) return false;
    plane[0]=n[0]/length; plane[1]=n[1]/length; plane[2]=n[2]/length;
    plane[3]=-(plane[0]*a.position[0]+plane[1]*a.position[1]+plane[2]*a.position[2]);
    area=length*0.5;
    return std::isfinite(plane[3]) && std::isfinite(area);
}

bool PassesLinkCondition(std::uint32_t keep,std::uint32_t remove,
                         const EdgeInfo& edge,
                         const std::vector<std::set<std::uint32_t>>& neighbors) {
    std::uint32_t commonCount=0;
    bool foundOpposite0=false;
    bool foundOpposite1=false;
    const auto& a=neighbors[keep];
    const auto& b=neighbors[remove];
    auto i=a.begin(),j=b.begin();
    while(i!=a.end() && j!=b.end()) {
        if(*i<*j) ++i;
        else if(*j<*i) ++j;
        else {
            const auto common=*i;
            if(common!=keep && common!=remove) {
                ++commonCount;
                foundOpposite0 = foundOpposite0 || common==edge.opposite[0];
                foundOpposite1 = foundOpposite1 || common==edge.opposite[1];
                if(commonCount>2) return false;
            }
            ++i; ++j;
        }
    }
    return commonCount==2 && foundOpposite0 && foundOpposite1;
}

bool PassesFlipCheck(const MeshData& mesh,std::uint32_t keep,std::uint32_t remove,
                     const std::vector<std::vector<std::size_t>>& incidentFaces) {
    for(const auto i:incidentFaces[remove]) {
        const auto ia=mesh.indices[i],ib=mesh.indices[i+1],ic=mesh.indices[i+2];
        if(ia==keep || ib==keep || ic==keep) continue;
        const auto na=ia==remove?keep:ia;
        const auto nb=ib==remove?keep:ib;
        const auto nc=ic==remove?keep:ic;
        double oldN[3]{},newN[3]{};
        Cross(mesh.vertices[ia].position,mesh.vertices[ib].position,mesh.vertices[ic].position,oldN);
        Cross(mesh.vertices[na].position,mesh.vertices[nb].position,mesh.vertices[nc].position,newN);
        const double oldSq=oldN[0]*oldN[0]+oldN[1]*oldN[1]+oldN[2]*oldN[2];
        const double newSq=newN[0]*newN[0]+newN[1]*newN[1]+newN[2]*newN[2];
        const double dot=oldN[0]*newN[0]+oldN[1]*newN[1]+oldN[2]*newN[2];
        if(!std::isfinite(newSq) || newSq<=std::numeric_limits<double>::min() ||
           !std::isfinite(dot) || dot<=0.0 || oldSq<=std::numeric_limits<double>::min())
            return false;
    }
    return true;
}

bool PreservesMaterialBoundary(
    std::uint32_t keep,std::uint32_t remove,
    const std::vector<std::vector<std::size_t>>& incidentFaces,
    const std::vector<std::uint32_t>& materialIds) {
    if(materialIds.empty()) return true;
    const auto uniformMaterial=[&](std::uint32_t vertex,std::uint32_t& material) {
        const auto& faces=incidentFaces[vertex];
        if(faces.empty()) return false;
        material=materialIds[faces.front()/3u];
        for(const auto faceOffset:faces)
            if(materialIds[faceOffset/3u]!=material) return false;
        return true;
    };
    std::uint32_t keepMaterial=0,removeMaterial=0;
    return uniformMaterial(keep,keepMaterial) &&
           uniformMaterial(remove,removeMaterial) &&
           keepMaterial==removeMaterial;
}

bool PassesDuplicateCheck(const MeshData& mesh,std::uint32_t keep,std::uint32_t remove,
                          const std::vector<std::vector<std::size_t>>& incidentFaces,
                          const std::vector<FaceKey>& faceKeys) {
    std::vector<FaceKey> changed;
    changed.reserve(incidentFaces[remove].size());
    for(const auto i:incidentFaces[remove]) {
        auto a=mesh.indices[i],b=mesh.indices[i+1],c=mesh.indices[i+2];
        if(a==keep || b==keep || c==keep) continue;
        if(a==remove) a=keep;
        if(b==remove) b=keep;
        if(c==remove) c=keep;
        const auto key=MakeFaceKey(a,b,c);
        if(std::binary_search(faceKeys.begin(),faceKeys.end(),key) ||
           std::find(changed.begin(),changed.end(),key)!=changed.end()) return false;
        changed.push_back(key);
    }
    return true;
}

bool BuildTopologyAndQuadrics(
    const MeshData& mesh,
    std::vector<Quadric>* quadrics,
    std::map<std::uint64_t,EdgeInfo>& edges,
    std::vector<std::set<std::uint32_t>>& neighbors,
    std::vector<bool>& boundary,
    std::vector<std::vector<std::size_t>>& incidentFaces,
    bool validateVertexLinks) {
    if(quadrics) quadrics->assign(mesh.vertices.size(),{});
    edges.clear();
    neighbors.assign(mesh.vertices.size(),{});
    boundary.assign(mesh.vertices.size(),false);
    incidentFaces.assign(mesh.vertices.size(),{});
    std::vector<std::uint32_t> boundaryEdgeCount(mesh.vertices.size(),0);
    std::vector<std::map<std::uint32_t,std::set<std::uint32_t>>> linkAdj;
    if(validateVertexLinks) linkAdj.resize(mesh.vertices.size());

    for(std::size_t i=0;i<mesh.indices.size();i+=3) {
        const auto a=mesh.indices[i],b=mesh.indices[i+1],c=mesh.indices[i+2];
        incidentFaces[a].push_back(i);
        incidentFaces[b].push_back(i);
        incidentFaces[c].push_back(i);
        if(quadrics) {
            double plane[4]{},area=0.0;
            if(!FacePlane(mesh,a,b,c,plane,area)) return false;
            for(auto v:{a,b,c}) (*quadrics)[v].AddPlane(plane[0],plane[1],plane[2],plane[3],area);
        }

        if(validateVertexLinks) {
            linkAdj[a][b].insert(c); linkAdj[a][c].insert(b);
            linkAdj[b][c].insert(a); linkAdj[b][a].insert(c);
            linkAdj[c][a].insert(b); linkAdj[c][b].insert(a);
        }

        const std::uint32_t pairs[3][3]={{a,b,c},{b,c,a},{c,a,b}};
        for(const auto& pair:pairs) {
            const auto key=EdgeKey(pair[0],pair[1]);
            auto& edge=edges[key];
            if(edge.count<2) edge.opposite[edge.count]=pair[2];
            ++edge.count;
            neighbors[pair[0]].insert(pair[1]);
            neighbors[pair[1]].insert(pair[0]);
        }
    }

    for(const auto& [key,edge]:edges) {
        if(edge.count>2) return false;
        if(edge.count==1) {
            const auto a=static_cast<std::uint32_t>(key>>32);
            const auto b=static_cast<std::uint32_t>(key&0xffffffffu);
            boundary[a]=true; boundary[b]=true;
            ++boundaryEdgeCount[a]; ++boundaryEdgeCount[b];
        }
    }

    // Edge counts alone miss bow-tie vertices. Validate the complete vertex
    // links for the input mesh. Later collapse batches can skip rebuilding this
    // graph because each accepted interior collapse passes the manifold link
    // condition, while open-boundary vertices are never collapsed.
    if(validateVertexLinks) {
        for(std::uint32_t v=0;v<linkAdj.size();++v) {
            const auto& link=linkAdj[v];
            if(link.empty()) continue;
            const bool onBoundary=boundaryEdgeCount[v]!=0;
            if(onBoundary && boundaryEdgeCount[v]!=2) return false;
            std::uint32_t degreeOne=0;
            for(const auto& [neighbor,adjacent]:link) {
                (void)neighbor;
                if(adjacent.size()==1) ++degreeOne;
                else if(adjacent.size()!=2) return false;
            }
            if((!onBoundary && degreeOne!=0) || (onBoundary && degreeOne!=2)) return false;
            std::set<std::uint32_t> visited;
            std::vector<std::uint32_t> stack{link.begin()->first};
            while(!stack.empty()) {
                const auto current=stack.back();
                stack.pop_back();
                if(!visited.insert(current).second) continue;
                const auto it=link.find(current);
                if(it==link.end()) return false;
                for(const auto next:it->second)
                    if(!visited.contains(next)) stack.push_back(next);
            }
            if(visited.size()!=link.size()) return false;
        }
    }
    return true;
}

} // namespace

SimplificationResult SimplifyMeshQem(
    const MeshData& source, MeshData& output, const SimplificationOptions& options,
    std::vector<std::vector<std::uint32_t>>* outputTriangleProvenance,
    const std::vector<std::vector<std::uint32_t>>* inputTriangleProvenance) {
    SimplificationResult result{};
    const bool profile = std::getenv("BLACK_MESH_PROFILE") != nullptr;
    const auto profileBegin = std::chrono::steady_clock::now();
    std::int64_t validationMs = 0;
    std::int64_t provenanceMs = 0;
    std::int64_t topologyMs = 0;
    std::int64_t candidatesMs = 0;
    std::int64_t selectionMs = 0;
    std::int64_t compactionMs = 0;
    std::int64_t finalPackMs = 0;
    std::uint32_t profileIterations = 0;
    if(options.targetTriangleCount==0 || options.maximumInputTriangles==0 ||
       !std::isfinite(options.maximumQuadricCost) || options.maximumQuadricCost<0.0) {
        result.error=SimplificationError::invalidOptions;
        return result;
    }
    if(source.vertices.empty() || source.indices.empty()) {
        result.error=SimplificationError::emptyMesh;
        return result;
    }
    if(source.indices.size()%3!=0) {
        result.error=SimplificationError::incompleteTriangleList;
        return result;
    }
    // The common validator requires both aligned pairs and joint normalization.
    if(!ValidateMeshAttributeStreams(source)) {
        result.error=SimplificationError::invalidAttributeData;
        return result;
    }
    const auto triangleCount=source.indices.size()/3;
    if(triangleCount>options.maximumInputTriangles || triangleCount>4096 ||
       triangleCount>std::numeric_limits<std::uint32_t>::max() ||
       source.vertices.size()>std::numeric_limits<std::uint32_t>::max()) {
        result.error=SimplificationError::invalidOptions;
        return result;
    }
    for(std::uint32_t i=0;i<source.vertices.size();++i) {
        if(!FiniteVertex(source.vertices[i])) {
            result.error=SimplificationError::nonFiniteVertex;
            result.offendingElement=i;
            return result;
        }
    }
    for(std::uint32_t i=0;i<source.indices.size();++i) {
        if(source.indices[i]>=source.vertices.size()) {
            result.error=SimplificationError::indexOutOfRange;
            result.offendingElement=i;
            return result;
        }
    }
    for(std::uint32_t i=0;i<source.indices.size();i+=3) {
        const auto a=source.indices[i],b=source.indices[i+1],c=source.indices[i+2];
        if(a==b || b==c || c==a) {
            result.error=SimplificationError::degenerateTriangle;
            result.offendingElement=i/3;
            return result;
        }
        double plane[4]{},area=0.0;
        if(!FacePlane(source,a,b,c,plane,area)) {
            result.error=SimplificationError::degenerateTriangle;
            result.offendingElement=i/3;
            return result;
        }
    }
    validationMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - profileBegin).count();

    const auto provenanceStart = std::chrono::steady_clock::now();
    MeshData working=source;
    std::vector<std::vector<std::uint32_t>> faceProvenance;
    if (inputTriangleProvenance) {
        if (inputTriangleProvenance->size() != triangleCount) { result.error=SimplificationError::invalidOptions; return result; }
        faceProvenance=*inputTriangleProvenance;
        std::set<std::uint32_t> uniqueAncestry;
        for (const auto& ancestry : faceProvenance) {
            if (ancestry.empty() || !std::is_sorted(ancestry.begin(),ancestry.end()) || std::adjacent_find(ancestry.begin(),ancestry.end())!=ancestry.end()) { result.error=SimplificationError::invalidOptions; return result; }
            for (const auto sourceId : ancestry)
                if (!uniqueAncestry.insert(sourceId).second) { result.error=SimplificationError::invalidOptions; return result; }
        }
    } else {
        faceProvenance.resize(triangleCount);
        for (std::uint32_t i=0;i<triangleCount;++i) faceProvenance[i].push_back(i);
    }
    result.stats.inputTriangles=static_cast<std::uint32_t>(triangleCount);
    provenanceMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - provenanceStart).count();
    std::vector<Quadric> accumulatedQuadrics;
    {
        std::map<std::uint64_t,EdgeInfo> edges;
        std::vector<std::set<std::uint32_t>> neighbors;
        std::vector<bool> boundary;
        std::vector<std::vector<std::size_t>> incidentFaces;
        const auto topologyStart = std::chrono::steady_clock::now();
        if(!BuildTopologyAndQuadrics(working,&accumulatedQuadrics,edges,neighbors,boundary,incidentFaces,true)) {
            result.error=SimplificationError::nonManifoldInput;
            return result;
        }
        topologyMs += std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - topologyStart).count();
        if(options.preserveOpenBoundaries)
            result.stats.protectedBoundaryVertices=static_cast<std::uint32_t>(
                std::count(boundary.begin(),boundary.end(),true));
    }
    if(options.targetTriangleCount>=triangleCount) {
        result.stats.outputTriangles=static_cast<std::uint32_t>(triangleCount);
        result.stats.targetReached=true;
        output=source;
        if (outputTriangleProvenance) *outputTriangleProvenance=std::move(faceProvenance);
        return result;
    }

    std::uint32_t guard=0;
    while(working.indices.size()/3>options.targetTriangleCount) {
        if(++guard>options.maximumInputTriangles) break;
        ++profileIterations;
        std::map<std::uint64_t,EdgeInfo> edges;
        std::vector<std::set<std::uint32_t>> neighbors;
        std::vector<bool> boundary;
        std::vector<std::vector<std::size_t>> incidentFaces;
        const auto topologyStart = std::chrono::steady_clock::now();
        if(!BuildTopologyAndQuadrics(working,nullptr,edges,neighbors,boundary,incidentFaces,false)) {
            result.error=SimplificationError::nonManifoldInput;
            return result;
        }
        topologyMs += std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - topologyStart).count();

        const auto candidatesStart = std::chrono::steady_clock::now();
        std::vector<FaceKey> faceKeys;
        faceKeys.reserve(working.indices.size()/3);
        for(std::size_t i=0;i<working.indices.size();i+=3)
            faceKeys.push_back(MakeFaceKey(working.indices[i],working.indices[i+1],working.indices[i+2]));
        std::sort(faceKeys.begin(),faceKeys.end());

        std::vector<Candidate> candidates;
        candidates.reserve(edges.size());
        for(const auto& [key,edge]:edges) {
            if(edge.count!=2) continue;
            const auto u=static_cast<std::uint32_t>(key>>32);
            const auto v=static_cast<std::uint32_t>(key&0xffffffffu);
            if(options.preserveOpenBoundaries && (boundary[u] || boundary[v])) continue;
            if(!PreservesMaterialBoundary(
                   u,v,incidentFaces,working.triangleMaterialIds)) {
                ++result.stats.rejectedMaterialBoundaryCandidates;
                continue;
            }
            Quadric combined=accumulatedQuadrics[u];
            combined+=accumulatedQuadrics[v];
            const double cu=combined.Evaluate(working.vertices[u].position);
            const double cv=combined.Evaluate(working.vertices[v].position);
            if(!std::isfinite(cu) || !std::isfinite(cv)) continue;
            const bool keepU=cu<cv || (cu==cv && u<v);
            const double cost=std::max(0.0,keepU?cu:cv);
            if(options.maximumQuadricCost>0.0 && cost>options.maximumQuadricCost) continue;
            candidates.push_back({key,keepU?u:v,keepU?v:u,cost});
        }
        std::sort(candidates.begin(),candidates.end(),[](const Candidate& a,const Candidate& b) {
            if(a.cost!=b.cost) return a.cost<b.cost;
            return a.key<b.key;
        });
        candidatesMs += std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - candidatesStart).count();

        const auto selectionStart = std::chrono::steady_clock::now();
        // Select a batch whose one-ring neighborhoods do not overlap. Each
        // accepted collapse can then be applied without invalidating another's
        // local topology, duplicate-face, or face-flip checks.
        std::vector<bool> reserved(working.vertices.size(),false);
        std::vector<Candidate> accepted;
        const auto currentTriangles=static_cast<std::uint32_t>(working.indices.size()/3);
        const auto maxBatch=(currentTriangles-options.targetTriangleCount+1)/2;
        accepted.reserve(maxBatch);
        for(const auto& candidate:candidates) {
            const auto edgeIt=edges.find(candidate.key);
            if(edgeIt==edges.end()) continue;
            if(!PassesLinkCondition(candidate.keep,candidate.remove,edgeIt->second,neighbors)) continue;
            if(!PassesFlipCheck(working,candidate.keep,candidate.remove,incidentFaces) ||
               !PassesDuplicateCheck(working,candidate.keep,candidate.remove,incidentFaces,faceKeys)) {
                ++result.stats.rejectedFlipCandidates;
                continue;
            }

            bool conflict=reserved[candidate.keep] || reserved[candidate.remove];
            if(!conflict)
                for(const auto vertex:neighbors[candidate.keep])
                    if(reserved[vertex]) { conflict=true; break; }
            if(!conflict)
                for(const auto vertex:neighbors[candidate.remove])
                    if(reserved[vertex]) { conflict=true; break; }
            if(conflict) continue;
            reserved[candidate.keep]=true;
            reserved[candidate.remove]=true;
            for(const auto vertex:neighbors[candidate.keep]) reserved[vertex]=true;
            for(const auto vertex:neighbors[candidate.remove]) reserved[vertex]=true;
            accepted.push_back(candidate);
            if(accepted.size()>=maxBatch) break;
        }
        selectionMs += std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - selectionStart).count();
        if(accepted.empty()) break;

        const auto compactionStart = std::chrono::steady_clock::now();
        std::vector<std::uint32_t> collapsedTo(working.vertices.size(),
                                                std::numeric_limits<std::uint32_t>::max());
        for(const auto& candidate:accepted) {
            accumulatedQuadrics[candidate.keep]+=accumulatedQuadrics[candidate.remove];
            auto& kept=working.vertices[candidate.keep];
            const auto& removed=working.vertices[candidate.remove];
            const double edgeLength=Length3(kept.position,removed.position);
            for(int c=0;c<3;++c) kept.color[c]=(kept.color[c]+removed.color[c])*0.5f;
            if(!working.normals.empty())
                BlendDirection3(working.normals[candidate.keep],
                                working.normals[candidate.remove]);
            if(!working.tangents.empty())
                BlendTangent(working.tangents[candidate.keep],
                             working.tangents[candidate.remove]);
            if(!working.jointIndices.empty()) {
                const bool extended=!working.jointIndices1.empty();
                BlendSkinning(working.jointIndices[candidate.keep],
                              working.jointWeights[candidate.keep],
                              working.jointIndices[candidate.remove],
                              working.jointWeights[candidate.remove],
                              extended?&working.jointIndices1[candidate.keep]:nullptr,
                              extended?&working.jointWeights1[candidate.keep]:nullptr,
                              extended?&working.jointIndices1[candidate.remove]:nullptr,
                              extended?&working.jointWeights1[candidate.remove]:nullptr);
            }
            // This is an endpoint collapse: the kept vertex position does
            // not move. UVs therefore evaluate at interpolation weight 0 on
            // the kept endpoint and must remain unchanged. Averaging them
            // would detach texture coordinates from geometry and break
            // cross-LOD seam compatibility.
            collapsedTo[candidate.remove]=candidate.keep;
            ++result.stats.collapsedVertices;
            result.stats.maximumAcceptedQuadricCost=
                (std::max)(result.stats.maximumAcceptedQuadricCost,candidate.cost);
            result.stats.maximumCollapsedEdgeLength=
                (std::max)(result.stats.maximumCollapsedEdgeLength,edgeLength);
        }
        for(auto& index:working.indices)
            if(collapsedTo[index]!=std::numeric_limits<std::uint32_t>::max())
                index=collapsedTo[index];

        struct OrphanedFace {
            std::array<std::uint32_t,3> vertices{};
            std::vector<std::uint32_t> ancestry;
        };
        std::vector<std::uint32_t> compactIndices;
        std::vector<std::vector<std::uint32_t>> compactProvenance;
        std::vector<std::uint32_t> compactMaterialIds;
        std::vector<OrphanedFace> orphaned;
        compactIndices.reserve(working.indices.size());
        compactProvenance.reserve(faceProvenance.size());
        if(!working.triangleMaterialIds.empty())
            compactMaterialIds.reserve(working.triangleMaterialIds.size());
        for(std::size_t i=0,face=0;i<working.indices.size();i+=3,++face) {
            const auto a=working.indices[i],b=working.indices[i+1],c=working.indices[i+2];
            if(a==b || b==c || c==a) {
                orphaned.push_back({{a,b,c},std::move(faceProvenance[face])});
                continue;
            }
            compactIndices.insert(compactIndices.end(),{a,b,c});
            compactProvenance.push_back(std::move(faceProvenance[face]));
            if(!working.triangleMaterialIds.empty())
                compactMaterialIds.push_back(working.triangleMaterialIds[face]);
        }
        if (compactProvenance.empty() && !orphaned.empty()) {
            result.error=SimplificationError::numericFailure;
            return result;
        }
        // A collapsed face still represents its original surface patch. Attach
        // its ancestry to the first surviving adjacent face deterministically.
        // Cache the first surviving face for every vertex so this stays O(F+V)
        // instead of rescanning the full surviving face list for every orphan.
        const auto noFace=compactProvenance.size();
        std::vector<std::size_t> firstFaceForVertex(working.vertices.size(),noFace);
        for(std::size_t face=0;face<compactProvenance.size();++face) {
            for(int corner=0;corner<3;++corner) {
                const auto vertex=compactIndices[face*3+corner];
                if(firstFaceForVertex[vertex]==noFace) firstFaceForVertex[vertex]=face;
            }
        }
        for (auto& lost : orphaned) {
            std::size_t target=noFace;
            for(const auto vertex:lost.vertices)
                target=(std::min)(target,firstFaceForVertex[vertex]);
            if (target==noFace) {
                result.error=SimplificationError::numericFailure;
                return result;
            }
            auto& ancestry=compactProvenance[target];
            ancestry.insert(ancestry.end(),lost.ancestry.begin(),lost.ancestry.end());
            std::sort(ancestry.begin(),ancestry.end());
            ancestry.erase(std::unique(ancestry.begin(),ancestry.end()),ancestry.end());
        }
        working.indices.swap(compactIndices);
        if(!working.triangleMaterialIds.empty())
            working.triangleMaterialIds.swap(compactMaterialIds);
        faceProvenance.swap(compactProvenance);
        compactionMs += std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - compactionStart).count();
    }

    const auto finalPackStart = std::chrono::steady_clock::now();
    std::vector<std::uint32_t> remap(working.vertices.size(),std::numeric_limits<std::uint32_t>::max());
    MeshData compact;
    compact.jointInverseTransposeNormals=working.jointInverseTransposeNormals;
    compact.dualQuaternionSkinning=working.dualQuaternionSkinning;
    compact.indices.reserve(working.indices.size());
    for(const auto oldIndex:working.indices) {
        if(remap[oldIndex]==std::numeric_limits<std::uint32_t>::max()) {
            remap[oldIndex]=static_cast<std::uint32_t>(compact.vertices.size());
            compact.vertices.push_back(working.vertices[oldIndex]);
            if(!working.normals.empty()) compact.normals.push_back(working.normals[oldIndex]);
            if(!working.tangents.empty()) compact.tangents.push_back(working.tangents[oldIndex]);
            if(!working.texcoords0.empty()) compact.texcoords0.push_back(working.texcoords0[oldIndex]);
            if(!working.jointIndices.empty()) {
                compact.jointIndices.push_back(working.jointIndices[oldIndex]);
                compact.jointWeights.push_back(working.jointWeights[oldIndex]);
                if(!working.jointIndices1.empty()) {
                    compact.jointIndices1.push_back(working.jointIndices1[oldIndex]);
                    compact.jointWeights1.push_back(working.jointWeights1[oldIndex]);
                }
            }
        }
        compact.indices.push_back(remap[oldIndex]);
    }
    if(!working.triangleMaterialIds.empty())
        compact.triangleMaterialIds=working.triangleMaterialIds;
    if(!ValidateMeshAttributeStreams(compact)) {
        result.error=SimplificationError::numericFailure;
        return result;
    }
    result.stats.outputTriangles=static_cast<std::uint32_t>(compact.indices.size()/3);
    result.stats.targetReached=result.stats.outputTriangles<=options.targetTriangleCount;
    finalPackMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - finalPackStart).count();
    output=std::move(compact);
    if (outputTriangleProvenance) *outputTriangleProvenance=std::move(faceProvenance);
    if (profile) {
        const auto totalMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - profileBegin).count();
        std::cerr << "BLACK_MESH_PROFILE qem input=" << result.stats.inputTriangles
                  << " output=" << result.stats.outputTriangles
                  << " iterations=" << profileIterations
                  << " validation=" << validationMs << " ms"
                  << " provenance=" << provenanceMs << " ms"
                  << " topology=" << topologyMs << " ms"
                  << " candidates=" << candidatesMs << " ms"
                  << " selection=" << selectionMs << " ms"
                  << " compaction=" << compactionMs << " ms"
                  << " final_pack=" << finalPackMs << " ms"
                  << " total=" << totalMs << " ms\n";
    }
    return result;
}

const char* SimplificationErrorMessage(SimplificationError error) noexcept {
    switch(error) {
    case SimplificationError::none: return "No error";
    case SimplificationError::invalidOptions: return "Simplification options or input size are invalid";
    case SimplificationError::emptyMesh: return "Mesh has no indexed triangles";
    case SimplificationError::incompleteTriangleList: return "Index count is not divisible by three";
    case SimplificationError::indexOutOfRange: return "Mesh index is outside the vertex array";
    case SimplificationError::nonFiniteVertex: return "Mesh vertex contains a non-finite position or color";
    case SimplificationError::invalidAttributeData: return "Optional mesh attribute streams are misaligned or non-finite";
    case SimplificationError::degenerateTriangle: return "Mesh contains a degenerate triangle";
    case SimplificationError::nonManifoldInput: return "Mesh contains non-manifold edges or invalid topology";
    case SimplificationError::numericFailure: return "Simplification encountered a numeric failure";
    }
    return "Unknown simplification error";
}

} // namespace black::mesh
