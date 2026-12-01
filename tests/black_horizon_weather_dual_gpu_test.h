#pragma once
// H3.6B-005: native dual-input HDR color + real D32 depth GPU proof.
// This is an isolated shader test, not an opt-in renderer feature.
#include "rhi/rhi_device.h"
#include "rhi_test_common.h"
#include "black_horizon_weather_composition.h"
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <limits>
#include <sstream>
#include <string>

namespace rhi_test {
inline float HalfToFloatWeatherV1(std::uint16_t bits) noexcept {
    const float sign=(bits&0x8000u) ? -1.0f:1.0f;
    const unsigned exponent=(bits>>10)&0x1fu;
    const unsigned mantissa=bits&0x3ffu;
    if (exponent==31u)
        return mantissa ? std::numeric_limits<float>::quiet_NaN()
                        : sign*std::numeric_limits<float>::infinity();
    if (exponent==0u)
        return sign*std::ldexp(float(mantissa)/1024.0f,-14);
    return sign*std::ldexp(1.0f+float(mantissa)/1024.0f,int(exponent)-15);
}
inline bool VerifyWeatherDualGpuV1(
    black::rhi::IDevice& device,
    black::rhi::TextureHandle unsampledDepth,
    black::rhi::PipelineHandle scenePipeline,
    black::rhi::PipelineDesc weatherPipelineDesc,
    black::rhi::BufferHandle vertices,
    black::rhi::BufferHandle indices,
    std::uint32_t width,std::uint32_t height,
    bool flipY,
    const char* pixelShaderSource,
    std::string& report) {
    using namespace black::rhi;
    using namespace black::horizon;
    if (!device.SupportsSampledDepth32V1() || !unsampledDepth || !scenePipeline ||
        !vertices || !indices || !width || !height || !pixelShaderSource) {
        report="weather dual test requires sampled D32 and valid scene fixture";
        return false;
    }
    const auto weatherPixel=device.CreateShader(
        ShaderStage::Pixel,pixelShaderSource,std::strlen(pixelShaderSource),
        "PSMain","ps_5_0");
    GraphicsResourceBindingV1 bindings[3]{};
    bindings[0].binding=3;
    bindings[1].binding=5;
    bindings[1].kind=GraphicsResourceKindV1::UniformBuffer;
    bindings[2].binding=7;
    GraphicsResourceLayoutV1 layout{1,bindings,3};
    weatherPipelineDesc.pixelShader=weatherPixel;
    weatherPipelineDesc.renderTargetFormats[0]=TextureFormat::RGBA16_Float;
    weatherPipelineDesc.depthTest=false;
    weatherPipelineDesc.depthWrite=false;
    weatherPipelineDesc.graphicsResourceLayoutV1=&layout;
    const auto weatherPipeline=weatherPixel ? device.CreatePipeline(weatherPipelineDesc) : PipelineHandle{};

    TextureDesc rgbDesc{};
    rgbDesc.width=width;rgbDesc.height=height;
    rgbDesc.format=TextureFormat::RGBA16_Float;
    rgbDesc.usage=static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
                  static_cast<std::uint16_t>(TextureUsage::Sampled);
    const auto sceneHdr=device.CreateTexture(rgbDesc);
    rgbDesc.usage=static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
                  static_cast<std::uint16_t>(TextureUsage::CopySource);
    const auto weatherHdr=device.CreateTexture(rgbDesc);
    TextureDesc dummyDesc{};
    dummyDesc.width=width;dummyDesc.height=height;
    dummyDesc.format=TextureFormat::RGBA8_Unorm;
    dummyDesc.usage=static_cast<std::uint16_t>(TextureUsage::RenderTarget);
    const auto dummy=device.CreateTexture(dummyDesc);
    TextureDesc depthDesc{};
    depthDesc.width=width;depthDesc.height=height;
    depthDesc.format=TextureFormat::Depth32_Float;
    depthDesc.usage=static_cast<std::uint16_t>(TextureUsage::DepthStencil) |
                    static_cast<std::uint16_t>(TextureUsage::Sampled);
    const auto sampledDepth=device.CreateTexture(depthDesc);

    std::array<float,64> params{};
    params[0]=0.025f; params[1]=1.0f; params[2]=101.0f; params[3]=0.0f;
    params[4]=0.15f; params[5]=0.30f; params[6]=0.55f; params[7]=101.0f;
    BufferDesc uniformDesc{};
    uniformDesc.sizeBytes=256;
    uniformDesc.usage=static_cast<std::uint16_t>(BufferUsage::Uniform);
    uniformDesc.residency=MemoryResidency::HostVisible;
    uniformDesc.initialData=params.data();
    const auto uniform=device.CreateBuffer(uniformDesc);

    const std::uint32_t rowPitch=static_cast<std::uint32_t>(
        (std::uint64_t(width)*8u+255u)&~std::uint64_t(255u));
    BufferDesc readbackDesc{};
    readbackDesc.sizeBytes=std::uint64_t(rowPitch)*height;
    readbackDesc.usage=static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    readbackDesc.residency=MemoryResidency::Readback;
    const auto readback=device.CreateBuffer(readbackDesc);
    bool ok=weatherPipeline && sceneHdr && weatherHdr && dummy &&
            sampledDepth && uniform && readback;
    if(!ok)report="create dual HDR+D32 resources/pipeline: "+device.LastError();
    constexpr float identity[16]={
        1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1
    };
    constexpr float hdrScene[4]={4.0f,0.75f,0.10f,1.0f};
    constexpr float black[4]={0,0,0,1};
    const auto registry=MakeBuiltinWeatherRegistryV1();
    WeatherEnvironmentV1 environment{};
    FogLayerV1 fog{};
    fog.id="gpu_reference";
    fog.enabled=true;
    fog.modelId="fog.height.exp";
    fog.parameters={params[0],0,0,0,101};
    environment.fogLayers.push_back(fog);
    std::uint32_t x=0,y=0;
    ReferenceTriangle::CentroidPixel(width,height,flipY,x,y);
    for(int drawScene=0;drawScene<2 && ok;++drawScene) {
        const auto command=device.BeginCommandList();
        if(!command){ok=false;report="begin GPU command: "+device.LastError();break;}
        // Step A: depth is genuinely written by the native geometry pass.
        ok=device.TransitionTexture(command,dummy,TextureState::ColorAttachment) &&
           device.TransitionTexture(command,sampledDepth,TextureState::DepthAttachment) &&
           device.BeginTextureRenderPass(command,dummy,sampledDepth,black);
        if(ok) {
            if(drawScene) {
                device.SetViewport(command,width,height);
                device.SetPipeline(command,scenePipeline);
                device.SetPushConstants(command,identity,64);
                device.BindVertexBuffer(command,vertices,sizeof(ReferenceTriangle::Vertex));
                device.BindIndexBuffer(command,indices);
                device.DrawIndexed(command,3);
            }
            device.EndRenderPass(command);
        }
        // Step B: HDR source contains radiance > 1, verified by the output.
        if(ok)ok=device.TransitionTexture(command,sceneHdr,TextureState::ColorAttachment) &&
                 device.TransitionTexture(command,unsampledDepth,TextureState::DepthAttachment) &&
                 device.BeginTextureRenderPass(command,sceneHdr,unsampledDepth,hdrScene);
        if(ok)device.EndRenderPass(command);
        // Step C: two independent ShaderRead resources, separate HDR output.
        if(ok)ok=device.TransitionTexture(command,sceneHdr,TextureState::ShaderRead) &&
                 device.TransitionTexture(command,sampledDepth,TextureState::ShaderRead) &&
                 device.TransitionTexture(command,weatherHdr,TextureState::ColorAttachment) &&
                 device.BeginTextureRenderPass(command,weatherHdr,unsampledDepth,black);
        if(ok) {
            device.SetViewport(command,width,height);
            device.SetPipeline(command,weatherPipeline);
            device.SetPushConstants(command,identity,64);
            ok=device.BindGraphicsTexture2DV1(command,3,sceneHdr) &&
               device.BindGraphicsTexture2DV1(command,7,sampledDepth) &&
               device.BindGraphicsUniformBufferV1(command,5,uniform);
            if(ok) {
                device.BindVertexBuffer(command,vertices,sizeof(ReferenceTriangle::Vertex));
                device.BindIndexBuffer(command,indices);
                device.DrawIndexed(command,3);
            }
            device.EndRenderPass(command);
        }
        if(ok)ok=device.TransitionTexture(command,weatherHdr,TextureState::CopySource) &&
                 device.TransitionBuffer(command,readback,BufferState::CopyDestination) &&
                 device.CopyTextureToBuffer(command,weatherHdr,readback,0,rowPitch) &&
                 device.TransitionBuffer(command,readback,BufferState::HostRead);
        device.EndCommandList(command);
        if(ok) {
            const auto fence=device.Submit(command);
            ok=fence && device.WaitForValue(fence);
        }
        if(!ok){report="dual GPU render/copy: "+device.LastError();break;}
        std::uint16_t half[4]{};
        const std::uint64_t offset=std::uint64_t(y)*rowPitch+
                                   std::uint64_t(x)*8u;
        ok=device.ReadBuffer(readback,offset,half,sizeof(half));
        if(!ok){report="HDR readback: "+device.LastError();break;}
        const std::array<float,3> measured={
            HalfToFloatWeatherV1(half[0]),
            HalfToFloatWeatherV1(half[1]),
            HalfToFloatWeatherV1(half[2])
        };
        WeatherHdrInputV1 ref{};
        ref.ray.cameraWorldMeters={0,0,0};
        ref.ray.unitDirection={0,0,-1};
        ref.ray.cameraForward={0,0,-1};
        ref.depth.hasOpaqueSurface=drawScene!=0;
        ref.depth.forwardZ=drawScene ? 0.0f:1.0f;
        ref.depth.nearMeters=1.0f;
        ref.depth.farMeters=101.0f;
        ref.depth.backgroundDistanceMeters=101.0f;
        ref.preWeatherHdr={hdrScene[0],hdrScene[1],hdrScene[2]};
        ref.fogSourceRadiance={params[4],params[5],params[6]};
        WeatherOpticalResultV1 expected{};
        ok=EvaluateWeatherHdrReferenceV1(environment,registry,ref,expected);
        std::ostringstream os;
        os<<std::fixed<<std::setprecision(5)
          <<"case="<<drawScene
          <<" R,G,B=("<<measured[0]<<","<<measured[1]<<","<<measured[2]<<")"
          <<" CPU=("<<expected.compositedHdr[0]<<","
          <<expected.compositedHdr[1]<<","<<expected.compositedHdr[2]<<"); ";
        report+=os.str();
        if(!ok)break;
        for(unsigned channel=0;channel<3;++channel) {
            const float difference=std::abs(
                measured[channel]-expected.compositedHdr[channel]);
            if(!std::isfinite(measured[channel]) || difference>0.035f)
                ok=false;
        }
        if(!ok)report+="GPU result differs from CPU reference; ";
    }
    if(readback)device.Destroy(readback);
    if(uniform)device.Destroy(uniform);
    if(sampledDepth)device.Destroy(sampledDepth);
    if(dummy)device.Destroy(dummy);
    if(weatherHdr)device.Destroy(weatherHdr);
    if(sceneHdr)device.Destroy(sceneHdr);
    if(weatherPipeline)device.Destroy(weatherPipeline);
    if(weatherPixel)device.Destroy(weatherPixel);
    return ok;
}
} // namespace rhi_test
