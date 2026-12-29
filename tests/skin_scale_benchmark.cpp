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

// Independent triangular-matrix solve for the USD per-joint normal
// policy. A reflected, sheared joint and zero-weight singular joint ensure
// that normal blending, handedness and admission remain distinct from LBS.
bool checkJointNormalPolicy() {
    MeshData mesh;
    mesh.vertices={{{0,0,0},{.3f,.6f,.9f}},{{1,0,2},{.3f,.6f,.9f}},{{0,1,0},{.3f,.6f,.9f}}};
    mesh.indices={0,1,2};
    mesh.normals.assign(3,{.577350269f,.577350269f,.577350269f});
    mesh.tangents.assign(3,{.707106781f,-.707106781f,0.f,1.f});
    mesh.jointIndices.assign(3,{0,1,2,2});
    mesh.jointWeights={{.75f,.25f,0,0},{.25f,.75f,0,0},{0,1,0,0}};
    mesh.jointInverseTransposeNormals=true;
    std::array<math::Mat4,3> palette{};
    palette[0].values={2,.5f,.25f,0,0,3,-.25f,0,0,0,4,0,1,0,2,1};
    palette[1].values={-4,.125f,-.125f,0,0,5,.75f,0,0,0,2,0,-1,2,0,1};
    palette[2].at(3,3)=1; // valid affine but singular, only zero-weight slots
    MeshData out;
    std::string error;
    const auto verify=[&] {
        if(!DeformSkinMeshWorldV1(mesh,palette,out,error)||
           out.indices!=mesh.indices||out.vertices.size()!=mesh.vertices.size()||
           out.normals.size()!=mesh.normals.size()||out.tangents.size()!=mesh.tangents.size()||
           !out.jointIndices.empty()||!out.jointWeights.empty()||
           !out.jointIndices1.empty()||!out.jointWeights1.empty()||
           out.jointInverseTransposeNormals||out.dualQuaternionSkinning)return false;
        for(std::size_t i=0;i<mesh.vertices.size();++i) {
            std::array<double,3> p{},n{},t{},diagonal{};
            const auto sum=[&](const MeshJointIndices& ids,const MeshJointWeights& weights) {
                for(std::size_t k=0;k<4;++k) {
                    const double w=weights[k];
                    if(w==0)continue;
                    const auto& m=palette[ids[k]];
                    // y = A^-1 n (column form) equals n^T A^-T
                    // in the renderer's row-vector convention.
                    const double nz=double(mesh.normals[i][2])/m.at(2,2);
                    const double ny=(mesh.normals[i][1]-m.at(1,2)*nz)/m.at(1,1);
                    const double nx=(mesh.normals[i][0]-m.at(0,1)*ny-m.at(0,2)*nz)/m.at(0,0);
                    const std::array<double,3> solved{nx,ny,nz};
                    for(int axis=0;axis<3;++axis) {
                        n[axis]+=w*solved[axis];
                        diagonal[axis]+=w*m.at(axis,axis);
                        double pt=m.at(3,axis),tg=0;
                        for(int row=0;row<3;++row) {
                            pt+=double(mesh.vertices[i].position[row])*m.at(row,axis);
                            tg+=double(mesh.tangents[i][row])*m.at(row,axis);
                        }
                        p[axis]+=w*pt;t[axis]+=w*tg;
                    }
                }
            };
            sum(mesh.jointIndices[i],mesh.jointWeights[i]);
            if(!mesh.jointIndices1.empty())sum(mesh.jointIndices1[i],mesh.jointWeights1[i]);
            const auto normalize=[](std::array<double,3>& v) {
                const double len=std::hypot(v[0],v[1],v[2]);
                for(auto& x:v)x/=len;
            };
            normalize(n);
            const double projection=t[0]*n[0]+t[1]*n[1]+t[2]*n[2];
            for(int axis=0;axis<3;++axis)t[axis]-=projection*n[axis];
            normalize(t);
            for(int axis=0;axis<3;++axis) {
                if(!(std::abs(p[axis]-out.vertices[i].position[axis])<2e-6)||
                   !(std::abs(n[axis]-out.normals[i][axis])<2e-6)||
                   !(std::abs(t[axis]-out.tangents[i][axis])<2e-6)||
                   out.vertices[i].color[axis]!=mesh.vertices[i].color[axis])return false;
            }
            if(out.tangents[i][3]!=(diagonal[0]*diagonal[1]*diagonal[2]<0?-1.f:1.f))return false;
        }
        return true;
    };
    if(!verify())return false;
    mesh.jointIndices1=mesh.jointIndices;
    mesh.jointWeights1=mesh.jointWeights;
    for(auto* stream:{&mesh.jointWeights,&mesh.jointWeights1})
        for(auto& weights:*stream)for(auto& w:weights)w*=.5f;
    if(!verify())return false;
    const auto previousNormals=out.normals;
    const auto previousTangents=out.tangents;
    const auto previousIndices=out.indices;
    // Introducing a nonzero singular influence invalidates the joint-normal
    // transform even though the other joints keep the blended matrix viable.
    mesh.jointWeights1[0][0]-=.125f;
    mesh.jointWeights1[0][2]=.125f;
    if(DeformSkinMeshWorldV1(mesh,palette,out,error)||error.empty()||
       out.normals!=previousNormals||out.tangents!=previousTangents||
       out.indices!=previousIndices||out.jointInverseTransposeNormals)return false;
    std::cout<<"PASS individual inverse-transpose normals (4/8 slots, nonuniform shear, reflection, unused/used singular joints)\n";
    return true;
}

bool run(const Scenario& s,bool jointNormals=false) {
    auto mesh=makeMesh(s);
    mesh.jointInverseTransposeNormals=jointNormals;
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
    if(!checkJointNormalPolicy()){std::cerr<<"Individual joint-normal policy regression failed\n";return 1;}
    const auto cases=Cases(full);
    for(const auto& s:cases)if(!run(s))return 1;
    if(!run({"joint-normal-palette",256,256,256,1,full?60u:3u},true))return 1;
    return 0;
}
