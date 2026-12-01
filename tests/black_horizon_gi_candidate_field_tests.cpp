#include "black_horizon_gi_world_field.h"
#include <iostream>
#include <vector>
#include <bit>
using namespace black::horizon;
using Words=std::vector<unsigned>;
int main(){
    constexpr unsigned cells=512,probes=8,geometry=28;
    constexpr unsigned mask=16+geometry+96*probes,table=mask+cells,lists=table+16*cells;
    Words f(lists+2,0);
    f[0]=kGiWorldMagicV5;f[1]=unsigned(f.size());f[2]=16;f[3]=geometry;f[4]=16+geometry;
    f[5]=probes;f[6]=f[7]=8192;f[11]=std::bit_cast<unsigned>(.002f);
    f[12]=f[13]=f[14]=std::bit_cast<unsigned>(1.f);f[15]=0x020202;
    f[16]=1;f[17]=1;f[18]=16;f[19]=1;
    f[16+4+7]=1;f[16+4+8]=1;
    // Two entries refer to the same valid leaf independently.
    f[table+1]=1;f[table+2]=1;f[table+3]=1;
    for(unsigned i=table+4;i<lists;i+=2)f[i]=2;
    unsigned passed=0;
    auto expect=[&](const char* name,const Words& w,bool valid){
        if(ValidateGiWorldFieldV1(w)!=valid){std::cerr<<"FAIL "<<name<<"\n";return false;}
        ++passed;return true;
    };
    if(!expect("valid",f,true))return 1;
    auto bad=[&](const char* name,unsigned i,unsigned v){auto w=f;w[i]=v;return expect(name,w,false);};
    if(!bad("offset",table+2,0)||!bad("count",table+1,257)||
       !bad("leaf",lists,1)||!bad("invalid budget",6,4096)||
       !bad("invalid mask",mask,3)||!bad("invalid length",1,0)||
       !bad("invalid magic",0,0)||!bad("invalid dimensions",15,0))return 1;
    auto w=f;w[table+1]=2;w[table+2]=2;w[table+3]=0;
    if(!expect("duplicate leaf",w,false))return 1;
    w=f;w.pop_back();w[1]=unsigned(w.size());
    if(!expect("truncated list",w,false))return 1;
    w=f;w.push_back(0);w[1]=unsigned(w.size());
    if(!expect("unreferenced data",w,false))return 1;
    w=f;w[table+4+1]=0xffffffffu;
    if(!expect("fallback sentinel",w,true))return 1;
    std::cout<<"PASS "<<passed<<" GI candidate field cases\n";
}
