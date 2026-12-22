#pragma once
#include "imported_motion.h"
#include <cstddef>
#include <span>

namespace black {
// Portable deterministic playback transport; no wall-clock or graphics
// dependency. Callers advance with elapsed seconds, preview may cap elapsed.
// Copy the state, evaluate and commit it only after a frame succeeds.
class SkinPlaybackClockV1 {
public:
    bool Select(std::span<const ImportedMotionClipV1> clips,std::size_t clip) noexcept;
    bool Seek(double seconds) noexcept;
    bool Advance(double elapsedSeconds) noexcept;
    bool SetRate(double rate) noexcept; // positive [0.125, 8]
    void SetPlaying(bool playing) noexcept {playing_=playing&&valid_;}
    void SetLoop(bool loop) noexcept {loop_=loop;}
    bool Valid() const noexcept {return valid_;}
    bool Playing() const noexcept {return playing_;}
    bool Loop() const noexcept {return loop_;}
    double Rate() const noexcept {return rate_;}
    double Seconds() const noexcept {return seconds_;}
    double Duration() const noexcept {return duration_;}
    std::size_t Clip() const noexcept {return clip_;}
private:
    std::size_t clip_=0;
    double seconds_=0,duration_=0,rate_=1;
    bool valid_=false,playing_=false,loop_=true;
};
}
