#pragma once
#include "rhi/rhi_device.h"
#include <array>
#include <cstring>
#include <initializer_list>
#include <utility>
namespace bvg_live {
using namespace black::rhi;
inline constexpr char receiverSource[]=
#include "../engine/shaders/generated/black_bvg_live_queue_receiver_source.h"
;
inline constexpr char resolveSource[]=
#include "../engine/shaders/generated/black_bvg_live_queue_resolve_source.h"
;
inline constexpr char resetSource[]=
#include "../engine/shaders/generated/black_bvg_live_queue_reset_source.h"
;
inline constexpr char classifySource[]=
#include "../engine/shaders/generated/black_bvg_live_queue_classify_source.h"
;
inline constexpr char prefixSource[]=
#include "../engine/shaders/generated/black_bvg_live_queue_prefix_source.h"
;
inline constexpr char scatterSource[]=
#include "../engine/shaders/generated/black_bvg_live_queue_scatter_source.h"
;
inline constexpr char traceSource[]=
#include "../engine/shaders/generated/black_bvg_live_queue_trace_source.h"
;
inline constexpr char directClassifySource[]=
#include "../engine/shaders/generated/black_bvg_live_queue_direct_classify_source.h"
;
inline constexpr char directTraceSource[]=
#include "../engine/shaders/generated/black_bvg_live_queue_direct_trace_source.h"
;
inline constexpr char fusedClassifySource[]=
#include "../engine/shaders/generated/black_bvg_live_queue_fused_classify_source.h"
;
inline constexpr char fusedTraceSource[]=
#include "../engine/shaders/generated/black_bvg_live_queue_fused_trace_source.h"
;
inline constexpr char parallelPrefixSource[]=
#include "../engine/shaders/generated/black_bvg_live_queue_parallel_prefix_source.h"
;
inline constexpr char compactClassifySource[]=
#include "../engine/shaders/generated/black_bvg_live_queue_compact_classify_source.h"
;
inline constexpr char compactScatterSource[]=
#include "../engine/shaders/generated/black_bvg_live_queue_compact_scatter_source.h"
;
inline constexpr char weightedClassifySource[]=
#include "../engine/shaders/generated/black_bvg_live_queue_weighted_classify_source.h"
;
inline constexpr char vectorTraceSource[]=
#include "../engine/shaders/generated/black_bvg_live_queue_vector_trace_source.h"
;
struct Queue {
    static constexpr unsigned buckets=2304;
    static_assert(buckets==256*9);
    struct B {BufferHandle h{};uint64_t size=0;};
    B pos,norm,key,hist,ids,args,result;
    ComputePipelineHandle reset{},classify{},prefix{},scatter{},trace{};
    unsigned pixels=0,capacity=0;bool direct=false,fused=false,compact=false,vectorGeometry=false;
    bool Init(IDevice& dev,unsigned w,unsigned h,bool overflowTest=false,bool directInput=false,bool fusedInput=false,bool compactInput=false,bool weighted=false,bool vectorInput=false){
        vectorGeometry=vectorInput;if(vectorGeometry&&!weighted)return false;
        if(weighted&&!compactInput)return false;
        compact=compactInput;if(compact&&!fusedInput)return false;fused=fusedInput;direct=directInput||fused;if(direct&&!dev.SupportsComputeSampledTexture2D())return false;
        if(!dev.SupportsCompute()||!dev.SupportsIndirectDispatch()||w%16||!w||!h||uint64_t(w)*h>2073600)return false;
        pixels=w*h;capacity=(pixels+(overflowTest?99u:3u))/(overflowTest?100u:4u);
        auto create=[&](uint64_t size,uint16_t usage){
            BufferDesc d{};d.sizeBytes=size;d.usage=usage;d.residency=MemoryResidency::DeviceLocal;
            return B{dev.CreateBuffer(d),size};
        };
        constexpr auto ro=uint16_t(BufferUsage::StorageReadOnly)|uint16_t(BufferUsage::CopyDestination);
        constexpr auto rw=uint16_t(BufferUsage::Storage)|uint16_t(BufferUsage::CopySource);
        if(!direct){pos=create(uint64_t(pixels)*16,ro);norm=create(pos.size,ro);}
        if(!compact)key=create(uint64_t(pixels)*4,rw);hist=create(buckets*4,rw);
        ids=create((uint64_t(capacity)+2)*4,rw);args=create(12,rw|uint16_t(BufferUsage::IndirectArgs));
        result=create(uint64_t(pixels)*4+uint64_t(capacity)*32,rw);
        auto pipe=[&](const char* src,std::initializer_list<StorageBufferAccess> access,bool images=false){
            auto sh=dev.CreateShader(ShaderStage::Compute,src,std::strlen(src),"main","comp");
            std::array<ComputeStorageBindingDesc,6> b{};unsigned i=0;
            for(auto a:access){b[i]={i,a,images&&(i==1||i==2)};++i;}
            auto p=sh?dev.CreateComputePipeline({sh,b.data(),i}):ComputePipelineHandle{};
            if(sh)dev.Destroy(sh);return p;
        };
        using A=StorageBufferAccess;
        auto fusedPipe=[&](const char* src,bool tracing){
            auto sh=dev.CreateShader(ShaderStage::Compute,src,std::strlen(src),"main","comp");
            std::array<ComputeStorageBindingDesc,9> b{};unsigned n=0;
            b[n++]={0,A::ReadOnly};b[n++]={1,A::ReadOnly,true};b[n++]={2,A::ReadOnly,true};
            b[n++]={3,tracing?A::ReadOnly:A::ReadWrite};b[n++]={4,A::ReadWrite};
            if(!tracing&&!compact)b[n++]={5,A::ReadWrite};
            b[n++]={6,A::ReadOnly,false,true};if(!tracing){b[n++]={7,A::ReadOnly,true};b[n++]={8,A::ReadOnly,true};}else if(vectorGeometry)b[n++]={7,A::ReadOnly};
            auto p=sh?dev.CreateComputePipeline({sh,b.data(),n}):ComputePipelineHandle{};if(sh)dev.Destroy(sh);return p;
        };
        reset=pipe(resetSource,{A::ReadWrite});
        classify=fused?fusedPipe(compact?(weighted?weightedClassifySource:compactClassifySource):fusedClassifySource,false):pipe(direct?directClassifySource:classifySource,{A::ReadOnly,A::ReadOnly,A::ReadOnly,A::ReadWrite,A::ReadWrite,A::ReadWrite},direct);
        prefix=pipe(compact?parallelPrefixSource:prefixSource,{A::ReadWrite,A::ReadWrite,A::ReadWrite});
        scatter=pipe(compact?compactScatterSource:scatterSource,{compact?A::ReadWrite:A::ReadOnly,A::ReadWrite,A::ReadWrite});
        trace=fused?fusedPipe(vectorGeometry?vectorTraceSource:fusedTraceSource,true):pipe(direct?directTraceSource:traceSource,{A::ReadOnly,A::ReadOnly,A::ReadOnly,A::ReadOnly,A::ReadWrite},direct);
        return (direct||(pos.h&&norm.h))&&(compact||key.h)&&hist.h&&ids.h&&args.h&&result.h&&reset&&classify&&prefix&&scatter&&trace;
    }
    bool Record(IDevice& dev,CommandListHandle cmd,B field,TextureHandle position,TextureHandle normal,unsigned pitch,bool inlineControl=false,B camera={},TextureHandle albedo={},TextureHandle raster={},bool profile=false,uint64_t geometryBytes=0){
        if(vectorGeometry&&(!geometryBytes||geometryBytes>field.size||geometryBytes%16))return false;
        using S=BufferState;
        auto to=[&](B b,S s){return dev.TransitionBuffer(cmd,b.h,s);};
        auto stage=[&](ComputePipelineHandle p,std::initializer_list<std::pair<B,S>> buffers,unsigned groups,GpuTimestampScope scope){
            if(profile&&!dev.BeginGpuTimestamp(cmd,scope))return false;
            for(auto [b,s]:buffers)if(b.h&&!to(b,s))return false;
            if(!dev.BindComputePipeline(cmd,p))return false;
            unsigned i=0;for(auto [b,s]:buffers){if(b.h){if(!dev.BindStorageBuffer(cmd,i,b.h,0,b.size))return false;}else if(!direct||(i!=1&&i!=2)||!dev.BindComputeSampledTexture2D(cmd,i,i==1?position:normal))return false;++i;}
            if(fused&&(p==classify||p==trace)){if(!dev.BindComputeUniformBuffer(cmd,6,camera.h))return false;if(p==classify&&(!dev.BindComputeSampledTexture2D(cmd,7,albedo)||!dev.BindComputeSampledTexture2D(cmd,8,raster)))return false;}
            if(vectorGeometry&&p==trace&&!dev.BindStorageBuffer(cmd,7,field.h,0,geometryBytes))return false;
            const bool ok=groups?dev.Dispatch(cmd,groups,1,1):dev.DispatchIndirect(cmd,args.h,0);
            return ok&&(!profile||dev.EndGpuTimestamp(cmd,scope));
        };
        const unsigned n=(pixels+63)/64;
        return (direct||(to(pos,S::CopyDestination)&&to(norm,S::CopyDestination)&&
            dev.CopyTextureToBuffer(cmd,position,pos.h,0,pitch)&&dev.CopyTextureToBuffer(cmd,normal,norm.h,0,pitch)))&&
            stage(reset,{{hist,S::StorageReadWrite}},(buckets+63)/64,GpuTimestampScope::BvgQueueReset)&&
            (compact?stage(classify,{{field,S::StorageRead},{pos,S::StorageRead},{norm,S::StorageRead},{result,S::StorageReadWrite},{hist,S::StorageReadWrite}},n,GpuTimestampScope::BvgQueueClassify):stage(classify,{{field,S::StorageRead},{pos,S::StorageRead},{norm,S::StorageRead},{key,S::StorageReadWrite},{hist,S::StorageReadWrite},{result,S::StorageReadWrite}},n,GpuTimestampScope::BvgQueueClassify))&&
            stage(prefix,{{hist,S::StorageReadWrite},{ids,S::StorageReadWrite},{args,S::StorageReadWrite}},1,GpuTimestampScope::BvgQueuePrefix)&&
            stage(scatter,{{compact?result:key,compact?S::StorageReadWrite:S::StorageRead},{hist,S::StorageReadWrite},{ids,S::StorageReadWrite}},n,GpuTimestampScope::BvgQueueScatter)&&
            (inlineControl||(to(args,S::IndirectArgument)&&stage(trace,{{field,S::StorageRead},{pos,S::StorageRead},{norm,S::StorageRead},{ids,S::StorageRead},{result,S::StorageReadWrite}},0,GpuTimestampScope::BvgQueueTrace)))&&
            to(result,S::FragmentStorageRead)&&to(field,S::FragmentStorageRead);
    }
};
}
