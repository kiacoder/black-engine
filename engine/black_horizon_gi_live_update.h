#pragma once
#include "black_horizon_gi_pipeline_schedule.h"
#include "black_horizon_gi_budget.h"
#include "black_horizon_gi_scene.h"
#include "shaders/black_horizon_gi_blend_sources.h"
#include "shaders/black_horizon_gi_visibility_range_sources.h"
#include "shaders/black_horizon_gi_visibility_selective_sources.h"
#include "shaders/black_horizon_gi_moving_transport_sources.h"
#include "shaders/black_horizon_gi_two_bounce_sources.h"
#include "shaders/black_horizon_gi_fast_receiver_sources.h"
#include "black_horizon_gi_surface_table.h"
#include "black_horizon_gi_region_layout.h"
#include "black_horizon_clustered_lighting.h"
#include "shaders/black_horizon_gi_update_sources.h"
#include "shaders/black_horizon_gi_pack_sources.h"
#include "rhi/rhi_device.h"
#include <cstring>
#include <vector>
#include <iostream>
namespace black::horizon {
// Immutable pipelines shared only by generic fast/moving/chunked regional
// instances on the same RHI device. The owner drains queue work before
// releasing the last reference; each instance retains separate data buffers.
struct GiRegionComputePipelinesV1 {
    rhi::IDevice* dev=nullptr;
    bool twoBounce=false;
    rhi::ComputePipelineHandle bake{},sample{},scan{},visibility{};
    GiRegionComputePipelinesV1()=default;
    GiRegionComputePipelinesV1(const GiRegionComputePipelinesV1&)=delete;
    GiRegionComputePipelinesV1& operator=(const GiRegionComputePipelinesV1&)=delete;
    ~GiRegionComputePipelinesV1(){if(dev)for(auto p:{bake,sample,scan,visibility})if(p)dev->Destroy(p);}
};
// Experimental trusted regional snapshot, fixed light slots and fixed geometry. The renderer
// guards scene geometry revisions. GPU candidates never alias the shadow prefix.
class GiLiveUpdateV1 {
    using Words=std::vector<std::uint32_t>;
    using B=rhi::BufferHandle;
    using P=rhi::ComputePipelineHandle;
    using State=rhi::BufferState;
    rhi::IDevice* dev_=nullptr;
    GiPipelineScheduleV1<4> schedule_;
    Words params_;
    using Energy=std::array<unsigned,64*7>; // bounded point slots; upload only live records
    static constexpr unsigned energyWords=42;
    Energy requested_{},job_{},publishedParams_{},failedParams_{};
    bool failed_=false,fast_=false,maskBuilt_=false,maskRecorded_=false;
    bool adaptive_=false,marginal_=false,moving_=false,chunkedMask_=false,twoBounce_=false,worldOnly_=false;
    bool transportDirty_=false,generic_=false,selective_=false,selectiveRefresh_=false;
    unsigned maskCursor_=0,maskRecordedCount_=0,submittedMaskCount_=0;
    static constexpr unsigned maskBudget=16384;
    std::vector<B> maskCfg_;
    std::uint64_t requestedGeneration_=0,jobGeneration_=0,publishedGeneration_=0;
    std::uint64_t geometryGeneration_=0,jobGeometry_=0,publishedGeometry_=0,lastGeometryFence_=0;
    GiBudgetV1 budget_;
    GiMarginalBudgetV1 marginalBudget_;

    std::vector<LocalLightV1> initialLights_;
    std::vector<unsigned> lightMap_;
    std::vector<B> owned_;
    struct Batch {B range{},pack{},scan{};};
    std::vector<Batch> probeCfg_,receiverCfg_;
    std::array<std::vector<Batch>,3> adaptiveProbe_,adaptiveReceiver_;
    B scene_{},queries_{},lobes_{},receivers_{},mask_{},status_{},read_[4]{},slots_[2]{},paramsGpu_{},staticParams_{};
    P bake_{},sample_{},pack_{},scan_{},visibility_{},blend_{},selectivePipeline_{};
    B dirtyCfg_{};
    std::shared_ptr<GiRegionComputePipelinesV1> sharedPipelines_;
    B blendHistory_{},blendDisplay_{};
    std::vector<B> blendCfg_;
    unsigned blendFrames_=0,blendStep_=0,recordedBlendStep_=0;
    std::uint64_t blendRevision_=0,recordedBlendRevision_=0;
    bool blendRecorded_=false;
    std::uint64_t sceneBytes_=0,queryBytes_=0,lobeBytes_=0,receiverBytes_=0,tableBytes_=0,revision_=0;
    unsigned count_=0,lobeCount_=0,offset_=193,lightCount_=14;
    unsigned EnergySize()const noexcept{return (std::max)(1u,lightCount_)*7;}
    GiUpdateRangeV1 recorded_{};
    unsigned submittedCount_=0,submittedStage_=0;
    bool submittedSpecial_=false;
    bool copyNeeded_=false,copyRecorded_=false;
    bool worldGeometryPending_=false,worldGeometryCopyRecorded_=false;
    B worldZeroMask_{};
    std::uint64_t worldMaskBytes_=0;
    std::uint64_t copiedRevision_=0;
    static constexpr unsigned probeBudget=64;
    unsigned ReceiverBudget()const noexcept{return fast_?16384u:4096u;}
    static constexpr auto ro=std::uint16_t(rhi::BufferUsage::StorageReadOnly)|std::uint16_t(rhi::BufferUsage::CopyDestination);
    static constexpr auto rw=ro|std::uint16_t(rhi::BufferUsage::Storage)|std::uint16_t(rhi::BufferUsage::CopySource);
    B Make(std::uint64_t bytes,std::uint16_t usage,const void* initial=nullptr,rhi::MemoryResidency residency=rhi::MemoryResidency::DeviceLocal){
        rhi::BufferDesc b{};b.sizeBytes=bytes;b.usage=usage;b.initialData=initial;b.residency=residency;
        auto h=dev_->CreateBuffer(b);if(h)owned_.push_back(h);return h;
    }
    B Upload(std::span<const unsigned> v){return Make(v.size_bytes(),ro|(worldOnly_?std::uint16_t(rhi::BufferUsage::CopySource):0u),v.data());}
    P Pipeline(const char* h,const char* g,std::span<const rhi::ComputeStorageBindingDesc> bindings){
        bool vk=dev_->Api()==rhi::Api::Vulkan;const char* src=vk?g:h;
        auto s=dev_->CreateShader(rhi::ShaderStage::Compute,src,std::strlen(src),"main",vk?"comp":"cs_5_0");
        auto p=s?dev_->CreateComputePipeline({s,bindings.data(),unsigned(bindings.size())}):P{};
        if(s)dev_->Destroy(s);return p;
    }
    bool Configs(){
        for(unsigned phase=0;phase<2;++phase){
            if(worldOnly_&&phase==1)continue;
            bool probe=phase==0;auto n=probe?lobeCount_:count_;
            for(unsigned tier=0;tier<(adaptive_?3u:1u);++tier){
            const auto budget=adaptive_?(probe?GiBudgetV1::Probe(tier):GiBudgetV1::Receiver(tier)):(probe?probeBudget:ReceiverBudget());
            auto& out=adaptive_?(probe?adaptiveProbe_[tier]:adaptiveReceiver_[tier]):(probe?probeCfg_:receiverCfg_);
            for(unsigned first=0;first<n;first+=budget){
                unsigned size=(std::min)(budget,n-first);
                const unsigned rc[]{first,size,offset_,unsigned(tableBytes_/4)},pc[]{size,first,offset_+first*4,unsigned(tableBytes_/4)};
                const unsigned sc[]{probe?first*16+3:offset_+first*4+3,size,probe?16u:4u,probe?0u:1u};
                Batch b{Upload(rc),(probe||fast_)?B{}:Upload(pc),Upload(sc)};
                if(!b.range||(!probe&&!fast_&&!b.pack)||!b.scan)return false;out.push_back(b);
            }
            }
        }
        return true;
    }
public:
    GiLiveUpdateV1()=default;
    GiLiveUpdateV1(const GiLiveUpdateV1&)=delete;
    GiLiveUpdateV1& operator=(const GiLiveUpdateV1&)=delete;
    ~GiLiveUpdateV1(){if(dev_){for(auto b:owned_)dev_->Destroy(b);if(paramsGpu_)dev_->Destroy(paramsGpu_);if(dirtyCfg_)dev_->Destroy(dirtyCfg_);if(selectivePipeline_)dev_->Destroy(selectivePipeline_);if(!sharedPipelines_)for(auto p:{bake_,sample_,pack_,scan_,visibility_,blend_}){if(p)dev_->Destroy(p);}}}
    bool Ready()const noexcept{return dev_!=nullptr;}
    std::uint64_t Published()const noexcept{return schedule_.PublishedRevision();}
    bool Building()const noexcept{return schedule_.Building();}
    bool Init(rhi::IDevice& dev,std::span<const unsigned> snapshot,std::span<const unsigned> table,std::span<const LocalLightV1> lights,bool fast=false,bool adaptive=false,bool marginal=false,unsigned blendFrames=0,bool moving=false,bool chunkedMask=false,bool twoBounce=false,bool generic=false,std::shared_ptr<GiRegionComputePipelinesV1> shared={},bool selective=false,bool worldOnly=false,std::uint64_t worldMaskBytes=0){
        if(selective&&(!fast||!moving||!chunkedMask||generic||shared))return false;
        if(worldOnly&&(!fast||!moving||!twoBounce||blendFrames||generic||selective||chunkedMask||!worldMaskBytes||worldMaskBytes%4))return false;
        if(shared&&(!generic||!fast||!moving||!chunkedMask||blendFrames||(shared->dev&&(shared->dev!=&dev||shared->twoBounce!=twoBounce))))return false;
        if((generic&&(!fast||!moving||blendFrames))||(twoBounce&&(!fast||!moving))||(chunkedMask&&!fast)||(blendFrames&&(blendFrames<2||blendFrames>32||!fast))||(marginal&&!adaptive)||(adaptive&&!fast)||dev_||!dev.SupportsCompute()||!dev.SupportsCompletionWait()||snapshot.size()<4||snapshot[0]!=0x47495331u||
           snapshot[1]<4||snapshot[1]>20000000||snapshot[2]<8||snapshot[2]>9000000||(!generic&&snapshot[3]!=16+112640*12)||
           snapshot.size()!=4ull+snapshot[1]+snapshot[2]+snapshot[3]||(!generic&&(table.size()!=193+112640*4||table[0]!=16||!ValidateGiSurfaceTableV1(table,5))))return false;
        GiRegionLayoutV1 layout;
        if(generic&&!InspectGiRegionV1(snapshot,table,layout))return false;
        auto scene=snapshot.subspan(4,snapshot[1]);auto params=snapshot.subspan(4+snapshot[1],snapshot[2]);auto queries=snapshot.last(snapshot[3]);
        if(scene[3]!=1||scene[2]!=4ull+scene[0]*12ull||scene.size()!=scene[2]+scene[1]*12ull||
           (!generic&&(params[0]!=630||params[3]!=64||params[4]!=14))||params[5]!=scene[1]||params[6]!=8ull+scene[1]*8ull||
           params[7]!=params[6]+params[4]*8ull||params.size()!=params[7]+params[0]*12ull||
           (!generic&&(queries[0]!=112640||queries[3]!=105))||!params[1]||params[1]>8192||!params[2]||params[2]>8192||
           !queries[1]||queries[1]>65536||!queries[2]||queries[2]>65536)return false;
        for(unsigned i=0;i<scene[0];++i){unsigned p=4+i*12,c=scene[p+7],escape=scene[p+8];if(escape<=i||escape>scene[0]||c>4||(!c&&i+1>=escape)||scene[p+3]+std::uint64_t(c)>scene[1])return false;}
        for(unsigned i=0;i<scene[1];++i)if(scene[scene[2]+i*12+3]>=scene[1])return false;
        // Match every exported point light to the authored scene, without assuming
        // the regional light subset has the same indices as the full scene.
        for(unsigned i=0;i<params[4];++i){
            unsigned p=params[6]+i*8,match=UINT32_MAX;
            for(unsigned j=0;j<lights.size();++j){
                const auto& l=lights[j];bool ok=!l.spot&&std::bit_cast<unsigned>(l.radius)==params[p+3];
                for(unsigned c=0;c<3;++c)ok=ok&&std::bit_cast<unsigned>(l.position[c])==params[p+c]&&std::abs(l.color[c]*l.intensityCandela-std::bit_cast<float>(params[p+4+c]))<.0001f;
                if(ok){if(match!=UINT32_MAX)return false;match=j;}
            }
            if(match==UINT32_MAX||std::find(lightMap_.begin(),lightMap_.end(),match)!=lightMap_.end())return false;
            lightMap_.push_back(match);
        }
        initialLights_.assign(lights.begin(),lights.end());params_.assign(params.begin(),params.end());fast_=fast;adaptive_=adaptive;marginal_=marginal;blendFrames_=blendFrames;blendStep_=blendFrames;moving_=moving;chunkedMask_=chunkedMask;twoBounce_=twoBounce;generic_=generic;selective_=selective;worldOnly_=worldOnly;worldMaskBytes_=worldMaskBytes;worldGeometryPending_=worldGeometryCopyRecorded_=false;transportDirty_=twoBounce||generic;
        lightCount_=params[4];offset_=generic?layout.headerWords:193;
        for(unsigned i=0;i<lightCount_;++i)for(unsigned c=0;c<7;++c)requested_[i*7+c]=params_[params_[6]+i*8+c];
        job_=publishedParams_=requested_;
        dev_=&dev;count_=queries[0];lobeCount_=params[0];sceneBytes_=scene.size_bytes();queryBytes_=queries.size_bytes();lobeBytes_=lobeCount_*64ull;receiverBytes_=count_*96ull;tableBytes_=table.size_bytes();
        scene_=Upload(scene);queries_=Upload(queries);lobes_=Make(lobeBytes_,rw);
        if(fast_){if(!worldOnly_)mask_=Make(count_*4ull,rw);staticParams_=Upload(params);}
        if(worldOnly_){Words zeros(worldMaskBytes_/4ull,0u);worldZeroMask_=Upload(zeros);if(!worldZeroMask_)return false;}else receivers_=Make(receiverBytes_,rw);
        status_=Make(4,rw);
        for(auto& slot:read_)slot=Make(4,std::uint16_t(rhi::BufferUsage::CopyDestination),nullptr,rhi::MemoryResidency::Readback);
        for(auto& slot:slots_)slot=Make(tableBytes_,rw,table.data());
        using A=rhi::StorageBufferAccess;
        const rhi::ComputeStorageBindingDesc b[]={{0,A::ReadOnly},{1,A::ReadOnly},{2,A::ReadWrite}};
        const rhi::ComputeStorageBindingDesc t[]={{0,A::ReadOnly},{1,A::ReadOnly},{2,A::ReadWrite},{3,A::ReadOnly}};
        const rhi::ComputeStorageBindingDesc s[]={{0,A::ReadOnly},{1,A::ReadOnly},{2,A::ReadOnly},{3,A::ReadWrite},{4,A::ReadOnly}};
        const rhi::ComputeStorageBindingDesc ft[]={{0,A::ReadOnly},{1,A::ReadOnly},{2,A::ReadWrite},{3,A::ReadOnly},{4,A::ReadOnly}};
        if(shared){
            sharedPipelines_=std::move(shared);auto& cached=*sharedPipelines_;
            if(!cached.dev){
                cached.dev=&dev;cached.twoBounce=twoBounce;
                cached.bake=twoBounce?Pipeline(shaders::kGiTwoBounceTransportHlsl,shaders::kGiTwoBounceTransportGlsl,ft):Pipeline(shaders::kGiMovingTransportHlsl,shaders::kGiMovingTransportGlsl,ft);
                cached.sample=Pipeline(shaders::kGiFastReceiverComputeHlsl,shaders::kGiFastReceiverComputeGlsl,s);
                const rhi::ComputeStorageBindingDesc v[]={{0,A::ReadOnly},{1,A::ReadOnly},{2,A::ReadWrite},{3,A::ReadOnly}};
                cached.visibility=Pipeline(shaders::kGiVisibilityRangeHlsl,shaders::kGiVisibilityRangeGlsl,v);
                cached.scan=Pipeline(shaders::kGiUpdateStatusComputeHlsl,shaders::kGiUpdateStatusComputeGlsl,b);
            }
            bake_=cached.bake;sample_=cached.sample;visibility_=cached.visibility;scan_=cached.scan;
            for(unsigned first=0;first<count_;first+=maskBudget){
                const unsigned cfg[]{first,(std::min)(maskBudget,count_-first)};
                auto h=Upload(cfg);if(!h)return false;maskCfg_.push_back(h);
            }
        }else{
        bake_=fast_?(moving_?(twoBounce_?(worldOnly_?Pipeline(shaders::kGiWorldTwoBounceTransportHlsl,shaders::kGiWorldTwoBounceTransportGlsl,ft):Pipeline(shaders::kGiTwoBounceTransportHlsl,shaders::kGiTwoBounceTransportGlsl,ft)):Pipeline(shaders::kGiMovingTransportHlsl,shaders::kGiMovingTransportGlsl,ft)):Pipeline(shaders::kGiFastTransportComputeHlsl,shaders::kGiFastTransportComputeGlsl,ft)):Pipeline(shaders::kGiUpdateTransportComputeHlsl,shaders::kGiUpdateTransportComputeGlsl,t);
        sample_=fast_?Pipeline(shaders::kGiFastReceiverComputeHlsl,shaders::kGiFastReceiverComputeGlsl,s):Pipeline(shaders::kGiUpdateReceiverComputeHlsl,shaders::kGiUpdateReceiverComputeGlsl,s);
        if(chunkedMask_&&!worldOnly_){
            const rhi::ComputeStorageBindingDesc v[]={{0,A::ReadOnly},{1,A::ReadOnly},{2,A::ReadWrite},{3,A::ReadOnly}};
            visibility_=Pipeline(shaders::kGiVisibilityRangeHlsl,shaders::kGiVisibilityRangeGlsl,v);
            for(unsigned first=0;first<count_;first+=maskBudget){
                const unsigned cfg[]{first,(std::min)(maskBudget,count_-first)};
                auto h=Upload(cfg);if(!h)return false;maskCfg_.push_back(h);
            }
        }else if(fast_&&!worldOnly_)visibility_=Pipeline(shaders::kGiVisibilityComputeHlsl,shaders::kGiVisibilityComputeGlsl,b);else if(!fast_)pack_=Pipeline(shaders::kGiPackComputeHlsl,shaders::kGiPackComputeGlsl,b);
        scan_=Pipeline(shaders::kGiUpdateStatusComputeHlsl,shaders::kGiUpdateStatusComputeGlsl,b);
        }
        if(selective_){
            const rhi::ComputeStorageBindingDesc v[]={{0,A::ReadOnly},{1,A::ReadOnly},{2,A::ReadWrite},{3,A::ReadOnly},{4,A::ReadOnly}};
            selectivePipeline_=Pipeline(shaders::kGiVisibilitySelectiveHlsl,shaders::kGiVisibilitySelectiveGlsl,v);
            if(!selectivePipeline_)return false;
        }
        if(blendFrames_){
            blendHistory_=Make(tableBytes_,rw,table.data());blendDisplay_=Make(tableBytes_,rw,table.data());
            const rhi::ComputeStorageBindingDesc bl[]={{0,A::ReadOnly},{1,A::ReadOnly},{2,A::ReadOnly},{3,A::ReadWrite}};
            blend_=Pipeline(shaders::kGiBlendHlsl,shaders::kGiBlendGlsl,bl);
            if(!blendHistory_||!blendDisplay_||!blend_)return false;
            for(unsigned step=1;step<blendFrames_;++step){
                const float blendT=float(step)/float(blendFrames_),a=blendT*blendT*(3.f-2.f*blendT);
                const unsigned cfg[]{count_,offset_,std::bit_cast<unsigned>(a)};
                auto h=Upload(cfg);if(!h)return false;blendCfg_.push_back(h);
            }
        }
        return scene_&&queries_&&lobes_&&status_&&read_[0]&&read_[1]&&read_[2]&&read_[3]&&slots_[0]&&slots_[1]&&bake_&&sample_&&scan_&&(fast_?(staticParams_&&(worldOnly_?(worldZeroMask_!=B{}):(mask_&&visibility_))):(receivers_&&pack_))&&Configs();
    }
    void ObserveFrame(std::uint64_t serial,std::uint64_t ns)noexcept{if(adaptive_&&!marginal_)budget_.Observe(serial,ns);}
    void ObserveTiming(const rhi::GpuTimestampResult& t)noexcept{
        if(marginal_&&(t.scope==rhi::GpuTimestampScope::Frame||t.scope==rhi::GpuTimestampScope::GlobalIllumination))
            marginalBudget_.Observe(t.submissionSerial,t.scope==rhi::GpuTimestampScope::GlobalIllumination,t.durationNanoseconds);
    }
    std::uint64_t GeometryGeneration()const noexcept{return geometryGeneration_;}
    std::uint64_t PublishedGeometry()const noexcept{return publishedGeometry_;}
    std::span<const unsigned> TransportTemplate()const noexcept{return params_;}
    // Called only for a trusted freshly packed regional BVH, when no batch is in flight.
    bool ReplaceGeometry(GiGeometrySnapshotV1&& next){
        if(!dev_||schedule_.Building()||schedule_.PendingCount()||next.geometry.size()<4||next.params.size()<8||(worldOnly_&&next.geometry.size()*4ull!=sceneBytes_)||
           next.geometry[1]!=next.params[5]||next.params[0]!=lobeCount_||next.params[4]!=lightCount_||
           next.params[6]!=8ull+next.params[5]*8ull||next.params[7]!=next.params[6]+std::uint64_t(lightCount_)*8||
           next.params.size()!=next.params[7]+lobeCount_*12ull||next.params[7]>next.params.size()||
           !std::equal(params_.begin()+params_[6],params_.end(),next.params.begin()+next.params[6],next.params.end()))return false;
        if(lastGeometryFence_&&!dev_->WaitForValue(lastGeometryFence_))return false;
        const bool known=selective_&&maskBuilt_&&publishedGeometry_==geometryGeneration_&&next.visibilityDeltaKnown;
        B dirty{};
        if(known&&next.visibilityChanged){
            unsigned words[6];
            for(unsigned a=0;a<3;++a){
                const float lo=std::nextafter(float(next.visibilityLo[a]),-std::numeric_limits<float>::infinity());
                const float hi=std::nextafter(float(next.visibilityHi[a]),std::numeric_limits<float>::infinity());
                if(!std::isfinite(lo)||!std::isfinite(hi)||lo>hi)return false;
                words[a]=std::bit_cast<unsigned>(lo);words[a+3]=std::bit_cast<unsigned>(hi);
            }
            rhi::BufferDesc d{};d.usage=ro;d.sizeBytes=sizeof(words);d.initialData=words;dirty=dev_->CreateBuffer(d);
            if(!dirty)return false;
        }
        auto fresh=Upload(next.geometry);if(!fresh){if(dirty)dev_->Destroy(dirty);return false;}
        auto retire=[&](B b){if(!b)return;auto i=std::find(owned_.begin(),owned_.end(),b);if(i!=owned_.end())owned_.erase(i);dev_->Destroy(b);};
        auto staticNext=fast_?Upload(next.params):B{};
        if(fast_&&!staticNext){retire(fresh);if(dirty)dev_->Destroy(dirty);return false;}
        retire(scene_);retire(staticParams_);scene_=fresh;staticParams_=staticNext;
        sceneBytes_=next.geometry.size()*4ull;params_=std::move(next.params);if(worldOnly_)worldGeometryPending_=true;
        if(dirtyCfg_)dev_->Destroy(dirtyCfg_);dirtyCfg_=dirty;
        selectiveRefresh_=bool(dirty);
        maskBuilt_=known&&!next.visibilityChanged;maskCursor_=maskBuilt_?count_:0;failed_=false;++geometryGeneration_;
        return true;
    }
    std::uint64_t RequestedGeneration()const noexcept{return requestedGeneration_;}
    std::uint64_t PublishedGeneration()const noexcept{return publishedGeneration_;}
    unsigned BlendStep()const noexcept{return blendStep_;}
    unsigned BlendFrames()const noexcept{return blendFrames_;}
    bool Failed()const noexcept{return failed_;}
    bool TransportReady()const noexcept{return Ready()&&!transportDirty_&&!failed_;}
    unsigned PublishedBounces()const noexcept{return twoBounce_&&!transportDirty_?2u:1u;}
    bool SelectiveRefresh()const noexcept{return selectiveRefresh_;}
    unsigned MaskCursor()const noexcept{return maskCursor_;}
    unsigned SubmittedMaskCount()const noexcept{return submittedMaskCount_;}
    unsigned SubmittedCount()const noexcept{return submittedCount_;}
    unsigned SubmittedStage()const noexcept{return submittedStage_;}
    bool SubmittedSpecial()const noexcept{return submittedSpecial_;}
    unsigned MatchedTiming()const noexcept{return marginalBudget_.Matched();}
    std::uint64_t EstimatedBaseNs()const noexcept{return marginalBudget_.BaseNs();}
    // Renderer may drain completed moving jobs before installing the newest geometry.
    bool PollCompleted(){
        auto completed=dev_->CompletedValue();
        while(schedule_.PendingCount()&&completed>=schedule_.OldestFence()){
            unsigned errors=UINT32_MAX;auto before=Published();
            if(!dev_->ReadBuffer(read_[schedule_.OldestStatusSlot()],0,&errors,4)||!schedule_.Complete(schedule_.OldestFence(),completed,errors==0))return false;
            if(errors){failedParams_=job_;failed_=true;std::cout<<"GI_LIVE rejected="<<errors<<std::endl;}
            if(Published()!=before){publishedParams_=job_;publishedGeometry_=jobGeometry_;transportDirty_=false;publishedGeneration_=requested_==job_?requestedGeneration_:jobGeneration_;copyNeeded_=true;std::cout<<"GI_LIVE published="<<Published()<<std::endl;}
        }
        return true;
    }
    bool Prepare(std::span<const LocalLightV1> lights){
        if(lights.size()!=initialLights_.size())return false;
        // The authored slot mapping is immutable. No insertion/removal/reordering
        // contract, no changes to nonregional lights in moving mode.
        for(unsigned j=0;j<lights.size();++j){
            auto a=lights[j],b=initialLights_[j];
            if(!Validate(a))return false;
            const bool mapped=std::find(lightMap_.begin(),lightMap_.end(),j)!=lightMap_.end();
            if(!moving_||mapped)a.intensityCandela=b.intensityCandela;
            if(moving_&&mapped){
                if(a.spot)return false;
                for(auto x:a.position)if(std::abs(x)>1e5f)return false;
                if(a.radius<.001f||a.radius>1e5f)return false;
                a.position=b.position;a.radius=b.radius;a.color=b.color;
            }
            if(a!=b)return false;
        }
        Energy desired{};
        for(unsigned i=0;i<lightMap_.size();++i){
            auto& l=lights[lightMap_[i]];
            for(unsigned c=0;c<3;++c){
                desired[i*7+c]=std::bit_cast<unsigned>(l.position[c]);
                const float energy=l.color[c]*l.intensityCandela;
                if(!std::isfinite(energy)||energy<0.f||energy>1e6f)return false;
                desired[i*7+4+c]=std::bit_cast<unsigned>(energy);
            }
            desired[i*7+3]=std::bit_cast<unsigned>(l.radius);
        }
        // Continuous motion must not cancel every in-flight revision. Complete
        // the immutable job, publish it, then sample the newest requested state.
        if(desired!=requested_){requested_=desired;++requestedGeneration_;failed_=false;if(!moving_)schedule_.Cancel();}
        if(!PollCompleted())return false;
        auto completed=dev_->CompletedValue();
        if(!schedule_.Building()&&requested_==publishedParams_)publishedGeneration_=requestedGeneration_;
        if(!schedule_.Building()&&(transportDirty_||requested_!=publishedParams_||geometryGeneration_!=publishedGeometry_)&&(!failed_||requested_!=failedParams_)){
            if(!schedule_.Begin(revision_+1,lobeCount_,worldOnly_?0u:count_,completed))return true;
            ++revision_; // Begin consumed this revision even if allocation fails.
            rhi::BufferDesc b{};b.usage=ro;
            Words data;
            std::array<unsigned,energyWords> compact{};
            if(fast_&&moving_){b.sizeBytes=EnergySize()*4ull;b.initialData=requested_.data();}
            else if(fast_){for(unsigned i=0;i<14;++i)for(unsigned c=0;c<3;++c)compact[i*3+c]=requested_[i*7+4+c];b.sizeBytes=compact.size()*4ull;b.initialData=compact.data();}
            else{data=params_;for(unsigned i=0;i<lightCount_;++i)for(unsigned c=0;c<7;++c)data[data[6]+i*8+c]=requested_[i*7+c];b.sizeBytes=data.size()*4ull;b.initialData=data.data();}
            auto candidate=dev_->CreateBuffer(b);
            if(!candidate){schedule_.Cancel();return false;}
            if(paramsGpu_)dev_->Destroy(paramsGpu_);
            paramsGpu_=candidate;job_=requested_;jobGeneration_=requestedGeneration_;jobGeometry_=geometryGeneration_;std::cout<<"GI_LIVE begin="<<revision_<<std::endl;
        }
        return true;
    }
    bool CopyActivePayload(rhi::CommandListHandle cmd,B destination,std::uint64_t offsetBytes){
        if(!dev_||Building()||transportDirty_||blendFrames_)return false;
        auto active=slots_[schedule_.ActiveSlot()];
        return dev_->TransitionBuffer(cmd,active,State::CopySource)&&dev_->TransitionBuffer(cmd,destination,State::CopyDestination)&&
            dev_->CopyBuffer(cmd,active,offset_*4ull,destination,offsetBytes,count_*16ull);
    }
    bool MarkAtlasRead(std::uint64_t fence){return schedule_.MarkRead(fence);}
    bool Record(rhi::CommandListHandle cmd,B combined,bool replaced,bool publishLocal=true,std::uint64_t worldLobeOffsetBytes=0,std::uint64_t worldGeometryOffsetBytes=0,std::uint64_t worldMaskOffsetBytes=0){
        recorded_={};copyRecorded_=false;maskRecorded_=false;maskRecordedCount_=0;blendRecorded_=false;
        auto transition=[&](B b,State s){return dev_->TransitionBuffer(cmd,b,s);};
        auto bind=[&](unsigned i,B b,std::uint64_t size){return dev_->BindStorageBuffer(cmd,i,b,0,size);};
        if(blendFrames_){
            const auto active=slots_[schedule_.ActiveSlot()];
            const bool restart=blendRevision_!=Published();
            const auto step=restart?1u:(std::min)(blendStep_+1,blendFrames_);
            const bool advance=restart||blendStep_<blendFrames_;
            auto copy=[&](B src,B dst,std::uint64_t offset){
                return transition(src,State::CopySource)&&transition(dst,State::CopyDestination)&&dev_->CopyBuffer(cmd,src,0,dst,offset,tableBytes_);
            };
            // Snapshot the actually displayed table, not a stale target. Queue
            // ordering keeps both history and display safe across in-flight frames.
            if(restart&&!copy(blendDisplay_,blendHistory_,0))return false;
            if(advance){
                if(step==blendFrames_){if(!copy(active,blendDisplay_,0))return false;}
                else{
                    auto cfg=blendCfg_[step-1];
                    if(!transition(blendHistory_,State::StorageRead)||!transition(active,State::StorageRead)||
                       !transition(cfg,State::StorageRead)||!transition(blendDisplay_,State::StorageReadWrite)||
                       !dev_->BindComputePipeline(cmd,blend_)||!bind(0,blendHistory_,tableBytes_)||!bind(1,active,tableBytes_)||
                       !bind(2,cfg,12)||!bind(3,blendDisplay_,tableBytes_)||!dev_->Dispatch(cmd,(count_+63)/64,1,1))return false;
                }
                recordedBlendStep_=step;recordedBlendRevision_=Published();blendRecorded_=true;
            }
            if(advance||replaced||copyNeeded_||copiedRevision_!=Published()){
                if(!copy(blendDisplay_,combined,144*4))return false;
                copyRecorded_=true;
            }
        }else if(worldOnly_){
            if(!worldLobeOffsetBytes)return false;
            if(worldGeometryPending_){
                if(!worldGeometryOffsetBytes||!worldMaskOffsetBytes||!worldZeroMask_||!worldMaskBytes_||
                   !transition(scene_,State::CopySource)||!transition(worldZeroMask_,State::CopySource)||
                   !transition(combined,State::CopyDestination)||
                   !dev_->CopyBuffer(cmd,scene_,0,combined,worldGeometryOffsetBytes,sceneBytes_)||
                   !dev_->CopyBuffer(cmd,worldZeroMask_,0,combined,worldMaskOffsetBytes,worldMaskBytes_))return false;
                worldGeometryCopyRecorded_=true;
            }
            if(!transportDirty_&&(copyNeeded_||replaced||copiedRevision_!=Published())){
                if(!transition(lobes_,State::CopySource)||!transition(combined,State::CopyDestination)||
                   !dev_->CopyBuffer(cmd,lobes_,0,combined,worldLobeOffsetBytes,lobeBytes_))return false;
                copyRecorded_=true;
            }
        }else if(publishLocal&&(copyNeeded_||replaced||copiedRevision_!=Published())){
            auto active=slots_[schedule_.ActiveSlot()];
            if(!transition(active,State::CopySource)||!transition(combined,State::CopyDestination)||!dev_->CopyBuffer(cmd,active,0,combined,144*4,tableBytes_))return false;
            copyRecorded_=true;
        }
        if(!worldOnly_&&chunkedMask_&&!maskBuilt_){
            // No receiver may sample the mask until every range has been
            // submitted on the ordered queue. Preserve the active chart.
            // Warm it only for a real job; geometry replacement resets cursor.
            if(!schedule_.Building())return true;
            const auto cfg=maskCfg_[maskCursor_/maskBudget];
            const auto n=(std::min)(maskBudget,count_-maskCursor_);
            if(!transition(scene_,State::StorageRead)||!transition(queries_,State::StorageRead)||!transition(mask_,State::StorageReadWrite)||
               !transition(cfg,State::StorageRead)||!dev_->BindComputePipeline(cmd,selectiveRefresh_?selectivePipeline_:visibility_)||!bind(0,scene_,sceneBytes_)||
               !bind(1,queries_,queryBytes_)||!bind(2,mask_,count_*4ull)||!bind(3,cfg,8))return false;
            if(selectiveRefresh_&&(!transition(dirtyCfg_,State::StorageRead)||!bind(4,dirtyCfg_,24)))return false;
            if(!dev_->Dispatch(cmd,(n+63)/64,1,1))return false;
            maskRecorded_=true;maskRecordedCount_=n;
            return true;
        }
        if(fast_&&!worldOnly_&&!maskBuilt_){
            if(!transition(scene_,State::StorageRead)||!transition(queries_,State::StorageRead)||!transition(mask_,State::StorageReadWrite)||
                !dev_->BindComputePipeline(cmd,visibility_)||!bind(0,scene_,sceneBytes_)||!bind(1,queries_,queryBytes_)||!bind(2,mask_,count_*4ull)||
                !dev_->Dispatch(cmd,(count_+63)/64,1,1))return false;
            maskRecorded_=true;maskRecordedCount_=count_;
        }
        if(!fast_&&schedule_.PendingCount())return true;
        auto range=schedule_.Next(probeBudget,worldOnly_?0u:ReceiverBudget());if(!range.count)return true;
        const bool probe=range.stage==GiUpdateStageV1::Probes;
        unsigned tier=0;
        if(adaptive_){
            tier=marginal_?marginalBudget_.AlignedTier(range.first,probe):budget_.AlignedTier(range.first,probe);
            range=schedule_.Next(GiBudgetV1::Probe(tier),GiBudgetV1::Receiver(tier));
        }
        auto read=read_[schedule_.NextStatusSlot()];
        const auto& cfg=adaptive_?(probe?adaptiveProbe_[tier][range.first/GiBudgetV1::Probe(tier)]:adaptiveReceiver_[tier][range.first/GiBudgetV1::Receiver(tier)]):(probe?probeCfg_[range.first/probeBudget]:receiverCfg_[range.first/ReceiverBudget()]);
        auto dst=slots_[range.slot],source=probe?lobes_:dst;
        bool ok=transition(scene_,State::StorageRead)&&transition(cfg.range,State::StorageRead);
        if(probe){
            auto input=fast_?staticParams_:paramsGpu_;
            ok=ok&&transition(input,State::StorageRead)&&transition(paramsGpu_,State::StorageRead)&&transition(lobes_,State::StorageReadWrite)&&
                dev_->BindComputePipeline(cmd,bake_)&&bind(0,scene_,sceneBytes_)&&bind(1,input,params_.size()*4ull)&&bind(2,lobes_,lobeBytes_)&&bind(3,cfg.range,16);
            if(fast_)ok=ok&&bind(4,paramsGpu_,(moving_?EnergySize():energyWords)*4ull);
            ok=ok&&dev_->Dispatch(cmd,range.count,1,1);
        }else if(fast_){
            ok=ok&&transition(queries_,State::StorageRead)&&transition(lobes_,State::StorageRead)&&transition(mask_,State::StorageRead)&&transition(dst,State::StorageReadWrite)&&
                dev_->BindComputePipeline(cmd,sample_)&&bind(0,mask_,count_*4ull)&&bind(1,queries_,queryBytes_)&&bind(2,lobes_,lobeBytes_)&&bind(3,dst,tableBytes_)&&bind(4,cfg.range,16)&&dev_->Dispatch(cmd,(range.count+63)/64,1,1);
        }else{
            ok=ok&&transition(queries_,State::StorageRead)&&transition(lobes_,State::StorageRead)&&transition(receivers_,State::StorageReadWrite)&&
                dev_->BindComputePipeline(cmd,sample_)&&bind(0,scene_,sceneBytes_)&&bind(1,queries_,queryBytes_)&&bind(2,lobes_,lobeBytes_)&&bind(3,receivers_,receiverBytes_)&&bind(4,cfg.range,16)&&dev_->Dispatch(cmd,(range.count+63)/64,1,1)&&
                transition(receivers_,State::StorageRead)&&transition(cfg.pack,State::StorageRead)&&transition(dst,State::StorageReadWrite)&&dev_->BindComputePipeline(cmd,pack_)&&bind(0,receivers_,receiverBytes_)&&bind(1,cfg.pack,16)&&bind(2,dst,tableBytes_)&&dev_->Dispatch(cmd,(range.count+63)/64,1,1);
        }
        ok=ok&&transition(source,State::StorageRead)&&transition(cfg.scan,State::StorageRead)&&transition(status_,State::StorageReadWrite)&&dev_->BindComputePipeline(cmd,scan_)&&bind(0,source,probe?lobeBytes_:tableBytes_)&&bind(1,cfg.scan,16)&&bind(2,status_,4)&&dev_->Dispatch(cmd,1,1,1)&&
            transition(status_,State::CopySource)&&transition(read,State::CopyDestination)&&dev_->CopyBuffer(cmd,status_,0,read,0,4)&&transition(read,State::HostRead);
        if(ok)recorded_=range;return ok;
    }
    bool Submitted(std::uint64_t fence){
        if(recorded_.count||maskRecorded_||worldGeometryCopyRecorded_)lastGeometryFence_=fence;
        submittedCount_=recorded_.count;submittedStage_=recorded_.stage==GiUpdateStageV1::Probes?0:1;
        submittedSpecial_=maskRecorded_||copyRecorded_||blendRecorded_;
        if(marginal_)marginalBudget_.Submitted(fence,submittedStage_,submittedCount_,submittedSpecial_);
        if(recorded_.count){if(!schedule_.Submitted(recorded_,fence))return false;recorded_={};}
        submittedMaskCount_=maskRecordedCount_;
        if(maskRecorded_){maskCursor_+=maskRecordedCount_;maskBuilt_=maskCursor_==count_;maskRecorded_=false;maskRecordedCount_=0;}
        if(blendRecorded_){blendStep_=recordedBlendStep_;blendRevision_=recordedBlendRevision_;blendRecorded_=false;}
        if(copyRecorded_){copyNeeded_=false;copiedRevision_=Published();copyRecorded_=false;}
        if(worldGeometryCopyRecorded_){worldGeometryPending_=false;worldGeometryCopyRecorded_=false;}
        return schedule_.MarkRead(fence);
    }
};
}
