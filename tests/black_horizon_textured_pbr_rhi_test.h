#pragma once
// H1.0A: native GPU proof of GGX direct BRDF with sampled material texture
// and real normal stream. The result is first rendered into RGBA16F,
// then tone mapped by a separate postprocess pass to the RGBA8 swapchain.
// A CPU EvaluateDirect oracle independently verifies every material case.
#include "rhi_test_common.h"
#include "../engine/black_horizon_textured_pbr.h"
#include "../engine/black_horizon_normal.h"
#include "../engine/black_horizon_gpu.h"
#include "../engine/material_asset.h"
#include "../engine/shaders/black_horizon_textured_pbr_sources.h"
#include "../engine/shaders/black_horizon_matrix_sources.h"
#include "../engine/shaders/black_horizon_sampled_sources.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

namespace rhi_test {

inline bool VerifyTexturedPbrGpu(
    black::rhi::IDevice& device,
    const black::rhi::PipelineDesc& basePipeline,
    black::rhi::SwapChainHandle swapChain,
    black::rhi::TextureHandle depth,
    black::rhi::BufferHandle originalVertexBuffer,
    black::rhi::BufferHandle indexBuffer,
    std::uint32_t width, std::uint32_t height,
    const float identity[16],bool flipY,
    const char* normalVertexSource,std::size_t normalVertexBytes,
    const char* texturedPixelSource,std::size_t texturedPixelBytes,
    const char* tonePixelSource,std::size_t tonePixelBytes,
    std::string& report,bool withUv=false,bool withSrgb=false) {
    using namespace black::rhi;
    using namespace black::horizon;
    report.clear();
    auto fail=[&](const std::string& at) {
        report=at+": "+device.LastError();
        return false;
    };
    const GraphicsResourceBindingV1 legacyBindings[4] = {
        {3,GraphicsResourceKindV1::SampledTexture2D,GraphicsResourceStageV1::Fragment},
        {4,GraphicsResourceKindV1::SampledTexture2D,GraphicsResourceStageV1::Fragment},
        {5,GraphicsResourceKindV1::UniformBuffer,GraphicsResourceStageV1::Fragment},
        {7,GraphicsResourceKindV1::SampledTextureCube,GraphicsResourceStageV1::Fragment}
    };
    const GraphicsResourceBindingV1 sceneLitBindings[5] = {
        {3,GraphicsResourceKindV1::SampledTexture2D,GraphicsResourceStageV1::Fragment},
        {4,GraphicsResourceKindV1::SampledTexture2D,GraphicsResourceStageV1::Fragment},
        {5,GraphicsResourceKindV1::UniformBuffer,GraphicsResourceStageV1::Fragment},
        {7,GraphicsResourceKindV1::SampledTextureCube,GraphicsResourceStageV1::Fragment},
        {9,GraphicsResourceKindV1::UniformBuffer,GraphicsResourceStageV1::Fragment}
    };
    const GraphicsResourceLayoutV1 layout{
        1,withUv?sceneLitBindings:legacyBindings,withUv?5u:4u};
    if(withUv ? !IsGraphicsSceneLitPbrLayoutV1(layout)
              : !IsGraphicsPbrMaterialLayoutV1(layout))
        return fail("H1.0A/H1.0G layout validator");

    const auto normalShader=device.CreateShader(ShaderStage::Vertex,
        normalVertexSource,normalVertexBytes,"VSMain","vs_5_0");
    const auto materialShader=device.CreateShader(ShaderStage::Pixel,
        texturedPixelSource,texturedPixelBytes,"PSMain","ps_5_0");
    const auto toneShader=device.CreateShader(ShaderStage::Pixel,
        tonePixelSource,tonePixelBytes,"PSMain","ps_5_0");
    if(!normalShader || !materialShader || !toneShader)
        return fail("H1.0A native shader compilation");

    PipelineDesc materialDesc=basePipeline;
    materialDesc.vertexShader=normalShader;
    materialDesc.pixelShader=materialShader;
    materialDesc.renderTargetFormats[0]=TextureFormat::RGBA16_Float;
    materialDesc.depthTest=false;
    materialDesc.depthWrite=false;
    materialDesc.directionalLightingV1=false;
    materialDesc.normalStreamV1=true;
    materialDesc.texcoordStreamV1=withUv;
    materialDesc.normalMatrixV1=true;
    materialDesc.graphicsResourceLayoutV1=&layout;
    materialDesc.sampledColorTextureV1=false;
    const auto materialPipeline=device.CreatePipeline(materialDesc);
    PipelineDesc toneDesc=basePipeline;
    toneDesc.pixelShader=toneShader;
    toneDesc.depthTest=false;
    toneDesc.depthWrite=false;
    toneDesc.directionalLightingV1=false;
    toneDesc.normalStreamV1=false;
    toneDesc.normalMatrixV1=false;
    toneDesc.graphicsResourceLayoutV1=nullptr;
    toneDesc.sampledColorTextureV1=true;
    const auto tonePipeline=device.CreatePipeline(toneDesc);
    PipelineDesc patternDesc=basePipeline;
    patternDesc.depthTest=false;
    patternDesc.depthWrite=false;
    if(withSrgb)patternDesc.renderTargetFormats[0]=TextureFormat::RGBA8_SRGB;
    const auto patternPipeline=withUv?device.CreatePipeline(patternDesc):PipelineHandle{};
    if(!materialPipeline || !tonePipeline || (withUv && !patternPipeline))
        return fail("H1.0A HDR GGX + postprocess pipelines");

    TextureDesc albedoDesc{};
    albedoDesc.width=width;albedoDesc.height=height;
    albedoDesc.format=withSrgb?TextureFormat::RGBA8_SRGB:TextureFormat::RGBA8_Unorm;
    albedoDesc.usage=static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
                     static_cast<std::uint16_t>(TextureUsage::Sampled) |
                     static_cast<std::uint16_t>(withSrgb?TextureUsage::CopySource:TextureUsage::Sampled);
    const auto albedo=device.CreateTexture(albedoDesc);
    TextureDesc metallicRoughnessDesc{};
    metallicRoughnessDesc.width=width;
    metallicRoughnessDesc.height=height;
    metallicRoughnessDesc.format=TextureFormat::RGBA8_Unorm;
    metallicRoughnessDesc.usage=
        static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
        static_cast<std::uint16_t>(TextureUsage::Sampled);
    const auto metallicRoughness=device.CreateTexture(metallicRoughnessDesc);
    const std::uint32_t srgbRowPitch=(width*4u+255u)&~255u;
    BufferDesc srgbReadbackDesc{};
    srgbReadbackDesc.sizeBytes=static_cast<std::uint64_t>(srgbRowPitch)*height;
    srgbReadbackDesc.residency=MemoryResidency::Readback;
    srgbReadbackDesc.usage=static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    const auto srgbReadback=withSrgb?device.CreateBuffer(srgbReadbackDesc):BufferHandle{};
    TextureDesc environmentDesc{};
    environmentDesc.width=environmentDesc.height=64;
    environmentDesc.dimension=TextureDimensionV1::Cube;
    environmentDesc.mipLevels=1;
    environmentDesc.format=TextureFormat::RGBA16_Float;
    environmentDesc.usage=static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
                          static_cast<std::uint16_t>(TextureUsage::Sampled);
    const auto environment=device.CreateTexture(environmentDesc);
    TextureDesc cubeDepthDesc{};
    cubeDepthDesc.width=cubeDepthDesc.height=64;
    cubeDepthDesc.format=TextureFormat::Depth32_Float;
    cubeDepthDesc.usage=static_cast<std::uint16_t>(TextureUsage::DepthStencil);
    const auto cubeDepth=device.CreateTexture(cubeDepthDesc);
    TextureDesc hdrDesc{};
    hdrDesc.width=width;hdrDesc.height=height;
    hdrDesc.format=TextureFormat::RGBA16_Float;
    hdrDesc.usage=static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
                  static_cast<std::uint16_t>(TextureUsage::Sampled);
    const auto hdr=device.CreateTexture(hdrDesc);
    BufferDesc normalsDesc{};
    const std::array<float,9> normals={0,0,1,0,0,1,0,0,1};
    normalsDesc.sizeBytes=sizeof(normals);
    normalsDesc.residency=MemoryResidency::HostVisible;
    normalsDesc.usage=static_cast<std::uint16_t>(BufferUsage::Vertex);
    normalsDesc.initialData=normals.data();
    const auto normalBuffer=device.CreateBuffer(normalsDesc);

    std::array<ReferenceTriangle::Vertex,3> patternVertices{{
        ReferenceTriangle::vertices[0],ReferenceTriangle::vertices[1],
        ReferenceTriangle::vertices[2]}};
    for (auto& vertex : patternVertices) {
        vertex.color[0]=.2f;
        vertex.color[1]=.7f;
        vertex.color[2]=.1f;
    }
    BufferDesc patternBufferDesc{};
    patternBufferDesc.sizeBytes=sizeof(patternVertices);
    patternBufferDesc.residency=MemoryResidency::HostVisible;
    patternBufferDesc.usage=static_cast<std::uint16_t>(BufferUsage::Vertex);
    patternBufferDesc.initialData=patternVertices.data();
    const auto patternBuffer=withUv?device.CreateBuffer(patternBufferDesc):BufferHandle{};

    // One full-screen triangle. COLOR.r stores the validated exposure=1,
    // because the existing minimal postprocess vertex ABI is position/color.
    std::array<ReferenceTriangle::Vertex,3> fullScreen{};
    fullScreen[0].position[0]=-1.0f;fullScreen[0].position[1]=-1.0f;
    fullScreen[1].position[0]=3.0f;fullScreen[1].position[1]=-1.0f;
    fullScreen[2].position[0]=-1.0f;fullScreen[2].position[1]=3.0f;
    for(auto& vertex:fullScreen)vertex.color[0]=1.0f;
    BufferDesc screenDesc{};
    screenDesc.sizeBytes=sizeof(fullScreen);
    screenDesc.residency=MemoryResidency::HostVisible;
    screenDesc.usage=static_cast<std::uint16_t>(BufferUsage::Vertex);
    screenDesc.initialData=fullScreen.data();
    const auto screenVertices=device.CreateBuffer(screenDesc);
    const std::array<std::uint32_t,3> screenIndices{0u,1u,2u};
    BufferDesc indexDesc{};
    indexDesc.sizeBytes=sizeof(screenIndices);
    indexDesc.residency=MemoryResidency::HostVisible;
    indexDesc.usage=static_cast<std::uint16_t>(BufferUsage::Index);
    indexDesc.initialData=screenIndices.data();
    const auto screenIndex=device.CreateBuffer(indexDesc);
    if (!albedo || !metallicRoughness || !environment || !cubeDepth || !hdr || !normalBuffer ||
        (withUv && !patternBuffer) || (withSrgb && !srgbReadback) ||
        !screenVertices || !screenIndex)
        return fail("H1.0A GPU resource allocation");

    GpuNormalMatrixV1 normalMatrix{};
    if(!PackNormalMatrixV1(black::math::Identity(),normalMatrix))
        return fail("H1.0A identity normal matrix");

    // Exact finite RGBA8_UNORM fractions plus binary16-exact HDR cube.
    constexpr Float3 sampledAlbedo{.8f,.4f,.2f};
    constexpr Float3 sampledInside{.2f,.7f,.1f};
    constexpr Float3 sampledEnvironment{4.0f,1.0f,.25f};
    const float albedoClear[4]={.8f,.4f,.2f,1};
    const float environmentClear[4]={4,1,.25f,1};
    const float whiteMr[4]={1,1,1,1};
    const float black[4]={0,0,0,1};
    auto prepare=device.BeginCommandList();
    if(!prepare ||
       !device.TransitionTexture(prepare,depth,TextureState::DepthAttachment) ||
       !device.TransitionTexture(prepare,albedo,TextureState::ColorAttachment) ||
       !device.BeginTextureRenderPass(prepare,albedo,depth,albedoClear))
        return fail("H1.0A albedo creation/clear");
    if (withUv) {
        device.SetViewport(prepare,width,height);
        device.SetPipeline(prepare,patternPipeline);
        device.SetPushConstants(prepare,identity,64);
        device.BindVertexBuffer(prepare,patternBuffer,
                                sizeof(ReferenceTriangle::Vertex));
        device.BindIndexBuffer(prepare,indexBuffer);
        device.DrawIndexed(prepare,3);
    }
    device.EndRenderPass(prepare);
    if (withSrgb) {
        if (!device.TransitionTexture(prepare,albedo,TextureState::CopySource) ||
            !device.CopyTextureToBuffer(prepare,albedo,srgbReadback,0,srgbRowPitch) ||
            !device.TransitionBuffer(prepare,srgbReadback,BufferState::HostRead))
            return fail("H1.0B.2 sRGB stored-texel readback");
    }
    if(!device.TransitionTexture(prepare,albedo,TextureState::ShaderRead) ||
       !device.TransitionTexture(prepare,metallicRoughness,TextureState::ColorAttachment) ||
       !device.BeginTextureRenderPass(
            prepare,metallicRoughness,depth,whiteMr))
        return fail("H1.0C.3 white metallic-roughness fallback preparation");
    device.EndRenderPass(prepare);
    if(!device.TransitionTexture(
           prepare,metallicRoughness,TextureState::ShaderRead) ||
       !device.TransitionTexture(prepare,cubeDepth,TextureState::DepthAttachment) ||
       !device.TransitionTexture(prepare,environment,TextureState::ColorAttachment))
        return fail("H1.0A environment Cube transition");
    for (std::uint32_t face=0;face<6;++face) {
        if(!device.BeginTextureCubeFacePass(
            prepare,environment,cubeDepth,face,0,environmentClear))
            return fail("H1.0A HDR Cube face creation");
        device.EndRenderPass(prepare);
    }
    if(!device.TransitionTexture(prepare,environment,TextureState::ShaderRead))
        return fail("H1.0A Cube shader-read transition");
    device.EndCommandList(prepare);
    const auto prepFence=device.Submit(prepare);
    if(!prepFence || !device.WaitForValue(prepFence))
        return fail("H1.0A GPU source texture preparation");
    if (withSrgb) {
        std::array<std::uint8_t,4> encoded{};
        const std::uint64_t offset=static_cast<std::uint64_t>(height/2u)*srgbRowPitch+
            static_cast<std::uint64_t>(width/2u)*4u;
        if(!device.ReadBuffer(srgbReadback,offset,encoded.data(),4))
            return fail("H1.0B.2 read raw sRGB framebuffer bytes");
        if(std::abs(int(encoded[0])-124)>2 ||
           std::abs(int(encoded[1])-218)>2 ||
           std::abs(int(encoded[2])-89)>2) {
            report="H1.0B.2 sRGB encode mismatch raw="+
                std::to_string(encoded[0])+","+std::to_string(encoded[1])+","+
                std::to_string(encoded[2]);
            return false;
        }
        device.Destroy(srgbReadback);
    }

    DirectionalLight light{};
    light.directionToLight={.3f,0.0f,.9539392f};
    light.color={1.0f,.9f,.8f};
    light.illuminanceLux=10.0f;

    struct Case {
        float metal;
        float rough;
        float env;
        Float3 view;
        float intensity;
    };
    const std::array<Case,8> cases{{
        {0.0f,.5f,0,{0,0,1},10},
        {1.0f,.5f,0,{0,0,1},10},
        {0.0f,.18f,0,{0,0,1},10},
        {0.0f,.85f,0,{0,0,1},10},
        {.4f,.45f,0,{.6f,0,.8f},10},
        {.2f,.4f,.3f,{0,0,1},10},
        {0.0f,.5f,0,{0,0,1},35},
        {0.0f,.5f,0,{0,0,1},10}, // UV0 corner with same light as case0
    }};

    std::array<std::array<int,3>,8> pixels{};
    for (std::size_t c=0;c<cases.size();++c) {
        const auto& current=cases[c];
        light.illuminanceLux=current.intensity;
        // The half-vector needs to fall near the surface normal for
        // roughness-dependent GGX highlight width to be measurable.
        light.directionToLight=(c==2 || c==3)
            ? Float3{0.0f,0.0f,1.0f}
            : Float3{.3f,0.0f,.9539392f};
        TexturedPbrMaterialV1 m{};
        m.baseColorFactor={.75f,.5f,1.0f};
        m.metallic=current.metal;
        m.perceptualRoughness=current.rough;
        m.diagnosticEnvironmentWeight=current.env;
        GpuTexturedPbrV1 parameters{};
        if(!PackTexturedPbrV1(m,light,current.view,parameters))
            return fail("H1.0A material UBO pack");
        BufferDesc uboDesc{};
        uboDesc.sizeBytes=sizeof(parameters);
        uboDesc.residency=MemoryResidency::HostVisible;
        uboDesc.usage=static_cast<std::uint16_t>(BufferUsage::Uniform);
        uboDesc.initialData=&parameters;
        const auto ubo=device.CreateBuffer(uboDesc);
        if(!ubo)return fail("H1.0A material UBO creation");

        GpuDirectionalLightingV1 gpuSceneLight{};
        std::array<std::uint8_t,256> sceneLightBytes{};
        BufferHandle sceneLightUbo{};
        if(withUv) {
            LightingEnvironment sceneEnvironment{};
            if(!PackDirectionalLightingV1(
                    light,sceneEnvironment,true,gpuSceneLight))
                return fail("H1.0G Scene-light UBO pack");
            std::memcpy(
                sceneLightBytes.data(),&gpuSceneLight,sizeof(gpuSceneLight));
            BufferDesc sceneLightDesc{};
            sceneLightDesc.sizeBytes=sceneLightBytes.size();
            sceneLightDesc.residency=MemoryResidency::HostVisible;
            sceneLightDesc.usage=
                static_cast<std::uint16_t>(BufferUsage::Uniform);
            sceneLightDesc.initialData=sceneLightBytes.data();
            sceneLightUbo=device.CreateBuffer(sceneLightDesc);
            if(!sceneLightUbo)
                return fail("H1.0G Scene-light UBO creation");
        }
        // MeshData::texcoords0 is a vertex-aligned float2 sidecar. The
        // test places every vertex at a specific UV to distinguish the
        // center of the texture from an untouched outer corner.
        const float uvValue=(withUv && c==7) ? .025f : .5f;
        const std::array<float,6> uvs{
            uvValue,uvValue,uvValue,uvValue,uvValue,uvValue};
        BufferDesc uvDesc{};
        uvDesc.sizeBytes=sizeof(uvs);
        uvDesc.residency=MemoryResidency::HostVisible;
        uvDesc.usage=static_cast<std::uint16_t>(BufferUsage::Vertex);
        uvDesc.initialData=uvs.data();
        const auto uvBuffer=withUv?device.CreateBuffer(uvDesc):BufferHandle{};
        if(withUv && !uvBuffer)return fail("H1.0B.1 UV0 buffer creation");
        const auto cmd=device.BeginCommandList();
        if(!cmd ||
           !device.TransitionTexture(cmd,depth,TextureState::DepthAttachment) ||
           !device.TransitionTexture(cmd,hdr,TextureState::ColorAttachment) ||
           !device.BeginTextureRenderPass(cmd,hdr,depth,black))
            return fail("H1.0A HDR material pass");
        device.SetViewport(cmd,width,height);
        device.SetPipeline(cmd,materialPipeline);
        if(withUv) {
            // A stale slot-3 binding from another pipeline must not
            // satisfy the opt-in UV0 vertex-stream contract.
            device.DrawIndexed(cmd,3);
            if(device.LastError().find("UV0")==std::string::npos)
                return fail("H1.0B.1 accepted draw with missing UV0 buffer");
        }
        device.SetPushConstants(cmd,identity,64);
        if(!device.SetNormalMatrixV1(cmd,&normalMatrix,sizeof(normalMatrix)) ||
           !device.BindNormalBuffer(cmd,normalBuffer,12) ||
           (withUv && !device.BindTexcoordBufferV1(cmd,uvBuffer,8)) ||
           !device.BindGraphicsTexture2DV1(cmd,3,albedo) ||
           !device.BindGraphicsTexture2DV1(cmd,4,metallicRoughness) ||
           !device.BindGraphicsCubeV1(cmd,7,environment) ||
           !device.BindGraphicsUniformBufferV1(cmd,5,ubo) ||
           (withUv && !device.BindGraphicsUniformBufferV1(
               cmd,9,sceneLightUbo)))
            return fail("H1.0A/H1.0G typed material+Cube+Scene-light binding");
        device.BindVertexBuffer(cmd,originalVertexBuffer,
                                sizeof(ReferenceTriangle::Vertex));
        device.BindIndexBuffer(cmd,indexBuffer);
        device.DrawIndexed(cmd,3);
        device.EndRenderPass(cmd);
        if(!device.TransitionTexture(cmd,hdr,TextureState::ShaderRead) ||
           !device.BeginRenderPass(cmd,swapChain,depth,black))
            return fail("H1.0A tone-map pass");
        device.SetViewport(cmd,width,height);
        device.SetPipeline(cmd,tonePipeline);
        device.SetPushConstants(cmd,identity,64);
        device.BindVertexBuffer(cmd,screenVertices,
                                sizeof(ReferenceTriangle::Vertex));
        device.BindIndexBuffer(cmd,screenIndex);
        if(!device.BindSampledColorTextureV1(cmd,hdr))
            return fail("H1.0A sample HDR material color");
        device.DrawIndexed(cmd,3);
        device.EndRenderPass(cmd);
        device.EndCommandList(cmd);
        const auto fence=device.Submit(cmd);
        device.Destroy(ubo); // descriptor references it until this fence.
        if(withUv)device.Destroy(sceneLightUbo);
        if(withUv)device.Destroy(uvBuffer); // in-flight geometry retirement
        if(!fence || !device.WaitForValue(fence))
            return fail("H1.0A GPU material submission/fence");
        std::uint32_t x=0,y=0;
        ReferenceTriangle::CentroidPixel(width,height,flipY,x,y);
        std::vector<std::uint8_t> actual;
        if(!device.ReadSwapChainPixels(swapChain,x,y,1,1,actual) ||
           actual.size()<3)
            return fail("H1.0A HDR tone-map GPU pixel readback");
        const Float3 sourceColor=withUv && c!=7
            ? sampledInside : sampledAlbedo;
        const auto direct=EvaluateTexturedPbrV1(m,light,current.view,
            Float3{0,0,1},sourceColor,sampledEnvironment);
        for(int channel=0;channel<3;++channel) {
            const float linear=direct[channel];
            const int expected=static_cast<int>(
                std::lround(255.0f*linear/(1.0f+linear)));
            pixels[c][channel]=actual[channel];
            if(std::abs(int(actual[channel])-expected)>7) {
                report="H1.0A GPU/CPU mismatch case="+std::to_string(c)+
                    " channel="+std::to_string(channel)+
                    " pixel="+std::to_string(actual[channel])+
                    " expected="+std::to_string(expected)+
                    " HDR="+std::to_string(linear);
                return false;
            }
        }
        if(!device.Present(swapChain))return fail("H1.0A presentation");
    }

    // Cases must measure distinct material behavior. The CPU oracle alone
    // is insufficient; the GPU must also visibly respond.
    auto distance=[&](int a,int b) {
        int d=0;
        for(int i=0;i<3;++i)d+=std::abs(pixels[a][i]-pixels[b][i]);
        return d;
    };
    {
        std::ostringstream out;
        for(std::size_t i=0;i<pixels.size();++i) {
            out<<" case"<<i<<"=("<<pixels[i][0]<<","
               <<pixels[i][1]<<","<<pixels[i][2]<<")";
        }
        out<<" deltas="<<distance(0,1)<<","<<distance(2,3)<<","
           <<distance(0,4)<<","<<distance(0,5)<<","<<distance(0,6);
        report=out.str();
    }
    if(distance(0,1)<8 || distance(2,3)<8 ||
       distance(0,4)<8 || distance(0,5)<8 || distance(0,6)<8 ||
       (withUv && distance(0,7)<8))
        return false;

    device.Destroy(albedo);
    device.Destroy(metallicRoughness);
    device.Destroy(environment);
    device.Destroy(cubeDepth);
    device.Destroy(hdr);
    device.Destroy(normalBuffer);
    if(withUv){device.Destroy(patternBuffer);device.Destroy(patternPipeline);}
    device.Destroy(screenVertices);
    device.Destroy(screenIndex);
    device.Destroy(materialPipeline);
    device.Destroy(tonePipeline);
    device.Destroy(normalShader);
    device.Destroy(materialShader);
    device.Destroy(toneShader);
    return true;
}

// Optional test-only handoff for a fence-resident BSX page plan.
struct PbrResidentPageProbeV1 {
    black::rhi::BufferHandle packed{},indirect{},countBuffer{};
    std::array<std::uint64_t,5> offsets{},bytes{};
    std::uint32_t drawCount=0;
};
struct PbrResidentGeometryProbeV1 {
    black::rhi::BufferHandle normals{},uv{},tangent{};
    std::uint32_t indexCount=0;
    std::vector<PbrResidentPageProbeV1> pages;
};

inline bool VerifyVaryingUvGpu(
    black::rhi::IDevice& device,
    const black::rhi::PipelineDesc& basePipeline,
    black::rhi::SwapChainHandle swapChain,
    black::rhi::TextureHandle depth,
    black::rhi::BufferHandle vertexBuffer,
    black::rhi::BufferHandle indexBuffer,
    std::uint32_t width,std::uint32_t height,
    const float identity[16],bool flipY,
    const char* normalVertexSource,std::size_t normalVertexBytes,
    const char* texturedPixelSource,std::size_t texturedPixelBytes,
    const char* tonePixelSource,std::size_t tonePixelBytes,
    std::string& report,bool mapped=false,bool packedSidecars=false,
    std::vector<std::uint8_t>* renderedFrame=nullptr,
    const PbrResidentGeometryProbeV1* residentGeometry=nullptr,bool countDraws=false) {
    using namespace black::rhi;
    using namespace black::horizon;
    report.clear();
    auto fail=[&](const std::string& at) {
        report=at+": "+device.LastError();
        return false;
    };
    if(packedSidecars&&!device.SupportsMaterialVertexBufferRangesV1())return fail("packed sidecar capability");
    const bool resident=residentGeometry&&packedSidecars;
    if(resident&&residentGeometry->pages.empty())return fail("resident page plan empty");

    const GraphicsResourceBindingV1 bindings[6] = {
        {3,GraphicsResourceKindV1::SampledTexture2D,GraphicsResourceStageV1::Fragment},
        {4,GraphicsResourceKindV1::SampledTexture2D,GraphicsResourceStageV1::Fragment},
        {5,GraphicsResourceKindV1::UniformBuffer,GraphicsResourceStageV1::Fragment},
        {7,GraphicsResourceKindV1::SampledTextureCube,GraphicsResourceStageV1::Fragment},
        {9,GraphicsResourceKindV1::UniformBuffer,GraphicsResourceStageV1::Fragment},
        {6,GraphicsResourceKindV1::SampledTexture2D,GraphicsResourceStageV1::Fragment}
    };
    const GraphicsResourceLayoutV1 layout{1,bindings,mapped?6u:5u};
    if(!IsGraphicsSceneLitPbrLayoutV1(layout))
        return fail("H1.0G varying-UV Scene-light layout");
    const auto vs=device.CreateShader(ShaderStage::Vertex,normalVertexSource,
        normalVertexBytes,"VSMain","vs_5_0");
    const auto ps=device.CreateShader(ShaderStage::Pixel,texturedPixelSource,
        texturedPixelBytes,"PSMain","ps_5_0");
    const auto tonePs=device.CreateShader(ShaderStage::Pixel,tonePixelSource,
        tonePixelBytes,"PSMain","ps_5_0");
    if(!vs || !ps || !tonePs)return fail("H1.0B.4 varying-UV shaders");

    PipelineDesc materialDesc=basePipeline;
    materialDesc.vertexShader=vs;
    materialDesc.pixelShader=ps;
    materialDesc.renderTargetFormats[0]=TextureFormat::RGBA16_Float;
    materialDesc.depthTest=false;
    materialDesc.depthWrite=false;
    materialDesc.directionalLightingV1=false;
    materialDesc.normalStreamV1=true;
    materialDesc.texcoordStreamV1=true;
    materialDesc.normalMatrixV1=!mapped;
    materialDesc.tangentStreamV1=mapped;
    materialDesc.tangentFrameV1=mapped;
    materialDesc.materialV1=false;
    materialDesc.graphicsResourceLayoutV1=&layout;
    materialDesc.sampledColorTextureV1=false;
    const auto materialPipeline=device.CreatePipeline(materialDesc);

    PipelineDesc toneDesc=basePipeline;
    toneDesc.pixelShader=tonePs;
    toneDesc.depthTest=false;
    toneDesc.depthWrite=false;
    toneDesc.directionalLightingV1=false;
    toneDesc.normalStreamV1=false;
    toneDesc.texcoordStreamV1=false;
    toneDesc.normalMatrixV1=false;
    toneDesc.materialV1=false;
    toneDesc.graphicsResourceLayoutV1=nullptr;
    toneDesc.sampledColorTextureV1=true;
    const auto tonePipeline=device.CreatePipeline(toneDesc);
    if(!materialPipeline || !tonePipeline)
        return fail("H1.0B.4 varying-UV pipelines");

    // Two deliberately distant linear colors. At the centroid, the
    // perspective-correct UV is the average of all three vertex UVs because
    // identity WVP gives every reference vertex the same clip-space w.
    constexpr std::array<std::uint8_t,8> texels{{
        51,179,26,255, 204,102,51,255
    }};
    constexpr std::uint32_t textureRowPitch=256;
    std::array<std::uint8_t,textureRowPitch> uploadBytes{};
    std::memcpy(uploadBytes.data(),texels.data(),texels.size());
    BufferDesc uploadDesc{};
    uploadDesc.sizeBytes=uploadBytes.size();
    uploadDesc.residency=MemoryResidency::HostVisible;
    uploadDesc.usage=static_cast<std::uint16_t>(BufferUsage::CopySource);
    uploadDesc.initialData=uploadBytes.data();
    const auto upload=device.CreateBuffer(uploadDesc);
    TextureDesc albedoDesc{};
    albedoDesc.width=2;albedoDesc.height=1;
    albedoDesc.format=TextureFormat::RGBA8_Unorm;
    albedoDesc.usage=static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
                     static_cast<std::uint16_t>(TextureUsage::Sampled) |
                     static_cast<std::uint16_t>(TextureUsage::CopyDestination);
    const auto albedo=device.CreateTexture(albedoDesc);
    TextureDesc metallicRoughnessDesc{};
    metallicRoughnessDesc.width=width;
    metallicRoughnessDesc.height=height;
    metallicRoughnessDesc.format=TextureFormat::RGBA8_Unorm;
    metallicRoughnessDesc.usage=
        static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
        static_cast<std::uint16_t>(TextureUsage::Sampled);
    const auto metallicRoughness=device.CreateTexture(metallicRoughnessDesc);
    const auto mappedNormal=mapped?device.CreateTexture(metallicRoughnessDesc):TextureHandle{};

    TextureDesc envDesc{};
    envDesc.width=envDesc.height=1;
    envDesc.dimension=TextureDimensionV1::Cube;
    envDesc.mipLevels=1;
    envDesc.format=TextureFormat::RGBA16_Float;
    envDesc.usage=static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
                  static_cast<std::uint16_t>(TextureUsage::Sampled);
    const auto environment=device.CreateTexture(envDesc);
    TextureDesc cubeDepthDesc{};
    cubeDepthDesc.width=cubeDepthDesc.height=1;
    cubeDepthDesc.format=TextureFormat::Depth32_Float;
    cubeDepthDesc.usage=static_cast<std::uint16_t>(TextureUsage::DepthStencil);
    const auto cubeDepth=device.CreateTexture(cubeDepthDesc);

    TextureDesc hdrDesc{};
    hdrDesc.width=width;hdrDesc.height=height;
    hdrDesc.format=TextureFormat::RGBA16_Float;
    hdrDesc.usage=static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
                  static_cast<std::uint16_t>(TextureUsage::Sampled);
    const auto hdr=device.CreateTexture(hdrDesc);

    const std::array<float,9> normals{0,0,1,0,0,1,0,0,1};
    BufferDesc normalDesc{};
    normalDesc.sizeBytes=sizeof(normals);
    normalDesc.residency=MemoryResidency::HostVisible;
    normalDesc.usage=static_cast<std::uint16_t>(BufferUsage::Vertex);
    normalDesc.initialData=normals.data();
    const auto normalBuffer=device.CreateBuffer(normalDesc);

    // No vertex has the centroid U=11/30 (~0.3667), so flat/stale UV binding
    // cannot accidentally match the interpolated reference value.
    constexpr std::array<float,6> uvs{{
        .2f,.5f, .8f,.5f, .1f,.5f
    }};
    BufferDesc uvDesc{};
    uvDesc.sizeBytes=sizeof(uvs);
    uvDesc.residency=MemoryResidency::HostVisible;
    uvDesc.usage=static_cast<std::uint16_t>(BufferUsage::Vertex);
    uvDesc.initialData=uvs.data();
    const auto uvBuffer=device.CreateBuffer(uvDesc);
    constexpr std::array<float,12> tangents{0,1,0,1,0,1,0,1,0,1,0,1};
    BufferDesc tangentDesc{};tangentDesc.sizeBytes=sizeof(tangents);tangentDesc.usage=static_cast<std::uint16_t>(BufferUsage::Vertex);
    tangentDesc.residency=MemoryResidency::HostVisible;tangentDesc.initialData=tangents.data();
    const auto tangentBuffer=mapped?device.CreateBuffer(tangentDesc):BufferHandle{};
    constexpr std::uint64_t normalOffset=256,tangentOffset=512,uvOffset=768;
    std::array<std::uint8_t,1024> page{};
    std::memcpy(page.data()+normalOffset,normals.data(),sizeof(normals));
    std::memcpy(page.data()+tangentOffset,tangents.data(),sizeof(tangents));
    std::memcpy(page.data()+uvOffset,uvs.data(),sizeof(uvs));
    BufferDesc pageDesc{};pageDesc.sizeBytes=page.size();pageDesc.initialData=page.data();
    pageDesc.usage=static_cast<std::uint16_t>(BufferUsage::Vertex)|static_cast<std::uint16_t>(BufferUsage::StorageReadOnly);
    pageDesc.residency=MemoryResidency::DeviceLocal;
    const auto packed=packedSidecars&&!resident?device.CreateBuffer(pageDesc):BufferHandle{};

    std::array<ReferenceTriangle::Vertex,3> fullScreen{};
    fullScreen[0].position[0]=-1;fullScreen[0].position[1]=-1;
    fullScreen[1].position[0]=3;fullScreen[1].position[1]=-1;
    fullScreen[2].position[0]=-1;fullScreen[2].position[1]=3;
    for(auto& v:fullScreen)v.color[0]=1;
    BufferDesc screenDesc{};
    screenDesc.sizeBytes=sizeof(fullScreen);
    screenDesc.residency=MemoryResidency::HostVisible;
    screenDesc.usage=static_cast<std::uint16_t>(BufferUsage::Vertex);
    screenDesc.initialData=fullScreen.data();
    const auto screenVertices=device.CreateBuffer(screenDesc);
    const std::array<std::uint32_t,3> screenIndices{0,1,2};
    BufferDesc screenIndexDesc{};
    screenIndexDesc.sizeBytes=sizeof(screenIndices);
    screenIndexDesc.residency=MemoryResidency::HostVisible;
    screenIndexDesc.usage=static_cast<std::uint16_t>(BufferUsage::Index);
    screenIndexDesc.initialData=screenIndices.data();
    const auto screenIndex=device.CreateBuffer(screenIndexDesc);

    DirectionalLight light{};
    light.directionToLight={.3f,0,.9539392f};
    light.color={1,.9f,.8f};
    light.illuminanceLux=10;
    TexturedPbrMaterialV1 material{};
    material.baseColorFactor={.75f,.5f,1};
    material.metallic=0;
    material.perceptualRoughness=.5f;
    material.diagnosticEnvironmentWeight=0;
    GpuTexturedPbrV1 gpuMaterial{};
    GpuNormalMatrixV1 normalMatrix{};
    GpuTangentFrameV1 tangentFrame{};
    GpuDirectionalLightingV1 gpuSceneLight{};
    LightingEnvironment sceneEnvironment{};
    if(!PackTexturedPbrV1(material,light,{0,0,1},gpuMaterial) ||
       !PackNormalMatrixV1(black::math::Identity(),normalMatrix) ||
       (mapped&&!PackTangentFrameV1(black::math::Identity(),tangentFrame)) ||
       !PackDirectionalLightingV1(
           light,sceneEnvironment,true,gpuSceneLight))
        return fail("H1.0B.4/H1.0G varying-UV CPU pack");
    BufferDesc uboDesc{};
    uboDesc.sizeBytes=sizeof(gpuMaterial);
    uboDesc.residency=MemoryResidency::HostVisible;
    uboDesc.usage=static_cast<std::uint16_t>(BufferUsage::Uniform);
    uboDesc.initialData=&gpuMaterial;
    const auto ubo=device.CreateBuffer(uboDesc);
    std::array<std::uint8_t,256> sceneLightBytes{};
    std::memcpy(
        sceneLightBytes.data(),&gpuSceneLight,sizeof(gpuSceneLight));
    BufferDesc sceneLightDesc{};
    sceneLightDesc.sizeBytes=sceneLightBytes.size();
    sceneLightDesc.residency=MemoryResidency::HostVisible;
    sceneLightDesc.usage=
        static_cast<std::uint16_t>(BufferUsage::Uniform);
    sceneLightDesc.initialData=sceneLightBytes.data();
    const auto sceneLightUbo=device.CreateBuffer(sceneLightDesc);
    if(!upload || !albedo || !metallicRoughness || !environment ||
       !cubeDepth || !hdr || !normalBuffer || !uvBuffer ||
       !screenVertices || !screenIndex || !ubo || !sceneLightUbo ||
       (mapped&&(!mappedNormal||!tangentBuffer)) || (packedSidecars&&!resident&&!packed))
        return fail("H1.0B.4/H1.0G varying-UV resources");

    const float black[4]={0,0,0,1};
    const float whiteMr[4]={1,1,1,1};
    auto prepare=device.BeginCommandList();
    if(!prepare ||
       !device.TransitionTexture(prepare,albedo,TextureState::CopyDestination) ||
       !device.CopyBufferToTexture2DV1(
            prepare,upload,0,textureRowPitch,albedo) ||
       !device.TransitionTexture(prepare,albedo,TextureState::ShaderRead) ||
       !device.TransitionTexture(prepare,depth,TextureState::DepthAttachment) ||
       !device.TransitionTexture(
            prepare,metallicRoughness,TextureState::ColorAttachment) ||
       !device.BeginTextureRenderPass(
            prepare,metallicRoughness,depth,whiteMr))
        return fail("H1.0C.3 varying-UV white metallic-roughness fallback");
    device.EndRenderPass(prepare);
    if(mapped){
        const float tangentColor[4]={204.f/255.f,128.f/255.f,230.f/255.f,1.f};
        if(!device.TransitionTexture(prepare,mappedNormal,TextureState::ColorAttachment)||
           !device.BeginTextureRenderPass(prepare,mappedNormal,depth,tangentColor))return fail("mapped normal texture pass");
        device.EndRenderPass(prepare);
        if(!device.TransitionTexture(prepare,mappedNormal,TextureState::ShaderRead))return fail("mapped normal texture state");
    }
    if(!device.TransitionTexture(
           prepare,metallicRoughness,TextureState::ShaderRead) ||
       !device.TransitionTexture(prepare,cubeDepth,TextureState::DepthAttachment) ||
       !device.TransitionTexture(prepare,environment,TextureState::ColorAttachment))
        return fail("H1.0B.4 varying-UV texture preparation");
    for(std::uint32_t face=0;face<6;++face) {
        if(!device.BeginTextureCubeFacePass(
               prepare,environment,cubeDepth,face,0,black))
            return fail("H1.0B.4 varying-UV black Cube");
        device.EndRenderPass(prepare);
    }
    if(!device.TransitionTexture(
           prepare,environment,TextureState::ShaderRead))
        return fail("H1.0B.4 varying-UV Cube shader read");
    device.EndCommandList(prepare);
    const auto prepFence=device.Submit(prepare);
    device.Destroy(upload);
    if(!prepFence || !device.WaitForValue(prepFence))
        return fail("H1.0B.4 varying-UV preparation fence");

    auto cmd=device.BeginCommandList();
    if(!cmd)return fail("H1.0B.4 varying-UV HDR command");
    if(resident)for(const auto& page:residentGeometry->pages)
        if(!device.TransitionBuffer(cmd,page.indirect,BufferState::IndirectArgument)||
           (countDraws&&!device.TransitionBuffer(cmd,page.countBuffer,BufferState::IndirectArgument)))return fail("resident material indirect state");
    if(!device.TransitionTexture(cmd,depth,TextureState::DepthAttachment) ||
       !device.TransitionTexture(cmd,hdr,TextureState::ColorAttachment) ||
       !device.BeginTextureRenderPass(cmd,hdr,depth,black))
        return fail("H1.0B.4 varying-UV HDR pass");
    device.SetViewport(cmd,width,height);
    device.SetPipeline(cmd,materialPipeline);
    device.SetPushConstants(cmd,identity,64);
    if(resident){
        // The material pipeline has no UV/tangent streams yet. A rejected
        // command must not record a draw, matching the ordinary draw contract.
        const auto& page=residentGeometry->pages.front();
        const bool accepted=countDraws?device.DrawIndexedIndirectCount(cmd,page.indirect,0,page.countBuffer,0,page.drawCount,sizeof(DrawIndexedIndirectArgs)):
            device.DrawIndexedIndirect(cmd,page.indirect,0,page.drawCount,sizeof(DrawIndexedIndirectArgs));
        if(accepted)return fail("resident material draw accepted without streams");
    }
    if(packedSidecars&&!resident){
        // Bind-only ordinary range contract checks. Never draw using a rejected binding.
        if(device.BindNormalBufferRangeV1(cmd,packed,normalOffset,0,12)||
           device.BindTexcoordBufferRangeV1(cmd,packed,uvOffset+1,sizeof(uvs),8)||
           (mapped&&device.BindTangentBufferRangeV1(cmd,packed,tangentOffset,sizeof(tangents),12)))return fail("invalid packed sidecar accepted");
    }
    if((mapped?!device.SetTangentFrameV1(cmd,&tangentFrame,sizeof(tangentFrame)):!device.SetNormalMatrixV1(cmd,&normalMatrix,sizeof(normalMatrix))) ||
       (!resident&&(packedSidecars?!device.BindNormalBufferRangeV1(cmd,packed,normalOffset,sizeof(normals),12):!device.BindNormalBuffer(cmd,residentGeometry?residentGeometry->normals:normalBuffer,12))) ||
       (!resident&&(packedSidecars?!device.BindTexcoordBufferRangeV1(cmd,packed,uvOffset,sizeof(uvs),8):!device.BindTexcoordBufferV1(cmd,residentGeometry?residentGeometry->uv:uvBuffer,8))) ||
       (!resident&&mapped&&(packedSidecars?!device.BindTangentBufferRangeV1(cmd,packed,tangentOffset,sizeof(tangents),16):!device.BindTangentBufferV1(cmd,residentGeometry?residentGeometry->tangent:tangentBuffer,16))) ||
       (mapped&&!device.BindGraphicsTexture2DV1(cmd,6,mappedNormal)) ||
       !device.BindGraphicsTexture2DV1(cmd,3,albedo) ||
       !device.BindGraphicsTexture2DV1(cmd,4,metallicRoughness) ||
       !device.BindGraphicsUniformBufferV1(cmd,5,ubo) ||
       !device.BindGraphicsCubeV1(cmd,7,environment) ||
       !device.BindGraphicsUniformBufferV1(cmd,9,sceneLightUbo))
        return fail("H1.0B.4/H1.0G varying-UV material bindings");
    if(resident){
        for(const auto& page:residentGeometry->pages){
            if(!device.BindVertexBufferRangeV1(cmd,page.packed,page.offsets[0],page.bytes[0],sizeof(ReferenceTriangle::Vertex))||
               !device.BindIndexBufferRangeV1(cmd,page.packed,page.offsets[1],page.bytes[1])||
               !device.BindNormalBufferRangeV1(cmd,page.packed,page.offsets[2],page.bytes[2],12)||
               !device.BindTexcoordBufferRangeV1(cmd,page.packed,page.offsets[4],page.bytes[4],8)||
               (mapped&&!device.BindTangentBufferRangeV1(cmd,page.packed,page.offsets[3],page.bytes[3],16))||
               !(countDraws?device.DrawIndexedIndirectCount(cmd,page.indirect,0,page.countBuffer,0,page.drawCount,sizeof(DrawIndexedIndirectArgs)):
                  device.DrawIndexedIndirect(cmd,page.indirect,0,page.drawCount,sizeof(DrawIndexedIndirectArgs))))return fail("resident packed material draw");
        }
    }else{
        device.BindVertexBuffer(cmd,vertexBuffer,sizeof(ReferenceTriangle::Vertex));
        device.BindIndexBuffer(cmd,indexBuffer);
        device.DrawIndexed(cmd,residentGeometry?residentGeometry->indexCount:3u);
    }
    device.EndRenderPass(cmd);
    if(!device.TransitionTexture(cmd,hdr,TextureState::ShaderRead) ||
       !device.BeginRenderPass(cmd,swapChain,depth,black))
        return fail("H1.0B.4 varying-UV tone pass");
    device.SetViewport(cmd,width,height);
    device.SetPipeline(cmd,tonePipeline);
    device.SetPushConstants(cmd,identity,64);
    device.BindVertexBuffer(cmd,screenVertices,sizeof(ReferenceTriangle::Vertex));
    device.BindIndexBuffer(cmd,screenIndex);
    if(!device.BindSampledColorTextureV1(cmd,hdr))
        return fail("H1.0B.4 varying-UV HDR sample");
    device.DrawIndexed(cmd,3);
    device.EndRenderPass(cmd);
    device.EndCommandList(cmd);
    const auto fence=device.Submit(cmd);
    if(!fence || !device.WaitForValue(fence))
        return fail("H1.0B.4 varying-UV draw fence");

    std::uint32_t x=0,y=0;
    ReferenceTriangle::CentroidPixel(width,height,flipY,x,y);
    std::vector<std::uint8_t> actual;
    if(!device.ReadSwapChainPixels(swapChain,x,y,1,1,actual) ||
       actual.size()<3)
        return fail("H1.0B.4 varying-UV readback");

    constexpr float centroidU=(.2f+.8f+.1f)/3.0f;
    const float t=std::clamp(centroidU*2.0f-.5f,0.0f,1.0f);
    const Float3 left{
        texels[0]/255.0f,texels[1]/255.0f,texels[2]/255.0f};
    const Float3 right{
        texels[4]/255.0f,texels[5]/255.0f,texels[6]/255.0f};
    const Float3 sampled{
        left[0]+(right[0]-left[0])*t,
        left[1]+(right[1]-left[1])*t,
        left[2]+(right[2]-left[2])*t};
    Float3 normal{0,0,1};
    if(mapped){
        // T=(0,1,0), B=(-1,0,0), N=(0,0,1); independent UNORM decode.
        normal={-(2.f*128.f/255.f-1.f),2.f*204.f/255.f-1.f,2.f*230.f/255.f-1.f};
        const float length=std::sqrt(normal[0]*normal[0]+normal[1]*normal[1]+normal[2]*normal[2]);
        for(auto& c:normal)c/=length;
    }
    const auto direct=EvaluateTexturedPbrV1(
        material,light,{0,0,1},normal,sampled,{0,0,0});
    std::array<int,3> expected{};
    bool ok=true;
    for(int channel=0;channel<3;++channel) {
        expected[channel]=static_cast<int>(std::lround(
            255.0f*direct[channel]/(1.0f+direct[channel])));
        ok &= std::abs(int(actual[channel])-expected[channel])<=8;
    }
    report="varying UV centroid=("+
        std::to_string(actual[0])+","+std::to_string(actual[1])+","+
        std::to_string(actual[2])+") expected=("+
        std::to_string(expected[0])+","+std::to_string(expected[1])+","+
        std::to_string(expected[2])+") u="+std::to_string(centroidU);

    if(renderedFrame&&(!device.ReadSwapChainPixels(swapChain,0,0,width,height,*renderedFrame)||
       renderedFrame->size()!=std::size_t(width)*height*4u))return fail("packed material framebuffer readback");
    if(!device.Present(swapChain))return fail("H1.0B.4 varying-UV present");
    device.Destroy(albedo);
    device.Destroy(metallicRoughness);
    device.Destroy(environment);
    device.Destroy(cubeDepth);
    device.Destroy(hdr);
    device.Destroy(normalBuffer);
    device.Destroy(uvBuffer);
    if(mapped){device.Destroy(tangentBuffer);device.Destroy(mappedNormal);}
    if(packed)device.Destroy(packed);
    device.Destroy(ubo);
    device.Destroy(sceneLightUbo);
    device.Destroy(screenVertices);
    device.Destroy(screenIndex);
    device.Destroy(materialPipeline);
    device.Destroy(tonePipeline);
    device.Destroy(vs);
    device.Destroy(ps);
    device.Destroy(tonePs);
    return ok;
}

inline bool VerifyTextureAddressModesGpu(
    black::rhi::IDevice& device,
    const black::rhi::PipelineDesc& basePipeline,
    black::rhi::SwapChainHandle swapChain,
    black::rhi::TextureHandle depth,
    black::rhi::BufferHandle vertexBuffer,
    black::rhi::BufferHandle indexBuffer,
    std::uint32_t width,std::uint32_t height,
    const float identity[16],bool flipY,
    const char* pixelSource,std::size_t pixelSourceBytes,
    const char* mipPixelSource,std::size_t mipPixelSourceBytes,
    std::string& report) {
    using namespace black::rhi;
    report.clear();
    auto fail=[&](const std::string& at) {
        report=at+": "+device.LastError();
        return false;
    };

    const auto ps=device.CreateShader(
        ShaderStage::Pixel,pixelSource,pixelSourceBytes,"PSMain","ps_5_0");
    const auto mipPs=device.CreateShader(
        ShaderStage::Pixel,mipPixelSource,mipPixelSourceBytes,"PSMain","ps_5_0");
    if(!ps || !mipPs)return fail("H1.0B.5/B.6 probe shaders");

    std::array<PipelineHandle,4> pipelines{};
    for(std::uint32_t mode=0;mode<4;++mode) {
        const auto addressU=(mode&1u)
            ? GraphicsTextureAddressV1::Repeat
            : GraphicsTextureAddressV1::Clamp;
        const auto addressV=(mode&2u)
            ? GraphicsTextureAddressV1::Repeat
            : GraphicsTextureAddressV1::Clamp;
        const GraphicsResourceBindingV1 bindings[3] = {
            {3,GraphicsResourceKindV1::SampledTexture2D,
               GraphicsResourceStageV1::Fragment,addressU,addressV},
            {5,GraphicsResourceKindV1::UniformBuffer,
               GraphicsResourceStageV1::Fragment},
            {7,GraphicsResourceKindV1::SampledTextureCube,
               GraphicsResourceStageV1::Fragment}
        };
        const GraphicsResourceLayoutV1 layout{1,bindings,3};
        PipelineDesc desc=basePipeline;
        desc.pixelShader=ps;
        desc.depthTest=false;
        desc.depthWrite=false;
        desc.directionalLightingV1=false;
        desc.normalStreamV1=false;
        desc.texcoordStreamV1=false;
        desc.normalMatrixV1=false;
        desc.materialV1=false;
        desc.sampledColorTextureV1=false;
        desc.graphicsResourceLayoutV1=&layout;
        pipelines[mode]=device.CreatePipeline(desc);
        if(!pipelines[mode])
            return fail("H1.0B.5 address-mode pipeline "+std::to_string(mode));
    }
    const GraphicsResourceBindingV1 mipBindings[3] = {
        {3,GraphicsResourceKindV1::SampledTexture2D,
           GraphicsResourceStageV1::Fragment,GraphicsTextureAddressV1::Clamp,
           GraphicsTextureAddressV1::Clamp},
        {5,GraphicsResourceKindV1::UniformBuffer,GraphicsResourceStageV1::Fragment},
        {7,GraphicsResourceKindV1::SampledTextureCube,GraphicsResourceStageV1::Fragment}
    };
    const GraphicsResourceLayoutV1 mipLayout{1,mipBindings,3};
    PipelineDesc mipDesc=basePipeline;
    mipDesc.pixelShader=mipPs;
    mipDesc.depthTest=false;
    mipDesc.depthWrite=false;
    mipDesc.directionalLightingV1=false;
    mipDesc.normalStreamV1=false;
    mipDesc.texcoordStreamV1=false;
    mipDesc.normalMatrixV1=false;
    mipDesc.materialV1=false;
    mipDesc.sampledColorTextureV1=false;
    mipDesc.graphicsResourceLayoutV1=&mipLayout;
    const auto mipPipeline=device.CreatePipeline(mipDesc);
    if(!mipPipeline)return fail("H1.0B.6 explicit-LOD pipeline");

    // Rows are TL red / TR green and BL blue / BR yellow. Sampling at
    // (1.25,1.25) produces a unique corner for every U/V mode.
    constexpr std::uint32_t rowPitch=256;
    constexpr std::uint64_t mip1Offset=512;
    std::array<std::uint8_t,rowPitch*3> uploadBytes{};
    constexpr std::array<std::uint8_t,16> tight{{
        255,0,0,255, 0,255,0,255,
        0,0,255,255, 255,255,0,255
    }};
    constexpr std::array<std::uint8_t,4> mip1{{17,203,91,255}};
    std::memcpy(uploadBytes.data(),tight.data(),8);
    std::memcpy(uploadBytes.data()+rowPitch,tight.data()+8,8);
    std::memcpy(uploadBytes.data()+mip1Offset,mip1.data(),mip1.size());
    BufferDesc uploadDesc{};
    uploadDesc.sizeBytes=uploadBytes.size();
    uploadDesc.residency=MemoryResidency::HostVisible;
    uploadDesc.usage=static_cast<std::uint16_t>(BufferUsage::CopySource);
    uploadDesc.initialData=uploadBytes.data();
    const auto upload=device.CreateBuffer(uploadDesc);

    TextureDesc textureDesc{};
    textureDesc.width=2;textureDesc.height=2;
    textureDesc.mipLevels=2;
    textureDesc.format=TextureFormat::RGBA8_Unorm;
    textureDesc.usage=static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
                      static_cast<std::uint16_t>(TextureUsage::Sampled) |
                      static_cast<std::uint16_t>(TextureUsage::CopyDestination);
    const auto texture=device.CreateTexture(textureDesc);

    TextureDesc cubeDesc{};
    cubeDesc.width=cubeDesc.height=1;
    cubeDesc.dimension=TextureDimensionV1::Cube;
    cubeDesc.mipLevels=1;
    cubeDesc.format=TextureFormat::RGBA16_Float;
    cubeDesc.usage=static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
                   static_cast<std::uint16_t>(TextureUsage::Sampled);
    const auto cube=device.CreateTexture(cubeDesc);
    TextureDesc cubeDepthDesc{};
    cubeDepthDesc.width=cubeDepthDesc.height=1;
    cubeDepthDesc.format=TextureFormat::Depth32_Float;
    cubeDepthDesc.usage=static_cast<std::uint16_t>(TextureUsage::DepthStencil);
    const auto cubeDepth=device.CreateTexture(cubeDepthDesc);

    std::array<std::uint8_t,256> zeros{};
    BufferDesc uboDesc{};
    uboDesc.sizeBytes=zeros.size();
    uboDesc.residency=MemoryResidency::HostVisible;
    uboDesc.usage=static_cast<std::uint16_t>(BufferUsage::Uniform);
    uboDesc.initialData=zeros.data();
    const auto ubo=device.CreateBuffer(uboDesc);
    if(!upload || !texture || !cube || !cubeDepth || !ubo)
        return fail("H1.0B.5 address-probe resources");

    const float black[4]={0,0,0,1};
    auto prepare=device.BeginCommandList();
    if(!prepare ||
       !device.TransitionTexture(prepare,texture,TextureState::CopyDestination) ||
       !device.CopyBufferToTexture2DV1(prepare,upload,0,rowPitch,texture) ||
       !device.CopyBufferToTexture2DMipV1(
           prepare,upload,mip1Offset,rowPitch,texture,1u) ||
       !device.TransitionTexture(prepare,texture,TextureState::ShaderRead) ||
       !device.TransitionTexture(prepare,cubeDepth,TextureState::DepthAttachment) ||
       !device.TransitionTexture(prepare,cube,TextureState::ColorAttachment))
        return fail("H1.0B.5 address-probe preparation");
    for(std::uint32_t face=0;face<6;++face) {
        if(!device.BeginTextureCubeFacePass(prepare,cube,cubeDepth,face,0,black))
            return fail("H1.0B.5 address-probe cube face");
        device.EndRenderPass(prepare);
    }
    if(!device.TransitionTexture(prepare,cube,TextureState::ShaderRead))
        return fail("H1.0B.5 address-probe cube shader-read");
    device.EndCommandList(prepare);
    const auto prepareFence=device.Submit(prepare);
    device.Destroy(upload);
    if(!prepareFence || !device.WaitForValue(prepareFence))
        return fail("H1.0B.5 address-probe preparation fence");

    const std::array<std::array<int,3>,4> expected{{
        {{255,255,0}}, // Clamp U, Clamp V -> bottom-right yellow
        {{0,0,255}},   // Repeat U, Clamp V -> bottom-left blue
        {{0,255,0}},   // Clamp U, Repeat V -> top-right green
        {{255,0,0}}    // Repeat U, Repeat V -> top-left red
    }};
    std::array<std::array<int,3>,4> actual{};
    std::uint32_t x=0,y=0;
    ReferenceTriangle::CentroidPixel(width,height,flipY,x,y);
    for(std::uint32_t mode=0;mode<4;++mode) {
        auto cmd=device.BeginCommandList();
        if(!cmd ||
           !device.TransitionTexture(cmd,depth,TextureState::DepthAttachment) ||
           !device.BeginRenderPass(cmd,swapChain,depth,black))
            return fail("H1.0B.5 address-probe render pass");
        device.SetViewport(cmd,width,height);
        device.SetPipeline(cmd,pipelines[mode]);
        device.SetPushConstants(cmd,identity,64);
        if(!device.BindGraphicsTexture2DV1(cmd,3,texture) ||
           !device.BindGraphicsUniformBufferV1(cmd,5,ubo) ||
           !device.BindGraphicsCubeV1(cmd,7,cube))
            return fail("H1.0B.5 address-probe bindings");
        device.BindVertexBuffer(cmd,vertexBuffer,sizeof(ReferenceTriangle::Vertex));
        device.BindIndexBuffer(cmd,indexBuffer);
        device.DrawIndexed(cmd,3);
        device.EndRenderPass(cmd);
        device.EndCommandList(cmd);
        const auto fence=device.Submit(cmd);
        if(!fence || !device.WaitForValue(fence))
            return fail("H1.0B.5 address-probe draw fence");
        std::vector<std::uint8_t> pixel;
        if(!device.ReadSwapChainPixels(swapChain,x,y,1,1,pixel) || pixel.size()<3)
            return fail("H1.0B.5 address-probe readback");
        actual[mode]={int(pixel[0]),int(pixel[1]),int(pixel[2])};
        for(std::uint32_t channel=0;channel<3;++channel) {
            if(std::abs(actual[mode][channel]-expected[mode][channel])>4) {
                report="mode="+std::to_string(mode)+" actual=("+
                    std::to_string(actual[mode][0])+","+
                    std::to_string(actual[mode][1])+","+
                    std::to_string(actual[mode][2])+") expected=("+
                    std::to_string(expected[mode][0])+","+
                    std::to_string(expected[mode][1])+","+
                    std::to_string(expected[mode][2])+")";
                return false;
            }
        }
        if(!device.Present(swapChain))
            return fail("H1.0B.5 address-probe present");
    }

    std::array<int,3> actualMip{};
    {
        auto cmd=device.BeginCommandList();
        if(!cmd ||
           !device.TransitionTexture(cmd,depth,TextureState::DepthAttachment) ||
           !device.BeginRenderPass(cmd,swapChain,depth,black))
            return fail("H1.0B.6 explicit-LOD render pass");
        device.SetViewport(cmd,width,height);
        device.SetPipeline(cmd,mipPipeline);
        device.SetPushConstants(cmd,identity,64);
        if(!device.BindGraphicsTexture2DV1(cmd,3,texture) ||
           !device.BindGraphicsUniformBufferV1(cmd,5,ubo) ||
           !device.BindGraphicsCubeV1(cmd,7,cube))
            return fail("H1.0B.6 explicit-LOD bindings");
        device.BindVertexBuffer(cmd,vertexBuffer,sizeof(ReferenceTriangle::Vertex));
        device.BindIndexBuffer(cmd,indexBuffer);
        device.DrawIndexed(cmd,3);
        device.EndRenderPass(cmd);
        device.EndCommandList(cmd);
        const auto fence=device.Submit(cmd);
        if(!fence || !device.WaitForValue(fence))
            return fail("H1.0B.6 explicit-LOD draw fence");
        std::vector<std::uint8_t> pixel;
        if(!device.ReadSwapChainPixels(swapChain,x,y,1,1,pixel) || pixel.size()<3)
            return fail("H1.0B.6 explicit-LOD readback");
        actualMip={int(pixel[0]),int(pixel[1]),int(pixel[2])};
        constexpr std::array<int,3> expectedMip{{17,203,91}};
        for(std::uint32_t channel=0;channel<3;++channel) {
            if(std::abs(actualMip[channel]-expectedMip[channel])>4) {
                report="LOD1 actual=("+std::to_string(actualMip[0])+","+
                    std::to_string(actualMip[1])+","+std::to_string(actualMip[2])+
                    ") expected=(17,203,91)";
                return false;
            }
        }
        if(!device.Present(swapChain))
            return fail("H1.0B.6 explicit-LOD present");
    }

    // H1.0D.3: prove the generated vector-aware normal mip bytes survive
    // the same native per-mip upload/SRV/sampler path on this backend.
    black::horizon::MaterialImageRgba8V1 normalMipSource{};
    normalMipSource.width=2;
    normalMipSource.height=2;
    normalMipSource.encoding=black::horizon::ColorEncodingV1::Linear;
    normalMipSource.rgba={
        255,128,128,0,   128,255,128,255,
        128,128,255,255, 128,128,255,255};
    std::vector<black::horizon::MaterialMipLevelRgba8V1> normalMips;
    if(!black::horizon::BuildNormalMapMipChainRgba8V1(
           normalMipSource,normalMips) || normalMips.size()!=2)
        return fail("H1.0D.3 normal mip CPU generation");

    std::array<std::uint8_t,rowPitch*3> normalUploadBytes{};
    std::memcpy(normalUploadBytes.data(),
                normalMips[0].rgba.data(),8);
    std::memcpy(normalUploadBytes.data()+rowPitch,
                normalMips[0].rgba.data()+8,8);
    std::memcpy(normalUploadBytes.data()+mip1Offset,
                normalMips[1].rgba.data(),4);
    BufferDesc normalUploadDesc{};
    normalUploadDesc.sizeBytes=normalUploadBytes.size();
    normalUploadDesc.residency=MemoryResidency::HostVisible;
    normalUploadDesc.usage=static_cast<std::uint16_t>(BufferUsage::CopySource);
    normalUploadDesc.initialData=normalUploadBytes.data();
    const auto normalUpload=device.CreateBuffer(normalUploadDesc);
    const auto normalMipTexture=device.CreateTexture(textureDesc);
    if(!normalUpload || !normalMipTexture)
        return fail("H1.0D.3 normal mip upload resources");

    auto normalPrepare=device.BeginCommandList();
    if(!normalPrepare ||
       !device.TransitionTexture(
           normalPrepare,normalMipTexture,TextureState::CopyDestination) ||
       !device.CopyBufferToTexture2DMipV1(
           normalPrepare,normalUpload,0,rowPitch,normalMipTexture,0u) ||
       !device.CopyBufferToTexture2DMipV1(
           normalPrepare,normalUpload,mip1Offset,rowPitch,normalMipTexture,1u) ||
       !device.TransitionTexture(
           normalPrepare,normalMipTexture,TextureState::ShaderRead))
        return fail("H1.0D.3 normal mip preparation");
    device.EndCommandList(normalPrepare);
    const auto normalPrepareFence=device.Submit(normalPrepare);
    device.Destroy(normalUpload);
    if(!normalPrepareFence || !device.WaitForValue(normalPrepareFence))
        return fail("H1.0D.3 normal mip preparation fence");

    std::array<int,3> actualNormalMip{};
    {
        auto cmd=device.BeginCommandList();
        if(!cmd ||
           !device.TransitionTexture(cmd,depth,TextureState::DepthAttachment) ||
           !device.BeginRenderPass(cmd,swapChain,depth,black))
            return fail("H1.0D.3 normal mip render pass");
        device.SetViewport(cmd,width,height);
        device.SetPipeline(cmd,mipPipeline);
        device.SetPushConstants(cmd,identity,64);
        if(!device.BindGraphicsTexture2DV1(cmd,3,normalMipTexture) ||
           !device.BindGraphicsUniformBufferV1(cmd,5,ubo) ||
           !device.BindGraphicsCubeV1(cmd,7,cube))
            return fail("H1.0D.3 normal mip bindings");
        device.BindVertexBuffer(
            cmd,vertexBuffer,sizeof(ReferenceTriangle::Vertex));
        device.BindIndexBuffer(cmd,indexBuffer);
        device.DrawIndexed(cmd,3);
        device.EndRenderPass(cmd);
        device.EndCommandList(cmd);
        const auto fence=device.Submit(cmd);
        if(!fence || !device.WaitForValue(fence))
            return fail("H1.0D.3 normal mip draw fence");
        std::vector<std::uint8_t> pixel;
        if(!device.ReadSwapChainPixels(
               swapChain,x,y,1,1,pixel) || pixel.size()<3)
            return fail("H1.0D.3 normal mip readback");
        actualNormalMip={int(pixel[0]),int(pixel[1]),int(pixel[2])};
        for(std::uint32_t channel=0;channel<3;++channel) {
            const int expected=int(normalMips[1].rgba[channel]);
            if(std::abs(actualNormalMip[channel]-expected)>4) {
                report="normal LOD1 actual=("+
                    std::to_string(actualNormalMip[0])+","+
                    std::to_string(actualNormalMip[1])+","+
                    std::to_string(actualNormalMip[2])+") expected=("+
                    std::to_string(int(normalMips[1].rgba[0]))+","+
                    std::to_string(int(normalMips[1].rgba[1]))+","+
                    std::to_string(int(normalMips[1].rgba[2]))+")";
                return false;
            }
        }
        if(!device.Present(swapChain))
            return fail("H1.0D.3 normal mip present");
    }

    report="CC=("+std::to_string(actual[0][0])+","+
        std::to_string(actual[0][1])+","+std::to_string(actual[0][2])+
        ") RC=("+std::to_string(actual[1][0])+","+
        std::to_string(actual[1][1])+","+std::to_string(actual[1][2])+
        ") CR=("+std::to_string(actual[2][0])+","+
        std::to_string(actual[2][1])+","+std::to_string(actual[2][2])+
        ") RR=("+std::to_string(actual[3][0])+","+
        std::to_string(actual[3][1])+","+std::to_string(actual[3][2])+
        ") LOD1=("+std::to_string(actualMip[0])+","+
        std::to_string(actualMip[1])+","+std::to_string(actualMip[2])+
        ") normalLOD1=("+std::to_string(actualNormalMip[0])+","+
        std::to_string(actualNormalMip[1])+","+
        std::to_string(actualNormalMip[2])+")";
    device.Destroy(normalMipTexture);

    device.Destroy(texture);
    device.Destroy(cube);
    device.Destroy(cubeDepth);
    device.Destroy(ubo);
    for(const auto pipeline : pipelines) device.Destroy(pipeline);
    device.Destroy(mipPipeline);
    device.Destroy(ps);
    device.Destroy(mipPs);
    return true;
}

inline bool VerifyTexture2DUploadGpu(
    black::rhi::IDevice& device,bool srgb,std::string& report) {
    using namespace black::rhi;
    report.clear();
    auto fail=[&](const std::string& at) {
        report=at+": "+device.LastError();
        return false;
    };
    constexpr std::uint32_t width=3,height=2,rowPitch=256;
    std::array<std::uint8_t,rowPitch*height> source{};
    const std::array<std::uint8_t,24> tight{{
        17,33,65,255, 129,7,201,127, 250,111,3,64,
        4,222,91,1, 77,88,99,111, 180,140,100,220
    }};
    for(std::uint32_t y=0;y<height;++y)
        std::memcpy(source.data()+static_cast<std::size_t>(y)*rowPitch,
                    tight.data()+static_cast<std::size_t>(y)*width*4u,width*4u);

    TextureDesc desc{};
    desc.width=width;desc.height=height;
    desc.format=srgb?TextureFormat::RGBA8_SRGB:TextureFormat::RGBA8_Unorm;
    desc.usage=static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
               static_cast<std::uint16_t>(TextureUsage::Sampled) |
               static_cast<std::uint16_t>(TextureUsage::CopySource) |
               static_cast<std::uint16_t>(TextureUsage::CopyDestination);
    const auto texture=device.CreateTexture(desc);
    BufferDesc uploadDesc{};
    uploadDesc.sizeBytes=source.size();
    uploadDesc.residency=MemoryResidency::HostVisible;
    uploadDesc.usage=static_cast<std::uint16_t>(BufferUsage::CopySource);
    uploadDesc.initialData=source.data();
    const auto upload=device.CreateBuffer(uploadDesc);
    BufferDesc readbackDesc{};
    readbackDesc.sizeBytes=source.size();
    readbackDesc.residency=MemoryResidency::Readback;
    readbackDesc.usage=static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    const auto readback=device.CreateBuffer(readbackDesc);
    if(!texture || !upload || !readback)
        return fail("H1.0B.4 RGBA8 upload resources");

    auto cmd=device.BeginCommandList();
    if(!cmd || !device.TransitionTexture(cmd,texture,TextureState::CopyDestination))
        return fail("H1.0B.4 texture copy-destination transition");
    if(device.CopyBufferToTexture2DV1(cmd,upload,1,rowPitch,texture) ||
       device.CopyBufferToTexture2DV1(cmd,upload,0,128,texture) ||
       device.CopyBufferToTexture2DV1(cmd,readback,0,rowPitch,texture))
        return fail("H1.0B.4 accepted invalid upload source/pitch/offset");
    if(!device.CopyBufferToTexture2DV1(cmd,upload,0,rowPitch,texture) ||
       !device.TransitionTexture(cmd,texture,TextureState::CopySource) ||
       !device.CopyTextureToBuffer(cmd,texture,readback,0,rowPitch) ||
       !device.TransitionBuffer(cmd,readback,BufferState::HostRead) ||
       !device.TransitionTexture(cmd,texture,TextureState::ShaderRead))
        return fail("H1.0B.4 RGBA8 upload/copyback");
    device.EndCommandList(cmd);
    const auto fence=device.Submit(cmd);
    // Source retirement before completion must be fence-safe.
    device.Destroy(upload);
    if(!fence || !device.WaitForValue(fence))
        return fail("H1.0B.4 upload fence");

    std::array<std::uint8_t,rowPitch*height> copied{};
    if(!device.ReadBuffer(readback,0,copied.data(),copied.size()))
        return fail("H1.0B.4 uploaded image readback");
    for(std::uint32_t y=0;y<height;++y) {
        const auto* actual=copied.data()+static_cast<std::size_t>(y)*rowPitch;
        const auto* expected=tight.data()+static_cast<std::size_t>(y)*width*4u;
        if(std::memcmp(actual,expected,width*4u)!=0) {
            report="H1.0B.4 RGBA8 upload byte mismatch row="+std::to_string(y);
            return false;
        }
    }
    device.Destroy(readback);
    device.Destroy(texture);
    report=srgb?"RGBA8_SRGB upload/copyback exact":"RGBA8_UNORM upload/copyback exact";
    return true;
}
} // namespace rhi_test
