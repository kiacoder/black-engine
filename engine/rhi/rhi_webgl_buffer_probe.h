#pragma once

// Included only after the backend's GLES platform header. A narrow, real
// rendered-pixel verification on the existing harness context; no new context.
#include "rhi_device.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace black::rhi::detail {

inline int VerifyWebGLBufferUpdates(IDevice& device, const DeviceDesc& desc,
                                    const char* vsSource, const char* fsSource, bool webGL1) {
    if(!device.SupportsBufferUpdates()||device.SupportsInstanceStream()||
       desc.surfaceWidth<8||desc.surfaceHeight<8||glGetError()!=GL_NO_ERROR)return -1;
    struct Resources {
        IDevice& d;
        BufferHandle vertices{},indices{},scratch{},uniform{};
        ShaderHandle vs{},fs{};
        PipelineHandle pipeline{};
        TextureHandle depth{};
        ~Resources(){
            d.Destroy(pipeline);d.Destroy(vs);d.Destroy(fs);d.Destroy(vertices);
            d.Destroy(indices);d.Destroy(scratch);d.Destroy(uniform);d.Destroy(depth);
        }
    } r{device};
    const auto swap=device.CreateSwapChain(desc);
    r.vs=device.CreateShader(ShaderStage::Vertex,vsSource,std::strlen(vsSource),"main",nullptr);
    r.fs=device.CreateShader(ShaderStage::Pixel,fsSource,std::strlen(fsSource),"main",nullptr);
    PipelineDesc pd{};pd.vertexShader=r.vs;pd.pixelShader=r.fs;
    pd.renderTargetFormats[0]=TextureFormat::RGBA8_Unorm;pd.depthFormat=TextureFormat::Depth32_Float;
    r.pipeline=device.CreatePipeline(pd);
    TextureDesc td{};td.width=desc.surfaceWidth;td.height=desc.surfaceHeight;
    td.format=TextureFormat::Depth32_Float;td.usage=static_cast<std::uint16_t>(TextureUsage::DepthStencil);
    r.depth=device.CreateTexture(td);
    if(!swap||!r.vs||!r.fs||!r.pipeline||!r.depth)return -2;
    struct Vertex {float position[3],color[3];};
    static_assert(sizeof(Vertex)==24);
    const Vertex initial[3]={{{-.8f,-.8f,0},{1,0,0}},{{.8f,-.8f,0},{1,0,0}},{{0,.8f,0},{1,0,0}}};
    BufferDesc bd{};bd.sizeBytes=sizeof(initial);bd.usage=static_cast<std::uint16_t>(BufferUsage::Vertex);
    bd.residency=MemoryResidency::HostVisible;bd.persistentMap=true;bd.initialData=initial;
    r.vertices=device.CreateBuffer(bd);
    r.scratch=device.CreateBuffer(bd);
    bd.usage=static_cast<std::uint16_t>(BufferUsage::Index);bd.sizeBytes=12;bd.initialData=nullptr;
    r.indices=device.CreateBuffer(bd); // three zero indices; no source needed
    if(!r.vertices||!r.indices||!r.scratch)return -3;
    if(!webGL1) {
        const std::uint8_t uniformInitial[15]={0,1,2,3,4,5,6,7,8,9,10,11,12,13,14};
        const std::uint8_t uniformPatch[5]={71,72,73,74,75};
        bd.sizeBytes=sizeof(uniformInitial);bd.initialData=uniformInitial;
        bd.usage=static_cast<std::uint16_t>(BufferUsage::Uniform);
        r.uniform=device.CreateBuffer(bd);
        if(!r.uniform||!device.UpdateBuffer(r.uniform,3,uniformPatch,sizeof(uniformPatch))||
           device.UpdateBuffer(r.uniform,14,uniformPatch,2))return -4;
        // The JS verifier intercepts this real update and independently reads
        // all 15 GPU bytes with WebGL2 getBufferSubData while bound.
    }
    const auto width=(std::min)(desc.surfaceWidth,64u),height=(std::min)(desc.surfaceHeight,64u);
    const float clear[4]={0,0,0,1};
    const float identity[16]={1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    auto pixelMatches=[&](int channel) {
        const auto cmd=device.BeginCommandList();
        if(!cmd||!device.BeginRenderPass(cmd,swap,r.depth,clear))return false;
        device.SetViewport(cmd,width,height);device.SetPipeline(cmd,r.pipeline);
        device.SetPushConstants(cmd,identity,sizeof(identity));
        device.BindVertexBuffer(cmd,r.vertices,sizeof(Vertex));device.BindIndexBuffer(cmd,r.indices);
        device.DrawIndexed(cmd,3);device.EndRenderPass(cmd);device.EndCommandList(cmd);
        if(!device.Submit(cmd))return false;
        std::uint8_t px[4]{};
        glReadPixels(static_cast<GLint>(width/2),static_cast<GLint>(height/2),1,1,GL_RGBA,GL_UNSIGNED_BYTE,px);
        if(glGetError()!=GL_NO_ERROR||px[3]<240)return false;
        for(int i=0;i<3;++i)if(i==channel?px[i]<240:px[i]>5)return false;
        return true;
    };
    if(!pixelMatches(-1))return -5; // null initial indices produce no triangle
    // Actual byte-level index patch selects the full red triangle. WebGL1
    // must translate this logical R32_UINT range into R16 storage.
    const std::uint8_t one=1,two=2;
    if(!device.UpdateBuffer(r.indices,4,&one,1)||!device.UpdateBuffer(r.indices,8,&two,1)||
       device.UpdateBuffer(r.indices,12,&two,1)||!pixelMatches(0))return -6;
    if(webGL1) {
        const std::uint8_t excessive=1;
        if(device.UpdateBuffer(r.indices,6,&excessive,1)||!pixelMatches(0))return -7;
    }
    // Real binding preservation: update a different VBO while the triangle
    // VBO is bound by the just-issued draw, and observe binding unchanged.
    GLint previous=0,after=0;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&previous);
    if(!device.UpdateBuffer(r.scratch,1,&one,1))return -8;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&after);
    if(previous!=after||glGetError()!=GL_NO_ERROR)return -9;
    const float green[3]={0,1,0};
    for(std::size_t i=0;i<3;++i)
        if(!device.UpdateBuffer(r.vertices,i*sizeof(Vertex)+offsetof(Vertex,color),green,sizeof(green)))return -10;
    if(!pixelMatches(1))return -11;
    const auto stale=r.scratch;
    device.Destroy(r.scratch);r.scratch={};
    if(device.UpdateBuffer(stale,0,&one,1))return -12;
    return 1;
}
} // namespace black::rhi::detail
