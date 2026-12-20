#pragma once
#include "best_run.h"
#include <algorithm>
#include <cstdint>
#include <memory>
#include <vector>
namespace black::two_d::sample {
struct Viewport { int x=0,y=0,width=0,height=0; };
inline Viewport fit_viewport(int width,int height) noexcept {
    if(width<=0||height<=0) return {};
    // 160x96 aspect ratio; use 64-bit intermediates.
    const auto w=std::int64_t(width),h=std::int64_t(height);
    const int dw=static_cast<int>(std::min(w,h*160/96));
    const int dh=static_cast<int>(std::min(h,w*96/160));
    if(dw<=0||dh<=0) return {};
    return {(width-dw)/2,(height-dh)/2,dw,dh};
}
inline std::vector<std::uint32_t> bgra_pixels(const ReferenceImage2D& image) {
    std::vector<std::uint32_t> result;
    result.reserve(image.pixels().size());
    for(auto p:image.pixels())
        result.push_back((p&0xff00ff00u)|((p&0x000000ffu)<<16)|((p&0x00ff0000u)>>16));
    return result;
}
struct TrialFinish {
    std::uint64_t ticks;
    std::optional<std::uint32_t> opponent_ticks;
    bool new_best;
};
// Live play owns its recording. Entering replay never alters that live run.
class Frontend {
    Course2D course_=Course2D::classic;
    std::unique_ptr<ReferenceGame2D> game_=std::make_unique<ReferenceGame2D>();
    InputSnapshot2D input_;
    InputRecorder2D recorder_;
    std::unique_ptr<ReplaySession2D> replay_;
    FixedStep2D replay_clock_;
    bool demo_=false;
    bool started_=false;
    std::array<InputTrace2D,courses_2d.size()> best_traces_;
    InputTrace2D& current_best() noexcept { return best_traces_[static_cast<std::size_t>(course_)]; }
    const InputTrace2D& current_best() const noexcept { return best_traces_[static_cast<std::size_t>(course_)]; }
    std::optional<std::uint32_t> pace_;
    std::unique_ptr<ReplaySession2D> ghost_;
    std::optional<TrialFinish> finish_;

    void record_finish(std::uint64_t ticks) {
        const auto candidate=recorder_.trace().ticks();
        // The observer runs after each simulation tick. A multi-tick frame may
        // record trailing input after victory, so keep exactly the winning prefix.
        const bool improved=ticks<=candidate && (!current_best().ticks()||ticks<current_best().ticks());
        if (improved) {
            InputTrace2D prefix;
            auto remaining=static_cast<std::uint32_t>(ticks);
            for (const auto& run:recorder_.trace().runs()) {
                const auto take=std::min(remaining,run.ticks);
                if (!take) break;
                prefix.append(take,run.mask);
                remaining-=take;
            }
            current_best()=std::move(prefix);
        }
        finish_=TrialFinish{ticks,pace_,improved};
    }
    void start_replay(const InputTrace2D& trace,bool demo) {
        auto next=std::make_unique<ReplaySession2D>(trace,course_);
        next->play();
        replay_=std::move(next);
        replay_clock_.reset();
        demo_=demo;
        input_={};
    }
public:
    void key(ReferenceGame2D::Button button,bool down) {
        if (!replay_) input_.set_button(button,down);
    }
    void focus_lost() noexcept { input_.focus_lost(); }
    bool down(ReferenceGame2D::Button button) const { return input_.down(button); }
    bool replay_active() const noexcept { return bool(replay_); }
    bool replay_playing() const noexcept { return replay_ && replay_->playing(); }
    bool replay_finished() const noexcept { return replay_ && replay_->finished(); }
    bool demo_replay() const noexcept { return replay_ && demo_; }
    std::size_t replay_length() const noexcept { return replay_?replay_->length():0; }
    std::uint32_t recorded_ticks() const noexcept { return recorder_.trace().ticks(); }
    bool recording_complete() const noexcept { return recorder_.complete(); }
    Course2D course() const noexcept { return course_; }
    std::uint32_t best_ticks() const noexcept { return current_best().ticks(); }
    std::uint32_t best_ticks(Course2D course) const {
        return best_traces_.at(static_cast<std::size_t>(course)).ticks();
    }
    void select_course(Course2D course) { start_live(course); }
    std::optional<std::uint64_t> ghost_split_tick() const noexcept {
        if (const auto ghost=ghost_snapshot()) return ghost->split_tick;
        return std::nullopt;
    }
    const InputTrace2D& best_trace() const & noexcept { return current_best(); }
    const InputTrace2D& best_trace() const && = delete;
    void restore_other_best(Course2D course,InputTrace2D trace) {
        if(course==course_) {restore_best(std::move(trace));return;}
        validate_best_run(trace,course);
        auto& best=best_traces_.at(static_cast<std::size_t>(course));
        if(!best.ticks()||trace.ticks()<best.ticks())best=std::move(trace);
    }
    void restore_best(InputTrace2D trace) {
        if (started_||replay_) throw std::logic_error("restore personal best before starting a race");
        validate_best_run(trace,course_);
        if (current_best().ticks()&&current_best().ticks()<=trace.ticks()) return;
        auto ghost=std::make_unique<ReplaySession2D>(trace,course_);
        ghost->play();
        pace_=trace.ticks();
        current_best()=std::move(trace);
        ghost_=std::move(ghost);
    }
    const std::optional<TrialFinish>& trial_finish() const noexcept { return finish_; }
    std::optional<GameSnapshot2D> ghost_snapshot() const noexcept {
        if (!ghost_||replay_) return std::nullopt;
        return ghost_->snapshot();
    }
    void restart_live() { start_live(course_); }
private:
    void start_live(Course2D course) {
        const auto& best=best_traces_.at(static_cast<std::size_t>(course));
        auto fresh=std::make_unique<ReferenceGame2D>(course);
        std::unique_ptr<ReplaySession2D> next_ghost;
        if (best.ticks()) {
            next_ghost=std::make_unique<ReplaySession2D>(best,course);
            next_ghost->play();
        }
        course_=course;
        game_=std::move(fresh);
        ghost_=std::move(next_ghost);
        pace_=best.ticks()?std::optional{best.ticks()}:std::nullopt;
        finish_.reset();
        started_=false;
        replay_.reset();
        recorder_.reset();
        input_={};
    }
public:
    void toggle_recorded_replay() {
        if (replay_) {
            replay_.reset();
            input_={};
        } else if (recorded_ticks() && recording_complete()) {
            start_replay(recorder_.trace(),false);
        }
    }
    void play_demo() { start_replay(winning_trace_2d(course_),true); }
    void toggle_pause() noexcept {
        if (!replay_) return;
        if (replay_->playing()) replay_->pause();
        else replay_->play();
        replay_clock_.reset();
    }
    void rewind_replay() {
        if (!replay_) return;
        replay_->seek(0);
        replay_clock_.reset();
    }
    void step_replay() {
        if (replay_&&!replay_->playing()) replay_->step();
    }
    FixedStepResult2D advance(double seconds) {
        if (!std::isfinite(seconds)||seconds<0) throw std::invalid_argument("invalid frame delta");
        if (replay_) {
            if (!replay_->playing()) return {};
            auto result=replay_clock_.advance(seconds);
            result.steps=static_cast<std::uint32_t>(replay_->advance(result.steps));
            return result;
        }
        // No countdown or window-focus delay is charged before the first move.
        if (!started_ && capture_buttons_2d(input_)==0) return {};
        started_=true;
        const auto before=game_->ticks();
        const auto result=recorder_.advance(*game_,seconds,input_);
        const auto won=game_->snapshot().win_tick;
        const auto through=won?std::min(*won,game_->ticks()):game_->ticks();
        if (ghost_&&through>before) ghost_->advance(static_cast<std::size_t>(through-before));
        if (won&&!finish_) record_finish(*won);
        input_.begin_frame();
        return result;
    }
    GameSnapshot2D snapshot() const noexcept { return replay_?replay_->snapshot():game_->snapshot(); }
    ReferenceImage2D render() const {
        if (replay_) return replay_->render();
        const auto ghost=ghost_snapshot();
        return game_->render(ghost?std::optional{ghost->body}:std::nullopt);
    }
};
} // namespace black::two_d::sample
