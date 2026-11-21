#pragma once
#include "rhi_test_common.h"
#include "../engine/black_horizon.h"
#include "../engine/black_horizon_gpu.h"
#include "../engine/black_horizon_normal.h"
#include "../engine/black_horizon_material.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace rhi_test {
// Independent CPU oracle: each GPU pixel must agree with EvaluateDirect to
// within 7 integer RGB8 counts. The triangle has constant +Z normals.
inline bool CheckBlackHorizonGgxMaterials(
    black::rhi::IDevice& device, black::rhi::SwapChainHandle swap,
    black::rhi::TextureHandle depth, black::rhi::PipelineHandle pipeline,
    black::rhi::BufferHandle vertices, black::rhi::BufferHandle indices,
    std::uint32_t width, std::uint32_t height, bool flipY, std::string& error) {
    using namespace black;
    constexpr float normalVertices[9]={0,0,1,0,0,1,0,0,1};
    rhi::BufferDesc desc{};
    desc.sizeBytes=sizeof(normalVertices);
    desc.usage=static_cast<std::uint16_t>(rhi::BufferUsage::Vertex);
    desc.residency=rhi::MemoryResidency::HostVisible;
    desc.initialData=normalVertices;
    const auto normalBuffer=device.CreateBuffer(desc);
    if(!normalBuffer){error="GGX normal buffer creation failed";return false;}
    horizon::DirectionalLight light{};
    light.directionToLight={0.3f,0,0.9539392f};
    light.illuminanceLux=2.0f; // Keep output under RGBA8 clipping.
    horizon::LightingEnvironment ambient{};
    horizon::GpuDirectionalLightingV1 gpuLight{};
    const horizon::Float3 view{0,0,1}, n{0,0,1};
    bool ok=horizon::PackDirectionalLightingV1(light,ambient,true,gpuLight);
    if(!ok)error="GGX lighting packing failed";
    horizon::GpuNormalMatrixV1 normalMatrix{};
    if(ok && !horizon::PackNormalMatrixV1(math::Identity(),normalMatrix)){
        error="GGX normal matrix packing failed";ok=false;
    }
    const horizon::Surface surfaces[]={
        {{0.6f,0.4f,0.2f},0.0f,0.20f},
        {{0.6f,0.4f,0.2f},0.0f,0.65f},
        {{0.6f,0.4f,0.2f},1.0f,0.25f},
        {{0.6f,0.4f,0.2f},1.0f,0.85f},
        {{0.6f,0.4f,0.2f},0.4f,0.48f},
    };
    constexpr float identity[16]={
        1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1
    };
    int observed[5][3]{};
    for(int frame=0;frame<5 && ok;++frame){
        horizon::GpuMaterialV1 material{};
        if(!horizon::PackMaterialV1(surfaces[frame],view,material)){
            error="GPU material packing failed";ok=false;break;
        }
        const auto command=device.BeginCommandList();
        if(!command){error="GGX begin: "+device.LastError();ok=false;break;}
        if(!device.BeginRenderPass(command,swap,depth,ReferenceTriangle::clearColor)){
            error="GGX render pass: "+device.LastError();ok=false;break;
        }
        device.SetViewport(command,width,height);
        device.SetPipeline(command,pipeline);
        device.SetPushConstants(command,identity,64);
        if(!device.SetDirectionalLightingV1(command,&gpuLight,sizeof(gpuLight)) ||
           !device.SetNormalMatrixV1(command,&normalMatrix,sizeof(normalMatrix)) ||
           !device.SetMaterialV1(command,&material,sizeof(material)) ||
           !device.BindNormalBuffer(command,normalBuffer,12)){
            error="GGX constant/buffer binding: "+device.LastError();ok=false;break;
        }
        device.BindVertexBuffer(command,vertices,sizeof(ReferenceTriangle::Vertex));
        device.BindIndexBuffer(command,indices);
        device.DrawIndexed(command,3);
        device.EndRenderPass(command);
        device.EndCommandList(command);
        const auto fence=device.Submit(command);
        if(!fence || !device.WaitForValue(fence)){
            error="GGX GPU fence: "+device.LastError();ok=false;break;
        }
        std::uint32_t x=0,y=0;
        ReferenceTriangle::CentroidPixel(width,height,flipY,x,y);
        std::vector<std::uint8_t> pixel;
        if(!device.ReadSwapChainPixels(swap,x,y,1,1,pixel) || pixel.size()<3){
            error="GGX pixel readback: "+device.LastError();ok=false;break;
        }
        const auto expected=horizon::EvaluateDirect(light,surfaces[frame],n,view);
        for(int channel=0;channel<3;++channel) {
            observed[frame][channel]=pixel[channel];
            const float target=std::clamp(expected[channel],0.0f,1.0f);
            const int rgb=static_cast<int>(std::lround(target*255.0f));
            if(std::abs(static_cast<int>(pixel[channel])-rgb)>7){
                error="GGX CPU/GPU mismatch case="+std::to_string(frame)+
                    " channel="+std::to_string(channel)+
                    " actual="+std::to_string(pixel[channel])+
                    " expected="+std::to_string(rgb);
                ok=false;
            }
        }
        if(!device.Present(swap)){
            error="GGX present: "+device.LastError();ok=false;break;
        }
    }
    // Fail if shader ignores material constants but happens to match one case.
    if(ok){
        int difference=0;
        for(int c=0;c<3;++c)
            difference+=std::abs(observed[0][c]-observed[3][c]);
        if(difference<25) {
            error="GGX material changes did not affect pixels";ok=false;
        }
    }
    device.Destroy(normalBuffer);
    return ok;
}
} // namespace rhi_test
