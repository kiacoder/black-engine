// Trusted manifest-exported regional GI diagnostic, not an arbitrary file loader.
#include "shaders/black_horizon_gi_transport_sources.h"
#include "shaders/black_horizon_gi_visibility_sources.h"
#include "shaders/black_horizon_gi_hybrid_sources.h"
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
static bool run(IDevice& dev,ComputePipelineHandle bake,ComputePipelineHandle cache,ComputePipelineHandle sample,const char* path,const char* output,unsigned res,unsigned filter){
    std::ifstream file(path,std::ios::binary);std::uint32_t h[4]{};
    if(!file.read(reinterpret_cast<char*>(h),sizeof(h))||h[0]!=0x47495331u||h[1]<4||h[1]>20000000||h[2]<8||h[2]>9000000||h[3]!=16+4096*12)return false;
    Words scene(h[1]),params(h[2]),queries(h[3]);
    for(auto* v:{&scene,&params,&queries})if(!file.read(reinterpret_cast<char*>(v->data()),v->size()*4))return false;
    if(file.peek()!=EOF||scene[3]!=1||scene[2]!=4ull+scene[0]*12ull||scene.size()!=scene[2]+scene[1]*12ull||
       params[0]!=108||params[3]!=64||params[4]>64||params[5]!=scene[1]||
       params[6]!=8ull+scene[1]*8ull||params[7]!=params[6]+params[4]*8ull||params.size()!=params[7]+params[0]*12ull||
       queries[0]!=4096||queries[3]!=18||!params[1]||params[1]>8192||!params[2]||params[2]>8192||
       !queries[1]||queries[1]>65536||!queries[2]||queries[2]>65536)return false;
    for(unsigned i=0;i<scene[0];++i){
        const unsigned p=4+i*12,c=scene[p+7],escape=scene[p+8];
        if(escape<=i||escape>scene[0]||c>4||(!c&&i+1>=escape)||scene[p+3]+std::uint64_t(c)>scene[1])return false;
    }
    for(unsigned i=0;i<scene[1];++i)if(scene[scene[2]+i*12+3]>=scene[1])return false;
    const unsigned count=queries[0];
    if((res!=16&&res!=32&&res!=64)||filter>3)return false;
    queries.insert(queries.end(),{res,std::bit_cast<unsigned>(12.f),std::bit_cast<unsigned>(filter==0?.02f:filter==1?.10f:filter==2?.30f:.60f),filter});
    const unsigned depthCount=queries[3]*6*res*res;
    const std::uint64_t depthBytes=depthCount*4ull;
    const auto ro=std::uint16_t(BufferUsage::StorageReadOnly)|std::uint16_t(BufferUsage::CopyDestination);
    const auto rw=std::uint16_t(BufferUsage::Storage)|std::uint16_t(BufferUsage::CopySource);
    auto make=[&](std::uint64_t bytes,std::uint16_t usage,MemoryResidency residency,const void* data=nullptr){
        BufferDesc b{};b.sizeBytes=bytes;b.usage=usage;b.residency=residency;b.initialData=data;return dev.CreateBuffer(b);
    };
    const std::uint64_t lbytes=params[0]*64ull,bytes=count*96ull;
    auto sb=make(scene.size()*4,ro,MemoryResidency::DeviceLocal,scene.data());
    auto pb=make(params.size()*4,ro,MemoryResidency::DeviceLocal,params.data());
    auto qb=make(queries.size()*4,ro,MemoryResidency::DeviceLocal,queries.data());
    auto lb=make(lbytes,rw,MemoryResidency::DeviceLocal);
    auto db=make(depthBytes,rw,MemoryResidency::DeviceLocal);
    auto ob=make(bytes,rw,MemoryResidency::DeviceLocal);
    auto read=make(bytes,std::uint16_t(BufferUsage::CopyDestination),MemoryResidency::Readback);
    auto lr=make(lbytes,std::uint16_t(BufferUsage::CopyDestination),MemoryResidency::Readback);
    if(!sb||!pb||!qb||!lb||!db||!ob||!read||!lr){std::cerr<<dev.LastError();return false;}
    auto dispatch=[&](bool update,Words& out,double& ms){
        auto cmd=dev.BeginCommandList();if(!cmd)return false;
        bool ok=dev.TransitionBuffer(cmd,sb,BufferState::StorageRead)&&dev.BeginGpuTimestamp(cmd,GpuTimestampScope::Compute);
        if(update)ok=ok&&dev.TransitionBuffer(cmd,pb,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,lb,BufferState::StorageReadWrite)&&
            dev.BindComputePipeline(cmd,bake)&&dev.BindStorageBuffer(cmd,0,sb,0,scene.size()*4)&&
            dev.BindStorageBuffer(cmd,1,pb,0,params.size()*4)&&dev.BindStorageBuffer(cmd,2,lb,0,lbytes)&&dev.Dispatch(cmd,params[0],1,1);
        if(update)ok=ok&&dev.TransitionBuffer(cmd,qb,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,db,BufferState::StorageReadWrite)&&
            dev.BindComputePipeline(cmd,cache)&&dev.BindStorageBuffer(cmd,0,sb,0,scene.size()*4)&&
            dev.BindStorageBuffer(cmd,1,qb,0,queries.size()*4)&&dev.BindStorageBuffer(cmd,2,db,0,depthBytes)&&dev.Dispatch(cmd,(depthCount+63)/64,1,1);
        ok=ok&&dev.TransitionBuffer(cmd,db,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,lb,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,qb,BufferState::StorageRead)&&
            dev.TransitionBuffer(cmd,ob,BufferState::StorageReadWrite)&&dev.BindComputePipeline(cmd,sample)&&
            dev.BindStorageBuffer(cmd,0,sb,0,scene.size()*4)&&dev.BindStorageBuffer(cmd,1,qb,0,queries.size()*4)&&
            dev.BindStorageBuffer(cmd,2,lb,0,lbytes)&&dev.BindStorageBuffer(cmd,3,ob,0,bytes)&&dev.BindStorageBuffer(cmd,4,db,0,depthBytes)&&
            dev.Dispatch(cmd,(count+63)/64,1,1)&&dev.EndGpuTimestamp(cmd,GpuTimestampScope::Compute)&&
            dev.TransitionBuffer(cmd,ob,BufferState::CopySource)&&dev.TransitionBuffer(cmd,read,BufferState::CopyDestination)&&
            dev.CopyBuffer(cmd,ob,0,read,0,bytes)&&dev.TransitionBuffer(cmd,read,BufferState::HostRead);
        if(update)ok=ok&&dev.TransitionBuffer(cmd,lb,BufferState::CopySource)&&dev.TransitionBuffer(cmd,lr,BufferState::CopyDestination)&&
            dev.CopyBuffer(cmd,lb,0,lr,0,lbytes)&&dev.TransitionBuffer(cmd,lr,BufferState::HostRead);
        dev.EndCommandList(cmd);if(!ok){std::cerr<<dev.LastError();return false;}
        auto fence=dev.Submit(cmd);if(!fence||!dev.WaitForValue(fence))return false;
        GpuTimestampResult times[32];ms=0;
        for(unsigned i=0,n=unsigned(dev.CollectGpuTimestamps(times,32));i<n;++i)
            if(times[i].submissionSerial==fence&&times[i].scope==GpuTimestampScope::Compute)ms=times[i].durationNanoseconds/1.e6;
        out.resize(count*24);return ms>0&&dev.ReadBuffer(read,0,out.data(),bytes);
    };
    Words out,replay,probes(params[0]*16);double ms=0,repeat=0;
    if(!dispatch(true,out,ms)||!dev.ReadBuffer(lr,0,probes.data(),lbytes)||!dispatch(false,replay,repeat)||out!=replay)return false;
    unsigned invalid=0,badProbes=0,lit=0,dark=0;std::uint64_t nodes=0,triangles=0,fallback=0,fast=0;
    double peak=0,mean=0;
    for(unsigned i=0;i<params[0];++i)if(probes[i*16+3])++badProbes;
    for(unsigned i=0;i<count;++i){
        const auto p=i*24;
        if(out[p+3])++invalid;
        const float coverage=real(out[p+7]);
        if(!std::isfinite(coverage)||coverage<0||coverage>1.00001f)return false;
        if(coverage==0)++dark;
        bool energy=false;
        for(unsigned c=0;c<3;++c){
            const float v=real(out[p+12+c]);if(!std::isfinite(v)||v<0)return false;
            peak=(std::max)(peak,double(v));mean+=v;energy|=v>0;
        }
        if(energy)++lit;
        nodes+=out[p+16];triangles+=out[p+17];fallback+=out[p+18];fast+=out[p+19];
    }
    std::ofstream raw(std::string(output)+".bin",std::ios::binary);
    raw.write(reinterpret_cast<const char*>(out.data()),bytes);
    std::ofstream image(std::string(output)+".ppm",std::ios::binary);image<<"P6\n64 64\n255\n";
    for(unsigned i=0;i<count;++i)for(unsigned c=0;c<3;++c){
        const float v=real(out[i*24+12+c]);const auto b=static_cast<unsigned char>(255*std::pow(v/(1+v),1/2.2f)+.5f);
        image.write(reinterpret_cast<const char*>(&b),1);
    }
    std::cout<<"GI_HYBRID resolution="<<res<<" filter="<<filter<<" depth_bytes="<<depthBytes<<" triangles="<<scene[1]<<" nodes="<<scene[0]<<" lobes="<<params[0]<<" lights="<<params[4]
        <<" invalid_lobes="<<badProbes<<" invalid_receivers="<<invalid<<" lit="<<lit<<" zero_coverage="<<dark
        <<" fallback="<<fallback<<" fast="<<fast<<" receiver_node_tests="<<nodes<<" receiver_triangle_tests="<<triangles<<" peak="<<peak<<" mean="<<mean/(count*3)
        <<" bake_plus_sample_ms="<<ms<<" cached_sample_ms="<<repeat<<" replay_exact=1\n";
    for(auto b:{sb,pb,qb,lb,db,ob,read,lr})dev.Destroy(b);
    return raw&&image&&!invalid&&!badProbes&&lit>0;
}
int main(int argc,char** argv){
    if(argc!=6)return 2;std::cout<<std::unitbuf;
    const bool vk=std::string(argv[1])=="vulkan";
    if(!vk&&std::string(argv[1])!="d3d12")return 2;
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackGiScene");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    DeviceDesc dd{};dd.nativeWindow=hwnd;dd.surfaceWidth=64;dd.surfaceHeight=64;dd.vsync=false;dd.gpuHint="nvidia";
    std::string error;auto device=CreateDevice(vk?Api::Vulkan:Api::Direct3D,dd,error);
    if(!device||!device->SupportsCompute()||!device->SupportsGpuTimestamps()){std::cerr<<error;return 1;}
    std::cout<<"GI scene adapter "<<device->AdapterName()<<"\n";
    const ComputeStorageBindingDesc b[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},{2,StorageBufferAccess::ReadWrite}};
    const ComputeStorageBindingDesc s[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},{2,StorageBufferAccess::ReadOnly},{3,StorageBufferAccess::ReadWrite},{4,StorageBufferAccess::ReadOnly}};
    auto create=[&](const char* src,const ComputeStorageBindingDesc* bindings,unsigned n){
        auto sh=device->CreateShader(ShaderStage::Compute,src,std::strlen(src),"main",vk?"comp":"cs_5_0");
        auto p=sh?device->CreateComputePipeline({sh,bindings,n}):ComputePipelineHandle{};
        if(sh)device->Destroy(sh);return p;
    };
    auto bake=create(vk?shaders::kGiTransportComputeGlsl:shaders::kGiTransportComputeHlsl,b,3);
    auto cache=create(vk?shaders::kGiVisibilityBakeComputeGlsl:shaders::kGiVisibilityBakeComputeHlsl,b,3);
    auto sample=create(vk?shaders::kGiHybridComputeGlsl:shaders::kGiHybridComputeHlsl,s,5);
    if(!bake||!cache||!sample){std::cerr<<device->LastError();return 1;}
    bool ok=run(*device,bake,cache,sample,argv[2],argv[3],unsigned(std::stoi(argv[4])),unsigned(std::stoi(argv[5])));device->Destroy(bake);device->Destroy(cache);device->Destroy(sample);return ok?0:1;
}
