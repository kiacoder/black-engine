#pragma once
#include "reference_game2d.h"
#include <istream>
#include <ostream>
#include <string>
#include <utility>
#include <vector>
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
    // Keep both traces internally consistent and leave the source reusable.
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
        for(std::uint32_t i=0;i<run.ticks;++i) game.advance(1.0/60.0,input);
    }
}
inline InputTrace2D winning_trace_2d() {
    InputTrace2D trace;
    trace.append(40,2); trace.append(24,8); trace.append(40,2);
    return trace;
}
} // namespace black::two_d
