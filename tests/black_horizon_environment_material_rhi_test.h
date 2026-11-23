#pragma once
// H0.2C.3B.2 mixed fragment resource layout: one RGBA8 Texture2D,
// one RGBA16F TextureCube and a real, descriptor-backed 256-byte UBO.
// GPU oracle exercises both resources in ONE draw, independent UBO
// snapshots in two draws and type/incomplete-layout rejection.
#include "rhi_test_common.h"
#include "../engine/shaders/black_horizon_sampled_sources.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace rhi_test {
inline bool VerifyEnvironmentMaterialBinding(
    black::rhi::IDevice& device,
    const black::rhi::PipelineDesc& baseDesc,
    black::rhi::SwapChainHandle swapChain,
    black::rhi::TextureHandle depth,
    black::rhi::BufferHandle indexBuffer,
    std::uint32_t surfaceW,std::uint32_t surfaceH,
    const float identity[16],
    const char* pixelSource,std::size_t pixelSourceSize,
    std::string& report,bool shuffledBindings=false) {
    using namespace black::rhi;
    report.clear();
    auto fail=[&](const char* reason) {
        if (report.empty())
            report=std::string(reason)+": "+device.LastError();
        return false;
    };
    const GraphicsResourceBindingV1 bindings[3] = {
        {shuffledBindings ? 7u : 3u,
         shuffledBindings ? GraphicsResourceKindV1::SampledTextureCube
                          : GraphicsResourceKindV1::SampledTexture2D,
         GraphicsResourceStageV1::Fragment},
        {5,GraphicsResourceKindV1::UniformBuffer,GraphicsResourceStageV1::Fragment},
        {shuffledBindings ? 3u : 7u,
         shuffledBindings ? GraphicsResourceKindV1::SampledTexture2D
                          : GraphicsResourceKindV1::SampledTextureCube,
         GraphicsResourceStageV1::Fragment}
    };
    const GraphicsResourceLayoutV1 layout{1,bindings,3};
    if (!IsGraphicsEnvironmentMaterialLayoutV1(layout) ||
        IsGraphicsTextureLightLayoutV1(layout))
        return fail("mixed graphics layout was not uniquely recognized");
    // Invalid permutations must not silently become accepted multi-resource layouts.
    const GraphicsResourceBindingV1 wrong[3] = {
        bindings[0],bindings[1],bindings[1]
    };
    const GraphicsResourceLayoutV1 duplicate{1,wrong,3};
    if (ValidateGraphicsResourceLayoutV1(duplicate) ||
        IsGraphicsEnvironmentMaterialLayoutV1(duplicate))
        return fail("duplicate mixed layout binding was accepted");
    auto wrongStage = bindings[0];
    wrongStage.stage=GraphicsResourceStageV1::Vertex;
    const GraphicsResourceBindingV1 badStages[3]={wrongStage,bindings[1],bindings[2]};
    const GraphicsResourceLayoutV1 vertexLayout{1,badStages,3};
    if (IsGraphicsEnvironmentMaterialLayoutV1(vertexLayout))
        return fail("fragment-only mixed layout accepted vertex texture");

    const auto shader = device.CreateShader(ShaderStage::Pixel,
        pixelSource,pixelSourceSize,"PSMain","ps_5_0");
    if (!shader) return fail("mixed texture/Cube pixel shader");
    PipelineDesc pipelineDesc=baseDesc;
    pipelineDesc.pixelShader=shader;
    pipelineDesc.depthTest=false;
    pipelineDesc.depthWrite=false;
    pipelineDesc.graphicsResourceLayoutV1=&layout;
    pipelineDesc.sampledColorTextureV1=false;
    const auto pipeline=device.CreatePipeline(pipelineDesc);
    if (!pipeline) return fail("mixed texture/Cube GPU pipeline");

    TextureDesc albedoDesc{};
    albedoDesc.width=surfaceW;
    albedoDesc.height=surfaceH;
    albedoDesc.format=TextureFormat::RGBA8_Unorm;
    albedoDesc.usage=static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
                     static_cast<std::uint16_t>(TextureUsage::Sampled);
    const auto albedo=device.CreateTexture(albedoDesc);
    TextureDesc cubeDesc{};
    cubeDesc.width=cubeDesc.height=64;
    cubeDesc.format=TextureFormat::RGBA16_Float;
    cubeDesc.dimension=TextureDimensionV1::Cube;
    cubeDesc.mipLevels=1;
    cubeDesc.usage=static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
                   static_cast<std::uint16_t>(TextureUsage::Sampled);
    const auto cube=device.CreateTexture(cubeDesc);
    TextureDesc cubeDepthDesc{};
    cubeDepthDesc.width=cubeDepthDesc.height=64;
    cubeDepthDesc.format=TextureFormat::Depth32_Float;
    cubeDepthDesc.usage=static_cast<std::uint16_t>(TextureUsage::DepthStencil);
    const auto cubeDepth=device.CreateTexture(cubeDepthDesc);

    std::array<ReferenceTriangle::Vertex,3> vertices{};
    for (std::size_t i=0;i<vertices.size();++i) {
        vertices[i]=ReferenceTriangle::vertices[i];
        vertices[i].color[0]=1.0f; // sample +X face, NOT center texel of 2D
        vertices[i].color[1]=0.0f;
        vertices[i].color[2]=0.0f;
    }
    BufferDesc vb{};
    vb.sizeBytes=sizeof(vertices);
    vb.usage=static_cast<std::uint16_t>(BufferUsage::Vertex);
    vb.residency=MemoryResidency::HostVisible;
    vb.initialData=vertices.data();
    const auto directionalVertices=device.CreateBuffer(vb);

    alignas(16) float leftWeights[64]={.25f,.5f};
    alignas(16) float rightWeights[64]={.75f,.25f};
    BufferDesc uniformDesc{};
    uniformDesc.sizeBytes=256;
    uniformDesc.usage=static_cast<std::uint16_t>(BufferUsage::Uniform);
    uniformDesc.residency=MemoryResidency::HostVisible;
    uniformDesc.initialData=leftWeights;
    const auto leftUniform=device.CreateBuffer(uniformDesc);
    uniformDesc.initialData=rightWeights;
    const auto rightUniform=device.CreateBuffer(uniformDesc);

    if (!albedo || !cube || !cubeDepth || !directionalVertices ||
        !leftUniform || !rightUniform)
        return fail("mixed environment/material GPU resources");

    const float albedoColor[4]={.25f,.5f,1.0f,1.0f};
    const float hdrFace[4]={4.0f,1.0f,.25f,1.0f};
    const float black[4]={0.0f,0.0f,0.0f,1.0f};
    const auto command=device.BeginCommandList();
    if (!command) return fail("mixed environment/material command list");
    if (!device.TransitionTexture(command,depth,TextureState::DepthAttachment) ||
        !device.TransitionTexture(command,albedo,TextureState::ColorAttachment) ||
        !device.BeginTextureRenderPass(command,albedo,depth,albedoColor))
        return fail("prepare albedo attachment");
    device.EndRenderPass(command);
    if (!device.TransitionTexture(command,albedo,TextureState::ShaderRead) ||
        !device.TransitionTexture(command,cubeDepth,TextureState::DepthAttachment) ||
        !device.TransitionTexture(command,cube,TextureState::ColorAttachment))
        return fail("prepare cube attachments");
    for (std::uint32_t face=0;face<6;++face) {
        if (!device.BeginTextureCubeFacePass(command,cube,cubeDepth,face,0,
                                            face==0?hdrFace:black))
            return fail("render HDR cubemap face");
        device.EndRenderPass(command);
    }
    if (!device.TransitionTexture(command,cube,TextureState::ShaderRead) ||
        !device.BeginRenderPass(command,swapChain,depth,black))
        return fail("prepare mixed resource destination render pass");
    device.SetViewport(command,surfaceW,surfaceH);
    device.SetPipeline(command,pipeline);
    device.BindVertexBuffer(command,directionalVertices,sizeof(ReferenceTriangle::Vertex));
    device.BindIndexBuffer(command,indexBuffer);

    float left[16]{},right[16]{};
    std::memcpy(left,identity,64);
    std::memcpy(right,identity,64);
    left[12]=-.55f;right[12]=.55f;
    device.SetPushConstants(command,left,64);
    if (device.BindGraphicsCubeV1(command,3,cube) ||
        device.BindGraphicsTexture2DV1(command,7,albedo) ||
        device.BindGraphicsCubeV1(command,7,albedo) ||
        device.BindGraphicsTexture2DV1(command,3,cube))
        return fail("mixed layout accepted wrong type/binding");
    if (!device.BindGraphicsTexture2DV1(command,3,albedo) ||
        !device.BindGraphicsUniformBufferV1(command,5,leftUniform))
        return fail("mixed left albedo and uniform binding");
    device.DrawIndexed(command,3);
    if (device.LastError().find("typed") == std::string::npos)
        return fail("incomplete mixed binding failed to reject draw");
    if (!device.BindGraphicsCubeV1(command,7,cube))
        return fail("mixed left Cube binding");
    device.DrawIndexed(command,3);

    device.SetPushConstants(command,right,64);
    // Stress immutable snapshots across a D3D12 1024-descriptor heap
    // boundary and several Vulkan 32-set descriptor-pool pages.
    // Old left draw MUST keep its original UBO+2D+Cube snapshot.
    for (int n=0;n<352;++n) {
        if (!device.BindGraphicsUniformBufferV1(command,5,
                                                (n & 1) ? rightUniform : leftUniform))
            return fail("mixed UBO snapshot during descriptor page growth");
        device.DrawIndexed(command,3);
    }
    if (!device.BindGraphicsUniformBufferV1(command,5,rightUniform))
        return fail("mixed right independent UBO snapshot");
    device.DrawIndexed(command,3);
    device.EndRenderPass(command);
    device.EndCommandList(command);
    const auto fence=device.Submit(command);
    // Emitted descriptors must keep owning GPU resources alive until
    // the exact owning submission completes, even after handle retirement.
    device.Destroy(cube);
    device.Destroy(rightUniform);
    if (!fence || !device.WaitForValue(fence))
        return fail("mixed environment/material GPU completion");

    std::vector<std::uint8_t> l,r;
    const auto y=surfaceH/2u;
    const bool leftRead=device.ReadSwapChainPixels(swapChain,
        surfaceW*24u/100u,y,1,1,l);
    const bool rightRead=device.ReadSwapChainPixels(swapChain,
        surfaceW*76u/100u,y,1,1,r);
    if (!leftRead || !rightRead || l.size()<3 || r.size()<3)
        return fail("mixed environment/material GPU pixel readback");
    // Same exact scene resources, different per-draw uniform snapshots:
    // left: Reinhard(.25*albedo + .5*HDR +X), expected ~172,98,70.
    // right: Reinhard(.75*albedo + .25*HDR +X), expected ~138,98,114.
    constexpr std::array<int,3> expectedLeft{172,98,70};
    constexpr std::array<int,3> expectedRight{138,98,114};
    bool pixelsMatch=true;
    for (unsigned channel=0;channel<3;++channel) {
        pixelsMatch &= std::abs(int(l[channel])-expectedLeft[channel])<=7;
        pixelsMatch &= std::abs(int(r[channel])-expectedRight[channel])<=7;
    }
    report=std::string(shuffledBindings ? "shuffled " : "ordered ") +
        "left="+std::to_string(l[0])+","+std::to_string(l[1])+","+
        std::to_string(l[2])+" right="+std::to_string(r[0])+","+
        std::to_string(r[1])+","+std::to_string(r[2]);
    if (!pixelsMatch) return false;
    if (!device.Present(swapChain)) return fail("mixed resource swapchain present");

    device.Destroy(albedo);
    device.Destroy(cubeDepth);
    device.Destroy(directionalVertices);
    device.Destroy(leftUniform);
    device.Destroy(pipeline);
    device.Destroy(shader);
    return true;
}
} // namespace rhi_test
