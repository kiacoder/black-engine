#pragma once
#include "atlas2d.h"
#include <algorithm>
#include <limits>
#include <vector>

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
    double duration() const noexcept { return ends_.back(); }
    std::size_t frame_index(double elapsed,Playback2D playback=Playback2D::loop) const {
        if (!std::isfinite(elapsed) || elapsed<0)
            throw std::invalid_argument("invalid animation time");
        if (playback==Playback2D::once && elapsed>=duration()) return frames_.size()-1;
        if (playback==Playback2D::loop) elapsed=std::fmod(elapsed,duration());
        return static_cast<std::size_t>(std::upper_bound(ends_.begin(),ends_.end(),elapsed)-ends_.begin());
    }
    const AnimationFrame2D& frame(double elapsed,Playback2D playback=Playback2D::loop) const {
        return frames_.at(frame_index(elapsed,playback));
    }
};
} // namespace black::two_d
