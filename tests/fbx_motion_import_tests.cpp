#include "fbx_motion_import.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>

int main() {
    namespace fs=std::filesystem;
    const auto path=fs::path(BLACK_ENGINE_SOURCE_DIR)/"tests/assets/interchange_motion/animated_nodes.fbx";
    black::FbxMotionSourceV1 motion;
    std::string error;
    if(!motion.Load(path.wstring(),error)) {std::cerr << error << '\n';return EXIT_FAILURE;}
    if(motion.Clips().empty()||motion.RestPose().size()<3) return EXIT_FAILURE;
    const auto& clip=motion.Clips().front();
    auto near=[](float a,float b){return std::abs(a-b)<0.02f;};
    std::cout << "Clip " << clip.name << ": " << clip.durationSeconds << " seconds\n";
    if(std::abs(clip.durationSeconds-1.0)>0.02) return EXIT_FAILURE;
    std::vector<black::ImportedMotionNodeV1> first,mid,last;
    if(!motion.Sample(0,0,first,error)||!motion.Sample(0,clip.durationSeconds/2,mid,error)||
       !motion.Sample(0,clip.durationSeconds,last,error)){
        std::cerr<<error<<'\n';return EXIT_FAILURE;
    }
    const auto get=[](const auto& pose,const char* name) {
        return std::find_if(pose.begin(),pose.end(),[&](const auto& n){return n.name==name;});
    };
    for(const auto* pose:{&first,&mid,&last}) {
        auto root=get(*pose,"MovingRoot"),child=get(*pose,"ChildPanel");
        if(root==pose->end()||child==pose->end()||
           child->parentIndex!=static_cast<std::uint32_t>(root-pose->begin())) return EXIT_FAILURE;
        std::cout << root->name << " world x " << root->world.at(3,0) << ", "
                  << child->name << " world (" << child->world.at(3,0) << ','
                  << child->world.at(3,1) << ',' << child->world.at(3,2) << ")\n";
    }
    auto r0=get(first,"MovingRoot"),r1=get(last,"MovingRoot"),rm=get(mid,"MovingRoot");
    auto c0=get(first,"ChildPanel"),c1=get(last,"ChildPanel");
    if(!near(r0->world.at(3,0),0)||!near(rm->world.at(3,0),1)||!near(r1->world.at(3,0),2)||
       !near(c0->world.at(3,0),1)||!near(c1->world.at(3,0),3)||
       !near(c0->world.at(3,2),-3)||!near(c1->world.at(3,2),-3)) return EXIT_FAILURE;
    if(!near(c0->world.at(0,0),1)||!near(c1->world.at(0,0),0)||
       !near(c1->world.at(0,2),-1)) return EXIT_FAILURE;
    const auto savedCount=last.size();
    if(motion.Sample(0,clip.durationSeconds+1,last,error)||last.size()!=savedCount) return EXIT_FAILURE;
    if(motion.Load((path.parent_path()/"missing.fbx").wstring(),error)||
       motion.Clips().empty()||!motion.Sample(0,0,last,error)) return EXIT_FAILURE;
    black::FbxMotionSourceV1 step;
    if(!step.Load((path.parent_path()/"curve_schedule_ascii.fbx").wstring(),error)) {
        std::cerr<<error<<'\n';return EXIT_FAILURE;
    }
    black::FbxCurveScheduleV1 schedule;
    if(!step.CurveSchedule(0,schedule,error)||schedule.events.size()!=3||
       schedule.events[0].seconds!=0.||schedule.events[1].seconds!=1.||
       schedule.events[2].seconds!=2.||!schedule.events[1].holdBefore||
       !schedule.events[1].holdAfter||schedule.layered||schedule.cubic||
       schedule.nonConstantExtrapolation) {
        for(const auto& event:schedule.events)
            std::cerr<<event.seconds<<": "<<event.holdBefore<<","<<event.holdAfter<<'\n';
        std::cerr<<error<<'\n';return EXIT_FAILURE;
    }
    for(const auto& sample : {std::pair{.5,0.f},std::pair{1.,2.f},std::pair{1.5,4.f}}) {
        std::vector<black::ImportedMotionNodeV1> pose;
        if(!step.Sample(0,sample.first,pose,error))return EXIT_FAILURE;
        const auto node=get(pose,"AuthoredCurve");
        if(node==pose.end()||!near(node->world.at(3,0),sample.second)){
            std::cerr<<"STEP sample mismatch "<<sample.first<<'\n';return EXIT_FAILURE;
        }
    }
    black::FbxMotionSourceV1 cubic;
    if(!cubic.Load((path.parent_path()/"curve_cubic_ascii.fbx").wstring(),error)||
       !cubic.CurveSchedule(0,schedule,error)||!schedule.cubic||
       schedule.events.size()!=2||schedule.events[0].holdAfter||schedule.events[1].holdBefore) {
        std::cerr<<"cubic schedule: "<<error<<'\n';return EXIT_FAILURE;
    }
    for(const double time : {.25,.5,.75}) {
        std::vector<black::ImportedMotionNodeV1> pose;
        if(!cubic.Sample(0,time,pose,error))return EXIT_FAILURE;
        const auto node=get(pose,"AuthoredCurve");
        // Zero slopes and uniform Bezier time handles give smoothstep.
        const auto expected=2*time*time*(3-2*time);
        if(node==pose.end()||std::abs(node->world.at(3,0)-expected)>1e-5){
            std::cerr<<"CUBIC sample mismatch at "<<time<<" expected "<<expected;
            if(node!=pose.end())std::cerr<<" actual "<<node->world.at(3,0);
            std::cerr<<'\n';return EXIT_FAILURE;
        }
    }
    std::cout<<"FBX authored parent/child motion and transactional failure: PASS\n";
    return EXIT_SUCCESS;
}
