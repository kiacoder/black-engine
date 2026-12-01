#include "black_horizon_clustered_lighting.h"
#include "shaders/black_horizon_clustered_lighting_sources.h"
#include "rhi/rhi_device.h"
#include "rhi_test_common.h"
#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iostream>
#include <random>
#include <vector>
using namespace black::horizon;
using namespace black::rhi;
using Clock=std::chrono::steady_clock;
using Words=std::vector<std::uint32_t>;
namespace {
std::uint32_t bits(float x){return std::bit_cast<std::uint32_t>(x);}
float real(std::uint32_t x){return std::bit_cast<float>(x);}
void put(Words& w,const Float3& v){for(float x:v)w.push_back(bits(x));}
struct Probe {Float3 p,n,v;Surface s;std::uint32_t c;};
bool run(IDevice& d,ComputePipelineHandle pipeline,ComputePipelineHandle assign,ComputePipelineHandle axisEval,bool dense,unsigned count,unsigned variant=0){
    LightClusterDescV1 desc;desc.nearZ=.5f;desc.farZ=dense?40:100;
    if(variant==2){desc.tilesX=8;desc.tilesY=4;desc.slices=8;}
    std::mt19937 rng(dense?12345:56789);
    auto rnd=[&](float a,float b){return std::uniform_real_distribution<float>(a,b)(rng);};
    const unsigned lightCount=variant?1025:dense?1024:2048;
    std::vector<LocalLightV1> lights;
    for(unsigned i=0;i<lightCount;++i){
        LocalLightV1 l;
        l.position={rnd(dense?-15.f:-85.f,dense?15.f:85.f),rnd(dense?-8.f:-50.f,dense?8.f:50.f),rnd(-2,desc.farZ+5)};
        l.radius=rnd(dense?2.f:.25f,dense?9.f:7.f);
        l.color={rnd(.1f,1),rnd(.1f,1),rnd(.1f,1)};l.intensityCandela=rnd(.2f,10);
        l.spot=i%3==0;l.direction={rnd(-1,1),rnd(-1,1),rnd(-1,1)};
        if(!Validate(l))return false;
        lights.push_back(l);
    }
    // Explicit zero-energy and narrow cone cases.
    lights[0].intensityCandela=0;lights[1].color={};
    lights[2].spot=true;lights[2].innerCos=.99f;lights[2].outerCos=.98f;
    if(variant==1)for(unsigned i=0;i<lights.size();++i){
        lights[i].position[0]-=6.f;lights[i].position[2]+=(i%16==0?.75f:0.f);
    }
    if(variant==2)for(auto& l:lights){l.position={0,0,0};l.radius=1000.f;l.spot=false;}
    LightClusterGridV1 grid;
    auto start=Clock::now();
    if(!BuildLightClusterGridV1(desc,lights,grid))return false;
    double buildMs=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    Words packedLights,packedSamples;
    for(auto& l:lights){
        put(packedLights,l.position);packedLights.push_back(bits(l.radius));
        put(packedLights,l.color);packedLights.push_back(bits(l.intensityCandela));
        auto dir=l.direction;
        double len=std::sqrt(double(dir[0])*dir[0]+double(dir[1])*dir[1]+double(dir[2])*dir[2]);
        for(auto& x:dir)x=float(x/len);
        put(packedLights,dir);packedLights.push_back(bits(l.outerCos));
        packedLights.push_back(l.spot?1:0);packedLights.push_back(bits(l.innerCos));
        packedLights.push_back(0);packedLights.push_back(0);
    }
    std::vector<Probe> probes;probes.reserve(count);
    std::uint64_t candidateCount=0;
    unsigned fallbackCount=0;
    for(unsigned i=0;i<count;++i){
        // Raster-like coherent rows across a depth-varying view-space surface.
        const unsigned x=i%256,y=i/256;
        const float z=dense?4.f+30.f*(y%256)/255.f:std::exp(std::log(.5f)+std::log(200.f)*(y%256)/255.f);
        Probe p{{(2.f*(x+.5f)/256.f-1)*desc.tanHalfX*z,
                (2.f*((y%256)+.5f)/256.f-1)*desc.tanHalfY*z,z},
                {rnd(-.2f,.2f),rnd(-.2f,.2f),1},{0,0,1},
                {{rnd(.15f,.9f),rnd(.15f,.9f),rnd(.15f,.9f)},rnd(0,1),rnd(.25f,.95f)},UINT32_MAX};
        // Boundary and outside-domain probes exercise brute-force fallback.
        if(i<8){p.p={0,0,i<4?desc.nearZ:desc.farZ};p.p[0]=(i%2?1.f:-1.f)*p.p[2];}
        if(i==8)p.p={0,0,.25f};
        if(i==9)p.p={0,0,desc.farZ+1};
        if(i>=10&&i<100){
            const double edge=grid.zEdges[(i-10)%grid.zEdges.size()];
            p.p={0,0,float(edge)};
            if(i%3==1)p.p[2]=std::nextafter(p.p[2],0.f);
            if(i%3==2)p.p[2]=std::nextafter(p.p[2],1000.f);
            p.p[0]=float(grid.xEdges[i%grid.xEdges.size()]*p.p[2]);
        }
        if(variant==2)p.n={0,0,-1},p.v={0,0,-1};
        if(FindLightClusterV1(grid,p.p,p.c))candidateCount+=ClusterLightsV1(grid,p.c).size();
        else{candidateCount+=lightCount;++fallbackCount;}
        put(packedSamples,p.p);packedSamples.push_back(p.c);
        put(packedSamples,p.n);packedSamples.push_back(bits(p.s.roughness));
        put(packedSamples,p.v);packedSamples.push_back(bits(p.s.metallic));
        put(packedSamples,p.s.baseColor);packedSamples.push_back(0);
        probes.push_back(p);
    }
    Words meta{count,lightCount,0,static_cast<unsigned>(grid.offsets.size()-1)};
    meta.insert(meta.end(),grid.offsets.begin(),grid.offsets.end());
    meta.insert(meta.end(),grid.indices.begin(),grid.indices.end());
    auto make=[&](std::uint64_t bytes,std::uint16_t usage,MemoryResidency residency,const void* data=nullptr){
        BufferDesc b{};b.sizeBytes=bytes;b.usage=usage;b.residency=residency;b.initialData=data;
        return d.CreateBuffer(b);
    };
    const auto ro=static_cast<std::uint16_t>(BufferUsage::StorageReadOnly)|static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    const auto rw=static_cast<std::uint16_t>(BufferUsage::Storage)|static_cast<std::uint16_t>(BufferUsage::CopySource);
    const auto bytes=std::uint64_t(count)*16;
    auto lb=make(packedLights.size()*4,ro,MemoryResidency::DeviceLocal,packedLights.data());
    auto pb=make(packedSamples.size()*4,ro,MemoryResidency::DeviceLocal,packedSamples.data());
    auto mb0=make(meta.size()*4,ro,MemoryResidency::DeviceLocal,meta.data());
    meta[2]=1;
    auto mb1=make(meta.size()*4,ro,MemoryResidency::DeviceLocal,meta.data());
    const unsigned nx=desc.tilesX,ny=desc.tilesY,nz=desc.slices,words=(lightCount+31)/32;
    const unsigned maskBase=8+nx+ny+nz+3,maskCount=(nx+ny+nz)*words;
    Words axisMeta;std::uint32_t totalWords=0;
    const auto layoutStart=Clock::now();
    if(!BuildLightAxisLayoutV1(desc,lightCount,count,axisMeta,totalWords)||
        axisMeta.size()!=maskBase||totalWords!=maskBase+maskCount)return false;
    const double layoutMs=std::chrono::duration<double,std::milli>(Clock::now()-layoutStart).count();
    auto bad=desc;bad.nearZ=0;auto saved=axisMeta;auto savedSize=totalWords;
    if(BuildLightAxisLayoutV1(bad,lightCount,count,axisMeta,totalWords)||axisMeta!=saved||totalWords!=savedSize)return false;
    if(BuildLightAxisLayoutV1(desc,0,count,axisMeta,totalWords)||axisMeta!=saved||totalWords!=savedSize)return false;
    auto huge=desc;huge.tilesX=262144;huge.tilesY=1;huge.slices=1;
    if(BuildLightAxisLayoutV1(huge,65536,count,axisMeta,totalWords)||axisMeta!=saved||totalWords!=savedSize)return false;
    const auto axisBytes=std::uint64_t(totalWords)*4;
    auto axis=make(axisBytes,rw|static_cast<std::uint16_t>(BufferUsage::CopyDestination),
        MemoryResidency::DeviceLocal);
    if(!axis||!d.UpdateBuffer(axis,0,axisMeta.data(),axisMeta.size()*4)){std::cerr<<d.LastError();return false;}
    auto axisRead=make(axisBytes,static_cast<std::uint16_t>(BufferUsage::CopyDestination),MemoryResidency::Readback);
    auto out=make(bytes,rw,MemoryResidency::DeviceLocal);
    auto read=make(bytes,static_cast<std::uint16_t>(BufferUsage::CopyDestination),MemoryResidency::Readback);
    if(!lb||!pb||!mb0||!mb1||!out||!read||!axis||!axisRead){std::cerr<<d.LastError();return false;}
    auto dispatch=[&](bool clustered,bool capture,Words& result,double& ms){
        auto cmd=d.BeginCommandList();if(!cmd)return false;
        auto mb=clustered?mb1:mb0;
        bool ok=d.TransitionBuffer(cmd,lb,BufferState::StorageRead)&&
            d.TransitionBuffer(cmd,pb,BufferState::StorageRead)&&
            d.TransitionBuffer(cmd,mb,BufferState::StorageRead)&&
            d.TransitionBuffer(cmd,out,BufferState::StorageReadWrite)&&
            d.BindComputePipeline(cmd,pipeline)&&
            d.BindStorageBuffer(cmd,0,lb,0,packedLights.size()*4)&&
            d.BindStorageBuffer(cmd,1,pb,0,packedSamples.size()*4)&&
            d.BindStorageBuffer(cmd,2,mb,0,meta.size()*4)&&
            d.BindStorageBuffer(cmd,3,out,0,bytes)&&
            d.BeginGpuTimestamp(cmd,GpuTimestampScope::Compute)&&
            d.Dispatch(cmd,(count+63)/64,1,1)&&
            d.EndGpuTimestamp(cmd,GpuTimestampScope::Compute);
        if(capture)ok=ok&&d.TransitionBuffer(cmd,out,BufferState::CopySource)&&
            d.TransitionBuffer(cmd,read,BufferState::CopyDestination)&&
            d.CopyBuffer(cmd,out,0,read,0,bytes)&&
            d.TransitionBuffer(cmd,read,BufferState::HostRead);
        d.EndCommandList(cmd);if(!ok){std::cerr<<d.LastError();return false;}
        auto fence=d.Submit(cmd);
        if(!fence||!d.WaitForValue(fence)){std::cerr<<d.LastError();return false;}
        GpuTimestampResult times[16];bool found=false;
        for(unsigned i=0,n=unsigned(d.CollectGpuTimestamps(times,16));i<n;++i)
            if(times[i].submissionSerial==fence&&times[i].scope==GpuTimestampScope::Compute){
                ms=double(times[i].durationNanoseconds)/1.e6;found=ms>0;
            }
        if(!found){std::cerr<<"BEP013 missing GPU timestamp\n";return false;}
        if(capture){result.resize(count*4);if(!d.ReadBuffer(read,0,result.data(),bytes)){std::cerr<<d.LastError();return false;}}
        return true;
    };
    auto dispatchAxis=[&](bool capture,Words& result,double& totalMs,double& evalMs){
        auto cmd=d.BeginCommandList();if(!cmd)return false;
        bool ok=d.TransitionBuffer(cmd,lb,BufferState::StorageRead)&&
            d.TransitionBuffer(cmd,pb,BufferState::StorageRead)&&
            d.TransitionBuffer(cmd,axis,BufferState::StorageReadWrite)&&
            d.TransitionBuffer(cmd,out,BufferState::StorageReadWrite)&&
            d.BeginGpuTimestamp(cmd,GpuTimestampScope::Frame)&&
            d.BindComputePipeline(cmd,assign)&&
            d.BindStorageBuffer(cmd,0,lb,0,packedLights.size()*4)&&
            d.BindStorageBuffer(cmd,1,axis,0,axisBytes)&&
            d.Dispatch(cmd,(maskCount+63)/64,1,1)&&
            d.TransitionBuffer(cmd,axis,BufferState::StorageRead)&&
            d.BindComputePipeline(cmd,axisEval)&&
            d.BindStorageBuffer(cmd,0,lb,0,packedLights.size()*4)&&
            d.BindStorageBuffer(cmd,1,pb,0,packedSamples.size()*4)&&
            d.BindStorageBuffer(cmd,2,axis,0,axisBytes)&&
            d.BindStorageBuffer(cmd,3,out,0,bytes)&&
            d.BeginGpuTimestamp(cmd,GpuTimestampScope::Compute)&&
            d.Dispatch(cmd,(count+63)/64,1,1)&&
            d.EndGpuTimestamp(cmd,GpuTimestampScope::Compute)&&
            d.EndGpuTimestamp(cmd,GpuTimestampScope::Frame);
        if(capture)ok=ok&&d.TransitionBuffer(cmd,out,BufferState::CopySource)&&
            d.TransitionBuffer(cmd,read,BufferState::CopyDestination)&&
            d.CopyBuffer(cmd,out,0,read,0,bytes)&&
            d.TransitionBuffer(cmd,read,BufferState::HostRead)&&
            d.TransitionBuffer(cmd,axis,BufferState::CopySource)&&
            d.TransitionBuffer(cmd,axisRead,BufferState::CopyDestination)&&
            d.CopyBuffer(cmd,axis,0,axisRead,0,axisBytes)&&
            d.TransitionBuffer(cmd,axisRead,BufferState::HostRead);
        d.EndCommandList(cmd);if(!ok){std::cerr<<d.LastError();return false;}
        auto fence=d.Submit(cmd);
        if(!fence||!d.WaitForValue(fence)){std::cerr<<d.LastError();return false;}
        GpuTimestampResult times[16];totalMs=evalMs=0;
        for(unsigned i=0,n=unsigned(d.CollectGpuTimestamps(times,16));i<n;++i){
            if(times[i].submissionSerial!=fence)continue;
            if(times[i].scope==GpuTimestampScope::Frame)totalMs=double(times[i].durationNanoseconds)/1.e6;
            if(times[i].scope==GpuTimestampScope::Compute)evalMs=double(times[i].durationNanoseconds)/1.e6;
        }
        if(totalMs<=0||evalMs<=0){std::cerr<<"BEP014 timestamp missing\n";return false;}
        if(capture){
            result.resize(count*4);
            if(!d.ReadBuffer(read,0,result.data(),bytes))return false;
            Words masks(totalWords);
            if(!d.ReadBuffer(axisRead,0,masks.data(),masks.size()*4))return false;
            if(!std::equal(axisMeta.begin(),axisMeta.begin()+maskBase,masks.begin()))return false;
            if(lightCount%32){
                const auto valid=(1u<<(lightCount%32))-1u;
                for(unsigned i=0;i<nx+ny+nz;++i)
                    if(masks[maskBase+i*words+words-1]&~valid)return false;
            }
            // Every CPU CSR reference must be represented by all three masks.
            // Extra conservative candidates are permitted.
            for(unsigned c=0;c+1<grid.offsets.size();++c){
                unsigned x=c%nx,y=(c/nx)%ny,z=c/(nx*ny);
                for(auto i:ClusterLightsV1(grid,c)){
                    unsigned w=i/32,b=i%32;
                    auto m=masks[maskBase+x*words+w]&masks[maskBase+(nx+y)*words+w]&masks[maskBase+(nx+ny+z)*words+w];
                    if(!(m&(1u<<b))){std::cerr<<"BEP014 CPU candidate missing "<<c<<" "<<i<<"\n";return false;}
                }
            }
        }
        return true;
    };
    Words brute,clustered;double unused=0;
    if(!dispatch(false,true,brute,unused)||!dispatch(true,true,clustered,unused))return false;
    unsigned nonzero=0;std::uint64_t evals=0;
    double maxCpuError=0,maxCpuRelative=0;
    for(unsigned i=0;i<count;++i){
        evals+=clustered[i*4+3];
        if(brute[i*4+3]!=lightCount)return false;
        for(unsigned k=0;k<3;++k){
            const float a=real(brute[i*4+k]),b=real(clustered[i*4+k]);
            if(!std::isfinite(a)||a!=b){std::cerr<<"BEP013 GPU parity failure "<<i<<" "<<k<<" "<<a<<" "<<b<<"\n";return false;}
            if(a>0)++nonzero;
        }
        if(i%32==0){
            Float3 ref{};
            auto& p=probes[i];
            for(auto& l:lights){
                auto a=EvaluateLocalLightV1(l,p.s,p.p,p.n,p.v);
                for(unsigned k=0;k<3;++k)ref[k]+=a[k];
            }
            for(unsigned k=0;k<3;++k){
                const double err=std::abs(double(ref[k])-real(clustered[i*4+k]));
                maxCpuError=(std::max)(maxCpuError,err);maxCpuRelative=(std::max)(maxCpuRelative,err/(std::max)(.001,std::abs(double(ref[k]))));
                if(err>1.e-5+2.e-3*std::abs(double(ref[k]))){std::cerr<<"BEP013 CPU oracle mismatch "<<i<<" "<<ref[k]<<" "<<real(clustered[i*4+k])<<"\n";return false;}
            }
        }
    }
    if(!nonzero||evals!=candidateCount||!fallbackCount)return false;
    Words axisResult;double total=0,eval=0;
    if(!dispatchAxis(true,axisResult,total,eval))return false;
    std::uint64_t axisEvals=0;double maxAxisError=0;unsigned different=0;
    for(unsigned i=0;i<count;++i){
        axisEvals+=axisResult[i*4+3];
        if(axisResult[i*4+3]>lightCount)return false;
        for(unsigned k=0;k<3;++k){
            const float a=real(brute[i*4+k]),b=real(axisResult[i*4+k]);
            if(!std::isfinite(b))return false;
            const double error=std::abs(double(a)-b);
            maxAxisError=(std::max)(maxAxisError,error);
            if(a!=b)++different;
            if(a!=b){std::cerr<<"BEP014 radiance mismatch "<<i<<" "<<a<<" "<<b<<"\n";return false;}
        }
    }
    std::vector<double> axisTotals,axisTimes,csrTimes;
    for(unsigned i=0;i<12;++i){
        if(i%4==1||i%4==2){
            Words unusedResult;
            if(!dispatchAxis(false,unusedResult,total,eval))return false;
            axisTotals.push_back(total);axisTimes.push_back(eval);
        }else{
            Words unusedResult;double ms=0;
            if(!dispatch(true,false,unusedResult,ms))return false;
            csrTimes.push_back(ms);
        }
    }
    for(auto* a:{&axisTotals,&axisTimes,&csrTimes})std::sort(a->begin(),a->end());
    std::cout<<"BEP014 "<<(dense?"dense":"sparse")<<" samples="<<count<<" lights="<<lightCount
        <<" variant="<<variant<<" cpu_grid_ms="<<buildMs<<" layout_ms="<<layoutMs<<" csr_bytes="<<meta.size()*4<<" axis_bytes="<<axisBytes
        <<" axis_header_bytes="<<maskBase*4<<" csr_evals="<<evals<<" axis_evals="<<axisEvals
        <<" csr_gpu_ms="<<csrTimes[3]<<" axis_total_gpu_ms="<<axisTotals[3]<<" axis_eval_gpu_ms="<<axisTimes[3]
        <<" diff_channels="<<different<<" max_abs="<<maxAxisError<<" conservative_membership PASS\n";
    std::vector<double> times[2];
    for(unsigned run=0;run<12;++run){
        bool fast=run%4==1||run%4==2;
        double ms=0;Words dummy;
        if(!dispatch(fast,false,dummy,ms))return false;
        times[fast].push_back(ms);
    }
    for(auto& t:times)std::sort(t.begin(),t.end());
    std::cout<<"BEP013 "<<(dense?"dense":"sparse")<<" samples="<<count<<" lights="<<lightCount
        <<" refs="<<grid.indices.size()<<" build_ms="<<buildMs<<" brute_evals="<<std::uint64_t(count)*lightCount
        <<" clustered_evals="<<evals<<" outside_fallback="<<fallbackCount<<" nonzero_channels="<<nonzero
        <<" brute_gpu_ms="<<times[0][3]<<" clustered_gpu_ms="<<times[1][3]
        <<" cpu_max_abs="<<maxCpuError<<" cpu_max_relative="<<maxCpuRelative<<" exact_native_RGB PASS\n";
    if(variant==1){
        // Reuse the same light and axis buffers after actual light updates.
        // Clear old membership by overwriting every axis word, not by OR-ing
        // into the previous frame's allocation.
        auto cmd=d.BeginCommandList();
        if(!cmd||!d.TransitionBuffer(cmd,lb,BufferState::Undefined))return false;
        d.EndCommandList(cmd);auto fence=d.Submit(cmd);
        if(!fence||!d.WaitForValue(fence))return false;
        for(unsigned i=0;i<lights.size();++i){
            lights[i].position[0]+=3.f;
            if(i%2==0)lights[i].intensityCandela=0;
            packedLights[i*16]=bits(lights[i].position[0]);
            packedLights[i*16+7]=bits(lights[i].intensityCandela);
        }
        if(!d.UpdateBuffer(lb,0,packedLights.data(),packedLights.size()*4))return false;
        // CSR regenerated only for the independent oracle; not uploaded.
        if(!BuildLightClusterGridV1(desc,lights,grid))return false;
        Words newBrute,newAxis;
        if(!dispatch(false,true,newBrute,unused)||!dispatchAxis(true,newAxis,total,eval))return false;
        unsigned changed=0;
        for(unsigned i=0;i<count;++i)for(unsigned k=0;k<3;++k){
            if(real(newBrute[i*4+k])!=real(newAxis[i*4+k]))return false;
            changed+=newBrute[i*4+k]!=brute[i*4+k];
        }
        if(!changed)return false;
        std::cout<<"BEP014 same-buffer light update exact RGB, changed_channels="<<changed<<" PASS\n";
    }
    for(auto b:{lb,pb,mb0,mb1,out,read,axis,axisRead})d.Destroy(b);
    return true;
}
}
int main(int argc,char** argv){
    std::cout<<std::unitbuf;
    const bool vk=argc>1&&std::string(argv[1])=="vulkan";
    const unsigned count=argc>2&&std::string(argv[2])=="stress"?230400:65536;
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackClusteredLightingGpu");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    DeviceDesc dd{};dd.nativeWindow=hwnd;dd.surfaceWidth=64;dd.surfaceHeight=64;dd.vsync=false;dd.gpuHint="nvidia";
    std::string error;auto device=CreateDevice(vk?Api::Vulkan:Api::Direct3D,dd,error);
    if(!device||!device->SupportsCompute()||!device->SupportsGpuTimestamps()){std::cerr<<error;return 1;}
    std::cout<<"BEP013 adapter "<<device->AdapterName()<<"\n";
    const char* src=vk?shaders::kClusteredLightingComputeGlsl:shaders::kClusteredLightingComputeHlsl;
    auto shader=device->CreateShader(ShaderStage::Compute,src,std::strlen(src),"main",vk?"comp":"cs_5_0");
    const ComputeStorageBindingDesc bindings[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},{2,StorageBufferAccess::ReadOnly},{3,StorageBufferAccess::ReadWrite}};
    ComputePipelineDesc pd{shader,bindings,4};auto pipeline=device->CreateComputePipeline(pd);
    if(!shader||!pipeline){std::cerr<<device->LastError();return 1;}
    const auto build=[&](const char* source,const ComputeStorageBindingDesc* b,unsigned n){
        auto sh=device->CreateShader(ShaderStage::Compute,source,std::strlen(source),"main",vk?"comp":"cs_5_0");
        ComputePipelineDesc p{sh,b,n};auto result=device->CreateComputePipeline(p);
        if(sh)device->Destroy(sh);
        return result;
    };
    const ComputeStorageBindingDesc assignBindings[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadWrite}};
    auto assign=build(vk?shaders::kClusterAxisAssignGlsl:shaders::kClusterAxisAssignHlsl,assignBindings,2);
    auto eval=build(vk?shaders::kClusterAxisEvaluateGlsl:shaders::kClusterAxisEvaluateHlsl,bindings,4);
    if(!assign||!eval){std::cerr<<device->LastError();return 1;}
    if(!run(*device,pipeline,assign,eval,false,count)||!run(*device,pipeline,assign,eval,true,count))return 1;
    if(!run(*device,pipeline,assign,eval,true,8192,1)||!run(*device,pipeline,assign,eval,true,8192,2))return 1;
    device->Destroy(assign);device->Destroy(eval);
    device->Destroy(pipeline);device->Destroy(shader);return 0;
}
