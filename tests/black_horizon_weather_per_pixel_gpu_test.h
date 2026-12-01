#pragma once
// H3.6B-006: multi-pixel native ShaderRead D32 + HDR perspective fog oracle.
// No live-renderer integration is implied by this isolated fixture.
#include "rhi/rhi_device.h"
#include "rhi_test_common.h"
#include "black_horizon_weather_composition.h"
#include "black_horizon_weather_dual_gpu_test.h" // half-float decoder
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <sstream>
#include <iomanip>
#include <string>
#include <vector>

namespace rhi_test {
inline bool VerifyWeatherPerPixelGpuV1(
    black::rhi::IDevice& device,
    black::rhi::TextureHandle scenePassDepth,
    black::rhi::PipelineHandle scenePipeline,
    black::rhi::PipelineDesc pipelineDesc,
    black::rhi::BufferHandle triangleVertices,
    black::rhi::BufferHandle triangleIndices,
    std::uint32_t w,std::uint32_t h,bool flipY,
    const char* canonicalShader,std::string& report) {
    using namespace black::rhi;
    using namespace black::horizon;
    if(!device.SupportsSampledDepth32V1() || !scenePassDepth ||
       !scenePipeline || !triangleVertices || !triangleIndices ||
       !canonicalShader || w<32 || h<32) {
        report="missing GPU per-pixel test preconditions";
        return false;
    }
    const auto pixel=device.CreateShader(ShaderStage::Pixel,
        canonicalShader,std::strlen(canonicalShader),"PSMain","ps_5_0");
    GraphicsResourceBindingV1 bindings[4]{};
    bindings[0].binding=3;
    bindings[1].binding=5;
    bindings[1].kind=GraphicsResourceKindV1::UniformBuffer;
    bindings[2].binding=7;
    bindings[3].binding=8;
    GraphicsResourceLayoutV1 layout{1,bindings,4};
    pipelineDesc.renderTargetFormats[0]=TextureFormat::RGBA16_Float;
    pipelineDesc.depthTest=false;
    pipelineDesc.depthWrite=false;
    pipelineDesc.pixelShader=pixel;
    pipelineDesc.graphicsResourceLayoutV1=&layout;
    const auto pipeline=pixel?device.CreatePipeline(pipelineDesc):PipelineHandle{};
    TextureDesc hdr{};
    hdr.width=w;hdr.height=h;
    hdr.format=TextureFormat::RGBA16_Float;
    hdr.usage=static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
              static_cast<std::uint16_t>(TextureUsage::Sampled);
    const auto source=device.CreateTexture(hdr);
    hdr.usage=static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
              static_cast<std::uint16_t>(TextureUsage::CopySource);
    const auto destination=device.CreateTexture(hdr);
    TextureDesc auxiliary{};
    auxiliary.width=w;auxiliary.height=h;
    auxiliary.format=TextureFormat::RGBA8_Unorm;
    auxiliary.usage=static_cast<std::uint16_t>(TextureUsage::RenderTarget);
    const auto dummy=device.CreateTexture(auxiliary);
    TextureDesc depthDesc{};
    depthDesc.width=w;depthDesc.height=h;
    depthDesc.format=TextureFormat::Depth32_Float;
    depthDesc.usage=static_cast<std::uint16_t>(TextureUsage::DepthStencil) |
                    static_cast<std::uint16_t>(TextureUsage::Sampled);
    const auto depth=device.CreateTexture(depthDesc);
    constexpr float sceneRadiance[4]={4.0f,0.75f,0.1f,1.0f};
    constexpr float clear[4]={0,0,0,1};
    constexpr float identity[16]={
       1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1
    };
    std::array<float,448> params{};
    params[0]=0.015f;params[1]=10.0f;params[2]=101.0f;params[3]=0.0f;
    params[4]=0.15f;params[5]=0.30f;params[6]=0.55f;params[7]=180.0f;
    params[8]=0;params[9]=0;params[10]=-1;params[11]=1.30f; // forward/tan(FOV/2)
    params[12]=1;params[13]=0;params[14]=0;params[15]=float(w)/float(h);
    params[16]=0;params[17]=1;params[18]=0;params[19]=0.5f;
    BufferDesc uniforms{};
    uniforms.sizeBytes=sizeof(params);
    uniforms.usage=static_cast<std::uint16_t>(BufferUsage::Uniform);
    uniforms.residency=MemoryResidency::HostVisible;
    uniforms.persistentMap=true;
    uniforms.initialData=params.data();
    const auto parameters=device.CreateBuffer(uniforms);
    const std::uint32_t rowPitch=static_cast<std::uint32_t>(
        (std::uint64_t(w)*8u+255u)&~std::uint64_t(255u));
    BufferDesc readbackDesc{};
    readbackDesc.sizeBytes=std::uint64_t(rowPitch)*h;
    readbackDesc.usage=static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    readbackDesc.residency=MemoryResidency::Readback;
    const auto readback=device.CreateBuffer(readbackDesc);
    bool ok=static_cast<bool>(pipeline)&&source&&destination&&dummy&&depth&&
            parameters&&readback;
    if(!ok)report="GPU resource/pipeline initialization: "+device.LastError();

    auto registry=MakeBuiltinWeatherRegistryV1();
    WeatherEnvironmentV1 environment{};
    FogLayerV1 fog{};
    fog.id="per_pixel_test";
    fog.modelId="fog.height.exp";
    fog.enabled=true;
    fog.parameters={params[0],0,0,0,params[7]};
    environment.fogLayers.push_back(fog);
    std::uint32_t centerX=0,centerY=0;
    ReferenceTriangle::CentroidPixel(w,h,flipY,centerX,centerY);
    const std::array<std::uint32_t,3> sampleX={
        centerX-w/10,centerX,centerX+w/10};
    // 0: sky, z=1 + coverage=0
    // 1: near geometry, z=0 + coverage=1
    // 2: synthetic opaque far-plane, z=1 + coverage=1
    // 3-6: height-varying sky/geometry, above/below datum, shifted start,
    // and a nearly homogeneous limit. Reuse resources only after fences.
    // Cases 0 and 2 still prove coverage independent of device depth.
    for(unsigned caseId=0;caseId<7 && ok;++caseId) {
        const bool drawGeometry=caseId==1 || caseId==5;
        const bool opaque=drawGeometry || caseId==2;
        params[20]=caseId<3 ? 0.0f : (caseId==6 ? 0.000001f : 0.045f);
        params[21]=caseId==3 ? 25.0f : (caseId==4 ? -12.0f : 0.0f);
        params[3]=caseId>=3 ? 2.0f : 0.0f;
        environment.fogLayers[0].parameters={
            params[0],params[20],0.0f,params[3],params[7]};
        if(!device.UpdateBuffer(parameters,0,params.data(),sizeof(params))) {
            ok=false;report="height fog uniform update: "+device.LastError();break;
        }
        const auto cmd=device.BeginCommandList();
        if(!cmd){report="begin command: "+device.LastError();ok=false;break;}
        ok=device.TransitionTexture(cmd,dummy,TextureState::ColorAttachment) &&
           device.TransitionTexture(cmd,depth,TextureState::DepthAttachment) &&
           device.BeginTextureRenderPass(cmd,dummy,depth,clear);
        if(ok) {
            if(drawGeometry) {
                device.SetViewport(cmd,w,h);
                device.SetPipeline(cmd,scenePipeline);
                device.SetPushConstants(cmd,identity,64);
                device.BindVertexBuffer(cmd,triangleVertices,
                    sizeof(ReferenceTriangle::Vertex));
                device.BindIndexBuffer(cmd,triangleIndices);
                device.DrawIndexed(cmd,3);
            }
            device.EndRenderPass(cmd);
        }
        const float hdrWithCoverage[4]={
            sceneRadiance[0],sceneRadiance[1],sceneRadiance[2],
            opaque ? 1.0f : 0.0f
        };
        if(ok)ok=device.TransitionTexture(cmd,source,TextureState::ColorAttachment) &&
                 device.TransitionTexture(cmd,scenePassDepth,TextureState::DepthAttachment) &&
                 device.BeginTextureRenderPass(cmd,source,scenePassDepth,hdrWithCoverage);
        if(ok)device.EndRenderPass(cmd);
        if(ok)ok=device.TransitionTexture(cmd,source,TextureState::ShaderRead) &&
                 device.TransitionTexture(cmd,depth,TextureState::ShaderRead) &&
                 device.TransitionTexture(cmd,destination,TextureState::ColorAttachment) &&
                 device.BeginTextureRenderPass(cmd,destination,scenePassDepth,clear);
        if(ok) {
            device.SetViewport(cmd,w,h);
            device.SetPipeline(cmd,pipeline);
            device.SetPushConstants(cmd,identity,64);
            ok=device.BindGraphicsTexture2DV1(cmd,3,source) &&
               device.BindGraphicsTexture2DV1(cmd,7,depth) &&
               device.BindGraphicsTexture2DV1(cmd,8,source) &&
               device.BindGraphicsUniformBufferV1(cmd,5,parameters);
            if(ok) {
                device.BindVertexBuffer(cmd,triangleVertices,
                    sizeof(ReferenceTriangle::Vertex));
                device.BindIndexBuffer(cmd,triangleIndices);
                device.DrawIndexed(cmd,3);
            }
            device.EndRenderPass(cmd);
        }
        if(ok)ok=device.TransitionTexture(cmd,destination,TextureState::CopySource) &&
                 device.TransitionBuffer(cmd,readback,BufferState::CopyDestination) &&
                 device.CopyTextureToBuffer(cmd,destination,readback,0,rowPitch) &&
                 device.TransitionBuffer(cmd,readback,BufferState::HostRead);
        device.EndCommandList(cmd);
        if(ok){
            const auto fence=device.Submit(cmd);
            ok=fence && device.WaitForValue(fence);
        }
        if(!ok){report="GPU per-pixel pass: "+device.LastError();break;}
        for(std::uint32_t px:sampleX) {
            std::uint16_t half[4]{};
            const auto offset=std::uint64_t(centerY)*rowPitch+std::uint64_t(px)*8;
            ok=device.ReadBuffer(readback,offset,half,sizeof(half));
            if(!ok){report="per-pixel readback: "+device.LastError();break;}
            const std::array<float,3> actual={
                HalfToFloatWeatherV1(half[0]),
                HalfToFloatWeatherV1(half[1]),
                HalfToFloatWeatherV1(half[2])};
            const float nx=2.0f*(float(px)+0.5f)/float(w)-1.0f;
            const float ny=1.0f-2.0f*(float(centerY)+0.5f)/float(h);
            const float rx=nx*params[11]*params[15],ry=ny*params[11];
            const float norm=std::sqrt(1+rx*rx+ry*ry);
            WeatherHdrInputV1 cpu{};
            cpu.ray.cameraWorldMeters={0,params[21],0};
            cpu.ray.cameraForward={0,0,-1};
            cpu.ray.unitDirection={rx/norm,ry/norm,-1/norm};
            cpu.depth.hasOpaqueSurface=opaque;
            cpu.depth.forwardZ=drawGeometry ? 0.0f:1.0f;
            cpu.depth.nearMeters=params[1];
            cpu.depth.farMeters=101.0f;
            cpu.depth.backgroundDistanceMeters=params[7];
            cpu.preWeatherHdr={sceneRadiance[0],sceneRadiance[1],sceneRadiance[2]};
            cpu.fogSourceRadiance={params[4],params[5],params[6]};
            WeatherOpticalResultV1 expected{};
            ok=EvaluateWeatherHdrReferenceV1(environment,registry,cpu,expected);
            if(!ok){report="CPU reference rejected camera ray";break;}
            for(int channel=0;channel<3;++channel) {
                if(!std::isfinite(actual[channel]) ||
                   std::abs(actual[channel]-expected.compositedHdr[channel])>0.012f) {
                    ok=false;
                    break;
                }
            }
            std::ostringstream line;
            line<<std::fixed<<std::setprecision(4)
                <<"case="<<caseId<<" x="<<px
                <<" gpuR="<<actual[0]
                <<" cpuR="<<expected.compositedHdr[0]<<"; ";
            report+=line.str();
            if(!ok){report+="HDR pixel diverged from CPU oracle";break;}
        }
    }
    if(readback)device.Destroy(readback);
    if(parameters)device.Destroy(parameters);
    if(depth)device.Destroy(depth);
    if(dummy)device.Destroy(dummy);
    if(destination)device.Destroy(destination);
    if(source)device.Destroy(source);
    if(pipeline)device.Destroy(pipeline);
    if(pixel)device.Destroy(pixel);
    return ok;
}
} // namespace rhi_test
