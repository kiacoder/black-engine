#pragma once
#include "black_horizon_gi_update.h"
namespace black::horizon {
// FIFO submission on a single ordered queue. Work can be speculative across
// the probe/receiver boundary: publication requires ALL status checks to pass.
// Cancel/failure drains queued work before scratch/candidate reuse.
template<unsigned Capacity=4>
class GiPipelineScheduleV1 {
    static_assert(Capacity>=1&&Capacity<=16);
    struct Pending{GiUpdateRangeV1 range{};std::uint64_t fence=0;};
    std::array<Pending,Capacity> queue_{};
    std::array<std::uint64_t,2> readers_{};
    unsigned head_=0,size_=0,active_=0,probes_=0,receivers_=0,np_=0,nr_=0;
    std::uint64_t published_=0,revision_=0,lastRevision_=0,lastFence_=0;
    bool building_=false,cancelled_=false;
public:
    unsigned ActiveSlot()const noexcept{return active_;}
    std::uint64_t PublishedRevision()const noexcept{return published_;}
    bool Building()const noexcept{return building_;}
    unsigned PendingCount()const noexcept{return size_;}
    unsigned NextStatusSlot()const noexcept{return (head_+size_)%Capacity;}
    unsigned OldestStatusSlot()const noexcept{return head_;}
    std::uint64_t OldestFence()const noexcept{return size_?queue_[head_].fence:0;}
    bool Begin(std::uint64_t rev,unsigned p,unsigned r,std::uint64_t completed)noexcept{
        if(building_||size_||!rev||rev<=lastRevision_||!p||p>3072||r>262144||readers_[1-active_]>completed)return false;
        revision_=lastRevision_=rev;np_=p;nr_=r;probes_=receivers_=0;cancelled_=false;building_=true;return true;
    }
    GiUpdateRangeV1 Next(unsigned p,unsigned r)const noexcept{
        if(!building_||cancelled_||size_==Capacity)return {};
        if(probes_<np_)return {revision_,GiUpdateStageV1::Probes,probes_,(std::min)(p,np_-probes_),1-active_};
        if(receivers_<nr_)return {revision_,GiUpdateStageV1::Receivers,receivers_,(std::min)(r,nr_-receivers_),1-active_};
        return {};
    }
    bool Submitted(GiUpdateRangeV1 range,std::uint64_t fence)noexcept{
        if(!range.count||range!=Next(range.count,range.count)||!fence||fence<=lastFence_)return false;
        queue_[NextStatusSlot()]={range,fence};++size_;lastFence_=fence;
        if(range.stage==GiUpdateStageV1::Probes)probes_+=range.count;else receivers_+=range.count;
        return true;
    }
    bool MarkRead(std::uint64_t fence)noexcept{
        if(!fence||fence<lastFence_)return false;
        readers_[active_]=(std::max)(readers_[active_],fence);lastFence_=fence;return true;
    }
    void Cancel()noexcept{if(building_){cancelled_=true;if(!size_)building_=false;}}
    bool Complete(std::uint64_t fence,std::uint64_t completed,bool valid)noexcept{
        if(!size_||fence!=OldestFence()||completed<fence)return false;
        head_=(head_+1)%Capacity;--size_;
        if(!valid)cancelled_=true;
        if(!size_){
            if(cancelled_)building_=false;
            else if(probes_==np_&&receivers_==nr_){active_=1-active_;published_=revision_;building_=false;}
        }
        return true;
    }
};
}
