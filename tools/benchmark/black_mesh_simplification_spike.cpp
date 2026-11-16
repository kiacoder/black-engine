#include "black_mesh_simplification.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace {
black::MeshData MakeGrid(std::uint32_t side) {
    black::MeshData mesh;
    mesh.vertices.reserve(static_cast<std::size_t>(side+1)*(side+1));
    mesh.indices.reserve(static_cast<std::size_t>(side)*side*6);
    for(std::uint32_t y=0;y<=side;++y)
        for(std::uint32_t x=0;x<=side;++x)
            mesh.vertices.push_back({{static_cast<float>(x),static_cast<float>(y),0.0f},{1,1,1}});
    for(std::uint32_t y=0;y<side;++y) for(std::uint32_t x=0;x<side;++x) {
        const auto a=y*(side+1)+x,b=a+1,c=a+side+1,d=c+1;
        mesh.indices.insert(mesh.indices.end(),{a,b,d,a,d,c});
    }
    return mesh;
}
double Percentile(const std::vector<double>& sorted,double p) {
    const auto index=static_cast<std::size_t>(p*static_cast<double>(sorted.size()-1));
    return sorted[index];
}
}

int main() {
    constexpr std::uint32_t side=24;
    constexpr std::uint32_t runs=7;
    const auto source=MakeGrid(side);
    black::mesh::SimplificationOptions options;
    options.targetTriangleCount=static_cast<std::uint32_t>(source.indices.size()/6);
    black::MeshData output;

    auto run=[&](double& milliseconds) {
        const auto start=std::chrono::steady_clock::now();
        const auto result=black::mesh::SimplifyMeshQem(source,output,options);
        const auto end=std::chrono::steady_clock::now();
        if(!result || !result.stats.targetReached) {
            std::cerr<<"Simplification failed: "
                     <<black::mesh::SimplificationErrorMessage(result.error)<<'\n';
            return false;
        }
        milliseconds=std::chrono::duration<double,std::milli>(end-start).count();
        return true;
    };

    double warmup=0.0;
    if(!run(warmup)) return EXIT_FAILURE;
    std::vector<double> samples;
    samples.reserve(runs);
    for(std::uint32_t i=0;i<runs;++i) {
        double elapsed=0.0;
        if(!run(elapsed)) return EXIT_FAILURE;
        samples.push_back(elapsed);
    }
    std::sort(samples.begin(),samples.end());
    std::cout<<"Black-Mesh CPU QEM simplification spike\n"
             <<"Input: "<<source.indices.size()/3<<" triangles, "
             <<source.vertices.size()<<" vertices\n"
             <<"Output: "<<output.indices.size()/3<<" triangles, "
             <<output.vertices.size()<<" vertices\n"
             <<"Reduction: "<<(100.0*(1.0-static_cast<double>(output.indices.size())/
                                      static_cast<double>(source.indices.size())))<<"%\n"
             <<"Runs: "<<runs<<" (one warmup)\n"
             <<"p50: "<<Percentile(samples,0.50)<<" ms\n"
             <<"p95: "<<Percentile(samples,0.95)<<" ms\n"
             <<"Note: CPU synthetic planar-grid microbenchmark; not a game-scene or GPU result.\n";
    return EXIT_SUCCESS;
}
