#pragma once
#include <cstdint>
#include <optional>

namespace black::app::document::recovery {
struct Stamp {
    std::uint64_t identity=0,scene=0,metadata=0,project=0;
    bool operator==(const Stamp&)const=default;
};
class Cadence {
    std::uint64_t lastAttempt_=0;
    std::optional<Stamp> saved_;
public:
    static constexpr std::uint64_t intervalMs=5u*60u*1000u,idleMs=30u*1000u;
    void Reset(std::uint64_t now)noexcept{lastAttempt_=now;saved_.reset();}
    bool Due(std::uint64_t now,std::uint64_t idle,bool dirty,bool busy,Stamp stamp)const noexcept{
        return dirty&&!busy&&idle>=idleMs&&now>=lastAttempt_&&now-lastAttempt_>=intervalMs&&(!saved_||*saved_!=stamp);
    }
    void Attempt(std::uint64_t now)noexcept{lastAttempt_=now;}
    void Saved(Stamp stamp)noexcept{saved_=stamp;}
};
}
