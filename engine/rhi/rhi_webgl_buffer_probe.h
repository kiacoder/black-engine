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
    if(!device.SupportsBufferUpdates()||device.SupportsInstanceStream()==webGL1||
       desc.surfaceWidth<8||desc.surfaceHeight<8||glGetError()!=GL_NO_ERROR)return -1;
    struct Resources {
        IDevice& d;
        BufferHandle vertices{},indices{},scratch{},uniform{},instances{};
        ShaderHandle vs{},fs{};
        PipelineHandle pipeline{};
        TextureHandle depth{};
        ~Resources(){
            d.Destroy(pipeline);d.Destroy(vs);d.Destroy(fs);d.Destroy(vertices);
            d.Destroy(indices);d.Destroy(scratch);d.Destroy(uniform);d.Destroy(instances);d.Destroy(depth);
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
    if(!webGL1) {
        // Four disjoint screen-space transforms; two runs start at records
        // 1 and 3. Record 0 must stay clear until an ordinary draw after
        // unbinding, proving firstInstance and default attribute restoration.
        const float xs[4]={-.70f,-.23f,.23f,.70f};
        float matrices[4][16]{};
        for(std::size_t i=0;i<4;++i) {
            matrices[i][0]=matrices[i][5]=.24f;
            matrices[i][10]=matrices[i][15]=1.f;
            matrices[i][12]=xs[i];
        }
        bd.sizeBytes=sizeof(matrices);bd.usage=static_cast<std::uint16_t>(BufferUsage::Vertex);
        bd.initialData=matrices;
        r.instances=device.CreateBuffer(bd);
        if(!r.instances)return -15;
        // Update one logical matrix field; this is the same streamed-buffer
        // transport the renderer's instance ring uses.
        const float scale=.26f;
        if(!device.UpdateBuffer(r.instances,3*64,&scale,sizeof(scale)))return -16;
        const auto cmd=device.BeginCommandList();
        if(!cmd||!device.BeginRenderPass(cmd,swap,r.depth,clear))return -17;
        device.SetViewport(cmd,width,height);device.SetPipeline(cmd,r.pipeline);
        device.SetPushConstants(cmd,identity,sizeof(identity));
        device.BindVertexBuffer(cmd,r.vertices,sizeof(Vertex));device.BindIndexBuffer(cmd,r.indices);
        device.BindInstanceBuffer(cmd,r.instances,64);
        device.DrawIndexedInstanced(cmd,3,2,1);
        device.DrawIndexedInstanced(cmd,3,1,3);
        auto at=[&](std::size_t i,bool drawn) {
            std::uint8_t px[4]{};
            const auto x=static_cast<GLint>((xs[i]+1.f)*.5f*width);
            glReadPixels(x,static_cast<GLint>(height/2),1,1,GL_RGBA,GL_UNSIGNED_BYTE,px);
            return glGetError()==GL_NO_ERROR&&px[3]>=240&&px[0]<=5&&px[2]<=5&&
                (drawn?px[1]>=240:px[1]<=5);
        };
        if(!at(0,false)||!at(1,true)||!at(2,true)||!at(3,true))return -18;
        // Out-of-range and bad-stride draws must not silently use record zero.
        device.DrawIndexedInstanced(cmd,3,2,3);
        if(device.LastError().find("instance range")==std::string::npos||!at(0,false))return -19;
        device.BindInstanceBuffer(cmd,r.instances,32);
        device.DrawIndexedInstanced(cmd,3,1,0);
        if(device.LastError().find("invalid WebGL2 draw count or stream")==std::string::npos||
           !at(0,false))return -20;
        // Rebind a valid stream, destroy it while selected, and require
        // generation validation rather than silently drawing record zero.
        device.BindInstanceBuffer(cmd,r.instances,64);
        device.DrawIndexedInstanced(cmd,3,1,3);
        const auto staleInstance=r.instances;
        device.Destroy(r.instances);r.instances={};
        device.DrawIndexedInstanced(cmd,3,1,0);
        if(device.LastError().find("invalid WebGL2 draw count or stream")==std::string::npos||
           !at(0,false))return -23;
        device.BindInstanceBuffer(cmd,staleInstance,64);
        if(device.LastError().find("invalid WebGL2 matrix stream")==std::string::npos)return -24;
        // Unbind to the canonical uniform WVP path, then fill only record 0.
        device.BindInstanceBuffer(cmd,{},0);
        device.SetPushConstants(cmd,matrices[0],sizeof(matrices[0]));
        device.DrawIndexed(cmd,3);
        if(!at(0,true)||!at(1,true)||!at(2,true)||!at(3,true))return -21;
        device.EndRenderPass(cmd);device.EndCommandList(cmd);
        if(!device.Submit(cmd))return -22;
    }
    return 1;
}
} // namespace black::rhi::detail
