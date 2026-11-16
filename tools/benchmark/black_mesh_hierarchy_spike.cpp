#include "black_mesh_hierarchy.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <utility>
#include <vector>

namespace {
struct Sample {
    int run = 0;
    int round = 0;
    double elapsedMs = 0.0;
};
}

int main() {
    constexpr std::uint32_t side=256;
    constexpr int runBlocks=3, warmups=3, measured=15;
    constexpr std::array<std::uint32_t,5> fanouts{2,3,4,8,16};
    constexpr std::size_t defaultFanoutIndex=2; // fanout 4 is the API default
    constexpr std::size_t measuredCount=static_cast<std::size_t>(runBlocks*measured);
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

    std::array<std::vector<Sample>,fanouts.size()> samples;
    std::array<std::array<double,measuredCount>,fanouts.size()> pairedTimes{};
    std::array<black::mesh::ClusterHierarchy,fanouts.size()> final;
    for(auto& v:samples) v.reserve(static_cast<std::size_t>(runBlocks*(warmups+measured)));

    const std::size_t leafDataLogical=
        leaves.vertices.size()*sizeof(black::MeshVertex)+
        leaves.indices.size()*sizeof(std::uint16_t)+
        leaves.sourceTriangleIds.size()*sizeof(std::uint32_t);
    const std::size_t leafDataReserved=
        leaves.vertices.capacity()*sizeof(black::MeshVertex)+
        leaves.indices.capacity()*sizeof(std::uint16_t)+
        leaves.sourceTriangleIds.capacity()*sizeof(std::uint32_t);
    const std::size_t flatClusterDescriptors=leaves.clusters.size()*sizeof(black::mesh::MeshCluster);
    const std::size_t flatClusterDescriptorsReserved=leaves.clusters.capacity()*sizeof(black::mesh::MeshCluster);
    const std::size_t flatMetadataLogical=sizeof(black::mesh::ClusteredMesh)+flatClusterDescriptors;
    const std::size_t flatMetadataReserved=sizeof(black::mesh::ClusteredMesh)+flatClusterDescriptorsReserved;
    const std::size_t flatTotalLogical=leafDataLogical+flatMetadataLogical;
    const std::size_t flatTotalReserved=leafDataReserved+flatMetadataReserved;

    std::cout<<std::fixed<<std::setprecision(6)
        <<"Black-Mesh Spike B — bottom-up hierarchy fanout crossover benchmark\n"
        <<"vertices="<<mesh.vertices.size()<<" triangles="<<mesh.indices.size()/3
        <<" leaves="<<leaves.clusters.size()<<" run_blocks="<<runBlocks
        <<" warmups_per_run="<<warmups<<" measured_per_run="<<measured
        <<" measured_samples_per_fanout="<<measuredCount<<" pointer_bytes="<<sizeof(void*)
        <<" sizeof_node="<<sizeof(black::mesh::HierarchyNode)
        <<" sizeof_child="<<sizeof(black::mesh::HierarchyChild)
        <<" sizeof_flat_cluster="<<sizeof(black::mesh::MeshCluster)
        <<" sizeof_clustered_mesh="<<sizeof(black::mesh::ClusteredMesh)
        <<" sizeof_cluster_hierarchy="<<sizeof(black::mesh::ClusterHierarchy)<<'\n'
        <<"leaf_data_logical_bytes="<<leafDataLogical
        <<" leaf_data_reserved_bytes="<<leafDataReserved
        <<" flat_cluster_descriptors_logical_bytes="<<flatClusterDescriptors
        <<" flat_cluster_descriptors_reserved_bytes="<<flatClusterDescriptorsReserved
        <<" flat_metadata_logical_bytes="<<flatMetadataLogical
        <<" flat_metadata_reserved_bytes="<<flatMetadataReserved
        <<" flat_total_logical_bytes="<<flatTotalLogical
        <<" flat_total_reserved_bytes="<<flatTotalReserved<<'\n';

    // Every run block contains every fanout. The start index rotates and
    // direction alternates across block boundaries. Same-run/same-round
    // fanout-4 ratios are paired observations.
    for(int run=0;run<runBlocks;++run) {
        for(int round=0;round<warmups+measured;++round) {
            for(std::size_t step=0;step<fanouts.size();++step) {
                const int phase=run+round;
                const std::size_t idx=(phase&1)
                    ? (fanouts.size()-1-step+static_cast<std::size_t>(run*3+round/2))%fanouts.size()
                    : (step+static_cast<std::size_t>(run*3+round/2))%fanouts.size();
                black::mesh::ClusterHierarchy h;
                const auto begin=std::chrono::steady_clock::now();
                const auto result=black::mesh::BuildClusterHierarchy(leaves,h,fanouts[idx]);
                const auto end=std::chrono::steady_clock::now();
                if(!result) { std::cerr<<black::mesh::HierarchyBuildErrorMessage(result.error)<<'\n'; return 3; }
                const double elapsed=std::chrono::duration<double,std::milli>(end-begin).count();
                samples[idx].push_back({run,round,elapsed});
                if(round>=warmups)
                    pairedTimes[idx][static_cast<std::size_t>(run*measured+round-warmups)]=elapsed;
                final[idx]=std::move(h);
            }
        }
    }

    // Emit all warmup and measured observations after timing has stopped.
    for(std::size_t i=0;i<fanouts.size();++i) {
        for(const Sample& sample:samples[i]) {
            std::cout<<"sample,fanout="<<fanouts[i]
                <<",run="<<sample.run
                <<",phase="<<(sample.round<warmups?"warmup":"measured")
                <<",round="<<sample.round
                <<",elapsed_ms="<<sample.elapsedMs<<'\n';
        }
    }

    for(std::size_t i=0;i<fanouts.size();++i) {
        std::vector<double> sorted(pairedTimes[i].begin(),pairedTimes[i].end());
        std::sort(sorted.begin(),sorted.end());
        std::vector<double> pairedRatios;
        pairedRatios.reserve(measuredCount);
        for(std::size_t sample=0;sample<measuredCount;++sample) {
            const double baseline=pairedTimes[defaultFanoutIndex][sample];
            pairedRatios.push_back(baseline>0.0?pairedTimes[i][sample]/baseline:0.0);
        }
        std::sort(pairedRatios.begin(),pairedRatios.end());

        const auto& h=final[i];
        const std::size_t nodeLogical=h.nodes.size()*sizeof(black::mesh::HierarchyNode);
        const std::size_t childLogical=h.children.size()*sizeof(black::mesh::HierarchyChild);
        const std::size_t nodeReserved=h.nodes.capacity()*sizeof(black::mesh::HierarchyNode);
        const std::size_t childReserved=h.children.capacity()*sizeof(black::mesh::HierarchyChild);
        // sizeof(ClusterHierarchy) includes both vector headers, typed root,
        // fanout, and ABI padding. Reserved counts use vector capacities.
        const std::size_t hierarchyMetadataLogical=sizeof(black::mesh::ClusterHierarchy)+nodeLogical+childLogical;
        const std::size_t hierarchyMetadataReserved=sizeof(black::mesh::ClusterHierarchy)+nodeReserved+childReserved;
        const std::size_t hierarchyTotalLogical=flatTotalLogical+hierarchyMetadataLogical;
        const std::size_t hierarchyTotalReserved=flatTotalReserved+hierarchyMetadataReserved;
        const double metadataRatio=flatMetadataLogical
            ?static_cast<double>(hierarchyMetadataLogical)/flatMetadataLogical:0.0;
        const double totalOverheadPercent=flatTotalLogical
            ?100.0*static_cast<double>(hierarchyMetadataLogical)/flatTotalLogical:0.0;
        const double reservedMetadataRatio=flatMetadataReserved
            ?static_cast<double>(hierarchyMetadataReserved)/flatMetadataReserved:0.0;
        const float rootError=h.root.kind==black::mesh::HierarchyChildKind::node
            ?h.nodes[h.root.index].bounds.geometricError
            :leaves.clusters[h.root.index].bounds.geometricError;

        std::cout<<"fanout="<<fanouts[i]<<" nodes="<<h.nodes.size()
            <<" child_refs="<<h.children.size()
            <<" p50_ms="<<sorted[sorted.size()/2]
            <<" max_ms="<<sorted.back()
            <<" paired_p50_ratio_vs_fanout4="<<pairedRatios[pairedRatios.size()/2]
            <<" node_logical_bytes="<<nodeLogical
            <<" child_logical_bytes="<<childLogical
            <<" hierarchy_object_bytes="<<sizeof(black::mesh::ClusterHierarchy)
            <<" hierarchy_metadata_logical_bytes="<<hierarchyMetadataLogical
            <<" flat_metadata_logical_bytes="<<flatMetadataLogical
            <<" metadata_vs_flat="<<metadataRatio
            <<" flat_total_logical_bytes="<<flatTotalLogical
            <<" hierarchy_total_logical_bytes="<<hierarchyTotalLogical
            <<" total_delta_logical_bytes="<<hierarchyMetadataLogical
            <<" total_overhead_percent="<<totalOverheadPercent
            <<" node_reserved_bytes="<<nodeReserved
            <<" child_reserved_bytes="<<childReserved
            <<" hierarchy_metadata_reserved_bytes="<<hierarchyMetadataReserved
            <<" flat_metadata_reserved_bytes="<<flatMetadataReserved
            <<" reserved_metadata_vs_flat="<<reservedMetadataRatio
            <<" flat_total_reserved_bytes="<<flatTotalReserved
            <<" hierarchy_total_reserved_bytes="<<hierarchyTotalReserved
            <<" total_delta_reserved_bytes="<<hierarchyMetadataReserved
            <<" root_kind="<<(h.root.kind==black::mesh::HierarchyChildKind::node?"node":"leaf")
            <<" root_index="<<h.root.index<<" error="<<rootError<<'\n';
    }
    std::cout<<"method=3 run blocks; each block has 3 warmup and 15 measured rounds; every round runs all fanouts; "
                "start index rotates and direction alternates; p50 is the median of 45 measured observations; "
                "max is the largest of 45; paired ratio is the median of same-run/same-round elapsed/fanout4 elapsed.\n"
                "memory=logical sizes and vector capacities include C++ object headers; allocator metadata, "
                "heap fragmentation, serialization padding, GPU upload alignment and GPU residency excluded.\n"
                "geometry=hierarchy-only build time; Spike-A leaf build excluded; no renderer/GPU timing.\n";
    return 0;
}
