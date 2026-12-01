// PR005-S5: isolated FP32 arithmetic replay, no renderer or texture inputs.
#include "rhi/rhi_device.h"
#include "rhi_test_common.h"
#include "black_horizon_gpu.h"
#include "shaders/black_fp32_replay_probe_sources.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <vector>
#include <fstream>
using namespace black::rhi;
using Words=std::vector<std::uint32_t>;
namespace {
constexpr unsigned rows=4096,inputStride=12,outputStride=32,rounds=64;
constexpr const char* fields[]={"vx","vy","vz","sunx","suny","sunz","alt","scale","betar","betag","betab","t",
    "normalize.x","normalize.y","normalize.z","sun.normalize.x","sun.normalize.y","sun.normalize.z","dot","invsqrt","exp",
    "rayleigh.r","rayleigh.g","rayleigh.b","precise.normalize.x","precise.normalize.y","precise.normalize.z",
    "precise.rayleigh.r","precise.rayleigh.g","precise.rayleigh.b","muladd","precise.muladd"};
static_assert(std::size(fields)==outputStride);
std::uint32_t bits(float f){return std::bit_cast<std::uint32_t>(f);}
float real(std::uint32_t u){return std::bit_cast<float>(u);}
std::uint64_t hash(const Words& w){
    std::uint64_t h=14695981039346656037ull;
    for(auto u:w)for(unsigned c=0;c<4;++c){h^=(u>>(8*c))&255u;h*=1099511628211ull;}
    return h;
}
constexpr char kVertexShader[] = R"(#version 450
layout(push_constant) uniform Push { mat4 worldViewProjection; } pushConstants;
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 color;
layout(location = 2) in vec4 instanceRow0;
layout(location = 3) in vec4 instanceRow1;
layout(location = 4) in vec4 instanceRow2;
layout(location = 5) in vec4 instanceRow3;
layout(location = 0) out vec3 fragColor;
void main() {
    mat4 instanceWvp = mat4(instanceRow0, instanceRow1, instanceRow2, instanceRow3);
    mat4 wvp = (instanceRow3.w != 0.0 || instanceRow0.x != 0.0 || instanceRow1.y != 0.0 || instanceRow2.z != 0.0)
        ? instanceWvp : pushConstants.worldViewProjection;
    gl_Position = wvp * vec4(position, 1.0);
    fragColor = color;
}
)";

// Graphics probe uses the very same runtime words, byte-encoded through
// RGBA8 input and RGBA16F output (integers 0..255 are exact).
struct FragmentProbe {
    TextureHandle input{},color{},depth{};
    std::array<TextureHandle,3> extraInputs{};
    std::array<BufferHandle,3> extraUploads{};
    std::array<BufferHandle,2> extraUniforms{};
    BufferHandle upload{},read{},vertices{},indices{},uniform{};
    unsigned mode=0;
    BufferHandle solarX{},solarY{}; // borrowed from dependency fixture
    ShaderHandle vs{},ps{};
    PipelineHandle pipe{};
    static constexpr unsigned width=2048,height=64,pitch=width*8;
    bool init(IDevice& d,const Words& words,unsigned requested=0){
        mode=requested;
        const auto u=[](auto x){return static_cast<std::uint16_t>(x);};
        auto texture=[&](unsigned w,unsigned h,TextureFormat f,std::uint16_t flags){
            TextureDesc td{};td.width=w;td.height=h;td.format=f;td.usage=flags;return d.CreateTexture(td);
        };
        auto buffer=[&](std::size_t bytes,std::uint16_t flags,MemoryResidency mem,const void* data=nullptr){
            BufferDesc bd{};bd.sizeBytes=bytes;bd.usage=flags;bd.residency=mem;bd.initialData=data;return d.CreateBuffer(bd);
        };
        input=texture(768,64,TextureFormat::RGBA8_Unorm,u(TextureUsage::RenderTarget)|u(TextureUsage::Sampled)|u(TextureUsage::CopyDestination));
        color=texture(width,height,TextureFormat::RGBA16_Float,u(TextureUsage::RenderTarget)|u(TextureUsage::CopySource));
        depth=texture(width,height,TextureFormat::Depth32_Float,u(TextureUsage::DepthStencil));
        Words base=words;
        if(mode>=3)for(unsigned k=0;k<base.size();++k)if(k%12!=0&&k%12!=1)base[k]=0xdeadbeefu;
        upload=buffer(base.size()*4,u(BufferUsage::CopySource),MemoryResidency::HostVisible,base.data());
        read=buffer(pitch*height,u(BufferUsage::CopyDestination),MemoryResidency::Readback);
        const float tri[]={-1,-1,0,0,0,0, 3,-1,0,0,0,0, -1,3,0,0,0,0};
        const std::uint32_t idx[]={0,1,2};
        vertices=buffer(sizeof(tri),u(BufferUsage::Vertex),MemoryResidency::HostVisible,tri);
        indices=buffer(sizeof(idx),u(BufferUsage::Index),MemoryResidency::HostVisible,idx);
        using namespace black::horizon::shaders;
        const char* src=mode==4?kFp32ReplayDependencyGlsl:mode==3?kFp32ReplayMultiGlsl:mode==2?kFp32ReplayNestedGlsl:mode==1?kFp32ReplayUboGlsl:kFp32ReplayFragmentGlsl;
        if(mode>=3){
            // Distinct textures with deliberately poisoned unused words.
            // A wrong descriptor or incorrect field selection cannot pass echoes.
            for(unsigned j=0;j<3;++j){
                Words payload(words.size(),0xdeadbeefu);
                const unsigned field=j==0?6:j==1?11:2;
                for(unsigned k=field;k<words.size();k+=12)payload[k]=words[k];
                extraInputs[j]=texture(768,64,TextureFormat::RGBA8_Unorm,u(TextureUsage::RenderTarget)|u(TextureUsage::Sampled)|u(TextureUsage::CopyDestination));
                extraUploads[j]=buffer(payload.size()*4,u(BufferUsage::CopySource),MemoryResidency::HostVisible,payload.data());
                if(!extraInputs[j]||!extraUploads[j])return false;
            }
            std::array<std::uint32_t,64> camera{},sun{},atmosphere{};
            camera[0]=words[7];
            for(unsigned j=0;j<3;++j){sun[j]=words[3+j];atmosphere[j]=words[8+j];}
            uniform=buffer(sizeof(camera),u(BufferUsage::Uniform),MemoryResidency::HostVisible,camera.data());
            extraUniforms[0]=buffer(sizeof(sun),u(BufferUsage::Uniform),MemoryResidency::HostVisible,sun.data());
            extraUniforms[1]=buffer(sizeof(atmosphere),u(BufferUsage::Uniform),MemoryResidency::HostVisible,atmosphere.data());
            if(!uniform||!extraUniforms[0]||!extraUniforms[1])return false;
        }else if(mode){
            std::array<std::uint32_t,64> ubo{};
            for(unsigned j=0;j<3;++j){ubo[j]=words[3+j];ubo[4+j]=words[8+j];}
            ubo[3]=words[7];
            uniform=buffer(sizeof(ubo),u(BufferUsage::Uniform),MemoryResidency::HostVisible,ubo.data());
            if(!uniform)return false;
        }
        vs=d.CreateShader(ShaderStage::Vertex,kVertexShader,std::strlen(kVertexShader),"main","vs");
        ps=d.CreateShader(ShaderStage::Pixel,src,std::strlen(src),"main","frag");
        PipelineDesc pd{};pd.vertexShader=vs;pd.pixelShader=ps;pd.renderTargetFormats[0]=TextureFormat::RGBA16_Float;
        pd.depthFormat=TextureFormat::Depth32_Float;pd.depthTest=false;pd.depthWrite=false;pd.sampledColorTextureV1=true;
        const GraphicsResourceBindingV1 bindings[]={
            {0,GraphicsResourceKindV1::SampledTexture2D,GraphicsResourceStageV1::Fragment},
            {5,GraphicsResourceKindV1::UniformBuffer,GraphicsResourceStageV1::Fragment}};
        const GraphicsResourceLayoutV1 layout{1,bindings,2};
        const GraphicsResourceBindingV1 aerialBindings[]={
            {3,GraphicsResourceKindV1::SampledTexture2D,GraphicsResourceStageV1::Fragment},
            {5,GraphicsResourceKindV1::UniformBuffer,GraphicsResourceStageV1::Fragment},
            {7,GraphicsResourceKindV1::SampledTexture2D,GraphicsResourceStageV1::Fragment},
            {9,GraphicsResourceKindV1::UniformBuffer,GraphicsResourceStageV1::Fragment},
            {10,GraphicsResourceKindV1::UniformBuffer,GraphicsResourceStageV1::Fragment},
            {11,GraphicsResourceKindV1::SampledTexture2D,GraphicsResourceStageV1::Fragment},
            {12,GraphicsResourceKindV1::SampledTexture2D,GraphicsResourceStageV1::Fragment},
            {14,GraphicsResourceKindV1::ReadOnlyStorageBuffer,GraphicsResourceStageV1::Fragment},
            {15,GraphicsResourceKindV1::ReadOnlyStorageBuffer,GraphicsResourceStageV1::Fragment}};
        const GraphicsResourceLayoutV1 aerialLayout{1,aerialBindings,7};
        const GraphicsResourceLayoutV1 solarLayout{1,aerialBindings,9};
        if(mode){pd.sampledColorTextureV1=false;pd.graphicsResourceLayoutV1=mode==4?&solarLayout:mode==3?&aerialLayout:&layout;}
        pipe=d.CreatePipeline(pd);
        if(!input||!color||!depth||!upload||!read||!vertices||!indices||!vs||!ps||!pipe)return false;
        auto cmd=d.BeginCommandList();if(!cmd)return false;
        bool ok=d.TransitionTexture(cmd,input,TextureState::CopyDestination)&&
            d.CopyBufferToTexture2DV1(cmd,upload,0,768*4,input)&&d.TransitionTexture(cmd,input,TextureState::ShaderRead);
        if(mode>=3)for(unsigned j=0;j<3;++j)ok=ok&&
            d.TransitionTexture(cmd,extraInputs[j],TextureState::CopyDestination)&&
            d.CopyBufferToTexture2DV1(cmd,extraUploads[j],0,768*4,extraInputs[j])&&
            d.TransitionTexture(cmd,extraInputs[j],TextureState::ShaderRead);
        d.EndCommandList(cmd);if(!ok)return false;
        auto fence=d.Submit(cmd);return fence&&d.WaitForValue(fence);
    }
    bool record(IDevice& d,CommandListHandle cmd){
        constexpr float clear[]={-1,-1,-1,-1},identity[]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
        bool ok=d.TransitionTexture(cmd,color,TextureState::ColorAttachment)&&
            d.TransitionTexture(cmd,depth,TextureState::DepthAttachment)&&d.BeginTextureRenderPass(cmd,color,depth,clear);
        if(ok){
            d.SetViewport(cmd,width,height);d.SetPipeline(cmd,pipe);d.SetPushConstants(cmd,identity,sizeof(identity));
            if(mode>=3)ok=d.BindGraphicsTexture2DV1(cmd,3,input)&&
                d.BindGraphicsUniformBufferV1(cmd,5,uniform)&&d.BindGraphicsTexture2DV1(cmd,7,extraInputs[0])&&
                d.BindGraphicsUniformBufferV1(cmd,9,extraUniforms[0])&&d.BindGraphicsUniformBufferV1(cmd,10,extraUniforms[1])&&
                d.BindGraphicsTexture2DV1(cmd,11,extraInputs[1])&&d.BindGraphicsTexture2DV1(cmd,12,extraInputs[2]);
            else ok=mode?(d.BindGraphicsTexture2DV1(cmd,0,input)&&d.BindGraphicsUniformBufferV1(cmd,5,uniform)):
                d.BindSampledColorTextureV1(cmd,input);
            if(mode==4)ok=ok&&d.BindGraphicsStorageBufferV1(cmd,14,solarX)&&d.BindGraphicsStorageBufferV1(cmd,15,solarY);
            if(ok){d.BindVertexBuffer(cmd,vertices,24);d.BindIndexBuffer(cmd,indices);d.DrawIndexed(cmd,3);}
            d.EndRenderPass(cmd);
        }
        ok=ok&&d.TransitionTexture(cmd,color,TextureState::CopySource)&&d.TransitionBuffer(cmd,read,BufferState::CopyDestination)&&
            d.CopyTextureToBuffer(cmd,color,read,0,pitch)&&d.TransitionBuffer(cmd,read,BufferState::HostRead);
        return ok;
    }
    bool render(IDevice& d,Words& result){
        auto cmd=d.BeginCommandList();if(!cmd)return false;
        const bool ok=record(d,cmd);d.EndCommandList(cmd);if(!ok)return false;
        auto fence=d.Submit(cmd);return fence&&d.WaitForValue(fence)&&decode(d,result);
    }
    bool decode(IDevice& d,Words& result){
        std::vector<std::uint16_t> half(width*height*4);
        if(!d.ReadBuffer(read,0,half.data(),pitch*height))return false;
        for(unsigned i=0;i<result.size();++i){
            std::uint32_t word=0;
            for(unsigned c=0;c<4;++c){
                const unsigned b=half[i*4+c],e=(b>>10)&31,m=b&1023;
                const double f=e?std::ldexp(1.+double(m)/1024,int(e)-15):std::ldexp(double(m),-24);
                if((b&32768)||e==31||f>255||std::floor(f)!=f){std::cerr<<"invalid encoded word "<<i<<","<<c<<"\n";return false;}
                word|=std::uint32_t(f)<<(8*c);
            }
            result[i]=word;
        }
        return true;
    }
    void destroy(IDevice& d){
        d.Destroy(pipe);d.Destroy(vs);d.Destroy(ps);
        d.Destroy(input);d.Destroy(color);d.Destroy(depth);
        d.Destroy(upload);d.Destroy(read);d.Destroy(vertices);d.Destroy(indices);if(uniform)d.Destroy(uniform);
        if(mode>=3){for(auto h:extraInputs)d.Destroy(h);for(auto h:extraUploads)d.Destroy(h);for(auto h:extraUniforms)d.Destroy(h);}
    }
};
bool run(IDevice& dev,const char* hint,unsigned mode){
    const bool fragment=mode!=0,nested=mode>=3,mixed=mode==4,interleaved=mode==6,dependency=mode==7;
    constexpr const char* transportFields[]={"T.r","T.g","T.b","scatter.r","scatter.g","scatter.b","optical","steps"};
    const auto fieldName=[&](unsigned j){return nested&&j>=24?transportFields[j-24]:fields[j];};
    auto caps=dev.FloatingPointDiagnosticsV1();
    if(caps.empty()){std::cerr<<"Float control query unavailable\n";return false;}
    std::cout<<"FP32_DEVICE stage="<<(fragment?"fragment":"compute")<<" mode="<<mode<<" hint="<<hint<<" "<<caps<<"\n";
    black::horizon::SceneLightingV1 lighting{};
    lighting.sun.enabled=true;
    lighting.sun.directional.directionToLight={0,.8f,.6f};
    lighting.sun.directional.illuminanceLux=9;
    black::horizon::GpuDirectionalLightingV1 packed{};
    if(!black::horizon::PackSceneLightingV1(lighting,packed))return false;
    Words input;
    input.reserve(rows*inputStride);
    for(unsigned i=0;i<rows;++i){
        // Include the stationary 7 km case and a broad, finite sample range.
        const float x=float(int(i%64)-32)/31.f,y=-.5161172747612f+float(i/64)*.001f,z=.578883945941925f;
        const float alt=i%4==0?7000.f:float(i)*19.53125f;
        const float values[]={x,y,z,packed.directionToLight[0],packed.directionToLight[1],packed.directionToLight[2],
            alt,8000.f,5.802e-6f,13.558e-6f,33.1e-6f,1.00000011920928955078125f+float(i%7)*.1f};
        for(float f:values)input.push_back(bits(f));
    }
    const std::uint64_t outBytes=rows*outputStride*4ull;
    FragmentProbe graphics,control;
    ShaderHandle shader{};ComputePipelineHandle pipe{};
    BufferHandle in{},out{},read{},readAfter{};
    const std::uint64_t inBytes=input.size()*4ull;
    if(fragment){
        if(!graphics.init(dev,input,dependency?4:mode>=5?3:mode>=3?2:mode-1)){std::cerr<<"fragment init "<<dev.LastError();return false;}
        if((mixed||interleaved)&&!control.init(dev,input)){std::cerr<<"control init "<<dev.LastError();return false;}
    }
    if(!fragment||interleaved){
    const auto* src=black::horizon::shaders::kFp32ReplayProbeGlsl;
    shader=dev.CreateShader(ShaderStage::Compute,src,std::strlen(src),"main","comp");
    const ComputeStorageBindingDesc bindings[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadWrite}};
    ComputePipelineDesc pd{shader,bindings,2};
    pipe=dev.CreateComputePipeline(pd);
    if(!shader||!pipe){std::cerr<<dev.LastError();return false;}
    auto make=[&](std::uint64_t size,std::uint16_t usage,MemoryResidency residency,const void* initial=nullptr){
        BufferDesc b{};b.sizeBytes=size;b.usage=usage;b.residency=residency;b.initialData=initial;return dev.CreateBuffer(b);
    };
    const auto usage=[](BufferUsage u){return static_cast<std::uint16_t>(u);};
    in=make(inBytes,usage(BufferUsage::StorageReadOnly)|usage(BufferUsage::CopyDestination),MemoryResidency::DeviceLocal,input.data());
    out=make(outBytes,usage(BufferUsage::Storage)|usage(BufferUsage::CopySource),MemoryResidency::DeviceLocal);
    read=make(outBytes,usage(BufferUsage::CopyDestination),MemoryResidency::Readback);
    if(interleaved)readAfter=make(outBytes,usage(BufferUsage::CopyDestination),MemoryResidency::Readback);
    if(!in||!out||!read||(interleaved&&!readAfter)){std::cerr<<dev.LastError();return false;}
    }
    if(dependency){
        // Two distinct source banks, but the same device-local output buffers
        // are rewritten each round. Both signed deltas vary across rows.
        const auto u=[](BufferUsage f){return static_cast<std::uint16_t>(f);};
        auto make=[&](std::size_t size,std::uint16_t flags,MemoryResidency mem,const void* data=nullptr){
            BufferDesc b{};b.sizeBytes=size;b.usage=flags;b.residency=mem;b.initialData=data;return dev.CreateBuffer(b);
        };
        std::array<Words,2> deltas,expected,reference;
        std::array<BufferHandle,2> sources{};
        for(unsigned bank=0;bank<2;++bank){
            expected[bank]=input;
            for(unsigned i=0;i<rows;++i){
                const float x=(bank?-.125f:.125f)*float(1+i%3);
                const float y=(bank?.0625f:-.0625f)*float(1+i%2);
                deltas[bank].push_back(bits(x));deltas[bank].push_back(bits(y));
                expected[bank][i*inputStride]=bits(real(input[i*inputStride])+x);
                expected[bank][i*inputStride+1]=bits(real(input[i*inputStride+1])+y);
            }
            sources[bank]=make(rows*8,u(BufferUsage::StorageReadOnly)|u(BufferUsage::CopyDestination),MemoryResidency::DeviceLocal,deltas[bank].data());
        }
        auto x=make(rows*4,u(BufferUsage::Storage)|u(BufferUsage::CopySource),MemoryResidency::DeviceLocal);
        auto y=make(rows*4,u(BufferUsage::Storage)|u(BufferUsage::CopySource),MemoryResidency::DeviceLocal);
        auto rx=make(rows*4,u(BufferUsage::CopyDestination),MemoryResidency::Readback);
        auto ry=make(rows*4,u(BufferUsage::CopyDestination),MemoryResidency::Readback);
        const char* src=black::horizon::shaders::kFp32ReplayProducerGlsl;
        auto producer=dev.CreateShader(ShaderStage::Compute,src,std::strlen(src),"main","comp");
        const ComputeStorageBindingDesc bindings[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadWrite},{2,StorageBufferAccess::ReadWrite}};
        ComputePipelineDesc pd{producer,bindings,3};
        auto pipeline=dev.CreateComputePipeline(pd);
        if(!sources[0]||!sources[1]||!x||!y||!rx||!ry||!producer||!pipeline){std::cerr<<dev.LastError();return false;}
        graphics.solarX=x;graphics.solarY=y;
        Words actual(rows*outputStride),gotX(rows),gotY(rows);
        unsigned exact=0;
        std::uint64_t echoes=0,storageWords=0;
        for(unsigned round=0;round<rounds;++round){
            const unsigned bank=round%2;
            auto cmd=dev.BeginCommandList();if(!cmd)return false;
            bool ok=dev.TransitionBuffer(cmd,sources[bank],BufferState::StorageRead)&&
                dev.TransitionBuffer(cmd,x,BufferState::StorageReadWrite)&&dev.TransitionBuffer(cmd,y,BufferState::StorageReadWrite)&&
                dev.BindComputePipeline(cmd,pipeline)&&dev.BindStorageBuffer(cmd,0,sources[bank],0,rows*8)&&
                dev.BindStorageBuffer(cmd,1,x,0,rows*4)&&dev.BindStorageBuffer(cmd,2,y,0,rows*4)&&
                dev.Dispatch(cmd,rows/64,1,1)&&dev.TransitionBuffer(cmd,x,BufferState::FragmentStorageRead)&&
                dev.TransitionBuffer(cmd,y,BufferState::FragmentStorageRead)&&graphics.record(dev,cmd);
            // Verify the producer itself AFTER its fragment consumer.
            for(auto pair:{std::pair{x,rx},std::pair{y,ry}})ok=ok&&
                dev.TransitionBuffer(cmd,pair.first,BufferState::CopySource)&&
                dev.TransitionBuffer(cmd,pair.second,BufferState::CopyDestination)&&
                dev.CopyBuffer(cmd,pair.first,0,pair.second,0,rows*4)&&
                dev.TransitionBuffer(cmd,pair.second,BufferState::HostRead);
            dev.EndCommandList(cmd);if(!ok){std::cerr<<dev.LastError();return false;}
            auto fence=dev.Submit(cmd);
            if(!fence||!dev.WaitForValue(fence)||!graphics.decode(dev,actual)||
                !dev.ReadBuffer(rx,0,gotX.data(),rows*4)||!dev.ReadBuffer(ry,0,gotY.data(),rows*4))return false;
            for(unsigned i=0;i<rows;++i){
                if(gotX[i]!=bits(2*real(deltas[bank][2*i]))||gotY[i]!=bits(2*real(deltas[bank][2*i+1]))){
                    std::cerr<<"producer mismatch round="<<round<<" row="<<i<<"\n";return false;}
                storageWords+=2;
                const auto b=i*outputStride;
                for(unsigned j=0;j<inputStride;++j){
                    if(actual[b+j]!=expected[bank][i*inputStride+j]){
                        std::cerr<<"consumer echo mismatch round="<<round<<" row="<<i<<" field="<<j<<"\n";return false;}
                    ++echoes;
                }
                for(unsigned j=inputStride;j<outputStride;++j)if(!std::isfinite(real(actual[b+j])))return false;
                const double nx=real(actual[b+12]),ny=real(actual[b+13]),nz=real(actual[b+14]);
                if(std::abs(nx*nx+ny*ny+nz*nz-1)>2e-6||real(actual[b+31])!=float(32+i%33))return false;
                for(unsigned c=0;c<3;++c)if(real(actual[b+24+c])<=0||real(actual[b+24+c])>1||real(actual[b+27+c])<=0)return false;
                if(real(actual[b+30])<=0)return false;
            }
            if(round<2)reference[bank]=actual;
            else if(actual==reference[bank])++exact;
            else{std::cerr<<"dependency replay mismatch round="<<round<<"\n";return false;}
        }
        if(reference[0]==reference[1])return false;
        // Ensure differences reach the arithmetic/transport, not only echoes.
        unsigned transportChanges=0;
        for(unsigned i=0;i<rows;++i)for(unsigned j=24;j<31;++j)
            transportChanges+=reference[0][i*outputStride+j]!=reference[1][i*outputStride+j];
        if(!transportChanges)return false;
        std::cout<<"FP32_DEPENDENCY repeats="<<exact<<"/"<<rounds-2<<" echo_words="<<echoes
            <<" producer_words="<<storageWords<<" transport_changed_words="<<transportChanges
            <<" hashes="<<hash(reference[0])<<","<<hash(reference[1])<<"\n";
        if(const char* path=std::getenv("BLACK_FP32_CAPTURE")){
            for(unsigned bank=0;bank<2;++bank){
                const auto name=std::string(path)+"-"+std::to_string(bank)+".bin";
                if(std::getenv("BLACK_FP32_COMPARE")){
                    std::ifstream f(name,std::ios::binary|std::ios::ate);
                    if(!f||f.tellg()!=static_cast<std::streamoff>(outBytes))return false;
                    Words old(reference[bank].size());f.seekg(0);
                    if(!f.read(reinterpret_cast<char*>(old.data()),outBytes)||old!=reference[bank])return false;
                }else{
                    std::ofstream f(name,std::ios::binary|std::ios::trunc);
                    if(!f.write(reinterpret_cast<const char*>(reference[bank].data()),outBytes))return false;
                }
            }
            if(std::getenv("BLACK_FP32_COMPARE"))std::cout<<"FP32_DEPENDENCY cross-process captures exact\n";
        }
        graphics.destroy(dev);
        for(auto h:{sources[0],sources[1],x,y,rx,ry})dev.Destroy(h);
        dev.Destroy(pipeline);dev.Destroy(producer);
        return exact==rounds-2;
    }
    Words ref,actual(rows*outputStride),controlRef,controlWords(rows*outputStride);
    unsigned controlExact=0,computeExact=0;
    Words computeRef,computeBefore(rows*outputStride),computeAfter(rows*outputStride);
    auto recordCompute=[&](CommandListHandle cmd,BufferHandle dst){
        return dev.TransitionBuffer(cmd,in,BufferState::StorageRead)&&
            dev.TransitionBuffer(cmd,out,BufferState::StorageReadWrite)&&dev.BindComputePipeline(cmd,pipe)&&
            dev.BindStorageBuffer(cmd,0,in,0,inBytes)&&dev.BindStorageBuffer(cmd,1,out,0,outBytes)&&
            dev.Dispatch(cmd,rows/64,1,1)&&dev.TransitionBuffer(cmd,out,BufferState::CopySource)&&
            dev.TransitionBuffer(cmd,dst,BufferState::CopyDestination)&&dev.CopyBuffer(cmd,out,0,dst,0,outBytes)&&
            dev.TransitionBuffer(cmd,dst,BufferState::HostRead);
    };
    std::array<std::uint64_t,outputStride> diffs{};
    unsigned exact=0;
    for(unsigned round=0;round<rounds;++round){
        if(mixed){
            if(!control.render(dev,controlWords)){std::cerr<<"control render "<<dev.LastError();return false;}
            if(round==0)controlRef=controlWords;
            else{if(controlWords!=controlRef)return false;++controlExact;}
            for(unsigned i=0;i<rows;++i)for(unsigned j=0;j<inputStride;++j)
                if(controlWords[i*outputStride+j]!=input[i*inputStride+j])return false;
        }
        if(interleaved){
            auto cmd=dev.BeginCommandList();if(!cmd)return false;
            // Reverse the two graphics passes every other round, surrounded
            // by compute dispatches with independent readback destinations.
            bool ok=recordCompute(cmd,read);
            if(round%2)ok=ok&&graphics.record(dev,cmd)&&control.record(dev,cmd);
            else ok=ok&&control.record(dev,cmd)&&graphics.record(dev,cmd);
            ok=ok&&recordCompute(cmd,readAfter);
            dev.EndCommandList(cmd);if(!ok){std::cerr<<dev.LastError();return false;}
            auto fence=dev.Submit(cmd);
            if(!fence||!dev.WaitForValue(fence)||!graphics.decode(dev,actual)||!control.decode(dev,controlWords)||
                !dev.ReadBuffer(read,0,computeBefore.data(),outBytes)||!dev.ReadBuffer(readAfter,0,computeAfter.data(),outBytes))return false;
            if(computeBefore!=computeAfter){std::cerr<<"same-list compute before/after mismatch\n";return false;}
            for(unsigned i=0;i<rows;++i)for(unsigned j=0;j<inputStride;++j)
                if(controlWords[i*outputStride+j]!=input[i*inputStride+j]||computeBefore[i*outputStride+j]!=input[i*inputStride+j])return false;
            if(round==0){computeRef=computeBefore;controlRef=controlWords;}
            else{if(computeRef!=computeBefore||controlRef!=controlWords)return false;++computeExact;++controlExact;}
        }else if(fragment){
            if(!graphics.render(dev,actual)){std::cerr<<"fragment render "<<dev.LastError();return false;}
        }else{
        auto cmd=dev.BeginCommandList();if(!cmd)return false;
        bool ok=dev.TransitionBuffer(cmd,in,BufferState::StorageRead)&&
            dev.TransitionBuffer(cmd,out,BufferState::StorageReadWrite)&&dev.BindComputePipeline(cmd,pipe)&&
            dev.BindStorageBuffer(cmd,0,in,0,inBytes)&&dev.BindStorageBuffer(cmd,1,out,0,outBytes)&&
            dev.Dispatch(cmd,rows/64,1,1)&&dev.TransitionBuffer(cmd,out,BufferState::CopySource)&&
            dev.TransitionBuffer(cmd,read,BufferState::CopyDestination)&&dev.CopyBuffer(cmd,out,0,read,0,outBytes)&&
            dev.TransitionBuffer(cmd,read,BufferState::HostRead);
        dev.EndCommandList(cmd);
        if(!ok){std::cerr<<dev.LastError();return false;}
        auto fence=dev.Submit(cmd);
        if(!fence||!dev.WaitForValue(fence)||!dev.ReadBuffer(read,0,actual.data(),outBytes)){std::cerr<<dev.LastError();return false;}
        }
        if(round==0)ref=actual;
        for(unsigned i=0;i<rows;++i){
            for(unsigned j=0;j<inputStride;++j)if(actual[i*outputStride+j]!=input[i*inputStride+j]){
                std::cerr<<"Input echo mismatch "<<i<<","<<j<<"\n";return false;}
            for(unsigned j=inputStride;j<outputStride;++j){
                const auto k=i*outputStride+j;
                if(!std::isfinite(real(actual[k])))return false;
                if(actual[k]!=ref[k]){
                    if(diffs[j]++==0)std::cout<<"FP32_DIFF field="<<fieldName(j)<<" row="<<i<<" round="<<round
                        <<" ref="<<ref[k]<<" actual="<<actual[k]<<"\n";
                }
            }
            // Independent numerical sanity checks prevent an all-zero or
            // stale output from accidentally satisfying exact repeatability.
            const auto b=i*outputStride;
            const double nx=real(actual[b+12]),ny=real(actual[b+13]),nz=real(actual[b+14]);
            const double e=std::exp(-double(real(input[i*inputStride+6]))/real(input[i*inputStride+7]));
            if(std::abs(nx*nx+ny*ny+nz*nz-1)>2e-6||
                std::abs(real(actual[b+20])-e)>2e-6||
                std::abs(real(actual[b+22])-e*real(input[i*inputStride+9]))>1e-10)return false;
        }
        if(nested)for(unsigned i=0;i<rows;++i){
            const unsigned b=i*outputStride;
            if(real(actual[b+31])!=float(32u+i%33u)){std::cerr<<"transport step count "<<i<<"\n";return false;}
            for(unsigned c=0;c<3;++c)
                if(real(actual[b+24+c])<=0||real(actual[b+24+c])>1||real(actual[b+27+c])<=0){
                    std::cerr<<"transport range row="<<i<<" channel="<<c<<" T="<<real(actual[b+24+c])<<" scatter="<<real(actual[b+27+c])<<"\n";return false;}
            if(real(actual[b+30])<=0){std::cerr<<"transport optical "<<i<<"\n";return false;}
        }
        if(round){exact+=actual==ref;}
    }
    for(unsigned j=inputStride;j<outputStride;++j)std::cout<<"FP32_FIELD "<<fieldName(j)<<" differences="<<diffs[j]<<"\n";
    std::cout<<"FP32_RESULT rows="<<rows<<" repeats="<<exact<<"/"<<rounds-1
        <<" echo_words="<<std::uint64_t(rows)*inputStride*rounds<<" result_hash="<<hash(ref)<<"\n";
    if(interleaved)std::cout<<"FP32_COMPUTE repeats="<<computeExact<<"/"<<rounds-1<<" before_after="<<rounds<<"/"<<rounds<<" hash="<<hash(computeRef)<<"\n";
    if(mixed||interleaved)std::cout<<"FP32_CONTROL repeats="<<controlExact<<"/"<<rounds-1<<" hash="<<hash(controlRef)<<"\n";
    if(const char* path=std::getenv("BLACK_FP32_STAGE_REFERENCE")){
        std::ifstream f(path,std::ios::binary|std::ios::ate);
        if(!f||f.tellg()!=static_cast<std::streamoff>(outBytes))return false;
        Words old(ref.size());f.seekg(0);
        if(!f.read(reinterpret_cast<char*>(old.data()),outBytes))return false;
        std::array<unsigned,outputStride> cross{};
        unsigned maxUlp=0;
        for(unsigned i=0;i<ref.size();++i){
            if(ref[i]==old[i])continue;
            ++cross[i%outputStride];
            if(i%outputStride<inputStride)return false;
            const auto a=ref[i],b=old[i];
            if((a>>31)==(b>>31))maxUlp=(std::max)(maxUlp,a>b?a-b:b-a);
        }
        for(unsigned j=inputStride;j<outputStride;++j)std::cout<<"FP32_CROSS_STAGE "<<fieldName(j)<<" differences="<<cross[j]<<"\n";
        std::cout<<"FP32_CROSS_STAGE exact="<<(old==ref)<<" max_same_sign_ulp="<<maxUlp<<"\n";
    }
    if(const char* path=std::getenv("BLACK_FP32_CAPTURE")){
        if(std::getenv("BLACK_FP32_COMPARE")){
            std::ifstream f(path,std::ios::binary|std::ios::ate);
            if(!f||f.tellg()!=static_cast<std::streamoff>(outBytes))return false;
            Words old(ref.size());f.seekg(0);
            if(!f.read(reinterpret_cast<char*>(old.data()),outBytes)||old!=ref){
                std::cerr<<"FP32 cross-process capture mismatch\n";return false;}
            std::cout<<"FP32 cross-process capture exact\n";
        }else{
            std::ofstream f(path,std::ios::binary|std::ios::trunc);
            if(!f.write(reinterpret_cast<const char*>(ref.data()),outBytes))return false;
        }
    }
    if(fragment){graphics.destroy(dev);if(mixed||interleaved)control.destroy(dev);}
    if(!fragment||interleaved){dev.Destroy(in);dev.Destroy(out);dev.Destroy(read);dev.Destroy(pipe);dev.Destroy(shader);if(readAfter)dev.Destroy(readAfter);}
    return exact==rounds-1;
}
}
int main(int argc,char** argv){
    std::cout<<std::unitbuf;
    const char* hint=argc>1?argv[1]:"nvidia";
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackFP32ReplayProbe");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    DeviceDesc dd{};dd.nativeWindow=hwnd;dd.surfaceWidth=64;dd.surfaceHeight=64;dd.vsync=false;dd.gpuHint=hint;
    std::string error;auto device=CreateDevice(Api::Vulkan,dd,error);
    if(!device||!device->SupportsCompute()){std::cerr<<error;return 1;}
    const std::string stage=argc>2?argv[2]:"compute";
    unsigned mode=stage=="compute"?0:stage=="fragment"?1:stage=="ubo"?2:stage=="nested"?3:stage=="mixed"?4:stage=="multi"?5:stage=="interleaved"?6:stage=="dependency"?7:99;
    if(mode==99)return 1;
    return run(*device,hint,mode)?0:1;
}
