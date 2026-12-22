#include "fbx_skin_import.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string_view>

namespace {
using Point=std::array<double,3>;
using Reference=std::array<std::array<Point,6>,3>;
constexpr std::array<Point,6> Bind{{
    {{-.3,0,0}},{{.3,0,0}},{{-.3,1,0}},{{.3,1,0}},{{-.3,2,0}},{{.3,2,0}}
}};
constexpr double Tolerance=5e-5;
bool near(double a,double b) {return std::abs(a-b)<=Tolerance;}
bool equal(const float (&a)[3],const Point& b) {
    return near(a[0],b[0])&&near(a[1],b[1])&&near(a[2],b[2]);
}
std::size_t control(const black::MeshVertex& v) {
    const auto it=std::find_if(Bind.begin(),Bind.end(),[&](const Point& p){return equal(v.position,p);});
    return static_cast<std::size_t>(it-Bind.begin());
}
bool verify(const black::MeshData& bind,const std::vector<black::DeformedSkinPartV1>& output,
            const std::array<Point,6>& expected,double& worst) {
    if(output.size()!=1) return false;
    const auto& mesh=output[0].worldMesh;
    if(mesh.vertices.size()!=bind.vertices.size()||mesh.tangents.size()!=mesh.vertices.size()||
       mesh.normals.size()!=mesh.vertices.size()||mesh.indices!=bind.indices||
       !mesh.jointIndices.empty()||!mesh.jointWeights.empty()) return false;
    std::array<bool,6> matched{};
    for(std::size_t i=0;i<bind.vertices.size();++i) {
        const auto j=control(bind.vertices[i]);
        if(j>=matched.size()) return false;
        matched[j]=true;
        for(std::size_t k=0;k<3;++k)
            worst=std::max(worst,std::abs(mesh.vertices[i].position[k]-expected[j][k]));
        if(!equal(mesh.vertices[i].position,expected[j])||
           !near(mesh.normals[i][1],1.0)|| !near(mesh.normals[i][0],0)||
           !near(mesh.normals[i][2],0)) return false;
    }
    return std::all_of(matched.begin(),matched.end(),[](bool v){return v;});
}
}
int main() {
    namespace fs=std::filesystem;
    const auto fixture=fs::path(BLACK_ENGINE_SOURCE_DIR)/"tests/assets/interchange_fbx_skin";
    std::ifstream input(fixture/"blender_reference.tsv");
    if(!input) return EXIT_FAILURE;
    Reference truth{};
    std::array<std::array<bool,6>,3> seen{};
    std::string line;
    while(std::getline(input,line)) {
        if(line.empty()||line[0]=='#') continue;
        std::istringstream row(line);
        unsigned frame=0,id=0; Point p{};
        if(!(row>>frame>>id>>p[0]>>p[1]>>p[2])||(frame!=1&&frame!=7&&frame!=13)||id>=6)
            return EXIT_FAILURE;
        const auto i=(frame-1)/6;
        if(seen[i][id]) return EXIT_FAILURE;
        seen[i][id]=true;
        truth[i][id]=p;
    }
    for(const auto& row:seen)
        if(!std::all_of(row.begin(),row.end(),[](bool v){return v;})) return EXIT_FAILURE;

    black::FbxSkinSourceV1 rig;
    std::string error;
    if(!rig.Load((fixture/"ribbon.fbx").wstring(),error)) {
        std::cerr<<error<<'\n'; return EXIT_FAILURE;
    }
    if(rig.Skins().size()!=1||rig.Parts().size()!=1||rig.Clips().size()!=1||
       !near(rig.Clips()[0].durationSeconds,0.5)) return EXIT_FAILURE;
    const auto& skin=rig.Skins()[0];
    const auto& src=rig.Parts()[0];
    const auto& bind=src.bindMesh;
    if(skin.joints.size()!=2||skin.jointSourceIds.size()!=2||skin.clusters.size()!=2||
       skin.inverseBind.size()!=2||skin.clusters[0]==skin.clusters[1]||
       src.skinIndex!=0||bind.indices.size()!=12||bind.jointIndices.size()!=bind.vertices.size())
        return EXIT_FAILURE;
    for(std::size_t i=0;i<skin.joints.size();++i) {
        const auto node=skin.joints[i];
        if(node>=rig.RestPose().size()||skin.jointSourceIds[i]!=rig.RestPose()[node].sourceId||
           (rig.RestPose()[node].name!="Lower"&&rig.RestPose()[node].name!="Upper"))
            return EXIT_FAILURE;
    }
    for(std::size_t i=0;i<bind.vertices.size();++i) {
        const auto j=control(bind.vertices[i]);
        if(j>=Bind.size()) return EXIT_FAILURE;
        std::array<float,2> weight{};
        for(std::size_t k=0;k<4;++k) {
            if(bind.jointIndices[i][k]>=skin.joints.size()) return EXIT_FAILURE;
            const auto upper=rig.RestPose()[skin.joints[bind.jointIndices[i][k]]].name=="Upper";
            weight[upper?1:0]+=bind.jointWeights[i][k];
        }
        const float expectedLower=j<2?1.f:(j<4?.65f:0.f);
        if(!near(weight[0],expectedLower)||!near(weight[1],1.f-expectedLower)) return EXIT_FAILURE;
    }
    std::vector<black::DeformedSkinPartV1> world;
    double worst=0;
    if(!rig.DeformRest(world,error)||!verify(bind,world,truth[0],worst)) {
        std::cerr<<"FBX rest: "<<error<<'\n'; return EXIT_FAILURE;
    }
    const auto duration=rig.Clips()[0].durationSeconds;
    for(std::size_t i=0;i<truth.size();++i)
        if(!rig.SampleDeformed(0,duration*static_cast<double>(i)*.5,world,error)||
           !verify(bind,world,truth[i],worst)) {
            std::cerr<<"FBX animated key "<<i<<": "<<error<<'\n'; return EXIT_FAILURE;
        }
    if(rig.SampleDeformed(0,duration+1,world,error)||!verify(bind,world,truth.back(),worst))
        return EXIT_FAILURE;
    auto wrong=rig.RestPose(); std::swap(wrong[0].sourceId,wrong[1].sourceId);
    if(rig.DeformPose(wrong,world,error)||!verify(bind,world,truth.back(),worst))
        return EXIT_FAILURE;
    if(rig.Load((fixture/"unweighted.fbx").wstring(),error)||
       error.find("unweighted vertex")==std::string::npos||rig.Skins().size()!=1)
        return EXIT_FAILURE;
    if(!rig.SampleDeformed(0,duration,world,error)||!verify(rig.Parts()[0].bindMesh,world,truth.back(),worst))
        return EXIT_FAILURE;
    std::cout<<"Native FBX two-joint CPU LBS matches independent Blender rest and three animation keys. "
             <<"Max world position error: "<<worst<<" m. Transactional rejection passed.\n";
    return EXIT_SUCCESS;
}
