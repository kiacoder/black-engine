#pragma once
#include <memory>
#include <vector>

namespace black::crate_lab {
struct Vec { float x{}, y{}, z{}; };
struct Rotation { float x{}, y{}, z{}, w{1}; };
enum class Scene { impact, ramp, stack, collapse };
enum class Backend { jolt, bullet };
struct Pose {
    Vec position, half, velocity, spin;
    Rotation rotation;
    bool fixed{}, active{};
};

namespace detail { struct Solver; }
class Lab {
public:
    static constexpr float step_seconds = 1.0f / 60.0f;
    explicit Lab(Backend backend = Backend::jolt);
    ~Lab();
    void reset(Scene);
    bool tick();
    void shove(bool corner);
    // Remove the bottom support at the current tick boundary without adding an impulse.
    bool pull_support();
    std::vector<Pose> poses() const;
private:
    Backend backend_;
    std::unique_ptr<detail::Solver> solver_;
    std::size_t target_{}, support_{};
};
}
