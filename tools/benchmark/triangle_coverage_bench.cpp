#include "black_mesh_triangle_coverage.h"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <numeric>
#include <random>
#include <stdexcept>
#include <vector>
using Clock=std::chrono::steady_clock;
using black::mesh::detail::ExactTriangleCoverage;
bool oldProof(const std::vector<std::uint32_t>& ids) {
    std::vector<std::uint8_t> seen(ids.size(),0u);
    for(auto id:ids) {
        if(id>=ids.size()||seen[id]) return false;
        seen[id]=1u;
    }
    return std::find(seen.begin(),seen.end(),0u)==seen.end();
}
bool newProof(const std::vector<std::uint32_t>& ids) {
    ExactTriangleCoverage seen(static_cast<std::uint32_t>(ids.size()));
    for(auto id:ids) if(!seen.Visit(id)) return false;
    return seen.Complete();
}
int main(){
    for(auto n:{1000003u,8000003u}){
        std::vector<std::uint32_t> ids(n);
        std::iota(ids.begin(),ids.end(),0u);
        for(int mode=0;mode<2;++mode){
            if(mode){ std::mt19937 rng(42); std::shuffle(ids.begin(),ids.end(),rng);}
            std::vector<double> a,b;
            auto run=[&](auto fn,auto& results){
                auto t=Clock::now();
                if(!fn(ids)) throw std::runtime_error("proof mismatch");
                results.push_back(std::chrono::duration<double,std::milli>(Clock::now()-t).count());
            };
            run(oldProof,a);run(newProof,b);a.clear();b.clear();
            for(int i=0;i<7;++i){
                if(i%2){run(newProof,b);run(oldProof,a);}
                else{run(oldProof,a);run(newProof,b);}
            }
            std::sort(a.begin(),a.end());std::sort(b.begin(),b.end());
            std::cout<<n<<" "<<(mode?"shuffled":"linear")<<" bytes "<<n<<" -> "<<ExactTriangleCoverage::WordCount(n)*8<<" median_ms "<<a[3]<<" -> "<<b[3]<<'\n';
        }
    }
}