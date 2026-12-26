#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace black::rhi::detail {

enum class GlFencePoll { Pending, Complete, Failed };

// Immediate-mode GL commands are already issued by the time Submit is called.
// Keep oldest markers for progress and coalesce the newest when the bounded
// queue fills. A later signalled marker proves all prior commands on this
// context; a missing/failed marker never proves completion.
template<class Sync, std::size_t Capacity = 16>
class GlCompletion {
    static_assert(Capacity >= 2);
    struct Marker { Sync sync{}; std::uint64_t serial{}; };
    std::array<Marker, Capacity> markers_{};
    std::size_t count_ = 0;
    std::uint64_t submitted_ = 0, completed_ = 0;

    template<class Delete>
    void RemoveFront(Delete destroy) {
        destroy(markers_[0].sync);
        for (std::size_t i = 1; i < count_; ++i) markers_[i - 1] = markers_[i];
        --count_;
    }

public:
    std::uint64_t Submitted() const { return submitted_; }
    std::uint64_t Known() const { return completed_; }

    template<class Poll, class Delete>
    std::uint64_t PollCompleted(Poll poll, Delete destroy) {
        while (count_) {
            const auto result = poll(markers_[0].sync);
            if (result == GlFencePoll::Pending) break;
            if (result == GlFencePoll::Complete) completed_ = markers_[0].serial;
            RemoveFront(destroy);
        }
        return completed_;
    }

    template<class Create, class Delete>
    void TrackLatest(Create create, Delete destroy) {
        if (completed_ == submitted_ ||
            (count_ && markers_[count_ - 1].serial == submitted_)) return;
        const Sync sync = create();
        if (!sync) return;
        if (count_ == Capacity) {
            destroy(markers_[count_ - 1].sync);
            --count_;
        }
        markers_[count_++] = {sync, submitted_};
    }

    template<class Create, class Poll, class Delete>
    std::uint64_t Issue(Create create, Poll poll, Delete destroy) {
        if (submitted_ == (std::numeric_limits<std::uint64_t>::max)()) return 0;
        PollCompleted(poll, destroy);
        ++submitted_;
        TrackLatest(create, destroy);
        return submitted_;
    }

    template<class Wait, class Delete>
    bool WaitThrough(std::uint64_t value, Wait wait, Delete destroy) {
        if (value > submitted_) return false;
        if (value <= completed_) return true;
        for (std::size_t i = 0; i < count_; ++i) {
            if (markers_[i].serial < value) continue;
            if (wait(markers_[i].sync) != GlFencePoll::Complete) return false;
            completed_ = markers_[i].serial;
            for (std::size_t j = 0; j <= i; ++j) RemoveFront(destroy);
            return true;
        }
        return false;
    }

    template<class Delete>
    void Clear(Delete destroy) {
        while (count_) RemoveFront(destroy);
    }

    // Only call after a successful explicit full-context completion proof.
    template<class Delete>
    void ProveAll(Delete destroy) {
        completed_ = submitted_;
        Clear(destroy);
    }
};
} // namespace black::rhi::detail
