#include "black_mesh_hierarchy.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace black::mesh {
namespace {
constexpr std::uint32_t kMaxReferences = 0x7fffffffu;

bool Finite(float value) noexcept { return std::isfinite(value); }

bool RoundUpFloat(double value, float& output) noexcept {
    if (!std::isfinite(value) || value < 0.0 ||
        value > static_cast<double>((std::numeric_limits<float>::max)()))
        return false;
    output = static_cast<float>(value);
    if (static_cast<double>(output) < value)
        output = std::nextafter(output,(std::numeric_limits<float>::infinity)());
    return Finite(output);
}

bool FiniteBounds(const ClusterBounds& b) noexcept {
    if (!Finite(b.sphereRadius) || !Finite(b.maxEdgeLength) ||
        !Finite(b.geometricError) || b.sphereRadius < 0.0f ||
        b.maxEdgeLength < 0.0f || b.geometricError < 0.0f)
        return false;
    for (int axis=0; axis<3; ++axis)
        if (!Finite(b.min[axis]) || !Finite(b.max[axis]) || !Finite(b.sphereCenter[axis]))
            return false;
    return true;
}

bool OrderedBounds(const ClusterBounds& b) noexcept {
    for (int axis=0; axis<3; ++axis)
        if (b.min[axis] > b.max[axis]) return false;
    return true;
}

} // namespace

HierarchyBuildResult BuildClusterHierarchy(const ClusteredMesh& leaves,
                                           ClusterHierarchy& output,
                                           std::uint32_t fanout) {
    // Build into a private value and publish only on success. Invalid input or
    // numeric overflow must not destroy a previously valid caller result.
    ClusterHierarchy built{};
    if (fanout < 2 || fanout > 16) return {HierarchyBuildError::invalidFanout, 0};
    if (leaves.clusters.empty()) return {HierarchyBuildError::emptyClusters, 0};
    if (leaves.clusters.size() > kMaxReferences)
        return {HierarchyBuildError::tooManyReferences, 0};

    for (std::uint32_t i=0; i<leaves.clusters.size(); ++i) {
        const auto& cluster = leaves.clusters[i];
        if (cluster.vertexCount == 0 || cluster.triangleCount == 0 ||
            static_cast<std::uint64_t>(cluster.indexCount) != static_cast<std::uint64_t>(cluster.triangleCount)*3u ||
            static_cast<std::uint64_t>(cluster.vertexOffset)+cluster.vertexCount > leaves.vertices.size() ||
            static_cast<std::uint64_t>(cluster.indexOffset)+cluster.indexCount > leaves.indices.size() ||
            static_cast<std::uint64_t>(cluster.sourceTriangleOffset)+cluster.triangleCount > leaves.sourceTriangleIds.size())
            return {HierarchyBuildError::invalidClusterRange, i};
        if (!FiniteBounds(cluster.bounds)) return {HierarchyBuildError::nonFiniteBounds, i};
        if (!OrderedBounds(cluster.bounds)) return {HierarchyBuildError::invalidBounds, i};
        for (std::uint32_t j=0; j<cluster.vertexCount; ++j) {
            const auto& vertex=leaves.vertices[cluster.vertexOffset+j];
            for (int axis=0; axis<3; ++axis) {
                const float p=vertex.position[axis];
                if (!Finite(p)) return {HierarchyBuildError::nonFiniteBounds, i};
                if (p<cluster.bounds.min[axis] || p>cluster.bounds.max[axis])
                    return {HierarchyBuildError::invalidBounds, i};
            }
        }
        for (std::uint32_t j=0; j<cluster.indexCount; ++j)
            if (leaves.indices[cluster.indexOffset+j] >= cluster.vertexCount)
                return {HierarchyBuildError::invalidClusterRange, i};
        for (std::uint32_t j=0; j<cluster.triangleCount; ++j)
            if (leaves.sourceTriangleIds[cluster.sourceTriangleOffset+j] >= leaves.indices.size()/3)
                return {HierarchyBuildError::invalidClusterRange, i};
    }

    built.fanout = fanout;
    std::vector<HierarchyChild> level;
    level.reserve(leaves.clusters.size());
    for (std::uint32_t i=0; i<leaves.clusters.size(); ++i)
        level.push_back({i,HierarchyChildKind::cluster});

    std::uint32_t levelNumber = 1;
    while (level.size() > 1) {
        std::vector<HierarchyChild> next;
        next.reserve((level.size()+fanout-1)/fanout);
        for (std::size_t first=0; first<level.size(); first+=fanout) {
            const std::size_t count = (std::min)(static_cast<std::size_t>(fanout),level.size()-first);
            if (count == 1) {
                next.push_back(level[first]);
                continue;
            }
            if (built.nodes.size() >= kMaxReferences ||
                built.children.size() > kMaxReferences-count)
                return {HierarchyBuildError::tooManyReferences,0};
            HierarchyNode node{};
            node.firstChild = static_cast<std::uint32_t>(built.children.size());
            node.childCount = static_cast<std::uint32_t>(count);
            node.level = levelNumber;
            std::uint64_t totalLeaves = 0;
            for (std::size_t i=0; i<count; ++i) {
                const auto child = level[first+i];
                built.children.push_back(child);
                if (child.kind == HierarchyChildKind::cluster) {
                    ++totalLeaves;
                    const auto& b = leaves.clusters[child.index].bounds;
                    node.bounds.geometricError = (std::max)(node.bounds.geometricError,b.geometricError);
                    for (int axis=0; axis<3; ++axis) {
                        if (i==0) { node.bounds.min[axis]=b.min[axis]; node.bounds.max[axis]=b.max[axis]; }
                        else { node.bounds.min[axis]=(std::min)(node.bounds.min[axis],b.min[axis]); node.bounds.max[axis]=(std::max)(node.bounds.max[axis],b.max[axis]); }
                    }
                } else {
                    const auto& childNode = built.nodes[child.index];
                    totalLeaves += childNode.descendantClusterCount;
                    node.bounds.geometricError = (std::max)(node.bounds.geometricError,childNode.bounds.geometricError);
                    for (int axis=0; axis<3; ++axis) {
                        if (i==0) { node.bounds.min[axis]=childNode.bounds.min[axis]; node.bounds.max[axis]=childNode.bounds.max[axis]; }
                        else { node.bounds.min[axis]=(std::min)(node.bounds.min[axis],childNode.bounds.min[axis]); node.bounds.max[axis]=(std::max)(node.bounds.max[axis],childNode.bounds.max[axis]); }
                    }
                }
            }
            if (totalLeaves > UINT32_MAX) return {HierarchyBuildError::tooManyReferences,0};
            node.descendantClusterCount = static_cast<std::uint32_t>(totalLeaves);
            for (int axis=0; axis<3; ++axis) {
                const double midpoint=(static_cast<double>(node.bounds.min[axis])+node.bounds.max[axis])*0.5;
                node.bounds.sphereCenter[axis]=static_cast<float>(midpoint);
            }
            // Account for float rounding of the stored center: compute the
            // farthest AABB corner from that exact stored center in double.
            double radiusSq=0.0;
            for (int axis=0; axis<3; ++axis) {
                const double lo=std::abs(static_cast<double>(node.bounds.sphereCenter[axis])-node.bounds.min[axis]);
                const double hi=std::abs(static_cast<double>(node.bounds.max[axis])-node.bounds.sphereCenter[axis]);
                const double farthest=(std::max)(lo,hi);
                radiusSq += farthest*farthest;
            }
            const double radius=std::sqrt(radiusSq);
            if (!RoundUpFloat(radius,node.bounds.sphereRadius))
                return {HierarchyBuildError::numericOverflow,0};
            // The AABB sphere encloses every child AABB. Record a second,
            // independently useful reach metric using child spheres.
            double maxReach=0.0;
            for (std::size_t i=0; i<count; ++i) {
                const auto child=level[first+i];
                const float* c=nullptr; float r=0.0f;
                float leafCenter[3]{};
                if (child.kind==HierarchyChildKind::cluster) {
                    const auto& b=leaves.clusters[child.index].bounds;
                    // Derive a sphere from the validated leaf AABB instead
                    // of trusting a caller-provided leaf sphere. This makes
                    // the reach metric conservative even for hand-built
                    // ClusteredMesh inputs.
                    for (int axis=0; axis<3; ++axis) {
                        const double midpoint=(static_cast<double>(b.min[axis])+b.max[axis])*0.5;
                        leafCenter[axis]=static_cast<float>(midpoint);
                    }
                    double leafRadiusSq=0.0;
                    for (int axis=0; axis<3; ++axis) {
                        const double lo=std::abs(static_cast<double>(leafCenter[axis])-b.min[axis]);
                        const double hi=std::abs(static_cast<double>(b.max[axis])-leafCenter[axis]);
                        const double farthest=(std::max)(lo,hi);
                        leafRadiusSq += farthest*farthest;
                    }
                    const double leafRadius=std::sqrt(leafRadiusSq);
                    if (!RoundUpFloat(leafRadius,r))
                        return {HierarchyBuildError::numericOverflow,0};
                    c=leafCenter;
                } else {
                    const auto& b=built.nodes[child.index].bounds;
                    c=b.sphereCenter; r=b.sphereRadius;
                }
                double d2=0.0;
                for (int axis=0; axis<3; ++axis) {
                    const double d=static_cast<double>(node.bounds.sphereCenter[axis])-c[axis];
                    d2 += d*d;
                }
                maxReach=(std::max)(maxReach,std::sqrt(d2)+r);
            }
            if (!RoundUpFloat(maxReach,node.bounds.maxChildSphereReach))
                return {HierarchyBuildError::numericOverflow,0};
            const std::uint32_t nodeIndex=static_cast<std::uint32_t>(built.nodes.size());
            built.nodes.push_back(node);
            next.push_back({nodeIndex,HierarchyChildKind::node});
        }
        level.swap(next);
        ++levelNumber;
    }
    built.root=level.front();
    output = std::move(built);
    return {};
}

namespace {
bool RefitNodeBoundsV1(const ClusteredMesh& leaves,const ClusterHierarchy& hierarchy,
    const HierarchyNode& node,HierarchyBounds& result) noexcept {
    HierarchyBounds b{};
    if(!node.childCount||std::uint64_t(node.firstChild)+node.childCount>hierarchy.children.size())return false;
    for(unsigned j=0;j<node.childCount;++j){
        const auto child=hierarchy.children[node.firstChild+j];
        const float *lo,*hi;float error;
        if(child.kind==HierarchyChildKind::cluster){
            if(child.index>=leaves.clusters.size())return false;
            const auto& c=leaves.clusters[child.index].bounds;lo=c.min;hi=c.max;error=c.geometricError;
        }else{
            if(child.index>=hierarchy.nodes.size())return false;
            const auto& c=hierarchy.nodes[child.index].bounds;lo=c.min;hi=c.max;error=c.geometricError;
        }
        for(int a=0;a<3;++a){b.min[a]=j?(std::min)(b.min[a],lo[a]):lo[a];b.max[a]=j?(std::max)(b.max[a],hi[a]):hi[a];}
        b.geometricError=(std::max)(b.geometricError,error);
    }
    const auto sphere=[](const float* lo,const float* hi,float* center,float& radius){
        double r2=0;
        for(int a=0;a<3;++a){
            center[a]=float((double(lo[a])+hi[a])*.5);
            const double d=(std::max)(std::abs(double(center[a])-lo[a]),std::abs(double(hi[a])-center[a]));
            r2+=d*d;
        }
        return RoundUpFloat(std::sqrt(r2),radius);
    };
    if(!sphere(b.min,b.max,b.sphereCenter,b.sphereRadius))return false;
    double reach=0;
    for(unsigned j=0;j<node.childCount;++j){
        const auto child=hierarchy.children[node.firstChild+j];
        float center[3],radius=0;
        if(child.kind==HierarchyChildKind::cluster){
            const auto& c=leaves.clusters[child.index].bounds;
            if(!sphere(c.min,c.max,center,radius))return false;
        }else{
            const auto& c=hierarchy.nodes[child.index].bounds;
            std::copy_n(c.sphereCenter,3,center);radius=c.sphereRadius;
        }
        double d2=0;
        for(int a=0;a<3;++a){const double d=double(b.sphereCenter[a])-center[a];d2+=d*d;}
        reach=(std::max)(reach,std::sqrt(d2)+radius);
    }
    if(!RoundUpFloat(reach,b.maxChildSphereReach))return false;
    result=b;return true;
}
}
bool BuildClusterRefitIndexV1(const MeshData& source,const ClusteredMesh& leaves,
    const ClusterHierarchy& hierarchy,ClusterRefitIndexV1& output){
    if(source.vertices.empty()||source.vertices.size()>=UINT32_MAX||
        leaves.vertices.size()>UINT32_MAX||leaves.clusters.size()>UINT32_MAX||hierarchy.nodes.size()>UINT32_MAX||
        source.indices.size()%3||source.indices.size()!=leaves.indices.size()||
        leaves.sourceTriangleIds.size()!=source.indices.size()/3)return false;
    ClusterRefitIndexV1 next{};
    next.sourceVertexCount=static_cast<std::uint32_t>(source.vertices.size());
    next.sourceVertex.assign(leaves.vertices.size(),UINT32_MAX);
    next.sourceOffsets.assign(source.vertices.size()+1,0);
    next.clusterParents.assign(leaves.clusters.size(),UINT32_MAX);
    next.nodeParents.assign(hierarchy.nodes.size(),UINT32_MAX);
    std::vector<std::uint8_t> seen(source.indices.size()/3,0);
    for(std::uint32_t ci=0;ci<leaves.clusters.size();++ci){
        const auto& c=leaves.clusters[ci];
        if(!c.vertexCount||!c.triangleCount||std::uint64_t(c.triangleCount)*3!=c.indexCount||
            std::uint64_t(c.vertexOffset)+c.vertexCount>leaves.vertices.size()||
            std::uint64_t(c.indexOffset)+c.indexCount>leaves.indices.size()||
            std::uint64_t(c.sourceTriangleOffset)+c.triangleCount>leaves.sourceTriangleIds.size())return false;
        for(unsigned t=0;t<c.triangleCount;++t){
            const auto id=leaves.sourceTriangleIds[c.sourceTriangleOffset+t];
            if(id>=seen.size()||seen[id]++)return false;
            for(unsigned k=0;k<3;++k){
                const auto local=leaves.indices[c.indexOffset+t*3+k];
                const auto src=source.indices[id*3+k];
                if(local>=c.vertexCount||src>=source.vertices.size())return false;
                auto& slot=next.sourceVertex[c.vertexOffset+local];
                if(slot!=UINT32_MAX&&slot!=src)return false;
                slot=src;
            }
        }
        for(unsigned v=0;v<c.vertexCount;++v){
            const auto src=next.sourceVertex[c.vertexOffset+v];
            if(src==UINT32_MAX)return false;
            for(int a=0;a<3;++a)if(source.vertices[src].position[a]!=leaves.vertices[c.vertexOffset+v].position[a])return false;
            if(next.sourceOffsets[src+1]==UINT32_MAX)return false;
            ++next.sourceOffsets[src+1];
        }
    }
    if(std::find(seen.begin(),seen.end(),std::uint8_t{0})!=seen.end()||
        std::find(next.sourceVertex.begin(),next.sourceVertex.end(),UINT32_MAX)!=next.sourceVertex.end())return false;
    for(std::size_t i=1;i<next.sourceOffsets.size();++i){
        if(next.sourceOffsets[i]>UINT32_MAX-next.sourceOffsets[i-1])return false;
        next.sourceOffsets[i]+=next.sourceOffsets[i-1];
    }
    next.sourceClusters.resize(next.sourceOffsets.back());
    auto cursor=next.sourceOffsets;
    for(std::uint32_t ci=0;ci<leaves.clusters.size();++ci){
        const auto& c=leaves.clusters[ci];
        for(unsigned v=0;v<c.vertexCount;++v){
            const auto src=next.sourceVertex[c.vertexOffset+v];
            next.sourceClusters[cursor[src]++]=ci;
        }
    }
    for(std::uint32_t i=0;i<hierarchy.nodes.size();++i){
        const auto& n=hierarchy.nodes[i];
        if(!n.childCount||std::uint64_t(n.firstChild)+n.childCount>hierarchy.children.size())return false;
        for(unsigned j=0;j<n.childCount;++j){
            const auto c=hierarchy.children[n.firstChild+j];
            auto& parents=c.kind==HierarchyChildKind::cluster?next.clusterParents:next.nodeParents;
            if(c.index>=parents.size()||parents[c.index]!=UINT32_MAX||
                (c.kind==HierarchyChildKind::node&&c.index>=i))return false;
            parents[c.index]=i;
        }
    }
    const auto root=hierarchy.root;
    for(std::uint32_t i=0;i<next.clusterParents.size();++i)
        if((next.clusterParents[i]==UINT32_MAX)!=(root.kind==HierarchyChildKind::cluster&&root.index==i))return false;
    for(std::uint32_t i=0;i<next.nodeParents.size();++i)
        if((next.nodeParents[i]==UINT32_MAX)!=(root.kind==HierarchyChildKind::node&&root.index==i))return false;
    output=std::move(next);return true;
}
bool RefitClusterPositionsV1(const MeshData& source,const ClusterRefitIndexV1& index,
    const std::vector<std::uint32_t>& dirty,ClusteredMesh& leaves,ClusterHierarchy& hierarchy,ClusterRefitStatsV1& stats){
    // Index and topology are an immutable pair. Callers must rebuild after
    // index/mesh structure changes. Validate shape and dirty positions first.
    if(source.vertices.size()!=index.sourceVertexCount||index.sourceVertex.size()!=leaves.vertices.size()||
        index.sourceOffsets.size()!=source.vertices.size()+1||index.clusterParents.size()!=leaves.clusters.size()||
        index.nodeParents.size()!=hierarchy.nodes.size())return false;
    std::vector<std::uint32_t> clusters,nodes;
    for(auto src:dirty){
        if(src>=source.vertices.size())return false;
        for(float p:source.vertices[src].position)if(!Finite(p)||std::abs(p)>1.e16f)return false;
        const auto a=index.sourceOffsets[src],b=index.sourceOffsets[src+1];
        if(a>b||b>index.sourceClusters.size())return false;
        clusters.insert(clusters.end(),index.sourceClusters.begin()+a,index.sourceClusters.begin()+b);
    }
    std::sort(clusters.begin(),clusters.end());clusters.erase(std::unique(clusters.begin(),clusters.end()),clusters.end());
    for(auto ci:clusters){
        if(ci>=leaves.clusters.size())return false;
        for(auto parent=index.clusterParents[ci];parent!=UINT32_MAX;parent=index.nodeParents[parent]){
            if(parent>=hierarchy.nodes.size())return false;
            nodes.push_back(parent);
        }
        const auto& c=leaves.clusters[ci];
        for(unsigned v=0;v<c.vertexCount;++v){
            const auto src=index.sourceVertex[c.vertexOffset+v];
            if(src>=source.vertices.size())return false;
            for(float p:source.vertices[src].position)if(!Finite(p)||std::abs(p)>1.e16f)return false;
        }
    }
    std::sort(nodes.begin(),nodes.end());nodes.erase(std::unique(nodes.begin(),nodes.end()),nodes.end());
    ClusterRefitStatsV1 result{};
    // Only touched leaves are rewritten. Recalculate metrics in the same
    // arithmetic order as the original builder; no delta accumulation.
    for(auto ci:clusters){
        auto& c=leaves.clusters[ci];auto& b=c.bounds;
        for(int a=0;a<3;++a){b.min[a]=(std::numeric_limits<float>::max)();b.max[a]=(std::numeric_limits<float>::lowest)();}
        for(unsigned v=0;v<c.vertexCount;++v){
            const auto i=c.vertexOffset+v;
            auto& dst=leaves.vertices[i];const auto& src=source.vertices[index.sourceVertex[i]];
            for(int a=0;a<3;++a){dst.position[a]=src.position[a];b.min[a]=(std::min)(b.min[a],dst.position[a]);b.max[a]=(std::max)(b.max[a],dst.position[a]);}
            ++result.updatedVertices;
        }
        for(int a=0;a<3;++a)b.sphereCenter[a]=(b.min[a]+b.max[a])*.5f;
        const auto dist=[](const float* a,const float* b){const float x=a[0]-b[0],y=a[1]-b[1],z=a[2]-b[2];return x*x+y*y+z*z;};
        float radius2=0;b.maxEdgeLength=0;
        for(unsigned v=0;v<c.vertexCount;++v)radius2=(std::max)(radius2,dist(leaves.vertices[c.vertexOffset+v].position,b.sphereCenter));
        b.sphereRadius=std::sqrt(radius2);
        for(unsigned t=0;t<c.indexCount;t+=3){
            const auto* a=leaves.vertices[c.vertexOffset+leaves.indices[c.indexOffset+t]].position;
            const auto* d=leaves.vertices[c.vertexOffset+leaves.indices[c.indexOffset+t+1]].position;
            const auto* e=leaves.vertices[c.vertexOffset+leaves.indices[c.indexOffset+t+2]].position;
            b.maxEdgeLength=(std::max)(b.maxEdgeLength,(std::max)({std::sqrt(dist(a,d)),std::sqrt(dist(d,e)),std::sqrt(dist(e,a))}));
        }
    }
    for(auto ni:nodes){
        auto& n=hierarchy.nodes[ni];HierarchyBounds b{};
        if(!RefitNodeBoundsV1(leaves,hierarchy,n,b))return false;
        n.bounds=b;
    }
    result.dirtyClusters=static_cast<std::uint32_t>(clusters.size());
    result.dirtyNodes=static_cast<std::uint32_t>(nodes.size());
    result.clusterIds=std::move(clusters);result.nodeIds=std::move(nodes);
    stats=std::move(result);return true;
}

const char* HierarchyBuildErrorMessage(HierarchyBuildError error) noexcept {
    switch(error) {
    case HierarchyBuildError::none: return "No error";
    case HierarchyBuildError::invalidFanout: return "Hierarchy fanout must be in [2,16]";
    case HierarchyBuildError::emptyClusters: return "Clustered mesh has no leaf clusters";
    case HierarchyBuildError::invalidClusterRange: return "Cluster ranges or local indices are invalid";
    case HierarchyBuildError::nonFiniteBounds: return "Cluster bounds contain non-finite or negative metrics";
    case HierarchyBuildError::invalidBounds: return "Cluster bounds are invalid";
    case HierarchyBuildError::tooManyReferences: return "Hierarchy exceeds 31-bit reference capacity";
    case HierarchyBuildError::numericOverflow: return "Conservative hierarchy bounds exceed finite float range";
    }
    return "Unknown hierarchy build error";
}

} // namespace black::mesh