#pragma once
#include "black_horizon_gi_diagnostics.h"
#include "black_horizon_gi_region_atlas.h"
namespace black::horizon {
// Caller supplies a conservative set of required world volumes (e.g. visible
// scene cells) rather than camera distance alone. A required page never
// disappears due to a discretionary prefetch budget.
struct GiPageBoundsV1 {std::array<double,3> lo{},hi{};};
struct GiRegionPageMetaV1 {
    unsigned id=0,charts=0,receivers=0;
    std::uint64_t assetBytes=0;
    GiPageBoundsV1 bounds;
};
struct GiRegionPageBudgetV1 {
    unsigned regions=8,charts=16,receivers=262144;
    std::uint64_t assetBytes=128ull*1024*1024;
};
struct GiRegionPagePlanV1 {
    std::vector<unsigned> required,resident;
    std::uint64_t assetBytes=0;
};
inline bool PlanGiRegionPagesV1(std::span<const GiRegionPageMetaV1> catalog,
    std::span<const GiPageBoundsV1> requiredVolumes,std::span<const unsigned> current,
    double prefetch,const GiRegionPageBudgetV1& budget,GiRegionPagePlanV1& out) noexcept{
    auto valid=[](const GiPageBoundsV1& b){
        for(unsigned a=0;a<3;++a)if(!std::isfinite(b.lo[a])||!std::isfinite(b.hi[a])||b.lo[a]>b.hi[a])return false;
        return true;
    };
    if(catalog.empty()||catalog.size()>65536||requiredVolumes.empty()||requiredVolumes.size()>64||
       !std::isfinite(prefetch)||prefetch<0||prefetch>1e5||!budget.regions||budget.regions>8||
       !budget.charts||budget.charts>16||!budget.receivers||budget.receivers>262144||!budget.assetBytes)return false;
    try{
        for(auto& b:requiredVolumes)if(!valid(b))return false;
        struct Choice{const GiRegionPageMetaV1* p;double distance;bool resident;};
        std::vector<unsigned> ids;std::vector<Choice> mandatory,optional;
        for(const auto& p:catalog){
            if(!p.id||!p.charts||p.charts>16||!p.receivers||p.receivers>262144||!p.assetBytes||!valid(p.bounds))return false;
            ids.push_back(p.id);
            double best=std::numeric_limits<double>::infinity();
            for(auto& b:requiredVolumes){
                double d2=0;
                for(unsigned a=0;a<3;++a){
                    double d=(std::max)({0.,p.bounds.lo[a]-b.hi[a],b.lo[a]-p.bounds.hi[a]});
                    d2+=d*d;
                }
                best=(std::min)(best,d2);
            }
            Choice c{&p,best,std::find(current.begin(),current.end(),p.id)!=current.end()};
            if(best==0)mandatory.push_back(c);else if(best<=prefetch*prefetch)optional.push_back(c);
        }
        std::sort(ids.begin(),ids.end());if(std::adjacent_find(ids.begin(),ids.end())!=ids.end())return false;
        GiRegionPagePlanV1 next;unsigned charts=0,receivers=0;
        auto add=[&](const Choice& c){
            const auto& p=*c.p;
            if(next.resident.size()>=budget.regions||p.charts>budget.charts-charts||
               p.receivers>budget.receivers-receivers||p.assetBytes>budget.assetBytes-next.assetBytes)return false;
            next.resident.push_back(p.id);charts+=p.charts;receivers+=p.receivers;next.assetBytes+=p.assetBytes;return true;
        };
        std::sort(mandatory.begin(),mandatory.end(),[](auto a,auto b){return a.p->id<b.p->id;});
        for(auto c:mandatory){if(!add(c))return false;next.required.push_back(c.p->id);}
        std::sort(optional.begin(),optional.end(),[](auto a,auto b){
            if(a.resident!=b.resident)return a.resident>b.resident;
            if(a.distance!=b.distance)return a.distance<b.distance;return a.p->id<b.p->id;
        });
        for(auto c:optional)add(c);
        std::sort(next.resident.begin(),next.resident.end());
        out=std::move(next);return true;
    }catch(...){ReportGiCaughtExceptionV1("region_paging", __func__);return false;}
}
// Double-resident page-set replacement. GPU resource creation is synchronous;
// candidate transport is amortized, publication is atomic, and retired atlas
// destruction occurs only after its final queue fence completes.
class GiRegionPageSwitcherV1 {
    using Atlas=GiRegionAtlasV1;using B=rhi::BufferHandle;
    rhi::IDevice* dev_=nullptr;
    std::unique_ptr<Atlas> active_,candidate_,retired_;
    std::uint64_t retiredFence_=0,capacityBytes_=0,epoch_=0,lastFence_=0,revision_=0;
    bool candidateRecorded_=false,swapRecorded_=false;
public:
    ~GiRegionPageSwitcherV1(){if(dev_&&lastFence_)dev_->WaitForValue(lastFence_);}
    bool Ready()const noexcept{return bool(active_);}
    bool Pending()const noexcept{return bool(candidate_);}
    std::uint64_t Epoch()const noexcept{return epoch_;}
    std::uint64_t Published()const noexcept{return revision_;}
    unsigned RegionCount()const noexcept{return active_?active_->RegionCount():0;}
    unsigned CompletedRegions()const noexcept{return candidate_?candidate_->CompletedRegions():active_?active_->CompletedRegions():0;}
    unsigned ReusedRegions()const noexcept{return candidate_?candidate_->ReusedRegions():active_?active_->ReusedRegions():0;}
    std::uint64_t ActiveBytes()const noexcept{return active_?active_->Bytes():0;}
    bool Building()const noexcept{return candidate_|| (active_&&active_->Building());}
    bool Init(rhi::IDevice& dev,std::span<const GiRegionAssetV1> assets,unsigned groups,
        std::span<const LocalLightV1> baseline,std::uint64_t capacityBytes,bool twoBounce=false){
        if(dev_||!capacityBytes)return false;
        GiRegionAtlasLayoutV1 l;if(!BuildGiRegionAtlasV1(assets,groups,l,true)||l.table.size()*4ull>capacityBytes)return false;
        auto next=std::make_unique<Atlas>();
        if(!next->Init(dev,assets,groups,baseline,twoBounce,true))return false;
        dev_=&dev;capacityBytes_=capacityBytes;active_=std::move(next);return true;
    }
    void Collect(){
        if(retired_&&dev_->CompletedValue()>=retiredFence_)retired_.reset();
    }
    bool CanStage(){
        if(!Ready()||candidate_||active_->Building()||!active_->Published())return false;
        Collect();return !retired_;
    }
    // Render-thread only, before command recording. The displayed atlas
    // remains intact; pending work is retired after the last submitted fence.
    bool CancelPending(){
        if(!candidate_)return true;
        Collect();if(retired_)return false;
        retired_=std::move(candidate_);retiredFence_=lastFence_;return true;
    }
    bool Stage(std::span<const GiRegionAssetV1> assets,unsigned groups,
        std::span<const LocalLightV1> baseline,bool twoBounce=false,bool reuse=true){
        if(!CanStage())return false;
        GiRegionAtlasLayoutV1 l;if(!BuildGiRegionAtlasV1(assets,groups,l,true)||l.table.size()*4ull>capacityBytes_)return false;
        auto next=std::make_unique<Atlas>();
        if(!next->Init(*dev_,assets,groups,baseline,twoBounce,true,active_->SharedPipelines(),reuse?active_.get():nullptr))return false;
        candidate_=std::move(next);return true;
    }
    bool Prepare(std::span<const LocalLightV1> lights){
        if(!Ready())return false;Collect();
        return candidate_?candidate_->Prepare(lights):active_->Prepare(lights);
    }
    bool Record(rhi::CommandListHandle cmd,B combined,bool replaced){
        candidateRecorded_=bool(candidate_);swapRecorded_=candidate_&&candidate_->ReadyToPublish();
        if(!candidate_)return active_->Record(cmd,combined,replaced);
        if(!candidate_->Record(cmd,combined,false,swapRecorded_))return false;
        if(!swapRecorded_&&replaced&&!active_->CopyDisplay(cmd,combined))return false;
        return true;
    }
    bool Submitted(std::uint64_t fence){
        lastFence_=fence;
        if(!candidateRecorded_){const auto before=active_->Published();if(!active_->Submitted(fence))return false;if(active_->Published()!=before)++revision_;return true;}
        if(!candidate_||!candidate_->Submitted(fence))return false;
        if(swapRecorded_){
            if(retired_)return false;
            retired_=std::move(active_);retiredFence_=fence;active_=std::move(candidate_);++epoch_;++revision_;
        }
        candidateRecorded_=swapRecorded_=false;return true;
    }
};
}
