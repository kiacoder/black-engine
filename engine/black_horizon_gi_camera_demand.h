#pragma once
#include "black_horizon_gi_diagnostics.h"
#include "black_horizon_gi_region_page_reader.h"
#include "black_math.h"
namespace black::horizon {
// Bounds match the shader's chart acceptance slab, including its 0.021m
// edge clamp. Extra slack covers FP32 reconstructed world position.
struct GiPageChartBoundsV1 {
    unsigned id=0;
    std::vector<GiPageBoundsV1> charts;
};
inline bool BuildGiPageChartBoundsV1(unsigned id,std::span<const unsigned> table,
    GiPageChartBoundsV1& out) noexcept{
    if(!id||table.empty()||!table[0]||table[0]>16||table.size()<1+12ull*table[0])return false;
    try{
        GiPageChartBoundsV1 next;next.id=id;
        const auto f=[](unsigned w){return double(std::bit_cast<float>(w));};
        for(unsigned j=0;j<table[0];++j){
            const unsigned p=1+12*j,face=table[p+1];
            if(face>5)return false;
            const unsigned axis=face/2,u=axis==0?1:0,v=axis==2?1:2;
            GiPageBoundsV1 b;
            b.lo[axis]=f(table[p+4])-f(table[p+9]);b.hi[axis]=f(table[p+4])+f(table[p+9]);
            b.lo[u]=f(table[p+5])-.021;b.hi[u]=f(table[p+7])+.021;
            b.lo[v]=f(table[p+6])-.021;b.hi[v]=f(table[p+8])+.021;
            for(unsigned a=0;a<3;++a){
                if(!std::isfinite(b.lo[a])||!std::isfinite(b.hi[a])||b.lo[a]>b.hi[a])return false;
                b.lo[a]-=.01;b.hi[a]+=.01;
            }
            next.charts.push_back(b);
        }
        out=std::move(next);return true;
    }catch(...){ReportGiCaughtExceptionV1("camera_demand", __func__);return false;}
}
inline bool GiChartIntersectsFrustumV1(const GiPageBoundsV1& b,const math::Mat4& vp,
    double guard=1.) noexcept{
    // Row-vector RH, D3D [0,1] clip depth. A positive-vertex plane
    // test is conservative (false positives allowed, never corner-only).
    if(!std::isfinite(guard)||guard<1)return true;
    for(float v:vp.values)if(!std::isfinite(v))return true;
    for(unsigned a=0;a<3;++a)if(!std::isfinite(b.lo[a])||!std::isfinite(b.hi[a])||b.lo[a]>b.hi[a])return true;
    for(unsigned p=0;p<6;++p){
        double plane[4]{};
        for(unsigned a=0;a<4;++a){
            if(p<4)plane[a]=guard*vp.at(a,3)+(p%2?-1.:1.)*vp.at(a,p/2);
            else plane[a]=p==4?vp.at(a,2):double(vp.at(a,3))-vp.at(a,2);
        }
        double d=plane[3],scale=std::abs(d);
        for(unsigned a=0;a<3;++a){
            const double term=plane[a]*(plane[a]>=0?b.hi[a]:b.lo[a]);
            d+=term;scale+=std::abs(term);
        }
        if(d < -1e-5*(std::max)(1.,scale))return false;
    }
    return true;
}
inline bool GiPagesContainV1(std::span<const unsigned> resident,std::span<const unsigned> required) noexcept{
    return std::all_of(required.begin(),required.end(),[&](unsigned id){return std::find(resident.begin(),resident.end(),id)!=resident.end();});
}
struct GiCameraPageDemandV1 {
    std::vector<unsigned> required,prefetch;
};
inline bool ComputeGiCameraDemandV1(std::span<const GiPageChartBoundsV1> pages,const math::Mat4& vp,
    double guard,GiCameraPageDemandV1& out) noexcept{
    if(pages.empty()||pages.size()>65536||!std::isfinite(guard)||guard<1||guard>8)return false;
    try{
        GiCameraPageDemandV1 next;std::vector<unsigned> ids;
        for(auto& page:pages){
            if(!page.id||page.charts.empty()||page.charts.size()>16)return false;
            ids.push_back(page.id);
            bool visible=false,prefetch=false;
            for(auto& chart:page.charts){
                visible|=GiChartIntersectsFrustumV1(chart,vp);
                prefetch|=GiChartIntersectsFrustumV1(chart,vp,guard);
            }
            if(visible)next.required.push_back(page.id);
            if(visible||prefetch)next.prefetch.push_back(page.id);
        }
        std::sort(ids.begin(),ids.end());if(std::adjacent_find(ids.begin(),ids.end())!=ids.end())return false;
        std::sort(next.required.begin(),next.required.end());std::sort(next.prefetch.begin(),next.prefetch.end());
        out=std::move(next);return true;
    }catch(...){ReportGiCaughtExceptionV1("camera_demand", __func__);return false;}
}
// A bounded camera policy. Add prefetch pages immediately; evict only after
// stable demand, and only when mandatory coverage remains. The application
// must provide a fallback for teleport/camera motion outrunning prefetch.
class GiCameraPagePolicyV1 {
    std::vector<unsigned> last_;
    unsigned stable_=0;
public:
    bool Plan(const GiCameraPageDemandV1& demand,std::span<const unsigned> active,
        unsigned evictionDelay,std::vector<unsigned>& target){
        if(!evictionDelay||evictionDelay>1000)return false;
        if(last_==demand.prefetch){if(stable_<evictionDelay)++stable_;}
        else{last_=demand.prefetch;stable_=1;}
        target.assign(active.begin(),active.end());
        if(stable_>=evictionDelay&&!demand.prefetch.empty())target=demand.prefetch;
        else for(unsigned id:demand.prefetch)if(std::find(target.begin(),target.end(),id)==target.end())target.push_back(id);
        std::sort(target.begin(),target.end());
        return target.size()<=8&&GiPagesContainV1(target,demand.required);
    }
};
}
