#pragma once
#include "physics3d/crate_lab.h"

namespace black::crate_lab {
struct WalkInput {
    float forward{}, strafe{}, yaw_delta{}, pitch_delta{};
    bool jump{}, shove{};
};
struct Walker {
    Vec feet;
    float yaw{}, pitch{};
    bool grounded{};
};
struct WalkSnapshot {
    Walker player;
    std::vector<Pose> boxes;
    bool aim_at_crate{}, shoved{};
};
class WalkLab {
public:
    WalkLab();
    ~WalkLab();
    void reset();
    bool tick(WalkInput input);
    WalkSnapshot snapshot() const;
    static constexpr float eye_height=1.55f;
    static constexpr float shove_range=2.65f;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
