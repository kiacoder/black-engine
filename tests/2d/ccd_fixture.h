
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
} // namespace black::two_d::rigid::sample
