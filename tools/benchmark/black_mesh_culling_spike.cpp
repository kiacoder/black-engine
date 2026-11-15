#include "black_mesh_culling.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <vector>

namespace {
using Clock = std::chrono::steady_clock;
struct Variant {
    std::uint32_t fanout = 0;
    black::mesh::ClusterHierarchy hierarchy;
};

black::MeshData MakeGridSource(std::uint32_t side) {
    black::MeshData mesh;
    mesh.vertices.reserve(static_cast<std::size_t>(side+1)*(side+1));
    mesh.indices.reserve(static_cast<std::size_t>(side)*side*6);
    for (std::uint32_t y=0; y<=side; ++y)
        for (std::uint32_t x=0; x<=side; ++x) {
            const float z=0.12f*std::sin(static_cast<float>(x)*0.07f)*
                                std::cos(static_cast<float>(y)*0.05f);
            mesh.vertices.push_back({{static_cast<float>(x)-side*0.5f,
                                      static_cast<float>(y)-side*0.5f,z},{0.7f,0.8f,1.0f}});
        }
    for (std::uint32_t y=0; y<side; ++y)
        for (std::uint32_t x=0; x<side; ++x) {
            const std::uint32_t a=y*(side+1)+x,b=a+1,c=a+side+1,d=c+1;
            mesh.indices.insert(mesh.indices.end(),{a,b,d,a,d,c});
        }
    return mesh;
}

black::mesh::ClusterFrustum MakeFrustum(double minX,double minY,double minZ,
                                        double maxX,double maxY,double maxZ) {
    black::mesh::ClusterFrustum f{};
    const auto set=[&](int i,double x,double y,double z,double d) {
        f.planes[i].normal[0]=x;
        f.planes[i].normal[1]=y;
        f.planes[i].normal[2]=z;
        f.planes[i].distance=d;
    };
    set(0, 1, 0, 0,-minX); set(1,-1, 0, 0, maxX);
    set(2, 0, 1, 0,-minY); set(3, 0,-1, 0, maxY);
    set(4, 0, 0, 1,-minZ); set(5, 0, 0,-1, maxZ);
    return f;
}

double Milliseconds(Clock::time_point begin, Clock::time_point end) {
    return std::chrono::duration<double,std::milli>(end-begin).count();
}

bool MeasureFlat(const black::mesh::ClusteredMesh& mesh,
                 const black::mesh::ClusterFrustum& frustum,
                 double& elapsed, std::vector<std::uint32_t>& visible) {
    const auto begin=Clock::now();
    const auto result=black::mesh::CullClustersFlat(mesh,frustum,visible);
    const auto end=Clock::now();
    if (!result) return false;
    elapsed=Milliseconds(begin,end);
    return true;
}

bool MeasureHierarchy(const black::mesh::ClusteredMesh& mesh,
                      const black::mesh::ClusterHierarchy& hierarchy,
                      const black::mesh::ClusterFrustum& frustum,
                      double& elapsed, std::vector<std::uint32_t>& visible,
                      black::mesh::ClusterCullStats& stats) {
    const auto begin=Clock::now();
    const auto result=black::mesh::CullClustersHierarchy(mesh,hierarchy,frustum,visible);
    const auto end=Clock::now();
    if (!result) return false;
    elapsed=Milliseconds(begin,end);
    stats=result.stats;
    return true;
}

std::pair<double,double> P50Max(std::vector<double> samples) {
    std::sort(samples.begin(),samples.end());
    return {samples[samples.size()/2],samples.back()};
}
}

int main() {
    constexpr std::uint32_t side=512;
    constexpr std::uint32_t trianglesPerCluster=32;
    constexpr int warmups=3, measuredPairs=15;
    constexpr std::array<std::uint32_t,5> fanouts{2,3,4,8,16};

    const black::MeshData source=MakeGridSource(side);
    black::mesh::ClusteredMesh leaves;
    const auto clusterBuild=black::mesh::BuildClusters(
        source,leaves,{trianglesPerCluster,true});
    if (!clusterBuild) {
        std::cerr << "Spike-A cluster build failed: "
                  << black::mesh::ClusterBuildErrorMessage(clusterBuild.error) << '\n';
        return 2;
    }

    std::vector<Variant> variants;
    for (const auto fanout:fanouts) {
        Variant variant;
        variant.fanout=fanout;
        const auto built=black::mesh::BuildClusterHierarchy(leaves,variant.hierarchy,fanout);
        if (!built) {
            std::cerr << "Spike-B hierarchy build failed: "
                      << black::mesh::HierarchyBuildErrorMessage(built.error) << '\n';
            return 3;
        }
        variants.push_back(std::move(variant));
    }

    const auto frustum=MakeFrustum(-1,-1,-1,1,1,1);
    std::vector<std::uint32_t> oracle;
    double ignoredFlatMs=0.0;
    if (!MeasureFlat(leaves,frustum,ignoredFlatMs,oracle)) {
        std::cerr << "flat oracle failed\n";
        return 4;
    }
    for (const auto& variant:variants) {
        std::vector<std::uint32_t> visible;
        double ignoredMs=0.0;
        black::mesh::ClusterCullStats ignoredStats{};
        if (!MeasureHierarchy(leaves,variant.hierarchy,frustum,ignoredMs,visible,ignoredStats) ||
            visible!=oracle) {
            std::cerr << "hierarchy/flat oracle mismatch at fanout " << variant.fanout << '\n';
            return 5;
        }
    }

    std::array<std::vector<double>,fanouts.size()> flatSamples;
    std::array<std::vector<double>,fanouts.size()> hierarchySamples;
    std::array<std::vector<double>,fanouts.size()> pairedRatios;
    std::array<black::mesh::ClusterCullStats,fanouts.size()> lastStats{};

    // Each fanout gets its own flat-oracle measurement paired in the same
    // round. Order alternates per pair and fanout order rotates each round.
    for (int round=0; round<warmups+measuredPairs; ++round) {
        for (std::size_t step=0; step<variants.size(); ++step) {
            const std::size_t i=(step+static_cast<std::size_t>(round))%variants.size();
            std::vector<std::uint32_t> flatVisible,hierarchyVisible;
            double flatMs=0.0,hierarchyMs=0.0;
            black::mesh::ClusterCullStats stats{};
            const bool hierarchyFirst=((round+static_cast<int>(i))&1)!=0;
            const auto runFlat=[&] {
                return MeasureFlat(leaves,frustum,flatMs,flatVisible);
            };
            const auto runHierarchy=[&] {
                return MeasureHierarchy(leaves,variants[i].hierarchy,frustum,
                                        hierarchyMs,hierarchyVisible,stats);
            };
            const bool ok=hierarchyFirst
                ? runHierarchy() && runFlat()
                : runFlat() && runHierarchy();
            if (!ok || flatVisible!=hierarchyVisible || flatVisible!=oracle) {
                std::cerr << "paired oracle mismatch at fanout " << fanouts[i] << '\n';
                return 6;
            }
            if (round>=warmups) {
                flatSamples[i].push_back(flatMs);
                hierarchySamples[i].push_back(hierarchyMs);
                pairedRatios[i].push_back(hierarchyMs/flatMs);
                lastStats[i]=stats;
            }
        }
    }

    std::cout << std::fixed << std::setprecision(4)
        << "Black-Mesh Spike C — CPU reference frustum traversal benchmark\n"
        << "source_vertices=" << source.vertices.size()
        << " source_triangles=" << source.indices.size()/3
        << " spike_a_triangle_cap=" << trianglesPerCluster
        << " spike_a_leaves=" << leaves.clusters.size()
        << " warmup_pairs=" << warmups
        << " measured_pairs_per_fanout=" << measuredPairs
        << " method=paired flat-vs-hierarchy; alternating order; rotating fanouts\n"
        << "scope=CPU wall-clock only; no GPU compute, occlusion, or indirect draw\n"
        << "visible_clusters=" << oracle.size() << '\n';

    for (std::size_t i=0; i<variants.size(); ++i) {
        const auto [flatP50,flatMax]=P50Max(flatSamples[i]);
        const auto [treeP50,treeMax]=P50Max(hierarchySamples[i]);
        const auto [ratioP50,ratioMax]=P50Max(pairedRatios[i]);
        const auto& stats=lastStats[i];
        std::cout << "fanout=" << fanouts[i]
            << " nodes=" << variants[i].hierarchy.nodes.size()
            << " flat_p50_ms=" << flatP50 << " flat_max_ms=" << flatMax
            << " hierarchy_p50_ms=" << treeP50 << " hierarchy_max_ms=" << treeMax
            << " paired_hierarchy_over_flat_p50=" << ratioP50
            << " paired_ratio_max=" << ratioMax
            << " node_tests=" << stats.nodeTests
            << " rejected_nodes=" << stats.rejectedNodes
            << " leaf_tests=" << stats.leafTests
            << " rejected_leaves=" << stats.rejectedLeaves
            << " visible_leaves=" << stats.visibleLeaves
            << " oracle_match=1\n";
    }
    return 0;
}
