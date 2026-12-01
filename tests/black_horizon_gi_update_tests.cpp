#include "black_horizon_gi_update.h"
#include <iostream>
using namespace black::horizon;
int main(){
    GiUpdateScheduleV1 s;unsigned errors=0;auto check=[&](bool v){if(!v)++errors;};
    check(s.MarkRead(1));check(s.Begin(1,7,13,0));check(!s.Begin(2,7,13,1));
    auto a=s.Next(3,5);check(a.first==0&&a.count==3&&a.slot==1);
    check(s.Submitted(a,2));check(!s.Complete(2,1,true));check(!s.Next(3,5).count);
    check(s.MarkRead(3));check(s.Complete(2,2,true));check(s.PublishedRevision()==0);
    a=s.Next(3,5);check(a.first==3&&a.count==3);check(s.Submitted(a,4));s.Cancel();
    check(!s.Begin(2,7,13,4));check(s.Complete(4,4,true));check(s.PublishedRevision()==0);
    check(!s.Begin(1,7,13,4));check(s.Begin(2,7,13,4));
    unsigned p=0,r=0;std::uint64_t f=4;
    while(s.Building()){
        a=s.Next(3,5);check(a.count>0);
        if(a.stage==GiUpdateStageV1::Probes){check(a.first==p&&a.count<=3);p+=a.count;}
        else{check(p==7&&a.first==r&&a.count<=5);r+=a.count;}
        check(s.Submitted(a,++f));check(s.Complete(f,f,true));
    }
    check(p==7&&r==13&&s.ActiveSlot()==1&&s.PublishedRevision()==2);
    check(!s.Begin(3,1,1,2));check(s.Begin(3,1,1,f));a=s.Next(1,1);
    check(s.Submitted(a,++f));check(s.Complete(f,f,false));check(s.ActiveSlot()==1&&s.PublishedRevision()==2);
    check(s.Begin(4,1,1,f));s.Cancel();check(!s.Building());
    check(!s.Begin(5,0,1,f));check(!s.Begin(5,1,262145,f));
    // Stress varying budgets and cancellation, maintaining exact coverage.
    for(unsigned rev=6;rev<1006;++rev){
        unsigned np=1+rev%73,nr=1+rev%129;check(s.Begin(rev,np,nr,f));p=r=0;
        auto old=s.PublishedRevision();auto slot=s.ActiveSlot();
        while(s.Building()){
            a=s.Next(1+rev%19,1+rev%31);check(a.slot==1-slot&&a.revision==rev);
            if(a.stage==GiUpdateStageV1::Probes){check(a.first==p);p+=a.count;}
            else{check(p==np&&a.first==r);r+=a.count;}
            check(s.Submitted(a,++f));check(!s.Complete(f,f-1,true));
            bool fail=rev%7==0&&r>nr/2;check(s.Complete(f,f,!fail));
            if(fail){check(s.PublishedRevision()==old&&s.ActiveSlot()==slot);break;}
            if(s.Building())check(s.PublishedRevision()==old&&s.ActiveSlot()==slot);
            else check(p==np&&r==nr&&s.PublishedRevision()==rev&&s.ActiveSlot()==1-slot);
        }
        check(s.MarkRead(++f));
    }
    std::cout<<"GI update scheduler 1000 revisions errors="<<errors<<std::endl;return errors?1:0;
}
