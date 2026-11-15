#include "black_mesh_hierarchy.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <vector>

int main() {
    constexpr std::uint32_t side=256;
    constexpr int warmups=3, measured=15;
    constexpr std::array<std::uint32_t,5> fanouts{2,3,4,8,16};
    black::MeshData mesh;
    mesh.vertices.reserve(static_cast<std::size_t>(side+1)*(side+1));
    mesh.indices.reserve(static_cast<std::size_t>(side)*side*6);
    for(std::uint32_t y=0;y<=side;++y)
        for(std::uint32_t x=0;x<=side;++x) {
            const float z=0.12f*std::sin(static_cast<float>(x)*0.07f)*
                                std::cos(static_cast<float>(y)*0.05f);
            mesh.vertices.push_back({{static_cast<float>(x),static_cast<float>(y),z},{0.7f,0.8f,1.0f}});
        }
    for(std::uint32_t y=0;y<side;++y) for(std::uint32_t x=0;x<side;++x) {
        const std::uint32_t a=y*(side+1)+x,b=a+1,c=a+side+1,d=c+1;
        mesh.indices.insert(mesh.indices.end(),{a,b,d,a,d,c});
    }
    black::mesh::ClusteredMesh leaves;
    const auto built=black::mesh::BuildClusters(mesh,leaves);
    if(!built) { std::cerr<<black::mesh::ClusterBuildErrorMessage(built.error)<<'\n'; return 2; }

    std::array<std::vector<double>,fanouts.size()> samples;
    std::array<black::mesh::ClusterHierarchy,fanouts.size()> final;
    const std::size_t flatBytes=leaves.clusters.size()*sizeof(black::mesh::MeshCluster);
    const std::size_t leafPayload=leaves.vertices.size()*sizeof(black::MeshVertex)+
        leaves.indices.size()*sizeof(std::uint16_t)+
        leaves.sourceTriangleIds.size()*sizeof(std::uint32_t);
    std::cout<<std::fixed<<std::setprecision(3)
        <<"Black-Mesh Spike B — bottom-up hierarchy fanout A/B\n"
        <<"vertices="<<mesh.vertices.size()<<" triangles="<<mesh.indices.size()/3
        <<" leaves="<<leaves.clusters.size()<<" warmup_rounds="<<warmups
        <<" measured_rounds="<<measured<<" sizeof_node="<<sizeof(black::mesh::HierarchyNode)
        <<" sizeof_child="<<sizeof(black::mesh::HierarchyChild)
        <<" sizeof_flat_cluster="<<sizeof(black::mesh::MeshCluster)<<'\n'
        <<"leaf_payload_bytes="<<leafPayload<<" flat_cluster_metadata_bytes="<<flatBytes<<'\n';

    for(int round=0;round<warmups+measured;++round) {
        // Rotate order each round and alternate direction to reduce systematic
        // thermal/cache/order bias between fanout configurations.
        for(std::size_t step=0;step<fanouts.size();++step) {
            const std::size_t idx=(round&1)
                ? (fanouts.size()-1-step+static_cast<std::size_t>(round/2))%fanouts.size()
                : (step+static_cast<std::size_t>(round/2))%fanouts.size();
            black::mesh::ClusterHierarchy h;
            const auto begin=std::chrono::steady_clock::now();
            const auto result=black::mesh::BuildClusterHierarchy(leaves,h,fanouts[idx]);
            const auto end=std::chrono::steady_clock::now();
            if(!result) { std::cerr<<black::mesh::HierarchyBuildErrorMessage(result.error)<<'\n'; return 3; }
            if(round>=warmups) samples[idx].push_back(std::chrono::duration<double,std::milli>(end-begin).count());
            final[idx]=std::move(h);
        }
    }
    for(std::size_t i=0;i<fanouts.size();++i) {
        auto& v=samples[i];
        std::sort(v.begin(),v.end());
        const double p50=v[v.size()/2], maximum=v.back();
        const auto& h=final[i];
        const std::size_t nodeBytes=h.nodes.size()*sizeof(black::mesh::HierarchyNode);
        const std::size_t childBytes=h.children.size()*sizeof(black::mesh::HierarchyChild);
        const std::size_t rootBytes=sizeof(h.root)+sizeof(h.fanout);
        const std::size_t hierarchyMetadata=nodeBytes+childBytes+rootBytes;
        const std::size_t flatTotal=leafPayload+flatBytes;
        // Leaf descriptors remain resident; hierarchy references them rather
        // than replacing their geometry or metadata.
        const std::size_t hierarchyTotal=flatTotal+hierarchyMetadata;
        std::cout<<"fanout="<<fanouts[i]<<" nodes="<<h.nodes.size()
            <<" child_refs="<<h.children.size()<<" p50_ms="<<p50<<" max_ms="<<maximum
            <<" node_bytes="<<nodeBytes<<" child_bytes="<<childBytes<<" root_bytes="<<rootBytes
            <<" hierarchy_metadata_bytes="<<hierarchyMetadata
            <<" flat_metadata_bytes="<<flatBytes
            <<" metadata_vs_flat="<<(flatBytes?static_cast<double>(hierarchyMetadata)/flatBytes:0.0)
            <<" flat_total_bytes="<<flatTotal<<" hierarchy_total_bytes="<<hierarchyTotal
            <<" total_delta_bytes="<<hierarchyTotal-flatTotal
            <<" root_kind="<<(h.root.kind==black::mesh::HierarchyChildKind::node?"node":"leaf")
            <<" root_index="<<h.root.index<<" error=0\n";
    }
    return 0;
}