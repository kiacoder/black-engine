#pragma once
#include <memory>
#include <vector>

namespace black::crate_lab {
struct Vec { float x{}, y{}, z{}; };
struct Rotation { float x{}, y{}, z{}, w{1}; };
enum class Scene { impact, ramp, stack };
struct Pose {
    Vec position, half, velocity, spin;
    Rotation rotation;
    bool fixed{}, active{};
};

class Lab {
public:
    static constexpr float step_seconds = 1.0f / 60.0f;
    Lab();
    ~Lab();
    void reset(Scene);
    // Advances one fixed tick. False means a backend capacity limit was hit.
    bool tick();
    void shove(bool corner);
    std::vector<Pose> poses() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
