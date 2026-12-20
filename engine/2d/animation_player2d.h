#pragma once
#include "animation2d.h"
#include <utility>

namespace black::two_d {
class AnimationPlayer2D {
    Animation2D animation_;
    Playback2D mode_;
    double time_=0;
    bool playing_=true;
public:
    explicit AnimationPlayer2D(Animation2D animation,Playback2D mode=Playback2D::loop)
        :animation_(std::move(animation)),mode_(mode) {
        if(!animation_.valid() || (mode!=Playback2D::once&&mode!=Playback2D::loop))
            throw std::invalid_argument("invalid animation player");
    }
    AnimationPlayer2D(const AnimationPlayer2D&)=default;
    AnimationPlayer2D& operator=(const AnimationPlayer2D&)=default;
    AnimationPlayer2D(AnimationPlayer2D&& other) noexcept
        :animation_(std::move(other.animation_)),mode_(other.mode_),
         time_(std::exchange(other.time_,0)),playing_(std::exchange(other.playing_,false)) {}
    AnimationPlayer2D& operator=(AnimationPlayer2D&& other) noexcept {
        if(this!=&other) {
            animation_=std::move(other.animation_); mode_=other.mode_;
            time_=std::exchange(other.time_,0); playing_=std::exchange(other.playing_,false);
        }
        return *this;
    }
    bool valid() const noexcept {return animation_.valid();}
    double time() const noexcept { return time_; }
    bool playing() const noexcept { return playing_; }
    bool finished() const noexcept {
        return !valid() || (mode_==Playback2D::once && time_>=animation_.duration());
    }
    void pause() noexcept { playing_=false; }
    void play() noexcept { if (!finished()) playing_=true; }
    void restart() noexcept { time_=0; playing_=valid(); }
    void seek(double elapsed) {
        if (!valid() || !std::isfinite(elapsed) || elapsed<0)
            throw std::invalid_argument("invalid animation seek");
        const double duration=animation_.duration();
        time_=mode_==Playback2D::loop?std::fmod(elapsed,duration):std::min(elapsed,duration);
        if (finished()) playing_=false;
    }
    void advance(double elapsed) {
        if (!valid() || !std::isfinite(elapsed) || elapsed<0)
            throw std::invalid_argument("invalid animation delta");
        if (!playing_) return;
        const double duration=animation_.duration();
        const double remaining=duration-time_;
        if (mode_==Playback2D::once) {
            time_=elapsed>=remaining?duration:time_+elapsed;
            if (finished()) playing_=false;
        } else {
            const double delta=std::fmod(elapsed,duration);
            time_=delta>=remaining?delta-remaining:time_+delta;
            if (time_>=duration) time_=0;
        }
    }
    std::size_t frame_index() const { return animation_.frame_index(time_,mode_); }
    const AnimationFrame2D& frame() const & { return animation_.frame(time_,mode_); }
    AnimationFrame2D frame() const && { return std::move(animation_).frame(time_,mode_); }
};
} // namespace black::two_d
