// Trusted Project Horizon fixture: full GPU table, not just visible raster pixels.
#include "black_horizon_gi_live_update.h"
#include "rhi_test_common.h"
#include <fstream>
#include <string>
using namespace black::horizon;
using namespace black::rhi;
using Words=std::vector<std::uint32_t>;
static bool load(const char* path,Words& v){
    std::ifstream f(path,std::ios::binary|std::ios::ate);if(!f)return false;
    auto size=f.tellg();if(size<=0||size>128*1024*1024||size%4)return false;
    v.resize(std::size_t(size)/4);f.seekg(0);
    return bool(f.read(reinterpret_cast<char*>(v.data()),size));
}
// FP32 secondary-ray transport has exhibited small replay differences even
// with identical submitted light words. Never relax chart header or flags.
static bool twoReplay(const Words& a,const Words& b,const char* label){
    if(a.size()!=b.size())return false;
    unsigned n=0;double worst=0;
    for(unsigned i=0;i<a.size();++i)if(a[i]!=b[i]){
        if(i<193||(i-193)%4==3)return false;
        const double x=std::bit_cast<float>(a[i]),y=std::bit_cast<float>(b[i]),d=std::abs(x-y);
        if(!std::isfinite(d)||d>2e-5)return false;
        ++n;worst=(std::max)(worst,d);
    }
    std::cout<<"GI_TWO_REPLAY "<<label<<" different_words="<<n<<" max_abs="<<worst<<std::endl;return true;
}
static bool run(IDevice& dev,const Words& snapshot,const Words& original,const std::vector<LocalLightV1>& lights,bool fast,std::array<Words,3>& outputs,bool adaptive=false,unsigned blendFrames=0,const std::array<Words,3>* oracle=nullptr,bool moving=false,bool chunked=false,bool twoBounce=false,bool selective=false){
    GiLiveUpdateV1 gi;if(!gi.Init(dev,snapshot,original,lights,fast,adaptive,false,blendFrames,moving,chunked,twoBounce,false,{},selective)){std::cerr<<"GI init failed "<<blendFrames<<" "<<dev.LastError()<<std::endl;return false;}
    Words seed(144,0xdeadbeefu);seed.insert(seed.end(),original.begin(),original.end());
    const auto bytes=seed.size()*4ull;
    BufferDesc b{};b.sizeBytes=bytes;b.usage=std::uint16_t(BufferUsage::StorageReadOnly)|std::uint16_t(BufferUsage::CopySource)|std::uint16_t(BufferUsage::CopyDestination);b.initialData=seed.data();
    auto combined=dev.CreateBuffer(b);b.usage=std::uint16_t(BufferUsage::CopyDestination);b.initialData=nullptr;b.residency=MemoryResidency::Readback;
    auto read=dev.CreateBuffer(b);if(!combined||!read)return false;
    std::uint64_t feedback=0;
    auto frame=[&](const std::vector<LocalLightV1>& target,bool replaced,double& time){
        if(adaptive){++feedback;gi.ObserveFrame(feedback,feedback%12<7?3000000:9000000);}
        if(!gi.Prepare(target))return false;
        auto cmd=dev.BeginCommandList();if(!cmd)return false;
        bool ok=dev.BeginGpuTimestamp(cmd,GpuTimestampScope::Compute)&&gi.Record(cmd,combined,replaced)&&
            dev.TransitionBuffer(cmd,combined,BufferState::FragmentStorageRead)&&dev.EndGpuTimestamp(cmd,GpuTimestampScope::Compute);
        dev.EndCommandList(cmd);if(!ok)return false;
        auto fence=dev.Submit(cmd);if(!fence||!gi.Submitted(fence)||!dev.WaitForValue(fence))return false;
        GpuTimestampResult ts[32];bool found=false;
        for(unsigned j=0,n=unsigned(dev.CollectGpuTimestamps(ts,32));j<n;++j)if(ts[j].submissionSerial==fence&&ts[j].scope==GpuTimestampScope::Compute){time+=ts[j].durationNanoseconds/1e6;found=true;}
        return found;
    };
    auto get=[&](Words& out){
        auto cmd=dev.BeginCommandList();if(!cmd)return false;
        bool ok=dev.TransitionBuffer(cmd,combined,BufferState::CopySource)&&dev.TransitionBuffer(cmd,read,BufferState::CopyDestination)&&
            dev.CopyBuffer(cmd,combined,0,read,0,bytes)&&dev.TransitionBuffer(cmd,read,BufferState::HostRead);
        dev.EndCommandList(cmd);if(!ok)return false;
        auto fence=dev.Submit(cmd);Words data(seed.size());
        if(!fence||!dev.WaitForValue(fence)||!dev.ReadBuffer(read,0,data.data(),bytes))return false;
        if(!std::equal(data.begin(),data.begin()+144,seed.begin()))return false;
        out.assign(data.begin()+144,data.end());return ValidateGiSurfaceTableV1(out,5);
    };
    double cold=0;
    if(!frame(lights,true,cold)||(!twoBounce&&gi.Building())||gi.Published()!=0){std::cerr<<"GI cold failed "<<blendFrames<<" "<<dev.LastError()<<std::endl;return false;}
    std::cout<<"GI_FAST cold_ms="<<cold<<" optimized="<<fast<<std::endl;
    Words twoInitial;
    if(twoBounce){
        unsigned steps=1;
        do{
            Words current;if(!get(current)||current!=original)return false;
            if(!frame(lights,false,cold)||++steps>100)return false;
        }while(gi.Building()||gi.PublishedBounces()!=2);
        if(gi.Published()!=1||!get(twoInitial)||twoInitial==original)return false;
        for(unsigned i=0;i<original.size();++i)
            if((i<193||(i-193)%4==3)&&twoInitial[i]!=original[i])return false;
        std::cout<<"GI_TWO_LIVE initial_frames="<<steps<<" words="<<twoInitial.size()<<std::endl;
    }
    Words last=original,history=original;
    std::uint64_t lastRevision=0;unsigned blended=0,retargets=0;
    auto targetFor=[&](unsigned mode){
        auto target=lights;
        for(unsigned i=0;i<target.size();++i){
            auto& l=target[i];l.intensityCandela*=mode==0?.5f:mode==1?float((i*3)%11+1)*.125f:1.f;
            if(moving&&mode<2){
                l.position[0]+=mode==0?.35f:-.5f;l.position[2]+=float(i%3)*.125f;
                l.radius*=mode==0?.9f:1.1f;l.color[1]*=mode==0?.7f:.8f;
            }
        }
        return target;
    };
    unsigned maskRanges=0,maskWords=0;
    for(unsigned mode=0;mode<3;++mode){
        auto target=targetFor(mode);
        if(chunked&&mode==1){
            GiGeometrySnapshotV1 same;
            same.geometry.assign(snapshot.begin()+4,snapshot.begin()+4+snapshot[1]);
            auto t=gi.TransportTemplate();same.params.assign(t.begin(),t.end());
            if(selective){
                // Same geometry; conservative small false-positive dirty box.
                same.visibilityDeltaKnown=true;same.visibilityChanged=true;
                same.visibilityLo={4,33,-1};same.visibilityHi={5,34,0};
            }
            if(!gi.ReplaceGeometry(std::move(same))||gi.MaskCursor()!=0||gi.SelectiveRefresh()!=selective)return false;
        }
        double sum=0;unsigned steps=0;
        do{
            bool replace=blendFrames&&steps%7==3;
            if(replace){
                BufferDesc fresh{};fresh.sizeBytes=bytes;fresh.usage=std::uint16_t(BufferUsage::StorageReadOnly)|std::uint16_t(BufferUsage::CopySource)|std::uint16_t(BufferUsage::CopyDestination);fresh.initialData=seed.data();
                auto h=dev.CreateBuffer(fresh);if(!h)return false;dev.Destroy(combined);combined=h;
            }
            const auto priorStep=gi.BlendStep();
            if(!frame(target,replace,sum)||++steps>100)return false;
            if(twoBounce&&gi.Published()!=mode+2){
                Words current;
                if(!get(current)||current!=(mode?outputs[mode-1]:twoInitial))return false;
            }
            if(chunked&&gi.SubmittedMaskCount()){
                const auto n=gi.SubmittedMaskCount();
                ++maskRanges;maskWords+=n;
                if(n>16384||gi.MaskCursor()>112640||gi.SubmittedCount())return false;
                Words current;if(!get(current)||current!=(mode?outputs[mode-1]:original))return false;
            }
            if(blendFrames){
                Words current;if(!get(current)||!oracle)return false;
                const auto rev=gi.Published();const auto step=gi.BlendStep();
                if(rev!=lastRevision){
                    if(lastRevision&&priorStep<blendFrames)++retargets;
                    history=last;lastRevision=rev;if(step!=1)return false;
                }else if(step!=(std::min)(priorStep+1,blendFrames))return false;
                if(!rev){if(current!=original)return false;}
                else{
                    const auto& goal=(*oracle)[rev-1];
                    if(step==blendFrames){if(current!=goal)return false;}
                    else{
                        ++blended;
                        const float t=float(step)/float(blendFrames),a=t*t*(3.f-2.f*t);
                        for(unsigned i=0;i<current.size();++i){
                            if(i<193||(i-193)%4==3){if(current[i]!=goal[i])return false;continue;}
                            const float x=std::bit_cast<float>(history[i]),y=std::bit_cast<float>(goal[i]),z=std::bit_cast<float>(current[i]);
                            const float e=x+(y-x)*a;
                            if(z<(std::min)(x,y)||z>(std::max)(x,y)||std::abs(z-e)>2e-6f*(std::max)(1.f,std::abs(e)))return false;
                        }
                    }
                }
                last=std::move(current);
            }
        }while(gi.Published()!=mode+1+unsigned(twoBounce)||gi.Building()||(blendFrames&&mode==2&&gi.BlendStep()!=blendFrames));
        if(!get(outputs[mode]))return false;
        std::cout<<"GI_FAST mode="<<mode<<" optimized="<<fast<<" frames="<<steps<<" gpu_ms="<<sum<<std::endl;
    }
    if(twoBounce){if(!twoReplay(outputs[2],twoInitial,"restore"))return false;std::cout<<"GI_TWO_LIVE history_exact=1"<<std::endl;}
    if(chunked){if(maskRanges!=14||maskWords!=225280||gi.MaskCursor()!=112640)return false;std::cout<<"GI_MASK ranges="<<maskRanges<<" receivers="<<maskWords<<" exact_history=1"<<std::endl;}
    if(blendFrames){std::cout<<"GI_BLEND intermediate="<<blended<<" retargets="<<retargets<<" final_exact="<<(last==(*oracle)[2])<<std::endl;if(retargets<2||last!=(*oracle)[2])return false;}
    if(moving){
        auto invalid=lights;invalid[0].spot=true;if(gi.Prepare(invalid))return false;
        invalid=lights;invalid[0].radius=0;if(gi.Prepare(invalid))return false;
        invalid=lights;invalid[0].color[0]=1e30f;invalid[0].intensityCandela=1e30f;if(gi.Prepare(invalid))return false;
        invalid=lights;invalid.pop_back();if(gi.Prepare(invalid))return false;
        if(fast){
            const auto prior=gi.Published();double time=0;
            Words lastTable=outputs[2];auto lastRev=prior;unsigned publications=0;
            for(unsigned i=0;i<80;++i){
                auto next=targetFor(0);next[0].position[0]+=float(i+1)*.0125f;
                if(!frame(next,false,time))return false;
                Words current;if(!get(current))return false;
                if(gi.Published()!=lastRev){++publications;lastRev=gi.Published();lastTable=current;}
                else if(current!=lastTable)return false;
                if(gi.PublishedGeneration()>gi.RequestedGeneration())return false;
            }
            if(publications<3)return false;
            const auto target=targetFor(0);unsigned drain=0;
            do{if(!frame(target,false,time)||++drain>80)return false;}while(gi.Building()||gi.PublishedGeneration()!=gi.RequestedGeneration());
            Words final;if(!get(final)||(twoBounce?!twoReplay(final,outputs[0],"motion"):final!=outputs[0]))return false;
            std::cout<<"GI_MOVING continuous=80 publications="<<publications<<" settle="<<drain<<" final_exact="<<(final==outputs[0])<<std::endl;
        }
    }
    dev.Destroy(combined);dev.Destroy(read);return true;
}
int main(int argc,char** argv){
    if(argc!=5)return 2;std::cout<<std::unitbuf;
    Words snapshot,original,half;
    if(!load(argv[2],snapshot)||!load(argv[3],original)||!load(argv[4],half)||snapshot.size()<4||snapshot[0]!=0x47495331u||
        snapshot.size()!=4ull+snapshot[1]+snapshot[2]+snapshot[3]||snapshot[2]<8||!ValidateGiSurfaceTableV1(original,5)||!ValidateGiSurfaceTableV1(half,5))return 1;
    auto params=std::span(snapshot).subspan(4+snapshot[1],snapshot[2]);
    if(params[4]!=14||params[6]+14ull*8>params.size())return 1;
    std::vector<LocalLightV1> lights(14);
    for(unsigned i=0;i<14;++i){
        auto& l=lights[i];auto p=params[6]+i*8;
        for(unsigned c=0;c<3;++c)l.position[c]=std::bit_cast<float>(params[p+c]);
        l.radius=std::bit_cast<float>(params[p+3]);l.intensityCandela=std::bit_cast<float>(params[p+4]);l.color={1,.92f,.82f};
        if(!Validate(l))return 1;
    }
    bool vk=std::string(argv[1])=="vulkan";if(!vk&&std::string(argv[1])!="d3d12")return 2;
    HWND hwnd=rhi_test::CreateHiddenWindow(L"GI fast full table");
    if(!hwnd)return 1;struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    DeviceDesc dd{};dd.nativeWindow=hwnd;dd.surfaceWidth=64;dd.surfaceHeight=64;dd.vsync=false;dd.gpuHint="nvidia";
    std::string err;auto dev=CreateDevice(vk?Api::Vulkan:Api::Direct3D,dd,err);
    if(!dev||!dev->SupportsGpuTimestamps())return 1;
    std::array<Words,3> slow,fast,adaptive;
    if(!run(*dev,snapshot,original,lights,false,slow)||!run(*dev,snapshot,original,lights,true,fast)){std::cerr<<dev->LastError();return 1;}
    if(!run(*dev,snapshot,original,lights,true,adaptive,true))return 1;
    std::array<Words,3> blended;
    if(!run(*dev,snapshot,original,lights,true,blended,false,32,&fast))return 1;
    std::array<Words,3> movingSlow,movingFast;
    if(!run(*dev,snapshot,original,lights,false,movingSlow,false,0,nullptr,true)||
       !run(*dev,snapshot,original,lights,true,movingFast,false,0,nullptr,true))return 1;
    for(unsigned i=0;i<3;++i){
        if(movingSlow[i]!=movingFast[i]||(i<2&&movingFast[i]==original)||(i==2&&movingFast[i]!=original))return 1;
        std::cout<<"GI_MOVING exact mode="<<i<<" words="<<movingFast[i].size()<<std::endl;
    }
    std::array<Words,3> chunked;
    if(!run(*dev,snapshot,original,lights,true,chunked,false,0,nullptr,true,true))return 1;
    for(unsigned i=0;i<3;++i){
        if(chunked[i]!=movingFast[i])return 1;
        std::cout<<"GI_MASK exact mode="<<i<<" words="<<chunked[i].size()<<std::endl;
    }
    std::array<Words,3> selective;
    if(!run(*dev,snapshot,original,lights,true,selective,false,0,nullptr,true,true,false,true))return 1;
    for(unsigned i=0;i<3;++i){
        if(selective[i]!=movingFast[i])return 1;
        std::cout<<"GI_SELECTIVE exact mode="<<i<<" words="<<selective[i].size()<<std::endl;
    }
    std::array<Words,3> two;
    if(!run(*dev,snapshot,original,lights,true,two,false,0,nullptr,true,false,true))return 1;
    for(unsigned mode=0;mode<3;++mode){
        unsigned changed=0;double maxAdded=0,maxLoss=0;
        for(unsigned i=0;i<two[mode].size();++i){
            if(i<193||(i-193)%4==3){if(two[mode][i]!=movingFast[mode][i])return 1;continue;}
            const double delta=double(std::bit_cast<float>(two[mode][i]))-std::bit_cast<float>(movingFast[mode][i]);
            if(delta!=0)++changed;
            maxAdded=(std::max)(maxAdded,delta);maxLoss=(std::max)(maxLoss,-delta);
        }
        if(!changed||maxAdded<=0||maxLoss>1e-4)return 1;
        std::cout<<"GI_TWO_LIVE mode="<<mode<<" changed_channels="<<changed<<" max_added="<<maxAdded<<" max_loss="<<maxLoss<<std::endl;
    }
    if(slow[0]!=half||slow[2]!=original)return 1;
    for(unsigned mode=0;mode<3;++mode){
        if(adaptive[mode]!=fast[mode])return 1;
        std::cout<<"GI_ADAPTIVE exact mode="<<mode<<" words="<<adaptive[mode].size()<<std::endl;
    }
    for(unsigned mode=0;mode<3;++mode){
        unsigned diffs=0;double maxError=0;
        if(fast[mode].size()!=slow[mode].size())return 1;
        for(unsigned i=0;i<fast[mode].size();++i)if(fast[mode][i]!=slow[mode][i]){
            ++diffs;if(i<193||(i-193)%4==3)return 1;
            maxError=(std::max)(maxError,double(std::abs(std::bit_cast<float>(fast[mode][i])-std::bit_cast<float>(slow[mode][i]))));
        }
        std::cout<<"GI_FAST oracle mode="<<mode<<" words="<<fast[mode].size()<<" differences="<<diffs<<" max_error="<<maxError<<std::endl;
        if(maxError>1e-5)return 1;
    }
    return 0;
}
