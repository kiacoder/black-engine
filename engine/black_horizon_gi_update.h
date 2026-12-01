#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
namespace black::horizon {
// Single ordered GPU queue. The caller must pass actual completed GPU
// fence values, submit only the returned range and validate its GPU status.
// No slot is published until all ranges of the same revision succeed.
enum class GiUpdateStageV1 : std::uint8_t { Probes, Receivers };
struct GiUpdateRangeV1 {
    std::uint64_t revision=0;
    GiUpdateStageV1 stage{};
    unsigned first=0,count=0,slot=0;
    bool operator==(const GiUpdateRangeV1&)const=default;
};
class GiUpdateScheduleV1 {
    unsigned active_=0,probeCount_=0,receiverCount_=0,probes_=0,receivers_=0;
    std::uint64_t published_=0,revision_=0,lastRevision_=0,fence_=0,lastFence_=0;
    std::array<std::uint64_t,2> readers_{};
    bool building_=false,cancelled_=false;
    GiUpdateRangeV1 pending_{};
public:
    unsigned ActiveSlot()const noexcept{return active_;}
    std::uint64_t PublishedRevision()const noexcept{return published_;}
    bool Building()const noexcept{return building_;}
    bool MarkRead(std::uint64_t fence)noexcept{
        if(!fence||fence<lastFence_)return false;
        readers_[active_]=(std::max)(readers_[active_],fence);lastFence_=fence;return true;
    }
    bool Begin(std::uint64_t revision,unsigned probes,unsigned receivers,std::uint64_t completed)noexcept{
        if(building_||!revision||revision<=lastRevision_||!probes||probes>3072||!receivers||receivers>262144||
           readers_[1-active_]>completed)return false;
        revision_=lastRevision_=revision;probeCount_=probes;receiverCount_=receivers;
        probes_=receivers_=0;building_=true;cancelled_=false;return true;
    }
    GiUpdateRangeV1 Next(unsigned probeBudget,unsigned receiverBudget)const noexcept{
        if(!building_||cancelled_||fence_)return {};
        if(probes_<probeCount_)return {revision_,GiUpdateStageV1::Probes,probes_,(std::min)(probeBudget,probeCount_-probes_),1-active_};
        return {revision_,GiUpdateStageV1::Receivers,receivers_,(std::min)(receiverBudget,receiverCount_-receivers_),1-active_};
    }
    bool Submitted(GiUpdateRangeV1 range,std::uint64_t fence)noexcept{
        if(!range.count||range!=Next(range.count,range.count)||!fence||fence<=lastFence_)return false;
        pending_=range;fence_=lastFence_=fence;return true;
    }
    void Cancel()noexcept{if(building_){cancelled_=true;if(!fence_)building_=false;}}
    bool Complete(std::uint64_t fence,std::uint64_t completed,bool valid)noexcept{
        if(!fence_||fence!=fence_||completed<fence_)return false;
        fence_=0;
        if(!valid||cancelled_){building_=false;return true;}
        if(pending_.stage==GiUpdateStageV1::Probes)probes_+=pending_.count;
        else receivers_+=pending_.count;
        if(probes_==probeCount_&&receivers_==receiverCount_){active_=1-active_;published_=revision_;building_=false;}
        return true;
    }
};
}
