#include "skin_playback.h"
#include <cmath>

namespace black {
bool SkinPlaybackClockV1::Select(std::span<const ImportedMotionClipV1> clips,std::size_t clip) noexcept {
    if(clip>=clips.size()||!std::isfinite(clips[clip].durationSeconds)||
       clips[clip].durationSeconds<0||clips[clip].durationSeconds>3600) return false;
    clip_=clip;duration_=clips[clip].durationSeconds;seconds_=0;valid_=true;
    return true;
}
bool SkinPlaybackClockV1::Seek(double seconds) noexcept {
    if(!valid_||!std::isfinite(seconds)||seconds<0||seconds>duration_) return false;
    seconds_=seconds;return true;
}
bool SkinPlaybackClockV1::SetRate(double rate) noexcept {
    if(!std::isfinite(rate)||rate<.125||rate>8) return false;
    rate_=rate;return true;
}
bool SkinPlaybackClockV1::Advance(double elapsed) noexcept {
    if(!valid_||!std::isfinite(elapsed)||elapsed<0||elapsed>3600) return false;
    if(!playing_||elapsed==0) return true;
    if(duration_==0) {seconds_=0;playing_=false;return true;}
    const double next=seconds_+elapsed*rate_;
    if(next>=duration_) {
        if(loop_) seconds_=std::fmod(next,duration_);
        else {seconds_=duration_;playing_=false;}
    } else seconds_=next;
    return true;
}
}
