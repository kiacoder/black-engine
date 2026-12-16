#pragma once
#include "atlas2d.h"
#include <algorithm>
#include <limits>
#include <vector>
#include <utility>

namespace black::two_d {
struct AnimationFrame2D {
    AtlasRegion2D region;
    double duration_seconds;
};
enum class Playback2D { once, loop };
class Animation2D {
    std::vector<AnimationFrame2D> frames_;
    std::vector<double> ends_;
public:
    explicit Animation2D(std::vector<AnimationFrame2D> frames):frames_(std::move(frames)) {
        if (frames_.empty()) throw std::invalid_argument("empty animation");
        double total=0;
        for (const auto& f:frames_) {
            const double next=total+f.duration_seconds;
            if (!f.region.width || !f.region.height || !std::isfinite(f.duration_seconds) ||
                f.duration_seconds<=0 || !std::isfinite(next) || next<=total)
                throw std::invalid_argument("invalid animation frame");
            ends_.push_back(next);
            total=next;
        }
    }
    Animation2D(const Animation2D&)=default;
    Animation2D& operator=(const Animation2D& other) {
        if(this!=&other) { Animation2D copy(other); *this=std::move(copy); }
        return *this;
    }
    Animation2D(Animation2D&& other) noexcept
        :frames_(std::move(other.frames_)),ends_(std::move(other.ends_)) {
        other.frames_.clear(); other.ends_.clear();
    }
    Animation2D& operator=(Animation2D&& other) noexcept {
        if(this!=&other) {
            frames_=std::move(other.frames_); ends_=std::move(other.ends_);
            other.frames_.clear(); other.ends_.clear();
        }
        return *this;
    }
    bool valid() const noexcept {return !frames_.empty()&&frames_.size()==ends_.size();}
    double duration() const noexcept { return valid()?ends_.back():0; }
    std::size_t frame_index(double elapsed,Playback2D playback=Playback2D::loop) const {
        if (!valid() || (playback!=Playback2D::once&&playback!=Playback2D::loop) || !std::isfinite(elapsed) || elapsed<0)
            throw std::invalid_argument("invalid animation time");
        if (playback==Playback2D::once && elapsed>=duration()) return frames_.size()-1;
        if (playback==Playback2D::loop) elapsed=std::fmod(elapsed,duration());
        return static_cast<std::size_t>(std::upper_bound(ends_.begin(),ends_.end(),elapsed)-ends_.begin());
    }
    // Borrow from named animations; a temporary must return its frame by value.
    AnimationFrame2D frame(double elapsed,Playback2D playback=Playback2D::loop) const && {
        return frames_.at(frame_index(elapsed,playback));
    }
    const AnimationFrame2D& frame(double elapsed,Playback2D playback=Playback2D::loop) const & {
        return frames_.at(frame_index(elapsed,playback));
    }
};
} // namespace black::two_d
