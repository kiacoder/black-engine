#pragma once
#include "physics3d/crate_lab.h"
#include <cstddef>

namespace black::crate_lab::detail {
struct Box {
    Vec center, half;
    Rotation orientation{};
    bool fixed{};
    float friction{.65f};
};
struct Solver {
    virtual ~Solver() = default;
    virtual std::size_t add(const Box&) = 0;
    virtual void remove(std::size_t) = 0;
    virtual void ready() {}
    virtual bool tick() = 0;
    virtual void impulse(std::size_t, Vec, Vec offset) = 0;
    virtual std::vector<Pose> poses() const = 0;
};
std::unique_ptr<Solver> make_jolt();
std::unique_ptr<Solver> make_bullet();
}
