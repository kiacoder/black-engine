#pragma once
#include "black_horizon_clustered_lighting.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <span>
#include <limits>
#include <vector>

namespace black::horizon {
// Deferred light-list ABI v1. All offsets are uint32 word offsets.
// Original light order is preserved. A fallback is explicit, never an empty list.
// View-space +Z forward; equally spaced normalized XY cells, logarithmic Z.
struct DeferredLightListsV1 {
    static constexpr uint32_t magic=0x314C4442u; // BDL1
    static constexpr uint32_t headerWords=10;
    static constexpr uint32_t maxLights=4096, maxWords=8u*1024u*1024u;
    enum class Mode:uint32_t { Indexed=0, AllLights=1 };
    struct Selection { bool allLights=true; std::span<const uint32_t> indices{}; };
    std::vector<uint32_t> words;
    // Input lights must be in view space and remain paired with this table.
    // Invalid inputs leave the old output intact; exhausted capacity publishes
    // an explicit all-light table. No shader may infer "no lights" from failure.
    bool Build(const LightClusterDescV1& desc,std::span<const LocalLightV1> lights,
               uint32_t budgetWords=maxWords) {
        const uint64_t xy=uint64_t(desc.tilesX)*desc.tilesY;
        if(!desc.tilesX||!desc.tilesY||!desc.slices||xy>262144||
           xy*desc.slices>262144||lights.size()>maxLights||
           budgetWords<headerWords||budgetWords>maxWords||
           !std::isfinite(desc.nearZ)||!std::isfinite(desc.farZ)||
           desc.nearZ<=0||desc.farZ<=desc.nearZ||
           !std::isfinite(desc.tanHalfX)||!std::isfinite(desc.tanHalfY)||
           desc.tanHalfX<=0||desc.tanHalfY<=0||
           !desc.maxReferences||desc.maxReferences>32u*1024u*1024u)
            return false;
        for(const auto& l:lights)if(!Validate(l))return false;
        const uint32_t cells=uint32_t(xy*desc.slices);
        const uint32_t edgeWords=desc.tilesX+desc.tilesY+desc.slices+3;
        const uint32_t offsetBase=headerWords+edgeWords;
        const uint32_t indexBase=offsetBase+cells+1;
        std::vector<uint32_t> next{magic,uint32_t(Mode::AllLights),
            uint32_t(lights.size()),desc.tilesX,desc.tilesY,desc.slices,0,0,0,headerWords};
        const auto fallback=[&](){words=std::move(next);return true;};
        if(indexBase>=budgetWords)return fallback();
        // Float edge encoding is part of the future shader ABI. Inflate
        // culling radii to cover edge rounding; the shader still uses original
        // lights for exact finite-radius shading.
        std::vector<LocalLightV1> inflated(lights.begin(),lights.end());
        const double edgePad=8.0*std::numeric_limits<float>::epsilon()*
            double(desc.farZ)*(1.0+double(desc.tanHalfX)+desc.tanHalfY);
        for(auto& l:inflated){
            const double r=double(l.radius)+edgePad;
            if(r>=std::numeric_limits<float>::max())return fallback();
            l.radius=std::nextafter(float(r),std::numeric_limits<float>::infinity());
            if(!std::isfinite(l.radius))return fallback();
        }
        auto bounded=desc;
        bounded.maxReferences=std::min(desc.maxReferences,budgetWords-indexBase);
        // Use the existing separable conservative algorithm, not another
        // brute-force frustum implementation.
        bounded.separableAssignment=true;
        LightClusterGridV1 grid;
        if(!BuildLightClusterGridV1(bounded,inflated,grid))return fallback();
        const auto appendEdges=[&](const std::vector<double>& edges){
            float previous=0;
            for(size_t i=0;i<edges.size();++i){
                const float f=float(edges[i]);
                if(!std::isfinite(f)||(i&&f<=previous))return false;
                next.push_back(std::bit_cast<uint32_t>(f));previous=f;
            }
            return true;
        };
        if(!appendEdges(grid.xEdges)||!appendEdges(grid.yEdges)||!appendEdges(grid.zEdges)){
            next.resize(headerWords);return fallback();
        }
        next[1]=uint32_t(Mode::Indexed);next[6]=offsetBase;
        next[7]=indexBase;next[8]=uint32_t(grid.indices.size());
        next[9]=indexBase+next[8];
        next.insert(next.end(),grid.offsets.begin(),grid.offsets.end());
        next.insert(next.end(),grid.indices.begin(),grid.indices.end());
        words=std::move(next);return true;
    }
    // CPU decoder/oracle for the future native shader consumer. Uncertain
    // position, invalid header or out-of-domain receiver uses all lights.
    Selection Select(const Float3& p) const noexcept {
        if(words.size()<headerWords||words[0]!=magic||
           words[1]!=uint32_t(Mode::Indexed)||words[9]!=words.size()||
           words[2]>maxLights||!std::isfinite(p[0])||!std::isfinite(p[1])||
           !std::isfinite(p[2])||p[2]<=0)return {};
        const uint32_t nx=words[3],ny=words[4],nz=words[5];
        const uint64_t xy=uint64_t(nx)*ny;
        if(!nx||!ny||!nz||xy>262144||xy*nz>262144)return {};
        const uint64_t offsets=uint64_t(headerWords)+nx+ny+nz+3;
        const uint64_t indices=offsets+xy*nz+1;
        if(offsets!=words[6]||indices!=words[7]||
           indices+words[8]!=words.size())return {};
        const auto locate=[&](uint32_t base,uint32_t n,float v,uint32_t& cell){
            const auto edge=[&](uint32_t i){return std::bit_cast<float>(words[base+i]);};
            if(!std::isfinite(v)||v<edge(0)||v>edge(n))return false;
            uint32_t lo=0,hi=n;
            while(lo+1<hi){const uint32_t mid=lo+(hi-lo)/2;
                if(v<edge(mid))hi=mid;else lo=mid;}
            cell=lo;return true;
        };
        uint32_t x,y,z;
        if(!locate(headerWords,nx,p[0]/p[2],x)||
           !locate(headerWords+nx+1,ny,p[1]/p[2],y)||
           !locate(headerWords+nx+ny+2,nz,p[2],z))return {};
        const uint32_t cell=(z*ny+y)*nx+x;
        const uint32_t a=words[words[6]+cell],b=words[words[6]+cell+1];
        if(a>b||b>words[8])return {};
        const auto list=std::span<const uint32_t>(words).subspan(words[7]+a,b-a);
        uint32_t prev=0;
        for(size_t i=0;i<list.size();++i){
            if(list[i]>=words[2]||(i&&list[i]<=prev))return {};
            prev=list[i];
        }
        return {false,list};
    }
};
}
