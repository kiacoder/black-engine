#include "black_mesh_clusters.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <vector>

int main() {
    constexpr std::uint32_t side = 256;
    constexpr int warmupPairs = 3;
    constexpr int measuredPairs = 15;
    black::MeshData mesh;
    mesh.vertices.reserve(static_cast<std::size_t>(side+1)*(side+1));
    mesh.indices.reserve(static_cast<std::size_t>(side)*side*6);
    for (std::uint32_t y=0; y<=side; ++y)
        for (std::uint32_t x=0; x<=side; ++x) {
            const float z = 0.12f * std::sin(static_cast<float>(x)*0.07f) *
                                      std::cos(static_cast<float>(y)*0.05f);
            mesh.vertices.push_back({{static_cast<float>(x),static_cast<float>(y),z},{0.7f,0.8f,1.0f}});
        }
    for (std::uint32_t y=0; y<side; ++y) for (std::uint32_t x=0; x<side; ++x) {
        const std::uint32_t a=y*(side+1)+x, b=a+1, c=a+side+1, d=c+1;
        mesh.indices.insert(mesh.indices.end(), {a,b,d,a,d,c});
    }

    const std::size_t sourceBytes = mesh.vertices.size()*sizeof(black::MeshVertex) +
                                    mesh.indices.size()*sizeof(std::uint32_t);
    std::cout << std::fixed << std::setprecision(3)
              << "Black-Mesh Spike A — paired cluster size/order A/B\n"
              << "vertices=" << mesh.vertices.size() << " triangles=" << mesh.indices.size()/3
              << " warmup_pairs=" << warmupPairs << " measured_pairs=" << measuredPairs << '\n'
              << "source_bytes=" << sourceBytes << '\n';
    for (std::uint32_t limit : {32u,64u,126u}) {
        std::vector<double> sourceTimes, mortonTimes, ratios;
        black::mesh::ClusteredMesh sourceOutput, mortonOutput;
        auto run = [&](bool spatial, black::mesh::ClusteredMesh& output, double& elapsed) {
            const auto begin = std::chrono::steady_clock::now();
            const auto result = black::mesh::BuildClusters(mesh, output, {limit,spatial});
            const auto end = std::chrono::steady_clock::now();
            if (!result) {
                std::cerr << "cluster build failed: "
                          << black::mesh::ClusterBuildErrorMessage(result.error) << '\n';
                return false;
            }
            elapsed = std::chrono::duration<double,std::milli>(end-begin).count();
            return true;
        };
        for (int pair=0; pair<warmupPairs+measuredPairs; ++pair) {
            double sourceMs=0.0, mortonMs=0.0;
            const bool mortonFirst = (pair & 1) != 0;
            const bool ok = mortonFirst
                ? run(true,mortonOutput,mortonMs) && run(false,sourceOutput,sourceMs)
                : run(false,sourceOutput,sourceMs) && run(true,mortonOutput,mortonMs);
            if (!ok) return 2;
            if (pair >= warmupPairs) {
                sourceTimes.push_back(sourceMs);
                mortonTimes.push_back(mortonMs);
                ratios.push_back(mortonMs/sourceMs);
            }
        }
        auto summarize = [](std::vector<double>& v) {
            std::sort(v.begin(),v.end());
            return std::pair<double,double>{v[v.size()/2],v.back()};
        };
        const auto [sourceP50,sourceMax] = summarize(sourceTimes);
        const auto [mortonP50,mortonMax] = summarize(mortonTimes);
        const auto [ratioP50,ratioMax] = summarize(ratios);
        const std::size_t sourcePayload = sourceOutput.vertices.size()*sizeof(black::MeshVertex) +
                                          sourceOutput.indices.size()*sizeof(std::uint16_t);
        const std::size_t mortonPayload = mortonOutput.vertices.size()*sizeof(black::MeshVertex) +
                                          mortonOutput.indices.size()*sizeof(std::uint16_t);
        std::cout << "limit=" << limit << " clusters=" << mortonOutput.clusters.size()
                  << " source_p50_ms=" << sourceP50 << " source_max_ms=" << sourceMax
                  << " morton_p50_ms=" << mortonP50 << " morton_max_ms=" << mortonMax
                  << " paired_ratio_p50=" << ratioP50
                  << " source_bytes=" << sourcePayload << " morton_bytes=" << mortonPayload
                  << " source_vertex_dup=" << (static_cast<double>(sourceOutput.vertices.size())/mesh.vertices.size())
                  << " morton_vertex_dup=" << (static_cast<double>(mortonOutput.vertices.size())/mesh.vertices.size())
                  << " morton_bytes_delta=" << (static_cast<std::int64_t>(mortonPayload)-static_cast<std::int64_t>(sourceBytes))
                  << " error=0\n";
    }
    return 0;
}
