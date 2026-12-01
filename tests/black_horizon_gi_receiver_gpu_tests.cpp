#include "black_horizon_gi_probes.h"
#include "shaders/black_horizon_gi_transport_sources.h"
#include "shaders/black_horizon_gi_receiver_sources.h"
#include "rhi/rhi_device.h"
#include "rhi_test_common.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <numbers>
#include <vector>
using namespace black::horizon;
using namespace black::rhi;
using Words=std::vector<std::uint32_t>;
static float real(unsigned v){return std::bit_cast<float>(v);}
static bool run(IDevice& dev,ComputePipelineHandle bake,ComputePipelineHandle sample,bool empty,const char* imagePath){
    std::vector<GiTriangleV1> triangles;
    auto quad=[&](GiVec3V1 a,GiVec3V1 b,GiVec3V1 c,GiVec3V1 d,GiVec3V1 albedo={},GiVec3V1 emission={}){
        triangles.push_back({a,b,c,albedo,emission});triangles.push_back({a,c,d,albedo,emission});
    };
    if(!empty){
        quad({0,-100,-100},{0,100,-100},{0,100,100},{0,-100,100});
        quad({-50,2,-50},{0,2,-50},{0,2,50},{-50,2,50},{.8,0,0},{.2,0,0});
        quad({0,2,-50},{50,2,-50},{50,2,50},{0,2,50},{0,0,.6},{0,0,.1});
        const double a=.65,b=.75,c=.45,e=.55,f=.65,g=.75;
        quad({a,c,f},{a,e,f},{a,e,g},{a,c,g});
        quad({b,c,f},{b,e,f},{b,e,g},{b,c,g});
        quad({a,c,f},{b,c,f},{b,c,g},{a,c,g});
        quad({a,e,f},{b,e,f},{b,e,g},{a,e,g});
        quad({a,c,f},{b,c,f},{b,e,f},{a,e,f});
        quad({a,c,g},{b,c,g},{b,e,g},{a,e,g});
    }
    std::vector<GiPointLightV1> lights{{{-1,1,0},{10,10,10}},{{1,1,0},{10,10,10}}};
    if(empty)lights.clear();
    GiProbeGridDescV1 grid;grid.origin={-1,.25,-1};grid.spacing={2,.5,2};
    grid.samplesPerLobe=512;grid.rayBias=.0001;grid.environmentRadiance={.1,.2,.3};
    constexpr GiVec3V1 axes[]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    GiGpuTransportDescV1 td;td.samples=grid.samplesPerLobe;
    std::vector<GiReferenceDescV1> lobes;
    for(unsigned z=0;z<2;++z)for(unsigned y=0;y<2;++y)for(unsigned x=0;x<2;++x)for(auto n:axes){
        GiReferenceDescV1 q;q.position={-1.+2*x,.25+.5*y,-1.+2*z};q.normal=n;
        q.environmentRadiance=grid.environmentRadiance;q.samples=td.samples;q.rayBias=grid.rayBias;
        lobes.push_back(q);
    }
    // 64x64 receiver planes with and without visibility, then targeted checks.
    constexpr unsigned side=64,plane=side*side;
    std::vector<GiGpuProbeReceiverV1> receivers;
    for(unsigned mode=0;mode<2;++mode)for(unsigned y=0;y<side;++y)for(unsigned x=0;x<side;++x){
        GiGpuProbeReceiverV1 q;q.query.position={-1.+2*(x+.5)/side,.5,-1.+2*(y+.5)/side};
        q.query.visibility=mode==1;receivers.push_back(q);
    }
    GiGpuProbeReceiverV1 q;q.query.position={.1,.5,0};receivers.push_back(q);
    q.query.visibility=false;receivers.push_back(q);
    q.query.visibility=true;q.metallic=1;receivers.push_back(q);
    q.metallic=.5;q.baseColor={.4,.6,.8};receivers.push_back(q);
    q.query.normal={1,2,3};receivers.push_back(q);
    q.query.position={.7,.5,.7};q.query.normal={0,1,0};receivers.push_back(q);
    q.query.position={2,.5,0};receivers.push_back(q);
    const unsigned count=unsigned(receivers.size());
    GiBvhV1 bvh;Words scene,params,queries;
    if(!bvh.Build(triangles)||!bvh.PackGpuTraceV1(scene)||!PackGiGpuTransportV1(bvh,lights,lobes,td,params)||
        !PackGiGpuProbeReceiversV1(grid,receivers,65536,65536,queries))return false;
    auto old=queries;auto invalid=receivers;invalid[0].metallic=2;
    if(PackGiGpuProbeReceiversV1(grid,invalid,65536,65536,queries)||queries!=old)return false;
    const auto ro=std::uint16_t(BufferUsage::StorageReadOnly)|std::uint16_t(BufferUsage::CopyDestination);
    const auto rw=std::uint16_t(BufferUsage::Storage)|std::uint16_t(BufferUsage::CopySource);
    auto make=[&](std::uint64_t bytes,std::uint16_t usage,MemoryResidency residency,const void* data=nullptr){
        BufferDesc b{};b.sizeBytes=bytes;b.usage=usage;b.residency=residency;b.initialData=data;return dev.CreateBuffer(b);
    };
    const auto lbytes=lobes.size()*64,bytes=std::uint64_t(count)*96;
    auto sb=make(scene.size()*4,ro,MemoryResidency::DeviceLocal,scene.data());
    auto pb=make(params.size()*4,ro,MemoryResidency::DeviceLocal,params.data());
    auto qb=make(queries.size()*4,ro,MemoryResidency::DeviceLocal,queries.data());
    auto lb=make(lbytes,rw,MemoryResidency::DeviceLocal);
    auto ob=make(bytes,rw,MemoryResidency::DeviceLocal);
    auto read=make(bytes,std::uint16_t(BufferUsage::CopyDestination),MemoryResidency::Readback);
    if(!sb||!pb||!qb||!lb||!ob||!read){std::cerr<<dev.LastError();return false;}
    auto dispatch=[&](BufferHandle input,BufferHandle query,bool update,Words& out,double& ms){
        auto cmd=dev.BeginCommandList();if(!cmd)return false;
        bool ok=dev.TransitionBuffer(cmd,sb,BufferState::StorageRead)&&dev.BeginGpuTimestamp(cmd,GpuTimestampScope::Compute);
        if(update)ok=ok&&dev.TransitionBuffer(cmd,input,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,lb,BufferState::StorageReadWrite)&&
            dev.BindComputePipeline(cmd,bake)&&dev.BindStorageBuffer(cmd,0,sb,0,scene.size()*4)&&
            dev.BindStorageBuffer(cmd,1,input,0,params.size()*4)&&dev.BindStorageBuffer(cmd,2,lb,0,lbytes)&&
            dev.Dispatch(cmd,unsigned(lobes.size()),1,1);
        // Actual compute-write to compute-read handoff; no host read or wait.
        ok=ok&&dev.TransitionBuffer(cmd,lb,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,query,BufferState::StorageRead)&&
            dev.TransitionBuffer(cmd,ob,BufferState::StorageReadWrite)&&dev.BindComputePipeline(cmd,sample)&&
            dev.BindStorageBuffer(cmd,0,sb,0,scene.size()*4)&&dev.BindStorageBuffer(cmd,1,query,0,queries.size()*4)&&
            dev.BindStorageBuffer(cmd,2,lb,0,lbytes)&&dev.BindStorageBuffer(cmd,3,ob,0,bytes)&&
            dev.Dispatch(cmd,(count+63)/64,1,1)&&dev.EndGpuTimestamp(cmd,GpuTimestampScope::Compute)&&
            dev.TransitionBuffer(cmd,ob,BufferState::CopySource)&&dev.TransitionBuffer(cmd,read,BufferState::CopyDestination)&&
            dev.CopyBuffer(cmd,ob,0,read,0,bytes)&&dev.TransitionBuffer(cmd,read,BufferState::HostRead);
        dev.EndCommandList(cmd);if(!ok){std::cerr<<dev.LastError();return false;}
        auto fence=dev.Submit(cmd);if(!fence||!dev.WaitForValue(fence))return false;
        GpuTimestampResult times[32];ms=0;
        for(unsigned i=0,n=unsigned(dev.CollectGpuTimestamps(times,32));i<n;++i)
            if(times[i].submissionSerial==fence&&times[i].scope==GpuTimestampScope::Compute)ms=times[i].durationNanoseconds/1.e6;
        out.resize(count*24);return ms>0&&dev.ReadBuffer(read,0,out.data(),bytes);
    };
    Words out,replay;double ms=0,repeat=0;
    if(!dispatch(pb,qb,true,out,ms)||!dispatch(pb,qb,false,replay,repeat)||out!=replay)return false;
    GiProbeFieldV1 field;GiProbeBakeStatsV1 stats;
    if(!field.Bake(grid,triangles,lights,stats))return false;
    unsigned errors=0,blockedQueries=0,allBlocked=0;double maxErr=0;std::uint64_t nodes=0,tests=0;
    for(unsigned i=0;i<count;++i){
        GiProbeSampleV1 expected;const auto& q=receivers[i];const unsigned p=i*24;
        const bool in=field.Sample(q.query,expected);
        bool ok=out[p+3]==(in?0u:4u)&&out[p+11]==expected.accepted&&out[p+15]==expected.blocked;
        double cov=real(out[p+7]);ok=ok&&std::abs(cov-expected.coverage)<1e-5;
        const auto& v=expected.irradiance;GiVec3V1 diffuse{};
        for(unsigned j=0;j<3;++j)diffuse[j]=(v.reflected[j]+v.emissive[j])*q.baseColor[j]*(1-q.metallic)/std::numbers::pi;
        const GiVec3V1 channels[]={v.reflected,v.emissive,v.environment,diffuse};
        for(unsigned j=0;j<4;++j)for(unsigned c=0;c<3;++c){
            const double a=real(out[p+j*4+c]),b=channels[j][c],err=std::abs(a-b);maxErr=(std::max)(maxErr,err);
            ok=ok&&std::isfinite(a)&&a>=0&&err<=2e-4*(std::max)(1.0,b);
        }
        if(!ok){if(errors<8)std::cerr<<"receiver "<<i<<" status "<<out[p+3]<<" accepted "<<out[p+11]<<"/"<<expected.accepted<<" blocked "<<out[p+15]<<"/"<<expected.blocked<<" coverage "<<cov<<"/"<<expected.coverage<<"\n";++errors;}
        if(expected.blocked)++blockedQueries;if(in&&expected.blocked&&expected.coverage==0)++allBlocked;
        nodes+=out[p+16];tests+=out[p+17];
    }
    const unsigned p=2*plane*24;
    if(!empty){
        if(real(out[p])!=0||real(out[p+4])!=0||real(out[p+2])<=0||real(out[p+24])<=0||out[p+5*24+15]!=8||real(out[p+5*24+7])!=0)++errors;
        for(unsigned c=0;c<3;++c)if(real(out[p+2*24+12+c])!=0)++errors;
        if(!blockedQueries||!allBlocked)++errors;
        // Capture the actual GPU-computed diffuse receiver planes, not a
        // simulated or live scene render. Fixed display transfer for both.
        if(imagePath){
            std::ofstream image(imagePath,std::ios::binary);image<<"P6\n"<<2*side<<" "<<side<<"\n255\n";
            for(unsigned y=0;y<side;++y)for(unsigned mode=0;mode<2;++mode)for(unsigned x=0;x<side;++x){
                unsigned j=(mode*plane+y*side+x)*24+12;
                for(unsigned c=0;c<3;++c){
                    const float value=(std::max)(0.f,real(out[j+c]));
                    const unsigned char v=static_cast<unsigned char>(255*std::pow(value/(1+value),1/2.2f)+.5f);
                    image.write(reinterpret_cast<const char*>(&v),1);
                }
            }
            if(!image)++errors;
        }
        // Failed bake propagates status 8 for unoccluded in-grid receivers.
        params[1]=0;auto failedBake=make(params.size()*4,ro,MemoryResidency::DeviceLocal,params.data());
        Words failed;double unused=0;if(!failedBake||!dispatch(failedBake,qb,true,failed,unused))return false;
        if(failed[p+24+3]!=8||real(failed[p+24+12])!=0)++errors;
        dev.Destroy(failedBake);
        // Exact ray-budget failure must not publish a partial weighted sum.
        queries[1]=0;auto failedQuery=make(queries.size()*4,ro,MemoryResidency::DeviceLocal,queries.data());
        if(!failedQuery||!dispatch(pb,failedQuery,true,failed,unused))return false;
        if(failed[p+3]!=1||real(failed[p+7])!=0||real(failed[p+12])!=0)++errors;
        dev.Destroy(failedQuery);
    }
    for(auto b:{sb,pb,qb,lb,ob,read})dev.Destroy(b);
    std::cout<<"GI005A empty="<<empty<<" receivers="<<count<<" blocked_queries="<<blockedQueries<<" all_blocked="<<allBlocked
        <<" node_tests="<<nodes<<" triangle_tests="<<tests<<" max_rgb_error="<<maxErr<<" bake_plus_sample_ms="<<ms
        <<" cached_sample_ms="<<repeat<<" replay_exact=1 errors="<<errors<<"\n";
    return errors==0;
}
int main(int argc,char** argv){
    std::cout<<std::unitbuf;
    const bool vk=argc>1&&std::string(argv[1])=="vulkan";
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackGiReceiver");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    DeviceDesc dd{};dd.nativeWindow=hwnd;dd.surfaceWidth=64;dd.surfaceHeight=64;dd.vsync=false;dd.gpuHint="nvidia";
    std::string error;auto device=CreateDevice(vk?Api::Vulkan:Api::Direct3D,dd,error);
    if(!device||!device->SupportsCompute()||!device->SupportsGpuTimestamps()){std::cerr<<error;return 1;}
    std::cout<<"GI005A adapter "<<device->AdapterName()<<"\n";
    const ComputeStorageBindingDesc bakeBindings[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},{2,StorageBufferAccess::ReadWrite}};
    const ComputeStorageBindingDesc sampleBindings[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},{2,StorageBufferAccess::ReadOnly},{3,StorageBufferAccess::ReadWrite}};
    auto create=[&](const char* src,const ComputeStorageBindingDesc* b,unsigned n){
        auto sh=device->CreateShader(ShaderStage::Compute,src,std::strlen(src),"main",vk?"comp":"cs_5_0");
        auto p=sh?device->CreateComputePipeline({sh,b,n}):ComputePipelineHandle{};
        if(sh)device->Destroy(sh);return p;
    };
    auto bake=create(vk?shaders::kGiTransportComputeGlsl:shaders::kGiTransportComputeHlsl,bakeBindings,3);
    auto sample=create(vk?shaders::kGiReceiverComputeGlsl:shaders::kGiReceiverComputeHlsl,sampleBindings,4);
    if(!bake||!sample){std::cerr<<device->LastError();return 1;}
    bool ok=run(*device,bake,sample,true,nullptr)&&run(*device,bake,sample,false,argc>2?argv[2]:nullptr);
    device->Destroy(bake);device->Destroy(sample);return ok?0:1;
}
