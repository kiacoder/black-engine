#pragma once
// H3.6B-004: actual sampled-D32 GPU pixel proof. Unlike an SRV creation
// smoke test, this verifies both depth writes and subsequent shader reads.
#include "rhi/rhi_device.h"
#include "rhi_test_common.h"
#include <string>
#include <vector>
#include <cstdint>

namespace rhi_test {
inline bool VerifySampledDepthGpu(
    black::rhi::IDevice& device,
    black::rhi::TextureHandle swapDepth,
    black::rhi::SwapChainHandle swapChain,
    black::rhi::PipelineHandle scenePipeline,
    black::rhi::PipelineHandle samplePipeline,
    black::rhi::BufferHandle vertices,
    black::rhi::BufferHandle indices,
    std::uint32_t w,std::uint32_t h,bool flipY,
    std::string& report) {
    using namespace black::rhi;
    if(!swapDepth||!swapChain||!scenePipeline||!samplePipeline||
       !vertices||!indices||!w||!h) {
        report="bad depth-sampling test fixture";return false;
    }
    TextureDesc colorDesc{};
    colorDesc.width=w;colorDesc.height=h;
    colorDesc.format=TextureFormat::RGBA8_Unorm;
    colorDesc.usage=static_cast<std::uint16_t>(TextureUsage::RenderTarget);
    const auto color=device.CreateTexture(colorDesc);
    if(!color){report="source color creation: "+device.LastError();return false;}
    TextureDesc depthDesc{};
    depthDesc.width=w;depthDesc.height=h;
    depthDesc.format=TextureFormat::Depth32_Float;
    depthDesc.usage=static_cast<std::uint16_t>(TextureUsage::DepthStencil) |
                    static_cast<std::uint16_t>(TextureUsage::Sampled);
    const auto sampledDepth=device.CreateTexture(depthDesc);
    if(!sampledDepth){
        report="sampled D32 creation: "+device.LastError();
        device.Destroy(color);return false;
    }
    constexpr float identity[16]={
       1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1
    };
    constexpr float clear[4]={0,0,0,1};
    bool ok=true;
    for(int drawScene=0;drawScene<2 && ok;++drawScene){
        const auto command=device.BeginCommandList();
        if(!command){report="begin command: "+device.LastError();ok=false;break;}
        ok=device.TransitionTexture(command,color,TextureState::ColorAttachment) &&
           device.TransitionTexture(command,sampledDepth,TextureState::DepthAttachment) &&
           device.BeginTextureRenderPass(command,color,sampledDepth,clear);
        if(ok) {
            device.SetViewport(command,w,h);
            if(drawScene) {
                device.SetPipeline(command,scenePipeline);
                device.SetPushConstants(command,identity,sizeof(identity));
                device.BindVertexBuffer(command,vertices,sizeof(ReferenceTriangle::Vertex));
                device.BindIndexBuffer(command,indices);
                device.DrawIndexed(command,3);
            }
            device.EndRenderPass(command);
            ok=device.TransitionTexture(command,sampledDepth,TextureState::ShaderRead) &&
               device.TransitionTexture(command,swapDepth,TextureState::DepthAttachment) &&
               device.BeginRenderPass(command,swapChain,swapDepth,clear);
        }
        if(ok) {
            device.SetViewport(command,w,h);
            device.SetPipeline(command,samplePipeline);
            device.SetPushConstants(command,identity,sizeof(identity));
            ok=device.BindSampledColorTextureV1(command,sampledDepth);
            if(ok) {
                device.BindVertexBuffer(command,vertices,sizeof(ReferenceTriangle::Vertex));
                device.BindIndexBuffer(command,indices);
                device.DrawIndexed(command,3);
            }
            device.EndRenderPass(command);
        }
        if(!ok) {
            report="depth sample pass setup: "+device.LastError();
            device.EndCommandList(command);
            break;
        }
        device.EndCommandList(command);
        const auto signal=device.Submit(command);
        ok=signal!=0 && device.WaitForValue(signal);
        if(!ok){report="GPU depth-sampling submit/fence: "+device.LastError();break;}
        std::uint32_t x=0,y=0;
        ReferenceTriangle::CentroidPixel(w,h,flipY,x,y);
        std::vector<std::uint8_t> rgba;
        ok=device.ReadSwapChainPixels(swapChain,x,y,1,1,rgba) && rgba.size()>=4;
        if(!ok){report="sampled-depth pixel readback: "+device.LastError();break;}
        const auto red=rgba[0];
        // Empty depth is exactly 1; a triangle at clip z=0 must produce 0.
        const bool expected=drawScene ? red<25 : red>230;
        report+="case "+std::to_string(drawScene)+": R="+
            std::to_string(red)+", G="+std::to_string(rgba[1])+
            ", B="+std::to_string(rgba[2])+"; ";
        ok=expected;
        if(!device.Present(swapChain)) {
            report+="present failed: "+device.LastError();
            ok=false;
        }
    }
    device.Destroy(sampledDepth);
    device.Destroy(color);
    return ok;
}
} // namespace rhi_test
