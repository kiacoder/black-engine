// Trusted manifest-exported regional GI diagnostic, not an arbitrary file loader.
#include "shaders/black_horizon_gi_transport_sources.h"
#include "shaders/black_horizon_gi_receiver_sources.h"
#include "shaders/black_horizon_gi_pack_sources.h"
#include "black_horizon_gi_surface_table.h"
#include "black_horizon_gi_update.h"
#include "shaders/black_horizon_gi_publication_sources.h"
#include "shaders/black_horizon_shadow_sources.h"
#include <chrono>
#include <thread>
#include "shaders/black_horizon_gi_update_sources.h"
#include "rhi/rhi_device.h"
#include "rhi_test_common.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <vector>
using namespace black::horizon;
using namespace black::rhi;
using Words=std::vector<std::uint32_t>;
static float real(unsigned v){return std::bit_cast<float>(v);}
#include "black_horizon_gi_publication_raster.h"
static bool run(IDevice& dev,ComputePipelineHandle bake,ComputePipelineHandle sample,ComputePipelineHandle pack,ComputePipelineHandle scan,const char* path,const char* output,const char* reference,unsigned start,const char* rawReference){
    std::ifstream file(path,std::ios::binary);std::uint32_t h[4]{};
    if(!file.read(reinterpret_cast<char*>(h),sizeof(h))||h[0]!=0x47495331u||h[1]<4||h[1]>20000000||h[2]<8||h[2]>9000000||h[3]<28||h[3]>16+112640*12||(h[3]-16)%12!=0)return false;
    Words scene(h[1]),params(h[2]),queries(h[3]);
    for(auto* v:{&scene,&params,&queries})if(!file.read(reinterpret_cast<char*>(v->data()),v->size()*4))return false;
    if(file.peek()!=EOF||scene[3]!=1||scene[2]!=4ull+scene[0]*12ull||scene.size()!=scene[2]+scene[1]*12ull||
       params[0]!=630||params[3]!=64||params[4]>64||params[5]!=scene[1]||
       params[6]!=8ull+scene[1]*8ull||params[7]!=params[6]+params[4]*8ull||params.size()!=params[7]+params[0]*12ull||
       queries[0]!=(h[3]-16)/12||queries[3]!=105||!params[1]||params[1]>8192||!params[2]||params[2]>8192||
       !queries[1]||queries[1]>65536||!queries[2]||queries[2]>65536)return false;
    for(unsigned i=0;i<scene[0];++i){
        const unsigned p=4+i*12,c=scene[p+7],escape=scene[p+8];
        if(escape<=i||escape>scene[0]||c>4||(!c&&i+1>=escape)||scene[p+3]+std::uint64_t(c)>scene[1])return false;
    }
    for(unsigned i=0;i<scene[1];++i)if(scene[scene[2]+i*12+3]>=scene[1])return false;
    const unsigned count=queries[0];
    std::ifstream ref(reference,std::ios::binary|std::ios::ate);
    if(!ref||ref.tellg()!=1803012)return false;
    Words expected(1803012/4);ref.seekg(0);
    if(!ref.read(reinterpret_cast<char*>(expected.data()),expected.size()*4)||
        !ValidateGiSurfaceTableV1(expected,5)||start!=0||count!=112640)return false;
    const unsigned offset=193+4*start;
    Words seed=expected;
    for(unsigned i=offset;i<offset+count*4;++i)seed[i]=0xdeadbeefu;
    const std::uint64_t compactBytes=seed.size()*4ull;

    const auto ro=std::uint16_t(BufferUsage::StorageReadOnly)|std::uint16_t(BufferUsage::CopyDestination);
    const auto rw=std::uint16_t(BufferUsage::Storage)|std::uint16_t(BufferUsage::StorageReadOnly)|std::uint16_t(BufferUsage::CopySource)|std::uint16_t(BufferUsage::CopyDestination);
    auto make=[&](std::uint64_t bytes,std::uint16_t usage,MemoryResidency residency,const void* data=nullptr){
        BufferDesc b{};b.sizeBytes=bytes;b.usage=usage;b.residency=residency;b.initialData=data;return dev.CreateBuffer(b);
    };
    auto upload=[&](const unsigned* p,unsigned n){return make(n*4ull,ro,MemoryResidency::DeviceLocal,p);};
    const std::uint64_t lbytes=params[0]*64ull,bytes=count*96ull;
    auto sb=upload(scene.data(),unsigned(scene.size())),pb=upload(params.data(),unsigned(params.size())),qb=upload(queries.data(),unsigned(queries.size()));
    auto lb=make(lbytes,rw,MemoryResidency::DeviceLocal),ob=make(bytes,rw,MemoryResidency::DeviceLocal);
    auto status=make(4,rw,MemoryResidency::DeviceLocal);
    auto read=make(4,std::uint16_t(BufferUsage::CopyDestination),MemoryResidency::Readback);
    auto full=make(compactBytes,std::uint16_t(BufferUsage::CopyDestination),MemoryResidency::Readback);
    BufferHandle slots[]={make(compactBytes,rw,MemoryResidency::DeviceLocal,expected.data()),make(compactBytes,rw,MemoryResidency::DeviceLocal,seed.data())};
    if(!sb||!pb||!qb||!lb||!ob||!status||!read||!full||!slots[0]||!slots[1]||!dev.SupportsCompletionWait())return false;
    GiUpdateScheduleV1 scheduler;
    GiPublicationRaster raster;if(!raster.Init(dev))return false;
    std::vector<unsigned char> baseline,pixels;
    unsigned rasterFrames=0,oracleError=0,pollCount=0;double rasterPeak=0;
    auto poll=[&](std::uint64_t fence){
        auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
        while(dev.CompletedValue()<fence){
            if(std::chrono::steady_clock::now()>=deadline)return false;
            ++pollCount;std::this_thread::sleep_for(std::chrono::microseconds(100));
        }
        return true;
    };
    auto drawOnly=[&](std::vector<unsigned char>& image){
        auto cmd=dev.BeginCommandList();if(!cmd)return false;
        bool ok=raster.Record(dev,cmd,slots[scheduler.ActiveSlot()]);
        dev.EndCommandList(cmd);if(!ok)return false;
        auto fence=dev.Submit(cmd);
        if(!fence||!scheduler.MarkRead(fence)||!poll(fence)||!raster.Read(dev,image))return false;
        GpuTimestampResult times[32];dev.CollectGpuTimestamps(times,32);
        return true;
    };
    if(!drawOnly(baseline)||!raster.Oracle(baseline,expected,oracleError)||!raster.Save(baseline,std::string(output)+"_before.ppm"))return false;
    unsigned submitted=0,probeBatches=0,receiverBatches=0;double sum=0,peak=0,probePeak=0,receiverPeak=0;
    auto step=[&](BufferHandle transportParams,bool expectFailure){
        const auto range=scheduler.Next(64,4096);if(!range.count)return false;
        const bool probe=range.stage==GiUpdateStageV1::Probes;
        const unsigned rc[]={range.first,range.count,0,0};
        const unsigned pc[]={range.count,range.first,offset+range.first*4,unsigned(seed.size())};
        const unsigned sc[]={probe?range.first*16+3:offset+range.first*4+3,range.count,probe?16u:4u,probe?0u:1u};
        auto rcfg=upload(rc,4),pcfg=upload(pc,4),scfg=upload(sc,4);
        if(!rcfg||!pcfg||!scfg)return false;
        const auto dst=slots[range.slot],source=probe?lb:dst;
        auto cmd=dev.BeginCommandList();if(!cmd)return false;
        bool ok=dev.BeginGpuTimestamp(cmd,GpuTimestampScope::Compute)&&dev.TransitionBuffer(cmd,sb,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,rcfg,BufferState::StorageRead);
        if(probe){
            ok=ok&&dev.TransitionBuffer(cmd,transportParams,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,lb,BufferState::StorageReadWrite)&&
                dev.BindComputePipeline(cmd,bake)&&dev.BindStorageBuffer(cmd,0,sb,0,scene.size()*4)&&
                dev.BindStorageBuffer(cmd,1,transportParams,0,params.size()*4)&&dev.BindStorageBuffer(cmd,2,lb,0,lbytes)&&
                dev.BindStorageBuffer(cmd,3,rcfg,0,16)&&dev.Dispatch(cmd,range.count,1,1);
        }else{
            ok=ok&&dev.TransitionBuffer(cmd,qb,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,lb,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,ob,BufferState::StorageReadWrite)&&
                dev.BindComputePipeline(cmd,sample)&&dev.BindStorageBuffer(cmd,0,sb,0,scene.size()*4)&&dev.BindStorageBuffer(cmd,1,qb,0,queries.size()*4)&&
                dev.BindStorageBuffer(cmd,2,lb,0,lbytes)&&dev.BindStorageBuffer(cmd,3,ob,0,bytes)&&dev.BindStorageBuffer(cmd,4,rcfg,0,16)&&
                dev.Dispatch(cmd,(range.count+63)/64,1,1)&&dev.TransitionBuffer(cmd,ob,BufferState::StorageRead)&&
                dev.TransitionBuffer(cmd,pcfg,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,dst,BufferState::StorageReadWrite)&&dev.BindComputePipeline(cmd,pack)&&
                dev.BindStorageBuffer(cmd,0,ob,0,bytes)&&dev.BindStorageBuffer(cmd,1,pcfg,0,16)&&dev.BindStorageBuffer(cmd,2,dst,0,compactBytes)&&
                dev.Dispatch(cmd,(range.count+63)/64,1,1);
        }
        ok=ok&&dev.TransitionBuffer(cmd,source,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,scfg,BufferState::StorageRead)&&
            dev.TransitionBuffer(cmd,status,BufferState::StorageReadWrite)&&dev.BindComputePipeline(cmd,scan)&&
            dev.BindStorageBuffer(cmd,0,source,0,probe?lbytes:compactBytes)&&dev.BindStorageBuffer(cmd,1,scfg,0,16)&&
            dev.BindStorageBuffer(cmd,2,status,0,4)&&dev.Dispatch(cmd,1,1,1)&&dev.EndGpuTimestamp(cmd,GpuTimestampScope::Compute)&&
            dev.TransitionBuffer(cmd,status,BufferState::CopySource)&&dev.TransitionBuffer(cmd,read,BufferState::CopyDestination)&&
            dev.CopyBuffer(cmd,status,0,read,0,4)&&dev.TransitionBuffer(cmd,read,BufferState::HostRead);
        ok=ok&&raster.Record(dev,cmd,slots[scheduler.ActiveSlot()]);
        dev.EndCommandList(cmd);if(!ok){std::cerr<<dev.LastError();return false;}
        auto fence=dev.Submit(cmd);if(!fence||!scheduler.Submitted(range,fence)||scheduler.Next(64,4096).count)return false;
        if(!scheduler.MarkRead(fence)||!poll(fence)||!raster.Read(dev,pixels)||pixels!=baseline)return false;
        ++rasterFrames;
        unsigned errors=UINT32_MAX;if(!dev.ReadBuffer(read,0,&errors,4)||!scheduler.Complete(fence,dev.CompletedValue(),errors==0))return false;
        GpuTimestampResult times[32];double ms=0;
        for(unsigned i=0,n=unsigned(dev.CollectGpuTimestamps(times,32));i<n;++i)
            if(times[i].submissionSerial==fence){
                if(times[i].scope==GpuTimestampScope::Compute)ms=times[i].durationNanoseconds/1e6;
                if(times[i].scope==GpuTimestampScope::IndirectDraw)rasterPeak=(std::max)(rasterPeak,times[i].durationNanoseconds/1e6);
            }
        for(auto b:{rcfg,pcfg,scfg})dev.Destroy(b);
        if(expectFailure){std::cout<<"GI_UPDATE rejected_failed_lobes="<<errors<<std::endl;return errors>0&&!scheduler.Building();}
        if(errors||ms<=0)return false;
        ++submitted;sum+=ms;peak=(std::max)(peak,ms);
        if(probe){++probeBatches;probePeak=(std::max)(probePeak,ms);}else{++receiverBatches;receiverPeak=(std::max)(receiverPeak,ms);}
        return true;
    };
    if(!scheduler.Begin(1,params[0],count,dev.CompletedValue()))return false;
    // Force a real transport failure. Old cache must stay active.
    auto bad=params;bad[1]=0;auto badBuffer=upload(bad.data(),unsigned(bad.size()));
    if(!badBuffer||!step(badBuffer,true)||scheduler.ActiveSlot()!=0||scheduler.PublishedRevision()!=0)return false;
    dev.Destroy(badBuffer);
    if(!scheduler.Begin(2,params[0],count,dev.CompletedValue()))return false;
    while(scheduler.Building()){
        if(!step(pb,false))return false;
        if(scheduler.Building()&&(scheduler.ActiveSlot()!=0||scheduler.PublishedRevision()!=0))return false;
    }
    if(scheduler.ActiveSlot()!=1||scheduler.PublishedRevision()!=2||!drawOnly(pixels)||pixels!=baseline)return false;
    auto readSlot=[&](unsigned slot,Words& out){
        auto cmd=dev.BeginCommandList();if(!cmd)return false;
        bool ok=dev.TransitionBuffer(cmd,slots[slot],BufferState::CopySource)&&dev.TransitionBuffer(cmd,full,BufferState::CopyDestination)&&
            dev.CopyBuffer(cmd,slots[slot],0,full,0,compactBytes)&&dev.TransitionBuffer(cmd,full,BufferState::HostRead);
        dev.EndCommandList(cmd);if(!ok)return false;
        auto fence=dev.Submit(cmd);if(!fence)return false;
        if(slot==scheduler.ActiveSlot()&&!scheduler.MarkRead(fence))return false;
        if(!dev.WaitForValue(fence))return false;
        out.resize(seed.size());return dev.ReadBuffer(full,0,out.data(),compactBytes);
    };
    Words old,actual;
    if(!readSlot(0,old)||old!=expected||!readSlot(1,actual)||!ValidateGiSurfaceTableV1(actual,5)||actual!=expected)return false;
    std::ofstream outputFile(std::string(output)+".charts",std::ios::binary);
    outputFile.write(reinterpret_cast<const char*>(actual.data()),compactBytes);
    std::cout<<"GI_UPDATE published_revision="<<scheduler.PublishedRevision()<<" probes="<<params[0]<<" receivers="<<count<<" submissions="<<submitted
        <<" probe_batches="<<probeBatches<<" receiver_batches="<<receiverBatches<<" status_readback_bytes="<<submitted*4
        <<" gpu_total_ms="<<sum<<" max_batch_ms="<<peak<<" max_probe_ms="<<probePeak<<" max_receiver_ms="<<receiverPeak
        <<" original_untouched=1 candidate_exact=1"<<std::endl;
    // Independent analytic oracle: halve every point-light intensity.
    // Reflected radiance scales by 0.5; emissive, visibility and flags stay unchanged.
    Words raw(count*24),scaledExpected=expected;
    std::ifstream refRaw(rawReference,std::ios::binary);
    if(!refRaw.read(reinterpret_cast<char*>(raw.data()),raw.size()*4)||refRaw.peek()!=EOF)return false;
    unsigned changed=0;
    for(unsigned i=0;i<count;++i){
        unsigned p=i*24,q=offset+i*4;bool valid=expected[q+3]!=0;
        if(raw[p+3]||valid!=(real(raw[p+7])>0))return false;
        for(unsigned c=0;c<3;++c){
            if(expected[q+c]!=std::bit_cast<unsigned>(valid?real(raw[p+c])+real(raw[p+4+c]):0.f))return false;
            scaledExpected[q+c]=std::bit_cast<unsigned>(valid?real(raw[p+c])*.5f+real(raw[p+4+c]):0.f);
            if(scaledExpected[q+c]!=expected[q+c])++changed;
        }
    }
    if(!changed)return false;
    auto half=params;
    for(unsigned l=0;l<half[4];++l)for(unsigned c=0;c<3;++c){
        unsigned p=half[6]+l*8+4+c;half[p]=std::bit_cast<unsigned>(real(half[p])*.5f);
    }
    auto halfBuffer=upload(half.data(),unsigned(half.size()));
    if(!halfBuffer||!scheduler.Begin(3,params[0],count,dev.CompletedValue()))return false;
    submitted=probeBatches=receiverBatches=0;sum=peak=probePeak=receiverPeak=0;
    while(scheduler.Building()){
        if(!step(halfBuffer,false))return false;
        if(scheduler.Building()&&(scheduler.ActiveSlot()!=1||scheduler.PublishedRevision()!=2))return false;
    }
    if(scheduler.ActiveSlot()!=0||scheduler.PublishedRevision()!=3||!readSlot(1,old)||old!=expected||!readSlot(0,actual)||!ValidateGiSurfaceTableV1(actual,5))return false;
    unsigned differences=0;double maxError=0;
    for(unsigned i=0;i<actual.size();++i)if(actual[i]!=scaledExpected[i]){
        ++differences;
        if(i<offset||i>=offset+count*4||(i-offset)%4==3)return false;
        maxError=(std::max)(maxError,double(std::abs(real(actual[i])-real(scaledExpected[i]))));
    }
    if(maxError>1e-5||!drawOnly(pixels)||!raster.Oracle(pixels,scaledExpected,oracleError)||pixels==baseline||
       !raster.Save(pixels,std::string(output)+"_after.ppm"))return false;
    unsigned changedPixels=0;
    for(unsigned i=0;i<pixels.size();i+=4)if(std::memcmp(pixels.data()+i,baseline.data()+i,3)!=0)++changedPixels;
    std::cout<<"GI_PUBLICATION coherent_samples="<<count<<" old_cache_frames_exact="<<rasterFrames<<" changed_pixels="<<changedPixels
        <<" raster_oracle_max_rgb8="<<oracleError<<" completion_polls="<<pollCount<<" max_raster_ms="<<rasterPeak<<std::endl;
    raster.Destroy(dev);
    std::ofstream scaledFile(std::string(output)+"_half.charts",std::ios::binary);
    scaledFile.write(reinterpret_cast<const char*>(actual.data()),compactBytes);
    std::cout<<"GI_UPDATE half_light revision=3 changed_rgb_words="<<changed<<" oracle_differences="<<differences
        <<" max_linear_error="<<maxError<<" submissions="<<submitted<<" gpu_total_ms="<<sum<<" max_batch_ms="<<peak<<" previous_untouched=1"<<std::endl;
    dev.Destroy(halfBuffer);
    for(auto b:{sb,pb,qb,lb,ob,status,read,full,slots[0],slots[1]})dev.Destroy(b);
    return bool(outputFile)&&bool(scaledFile);
}
int main(int argc,char** argv){
    if(argc!=7)return 2;std::cout<<std::unitbuf;
    const bool vk=std::string(argv[1])=="vulkan";
    if(!vk&&std::string(argv[1])!="d3d12")return 2;
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackGiScene");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    DeviceDesc dd{};dd.nativeWindow=hwnd;dd.surfaceWidth=64;dd.surfaceHeight=64;dd.vsync=false;dd.gpuHint="nvidia";
    std::string error;auto device=CreateDevice(vk?Api::Vulkan:Api::Direct3D,dd,error);
    if(!device||!device->SupportsCompute()||!device->SupportsGpuTimestamps()||!device->SupportsCompletionWait()){std::cerr<<error;return 1;}
    std::cout<<"GI scene adapter "<<device->AdapterName()<<"\n";
    const ComputeStorageBindingDesc b[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},{2,StorageBufferAccess::ReadWrite}};
    const ComputeStorageBindingDesc s[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},{2,StorageBufferAccess::ReadOnly},{3,StorageBufferAccess::ReadWrite}};
    auto create=[&](const char* src,const ComputeStorageBindingDesc* bindings,unsigned n){
        auto sh=device->CreateShader(ShaderStage::Compute,src,std::strlen(src),"main",vk?"comp":"cs_5_0");
        auto p=sh?device->CreateComputePipeline({sh,bindings,n}):ComputePipelineHandle{};
        if(sh)device->Destroy(sh);return p;
    };

    const ComputeStorageBindingDesc rb[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},{2,StorageBufferAccess::ReadWrite},{3,StorageBufferAccess::ReadOnly}};
    const ComputeStorageBindingDesc rs[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},{2,StorageBufferAccess::ReadOnly},{3,StorageBufferAccess::ReadWrite},{4,StorageBufferAccess::ReadOnly}};
    auto bake=create(vk?shaders::kGiUpdateTransportComputeGlsl:shaders::kGiUpdateTransportComputeHlsl,rb,4);
    auto sample=create(vk?shaders::kGiUpdateReceiverComputeGlsl:shaders::kGiUpdateReceiverComputeHlsl,rs,5);
    auto pack=create(vk?shaders::kGiPackComputeGlsl:shaders::kGiPackComputeHlsl,b,3);
    auto scan=create(vk?shaders::kGiUpdateStatusComputeGlsl:shaders::kGiUpdateStatusComputeHlsl,b,3);
    if(!bake||!sample||!pack||!scan){std::cerr<<device->LastError();return 1;}
    bool ok=run(*device,bake,sample,pack,scan,argv[2],argv[3],argv[4],unsigned(std::stoul(argv[5])),argv[6]);
    device->Destroy(bake);device->Destroy(sample);device->Destroy(pack);device->Destroy(scan);return ok?0:1;
}
