#include "gltf_motion_import.h"
#include "gltf_import.h"
#include <cmath>
#include <chrono>
#include <fstream>
#include <iterator>
#include <string>
#include <filesystem>
#include <iostream>
#include <limits>

namespace {
bool near(float actual,float expected) {return std::abs(actual-expected)<1e-4f;}
int failures=0;
void check(bool result,const char* label) {
    if(!result) {std::cerr<<"FAIL: "<<label<<'\n';++failures;}
}
}
int main() {
    const auto root=std::filesystem::path(BLACK_ENGINE_SOURCE_DIR)/"tests/assets/interchange_motion";
    for(const auto file:{"motion.gltf","motion.glb"}) {
        black::GltfMotionSourceV1 motion;
        std::string error;
        check(motion.Load((root/file).wstring(),error),"load");
        if(motion.RestPose().size()!=3||motion.Clips().size()!=3) {std::cerr<<error<<'\n';++failures;continue;}
        check(motion.RestPose()[0].parentIndex==1&&motion.RestPose()[0].mesh,"child source identity");
        check(near(motion.RestPose()[0].world.at(3,0),1),"rest child");
        check(motion.Clips()[0].durationSeconds==2,"duration");
        std::vector<black::ImportedMotionNodeV1> pose;
        check(motion.Sample(0,0,pose,error),"sample start");
        if(pose.size()!=3) {++failures;continue;}
        check(near(pose[0].world.at(3,0),1)&&near(pose[0].world.at(0,0),1),"start");
        check(motion.Sample(0,1,pose,error),"sample midpoint");
        check(near(pose[1].world.at(3,0),2)&&near(pose[0].world.at(3,0),3),"parent interpolation");
        check(near(pose[0].world.at(3,1),1.5f),"time-scaled cubic tangent");
        check(near(pose[0].world.at(0,0),0)&&near(pose[0].world.at(0,1),1),"rotation midpoint slerp");
        check(near(pose[2].world.at(3,0),7),"unanimated matrix retained");
        check(motion.Sample(0,2,pose,error),"sample end");
        check(near(pose[0].world.at(3,0),5)&&near(pose[0].world.at(3,1),2),"end translation");
        check(near(pose[0].world.at(0,0),-2)&&near(pose[0].geometryWorld.at(1,1),-2),"step end and geometry matrix");
        check(motion.Sample(1,1,pose,error),"shortest arc clip");
        check(near(pose[0].world.at(0,0),0.70710678f)&&near(pose[0].world.at(0,1),0.70710678f),
              "antipodal sign uses shortest rotation path");
        check(motion.Sample(2,1,pose,error),"cubic quaternion clip");
        check(near(pose[0].world.at(0,0),0)&&near(pose[0].world.at(0,1),1),
              "cubic rotation normalized");
        check(motion.Sample(0,2,pose,error),"resample first clip");
        const auto saved=pose[0].world.values;
        check(!motion.Sample(0,-1,pose,error)&&pose[0].world.values==saved,"negative time transactional");
        check(!motion.Sample(0,std::numeric_limits<double>::quiet_NaN(),pose,error)&&pose[0].world.values==saved,"NaN time transactional");
        check(!motion.Sample(0,2.1,pose,error)&&pose[0].world.values==saved,"out of range transactional");
        check(!motion.Sample(3,0,pose,error)&&pose[0].world.values==saved,"bad clip transactional");
        for(const auto invalid:{"motion_cycle.gltf","motion_duplicate.gltf","motion_weights.gltf",
                 "motion_wrong_type.gltf","motion_matrix_target.gltf","motion_bad_time.gltf"}) {
            check(!motion.Load((root/invalid).wstring(),error)&&!error.empty(),invalid);
            check(motion.Sample(0,2,pose,error)&&pose[0].world.values==saved,"failed load preserves prior source");
        }
        std::vector<black::ImportedStaticPart> parts;
        check(!black::ImportGltfStaticParts((root/file).wstring(),parts,error),"static bake rejects animation");
    }

    // Reuse the qualified independent motion fixture, preserving its exact
    // external buffer bytes in a disposable, uniquely named test fixture.
    {
        namespace fs=std::filesystem;
        const auto token=std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        const auto path=fs::temp_directory_path()/("black-motion-warning-"+token+".gltf");
        const auto bin=fs::temp_directory_path()/("black-motion-warning-"+token+".bin");
        std::error_code ec;
        fs::copy_file(root/"motion.bin",bin,ec);
        std::ifstream source(root/"motion.gltf",std::ios::binary);
        std::string json((std::istreambuf_iterator<char>(source)),{});
        const auto marker=json.find("motion.bin");
        check(!ec&&marker!=std::string::npos,"motion warning test fixture dependencies");
        if(!ec&&marker!=std::string::npos) {
            json.replace(marker,std::string("motion.bin").size(),bin.filename().string());
            const std::string warning=R"JSON("extensionsUsed":["VENDOR_test_optional"],"extensions":{"VENDOR_test_optional":{}},)JSON";
            json.insert(json.find('{')+1,warning);
            const auto write=[&](const std::string& value){
                std::ofstream out(path,std::ios::binary|std::ios::trunc);
                out<<value;return bool(out);
            };
            black::GltfMotionSourceV1 motion;
            std::string error;
            check(write(json)&&motion.Load(path.wstring(),error)&&motion.Warnings().size()==1u&&
                  motion.Warnings()[0].extension=="VENDOR_test_optional"&&motion.Clips().size()==3u,
                  "motion optional fallback publishes warning with clips");
            auto invalid=json;
            invalid.insert(invalid.find('{')+1,R"JSON("extensionsRequired":["VENDOR_test_optional"],)JSON");
            check(write(invalid)&&!motion.Load(path.wstring(),error)&&motion.Warnings().size()==1u&&
                  motion.Clips().size()==3u,"motion failed reload preserves warnings and authored clips");
            check(motion.Load((root/"motion.gltf").wstring(),error)&&motion.Warnings().empty(),
                  "clean motion reload clears old warnings");
        }
        fs::remove(path,ec);fs::remove(bin,ec);
    }
    // Genuine Blender 5.2 GLB export: separate action clips, same two nodes.
    black::GltfMotionSourceV1 blender;
    std::string error;
    check(blender.Load((root/"animated_nodes.glb").wstring(),error),"Blender authored animation");
    const auto& rest=blender.RestPose();
    if(rest.size()==2&&blender.Clips().size()==2) {
        const std::size_t child=rest[0].name=="ChildPanel"?0u:1u;
        const std::size_t parent=1u-child;
        check(rest[child].name=="ChildPanel"&&rest[parent].name=="MovingRoot"&&rest[child].parentIndex==parent,
              "Blender parent-child identity");
        for(std::size_t i=0;i<blender.Clips().size();++i) {
            const auto& clip=blender.Clips()[i];
            std::vector<black::ImportedMotionNodeV1> start,end;
            const bool sampled=blender.Sample(i,0,start,error)&&blender.Sample(i,clip.durationSeconds,end,error);
            check(sampled,"Blender clip endpoints");
            if(!sampled) continue;
            if(clip.name=="MovingRoot") {
                check(near(start[child].world.at(3,0),1)&&near(end[child].world.at(3,0),3)&&
                      near(end[child].world.at(3,2),-3),"Blender child follows parent by two meters");
            } else if(clip.name=="ChildPanel") {
                check(near(start[child].world.at(0,0),1)&&near(end[child].world.at(0,0),0)&&
                      near(std::abs(end[child].world.at(0,2)),1),"Blender child authored 90-degree rotation");
            } else check(false,"Unexpected Blender clip name");
        }
    } else check(false,"Blender pose/clip count");
    return failures?1:0;
}
