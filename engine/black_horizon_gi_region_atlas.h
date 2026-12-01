#pragma once
#include "black_horizon_gi_live_update.h"
#include <memory>
namespace black::horizon {
// Bounded resident regional atlas. One region dispatch per frame, one frozen
// authored light state per atlas revision. Old complete atlas remains visible
// until every region finishes. This is a residency foundation, not disk paging.
class GiRegionAtlasV1 {
    using B=rhi::BufferHandle;
    using State=rhi::BufferState;
    rhi::IDevice* dev_=nullptr;
    B atlas_{};
    std::uint64_t bytes_=0,revision_=0,lastFence_=0;
    std::vector<std::shared_ptr<GiLiveUpdateV1>> regions_;
    // Retain exact immutable source words only in paging mode. Matching by
    // equality, not a hash or an externally supplied identity, prevents stale reuse.
    std::vector<std::shared_ptr<const GiRegionAssetV1>> sources_;
    std::vector<LocalLightV1> baseline_;
    unsigned reused_=0;
    std::shared_ptr<GiRegionComputePipelinesV1> pipelines_;
    std::vector<unsigned> offsets_;
    std::vector<bool> done_;
    std::vector<LocalLightV1> job_,published_;
    bool building_=false,initial_=true,publishRecorded_=false;
    unsigned cursor_=0,recorded_=UINT32_MAX;
public:
    GiRegionAtlasV1()=default;
    GiRegionAtlasV1(const GiRegionAtlasV1&)=delete;
    GiRegionAtlasV1& operator=(const GiRegionAtlasV1&)=delete;
    ~GiRegionAtlasV1(){
        if(dev_&&lastFence_)dev_->WaitForValue(lastFence_);
        regions_.clear();if(dev_&&atlas_)dev_->Destroy(atlas_);
    }
    bool Ready()const noexcept{return bool(atlas_);}
    std::shared_ptr<GiRegionComputePipelinesV1> SharedPipelines()const noexcept{return pipelines_;}
    unsigned ReusedRegions()const noexcept{return reused_;}
    std::uint64_t Bytes()const noexcept{return bytes_;}
    bool ReadyToPublish()const noexcept{return building_&&CompletedRegions()==RegionCount();}
    bool Building()const noexcept{return building_;}
    std::uint64_t Published()const noexcept{return revision_;}
    unsigned RegionCount()const noexcept{return unsigned(regions_.size());}
    unsigned CompletedRegions()const noexcept{return unsigned(std::count(done_.begin(),done_.end(),true));}
    bool Init(rhi::IDevice& dev,std::span<const GiRegionAssetV1> assets,unsigned groups,
        std::span<const LocalLightV1> lights,bool twoBounce=false,bool sparseGroups=false,std::shared_ptr<GiRegionComputePipelinesV1> pipelines={},const GiRegionAtlasV1* reuse=nullptr){
        if(dev_)return false;
        GiRegionAtlasLayoutV1 layout;if(!BuildGiRegionAtlasV1(assets,groups,layout,sparseGroups))return false;
        dev_=&dev;bytes_=layout.table.size()*4ull;
        rhi::BufferDesc b{};b.sizeBytes=bytes_;b.initialData=layout.table.data();
        b.usage=std::uint16_t(rhi::BufferUsage::StorageReadOnly)|std::uint16_t(rhi::BufferUsage::CopySource)|std::uint16_t(rhi::BufferUsage::CopyDestination);
        atlas_=dev.CreateBuffer(b);if(!atlas_)return false;
        offsets_=std::move(layout.payloadOffsets);
        pipelines_=pipelines?std::move(pipelines):std::make_shared<GiRegionComputePipelinesV1>();
        if(sparseGroups){
            std::uint64_t sourceBytes=0;
            for(const auto& a:assets){
                sourceBytes+=4ull*(a.snapshot.size()+a.table.size()+a.groupMap.size());
                if(sourceBytes>128ull*1024*1024)return false;
            }
            baseline_.assign(lights.begin(),lights.end());
        }
        const bool canReuse=sparseGroups&&reuse&&reuse->dev_==&dev&&!reuse->Building()&&
            reuse->Published()&&reuse->pipelines_==pipelines_&&pipelines_->twoBounce==twoBounce&&
            reuse->baseline_.size()==lights.size()&&std::equal(lights.begin(),lights.end(),reuse->baseline_.begin());
        std::vector<bool> used(canReuse?reuse->sources_.size():0);
        for(const auto& a:assets){
            std::shared_ptr<GiLiveUpdateV1> u;
            std::shared_ptr<const GiRegionAssetV1> source;
            if(canReuse)for(unsigned j=0;j<reuse->sources_.size();++j){
                const auto& old=*reuse->sources_[j];
                if(!used[j]&&old.snapshot==a.snapshot&&old.table==a.table&&old.groupMap==a.groupMap){
                    u=reuse->regions_[j];source=reuse->sources_[j];used[j]=true;++reused_;break;
                }
            }
            if(!u){
                u=std::make_shared<GiLiveUpdateV1>();
                if(!u->Init(dev,a.snapshot,a.table,lights,true,false,false,0,true,true,twoBounce,true,pipelines_))return false;
                if(sparseGroups)source=std::make_shared<const GiRegionAssetV1>(a);
            }
            regions_.push_back(std::move(u));
            if(sparseGroups)sources_.push_back(std::move(source));
        }
        published_.assign(lights.begin(),lights.end());done_.resize(regions_.size());
        return true;
    }
    // Called on render thread. A queued authored edit is coalesced, never
    // mixed into individual region jobs before the current atlas publishes.
    bool Prepare(std::span<const LocalLightV1> lights){
        if(!Ready()||lights.size()!=published_.size())return false;
        if(!building_&&(initial_||!std::equal(lights.begin(),lights.end(),published_.begin()))){
            job_.assign(lights.begin(),lights.end());std::fill(done_.begin(),done_.end(),false);
            building_=true;cursor_=0;
        }
        if(!building_)return true;
        for(unsigned n=0;n<regions_.size();++n){
            const auto i=(cursor_+n)%unsigned(regions_.size());
            if(done_[i])continue;
            auto& u=*regions_[i];
            if(!u.Prepare(job_)||u.Failed())return false;
            if(!u.Building()&&u.TransportReady()&&u.PublishedGeneration()==u.RequestedGeneration()){
                done_[i]=true;continue;
            }
            cursor_=i;break;
        }
        return true;
    }
    bool CopyDisplay(rhi::CommandListHandle cmd,B combined){
        return dev_->TransitionBuffer(cmd,atlas_,State::CopySource)&&dev_->TransitionBuffer(cmd,combined,State::CopyDestination)&&dev_->CopyBuffer(cmd,atlas_,0,combined,144*4,bytes_);
    }
    bool Record(rhi::CommandListHandle cmd,B combined,bool replaced,bool publishLocal=true){
        recorded_=UINT32_MAX;publishRecorded_=false;
        const bool complete=building_&&CompletedRegions()==RegionCount();
        if(complete){
            for(unsigned i=0;i<regions_.size();++i)
                if(!regions_[i]->CopyActivePayload(cmd,atlas_,offsets_[i]*4ull))return false;
            publishRecorded_=true;
        }else if(building_){
            if(done_[cursor_])return false;
            if(!regions_[cursor_]->Record(cmd,B{},false,false))return false;
            recorded_=cursor_;
        }
        if(publishLocal&&(complete||replaced||initial_)){
            if(!dev_->TransitionBuffer(cmd,atlas_,State::CopySource)||
               !dev_->TransitionBuffer(cmd,combined,State::CopyDestination)||
               !dev_->CopyBuffer(cmd,atlas_,0,combined,144*4,bytes_))return false;
        }
        return true;
    }
    bool Submitted(std::uint64_t fence){
        lastFence_=fence;
        if(recorded_!=UINT32_MAX){
            if(!regions_[recorded_]->Submitted(fence))return false;
            cursor_=(recorded_+1)%unsigned(regions_.size());recorded_=UINT32_MAX;
        }
        if(publishRecorded_){
            for(auto& u:regions_)if(!u->MarkAtlasRead(fence))return false;
            published_=job_;initial_=false;building_=false;++revision_;publishRecorded_=false;
        }
        return true;
    }
};
}
