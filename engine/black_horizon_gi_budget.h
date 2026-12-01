#pragma once
#include <cstdint>
#include <array>
#include <algorithm>
namespace black::horizon {
// Experimental feedback policy. Completed GPU samples can lag; this is a
// bounded work selector, not a hard realtime guarantee. Never starves updates.
class GiBudgetV1 {
    std::uint64_t serial_=0;
    unsigned tier_=1, headroom_=0;
public:
    void Observe(std::uint64_t serial,std::uint64_t ns) noexcept {
        if(!serial||serial<=serial_||!ns)return;
        serial_=serial;
        if(ns>=7000000){tier_=0;headroom_=0;return;}
        if(ns>5500000){if(tier_==2)tier_=1;headroom_=0;return;}
        if(ns<=4000000){
            if(++headroom_>=3){if(tier_<2)++tier_;headroom_=0;}
        }else{
            headroom_=0;
            if(tier_==0&&ns<=5000000)tier_=1;
        }
    }
    unsigned Tier()const noexcept{return tier_;}
    static constexpr unsigned Probe(unsigned tier)noexcept{return 32u<<tier;}
    static constexpr unsigned Receiver(unsigned tier)noexcept{return 8192u<<tier;}
    unsigned AlignedTier(unsigned first,bool probe)const noexcept{
        unsigned t=tier_;
        while(t&&first%(probe?Probe(t):Receiver(t)))--t;
        return t;
    }
};

// Serial-matched marginal cost estimator. Time in ns, per minimum batch.
// This is an empirical queue-time estimate, not an additive GPU guarantee.
class GiMarginalBudgetV1 {
    struct Cost {std::uint64_t ns;unsigned samples=0;};
    struct Pending {
        std::uint64_t serial=0,frame=0,gi=0;
        unsigned stage=0,count=0;
        bool special=false,hasFrame=false,hasGi=false,done=false;
    };
    std::array<Pending,32> pending_{};
    std::array<Cost,2> cost_{{{900000,0},{700000,0}}};
    std::uint64_t base_=4000000,last_=0;
    unsigned matched_=0;
    static constexpr std::uint64_t cap=100000000;
    static std::uint64_t Envelope(std::uint64_t old,std::uint64_t value)noexcept {
        value=(std::min)(value,cap);
        return value>=old?value:old-(old-value+7)/8;
    }
    void Finish(Pending& p)noexcept {
        if(p.done||!p.hasFrame||!p.hasGi)return;
        p.done=true;
        if(p.serial<=last_||!p.frame||p.gi>p.frame)return;
        last_=p.serial;++matched_;
        base_=Envelope(base_,p.frame-p.gi);
        if(p.special||!p.count)return;
        const unsigned quantum=p.stage==0?32:8192;
        if(p.count<quantum||p.count%quantum)return; // tail is not a full batch
        auto& c=cost_[p.stage];
        const auto per=(p.gi+p.count/quantum-1)/(p.count/quantum);
        c.ns=c.samples?Envelope(c.ns,per):(std::min)(per,cap);
        if(c.samples<1000000)++c.samples;
    }
public:
    void Submitted(std::uint64_t serial,unsigned stage,unsigned count,bool special)noexcept {
        if(!serial||serial<=last_||stage>1)return;
        auto& p=pending_[serial%pending_.size()];
        p={};p.serial=serial;p.stage=stage;p.count=count;p.special=special;
    }
    void Observe(std::uint64_t serial,bool gi,std::uint64_t ns)noexcept {
        if(!serial)return;
        auto& p=pending_[serial%pending_.size()];
        if(p.serial!=serial||p.done)return;
        if(gi){if(p.hasGi)return;p.gi=ns;p.hasGi=true;}
        else{if(p.hasFrame)return;p.frame=ns;p.hasFrame=true;}
        Finish(p);
    }
    unsigned Tier(bool probe)const noexcept {
        const auto& c=cost_[probe?0:1];
        const auto per=(std::max)(c.ns,std::uint64_t(100000));
        // 6.8ms target reserves ~1.53ms below the 120Hz budget.
        for(int t=c.samples>=3?2:1;t>0;--t)
            if(base_+per*(std::uint64_t(1)<<t)+300000<=6800000)return unsigned(t);
        return 0; // progress even when the frame alone exceeds budget
    }
    unsigned AlignedTier(unsigned first,bool probe)const noexcept {
        unsigned t=Tier(probe);
        while(t&&first%(probe?GiBudgetV1::Probe(t):GiBudgetV1::Receiver(t)))--t;
        return t;
    }
    unsigned Matched()const noexcept{return matched_;}
    std::uint64_t BaseNs()const noexcept{return base_;}
    std::uint64_t CostNs(bool probe)const noexcept{return cost_[probe?0:1].ns;}
};
}
