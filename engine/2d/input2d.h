#pragma once
#include "math2d.h"
#include <array>
#include <cstddef>
#include <stdexcept>

namespace black::two_d {
// Platform-neutral button IDs; caller maps native events into [0,255].
class InputSnapshot2D {
    struct Button { bool down=false,pressed=false,released=false; };
    std::array<Button,256> buttons_{};
    Vec2 pointer_{},delta_{};
    bool has_pointer_=false;
public:
    void begin_frame() noexcept {
        for (auto& b:buttons_) { b.pressed=false; b.released=false; }
        delta_={};
    }
    void set_button(std::size_t id,bool down) {
        auto& b=buttons_.at(id);
        if (b.down==down) return;
        b.down=down;
        if (down) b.pressed=true;
        else b.released=true;
    }
    bool down(std::size_t id) const { return buttons_.at(id).down; }
    bool pressed(std::size_t id) const { return buttons_.at(id).pressed; }
    bool released(std::size_t id) const { return buttons_.at(id).released; }
    void set_pointer(Vec2 p) {
        if (!finite(p)) throw std::invalid_argument("nonfinite input position");
        const auto d=has_pointer_?delta_+(p-pointer_):Vec2{};
        if (!finite(d)) throw std::overflow_error("pointer delta overflow");
        pointer_=p; delta_=d; has_pointer_=true;
    }
    bool has_pointer() const noexcept { return has_pointer_; }
    Vec2 pointer() const noexcept { return pointer_; }
    Vec2 pointer_delta() const noexcept { return delta_; }
    void focus_lost() noexcept {
        for (auto& b:buttons_)
            if (b.down) { b.down=false; b.released=true; }
        has_pointer_=false; delta_={};
    }
};
} // namespace black::two_d
