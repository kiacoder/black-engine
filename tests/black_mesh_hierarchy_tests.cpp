#include "black_mesh_hierarchy.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <set>
#include <vector>

namespace {
int failures=0;
void Check(bool ok,const char* message) {
    if(!ok) { std::cerr<<"FAIL: "<<message<<'\n'; ++failures; }
}
black::mesh::ClusteredMesh MakeLeaves(std::uint32_t count, float spacing=10.0f) {
    black::mesh::ClusteredMesh out;
    for(std::uint32_t i=0;i<count;++i) {
        black::mesh::MeshCluster c{};
        c.vertexOffset=static_cast<std::uint32_t>(out.vertices.size());
        c.indexOffset=static_cast<std::uint32_t>(out.indices.size());
        c.sourceTriangleOffset=static_cast<std::uint32_t>(out.sourceTriangleIds.size());
        c.vertexCount=3; c.indexCount=3; c.triangleCount=1;
        const float x=static_cast<float>(i)*spacing;
        out.vertices.push_back({{x,0,0},{1,1,1}});
        out.vertices.push_back({{x+1,0,0},{1,1,1}});
        out.vertices.push_back({{x,1,0},{1,1,1}});
        out.indices.insert(out.indices.end(),{0,1,2});
        out.sourceTriangleIds.push_back(i);
        c.bounds.min[0]=x; c.bounds.max[0]=x+1;
        c.bounds.min[1]=0; c.bounds.max[1]=1;
        c.bounds.min[2]=0; c.bounds.max[2]=0;
        c.bounds.sphereCenter[0]=x+0.5f; c.bounds.sphereCenter[1]=0.5f;
        c.bounds.sphereRadius=0.707107f;
        c.bounds.maxEdgeLength=1.414214f;
        c.bounds.geometricError=0;
        out.clusters.push_back(c);
    }
    return out;
}
bool Contains(const black::mesh::HierarchyBounds& b,const black::mesh::ClusterBounds& leaf) {
    for(int a=0;a<3;++a)
        if(b.min[a]>leaf.min[a] || b.max[a]<leaf.max[a]) return false;
    return true;
}
void AabbSphere(const black::mesh::ClusterBounds& b,float center[3],double& radius) {
    double radiusSq=0.0;
    for(int a=0;a<3;++a)
        center[a]=static_cast<float>((static_cast<double>(b.min[a])+b.max[a])*0.5);
    for(int a=0;a<3;++a) {
        const double lo=std::abs(static_cast<double>(center[a])-b.min[a]);
        const double hi=std::abs(static_cast<double>(b.max[a])-center[a]);
        const double farthest=(std::max)(lo,hi);
        radiusSq+=farthest*farthest;
    }
    radius=std::nextafter(std::sqrt(radiusSq),(std::numeric_limits<double>::infinity)());
}
}

int main() {
    using namespace black::mesh;
    auto leaves=MakeLeaves(37);
    black::MeshData sourceMesh;
    for(std::uint32_t tri=0;tri<24;++tri) {
        const float x=static_cast<float>(tri)*3.0f;
        const auto base=static_cast<std::uint32_t>(sourceMesh.vertices.size());
        sourceMesh.vertices.push_back({{x,0,0},{1,0,0}});
        sourceMesh.vertices.push_back({{x+1,0,0},{0,1,0}});
        sourceMesh.vertices.push_back({{x,1,0},{0,0,1}});
        sourceMesh.indices.insert(sourceMesh.indices.end(),{base,base+1,base+2});
    }
    ClusteredMesh builtLeaves;
    auto sourceBuild=BuildClusters(sourceMesh,builtLeaves,{4,true});
    ClusterHierarchy fromBuilder;
    auto hierarchyBuild=BuildClusterHierarchy(builtLeaves,fromBuilder,4);
    Check(static_cast<bool>(sourceBuild) && static_cast<bool>(hierarchyBuild),
          "Spike A output feeds the Spike B hierarchy");
    Check(fromBuilder.root.kind==HierarchyChildKind::node,
          "built mesh produces traversable internal root");
    auto inheritedErrorLeaves=MakeLeaves(5);
    inheritedErrorLeaves.clusters[1].bounds.geometricError=0.25f;
    inheritedErrorLeaves.clusters[4].bounds.geometricError=0.5f;
    ClusterHierarchy inheritedError;
    hierarchyBuild=BuildClusterHierarchy(inheritedErrorLeaves,inheritedError,2);
    Check(static_cast<bool>(hierarchyBuild) &&
          inheritedError.nodes[inheritedError.root.index].bounds.geometricError==0.5f,
          "hierarchy propagates maximum inherited error without adding merge error");

    for(std::uint32_t fanout : {2u,3u,4u,8u,16u}) {
        ClusterHierarchy h,again;
        auto r=BuildClusterHierarchy(leaves,h,fanout);
        Check(static_cast<bool>(r),"build hierarchy for fanout");
        Check(h.root.kind==HierarchyChildKind::node,"multi-leaf root is internal node");
        r=BuildClusterHierarchy(leaves,again,fanout);
        Check(static_cast<bool>(r) && h.nodes.size()==again.nodes.size() &&
              h.children.size()==again.children.size(),"deterministic hierarchy shape");
        Check(h.children.size()==again.children.size(),"deterministic child-reference count");
        for(std::size_t i=0;i<h.children.size() && i<again.children.size();++i)
            Check(h.children[i].index==again.children[i].index &&
                  h.children[i].kind==again.children[i].kind,"deterministic child references");

        std::set<std::uint32_t> reachedLeaves;
        std::vector<std::uint32_t> stack;
        stack.push_back(h.root.index);
        while(!stack.empty()) {
            const auto ni=stack.back(); stack.pop_back();
            Check(ni<h.nodes.size(),"node reference in range");
            if(ni>=h.nodes.size()) continue;
            const auto& node=h.nodes[ni];
            Check(node.childCount>=2 && node.childCount<=fanout,"node respects fanout");
            Check(static_cast<std::uint64_t>(node.firstChild)+node.childCount<=h.children.size(),"child span in range");
            Check(node.bounds.geometricError==0,"hierarchy does not invent geometric approximation error");
            Check(std::isfinite(node.bounds.sphereRadius) && node.bounds.sphereRadius>=0,"finite conservative parent sphere");
            Check(node.descendantClusterCount>0,"node has descendant leaves");
            for(std::uint32_t c=0;c<node.childCount;++c) {
                const auto child=h.children[node.firstChild+c];
                if(child.kind==HierarchyChildKind::cluster) {
                    Check(child.index<leaves.clusters.size(),"leaf ref in range");
                    Check(reachedLeaves.insert(child.index).second,"each leaf reached once");
                    Check(Contains(node.bounds,leaves.clusters[child.index].bounds),"parent AABB contains leaf AABB");
                    const auto& lb=leaves.clusters[child.index].bounds;
                    float leafCenter[3]{}; double leafRadius=0.0;
                    AabbSphere(lb,leafCenter,leafRadius);
                    double d2=0.0;
                    for(int a=0;a<3;++a) {
                        const double d=static_cast<double>(node.bounds.sphereCenter[a])-leafCenter[a];
                        d2+=d*d;
                    }
                    Check(node.bounds.maxChildSphereReach+1e-5f>=std::sqrt(d2)+leafRadius,
                          "leaf AABB-sphere reach is conservative");
                } else {
                    Check(child.index<ni,"bottom-up child node precedes parent");
                    if(child.index<h.nodes.size()) {
                        const auto& cb=h.nodes[child.index].bounds;
                        bool childContained=true;
                        for(int a=0;a<3;++a)
                            childContained=childContained && node.bounds.min[a]<=cb.min[a] && node.bounds.max[a]>=cb.max[a];
                        Check(childContained,"parent AABB contains child AABB");
                        double d2=0;
                        for(int a=0;a<3;++a) {
                            const double d=static_cast<double>(node.bounds.sphereCenter[a])-cb.sphereCenter[a];
                            d2+=d*d;
                        }
                        Check(node.bounds.maxChildSphereReach+1e-5f>=std::sqrt(d2)+cb.sphereRadius,
                              "child-sphere reach is conservative");
                    }
                    stack.push_back(child.index);
                }
            }
            for(std::uint32_t corner=0;corner<8;++corner) {
                double distanceSq=0.0;
                for(int axis=0;axis<3;++axis) {
                    const double p=(corner&(1u<<axis))?node.bounds.max[axis]:node.bounds.min[axis];
                    const double d=p-node.bounds.sphereCenter[axis];
                    distanceSq+=d*d;
                }
                Check(static_cast<double>(node.bounds.sphereRadius)>=std::sqrt(distanceSq),
                      "outward-rounded sphere encloses every AABB corner");
            }
        }
        Check(reachedLeaves.size()==leaves.clusters.size(),"all leaves reachable exactly once");
        if(h.root.kind==HierarchyChildKind::node)
            Check(h.nodes[h.root.index].descendantClusterCount==leaves.clusters.size(),"root descendant count exact");
    }

    ClusterHierarchy one;
    auto single=MakeLeaves(1);
    auto r=BuildClusterHierarchy(single,one,4);
    Check(static_cast<bool>(r) && one.nodes.empty() &&
          one.root.kind==HierarchyChildKind::cluster && one.root.index==0,
          "single leaf is its own root without unary node");

    auto degenerate=MakeLeaves(9,0.0f);
    for(auto& v:degenerate.vertices) { v.position[0]=4; v.position[1]=-2; v.position[2]=7; }
    for(auto& c:degenerate.clusters) {
        for(int a=0;a<3;++a) c.bounds.min[a]=c.bounds.max[a]=c.bounds.sphereCenter[a]=(a==0?4.0f:(a==1?-2.0f:7.0f));
        c.bounds.sphereRadius=0;
    }
    ClusterHierarchy degenerateHierarchy;
    r=BuildClusterHierarchy(degenerate,degenerateHierarchy,3);
    Check(static_cast<bool>(r),"degenerate zero-area clusters accepted");
    if(r && degenerateHierarchy.root.kind==HierarchyChildKind::node) {
        const auto& b=degenerateHierarchy.nodes[degenerateHierarchy.root.index].bounds;
        Check(b.sphereRadius>=0 && b.sphereCenter[0]==4 && b.sphereCenter[1]==-2 && b.sphereCenter[2]==7,
              "degenerate hierarchy has finite point bounds");
    }

    auto disconnected=MakeLeaves(12,1000000.0f);
    ClusterHierarchy disconnectedHierarchy;
    r=BuildClusterHierarchy(disconnected,disconnectedHierarchy,4);
    Check(static_cast<bool>(r),"widely disconnected leaves accepted");
    if(r && disconnectedHierarchy.root.kind==HierarchyChildKind::node)
        Check(disconnectedHierarchy.nodes[disconnectedHierarchy.root.index].bounds.max[0]-
              disconnectedHierarchy.nodes[disconnectedHierarchy.root.index].bounds.min[0]>10000000.0f,
              "disconnected root encloses all distant components");

    auto extreme=MakeLeaves(3,1.0f);
    const float huge=1.0e30f;
    for(std::size_t i=0;i<extreme.clusters.size();++i) {
        auto& c=extreme.clusters[i];
        const float x=huge+static_cast<float>(i)*1.0e24f;
        c.bounds.min[0]=x; c.bounds.max[0]=x+1.0e24f; c.bounds.sphereCenter[0]=x+5.0e23f;
        c.bounds.min[1]=-huge; c.bounds.max[1]=-huge+1.0e24f; c.bounds.sphereCenter[1]=-huge+5.0e23f;
        c.bounds.min[2]=0; c.bounds.max[2]=1.0e24f; c.bounds.sphereCenter[2]=5.0e23f;
        c.bounds.sphereRadius=9.0e23f;
        auto& v0=extreme.vertices[c.vertexOffset+0];
        auto& v1=extreme.vertices[c.vertexOffset+1];
        auto& v2=extreme.vertices[c.vertexOffset+2];
        v0.position[0]=c.bounds.min[0]; v0.position[1]=c.bounds.min[1]; v0.position[2]=c.bounds.min[2];
        v1.position[0]=c.bounds.max[0]; v1.position[1]=c.bounds.min[1]; v1.position[2]=c.bounds.min[2];
        v2.position[0]=c.bounds.min[0]; v2.position[1]=c.bounds.max[1]; v2.position[2]=c.bounds.max[2];
    }
    ClusterHierarchy extremeHierarchy;
    r=BuildClusterHierarchy(extreme,extremeHierarchy,3);
    Check(static_cast<bool>(r),"large finite coordinate range accepted with double intermediates");

    ClusterHierarchy bad;
    auto overflow=MakeLeaves(2);
    for(std::size_t i=0;i<overflow.clusters.size();++i) {
        auto& c=overflow.clusters[i];
        c.bounds.min[0]=-3.0e38f; c.bounds.max[0]=3.0e38f;
        c.bounds.min[1]=-3.0e38f; c.bounds.max[1]=3.0e38f;
        c.bounds.min[2]=-3.0e38f; c.bounds.max[2]=3.0e38f;
        c.bounds.sphereCenter[0]=c.bounds.sphereCenter[1]=c.bounds.sphereCenter[2]=0;
        c.bounds.sphereRadius=3.0e38f;
        for(std::uint32_t v=0;v<c.vertexCount;++v)
            for(int a=0;a<3;++a) overflow.vertices[c.vertexOffset+v].position[a]=(v==1?3.0e38f:-3.0e38f);
    }
    r=BuildClusterHierarchy(overflow,bad,2);
    Check(r.error==HierarchyBuildError::numericOverflow,"reject unrepresentable conservative parent sphere");

    r=BuildClusterHierarchy(leaves,bad,1);
    Check(r.error==HierarchyBuildError::invalidFanout && bad.nodes.empty() && bad.children.empty(),
          "reject invalid fanout and leave output empty transactionally");
    r=BuildClusterHierarchy(leaves,bad,17);
    Check(r.error==HierarchyBuildError::invalidFanout,"reject fanout above sixteen");
    ClusteredMesh empty;
    r=BuildClusterHierarchy(empty,bad,4);
    Check(r.error==HierarchyBuildError::emptyClusters,"reject empty leaves");
    auto invalid=leaves;
    invalid.clusters[2].bounds.min[0]=std::numeric_limits<float>::quiet_NaN();
    r=BuildClusterHierarchy(invalid,bad,4);
    Check(r.error==HierarchyBuildError::nonFiniteBounds,"reject NaN bounds");
    invalid=leaves; invalid.clusters[2].bounds.min[0]=invalid.clusters[2].bounds.max[0]+1.0f;
    r=BuildClusterHierarchy(invalid,bad,4);
    Check(r.error==HierarchyBuildError::invalidBounds,"reject inverted AABB");
    invalid=leaves; invalid.vertices[invalid.clusters[0].vertexOffset].position[1]=std::numeric_limits<float>::infinity();
    r=BuildClusterHierarchy(invalid,bad,4);
    Check(r.error==HierarchyBuildError::nonFiniteBounds,"reject non-finite leaf vertex");
    invalid=leaves; invalid.clusters[0].vertexOffset=UINT32_MAX;
    r=BuildClusterHierarchy(invalid,bad,4);
    Check(r.error==HierarchyBuildError::invalidClusterRange,"reject out-of-range leaf spans");
    invalid=leaves; invalid.indices[invalid.clusters[0].indexOffset]=
        static_cast<std::uint16_t>(invalid.clusters[0].vertexCount);
    r=BuildClusterHierarchy(invalid,bad,4);
    Check(r.error==HierarchyBuildError::invalidClusterRange,"reject out-of-range cluster-local indices");
    invalid=leaves; invalid.sourceTriangleIds[invalid.clusters[0].sourceTriangleOffset]=UINT32_MAX;
    r=BuildClusterHierarchy(invalid,bad,4);
    Check(r.error==HierarchyBuildError::invalidClusterRange,"reject out-of-range source-triangle provenance");
    invalid=leaves; invalid.clusters[0].bounds.geometricError=-0.25f;
    r=BuildClusterHierarchy(invalid,bad,4);
    Check(r.error==HierarchyBuildError::nonFiniteBounds,"reject negative inherited error bounds");
    invalid=leaves; invalid.clusters[0].bounds.sphereRadius=-1.0f;
    r=BuildClusterHierarchy(invalid,bad,4);
    Check(r.error==HierarchyBuildError::nonFiniteBounds,"reject negative leaf sphere radius");

    ClusterHierarchy preserved;
    r=BuildClusterHierarchy(leaves,preserved,3);
    const auto preservedNodeCount=preserved.nodes.size();
    const auto preservedChildCount=preserved.children.size();
    const auto preservedRoot=preserved.root;
    const auto preservedFanout=preserved.fanout;
    r=BuildClusterHierarchy(leaves,preserved,1);
    Check(r.error==HierarchyBuildError::invalidFanout &&
          preserved.nodes.size()==preservedNodeCount &&
          preserved.children.size()==preservedChildCount &&
          preserved.root.index==preservedRoot.index && preserved.root.kind==preservedRoot.kind &&
          preserved.fanout==preservedFanout,
          "failed rebuild preserves the previously published hierarchy");
    invalid=leaves; invalid.clusters[1].bounds.min[0]=std::numeric_limits<float>::quiet_NaN();
    r=BuildClusterHierarchy(invalid,preserved,4);
    Check(r.error==HierarchyBuildError::nonFiniteBounds &&
          preserved.nodes.size()==preservedNodeCount && preserved.children.size()==preservedChildCount &&
          preserved.root.index==preservedRoot.index && preserved.root.kind==preservedRoot.kind,
          "invalid input does not partially publish or erase the previous hierarchy");

    // BEP005: preserve a fixed partition while changing only positions.
    // Compare every vertex and bound with a complete rebuild of the same
    // partition (spatialSort=false so the triangle grouping stays fixed).
    black::MeshData refitSource;
    constexpr unsigned side=600;
    for(unsigned y=0;y<=side;++y)for(unsigned x=0;x<=side;++x)
        refitSource.vertices.push_back({{float(x),float(y),.1f*std::sin(float(x+y))},{1,1,1}});
    for(unsigned y=0;y<side;++y)for(unsigned x=0;x<side;++x){
        const unsigned a=y*(side+1)+x,b=a+1,c=a+side+1,d=c+1;
        refitSource.indices.insert(refitSource.indices.end(),{a,b,d,a,d,c});
    }
    ClusteredMesh refitLeaves;
    ClusterHierarchy refitHierarchy;
    Check(bool(BuildClusters(refitSource,refitLeaves,{64,false,true})),"BEP005 initial partition");
    Check(bool(BuildClusterHierarchy(refitLeaves,refitHierarchy,4)),"BEP005 initial hierarchy");
    ClusterRefitIndexV1 refitIndex;
    auto clock=std::chrono::steady_clock::now();
    Check(BuildClusterRefitIndexV1(refitSource,refitLeaves,refitHierarchy,refitIndex),"BEP005 provenance index");
    const double indexMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-clock).count();
    const auto originalIndices=refitLeaves.indices;
    const auto originalIds=refitLeaves.sourceTriangleIds;
    std::vector<std::uint32_t> dirty;
    for(unsigned y=280;y<300;++y)for(unsigned x=280;x<300;++x)dirty.push_back(y*(side+1)+x);
    double updateMs=0,rebuildMs=0;
    ClusterRefitStatsV1 refitStats{};
    for(int frame=0;frame<4;++frame){
        for(auto id:dirty){
            refitSource.vertices[id].position[0]=float(id%(side+1))+.2f*frame;
            refitSource.vertices[id].position[2]=.1f*std::sin(float(id))+.3f*frame;
        }
        clock=std::chrono::steady_clock::now();
        Check(RefitClusterPositionsV1(refitSource,refitIndex,dirty,refitLeaves,refitHierarchy,refitStats),"BEP005 incremental refit");
        updateMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-clock).count();
        ClusteredMesh expected;ClusterHierarchy expectedHierarchy;
        clock=std::chrono::steady_clock::now();
        Check(bool(BuildClusters(refitSource,expected,{64,false,true}))&&
              bool(BuildClusterHierarchy(expected,expectedHierarchy,4)),"BEP005 independent full rebuild");
        rebuildMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-clock).count();
        bool same=refitLeaves.indices==originalIndices&&refitLeaves.sourceTriangleIds==originalIds&&
            refitLeaves.indices==expected.indices&&refitLeaves.vertices.size()==expected.vertices.size()&&
            refitLeaves.clusters.size()==expected.clusters.size()&&refitHierarchy.nodes.size()==expectedHierarchy.nodes.size();
        if(same)for(std::size_t i=0;i<refitLeaves.vertices.size();++i)
            same&=std::memcmp(&refitLeaves.vertices[i],&expected.vertices[i],sizeof(black::MeshVertex))==0;
        if(same)for(std::size_t i=0;i<refitLeaves.clusters.size();++i)
            same&=std::memcmp(&refitLeaves.clusters[i].bounds,&expected.clusters[i].bounds,sizeof(ClusterBounds))==0;
        if(same)for(std::size_t i=0;i<refitHierarchy.nodes.size();++i)
            same&=std::memcmp(&refitHierarchy.nodes[i].bounds,&expectedHierarchy.nodes[i].bounds,sizeof(HierarchyBounds))==0;
        Check(same,"BEP005 full geometry and bounds exact against fixed-partition rebuild");
    }
    Check(refitStats.dirtyClusters>0&&refitStats.dirtyClusters<refitLeaves.clusters.size(),"BEP005 sparse dirty leaves");
    Check(refitStats.dirtyNodes>0&&refitStats.dirtyNodes<refitHierarchy.nodes.size(),"BEP005 sparse dirty ancestors");
    auto badDirty=dirty;badDirty.push_back(UINT32_MAX);
    const auto previousRoot=refitHierarchy.nodes.back().bounds;
    Check(!RefitClusterPositionsV1(refitSource,refitIndex,badDirty,refitLeaves,refitHierarchy,refitStats)&&
        std::memcmp(&previousRoot,&refitHierarchy.nodes.back().bounds,sizeof(previousRoot))==0,
        "BEP005 invalid dirty index rejected before mutation");
    std::cout<<"BEP005 triangles="<<refitSource.indices.size()/3<<" clusters="<<refitLeaves.clusters.size()
        <<" nodes="<<refitHierarchy.nodes.size()<<" dirty_source="<<dirty.size()
        <<" dirty_clusters="<<refitStats.dirtyClusters<<" dirty_nodes="<<refitStats.dirtyNodes
        <<" updated_vertices="<<refitStats.updatedVertices<<" index_ms="<<indexMs
        <<" mean_refit_ms="<<updateMs/4<<" mean_rebuild_ms="<<rebuildMs/4<<"\n";
    std::cout<<(failures?"Black-Mesh hierarchy tests FAILED\n":"Black-Mesh hierarchy tests passed\n");
    return failures?EXIT_FAILURE:EXIT_SUCCESS;
}