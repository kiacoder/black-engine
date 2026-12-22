#include "fbx_skin_import.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <sstream>

namespace {
using Point=std::array<double,3>;
using Reference=std::array<std::array<Point,6>,3>;
bool close(double a,double b) {return std::abs(a-b)<5e-5;}
bool fail(const char* note,const std::string& error) {
    std::cerr<<note<<": "<<error<<'\n';return false;
}
bool verify(const black::FbxSkinSourceV1& source,const std::vector<black::DeformedSkinPartV1>& result,
            const std::array<Point,6>& expected,double& worst) {
    if(result.size()!=1||result[0].worldMesh.vertices.empty())return false;
    const auto& base=source.Parts()[0].bindMesh;
    const auto& mesh=result[0].worldMesh;
    if(mesh.indices!=base.indices||mesh.normals.size()!=mesh.vertices.size()||
       mesh.tangents.size()!=mesh.vertices.size()||mesh.texcoords0!=base.texcoords0||
       mesh.material!=base.material||!mesh.jointIndices.empty()||!mesh.jointWeights.empty()||
       !mesh.jointIndices1.empty()||!mesh.jointWeights1.empty())return false;
    for(const auto& p:expected) {
        double nearest=std::numeric_limits<double>::infinity();
        for(const auto& v:mesh.vertices)
            nearest=std::min(nearest,std::hypot(v.position[0]-p[0],v.position[1]-p[1],v.position[2]-p[2]));
        worst=std::max(worst,nearest);
        if(nearest>5e-5)return false;
    }
    for(const auto& v:mesh.vertices) {
        double nearest=std::numeric_limits<double>::infinity();
        for(const auto& p:expected)
            nearest=std::min(nearest,std::hypot(v.position[0]-p[0],v.position[1]-p[1],v.position[2]-p[2]));
        worst=std::max(worst,nearest);
        if(nearest>5e-5)return false;
    }
    for(std::size_t i=0;i<mesh.vertices.size();++i) {
        const auto& n=mesh.normals[i];const auto& t=mesh.tangents[i];
        if(!close(std::hypot(n[0],n[1],n[2]),1)||!close(std::hypot(t[0],t[1],t[2]),1)||
           !close(n[0]*t[0]+n[1]*t[1]+n[2]*t[2],0)||std::abs(t[3])!=1)return false;
    }
    return true;
}
bool run(const std::filesystem::path& path,const Reference& reference,double& worst) {
    using namespace black;
    FbxSkinSourceV1 source;
    std::string error;
    if(!source.Load(path.wstring(),error))return fail("FBX textured rig load",error);
    if(source.Parts().size()!=1||source.Skins().size()!=1||source.Skins()[0].joints.size()!=6||
       source.Clips().size()!=1||!close(source.Clips()[0].durationSeconds,.5))
        return fail("FBX imported rig cardinality",error);
    const auto& part=source.Parts()[0];const auto& mesh=part.bindMesh;
    if(part.morphTargets.size()!=2||part.nodeIndex>=source.RestMorphWeights().size()||
       mesh.jointIndices1.size()!=mesh.vertices.size()||mesh.jointWeights1.size()!=mesh.vertices.size()||
       !mesh.material||mesh.texcoords0.size()!=mesh.vertices.size())return fail("FBX streams missing",error);
    const auto& mat=*mesh.material;
    using horizon::ColorEncodingV1;
    if(mat.baseColor.rgba!=std::vector<std::uint8_t>{63,127,231,255}||
       mat.emissive.rgba!=std::vector<std::uint8_t>{252,42,19,255}||
       mat.normalMap.rgba!=std::vector<std::uint8_t>{128,64,255,255}||
       mat.baseColor.width!=1||mat.baseColor.height!=1||
       mat.baseColor.encoding!=ColorEncodingV1::SRGB||mat.emissive.encoding!=ColorEncodingV1::SRGB||
       mat.normalMap.encoding!=ColorEncodingV1::Linear)return fail("FBX exact decoded texture pixels",error);
    bool six=false;
    for(std::size_t i=0;i<mesh.vertices.size();++i) {
        unsigned positive=0;double sum=0;
        for(float w:mesh.jointWeights[i]){positive+=w>0;sum+=w;}
        for(float w:mesh.jointWeights1[i]){positive+=w>0;sum+=w;}
        if(!close(sum,1.))return fail("FBX joint normalization",error);
        six=six||positive==6;
    }
    if(!six)return fail("FBX dropped authored six-weight vertex",error);
    std::vector<DeformedSkinPartV1> result;
    for(std::size_t i=0;i<reference.size();++i) {
        MorphWeightsV1 weights;
        const double t=source.Clips()[0].durationSeconds*static_cast<double>(i)*.5;
        if(!source.SampleMorphWeights(0,t,weights,error)||weights[part.nodeIndex].size()!=2)
            return fail("FBX morph weight sample",error);
        const auto a=weights[part.nodeIndex][0],b=weights[part.nodeIndex][1];
        const std::array<double,3> smile{.2,.6,1},lift{0,.8,.4};
        if(!(close(a,smile[i])&&close(b,lift[i]))&&!(close(a,lift[i])&&close(b,smile[i]))) {
            std::cerr<<"weights "<<a<<" "<<b<<'\n';return false;
        }
        if(!source.SampleDeformed(0,t,result,error)||!verify(source,result,reference[i],worst))
            return fail("FBX Blender morph+skin point comparison",error);
    }
    // Invalid weights/time preserve last good result and owned source data.
    auto bad=source.RestMorphWeights();
    bad[part.nodeIndex][0]=std::numeric_limits<float>::quiet_NaN();
    if(source.DeformPose(source.RestPose(),bad,result,error)||error.empty()||
       !verify(source,result,reference.back(),worst))return fail("FBX invalid weight transaction",error);
    auto weights=source.RestMorphWeights();const auto previous=weights;
    if(source.SampleMorphWeights(0,100,weights,error)||weights!=previous||error.empty())
        return fail("FBX out-of-range morph transaction",error);
    const auto material=mesh.material;
    if(source.Load((path.parent_path()/"rig_bad_basis.fbx").wstring(),error)||error.empty()||
       source.Parts()[0].bindMesh.material!=material)return fail("FBX rejected normal map without tangent basis",error);
    if(source.Load((path.parent_path()/"rig_bad_path.fbx").wstring(),error)||
       error.find("traversal")==std::string::npos||source.Parts()[0].bindMesh.material!=material)
        return fail("FBX rejected parent path traversal",error);
    return true;
}
}
int main() {
    namespace fs=std::filesystem;
    const auto folder=fs::path(BLACK_ENGINE_SOURCE_DIR)/"tests/assets/interchange_fbx_skin_fidelity";
    auto read=[&](const char* name,Reference& truth){
        std::ifstream input(folder/name);
        if(!input)return false;
        std::array<std::array<bool,6>,3> seen{};
        std::string line;
        while(std::getline(input,line)) {
            if(line.empty()||line[0]=='#')continue;
            std::istringstream row(line);unsigned frame=0,id=0;Point point{};
            if(!(row>>frame>>id>>point[0]>>point[1]>>point[2])||(frame!=1&&frame!=7&&frame!=13)||id>=6)return false;
            const auto i=(frame-1)/6;
            if(seen[i][id])return false;
            seen[i][id]=true;truth[i][id]=point;
        }
        for(const auto& row:seen)if(!std::all_of(row.begin(),row.end(),[](bool x){return x;}))return false;
        return true;
    };
    Reference truth{};
    if(!read("blender_reference.tsv",truth))return EXIT_FAILURE;
    double worst=0;
    for(const auto* name:{"rig_embedded.fbx","rig_external.fbx"})
        if(!run(folder/name,truth,worst))return EXIT_FAILURE;
    Reference morphTruth{};
    if(!read("blender_morph_only_reference.tsv",morphTruth))return EXIT_FAILURE;
    black::FbxSkinSourceV1 morph;
    std::string error;
    if(!morph.Load((folder/"morph_only.fbx").wstring(),error)) {
        fail("FBX standalone morph load",error);return EXIT_FAILURE;
    }
    if(!morph.Skins().empty()||morph.Parts().size()!=1||morph.Parts()[0].skinIndex!=UINT32_MAX||
       !morph.Parts()[0].bindMesh.jointIndices.empty()||morph.Parts()[0].morphTargets.size()!=2||
       morph.Clips().size()!=1||!close(morph.Clips()[0].durationSeconds,.5)) {
        fail("FBX morph-only source must retain no authored skeleton",error);return EXIT_FAILURE;
    }
    double standaloneWorst=0;
    std::vector<black::DeformedSkinPartV1> result;
    for(std::size_t i=0;i<3;++i) {
        const double t=morph.Clips()[0].durationSeconds*static_cast<double>(i)*.5;
        if(!morph.SampleDeformed(0,t,result,error)||!verify(morph,result,morphTruth[i],standaloneWorst)) {
            fail("FBX standalone morph Blender point comparison",error);return EXIT_FAILURE;
        }
    }
    black::FbxSkinSourceV1 mixed;
    if(!mixed.Load((folder/"rig_mixed.fbx").wstring(),error)||mixed.Parts().size()!=2||
       mixed.Skins().size()!=1||mixed.Clips().size()!=1) {
        fail("FBX mixed rigid and skinned scene",error);return EXIT_FAILURE;
    }
    const auto rigid=std::find_if(mixed.Parts().begin(),mixed.Parts().end(),[](const auto& p) {
        return p.skinIndex==UINT32_MAX&&p.morphTargets.empty();
    });
    if(rigid==mixed.Parts().end()||!rigid->bindMesh.jointIndices.empty()||
       !mixed.RestMorphWeights()[rigid->nodeIndex].empty())return EXIT_FAILURE;
    const auto ri=static_cast<std::size_t>(rigid-mixed.Parts().begin());
    std::array<std::array<Point,3>,3> rigidTruth{};
    std::ifstream rigidReference(folder/"blender_rigid_reference.tsv");
    if(!rigidReference)return EXIT_FAILURE;
    std::string line;
    std::array<std::array<bool,3>,3> seen{};
    while(std::getline(rigidReference,line)) {
        if(line.empty()||line[0]=='#')continue;
        std::istringstream row(line);unsigned frame=0,id=0;Point point{};
        if(!(row>>frame>>id>>point[0]>>point[1]>>point[2])||
           (frame!=1&&frame!=7&&frame!=13)||id>=3||seen[(frame-1)/6][id])return EXIT_FAILURE;
        seen[(frame-1)/6][id]=true;rigidTruth[(frame-1)/6][id]=point;
    }
    double rigidWorst=0;
    for(std::size_t f=0;f<3;++f) {
        if(!mixed.SampleDeformed(0,mixed.Clips()[0].durationSeconds*.5*static_cast<double>(f),result,error)||
           result.size()!=2)return EXIT_FAILURE;
        const auto& mesh=result[ri].worldMesh;
        if(mesh.vertices.size()!=3||!mesh.jointIndices.empty()||mesh.indices.size()!=3||
           mesh.indices[0]!=rigid->bindMesh.indices[0]||
           mesh.indices[1]!=rigid->bindMesh.indices[2]||
           mesh.indices[2]!=rigid->bindMesh.indices[1])return EXIT_FAILURE;
        const auto& a=mesh.vertices[mesh.indices[0]].position;
        const auto& b=mesh.vertices[mesh.indices[1]].position;
        const auto& c=mesh.vertices[mesh.indices[2]].position;
        const auto& n=mesh.normals[mesh.indices[0]];
        const Point ab{b[0]-a[0],b[1]-a[1],b[2]-a[2]},ac{c[0]-a[0],c[1]-a[1],c[2]-a[2]};
        if((ab[1]*ac[2]-ab[2]*ac[1])*n[0]+(ab[2]*ac[0]-ab[0]*ac[2])*n[1]+
           (ab[0]*ac[1]-ab[1]*ac[0])*n[2]<=0.)return EXIT_FAILURE;
        for(std::size_t j=0;j<3;++j) {
            if(!seen[f][j])return EXIT_FAILURE;
            const auto& p=rigidTruth[f][j];
            double d=std::numeric_limits<double>::infinity();
            for(const auto& v:mesh.vertices)
                d=std::min(d,std::hypot(v.position[0]-p[0],v.position[1]-p[1],v.position[2]-p[2]));
            rigidWorst=std::max(rigidWorst,d);
            if(d>5e-5){fail("FBX rigid bone-parented Blender point comparison",error);return EXIT_FAILURE;}
        }
    }
    black::FbxCurveScheduleV1 schedule;
    if(!mixed.CurveSchedule(0,schedule,error)||schedule.events.size()<13||
       schedule.events.front().seconds!=0.||
       schedule.events.back().seconds!=mixed.Clips()[0].durationSeconds)return EXIT_FAILURE;
    for(std::size_t i=1;i<schedule.events.size();++i)
        if(schedule.events[i-1].seconds>=schedule.events[i].seconds)return EXIT_FAILURE;
    const auto count=schedule.events.size();
    if(mixed.CurveSchedule(1,schedule,error)||schedule.events.size()!=count||
       error.empty())return EXIT_FAILURE;
    black::FbxSkinSourceV1 step;
    if(!step.Load((folder.parent_path()/"interchange_motion"/"curve_schedule_ascii.fbx").wstring(),error)||
       step.Parts().size()!=1||!step.Skins().empty()||
       step.Parts()[0].skinIndex!=UINT32_MAX||!step.Parts()[0].morphTargets.empty()) {
        fail("FBX rigid-only animated triangle",error);return EXIT_FAILURE;
    }
    std::vector<black::DeformedSkinPartV1> initial;
    if(!step.SampleDeformed(0,0,initial,error)||initial.size()!=1)return EXIT_FAILURE;
    for(const auto& sample:{std::pair{.5,0.f},std::pair{1.,2.f},std::pair{1.5,4.f}}) {
        if(!step.SampleDeformed(0,sample.first,result,error)||result.size()!=1) {
            fail("FBX STEP rigid-only sample",error);return EXIT_FAILURE;
        }
        const auto& base=initial[0].worldMesh;
        const auto& mesh=result[0].worldMesh;
        if(mesh.vertices.size()!=base.vertices.size()||mesh.indices!=base.indices)return EXIT_FAILURE;
        for(std::size_t v=0;v<mesh.vertices.size();++v) {
            if(!close(mesh.vertices[v].position[0],base.vertices[v].position[0]+sample.second)||
               !close(mesh.vertices[v].position[1],base.vertices[v].position[1])||
               !close(mesh.vertices[v].position[2],base.vertices[v].position[2]))return EXIT_FAILURE;
        }
    }
    if(step.Load((folder.parent_path()/"interchange_motion"/"curve_vertex_alpha_ascii.fbx").wstring(),error)||
       error.find("nonopaque")==std::string::npos||step.Parts().size()!=1||
       !step.SampleDeformed(0,1,result,error)) {
        fail("FBX vertex alpha rejection and source transaction",error);return EXIT_FAILURE;
    }
    std::cout<<"Mixed mirrored rigid pendant reference max error "<<rigidWorst
             <<" m; authored curve events "<<count<<".\n";
    std::cout<<"Native FBX textured six-bone rig, six positive influences, two blend targets, "
             <<"embedded/external map parity and Blender position oracle passed. Max "<<worst<<" m; "
             <<"standalone transformed morph-only node max error "<<standaloneWorst<<" m.\n";
    return EXIT_SUCCESS;
}
