#pragma once

// H3.2 / BH-040: native D3D12/Vulkan RGBA16F transmittance-LUT oracle.
// The shader generates the LUT from a single atmosphere UBO; selected raw
// half-float texels are decoded and compared with the independent CPU
// atmosphere integrator using the same LUT parameterization.

#include "rhi_test_common.h"
#include "../engine/black_horizon_atmosphere.h"
#include "../engine/black_horizon_gpu.h"
#include "../engine/shaders/black_horizon_atmosphere_transmittance_sources.h"
#include "../engine/shaders/black_horizon_atmosphere_multiscatter_sources.h"
#include "../engine/shaders/black_horizon_atmosphere_skyview_sources.h"
#include "../engine/shaders/black_horizon_atmosphere_background_sources.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <sstream>
#include <string>

namespace rhi_test {
namespace atmosphere_detail {

inline float HalfToFloat(std::uint16_t bits) noexcept {
    const std::uint32_t sign=(static_cast<std::uint32_t>(bits)>>15u)&1u;
    const std::uint32_t exponent=
        (static_cast<std::uint32_t>(bits)>>10u)&0x1fu;
    const std::uint32_t mantissa=static_cast<std::uint32_t>(bits)&0x3ffu;
    std::uint32_t out=sign<<31u;
    if (exponent==0u) {
        if (mantissa==0u) {
            // signed zero
        } else {
            std::uint32_t m=mantissa;
            int e=-14;
            while ((m&0x400u)==0u) {
                m<<=1u;
                --e;
            }
            m&=0x3ffu;
            out|=static_cast<std::uint32_t>(e+127)<<23u;
            out|=m<<13u;
        }
    } else if (exponent==31u) {
        out|=0x7f800000u|(mantissa<<13u);
    } else {
        out|=(exponent+(127u-15u))<<23u;
        out|=mantissa<<13u;
    }
    float value=0.0f;
    std::memcpy(&value,&out,sizeof(value));
    return value;
}

} // namespace atmosphere_detail

inline bool VerifyAtmosphereTransmittanceLut(
    black::rhi::IDevice& device,
    const black::rhi::PipelineDesc& baseDesc,
    black::rhi::BufferHandle indexBuffer,
    const float identity[16],
    const char* pixelShaderSource,
    std::size_t pixelShaderBytes,
    const char* multipleScatteringShaderSource,
    std::size_t multipleScatteringShaderBytes,
    const char* skyViewShaderSource,
    std::size_t skyViewShaderBytes,
    const char* backgroundShaderSource,
    std::size_t backgroundShaderBytes,
    std::string& report) {

    using namespace black::rhi;
    using namespace black::horizon;
    report.clear();
    auto fail=[&](const std::string& stage) {
        const std::string detail=stage+": "+device.LastError();
        if (report.empty()) report=detail;
        else report+=" ERROR["+detail+"]";
        return false;
    };

    AtmosphereSettingsV1 atmosphere{};
    constexpr float cameraAltitudeMeters=100.0f;
    GpuAtmosphereV1 gpuAtmosphere{};
    if (!PackAtmosphereViewV1(
            atmosphere,cameraAltitudeMeters,gpuAtmosphere))
        return fail("H3.4 atmosphere/view pack");

    std::array<std::uint8_t,256> atmosphereBytes{};
    std::memcpy(
        atmosphereBytes.data(),&gpuAtmosphere,sizeof(gpuAtmosphere));
    BufferDesc atmosphereDesc{};
    atmosphereDesc.sizeBytes=atmosphereBytes.size();
    atmosphereDesc.usage=
        static_cast<std::uint16_t>(BufferUsage::Uniform);
    atmosphereDesc.residency=MemoryResidency::HostVisible;
    atmosphereDesc.initialData=atmosphereBytes.data();
    const auto atmosphereUbo=device.CreateBuffer(atmosphereDesc);

    constexpr std::uint32_t width=
        kAtmosphereTransmittanceLutWidthV1;
    constexpr std::uint32_t height=
        kAtmosphereTransmittanceLutHeightV1;
    constexpr std::uint32_t bytesPerRow=width*8u;
    static_assert(bytesPerRow%256u==0u);

    TextureDesc lutDesc{};
    lutDesc.width=width;
    lutDesc.height=height;
    lutDesc.format=TextureFormat::RGBA16_Float;
    lutDesc.usage=
        static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
        static_cast<std::uint16_t>(TextureUsage::Sampled) |
        static_cast<std::uint16_t>(TextureUsage::CopySource);
    const auto lut=device.CreateTexture(lutDesc);

    TextureDesc depthDesc{};
    depthDesc.width=width;
    depthDesc.height=height;
    depthDesc.format=TextureFormat::Depth32_Float;
    depthDesc.usage=
        static_cast<std::uint16_t>(TextureUsage::DepthStencil);
    const auto depth=device.CreateTexture(depthDesc);

    BufferDesc readbackDesc{};
    readbackDesc.sizeBytes=
        static_cast<std::uint64_t>(bytesPerRow)*height;
    readbackDesc.usage=
        static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    readbackDesc.residency=MemoryResidency::Readback;
    const auto readback=device.CreateBuffer(readbackDesc);

    const auto pixel=device.CreateShader(
        ShaderStage::Pixel,pixelShaderSource,pixelShaderBytes,
        "PSMain","ps_5_0");
    GraphicsResourceBindingV1 binding{};
    binding.binding=10u;
    binding.kind=GraphicsResourceKindV1::UniformBuffer;
    binding.stage=GraphicsResourceStageV1::Fragment;
    const GraphicsResourceLayoutV1 layout{1,&binding,1};
    if (!IsGraphicsUniformOnlyLayoutV1(layout))
        return fail("H3.2 uniform-only layout validation");
    PipelineDesc desc=baseDesc;
    desc.renderTargetFormats[0]=TextureFormat::RGBA16_Float;
    desc.pixelShader=pixel;
    desc.graphicsResourceLayoutV1=&layout;
    desc.sampledColorTextureV1=false;
    desc.depthTest=false;
    desc.depthWrite=false;
    const auto pipeline=pixel ? device.CreatePipeline(desc)
                              : PipelineHandle{};

    std::array<ReferenceTriangle::Vertex,3> fullscreen{{
        {{-1.0f,-1.0f,0.0f},{0.0f,0.0f,0.0f}},
        {{ 3.0f,-1.0f,0.0f},{0.0f,0.0f,0.0f}},
        {{-1.0f, 3.0f,0.0f},{0.0f,0.0f,0.0f}}
    }};
    BufferDesc vertexDesc{};
    vertexDesc.sizeBytes=sizeof(fullscreen);
    vertexDesc.usage=static_cast<std::uint16_t>(BufferUsage::Vertex);
    vertexDesc.residency=MemoryResidency::HostVisible;
    vertexDesc.initialData=fullscreen.data();
    vertexDesc.persistentMap=true;
    const auto vertex=device.CreateBuffer(vertexDesc);

    bool ok=atmosphereUbo && lut && depth && readback &&
            pixel && pipeline && vertex;
    if (!ok) fail("H3.2 native LUT resources");

    if (ok) {
        const auto command=device.BeginCommandList();
        ok=static_cast<bool>(command);
        const float clear[4]={0,0,0,1};
        ok=ok &&
           device.TransitionTexture(
               command,lut,TextureState::ColorAttachment) &&
           device.TransitionTexture(
               command,depth,TextureState::DepthAttachment) &&
           device.BeginTextureRenderPass(command,lut,depth,clear);
        if (ok) {
            device.SetViewport(command,width,height);
            device.SetPipeline(command,pipeline);
            device.SetPushConstants(command,identity,64);
            ok=device.BindGraphicsUniformBufferV1(
                command,10u,atmosphereUbo);
            device.BindVertexBuffer(
                command,vertex,sizeof(ReferenceTriangle::Vertex));
            device.BindIndexBuffer(command,indexBuffer);
            device.DrawIndexed(command,3);
            device.EndRenderPass(command);
        }
        ok=ok &&
           device.TransitionTexture(
               command,lut,TextureState::CopySource) &&
           device.CopyTextureToBuffer(
               command,lut,readback,0,bytesPerRow) &&
           device.TransitionBuffer(
               command,readback,BufferState::HostRead);
        if (command) device.EndCommandList(command);
        const auto fence=ok ? device.Submit(command) : 0u;
        ok=ok && fence!=0u && device.WaitForValue(fence);
        if (!ok) fail("H3.2 native LUT render/readback submission");
    }

    struct Probe { std::uint32_t x,y; };
    constexpr Probe probes[]={
        {0u,0u},
        {64u,2u},
        {160u,12u},
        {220u,32u},
        {250u,56u}
    };
    float maxError=0.0f;
    if (ok) {
        std::ostringstream detail;
        detail<<"H3.2 LUT";
        for (const auto probe : probes) {
            std::array<std::uint16_t,4> half{};
            const std::uint64_t offset=
                static_cast<std::uint64_t>(probe.y)*bytesPerRow+
                static_cast<std::uint64_t>(probe.x)*8u;
            if (!device.ReadBuffer(
                    readback,offset,half.data(),sizeof(half))) {
                ok=false;
                fail("H3.2 LUT texel readback");
                break;
            }
            const std::array<float,3> gpu{
                atmosphere_detail::HalfToFloat(half[0]),
                atmosphere_detail::HalfToFloat(half[1]),
                atmosphere_detail::HalfToFloat(half[2])};

            const float u=
                (static_cast<float>(probe.x)+0.5f)/
                static_cast<float>(width);
            const float v=
                (static_cast<float>(probe.y)+0.5f)/
                static_cast<float>(height);
            Float3 position{};
            Float3 direction{};
            Float3 cpu{};
            if (!AtmosphereTransmittanceLutUvToRayV1(
                    atmosphere,u,v,position,direction) ||
                !EvaluateAtmosphereTransmittanceToSpaceV1(
                    atmosphere,position,direction,
                    kAtmosphereTransmittanceSamplesV1,cpu)) {
                ok=false;
                fail("H3.2 CPU LUT oracle");
                break;
            }
            detail<<" ["<<probe.x<<","<<probe.y<<":";
            for (std::size_t channel=0;channel<3;++channel) {
                const float error=std::abs(gpu[channel]-cpu[channel]);
                maxError=(std::max)(maxError,error);
                if (!std::isfinite(gpu[channel]) ||
                    gpu[channel]<0.0f || gpu[channel]>1.0f ||
                    error>0.012f)
                    ok=false;
                detail<<gpu[channel]<<"/"<<cpu[channel];
                if (channel!=2) detail<<",";
            }
            detail<<"]";
        }
        detail<<" maxError="<<maxError;
        if (!ok && report.empty()) report=detail.str();
        else if (ok) report=detail.str();
    }

    // H3.3: consume the accepted H3.2 transmittance texture and build the
    // 32x32 isotropic multiple-scattering transfer LUT. This is a second
    // native pass on the same texture, not a disconnected recomputation.
    TextureHandle multipleLut{};
    TextureHandle multipleDepth{};
    BufferHandle multipleReadback{};
    ShaderHandle multiplePixel{};
    PipelineHandle multiplePipeline{};
    float multipleMaxError=0.0f;
    if (ok) {
        constexpr std::uint32_t multipleWidth=
            kAtmosphereMultipleScatteringLutWidthV1;
        constexpr std::uint32_t multipleHeight=
            kAtmosphereMultipleScatteringLutHeightV1;
        constexpr std::uint32_t multipleBytesPerRow=multipleWidth*8u;
        static_assert(multipleBytesPerRow%256u==0u);

        TextureDesc multipleDesc{};
        multipleDesc.width=multipleWidth;
        multipleDesc.height=multipleHeight;
        multipleDesc.format=TextureFormat::RGBA16_Float;
        multipleDesc.usage=
            static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
            static_cast<std::uint16_t>(TextureUsage::Sampled) |
            static_cast<std::uint16_t>(TextureUsage::CopySource);
        multipleLut=device.CreateTexture(multipleDesc);

        TextureDesc multipleDepthDesc{};
        multipleDepthDesc.width=multipleWidth;
        multipleDepthDesc.height=multipleHeight;
        multipleDepthDesc.format=TextureFormat::Depth32_Float;
        multipleDepthDesc.usage=
            static_cast<std::uint16_t>(TextureUsage::DepthStencil);
        multipleDepth=device.CreateTexture(multipleDepthDesc);

        BufferDesc multipleReadbackDesc{};
        multipleReadbackDesc.sizeBytes=
            static_cast<std::uint64_t>(multipleBytesPerRow)*multipleHeight;
        multipleReadbackDesc.usage=
            static_cast<std::uint16_t>(BufferUsage::CopyDestination);
        multipleReadbackDesc.residency=MemoryResidency::Readback;
        multipleReadback=device.CreateBuffer(multipleReadbackDesc);

        multiplePixel=device.CreateShader(
            ShaderStage::Pixel,
            multipleScatteringShaderSource,
            multipleScatteringShaderBytes,
            "PSMain","ps_5_0");

        GraphicsResourceBindingV1 multipleBindings[2]{};
        multipleBindings[0].binding=10u;
        multipleBindings[0].kind=GraphicsResourceKindV1::UniformBuffer;
        multipleBindings[0].stage=GraphicsResourceStageV1::Fragment;
        multipleBindings[1].binding=11u;
        multipleBindings[1].kind=GraphicsResourceKindV1::SampledTexture2D;
        multipleBindings[1].stage=GraphicsResourceStageV1::Fragment;
        multipleBindings[1].addressU=GraphicsTextureAddressV1::Clamp;
        multipleBindings[1].addressV=GraphicsTextureAddressV1::Clamp;
        const GraphicsResourceLayoutV1 multipleLayout{
            1,multipleBindings,2};
        if (!IsGraphicsTextureUniformLayoutV1(multipleLayout)) {
            ok=false;
            fail("H3.3 texture+uniform layout validation");
        }

        PipelineDesc multiplePipelineDesc=baseDesc;
        multiplePipelineDesc.renderTargetFormats[0]=
            TextureFormat::RGBA16_Float;
        multiplePipelineDesc.pixelShader=multiplePixel;
        multiplePipelineDesc.graphicsResourceLayoutV1=&multipleLayout;
        multiplePipelineDesc.sampledColorTextureV1=false;
        multiplePipelineDesc.depthTest=false;
        multiplePipelineDesc.depthWrite=false;
        if (ok && multiplePixel)
            multiplePipeline=device.CreatePipeline(multiplePipelineDesc);

        ok=ok && multipleLut && multipleDepth &&
           multipleReadback && multiplePixel && multiplePipeline;
        if (!ok) fail("H3.3 native LUT resources");

        if (ok) {
            const auto command=device.BeginCommandList();
            ok=static_cast<bool>(command);
            const float clear[4]={0,0,0,1};
            ok=ok &&
               device.TransitionTexture(
                   command,lut,TextureState::ShaderRead) &&
               device.TransitionTexture(
                   command,multipleLut,TextureState::ColorAttachment) &&
               device.TransitionTexture(
                   command,multipleDepth,TextureState::DepthAttachment) &&
               device.BeginTextureRenderPass(
                   command,multipleLut,multipleDepth,clear);
            if (ok) {
                device.SetViewport(command,multipleWidth,multipleHeight);
                device.SetPipeline(command,multiplePipeline);
                device.SetPushConstants(command,identity,64);
                ok=device.BindGraphicsUniformBufferV1(
                       command,10u,atmosphereUbo) &&
                   device.BindGraphicsTexture2DV1(
                       command,11u,lut);
                device.BindVertexBuffer(
                    command,vertex,sizeof(ReferenceTriangle::Vertex));
                device.BindIndexBuffer(command,indexBuffer);
                device.DrawIndexed(command,3);
                device.EndRenderPass(command);
            }
            ok=ok &&
               device.TransitionTexture(
                   command,multipleLut,TextureState::CopySource) &&
               device.CopyTextureToBuffer(
                   command,multipleLut,multipleReadback,
                   0,multipleBytesPerRow) &&
               device.TransitionBuffer(
                   command,multipleReadback,BufferState::HostRead);
            if (command) device.EndCommandList(command);
            const auto fence=ok ? device.Submit(command) : 0u;
            ok=ok && fence!=0u && device.WaitForValue(fence);
            if (!ok)
                fail("H3.3 native LUT render/readback submission");
        }

        struct MultipleProbe { std::uint32_t x,y; };
        constexpr MultipleProbe multipleProbes[]{
            {31u,0u},
            {24u,3u},
            {16u,8u},
            {7u,3u},
            {31u,22u}
        };
        if (ok) {
            std::ostringstream detail;
            detail<<" H3.3 MS";
            for (const auto probe : multipleProbes) {
                std::array<std::uint16_t,4> half{};
                const std::uint64_t offset=
                    static_cast<std::uint64_t>(probe.y)*
                        multipleBytesPerRow+
                    static_cast<std::uint64_t>(probe.x)*8u;
                if (!device.ReadBuffer(
                        multipleReadback,offset,
                        half.data(),sizeof(half))) {
                    ok=false;
                    fail("H3.3 LUT texel readback");
                    break;
                }
                const std::array<float,3> gpu{
                    atmosphere_detail::HalfToFloat(half[0]),
                    atmosphere_detail::HalfToFloat(half[1]),
                    atmosphere_detail::HalfToFloat(half[2])};

                const float u=
                    (static_cast<float>(probe.x)+0.5f)/
                    static_cast<float>(multipleWidth);
                const float v=
                    (static_cast<float>(probe.y)+0.5f)/
                    static_cast<float>(multipleHeight);
                Float3 position{};
                Float3 sunDirection{};
                Float3 cpu{};
                if (!AtmosphereMultipleScatteringLutUvToStateV1(
                        atmosphere,u,v,position,sunDirection) ||
                    !EvaluateAtmosphereMultipleScatteringV1(
                        atmosphere,position,sunDirection,
                        kAtmosphereMultipleScatteringDirectionsV1,
                        kAtmosphereMultipleScatteringRaySamplesV1,
                        cpu)) {
                    ok=false;
                    fail("H3.3 CPU multiple-scattering oracle");
                    break;
                }

                detail<<" ["<<probe.x<<","<<probe.y<<":";
                for (std::size_t channel=0;channel<3;++channel) {
                    const float error=
                        std::abs(gpu[channel]-cpu[channel]);
                    multipleMaxError=
                        (std::max)(multipleMaxError,error);
                    if (!std::isfinite(gpu[channel]) ||
                        gpu[channel]<0.0f ||
                        error>0.004f)
                        ok=false;
                    detail<<gpu[channel]<<"/"<<cpu[channel];
                    if (channel!=2) detail<<",";
                }
                detail<<"]";
            }
            detail<<" maxError="<<multipleMaxError;
            if (!ok && report.empty()) report=detail.str();
            else report+=detail.str();
        }
    }


    // H3.4A: generate the 192x108 sky-view transfer LUT from the accepted
    // H3.2/H3.3 textures plus the authoritative Scene Sun.
    TextureHandle skyLut{};
    TextureHandle skyDepth{};
    BufferHandle skyReadback{};
    BufferHandle sceneSunUbo{};
    ShaderHandle skyPixel{};
    PipelineHandle skyPipeline{};
    float skyMaxError=0.0f;
    float skyApproximationMaxError=0.0f;
    if (ok) {
        constexpr std::uint32_t skyWidth=kAtmosphereSkyViewLutWidthV1;
        constexpr std::uint32_t skyHeight=kAtmosphereSkyViewLutHeightV1;
        constexpr std::uint32_t skyBytesPerRow=skyWidth*8u;
        static_assert(skyBytesPerRow%256u==0u);

        Float3 daySun{};
        if (!SunDirectionToLightFromAnglesV1(
                1.57079632679f,0.52359877559f,daySun)) {
            ok=false;
            fail("H3.4 day Sun direction");
        }
        DirectionalLight skyLight{};
        skyLight.directionToLight=daySun;
        skyLight.color={1.0f,1.0f,1.0f};
        skyLight.illuminanceLux=1.0f;
        LightingEnvironment skyEnvironment{};
        GpuDirectionalLightingV1 gpuSceneSun{};
        if (ok && !PackDirectionalLightingV1(
                skyLight,skyEnvironment,true,gpuSceneSun)) {
            ok=false;
            fail("H3.4 Scene Sun GPU pack");
        }
        std::array<std::uint8_t,256> sceneSunBytes{};
        std::memcpy(
            sceneSunBytes.data(),&gpuSceneSun,sizeof(gpuSceneSun));
        BufferDesc sceneSunDesc{};
        sceneSunDesc.sizeBytes=sceneSunBytes.size();
        sceneSunDesc.usage=
            static_cast<std::uint16_t>(BufferUsage::Uniform);
        sceneSunDesc.residency=MemoryResidency::HostVisible;
        sceneSunDesc.initialData=sceneSunBytes.data();
        sceneSunDesc.persistentMap=true;
        if (ok) sceneSunUbo=device.CreateBuffer(sceneSunDesc);

        TextureDesc skyDesc{};
        skyDesc.width=skyWidth;
        skyDesc.height=skyHeight;
        skyDesc.format=TextureFormat::RGBA16_Float;
        skyDesc.usage=
            static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
            static_cast<std::uint16_t>(TextureUsage::Sampled) |
            static_cast<std::uint16_t>(TextureUsage::CopySource);
        if (ok) skyLut=device.CreateTexture(skyDesc);

        TextureDesc skyDepthDesc{};
        skyDepthDesc.width=skyWidth;
        skyDepthDesc.height=skyHeight;
        skyDepthDesc.format=TextureFormat::Depth32_Float;
        skyDepthDesc.usage=
            static_cast<std::uint16_t>(TextureUsage::DepthStencil);
        if (ok) skyDepth=device.CreateTexture(skyDepthDesc);

        BufferDesc skyReadbackDesc{};
        skyReadbackDesc.sizeBytes=
            static_cast<std::uint64_t>(skyBytesPerRow)*skyHeight;
        skyReadbackDesc.usage=
            static_cast<std::uint16_t>(BufferUsage::CopyDestination);
        skyReadbackDesc.residency=MemoryResidency::Readback;
        if (ok) skyReadback=device.CreateBuffer(skyReadbackDesc);

        if (ok) {
            skyPixel=device.CreateShader(
                ShaderStage::Pixel,
                skyViewShaderSource,skyViewShaderBytes,
                "PSMain","ps_5_0");
        }

        GraphicsResourceBindingV1 skyBindings[4]{};
        skyBindings[0].binding=9u;
        skyBindings[0].kind=GraphicsResourceKindV1::UniformBuffer;
        skyBindings[0].stage=GraphicsResourceStageV1::Fragment;
        skyBindings[1].binding=10u;
        skyBindings[1].kind=GraphicsResourceKindV1::UniformBuffer;
        skyBindings[1].stage=GraphicsResourceStageV1::Fragment;
        skyBindings[2].binding=11u;
        skyBindings[2].kind=GraphicsResourceKindV1::SampledTexture2D;
        skyBindings[2].stage=GraphicsResourceStageV1::Fragment;
        skyBindings[2].addressU=GraphicsTextureAddressV1::Clamp;
        skyBindings[2].addressV=GraphicsTextureAddressV1::Clamp;
        skyBindings[3].binding=12u;
        skyBindings[3].kind=GraphicsResourceKindV1::SampledTexture2D;
        skyBindings[3].stage=GraphicsResourceStageV1::Fragment;
        skyBindings[3].addressU=GraphicsTextureAddressV1::Clamp;
        skyBindings[3].addressV=GraphicsTextureAddressV1::Clamp;
        const GraphicsResourceLayoutV1 skyLayout{
            1,skyBindings,4};
        if (ok && !IsGraphicsAtmosphereSkyViewLayoutV1(skyLayout)) {
            ok=false;
            fail("H3.4 sky-view resource layout validation");
        }

        PipelineDesc skyPipelineDesc=baseDesc;
        skyPipelineDesc.renderTargetFormats[0]=TextureFormat::RGBA16_Float;
        skyPipelineDesc.pixelShader=skyPixel;
        skyPipelineDesc.graphicsResourceLayoutV1=&skyLayout;
        skyPipelineDesc.sampledColorTextureV1=false;
        skyPipelineDesc.depthTest=false;
        skyPipelineDesc.depthWrite=false;
        if (ok && skyPixel)
            skyPipeline=device.CreatePipeline(skyPipelineDesc);

        ok=ok && sceneSunUbo && skyLut && skyDepth &&
           skyReadback && skyPixel && skyPipeline;
        if (!ok) fail("H3.4 native sky-view resources");

        if (ok) {
            const auto command=device.BeginCommandList();
            ok=static_cast<bool>(command);
            const float clear[4]={0,0,0,1};
            ok=ok &&
               device.TransitionTexture(
                   command,lut,TextureState::ShaderRead) &&
               device.TransitionTexture(
                   command,multipleLut,TextureState::ShaderRead) &&
               device.TransitionTexture(
                   command,skyLut,TextureState::ColorAttachment) &&
               device.TransitionTexture(
                   command,skyDepth,TextureState::DepthAttachment) &&
               device.BeginTextureRenderPass(
                   command,skyLut,skyDepth,clear);
            if (ok) {
                device.SetViewport(command,skyWidth,skyHeight);
                device.SetPipeline(command,skyPipeline);
                device.SetPushConstants(command,identity,64);
                ok=
                    device.BindGraphicsUniformBufferV1(
                        command,9u,sceneSunUbo) &&
                    device.BindGraphicsUniformBufferV1(
                        command,10u,atmosphereUbo) &&
                    device.BindGraphicsTexture2DV1(
                        command,11u,lut) &&
                    device.BindGraphicsTexture2DV1(
                        command,12u,multipleLut);
                device.BindVertexBuffer(
                    command,vertex,sizeof(ReferenceTriangle::Vertex));
                device.BindIndexBuffer(command,indexBuffer);
                device.DrawIndexed(command,3);
                device.EndRenderPass(command);
            }
            ok=ok &&
               device.TransitionTexture(
                   command,skyLut,TextureState::CopySource) &&
               device.CopyTextureToBuffer(
                   command,skyLut,skyReadback,0,skyBytesPerRow) &&
               device.TransitionBuffer(
                   command,skyReadback,BufferState::HostRead);
            if (command) device.EndCommandList(command);
            const auto fence=ok ? device.Submit(command) : 0u;
            ok=ok && fence!=0u && device.WaitForValue(fence);
            if (!ok)
                fail("H3.4 native sky-view render/readback submission");
        }

        struct SkyProbe { std::uint32_t x,y; };
        constexpr SkyProbe skyProbes[]{
            {96u,8u},
            {32u,45u},
            {160u,45u},
            {96u,53u},
            {96u,80u}
        };
        if (ok) {
            std::ostringstream detail;
            detail<<" H3.4 SKY";
            for (const auto probe : skyProbes) {
                std::array<std::uint16_t,4> half{};
                const std::uint64_t offset=
                    static_cast<std::uint64_t>(probe.y)*skyBytesPerRow+
                    static_cast<std::uint64_t>(probe.x)*8u;
                if (!device.ReadBuffer(
                        skyReadback,offset,half.data(),sizeof(half))) {
                    ok=false;
                    fail("H3.4 sky-view texel readback");
                    break;
                }
                const std::array<float,3> gpu{
                    atmosphere_detail::HalfToFloat(half[0]),
                    atmosphere_detail::HalfToFloat(half[1]),
                    atmosphere_detail::HalfToFloat(half[2])};

                const float u=
                    (static_cast<float>(probe.x)+0.5f)/
                    static_cast<float>(skyWidth);
                const float v=
                    (static_cast<float>(probe.y)+0.5f)/
                    static_cast<float>(skyHeight);
                Float3 camera{};
                Float3 viewDirection{};
                Float3 canonicalSun{};
                Float3 cpuLut{};
                Float3 cpuExact{};
                if (!AtmosphereSkyViewLutUvToRayV1(
                        atmosphere,cameraAltitudeMeters,daySun,u,v,
                        camera,viewDirection,canonicalSun) ||
                    !EvaluateAtmosphereSkyRadianceLutApproxV1(
                        atmosphere,camera,viewDirection,canonicalSun,
                        kAtmosphereSkyViewSamplesV1,cpuLut) ||
                    !EvaluateAtmosphereSkyRadianceV1(
                        atmosphere,camera,viewDirection,canonicalSun,
                        kAtmosphereSkyViewSamplesV1,cpuExact)) {
                    ok=false;
                    fail("H3.4 CPU sky-view oracles");
                    break;
                }

                detail<<" ["<<probe.x<<","<<probe.y<<":";
                for (std::size_t channel=0;channel<3;++channel) {
                    const float implementationError=
                        std::abs(gpu[channel]-cpuLut[channel]);
                    const float approximationError=
                        std::abs(cpuLut[channel]-cpuExact[channel]);
                    skyMaxError=(std::max)(
                        skyMaxError,implementationError);
                    skyApproximationMaxError=(std::max)(
                        skyApproximationMaxError,approximationError);
                    if (!std::isfinite(gpu[channel]) ||
                        gpu[channel]<0.0f ||
                        implementationError>0.001f)
                        ok=false;
                    detail<<gpu[channel]<<"/"<<cpuLut[channel]
                          <<"/"<<cpuExact[channel];
                    if (channel!=2) detail<<",";
                }
                detail<<"]";
            }
            detail<<" gpuLutMaxError="<<skyMaxError
                  <<" lutApproxMaxError="<<skyApproximationMaxError;
            if (!ok && report.empty()) report=detail.str();
            else report+=detail.str();
        }
    }

    // H3.4B: real background composite. Reuse the accepted sky/trans LUTs,
    // update the Scene Sun from unit-transfer generation to authored color/lux,
    // then verify arbitrary world-space view rays including the physical disk.
    TextureHandle backgroundTarget{};
    TextureHandle backgroundDepth{};
    BufferHandle backgroundReadback{};
    ShaderHandle backgroundPixel{};
    PipelineHandle backgroundPipeline{};
    if (ok) {
        Float3 backgroundSunDirection{};
        if (!SunDirectionToLightFromAnglesV1(
                1.57079632679f,0.52359877559f,
                backgroundSunDirection)) {
            ok=false;
            fail("H3.4B day Sun direction");
        }
        SceneLightingV1 backgroundLighting{};
        backgroundLighting.sun.directional.directionToLight=
            backgroundSunDirection;
        backgroundLighting.sun.directional.color={1.0f,0.97f,0.92f};
        backgroundLighting.sun.directional.illuminanceLux=3.6f;
        backgroundLighting.environment.ambientRadiance={0.0f,0.0f,0.0f};
        GpuDirectionalLightingV1 gpuBackgroundLighting{};
        if (!PackSceneLightingV1(
                backgroundLighting,gpuBackgroundLighting) ||
            !device.UpdateBuffer(
                sceneSunUbo,0,
                &gpuBackgroundLighting,sizeof(gpuBackgroundLighting))) {
            ok=false;
            fail("H3.4B Scene Sun update");
        }

        TextureDesc backgroundDesc{};
        backgroundDesc.width=1u;
        backgroundDesc.height=1u;
        backgroundDesc.format=TextureFormat::RGBA16_Float;
        backgroundDesc.usage=
            static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
            static_cast<std::uint16_t>(TextureUsage::CopySource);
        if (ok) backgroundTarget=device.CreateTexture(backgroundDesc);

        TextureDesc backgroundDepthDesc{};
        backgroundDepthDesc.width=1u;
        backgroundDepthDesc.height=1u;
        backgroundDepthDesc.format=TextureFormat::Depth32_Float;
        backgroundDepthDesc.usage=
            static_cast<std::uint16_t>(TextureUsage::DepthStencil);
        if (ok) backgroundDepth=device.CreateTexture(backgroundDepthDesc);

        BufferDesc backgroundReadbackDesc{};
        backgroundReadbackDesc.sizeBytes=256u;
        backgroundReadbackDesc.usage=
            static_cast<std::uint16_t>(BufferUsage::CopyDestination);
        backgroundReadbackDesc.residency=MemoryResidency::Readback;
        if (ok)
            backgroundReadback=device.CreateBuffer(backgroundReadbackDesc);

        if (ok) {
            backgroundPixel=device.CreateShader(
                ShaderStage::Pixel,
                backgroundShaderSource,backgroundShaderBytes,
                "PSMain","ps_5_0");
        }

        GraphicsResourceBindingV1 backgroundBindings[4]{};
        backgroundBindings[0].binding=9u;
        backgroundBindings[0].kind=GraphicsResourceKindV1::UniformBuffer;
        backgroundBindings[0].stage=GraphicsResourceStageV1::Fragment;
        backgroundBindings[1].binding=10u;
        backgroundBindings[1].kind=GraphicsResourceKindV1::UniformBuffer;
        backgroundBindings[1].stage=GraphicsResourceStageV1::Fragment;
        backgroundBindings[2].binding=11u;
        backgroundBindings[2].kind=GraphicsResourceKindV1::SampledTexture2D;
        backgroundBindings[2].stage=GraphicsResourceStageV1::Fragment;
        backgroundBindings[2].addressU=GraphicsTextureAddressV1::Clamp;
        backgroundBindings[2].addressV=GraphicsTextureAddressV1::Clamp;
        backgroundBindings[3].binding=13u;
        backgroundBindings[3].kind=GraphicsResourceKindV1::SampledTexture2D;
        backgroundBindings[3].stage=GraphicsResourceStageV1::Fragment;
        backgroundBindings[3].addressU=GraphicsTextureAddressV1::Clamp;
        backgroundBindings[3].addressV=GraphicsTextureAddressV1::Clamp;
        const GraphicsResourceLayoutV1 backgroundLayout{
            1,backgroundBindings,4};
        if (ok &&
            !IsGraphicsAtmosphereBackgroundLayoutV1(backgroundLayout)) {
            ok=false;
            fail("H3.4B background resource layout validation");
        }

        PipelineDesc backgroundPipelineDesc=baseDesc;
        backgroundPipelineDesc.renderTargetFormats[0]=
            TextureFormat::RGBA16_Float;
        backgroundPipelineDesc.pixelShader=backgroundPixel;
        backgroundPipelineDesc.graphicsResourceLayoutV1=&backgroundLayout;
        backgroundPipelineDesc.sampledColorTextureV1=false;
        backgroundPipelineDesc.depthTest=false;
        backgroundPipelineDesc.depthWrite=false;
        if (ok && backgroundPixel)
            backgroundPipeline=device.CreatePipeline(
                backgroundPipelineDesc);

        ok=ok && backgroundTarget && backgroundDepth &&
           backgroundReadback && backgroundPixel && backgroundPipeline;
        if (!ok) fail("H3.4B native background resources");

        struct BackgroundProbe {
            const char* label;
            Float3 direction;
            bool sunDisk;
        };
        const std::array<BackgroundProbe,3> backgroundProbes{{
            {"zenith",{0.0f,1.0f,0.0f},false},
            {"antiSunHorizon",{-1.0f,0.0f,0.0f},false},
            {"sunDisk",backgroundSunDirection,true}
        }};
        const Float3 backgroundCamera{
            0.0f,
            atmosphere.planetRadiusMeters+cameraAltitudeMeters,
            0.0f};

        if (ok) {
            std::ostringstream detail;
            detail<<" H3.4B BG";
            float backgroundMaxRelativeError=0.0f;
            for (const auto& probe : backgroundProbes) {
                auto probeVertices=fullscreen;
                for (auto& vtx : probeVertices) {
                    vtx.color[0]=probe.direction[0];
                    vtx.color[1]=probe.direction[1];
                    vtx.color[2]=probe.direction[2];
                }
                if (!device.UpdateBuffer(
                        vertex,0,probeVertices.data(),
                        sizeof(probeVertices))) {
                    ok=false;
                    fail("H3.4B background ray upload");
                    break;
                }

                const auto command=device.BeginCommandList();
                ok=ok && static_cast<bool>(command);
                const float clear[4]={0,0,0,1};
                ok=ok &&
                   device.TransitionBuffer(
                       command,backgroundReadback,
                       BufferState::CopyDestination) &&
                   device.TransitionTexture(
                       command,lut,TextureState::ShaderRead) &&
                   device.TransitionTexture(
                       command,skyLut,TextureState::ShaderRead) &&
                   device.TransitionTexture(
                       command,backgroundTarget,
                       TextureState::ColorAttachment) &&
                   device.TransitionTexture(
                       command,backgroundDepth,
                       TextureState::DepthAttachment) &&
                   device.BeginTextureRenderPass(
                       command,backgroundTarget,
                       backgroundDepth,clear);
                if (ok) {
                    device.SetViewport(command,1u,1u);
                    device.SetPipeline(command,backgroundPipeline);
                    device.SetPushConstants(command,identity,64);
                    ok=
                        device.BindGraphicsUniformBufferV1(
                            command,9u,sceneSunUbo) &&
                        device.BindGraphicsUniformBufferV1(
                            command,10u,atmosphereUbo) &&
                        device.BindGraphicsTexture2DV1(
                            command,11u,lut) &&
                        device.BindGraphicsTexture2DV1(
                            command,13u,skyLut);
                    device.BindVertexBuffer(
                        command,vertex,
                        sizeof(ReferenceTriangle::Vertex));
                    device.BindIndexBuffer(command,indexBuffer);
                    device.DrawIndexed(command,3);
                    device.EndRenderPass(command);
                }
                ok=ok &&
                   device.TransitionTexture(
                       command,backgroundTarget,
                       TextureState::CopySource) &&
                   device.CopyTextureToBuffer(
                       command,backgroundTarget,
                       backgroundReadback,0,256u) &&
                   device.TransitionBuffer(
                       command,backgroundReadback,
                       BufferState::HostRead);
                if (command) device.EndCommandList(command);
                const auto fence=ok ? device.Submit(command) : 0u;
                ok=ok && fence!=0u && device.WaitForValue(fence);
                if (!ok) {
                    fail("H3.4B background render/readback submission");
                    break;
                }

                std::array<std::uint16_t,4> half{};
                if (!device.ReadBuffer(
                        backgroundReadback,0,
                        half.data(),sizeof(half))) {
                    ok=false;
                    fail("H3.4B background pixel readback");
                    break;
                }
                const std::array<float,3> gpu{
                    atmosphere_detail::HalfToFloat(half[0]),
                    atmosphere_detail::HalfToFloat(half[1]),
                    atmosphere_detail::HalfToFloat(half[2])};
                Float3 cpu{};
                if (!EvaluateAtmosphereBackgroundRadianceLutApproxV1(
                        atmosphere,backgroundLighting.sun,
                        backgroundCamera,probe.direction,cpu)) {
                    ok=false;
                    fail("H3.4B CPU background oracle");
                    break;
                }

                detail<<" ["<<probe.label<<":";
                float gpuMagnitude=0.0f;
                for (std::size_t channel=0;channel<3;++channel) {
                    const float absoluteError=
                        std::abs(gpu[channel]-cpu[channel]);
                    const float scale=(std::max)(
                        1.0e-3f,std::abs(cpu[channel]));
                    const float relativeError=absoluteError/scale;
                    backgroundMaxRelativeError=(std::max)(
                        backgroundMaxRelativeError,relativeError);
                    const float allowed=
                        (std::max)(0.002f,0.003f*scale);
                    if (!std::isfinite(gpu[channel]) ||
                        gpu[channel]<0.0f ||
                        absoluteError>allowed)
                        ok=false;
                    gpuMagnitude+=gpu[channel];
                    detail<<gpu[channel]<<"/"<<cpu[channel];
                    if (channel!=2) detail<<",";
                }
                if (probe.sunDisk && gpuMagnitude<1000.0f)
                    ok=false;
                detail<<"]";
            }
            detail<<" maxRelativeError="
                  <<backgroundMaxRelativeError;
            if (!ok && report.empty()) report=detail.str();
            else report+=detail.str();
        }
    }

    if (backgroundPipeline) device.Destroy(backgroundPipeline);
    if (backgroundPixel) device.Destroy(backgroundPixel);
    if (backgroundReadback) device.Destroy(backgroundReadback);
    if (backgroundDepth) device.Destroy(backgroundDepth);
    if (backgroundTarget) device.Destroy(backgroundTarget);
    if (skyPipeline) device.Destroy(skyPipeline);
    if (skyPixel) device.Destroy(skyPixel);
    if (skyReadback) device.Destroy(skyReadback);
    if (skyDepth) device.Destroy(skyDepth);
    if (skyLut) device.Destroy(skyLut);
    if (sceneSunUbo) device.Destroy(sceneSunUbo);
    if (multiplePipeline) device.Destroy(multiplePipeline);
    if (multiplePixel) device.Destroy(multiplePixel);
    if (multipleReadback) device.Destroy(multipleReadback);
    if (multipleDepth) device.Destroy(multipleDepth);
    if (multipleLut) device.Destroy(multipleLut);
    if (vertex) device.Destroy(vertex);
    if (pipeline) device.Destroy(pipeline);
    if (pixel) device.Destroy(pixel);
    if (readback) device.Destroy(readback);
    if (depth) device.Destroy(depth);
    if (lut) device.Destroy(lut);
    if (atmosphereUbo) device.Destroy(atmosphereUbo);
    return ok;
}

} // namespace rhi_test
