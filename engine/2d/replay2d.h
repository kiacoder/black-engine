#pragma once
#include "reference_game2d.h"
#include <istream>
#include <memory>
#include <ostream>
#include <string>
#include <vector>
#include <utility>
namespace black::two_d {
// One input mask per 60 Hz simulation tick. Only four direction bits are legal.
struct InputRun2D { std::uint32_t ticks; std::uint8_t mask; };
class InputTrace2D {
    std::vector<InputRun2D> runs_;
    std::uint32_t ticks_=0;
public:
    static constexpr std::uint32_t max_ticks=36000;
    InputTrace2D()=default;
    InputTrace2D(const InputTrace2D&)=default;
    InputTrace2D& operator=(const InputTrace2D&)=default;
    InputTrace2D(InputTrace2D&& other) noexcept
        :runs_(std::move(other.runs_)),ticks_(std::exchange(other.ticks_,0)) {
        other.runs_.clear();
    }
    InputTrace2D& operator=(InputTrace2D&& other) noexcept {
        if(this!=&other) {
            runs_=std::move(other.runs_);
            ticks_=std::exchange(other.ticks_,0);
            other.runs_.clear();
        }
        return *this;
    }
    void append(std::uint32_t ticks,std::uint8_t mask) {
        if (!ticks || ticks>max_ticks-ticks_ || mask>15)
            throw std::invalid_argument("invalid input run");
        if (!runs_.empty() && runs_.back().mask==mask) runs_.back().ticks+=ticks;
        else runs_.push_back({ticks,mask});
        ticks_+=ticks;
    }
    std::uint32_t ticks() const noexcept {return ticks_;}
    const std::vector<InputRun2D>& runs() const noexcept {return runs_;}
};
inline void encode_trace_2d(std::ostream& out,const InputTrace2D& trace) {
    // Fixed ASCII format; no locale-dependent numeric formatting.
    out.write("BE2D-1\n",7);
    for(const auto& run:trace.runs()) {
        const auto line=std::to_string(run.ticks)+" "+std::to_string(run.mask)+"\n";
        out.write(line.data(),static_cast<std::streamsize>(line.size()));
    }
    if(!out) throw std::runtime_error("trace write failed");
}
inline InputTrace2D decode_trace_2d(std::istream& in) {
    // Bounded line reader, rejecting malformed or unterminated records.
    const auto line=[&]() {
        std::string s;
        for(int i=0;i<32;++i) {
            const int c=in.get();
            if(c=='\n') return s;
            if(c==std::char_traits<char>::eof()) throw std::invalid_argument("truncated trace");
            s.push_back(static_cast<char>(c));
        }
        throw std::invalid_argument("oversized trace line");
    };
    if(line()!="BE2D-1") throw std::invalid_argument("trace version");
    const auto parse=[](const std::string& s,std::size_t first,std::size_t last,std::uint32_t cap) {
        if(first==last || (last-first>1 && s[first]=='0')) throw std::invalid_argument("invalid trace number");
        std::uint32_t value=0;
        for(auto i=first;i<last;++i) {
            if(s[i]<'0'||s[i]>'9') throw std::invalid_argument("invalid trace digit");
            const auto digit=static_cast<std::uint32_t>(s[i]-'0');
            if(digit>cap || value>(cap-digit)/10) throw std::invalid_argument("trace number overflow");
            value=value*10+digit;
        }
        return value;
    };
    InputTrace2D result;
    while(in.peek()!=std::char_traits<char>::eof()) {
        const auto s=line();
        const auto split=s.find(' ');
        if(split==std::string::npos) throw std::invalid_argument("trace separator");
        result.append(parse(s,0,split,InputTrace2D::max_ticks),
                      static_cast<std::uint8_t>(parse(s,split+1,s.size(),15)));
    }
    if(in.bad() || !in.eof()) throw std::runtime_error("trace read failed");
    return result;
}
inline std::uint8_t capture_buttons_2d(const InputSnapshot2D& input) {
    std::uint8_t mask=0;
    for(std::size_t i=0;i<4;++i)
        if(input.down(i)) mask=static_cast<std::uint8_t>(mask|(1u<<i));
    return mask;
}
inline void replay_trace_2d(ReferenceGame2D& game,const InputTrace2D& trace) {
    InputSnapshot2D input;
    for(const auto& run:trace.runs()) {
        for(std::size_t i=0;i<4;++i) input.set_button(i,(run.mask&(1u<<i))!=0);
        for(std::uint32_t i=0;i<run.ticks;++i) game.tick(input);
    }
}
// Captures exactly the ticks actually executed. A full/failed recorder
// retains its prefix and explicitly marks it incomplete; gameplay continues.
class InputRecorder2D {
    InputTrace2D trace_;
    bool complete_=true;
public:
    void observe(const InputSnapshot2D& input) noexcept {
        if(!complete_) return;
        try { trace_.append(1,capture_buttons_2d(input)); }
        catch(...) { complete_=false; }
    }
    const InputTrace2D& trace() const noexcept { return trace_; }
    bool complete() const noexcept { return complete_; }
    void reset() noexcept { trace_=InputTrace2D{}; complete_=true; }
    FixedStepResult2D advance(ReferenceGame2D& game,double elapsed,const InputSnapshot2D& input) {
        return game.advance_observed(elapsed,input,[this](const InputSnapshot2D& tick_input) noexcept {
            observe(tick_input);
        });
    }
};
class ReplaySession2D {
    std::vector<std::uint8_t> masks_;
    Course2D course_;
    std::unique_ptr<ReferenceGame2D> game_;
    std::size_t cursor_=0;
    bool playing_=false;
    static void apply(ReferenceGame2D& game,std::uint8_t mask) {
        InputSnapshot2D input;
        for(std::size_t i=0;i<4;++i) input.set_button(i,(mask&(1u<<i))!=0);
        game.tick(input);
    }
public:
    explicit ReplaySession2D(const InputTrace2D& trace,Course2D course=Course2D::classic)
        :course_(course),game_(std::make_unique<ReferenceGame2D>(course)) {
        masks_.reserve(trace.ticks());
        for(const auto& run:trace.runs()) masks_.insert(masks_.end(),run.ticks,run.mask);
    }
    // The session owns a game with internal references; keep its lifetime fixed.
    ReplaySession2D(const ReplaySession2D&)=delete;
    ReplaySession2D& operator=(const ReplaySession2D&)=delete;
    ReplaySession2D(ReplaySession2D&&)=delete;
    ReplaySession2D& operator=(ReplaySession2D&&)=delete;
    bool finished() const noexcept { return cursor_==masks_.size(); }
    bool playing() const noexcept { return playing_; }
    std::size_t position() const noexcept { return cursor_; }
    std::size_t length() const noexcept { return masks_.size(); }
    GameSnapshot2D snapshot() const noexcept { return game_->snapshot(); }
    ReferenceImage2D render() const { return game_->render(); }
    void pause() noexcept { playing_=false; }
    void play() noexcept { playing_=!finished(); }
    bool step() {
        if(finished()) { pause(); return false; }
        apply(*game_,masks_[cursor_]);
        ++cursor_;
        if(finished()) pause();
        return true;
    }
    std::size_t advance(std::size_t budget) {
        if(!playing_) return 0;
        std::size_t executed=0;
        while(executed<budget && step()) ++executed;
        return executed;
    }
    // Reconstruct from the start; publish only once reconstruction succeeds.
    void seek(std::size_t position) {
        if(position>masks_.size()) throw std::out_of_range("replay seek outside trace");
        auto fresh=std::make_unique<ReferenceGame2D>(course_);
        for(std::size_t i=0;i<position;++i) apply(*fresh,masks_[i]);
        game_=std::move(fresh);
        cursor_=position;
        pause();
    }
};
inline InputTrace2D winning_trace_2d(Course2D course=Course2D::classic) {
    InputTrace2D trace;
    switch(course) {
    case Course2D::classic:
        trace.append(40,2); trace.append(24,8); trace.append(40,2); break;
    case Course2D::switchback:
        trace.append(24,8); trace.append(24,2); trace.append(24,4);
        trace.append(24,2); trace.append(24,8); break;
    case Course2D::skyline:
        trace.append(56,2); trace.append(16,8); break;
    default:throw std::invalid_argument("invalid course");
    }
    return trace;
}
} // namespace black::two_d
