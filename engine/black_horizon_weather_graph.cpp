#include "black_horizon_weather_graph.h"
#include <limits>
#include <utility>
#include <vector>

namespace black::horizon {
bool AddWeatherHdrGraphV1(FrameGraph& graph,
                          const WeatherGraphInputsV1& inputs,
                          const WeatherGpuRequirementsV1& capabilities,
                          WeatherGraphPassesV1& output,
                          std::string& error) {
    if(!inputs.sceneHdr || !inputs.sceneDepth || !inputs.swapChain ||
       !inputs.scenePass || inputs.width==0 || inputs.height==0) {
        error="Weather graph requires valid scene HDR/depth/swapchain resources and scene pass";
        return false;
    }
    if(inputs.sceneHdr==inputs.sceneDepth ||
       inputs.sceneHdr==inputs.swapChain ||
       inputs.sceneDepth==inputs.swapChain) {
        error="Weather graph input resources must be distinct";
        return false;
    }
    if(!capabilities.sampledDepth32 ||
       !capabilities.sampledHdr16 ||
       !capabilities.dualSampledTextures ||
       !capabilities.depthShaderReadTransition) {
        error="Weather graph requires verified depth-SRV, HDR-SRV, dual bind, and depth state transition capabilities";
        return false;
    }
    // Graph-owned transient RGBA16F output ensures input scene HDR is never
    // read and written in the same pass; no accidental feedback loop.
    FrameGraphResourceDesc weatherDesc{};
    weatherDesc.texture.width=inputs.width;
    weatherDesc.texture.height=inputs.height;
    weatherDesc.texture.format=rhi::TextureFormat::RGBA16_Float;
    weatherDesc.texture.usage=
        static_cast<std::uint16_t>(rhi::TextureUsage::RenderTarget) |
        static_cast<std::uint16_t>(rhi::TextureUsage::Sampled);
    weatherDesc.transient=true;
    weatherDesc.imported=false;

    WeatherGraphPassesV1 temp{};
    temp.weatherHdr=graph.CreateResource("weather-hdr",weatherDesc);
    if(!temp.weatherHdr) {
        error="Weather graph could not create HDR output resource";
        return false;
    }
    temp.weatherPass=graph.AddPass("weather-hdr-composite", {
        {inputs.sceneHdr, FrameGraphUsage::ShaderRead},
        {inputs.sceneDepth,FrameGraphUsage::ShaderRead},
        {temp.weatherHdr, FrameGraphUsage::ColorAttachmentWrite}
    },{inputs.scenePass});
    temp.toneMapPass=graph.AddPass("weather-hdr-tone-map", {
        {temp.weatherHdr, FrameGraphUsage::ShaderRead},
        {inputs.swapChain,FrameGraphUsage::ColorAttachmentWrite}
    },{temp.weatherPass});
    if(!temp.weatherPass || !temp.toneMapPass) {
        error="Weather graph could not create HDR passes";
        return false;
    }
    output=temp;
    error.clear();
    return true;
}
} // namespace black::horizon
