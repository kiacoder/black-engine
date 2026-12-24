#pragma once
#include "physics3d/crate_lab.h"

namespace black::crate_lab {
struct WalkInput {
    float forward{}, strafe{}, yaw_delta{}, pitch_delta{};
    bool jump{}, shove{}, sprint{}, crouch{};
};
struct Walker {
    Vec feet;
    float yaw{}, pitch{};
    bool grounded{}, crouched{}, sprinting{};
    float view_height{1.55f};
};
struct WalkSnapshot {
    Walker player;
    std::vector<Pose> boxes;
    bool aim_at_crate{}, shoved{};
};
class WalkLab {
public:
    explicit WalkLab(bool hotel=false);
    ~WalkLab();
    void reset();
    bool tick(WalkInput input);
    WalkSnapshot snapshot() const;
    static constexpr float eye_height=1.55f;
    static constexpr float shove_range=2.65f;
private:
    struct Impl;
    bool hotel_;
    std::unique_ptr<Impl> impl_;
};
}
