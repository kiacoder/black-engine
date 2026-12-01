#include "black_horizon_gi_pipeline_schedule.h"
#include "black_horizon_gi_budget.h"
#include <iostream>
using namespace black::horizon;
int main(){
    GiPipelineScheduleV1<4> s;unsigned errors=0,submitted=0,published=0,cancelled=0;auto check=[&](bool v){if(!v)++errors;};
    std::uint64_t fence=0,completed=0;
    for(unsigned rev=1;rev<=2000;++rev){
        const unsigned np=1+rev%73,nr=1+rev%129;const auto old=s.PublishedRevision();const auto slot=s.ActiveSlot();
        check(s.Begin(rev,np,nr,completed));unsigned p=0,r=0,steps=0;bool failed=false;
        while(s.Building()){
            auto a=s.Next(1+rev%19,1+rev%31);
            if(a.count){
                check(a.slot==1-slot&&a.revision==rev);
                if(a.stage==GiUpdateStageV1::Probes){check(a.first==p);p+=a.count;}else{check(p==np&&a.first==r);r+=a.count;}
                check(s.NextStatusSlot()<4);check(s.Submitted(a,++fence));++submitted;
            }
            check(s.MarkRead(++fence));
            if(s.PendingCount()&&(s.PendingCount()==4||!a.count||steps%3==2)){
                const auto f=s.OldestFence();check(!s.Complete(f,f-1,true));check(!s.Complete(f+1,f+1,true));
                if(!failed&&rev%11==0&&steps>=2){s.Cancel();failed=true;check(!s.Next(1,1).count);}
                bool valid=failed||rev%7!=0||steps<2;
                if(!valid)failed=true;
                check(s.Complete(f,f,valid));completed=f;
                if(s.Building())check(s.PublishedRevision()==old&&s.ActiveSlot()==slot);
            }
            check(++steps<1000);if(steps>=1000)return 1;
        }
        if(failed){check(s.PublishedRevision()==old&&s.ActiveSlot()==slot);++cancelled;}
        else{check(p==np&&r==nr&&s.PublishedRevision()==rev&&s.ActiveSlot()==1-slot);++published;}
        check(s.PendingCount()==0);
        // Old active graphics reader can outlive last compute batch.
        if(!failed)check(!s.Begin(rev+1,1,1,completed));
        completed=fence;
    }
    // World-only publication completes after probe transport without a receiver stage.
    GiPipelineScheduleV1<4> worldOnly;
    check(worldOnly.Begin(1,630,0,0));
    unsigned worldProbes=0;std::uint64_t worldFence=0;
    while(worldOnly.Building()){
        auto a=worldOnly.Next(64,0);
        check(a.count&&a.stage==GiUpdateStageV1::Probes&&a.first==worldProbes);
        if(!a.count)return 1;
        worldProbes+=a.count;check(worldOnly.Submitted(a,++worldFence));
        check(worldOnly.MarkRead(worldFence));
        check(worldOnly.Complete(worldFence,worldFence,true));
    }
    check(worldProbes==630&&worldOnly.PublishedRevision()==1&&worldOnly.ActiveSlot()==1);
    check(worldOnly.Begin(2,630,0,worldFence));worldOnly.Cancel();
    std::cout<<"GI world-only probes="<<worldProbes<<" receiver_batches=0"<<std::endl;
    // Fresh completed timestamps drive budget; duplicate and out-of-order
    // samples cannot change it. Every variable-sized range is aligned.
    GiBudgetV1 b;
    check(b.Tier()==1);b.Observe(1,8000000);check(b.Tier()==0);
    b.Observe(1,1000000);b.Observe(0,1000000);check(b.Tier()==0);
    for(unsigned i=2;i<=7;++i)b.Observe(i,3000000);
    check(b.Tier()==2&&b.AlignedTier(32,true)==0&&b.AlignedTier(64,true)==1&&b.AlignedTier(128,true)==2);
    b.Observe(8,6000000);check(b.Tier()==1);
    b.Observe(9,7000000);check(b.Tier()==0);
    unsigned adaptiveRanges=0;std::uint64_t serial=10;
    for(unsigned run=1;run<=1000;++run){
        GiPipelineScheduleV1<4> adaptive;
        const unsigned np=run%630+1,nr=run*113%112640+1;
        check(adaptive.Begin(1,np,nr,0));
        unsigned pp=0,rr=0;
        while(adaptive.Building()){
            const auto time=(serial%11<5)?3000000ull:(serial%11<8)?6000000ull:9000000ull;
            b.Observe(serial,time);
            auto peek=adaptive.Next(32,8192);
            const bool probe=peek.stage==GiUpdateStageV1::Probes;
            const auto tier=b.AlignedTier(peek.first,probe);
            const auto batch=probe?b.Probe(tier):b.Receiver(tier);
            auto a=adaptive.Next(b.Probe(tier),b.Receiver(tier));
            check(a.count&&a.first%batch==0&&a.first==(probe?pp:rr));
            if(!a.count)return 1;
            if(probe)pp+=a.count;else{check(pp==np);rr+=a.count;}
            check(adaptive.Submitted(a,serial));check(adaptive.Complete(serial,serial,true));
            ++serial;++adaptiveRanges;
        }
        check(pp==np&&rr==nr&&adaptive.PublishedRevision()==1);
    }
    std::cout<<"GI adaptive ranges="<<adaptiveRanges<<" errors="<<errors<<std::endl;
    // Marginal timing samples must pair by exact submission serial.
    GiMarginalBudgetV1 marginal;
    check(marginal.Tier(true)==1&&marginal.Tier(false)==1);
    marginal.Submitted(1,0,64,false);
    marginal.Observe(1,false,4200000);marginal.Observe(2,true,1000000);
    check(marginal.Matched()==0);
    marginal.Observe(1,true,1200000);
    check(marginal.Matched()==1&&marginal.CostNs(true)==600000);
    marginal.Observe(1,true,5000000);check(marginal.Matched()==1);
    for(unsigned i=2;i<=3;++i){
        marginal.Submitted(i,0,64,false);
        marginal.Observe(i,true,1000000);marginal.Observe(i,false,4000000);
    }
    check(marginal.Tier(true)==2&&marginal.Tier(false)==1);
    check(marginal.AlignedTier(32,true)==0&&marginal.AlignedTier(64,true)==1);
    const auto probeCost=marginal.CostNs(true);
    marginal.Submitted(4,0,32,true);marginal.Observe(4,false,20000000);marginal.Observe(4,true,16000000);
    check(marginal.CostNs(true)==probeCost);
    marginal.Submitted(5,1,8192,false);marginal.Observe(5,false,9000000);marginal.Observe(5,true,1000000);
    check(marginal.Tier(true)==0&&marginal.Tier(false)==0&&marginal.BaseNs()==8000000);
    marginal.Submitted(6,0,32,false);marginal.Submitted(38,1,8192,false);
    marginal.Observe(6,false,9000000);marginal.Observe(6,true,2000000);
    check(marginal.Matched()==5);
    marginal.Observe(38,true,3000000);marginal.Observe(38,false,1000000);
    check(marginal.Matched()==5); // impossible durations rejected
    for(unsigned i=39;i<80;++i){marginal.Submitted(i,0,0,false);marginal.Observe(i,false,3000000);marginal.Observe(i,true,0);}
    check(marginal.Tier(true)==2&&marginal.Tier(false)==1&&marginal.Matched()==46);
    std::cout<<"GI marginal matched="<<marginal.Matched()<<" errors="<<errors<<std::endl;
    // A parameter allocation failure after Begin must consume that revision,
    // cancel without publishing, and permit retry at the next revision.
    GiPipelineScheduleV1<4> retry;
    check(retry.Begin(1,1,1,0));retry.Cancel();
    check(!retry.Building()&&retry.PublishedRevision()==0&&retry.PendingCount()==0);
    check(!retry.Begin(1,1,1,0));check(retry.Begin(2,1,1,0));
    check(retry.Submitted(retry.Next(1,1),1));
    check(retry.Submitted(retry.Next(1,1),2));
    check(retry.Complete(1,2,false));
    check(retry.Building()&&retry.PublishedRevision()==0&&!retry.Next(1,1).count);
    check(!retry.Begin(3,1,1,2));check(retry.Complete(2,2,true));
    check(!retry.Building()&&retry.PublishedRevision()==0);
    check(retry.Begin(3,1,1,2));check(retry.Submitted(retry.Next(1,1),3));
    check(retry.Submitted(retry.Next(1,1),4));check(retry.Complete(3,4,true));
    check(retry.PublishedRevision()==0);check(retry.Complete(4,4,true));
    check(retry.PublishedRevision()==3&&retry.ActiveSlot()==1);
    std::cout<<"GI pipeline revisions=2000 submitted="<<submitted<<" published="<<published<<" cancelled="<<cancelled<<" errors="<<errors<<std::endl;
    return errors?1:0;
}
