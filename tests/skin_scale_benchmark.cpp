#include "skin_scale_fixture.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <string_view>

namespace {
using namespace black;
using Clock = std::chrono::steady_clock;

using namespace black::test::skin_scale;

bool check(const MeshData& source,const MeshData& result,const std::vector<math::Mat4>& palette,std::size_t vertex,double& maximum) {
    if(source.vertices.size()!=result.vertices.size()||source.indices.size()!=result.indices.size()||
       result.normals.size()!=source.normals.size()||result.tangents.size()!=source.tangents.size()||
       !result.jointIndices.empty()||!result.jointWeights.empty())return false;
    const auto& original=source.vertices[vertex];
    const auto& actual=result.vertices[vertex];
    // Independent weighted-point calculation, not the matrix blending implementation.
    for(int axis=0;axis<3;++axis) {
        double expected=0, sum=0;
        for(std::size_t k=0;k<4;++k) {
            const auto& m=palette[source.jointIndices[vertex][k]];
            const double w=source.jointWeights[vertex][k];
            double point=m.at(3,axis);
            for(int i=0;i<3;++i)point+=static_cast<double>(original.position[i])*m.at(i,axis);
            expected+=w*point; sum+=w;
        }
        const double diff=std::abs(expected/sum-actual.position[axis]);
        if(!std::isfinite(diff)||diff>2e-5)return false;
        maximum=std::max(maximum,diff);
        if(original.color[axis]!=actual.color[axis]||!std::isfinite(result.normals[vertex][axis])||
           !std::isfinite(result.tangents[vertex][axis]))return false;
    }
    const auto& n=result.normals[vertex];
    const auto& t=result.tangents[vertex];
    const double nLen=std::hypot(n[0],n[1],n[2]);
    const double tLen=std::hypot(t[0],t[1],t[2]);
    const double dot=static_cast<double>(n[0])*t[0]+static_cast<double>(n[1])*t[1]+static_cast<double>(n[2])*t[2];
    return std::abs(nLen-1.)<2e-5&&std::abs(tLen-1.)<2e-5&&std::abs(dot)<2e-5&&t[3]==1.f;
}

bool run(const Scenario& s) {
    const auto mesh=makeMesh(s);
    std::vector<math::Mat4> palette(s.joints);
    std::vector<MeshData> output(s.characters);
    std::vector<double> times;
    double maxError=0, checksum=0;
    for(std::uint32_t frame=0;frame<=s.frames;++frame) {
        const auto start=Clock::now();
        for(std::uint32_t character=0;character<s.characters;++character) {
            fillPalette(palette,character,frame);
            std::string error;
            if(!DeformSkinMeshWorldV1(mesh,palette,output[character],error)){
                std::cerr<<s.name<<" deformation failed: "<<error<<'\n';return false;
            }
        }
        const double ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
        if(frame!=0)times.push_back(ms); // warm-up excluded
        for(std::uint32_t character=0;character<s.characters;++character) {
            fillPalette(palette,character,frame);
            const auto count=mesh.vertices.size();
            for(auto vertex:{std::size_t{0},count-1u,static_cast<std::size_t>((frame*233u+character*71u)%count)}) {
                if(!check(mesh,output[character],palette,vertex,maxError)){
                    std::cerr<<s.name<<" independent position/direction check failed\n";return false;
                }
                checksum+=output[character].vertices[vertex].position[0];
            }
            if(frame==s.frames && output[character].indices!=mesh.indices)return false;
        }
    }
    std::sort(times.begin(),times.end());
    const auto index95=(times.size()*95u+99u)/100u-1u;
    std::cout<<std::fixed<<std::setprecision(3)<<s.name
      <<" vertices_per_character="<<mesh.vertices.size()<<" joints="<<s.joints<<" characters="<<s.characters
      <<" frames="<<s.frames<<" frame_ms_p50="<<times[times.size()/2u]
      <<" frame_ms_p95="<<times[index95]<<" frame_ms_max="<<times.back()
      <<std::scientific<<" position_error_max="<<maxError<<" checksum="<<checksum<<'\n';
    return std::isfinite(checksum);
}
}

int main(int argc,char** argv) {
    const bool full=argc==2&&std::string_view(argv[1])=="--full";
    if(argc>2||(argc==2&&!full)){std::cerr<<"usage: skin_scale_benchmark [--full]\n";return 2;}
    const auto cases=Cases(full);
    for(const auto& s:cases)if(!run(s))return 1;
    return 0;
}
