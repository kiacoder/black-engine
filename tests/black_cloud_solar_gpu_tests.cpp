#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "black_horizon_weather_environment.h"
#include "shaders/black_cloud_solar_compute_sources.h"
#include "rhi/rhi_device.h"
#include "rhi_test_common.h"
#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iostream>
#include <fstream>
#include <cstdlib>
#include <vector>
using namespace black::horizon;
using namespace black::rhi;
using Clock=std::chrono::steady_clock;
using Words=std::vector<std::uint32_t>;
namespace {
std::uint32_t bits(double x){return std::bit_cast<std::uint32_t>(float(x));}
float real(std::uint32_t x){return std::bit_cast<float>(x);}
bool run(IDevice& dev,ComputePipelineHandle pipe,ComputePipelineHandle lookup,unsigned side,double mu,double coverage){
    PlanetaryCloudSettingsV1 s{};s.coverage=coverage;s.extinctionPerMeter=.0005;
    const std::array<double,3> sun{std::sqrt(1-mu*mu),mu,0},offset{360,0,120};
    PlanetarySolarVolumeDescV1 d{};d.center={0,s.planetRadiusMeters+3000,7000};
    d.halfWidthMeters=d.halfHeightMeters=12000;d.backMeters=8000;d.forwardMeters=mu>.1?24000:220000;
    d.width=d.height=side;d.depth=257;d.compactColumns=true;d.minimumOutwardCosine=0;
    PlanetarySolarVolumeV1 v;
    auto start=Clock::now();
    if(!BuildPlanetarySolarVolumeV1(s,sun,offset,d,v))return false;
    double cpuMs=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    PlanetarySolarGpuLayoutV1 layout;
    auto packStart=Clock::now();
    if(!BuildPlanetarySolarGpuLayoutV1(s,sun,offset,d,layout))return false;
    double packMs=std::chrono::duration<double,std::milli>(Clock::now()-packStart).count();
    const auto& cols=layout.columns;const auto& meta=layout.meta;
    const unsigned count=meta[0];
    if(layout.nodeCount!=v.opticalDepth.size()||layout.midpointCount!=v.densityEvaluations)return false;
    for(unsigned col=0;col<v.validColumns.size();++col){
        const auto i=4+col*4;
        if(v.validColumns[col]){
            if(layout.receiverTable[i]!=v.columnOffsets[col]||
               layout.receiverTable[i+1]!=v.columnOffsets[col+1]-v.columnOffsets[col]-1||
               layout.receiverTable[i+2]!=bits(v.columnRanges[col][0]))return false;
        }else if(layout.receiverTable[i+1]!=0)return false;
    }
    auto invalid=d;invalid.width=0;
    if(BuildPlanetarySolarGpuLayoutV1(s,sun,offset,invalid,layout)||layout.nodeCount!=v.opticalDepth.size())return false;
    if(!count||v.opticalDepth.empty())return false;
    auto make=[&](std::uint64_t bytes,std::uint16_t usage,MemoryResidency residency,const void* data=nullptr){
        BufferDesc b{};b.sizeBytes=bytes;b.usage=usage;b.residency=residency;b.initialData=data;return dev.CreateBuffer(b);
    };
    const auto ro=static_cast<std::uint16_t>(BufferUsage::StorageReadOnly)|static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    const auto rw=static_cast<std::uint16_t>(BufferUsage::Storage)|static_cast<std::uint16_t>(BufferUsage::CopySource);
    const auto bytes=std::uint64_t(v.opticalDepth.size())*4;
    auto cb=make(cols.size()*4,ro,MemoryResidency::DeviceLocal,cols.data());
    auto mb=make(meta.size()*4,ro,MemoryResidency::DeviceLocal,meta.data());
    auto out=make(bytes,rw,MemoryResidency::DeviceLocal);
    auto read=make(bytes,static_cast<std::uint16_t>(BufferUsage::CopyDestination),MemoryResidency::Readback);
    if(!cb||!mb||!out||!read){std::cerr<<dev.LastError();return false;}
    auto dispatch=[&](bool capture,Words& result,double& ms){
        auto cmd=dev.BeginCommandList();if(!cmd)return false;
        bool ok=dev.TransitionBuffer(cmd,cb,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,mb,BufferState::StorageRead)&&
            dev.TransitionBuffer(cmd,out,BufferState::StorageReadWrite)&&dev.BindComputePipeline(cmd,pipe)&&
            dev.BindStorageBuffer(cmd,0,cb,0,cols.size()*4)&&dev.BindStorageBuffer(cmd,1,mb,0,meta.size()*4)&&
            dev.BindStorageBuffer(cmd,2,out,0,bytes)&&dev.BeginGpuTimestamp(cmd,GpuTimestampScope::Compute)&&
            dev.Dispatch(cmd,(count+63)/64,1,1)&&dev.EndGpuTimestamp(cmd,GpuTimestampScope::Compute);
        if(capture)ok=ok&&dev.TransitionBuffer(cmd,out,BufferState::CopySource)&&dev.TransitionBuffer(cmd,read,BufferState::CopyDestination)&&
            dev.CopyBuffer(cmd,out,0,read,0,bytes)&&dev.TransitionBuffer(cmd,read,BufferState::HostRead);
        dev.EndCommandList(cmd);if(!ok){std::cerr<<dev.LastError();return false;}
        auto fence=dev.Submit(cmd);if(!fence||!dev.WaitForValue(fence))return false;
        GpuTimestampResult ts[16];ms=0;
        for(unsigned i=0,n=unsigned(dev.CollectGpuTimestamps(ts,16));i<n;++i)
            if(ts[i].submissionSerial==fence&&ts[i].scope==GpuTimestampScope::Compute)ms=double(ts[i].durationNanoseconds)/1.e6;
        if(ms<=0)return false;
        if(capture){result.resize(v.opticalDepth.size());if(!dev.ReadBuffer(read,0,result.data(),bytes))return false;}
        return true;
    };
    Words result,replay;double ms=0;
    if(!dispatch(true,result,ms)||!dispatch(true,replay,ms)||result!=replay)return false;
    // Optional exact cross-build optical regression capture, separate per backend.
    if(const char* prefix=std::getenv("BLACK_SOLAR_OPTICAL_CAPTURE")){
        const std::string path=std::string(prefix)+"-"+std::to_string(side)+"-"+std::to_string(mu)+"-"+std::to_string(coverage)+".bin";
        if(std::getenv("BLACK_SOLAR_OPTICAL_COMPARE")){
            std::ifstream file(path,std::ios::binary|std::ios::ate);
            if(!file||file.tellg()!=static_cast<std::streamoff>(bytes))return false;
            file.seekg(0);Words baseline(result.size());
            if(!file.read(reinterpret_cast<char*>(baseline.data()),bytes)||baseline!=result){
                std::cerr<<"Solar optical baseline mismatch: "<<path<<"\n";return false;
            }
            std::cout<<"Solar optical baseline exact PASS "<<path<<"\n";
        }else{
            std::ofstream file(path,std::ios::binary|std::ios::trunc);
            if(!file.write(reinterpret_cast<const char*>(result.data()),bytes))return false;
        }
    }
    double tauMax=0,tMax=0,tSum=0;unsigned nonzero=0;
    for(unsigned col=0;col<v.validColumns.size();++col)if(v.validColumns[col]){
        auto a=v.columnOffsets[col],b=v.columnOffsets[col+1];
        if(real(result[b-1])!=0)return false;
        for(unsigned i=a;i<b;++i){
            double got=real(result[i]),ref=v.opticalDepth[i];
            if(!std::isfinite(got)||got<0||(i>a&&got>real(result[i-1])))return false;
            tauMax=std::max(tauMax,std::abs(got-ref));
            const double e=std::abs(std::exp(-got)-std::exp(-ref));tMax=std::max(tMax,e);tSum+=e;nonzero+=got>0;
        }
    }
    std::vector<double> times;
    for(int i=0;i<12;++i){if(!dispatch(false,replay,ms))return false;times.push_back(ms);}
    std::sort(times.begin(),times.end());
    std::cout<<"BC016 side="<<side<<" mu="<<mu<<" coverage="<<coverage<<" columns="<<count<<" nodes="<<result.size()
        <<" evals="<<v.densityEvaluations<<" nonzero="<<nonzero<<" cpu_full_ms="<<cpuMs<<" pack_ms="<<packMs
        <<" gpu_p50_ms="<<times[6]<<" gpu_p95_ms="<<times.back()<<" tau_max="<<tauMax
        <<" trans_mae="<<tSum/result.size()<<" trans_max="<<tMax<<" exact_replay PASS\n";
    // BC017: produce and consume optical depth in one command list.
    // The receiver ABI accepts already checked grid-space positions;
    // world-space eligibility remains the caller's responsibility.
    Words queries,table=layout.receiverTable;
    std::vector<double> expected;
    for(unsigned y=0;y<side-1;++y)for(unsigned x=0;x<side-1;++x){
        const auto col=y*side+x;
        if(!v.validColumns[col])continue;
        const double fx=x+.35,fy=y+.61;
        const double lx=-d.halfWidthMeters+2*d.halfWidthMeters*fx/(side-1);
        const double ly=-d.halfHeightMeters+2*d.halfHeightMeters*fy/(side-1);
        for(double fraction:{.2,.5,.8}){
            const auto range=v.columnRanges[col];
            const double z=range[0]+fraction*(range[1]-range[0]);
            std::array<double,3> p{};
            for(int k=0;k<3;++k)p[k]=d.center[k]+v.right[k]*lx+v.up[k]*ly+sun[k]*z;
            double t=-1;
            const double r=std::hypot(p[0],p[1],p[2]);
            double b=0;for(int k=0;k<3;++k)b+=p[k]*sun[k];
            std::array<double,3> endpoint{};
            for(int k=0;k<3;++k)endpoint[k]=d.center[k]+v.right[k]*lx+v.up[k]*ly+sun[k]*d.forwardMeters;
            double eb=0;for(int k=0;k<3;++k)eb+=endpoint[k]*sun[k];
            const bool eligible=r>s.planetRadiusMeters+s.baseAltitudeMeters&&r<s.planetRadiusMeters+s.topAltitudeMeters&&
                b>0&&eb>0&&std::hypot(endpoint[0],endpoint[1],endpoint[2])>s.planetRadiusMeters+s.topAltitudeMeters+1.e-5;
            const bool hit=TrySamplePlanetarySolarVolumeV1(v,s,sun,offset,p,t);
            if(hit&&!eligible)return false;
            queries.insert(queries.end(),{bits(fx),bits(fy),bits(z),eligible?1u:0u});
            expected.push_back(hit?t:-1.);
        }
    }
    queries.insert(queries.end(),{bits(-1),bits(1),bits(0),1,bits(1),bits(1),bits(0),0});
    expected.insert(expected.end(),{-1.,-1.});
    table[3]=unsigned(expected.size());
    auto tb=make(table.size()*4,ro,MemoryResidency::DeviceLocal,table.data());
    auto qb=make(queries.size()*4,ro,MemoryResidency::DeviceLocal,queries.data());
    auto ob=make(expected.size()*4,rw,MemoryResidency::DeviceLocal);
    auto rb=make(expected.size()*4,static_cast<std::uint16_t>(BufferUsage::CopyDestination),MemoryResidency::Readback);
    if(!tb||!qb||!ob||!rb)return false;
    const auto queryBytes=expected.size()*4;
    auto cmd=dev.BeginCommandList();if(!cmd)return false;
    const bool ok=dev.TransitionBuffer(cmd,cb,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,mb,BufferState::StorageRead)&&
        dev.TransitionBuffer(cmd,out,BufferState::StorageReadWrite)&&dev.BindComputePipeline(cmd,pipe)&&
        dev.BindStorageBuffer(cmd,0,cb,0,cols.size()*4)&&dev.BindStorageBuffer(cmd,1,mb,0,meta.size()*4)&&
        dev.BindStorageBuffer(cmd,2,out,0,bytes)&&dev.BeginGpuTimestamp(cmd,GpuTimestampScope::Frame)&&
        dev.Dispatch(cmd,(count+63)/64,1,1)&&dev.TransitionBuffer(cmd,out,BufferState::StorageRead)&&
        dev.TransitionBuffer(cmd,tb,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,qb,BufferState::StorageRead)&&
        dev.TransitionBuffer(cmd,ob,BufferState::StorageReadWrite)&&dev.BindComputePipeline(cmd,lookup)&&
        dev.BindStorageBuffer(cmd,0,out,0,bytes)&&dev.BindStorageBuffer(cmd,1,tb,0,table.size()*4)&&
        dev.BindStorageBuffer(cmd,2,qb,0,queries.size()*4)&&dev.BindStorageBuffer(cmd,3,ob,0,queryBytes)&&
        dev.BeginGpuTimestamp(cmd,GpuTimestampScope::Compute)&&dev.Dispatch(cmd,(table[3]+63)/64,1,1)&&
        dev.EndGpuTimestamp(cmd,GpuTimestampScope::Compute)&&dev.EndGpuTimestamp(cmd,GpuTimestampScope::Frame)&&
        dev.TransitionBuffer(cmd,ob,BufferState::CopySource)&&dev.TransitionBuffer(cmd,rb,BufferState::CopyDestination)&&
        dev.CopyBuffer(cmd,ob,0,rb,0,queryBytes)&&dev.TransitionBuffer(cmd,rb,BufferState::HostRead);
    dev.EndCommandList(cmd);if(!ok){std::cerr<<dev.LastError();return false;}
    auto fence=dev.Submit(cmd);if(!fence||!dev.WaitForValue(fence))return false;
    GpuTimestampResult stamps[16];double total=0,lookupMs=0;
    for(unsigned i=0,n=unsigned(dev.CollectGpuTimestamps(stamps,16));i<n;++i){
        if(stamps[i].submissionSerial!=fence)continue;
        if(stamps[i].scope==GpuTimestampScope::Frame)total=double(stamps[i].durationNanoseconds)/1.e6;
        if(stamps[i].scope==GpuTimestampScope::Compute)lookupMs=double(stamps[i].durationNanoseconds)/1.e6;
    }
    Words received(expected.size());if(!dev.ReadBuffer(rb,0,received.data(),queryBytes)||total<=0||lookupMs<=0)return false;
    unsigned hits=0,misses=0;double maxError=0,meanError=0;
    for(unsigned i=0;i<expected.size();++i){
        const float actual=real(received[i]);
        if(expected[i]<0){if(actual!=-1){std::cerr<<"BC017 missed fallback "<<i<<"\n";return false;}++misses;continue;}
        if(!std::isfinite(actual)||actual<0||actual>1){std::cerr<<"BC017 unexpected fallback "<<i<<"\n";return false;}
        const double e=std::abs(actual-expected[i]);maxError=std::max(maxError,e);meanError+=e;++hits;
    }
    std::cout<<"BC017 side="<<side<<" mu="<<mu<<" coverage="<<coverage<<" hits="<<hits<<" misses="<<misses
        <<" layout_ms="<<packMs<<" generation_and_lookup_ms="<<total<<" lookup_ms="<<lookupMs
        <<" mean_error="<<meanError/std::max(1u,hits)<<" max_error="<<maxError<<"\n";
    for(auto b:{cb,mb,out,read,tb,qb,ob,rb})dev.Destroy(b);
    if(!hits||!misses||maxError>.003)return false;
    return (coverage==0?nonzero==0:nonzero>0)&&tMax<.003;
}
}
int main(int argc,char** argv){
    std::cout<<std::unitbuf;
    const bool vk=argc>1&&std::string(argv[1])=="vulkan";
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackCloudSolarGpu");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    DeviceDesc dd{};dd.nativeWindow=hwnd;dd.surfaceWidth=64;dd.surfaceHeight=64;dd.vsync=false;dd.gpuHint="nvidia";
    std::string error;auto device=CreateDevice(vk?Api::Vulkan:Api::Direct3D,dd,error);
    if(!device||!device->SupportsCompute()||!device->SupportsGpuTimestamps()){std::cerr<<error;return 1;}
    std::cout<<"BC016 adapter "<<device->AdapterName()<<"\n";
    const char* src=vk?shaders::kSolarColumnComputeGlsl:shaders::kSolarColumnComputeHlsl;
    auto shader=device->CreateShader(ShaderStage::Compute,src,std::strlen(src),"main",vk?"comp":"cs_5_0");
    const ComputeStorageBindingDesc bindings[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},{2,StorageBufferAccess::ReadWrite}};
    ComputePipelineDesc pd{shader,bindings,3};auto pipe=device->CreateComputePipeline(pd);
    if(!shader||!pipe){std::cerr<<device->LastError();return 1;}
    const char* lookupSource=vk?shaders::kSolarLookupComputeGlsl:shaders::kSolarLookupComputeHlsl;
    auto lookupShader=device->CreateShader(ShaderStage::Compute,lookupSource,std::strlen(lookupSource),"main",vk?"comp":"cs_5_0");
    const ComputeStorageBindingDesc lookupBindings[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},
        {2,StorageBufferAccess::ReadOnly},{3,StorageBufferAccess::ReadWrite}};
    ComputePipelineDesc ld{lookupShader,lookupBindings,4};auto lookup=device->CreateComputePipeline(ld);
    if(!lookupShader||!lookup){std::cerr<<device->LastError();return 1;}
    for(auto side:{33u,65u,129u})if(!run(*device,pipe,lookup,side,.67,.65))return 1;
    if(!run(*device,pipe,lookup,65,.02,.65)||!run(*device,pipe,lookup,33,.67,0)||!run(*device,pipe,lookup,33,.67,1))return 1;
    device->Destroy(lookup);device->Destroy(lookupShader);
    device->Destroy(pipe);device->Destroy(shader);return 0;
}
