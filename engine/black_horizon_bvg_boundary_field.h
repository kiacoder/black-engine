#pragma once
#include "black_horizon_gi_world_field.h"
#include <algorithm>
#include <vector>
namespace black::horizon {
// Optional capture-only appendage. The original GIW5 bytes remain immutable.
// Every specialized list must be a sorted subset of the original leaf list.
inline bool ValidateBvgBoundaryFieldV1(std::span<const unsigned> source,std::span<const unsigned> t) noexcept {
    if(!ValidateGiWorldFieldV1(source)||source[0]!=kGiWorldMagicV5||t.size()>21000000||
       t.size()<source.size()+4||!std::equal(source.begin(),source.end(),t.begin()))return false;
    const auto p=source[15];const unsigned sub[]={8*((p&255u)-1),8*(((p>>8)&255u)-1),8*(((p>>16)&255u)-1)};
    const uint64_t cells=uint64_t(sub[0])*sub[1]*sub[2],rays=16ull*(uint64_t(sub[0])*sub[1]+uint64_t(sub[1])*sub[2]+uint64_t(sub[2])*sub[0]);
    const uint64_t maskEnd=source[4]+96ull*source[5]+cells,start=maskEnd+16*cells;
    const uint64_t base=source.size(),data=base+4+2*rays;
    if(t[base]!=0x42475631u||t[base+1]!=t.size()-base||t[base+2]!=rays||t[base+3]!=8800u||std::bit_cast<float>(source[11])>.0025f||data>t.size())return false;
    uint64_t cursor=0,entry=base+4;
    for(unsigned a=0;a<3;++a){const unsigned u=(a+1)%3,v=(a+2)%3;
        for(unsigned side=0;side<2;++side)for(unsigned j=0;j<sub[v];++j)for(unsigned i=0;i<sub[u];++i){
            unsigned xyz[3]{};xyz[a]=side?sub[a]-1:0;xyz[u]=i;xyz[v]=j;
            const uint64_t cell=(uint64_t(xyz[2])*sub[1]+xyz[1])*sub[0]+xyz[0];
            for(unsigned k=0;k<8;++k,entry+=2){
                if(t[entry]!=cursor)return false;
                const auto n=t[entry+1];const uint64_t oldEntry=maskEnd+cell*16+k*2;
                if(n==0xffffffffu)continue;
                const auto old=source[oldEntry+1];
                if(old==0xffffffffu||n>old||n>256||data+cursor+n>t.size())return false;
                const auto begin=source.begin()+start+source[oldEntry];const auto end=begin+old;
                unsigned previous=0;
                for(unsigned q=0;q<n;++q){
                    const unsigned id=t[data+cursor+q];
                    if((q&&id<=previous)||!std::binary_search(begin,end,id))return false;
                    previous=id;
                }
                cursor+=n;
            }
        }
    }
    return entry==data&&data+cursor==t.size();
}
// Runtime appendix, separate from the immutable GIW8 and surface chart data.
 // Promote only empty original lists. A specialized shell may be used only
 // when all eight original lists are bounded, so saved tests cannot change
 // shared traversal-budget exhaustion (8 * 256 leaves * 4 triangles <=8192).
inline std::vector<unsigned> BuildBvgFallbackShellV1(std::span<const unsigned> source,std::span<const unsigned> packed){
    if(!ValidateBvgBoundaryFieldV1(source,packed))return {};
    const auto p=source[15];const unsigned sub[]={8*((p&255u)-1),8*(((p>>8)&255u)-1),8*(((p>>16)&255u)-1)};
    const unsigned cells=sub[0]*sub[1]*sub[2],faces=2*(sub[0]*sub[1]+sub[1]*sub[2]+sub[2]*sub[0]);
    const unsigned table=source[4]+96*source[5]+cells;
    std::vector<unsigned> out(packed.begin()+source.size(),packed.end());
    unsigned narrowWords=unsigned(out.size());
    out.resize(narrowWords+cells+faces);
    for(unsigned cell=0;cell<cells;++cell){
        unsigned mask=0;
        for(unsigned k=0;k<8;++k)if(source[table+16*cell+2*k+1]==0)mask|=1u<<(2*k);
        out[narrowWords+cell]=mask;
    }
    unsigned face=0;
    for(unsigned a=0;a<3;++a){unsigned u=(a+1)%3,v=(a+2)%3;
        for(unsigned side=0;side<2;++side)for(unsigned j=0;j<sub[v];++j)for(unsigned i=0;i<sub[u];++i,++face){
            unsigned xyz[3]{};xyz[a]=side?sub[a]-1:0;xyz[u]=i;xyz[v]=j;
            unsigned cell=(xyz[2]*sub[1]+xyz[1])*sub[0]+xyz[0];
            bool bounded=true;for(unsigned k=0;k<8;++k)if(source[table+16*cell+2*k+1]==0xffffffffu)bounded=false;
            if(!bounded)continue;
            unsigned mask=0;
            for(unsigned k=0;k<8;++k)if(out[4+16*face+2*k+1]==0)mask|=1u<<(2*k);
            out[narrowWords+cells+face]=0x10000u|mask;
        }
    }
    return out;
}
// BFR1: selected per-ray octants, always sorted subsets of the original
// leaf list. All eight original lists must be bounded, preserving the
// shared traversal budgets even if the subset tests are skipped.
inline bool ValidateBvgFallbackRefinementV1(std::span<const unsigned> source,std::span<const unsigned> t){
    if(!ValidateGiWorldFieldV1(source)||source[0]!=kGiWorldMagicV5||
       t.size()<8||t.size()>4194304||t[0]!=0x42465231u||t[1]!=t.size()||!t[3]||t[3]>2048||t[6]||t[7])return false;
    std::uint64_t hash=14695981039346656037ull;
    for(unsigned w:source){hash^=w;hash*=1099511628211ull;}
    if(hash!=(std::uint64_t(t[4])|(std::uint64_t(t[5])<<32)))return false;
    const auto p=source[15];const unsigned sub[]={8*((p&255u)-1),8*(((p>>8)&255u)-1),8*(((p>>16)&255u)-1)};
    const std::uint64_t cells=std::uint64_t(sub[0])*sub[1]*sub[2],rays=cells*8;
    const std::uint64_t table=source[4]+96ull*source[5]+cells,oldData=table+2*rays;
    const std::uint64_t start=8+rays,data=start+16ull*t[3];
    if(t[2]!=rays||data>t.size())return false;
    unsigned selected=0;std::uint64_t cursor=0;
    for(std::uint64_t ray=0;ray<rays;++ray){
        if(!t[8+ray])continue;
        if(t[8+ray]!=++selected||selected>t[3])return false;
        for(unsigned k=0;k<8;++k)if(source[table+16*(ray/8)+2*k+1]==0xffffffffu)return false;
        const unsigned count=source[table+2*ray+1];
        const auto begin=source.begin()+oldData+source[table+2*ray];const auto end=begin+count;
        if(!count)return false;
        for(unsigned child=0;child<8;++child){
            const auto e=start+16ull*(selected-1)+2*child;
            const auto n=t[e+1];if(t[e]!=cursor||n>count||data+cursor+n>t.size())return false;
            unsigned previous=0;
            for(unsigned k=0;k<n;++k){const auto id=t[data+cursor+k];if((k&&id<=previous)||!std::binary_search(begin,end,id))return false;previous=id;}
            cursor+=n;
        }
    }
    return selected==t[3]&&data+cursor==t.size();
}
// BFS1 trusted offline conservative sentinel replacement; validate all
// cells atomically, retaining full traversal where the proof is unavailable.
inline bool ValidateBvgSentinelCacheV1(std::span<const unsigned> source,std::span<const unsigned> t){
    if(!ValidateGiWorldFieldV1(source)||source[0]!=kGiWorldMagicV5||
       t.size()<8||t.size()>4194304||t[0]!=0x42465331u||t[1]!=t.size()||!t[3]||t[3]>8192||t[6]||t[7])return false;
    std::uint64_t hash=14695981039346656037ull;
    for(unsigned w:source){hash^=w;hash*=1099511628211ull;}
    if(hash!=(std::uint64_t(t[4])|(std::uint64_t(t[5])<<32)))return false;
    const auto p=source[15];const unsigned sub[]={8*((p&255u)-1),8*(((p>>8)&255u)-1),8*(((p>>16)&255u)-1)};
    const std::uint64_t cells=std::uint64_t(sub[0])*sub[1]*sub[2],rays=cells*8;
    const std::uint64_t table=source[4]+96ull*source[5]+cells,oldData=table+2*rays;
    const std::uint64_t start=8+rays,data=start+4ull*t[3];
    if(t[2]!=rays||data>t.size())return false;
    unsigned selected=0;std::uint64_t cursor=0;
    for(std::uint64_t cell=0;cell<cells;++cell){
        bool any=false;for(unsigned k=0;k<8;++k)any|=t[8+cell*8+k]!=0;
        if(!any)continue;
        std::uint64_t nb=0,tb=0;
        for(unsigned k=0;k<8;++k){
            const auto ray=cell*8+k;
            const auto id=t[8+ray],count=source[table+2*ray+1];
            if(count!=0xffffffffu){
                if(id)return false;
                nb+=count;for(unsigned j=0;j<count;++j)tb+=source[16+4+12ull*source[oldData+source[table+2*ray]+j]+7];
                continue;
            }
            if(!id||id!=++selected||id>t[3])return false;
            const auto e=start+4ull*(id-1);
            const auto n=t[e+1],nodeBound=t[e+2],triBound=t[e+3];
            if(t[e]!=cursor||n>nodeBound||nodeBound>source[6]||triBound>source[7]||data+cursor+n>t.size())return false;
            unsigned previous=0;std::uint64_t triCount=0;
            for(unsigned j=0;j<n;++j){
                const auto leaf=t[data+cursor+j];
                if(leaf>=source[16]||(j&&leaf<=previous))return false;
                const auto c=source[16+4+12ull*leaf+7];
                if(!c)return false;
                triCount+=c;
                previous=leaf;
            }
            if(triCount!=triBound)return false;
            nb+=nodeBound;tb+=triBound;cursor+=n;
        }
        if(nb>source[6]||tb>source[7])return false;
    }
    return selected==t[3]&&data+cursor==t.size();
}
}
