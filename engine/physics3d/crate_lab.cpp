#include "physics3d/crate_solver.h"
#include <cmath>
#include <limits>
#include <stdexcept>

namespace black::crate_lab {
namespace {
constexpr auto none = std::numeric_limits<std::size_t>::max();
Rotation tilt(Vec axis, float radians) {
    const float s=std::sin(radians*.5f);
    return {axis.x*s,axis.y*s,axis.z*s,std::cos(radians*.5f)};
}
}
Lab::Lab(Backend backend): backend_(backend) { reset(Scene::impact); }
Lab::~Lab() = default;
void Lab::reset(Scene scene) {
    using detail::Box;
    std::unique_ptr<detail::Solver> world;
    if (backend_==Backend::jolt) world=detail::make_jolt();
#ifdef BLACK_CRATE_HAS_BULLET
    else world=detail::make_bullet();
#endif
    if (!world) throw std::logic_error("Selected physics backend is not available");
    world->add({{0,-.3f,0},{8,.3f,5},{},true});
    constexpr Vec cube{.5f,.5f,.5f};
    std::size_t target=none,support=none;
    if (scene==Scene::impact) {
        target=world->add({{-2,.5f,0},cube});
    } else if (scene==Scene::ramp) {
        world->add({{0,1.58f,0},{2.65f,.16f,1.20f},tilt({0,0,1},-.55f),true,.22f});
        target=world->add({{-1.6f,3.8f,0},cube,{},false,.28f});
    } else if (scene==Scene::stack) {
        for (int i=0;i<5;++i)
            target=world->add({{0,.5f+static_cast<float>(i)*1.015f,0},cube});
    } else {
        support=world->add({{0,.5f,0},cube,{},true});
        constexpr float offsets[4][3]={{.14f,.02f,.14f},{.29f,-.04f,-.22f},
            {.11f,.12f,.28f},{.30f,.19f,-.12f}};
        for(int i=0;i<4;++i)
            target=world->add({{offsets[i][0],1.51f+static_cast<float>(i)*1.015f,offsets[i][1]},cube,
                tilt({0,1,0},offsets[i][2])});
    }
    world->ready();
    solver_=std::move(world);
    target_=target;support_=support;
}
bool Lab::tick() { return solver_->tick(); }
void Lab::shove(bool corner) {
    solver_->impulse(target_,{4000,0,0},corner?Vec{0,.40f,.43f}:Vec{});
}
bool Lab::pull_support() {
    if (support_==none) return false;
    solver_->remove(support_);support_=none;return true;
}
std::vector<Pose> Lab::poses() const { return solver_->poses(); }
}
