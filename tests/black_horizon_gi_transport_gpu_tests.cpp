#include "black_horizon_gi_reference.h"
#include "shaders/black_horizon_gi_transport_sources.h"
#include "shaders/black_horizon_gi_two_bounce_sources.h"
#include "rhi/rhi_device.h"
#include "rhi_test_common.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <iostream>
#include <vector>
using namespace black::horizon;
using namespace black::rhi;
using Words=std::vector<std::uint32_t>;
static float real(unsigned v){return std::bit_cast<float>(v);}
static bool run(IDevice& dev,ComputePipelineHandle pipeline,bool empty){
    std::vector<GiTriangleV1> triangles;
    auto quad=[&](GiVec3V1 a,GiVec3V1 b,GiVec3V1 c,GiVec3V1 d,GiVec3V1 albedo,GiVec3V1 emission){
        triangles.push_back({a,b,c,albedo,emission});triangles.push_back({a,c,d,albedo,emission});
    };
    if(!empty){
        quad({0,-100,-100},{0,100,-100},{0,100,100},{0,-100,100},{},{});
        quad({-50,2,-50},{0,2,-50},{0,2,50},{-50,2,50},{.8,.05,.02},{.2,0,0});
        quad({0,2,-50},{50,2,-50},{50,2,50},{0,2,50},{.02,.1,.6},{0,0,.1});
        // Opaque blocker between the right ceiling and its point light.
        quad({.65,1.4,-.35},{1.35,1.4,-.35},{1.35,1.4,.35},{.65,1.4,.35},{},{});
    }
    std::vector<GiPointLightV1> lights{{{-1,1,0},{10,10,10}},{{1,1,0},{10,10,10}}};
    if(empty)lights.clear();else {lights[0].radius=2.5;lights[1].radius=1.8;}
    constexpr GiVec3V1 axes[]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    GiGpuTransportDescV1 desc;desc.samples=512;
    std::vector<GiReferenceDescV1> queries;
    for(unsigned z=0;z<2;++z)for(unsigned y=0;y<2;++y)for(unsigned x=0;x<2;++x)for(auto n:axes){
        GiReferenceDescV1 q;q.position={-1.+2*x,.25+.5*y,-1.+2*z};q.normal=n;q.environmentRadiance={.1,.2,.3};
        q.samples=desc.samples;q.rayBias=.0001;q.maxDistance=100;
        queries.push_back(q);
    }
    GiBvhV1 bvh;if(!bvh.Build(triangles))return false;
    Words scene,params;
    if(!bvh.PackGpuTraceV1(scene)||!PackGiGpuTransportV1(bvh,lights,queries,desc,params))return false;
    auto old=params;auto bad=desc;bad.samples=0;
    if(PackGiGpuTransportV1(bvh,lights,queries,bad,params)||params!=old)return false;
    const auto ro=std::uint16_t(BufferUsage::StorageReadOnly)|std::uint16_t(BufferUsage::CopyDestination);
    const auto rw=std::uint16_t(BufferUsage::Storage)|std::uint16_t(BufferUsage::CopySource);
    auto make=[&](std::uint64_t bytes,std::uint16_t usage,MemoryResidency residency,const void* data=nullptr){
        BufferDesc b{};b.sizeBytes=bytes;b.usage=usage;b.residency=residency;b.initialData=data;return dev.CreateBuffer(b);
    };
    const auto bytes=queries.size()*64;
    auto sb=make(scene.size()*4,ro,MemoryResidency::DeviceLocal,scene.data());
    auto pb=make(params.size()*4,ro,MemoryResidency::DeviceLocal,params.data());
    auto ob=make(bytes,rw,MemoryResidency::DeviceLocal);
    auto read=make(bytes,std::uint16_t(BufferUsage::CopyDestination),MemoryResidency::Readback);
    if(!sb||!pb||!ob||!read){std::cerr<<dev.LastError();return false;}
    auto dispatch=[&](BufferHandle input,Words& out,double& ms){
        auto cmd=dev.BeginCommandList();if(!cmd)return false;
        bool ok=dev.TransitionBuffer(cmd,sb,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,input,BufferState::StorageRead)&&
            dev.TransitionBuffer(cmd,ob,BufferState::StorageReadWrite)&&dev.BindComputePipeline(cmd,pipeline)&&
            dev.BindStorageBuffer(cmd,0,sb,0,scene.size()*4)&&dev.BindStorageBuffer(cmd,1,input,0,params.size()*4)&&
            dev.BindStorageBuffer(cmd,2,ob,0,bytes)&&dev.BeginGpuTimestamp(cmd,GpuTimestampScope::Compute)&&
            dev.Dispatch(cmd,unsigned(queries.size()),1,1)&&dev.EndGpuTimestamp(cmd,GpuTimestampScope::Compute)&&
            dev.TransitionBuffer(cmd,ob,BufferState::CopySource)&&dev.TransitionBuffer(cmd,read,BufferState::CopyDestination)&&
            dev.CopyBuffer(cmd,ob,0,read,0,bytes)&&dev.TransitionBuffer(cmd,read,BufferState::HostRead);
        dev.EndCommandList(cmd);if(!ok){std::cerr<<dev.LastError();return false;}
        auto fence=dev.Submit(cmd);if(!fence||!dev.WaitForValue(fence))return false;
        GpuTimestampResult times[32];ms=0;
        for(unsigned i=0,n=unsigned(dev.CollectGpuTimestamps(times,32));i<n;++i)if(times[i].submissionSerial==fence&&times[i].scope==GpuTimestampScope::Compute)ms=times[i].durationNanoseconds/1.e6;
        out.resize(queries.size()*16);return ms>0&&dev.ReadBuffer(read,0,out.data(),bytes);
    };
    Words out,replay;double ms=0,repeat=0;
    if(!dispatch(pb,out,ms)||!dispatch(pb,replay,repeat)||out!=replay)return false;
    unsigned errors=0;std::uint64_t hits=0,visible=0,blocked=0,nodes=0,tests=0;double maxErr=0;
    for(unsigned i=0;i<queries.size();++i){
        GiReferenceResultV1 expected;
        if(!EvaluateGiReferenceWithBvhV1(queries[i],bvh,lights,expected))return false;
        const unsigned p=i*16;
        const GiVec3V1 channels[]={expected.reflectedIrradiance,expected.emissiveIrradiance,expected.environmentIrradiance};
        bool ok=out[p+3]==0&&out[p+7]==expected.primaryHits&&out[p+11]==expected.visibleLightSamples&&out[p+12]==expected.blockedLightSamples;
        for(unsigned j=0;j<3;++j)for(unsigned c=0;c<3;++c){
            const double a=real(out[p+j*4+c]),b=channels[j][c],err=std::abs(a-b);maxErr=(std::max)(maxErr,err);
            ok=ok&&std::isfinite(a)&&a>=0&&err<=2e-4*(std::max)(1.0,b);
        }
        if(!ok){if(errors<8)std::cerr<<"lobe "<<i<<" status "<<out[p+3]<<" hits "<<out[p+7]<<"/"<<expected.primaryHits<<" visible "<<out[p+11]<<"/"<<expected.visibleLightSamples<<" blocked "<<out[p+12]<<"/"<<expected.blockedLightSamples<<"\n";++errors;}
        hits+=out[p+7];visible+=out[p+11];blocked+=out[p+12];nodes+=out[p+13];tests+=out[p+14];
    }
    if(!empty){
        if(!hits||!visible||!blocked)++errors;
        // Deliberately exhaust the per-sample node budget: no partial
        // irradiance may be published from a failed workgroup.
        params[1]=0;auto limited=make(params.size()*4,ro,MemoryResidency::DeviceLocal,params.data());
        Words failed;double unused=0;if(!limited||!dispatch(limited,failed,unused))return false;
        for(unsigned i=0;i<queries.size();++i){
            auto p=i*16;if(failed[p+3]!=1)++errors;
            for(unsigned j=0;j<3;++j)for(unsigned c=0;c<3;++c)if(real(failed[p+j*4+c])!=0)++errors;
        }
        dev.Destroy(limited);
    }
    for(auto b:{sb,pb,ob,read})dev.Destroy(b);
    std::cout<<"GI004 transport empty="<<empty<<" lobes="<<queries.size()<<" primary_samples="<<queries.size()*desc.samples
        <<" hits="<<hits<<" visible="<<visible<<" blocked="<<blocked<<" nodes="<<nodes<<" triangles="<<tests
        <<" max_rgb_error="<<maxErr<<" gpu_ms="<<ms<<" replay_ms="<<repeat<<" replay_exact=1 errors="<<errors<<"\n";
    return errors==0;
}
static bool runTwo(IDevice& dev,ComputePipelineHandle pipeline,unsigned mode){
    // Wide parallel surfaces give an analytic second-order emissive result.
    // Open, black and lit variations also check environment and direct transport.
    const double R=100;
    const GiVec3V1 a{-R,1,-R},b{R,1,-R},c{R,1,R},e{-R,1,R};
    const GiVec3V1 f{-R,-1,-R},g{R,-1,-R},h{R,-1,R},j{-R,-1,R};
    const GiVec3V1 color=mode==2?GiVec3V1{}:GiVec3V1{.5,.25,.125};
    std::vector<GiTriangleV1> tris{{a,b,c,color,{}},{a,c,e,color,{}}};
    if(mode!=1){tris.push_back({f,h,g,{.5,.25,.125},{1,1,1}});tris.push_back({f,j,h,{.5,.25,.125},{1,1,1}});}
    std::vector<GiPointLightV1> lights;
    if(mode==3)lights.push_back({{0,.4,0},{8,6,4},4});
    GiBvhV1 bvh;Words scene,params;
    GiGpuTransportDescV1 td;td.samples=512;
    GiReferenceDescV1 q;q.position={.123,0,-.217};q.samples=td.samples;q.rayBias=.0001;q.maxDistance=10000;q.environmentRadiance={.1,.2,.3};
    if(!bvh.Build(tris)||!bvh.PackGpuTraceV1(scene)||!PackGiGpuTransportV1(bvh,lights,std::span(&q,1),td,params))return false;
    Words energy;
    for(const auto& l:lights){
        for(double x:l.position)energy.push_back(std::bit_cast<unsigned>(float(x)));
        energy.push_back(std::bit_cast<unsigned>(float(l.radius)));
        for(double x:l.intensity)energy.push_back(std::bit_cast<unsigned>(float(x)));
    }
    if(energy.empty())energy.resize(7);
    const unsigned range[]={0,1,0,0};
    const auto ro=std::uint16_t(BufferUsage::StorageReadOnly)|std::uint16_t(BufferUsage::CopyDestination);
    auto make=[&](std::uint64_t size,std::uint16_t usage,const void* initial=nullptr,MemoryResidency residency=MemoryResidency::DeviceLocal){
        BufferDesc d{};d.sizeBytes=size;d.usage=usage;d.initialData=initial;d.residency=residency;return dev.CreateBuffer(d);
    };
    auto sb=make(scene.size()*4ull,ro,scene.data()),pb=make(params.size()*4ull,ro,params.data()),eb=make(energy.size()*4ull,ro,energy.data()),cb=make(sizeof(range),ro,range);
    auto ob=make(64,std::uint16_t(BufferUsage::Storage)|std::uint16_t(BufferUsage::CopySource));
    auto rb=make(64,std::uint16_t(BufferUsage::CopyDestination),nullptr,MemoryResidency::Readback);
    if(!sb||!pb||!eb||!cb||!ob||!rb)return false;
    auto dispatch=[&](BufferHandle input,Words& out){
        auto cmd=dev.BeginCommandList();if(!cmd)return false;
        bool ok=dev.TransitionBuffer(cmd,sb,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,input,BufferState::StorageRead)&&
            dev.TransitionBuffer(cmd,cb,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,eb,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,ob,BufferState::StorageReadWrite)&&
            dev.BindComputePipeline(cmd,pipeline)&&dev.BindStorageBuffer(cmd,0,sb,0,scene.size()*4ull)&&dev.BindStorageBuffer(cmd,1,input,0,params.size()*4ull)&&
            dev.BindStorageBuffer(cmd,2,ob,0,64)&&dev.BindStorageBuffer(cmd,3,cb,0,sizeof(range))&&dev.BindStorageBuffer(cmd,4,eb,0,energy.size()*4ull)&&
            dev.Dispatch(cmd,1,1,1)&&dev.TransitionBuffer(cmd,ob,BufferState::CopySource)&&dev.TransitionBuffer(cmd,rb,BufferState::CopyDestination)&&
            dev.CopyBuffer(cmd,ob,0,rb,0,64)&&dev.TransitionBuffer(cmd,rb,BufferState::HostRead);
        dev.EndCommandList(cmd);if(!ok)return false;
        const auto fence=dev.Submit(cmd);out.resize(16);
        return fence&&dev.WaitForValue(fence)&&dev.ReadBuffer(rb,0,out.data(),64);
    };
    Words out,replay,failed;
    q.diffuseBounces=2;GiReferenceResultV1 cpu;
    if(!EvaluateGiReferenceWithBvhV1(q,bvh,lights,cpu)||!dispatch(pb,out)||!dispatch(pb,replay)||out!=replay)return false;
    bool ok=out[3]==0&&out[7]==cpu.primaryHits&&out[11]==cpu.visibleLightSamples&&out[12]==cpu.blockedLightSamples;
    double maxError=0;
    for(unsigned c=0;c<3;++c){
        const double actual=double(real(out[c]))+real(out[c+4])+real(out[c+8]);
        const double expected=cpu.reflectedIrradiance[c]+cpu.emissiveIrradiance[c]+cpu.environmentIrradiance[c]+cpu.additionalIrradiance[0][c];
        const double err=std::abs(actual-expected);maxError=(std::max)(maxError,err);
        ok=ok&&std::isfinite(actual)&&actual>=0&&err<=2e-4*(std::max)(1.,expected);
    }
    params[1]=0;auto limited=make(params.size()*4ull,ro,params.data());
    if(!limited||!dispatch(limited,failed))return false;
    ok=ok&&failed[3]!=0;
    for(unsigned i:{0u,1u,2u,4u,5u,6u,8u,9u,10u})ok=ok&&failed[i]==0;
    for(auto buf:{sb,pb,eb,cb,ob,rb,limited})dev.Destroy(buf);
    if(!ok)std::cerr<<"two-bounce hits="<<out[7]<<"/"<<cpu.primaryHits<<" visible="<<out[11]<<"/"<<cpu.visibleLightSamples<<" blocked="<<out[12]<<"/"<<cpu.blockedLightSamples<<" RGB "<<real(out[0])+real(out[4])+real(out[8])<<"/"<<cpu.reflectedIrradiance[0]+cpu.emissiveIrradiance[0]+cpu.environmentIrradiance[0]+cpu.additionalIrradiance[0][0]<<std::endl;
    std::cout<<"GI two-bounce mode="<<mode<<" max_rgb_error="<<maxError<<" replay_exact=1 status="<<out[3]<<" passed="<<ok<<std::endl;
    return ok;
}
int main(int argc,char** argv){
    std::cout<<std::unitbuf;
    const bool vk=argc>1&&std::string(argv[1])=="vulkan";
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackGiTransport");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    DeviceDesc dd{};dd.nativeWindow=hwnd;dd.surfaceWidth=64;dd.surfaceHeight=64;dd.vsync=false;dd.gpuHint="nvidia";
    std::string error;auto device=CreateDevice(vk?Api::Vulkan:Api::Direct3D,dd,error);
    if(!device||!device->SupportsCompute()||!device->SupportsGpuTimestamps()){std::cerr<<error;return 1;}
    std::cout<<"GI004 transport adapter "<<device->AdapterName()<<"\n";
    const char* src=vk?shaders::kGiTransportComputeGlsl:shaders::kGiTransportComputeHlsl;
    auto sh=device->CreateShader(ShaderStage::Compute,src,std::strlen(src),"main",vk?"comp":"cs_5_0");
    const ComputeStorageBindingDesc bindings[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},{2,StorageBufferAccess::ReadWrite}};
    auto p=device->CreateComputePipeline({sh,bindings,3});
    if(!sh||!p){std::cerr<<device->LastError();return 1;}
    bool ok=run(*device,p,true)&&run(*device,p,false);device->Destroy(p);device->Destroy(sh);
    if(!ok)return 1;
    src=vk?shaders::kGiTwoBounceTransportGlsl:shaders::kGiTwoBounceTransportHlsl;
    sh=device->CreateShader(ShaderStage::Compute,src,std::strlen(src),"main",vk?"comp":"cs_5_0");
    const ComputeStorageBindingDesc two[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},{2,StorageBufferAccess::ReadWrite},{3,StorageBufferAccess::ReadOnly},{4,StorageBufferAccess::ReadOnly}};
    p=device->CreateComputePipeline({sh,two,5});
    if(!sh||!p){std::cerr<<device->LastError();return 1;}
    for(unsigned mode=0;mode<4;++mode)ok=runTwo(*device,p,mode)&&ok;
    device->Destroy(p);device->Destroy(sh);return ok?0:1;
}
