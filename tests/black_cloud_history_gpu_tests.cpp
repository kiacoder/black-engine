#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "black_horizon_weather_environment.h"
#include "shaders/black_cloud_history_compute_sources.h"
#include "shaders/black_cloud_planetary_history_sources.h"
#include "rhi/rhi_device.h"
#include "rhi_test_common.h"
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iostream>
#include <vector>
using namespace black::horizon;
using namespace black::rhi;
using D3=std::array<double,3>;
using Words=std::vector<std::uint32_t>;
using Clock=std::chrono::steady_clock;
namespace {
std::uint32_t bits(double x){return std::bit_cast<std::uint32_t>(float(x));}
float real(std::uint32_t x){return std::bit_cast<float>(x);}
D3 normalized(D3 d){const double n=std::hypot(d[0],d[1],d[2]);for(auto& v:d)v/=n;return d;}
D3 point(const D3& p,const D3& d,double t){return {p[0]+d[0]*t,p[1]+d[1]*t,p[2]+d[2]*t};}
void append(Words& words,const D3& p,const D3& d,const PlanetaryCloudIntervalsV1& intervals,bool sky,unsigned prior,double wind){
    words.push_back(intervals.count);words.push_back(sky?1u:0u);
    for(unsigned k=0;k<2;++k)for(unsigned end=0;end<2;++end){
        const auto seg=intervals.segments[k];
        const auto q=k<intervals.count?point(p,d,end?seg.endMeters:seg.beginMeters):D3{};
        for(double x:q)words.push_back(bits(x));
    }
    words.push_back(prior);words.push_back(bits(wind));
}
bool run(IDevice& dev,ComputePipelineHandle build,ComputePipelineHandle validate,unsigned w,unsigned h,double coverage){
    PlanetaryCloudSettingsV1 s{};s.coverage=coverage;s.extinctionPerMeter=.0005;
    const D3 oldEye{0,s.planetRadiusMeters+7000,7000},oldWind{360,0,120};
    const double pitch=1.6/w;
    const unsigned n=w*h;
    std::vector<PlanetaryEmptyViewHistoryV1> history(n);
    Words records;records.reserve(std::size_t(n)*16*6);
    auto start=Clock::now();
    for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){
        const auto ray=normalized({(x+.5-w/2.)*pitch,-1,(y+.5-h/2.)*pitch});
        auto& v=history[y*w+x];
        if(!BuildPlanetaryEmptyViewHistoryV1(s,oldEye,ray,oldWind,1.e6,true,v))return false;
        append(records,oldEye,ray,v.intervals,true,0,0);
    }
    double cpuBuild=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    struct Expected{bool cpuHit,zero;unsigned frame;};
    std::vector<Expected> expected;
    for(unsigned frame=0;frame<5;++frame){
        const double motion=std::array<double,5>{0,2,10,50,250}[frame];
        const D3 eye{motion,oldEye[1]+motion*.2,oldEye[2]-motion*.5};
        const D3 wind{oldWind[0]+motion*.2,0,oldWind[2]+motion*.1};
        const double windTravel=std::hypot(wind[0]-oldWind[0],wind[1]-oldWind[1],wind[2]-oldWind[2]);
        for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){
            const auto ray=normalized({(x+.5-w/2.)*pitch+motion*.00002,-1,(y+.5-h/2.)*pitch});
            PlanetaryCloudIntervalsV1 intervals;
            if(!IntersectPlanetaryCloudV1(s,eye,ray,1.e6,intervals))return false;
            if(!intervals.count)continue;
            auto anchor=point(eye,ray,(intervals.segments[0].beginMeters+intervals.segments[0].endMeters)*.5);
            for(unsigned k=0;k<3;++k)anchor[k]-=oldEye[k];
            if(-anchor[1]<=0)continue;
            const int px=int(std::floor(anchor[0]/(-anchor[1])/pitch+w/2.)),py=int(std::floor(anchor[2]/(-anchor[1])/pitch+h/2.));
            if(px<0||py<0||px>=int(w)||py>=int(h))continue;
            const unsigned prior=unsigned(py)*w+unsigned(px);
            const bool cpuHit=TryPlanetaryEmptyViewHistoryV1(history[prior],s,eye,ray,wind,1.e6,true);
            bool zero=true;
            for(unsigned k=0;k<intervals.count;++k){
                const auto a=intervals.segments[k];
                for(unsigned j=0;j<64;++j){
                    const double t=a.beginMeters+(j+.5)*(a.endMeters-a.beginMeters)/64;
                    double density=0;
                    if(!SamplePlanetaryCloudV1(s,point(eye,ray,t),wind,density))return false;
                    if(density!=0)zero=false;
                }
            }
            append(records,eye,ray,intervals,true,prior,windTravel);
            expected.push_back({cpuHit,zero,frame});
        }
    }
    // Explicit misses: opaque, missing prior, changed topology, huge wind,
    // malformed negative wind. Host is responsible for dependency keys.
    auto& a=history[0];
    for(unsigned k=0;k<5;++k){
        auto intervals=a.intervals;
        if(k==2)intervals.count=0;
        append(records,a.origin,a.direction,intervals,k!=0,k==1?n:0,k==3?1.e6:k==4?-1:0);
        expected.push_back({false,false,5});
    }
    const unsigned q=unsigned(expected.size());
    Words meta{n,q,bits(s.planetRadiusMeters),bits(s.weatherScaleMeters),bits(s.coverage),
        bits(s.peakDensity),bits(s.extinctionPerMeter),bits(oldWind[0]),bits(oldWind[1]),bits(oldWind[2])};
    auto make=[&](std::uint64_t bytes,std::uint16_t usage,MemoryResidency res,const void* data=nullptr){
        BufferDesc b{};b.sizeBytes=bytes;b.usage=usage;b.residency=res;b.initialData=data;return dev.CreateBuffer(b);
    };
    const auto ro=static_cast<std::uint16_t>(BufferUsage::StorageReadOnly)|static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    const auto rw=static_cast<std::uint16_t>(BufferUsage::Storage)|static_cast<std::uint16_t>(BufferUsage::CopySource);
    const auto rd=static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    auto rec=make(records.size()*4,ro,MemoryResidency::DeviceLocal,records.data());
    auto mb=make(meta.size()*4,ro,MemoryResidency::DeviceLocal,meta.data());
    auto radii=make(n*4,rw,MemoryResidency::DeviceLocal);
    auto hits=make(q*4,rw,MemoryResidency::DeviceLocal);
    auto radiusRead=make(n*4,rd,MemoryResidency::Readback);
    auto hitRead=make(q*4,rd,MemoryResidency::Readback);
    if(!rec||!mb||!radii||!hits||!radiusRead||!hitRead)return false;
    auto dispatch=[&](bool generate,bool capture,Words& result,Words& rr,double& total,double& validation){
        auto cmd=dev.BeginCommandList();if(!cmd)return false;
        bool ok=dev.TransitionBuffer(cmd,rec,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,mb,BufferState::StorageRead)&&
            dev.BeginGpuTimestamp(cmd,GpuTimestampScope::Frame);
        if(generate)ok=ok&&dev.TransitionBuffer(cmd,radii,BufferState::StorageReadWrite)&&dev.BindComputePipeline(cmd,build)&&
            dev.BindStorageBuffer(cmd,0,rec,0,records.size()*4)&&dev.BindStorageBuffer(cmd,1,mb,0,meta.size()*4)&&
            dev.BindStorageBuffer(cmd,2,radii,0,n*4)&&dev.Dispatch(cmd,(n+63)/64,1,1);
        ok=ok&&dev.TransitionBuffer(cmd,radii,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,hits,BufferState::StorageReadWrite)&&
            dev.BindComputePipeline(cmd,validate)&&dev.BindStorageBuffer(cmd,0,rec,0,records.size()*4)&&
            dev.BindStorageBuffer(cmd,1,mb,0,meta.size()*4)&&dev.BindStorageBuffer(cmd,2,radii,0,n*4)&&
            dev.BindStorageBuffer(cmd,3,hits,0,q*4)&&dev.BeginGpuTimestamp(cmd,GpuTimestampScope::Compute)&&
            dev.Dispatch(cmd,(q+63)/64,1,1)&&dev.EndGpuTimestamp(cmd,GpuTimestampScope::Compute)&&dev.EndGpuTimestamp(cmd,GpuTimestampScope::Frame);
        if(capture)ok=ok&&dev.TransitionBuffer(cmd,hits,BufferState::CopySource)&&dev.TransitionBuffer(cmd,hitRead,BufferState::CopyDestination)&&
            dev.CopyBuffer(cmd,hits,0,hitRead,0,q*4)&&dev.TransitionBuffer(cmd,hitRead,BufferState::HostRead)&&
            dev.TransitionBuffer(cmd,radii,BufferState::CopySource)&&dev.TransitionBuffer(cmd,radiusRead,BufferState::CopyDestination)&&
            dev.CopyBuffer(cmd,radii,0,radiusRead,0,n*4)&&dev.TransitionBuffer(cmd,radiusRead,BufferState::HostRead);
        dev.EndCommandList(cmd);if(!ok){std::cerr<<dev.LastError();return false;}
        auto fence=dev.Submit(cmd);if(!fence||!dev.WaitForValue(fence))return false;
        GpuTimestampResult ts[16];total=validation=0;
        for(unsigned i=0,m=unsigned(dev.CollectGpuTimestamps(ts,16));i<m;++i){
            if(ts[i].submissionSerial!=fence)continue;
            if(ts[i].scope==GpuTimestampScope::Frame)total=double(ts[i].durationNanoseconds)/1.e6;
            if(ts[i].scope==GpuTimestampScope::Compute)validation=double(ts[i].durationNanoseconds)/1.e6;
        }
        if(total<=0||validation<=0)return false;
        if(capture){result.resize(q);rr.resize(n);if(!dev.ReadBuffer(hitRead,0,result.data(),q*4)||!dev.ReadBuffer(radiusRead,0,rr.data(),n*4))return false;}
        return true;
    };
    Words result,rr,repeat,rr2;double total=0,validation=0;
    if(!dispatch(true,true,result,rr,total,validation)||!dispatch(false,true,repeat,rr2,total,validation)||result!=repeat||rr!=rr2)return false;
    if(!dispatch(true,true,repeat,rr2,total,validation)||result!=repeat||rr!=rr2)return false;
    unsigned cert=0,cpuCert=0,cpuHits=0,gpuHits=0;std::array<unsigned,6> frameHits{},frameQueries{};
    for(unsigned i=0;i<n;++i){
        cpuCert+=history[i].certified;
        const float rad=real(rr[i]);if(!std::isfinite(rad)||rad<0)return false;
        if(rad>0){
            ++cert;
            if(!history[i].certified||rad>history[i].radiusMeters){std::cerr<<"BC019C radius overclaim "<<i<<" "<<rad<<" "<<history[i].radiusMeters<<"\n";return false;}
        }
    }
    for(unsigned i=0;i<q;++i){
        cpuHits+=expected[i].cpuHit;
        ++frameQueries[expected[i].frame];
        if(result[i]>1)return false;
        if(result[i]){
            ++gpuHits;++frameHits[expected[i].frame];
            if(!expected[i].cpuHit||!expected[i].zero){std::cerr<<"BC019C false hit "<<i<<"\n";return false;}
        }
    }
    if(coverage==.25&&gpuHits<q/2)return false;
    if(coverage>=.65&&gpuHits!=0)return false;
    std::vector<double> builds,lookups;
    for(unsigned i=0;i<12;++i){
        if(!dispatch(true,false,repeat,rr2,total,validation))return false;
        builds.push_back(total);
        if(!dispatch(false,false,repeat,rr2,total,validation))return false;
        lookups.push_back(validation);
    }
    std::sort(builds.begin(),builds.end());std::sort(lookups.begin(),lookups.end());
    std::cout<<"BC019C grid="<<w<<"x"<<h<<" coverage="<<coverage<<" cpu_cert="<<cpuCert<<" gpu_cert="<<cert
        <<" queries="<<q<<" cpu_hits="<<cpuHits<<" gpu_hits="<<gpuHits<<" cpu_build_ms="<<cpuBuild
        <<" gpu_build_and_validate_p50_ms="<<builds[6]<<" gpu_build_and_validate_p95_ms="<<builds.back()
        <<" gpu_resident_validate_p50_ms="<<lookups[6]<<" gpu_resident_validate_p95_ms="<<lookups.back()<<" exact_replay PASS\n";
    for(unsigned i=0;i<6;++i)std::cout<<"BC019C frame="<<i<<" accepted="<<frameHits[i]<<" queries="<<frameQueries[i]<<"\n";
    for(auto b:{rec,mb,radii,hits,radiusRead,hitRead})dev.Destroy(b);
    return true;
}
}
static bool VerifyLiveProducer(IDevice& dev,bool vk){
    std::array<float,448> packed{};
    const float pitch=-.65f;
    packed[7]=100000;packed[9]=std::sin(pitch);packed[10]=-std::cos(pitch);
    packed[11]=std::tan(.872664626f/2);packed[12]=1;packed[15]=16.f/9;
    packed[17]=std::cos(pitch);packed[18]=std::sin(pitch);packed[19]=.5f;
    packed[416]=0;packed[417]=6360000.f+7000;packed[418]=12;
    packed[420]=6360000;packed[421]=1500;packed[422]=4500;packed[423]=.85f;
    packed[427]=.0005f;packed[428]=7000;packed[431]=.25f;packed[444]=12000;
    const char* src=vk?shaders::kPlanetaryHistoryBuildGlsl:shaders::kPlanetaryHistoryBuildHlsl;
    auto shader=dev.CreateShader(ShaderStage::Compute,src,std::strlen(src),"main",vk?"comp":"cs_5_0");
    const ComputeStorageBindingDesc bindings[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadWrite}};
    auto pipeline=dev.CreateComputePipeline({shader,bindings,2});
    constexpr unsigned words=448+128*72*7;
    BufferDesc b{};b.sizeBytes=sizeof(packed);b.usage=static_cast<std::uint16_t>(BufferUsage::StorageReadOnly)|static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    b.residency=MemoryResidency::DeviceLocal;b.initialData=packed.data();auto meta=dev.CreateBuffer(b);
    b.sizeBytes=words*4;b.usage=static_cast<std::uint16_t>(BufferUsage::Storage)|static_cast<std::uint16_t>(BufferUsage::CopySource);
    b.initialData=nullptr;auto history=dev.CreateBuffer(b);
    b.usage=static_cast<std::uint16_t>(BufferUsage::CopyDestination);b.residency=MemoryResidency::Readback;auto read=dev.CreateBuffer(b);
    if(!shader||!pipeline||!meta||!history||!read)return false;
    auto cmd=dev.BeginCommandList();if(!cmd)return false;
    const bool ok=dev.TransitionBuffer(cmd,meta,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,history,BufferState::StorageReadWrite)&&
        dev.BindComputePipeline(cmd,pipeline)&&dev.BindStorageBuffer(cmd,0,meta,0,sizeof(packed))&&dev.BindStorageBuffer(cmd,1,history,0,words*4)&&
        dev.Dispatch(cmd,144,1,1)&&dev.TransitionBuffer(cmd,history,BufferState::CopySource)&&
        dev.TransitionBuffer(cmd,read,BufferState::CopyDestination)&&dev.CopyBuffer(cmd,history,0,read,0,words*4)&&dev.TransitionBuffer(cmd,read,BufferState::HostRead);
    dev.EndCommandList(cmd);if(!ok)return false;
    auto fence=dev.Submit(cmd);Words result(words);
    if(!fence||!dev.WaitForValue(fence)||!dev.ReadBuffer(read,0,result.data(),words*4))return false;
    unsigned n=0,invalid=0;float maxRadius=0;
    for(unsigned i=0;i<9216;++i){
        const unsigned k=448+i*7;const float r=real(result[k+6]);
        n+=r>0;invalid+=!std::isfinite(r)||r<0;maxRadius=(std::max)(maxRadius,r);
        if(r>0){
            const D3 a{real(result[k]),real(result[k+1]),real(result[k+2])};
            const D3 b{real(result[k+3]),real(result[k+4]),real(result[k+5])};
            const auto norm=[](const D3& p){return std::hypot(p[0],p[1],p[2]);};
            if(!(norm(a)>0&&norm(b)>norm(a)&&norm(b)<=100001))++invalid;
            if(i==36*128+64)std::cout<<"BC019F endpoints "<<a[0]<<","<<a[1]<<","<<a[2]<<" -> "<<b[0]<<","<<b[1]<<","<<b[2]<<" norms="<<norm(a)<<","<<norm(b)<<"\n";
            if(std::abs(a[0]*b[1]-a[1]*b[0])>500||std::abs(a[1]*b[2]-a[2]*b[1])>500)++invalid;
        }
    }
    const bool header=std::memcmp(result.data(),packed.data(),sizeof(packed))==0;
    std::cout<<"BC019F LIVE PRODUCER header="<<header<<" positive="<<n<<" invalid="<<invalid<<" max_radius="<<maxRadius<<" center_radius="<<real(result[448+(36*128+64)*7+6])<<"\n";
    dev.Destroy(meta);dev.Destroy(history);dev.Destroy(read);dev.Destroy(pipeline);dev.Destroy(shader);
    return header&&invalid==0&&n>0;
}
int main(int argc,char** argv){
    std::cout<<std::unitbuf;
    const bool vk=argc>1&&std::string(argv[1])=="vulkan";
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackCloudHistoryGpu");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    DeviceDesc dd{};dd.nativeWindow=hwnd;dd.surfaceWidth=64;dd.surfaceHeight=64;dd.vsync=false;dd.gpuHint="nvidia";
    std::string error;auto device=CreateDevice(vk?Api::Vulkan:Api::Direct3D,dd,error);
    if(!device||!device->SupportsCompute()||!device->SupportsGpuTimestamps()){std::cerr<<error;return 1;}
    std::cout<<"BC019C adapter "<<device->AdapterName()<<"\n";
    if(argc>2&&std::string(argv[2])=="liveproducer")return VerifyLiveProducer(*device,vk)?0:1;
    auto shader=[&](const char* src){return device->CreateShader(ShaderStage::Compute,src,std::strlen(src),"main",vk?"comp":"cs_5_0");};
    auto bs=shader(vk?shaders::kCloudHistoryBuildGlsl:shaders::kCloudHistoryBuildHlsl);
    auto vs=shader(vk?shaders::kCloudHistoryValidateGlsl:shaders::kCloudHistoryValidateHlsl);
    const ComputeStorageBindingDesc bb[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},{2,StorageBufferAccess::ReadWrite}};
    const ComputeStorageBindingDesc vb[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},{2,StorageBufferAccess::ReadOnly},{3,StorageBufferAccess::ReadWrite}};
    ComputePipelineDesc bd{bs,bb,3},vd{vs,vb,4};
    auto bp=device->CreateComputePipeline(bd),vp=device->CreateComputePipeline(vd);
    if(!bs||!vs||!bp||!vp){std::cerr<<device->LastError();return 1;}
    for(double c:{.25,.45,.65,1.})if(!run(*device,bp,vp,64,36,c))return 1;
    if(!run(*device,bp,vp,128,72,.25))return 1;
    device->Destroy(bp);device->Destroy(vp);device->Destroy(bs);device->Destroy(vs);return 0;
}
