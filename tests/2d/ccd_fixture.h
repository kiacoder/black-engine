
#pragma once
#include "rigid_world2d.h"

namespace black::two_d::rigid::sample {
enum class ThrowCase { toss, spin };
inline Box ccd_wall(ThrowCase scene) noexcept {
    if(scene==ThrowCase::toss) return {{0,0},{.035,2.4},{},0};
    return {{0,0},{2.5,.035},{},0};
}
inline Box ccd_actor(ThrowCase scene) noexcept {
    if(scene==ThrowCase::toss) return {{-4.25,.25},{.48,.3},{510,0},1,.48,10};
    return {{0,-.64},{.92,.14},{},1,0,std::numbers::pi_v<double>*60};
}
struct Comparison { Box discrete,continuous; Step before,after; };
[[nodiscard]] inline Comparison compare_ccd(ThrowCase scene) {
    Config cfg; cfg.gravity={}; cfg.substeps=1; cfg.capacity=2;
    World legacy(cfg); cfg.static_ccd=true; World protected_(cfg);
    const auto wall=ccd_wall(scene),actor=ccd_actor(scene);
    (void)legacy.create(wall).value(); (void)protected_.create(wall).value();
    const auto d=legacy.create(actor).value(), c=protected_.create(actor).value();
    const auto before=legacy.tick(),after=protected_.tick();
    return {legacy.read(d).value(),protected_.read(c).value(),before,after};
}

struct MovingComparisonState { Box left,right,witness; Step step; };
inline Box moving_left() noexcept { return {{-1.5,0},{.5,.5},{150,0},1,0,0}; }
inline Box moving_right(double offset=0) noexcept { return {{1.5,offset},{.5,.5},{-150,0},1,0,0}; }
[[nodiscard]] inline MovingComparisonState run_moving_comparison(
    bool enabled,unsigned substeps=1,bool reversed=false,double offset=0,unsigned budget=48,unsigned continuation=0) {
    Config cfg; cfg.gravity={}; cfg.substeps=substeps; cfg.moving_ccd=enabled; cfg.sweep_budget=budget; cfg.continuation_budget=continuation;
    World world(cfg);
    const auto a=moving_left(),b=moving_right(offset);
    const Material elastic{0,1};
    const auto first=world.create(reversed?b:a,elastic).value(),second=world.create(reversed?a:b,elastic).value();
    const auto distant=world.create({{0,8},{.5,.5},{60,0}}).value();
    const auto step=world.tick();
    return {world.read(reversed?second:first).value(),world.read(reversed?first:second).value(),
            world.read(distant).value(),step};
}

inline Box touching_wall() noexcept { return {{0,0},{.025,1.4},{},0}; }
inline Box touching_crate(double gap=0,double speed=120) noexcept {
    return {{-.275-gap,0},{.25,.25},{speed,0},1,0,0};
}
struct InitialContactComparison {Box crate; Step step;};
[[nodiscard]] inline InitialContactComparison run_initial_contact(bool prepass,double gap=0,
    double speed=120,bool second_wall=false,unsigned substeps=1) {
    Config cfg;cfg.gravity={};cfg.substeps=substeps;cfg.moving_ccd=true;cfg.static_ccd=true;
    cfg.continuation_budget=3;cfg.initial_contact_pass=prepass;
    World world(cfg);
    const Material elastic{0,1};
    (void)world.create(touching_wall(),elastic).value();
    if(second_wall) {
        auto other=touching_wall(); other.center.x=-1.5;
        (void)world.create(other,elastic).value();
    }
    const auto id=world.create(touching_crate(gap,speed),elastic).value();
    const auto step=world.tick();
    return {world.read(id).value(),step};
}
} // namespace black::two_d::rigid::sample
