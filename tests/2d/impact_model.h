
#pragma once
#include "angular2d.h"

namespace black::two_d::angular::sample {
inline constexpr Vector applied_impulse{200,0};
inline constexpr double seconds=1.0/60.0;
class Lab {
    std::array<Box,2> crates_{{{{111,183},{28,24},{},2},{{419,183},{28,24},{},2}}};
    int elapsed_=0;
    bool fired_=false;
public:
    static constexpr int stop_ticks=45;
    const auto& crates() const noexcept { return crates_; }
    const auto& center_hit() const noexcept { return crates_[0]; }
    const auto& corner_hit() const noexcept { return crates_[1]; }
    int elapsed() const noexcept { return elapsed_; }
    bool fired() const noexcept { return fired_; }
    [[nodiscard]] bool fire() noexcept {
        if(fired_) return true;
        auto pair=crates_;
        const auto center=world_point(pair[0],{-pair[0].half.x,0});
        const auto edge=world_point(pair[1],{-pair[1].half.x,-pair[1].half.y});
        if(!impulse_at(pair[0],center,applied_impulse)||!impulse_at(pair[1],edge,applied_impulse))
            return false;
        crates_=pair; fired_=true;
        return true;
    }
    [[nodiscard]] bool tick() noexcept {
        if(!fired_||elapsed_==stop_ticks) return true;
        auto pair=crates_;
        if(!advance(pair[0],seconds)||!advance(pair[1],seconds)) return false;
        crates_=pair; ++elapsed_;
        return true;
    }
};
} // namespace black::two_d::angular::sample
