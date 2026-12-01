#include "black_horizon_weather_graph.h"
#include <cstdlib>
#include <iostream>
#include <string>

using namespace black;
using namespace black::horizon;
namespace {
struct Fixture {
    FrameGraph graph;
    WeatherGraphInputsV1 inputs{};
    Fixture() {
        FrameGraphResourceDesc color{};
        color.texture.width=640;
        color.texture.height=360;
        color.texture.format=rhi::TextureFormat::RGBA16_Float;
        color.texture.usage=
            static_cast<std::uint16_t>(rhi::TextureUsage::RenderTarget) |
            static_cast<std::uint16_t>(rhi::TextureUsage::Sampled);
        color.transient=false;
        inputs.sceneHdr=graph.CreateResource("scene-hdr",color);
        FrameGraphResourceDesc depth{};
        depth.texture.width=640;
        depth.texture.height=360;
        depth.texture.format=rhi::TextureFormat::Depth32_Float;
        depth.texture.usage=
            static_cast<std::uint16_t>(rhi::TextureUsage::DepthStencil) |
            static_cast<std::uint16_t>(rhi::TextureUsage::Sampled);
        depth.transient=false;
        inputs.sceneDepth=graph.CreateResource("scene-depth",depth);
        FrameGraphResourceDesc swap{};
        swap.texture.width=640;
        swap.texture.height=360;
        swap.texture.format=rhi::TextureFormat::RGBA8_Unorm;
        swap.texture.usage=static_cast<std::uint16_t>(rhi::TextureUsage::RenderTarget);
        swap.transient=false;
        swap.imported=true;
        swap.hasInitialUsage=true;
        swap.initialUsage=FrameGraphUsage::Present;
        inputs.swapChain=graph.CreateResource("swap-chain",swap);
        inputs.scenePass=graph.AddPass("scene", {
            {inputs.sceneHdr,FrameGraphUsage::ColorAttachmentWrite},
            {inputs.sceneDepth,FrameGraphUsage::DepthAttachmentWrite}
        });
        inputs.width=640;
        inputs.height=360;
    }
};
}
int main() {
    int failures=0;
    auto check=[&](bool ok,const char* msg) {
        if(!ok){std::cerr<<"FAIL: "<<msg<<'\n';++failures;}
    };
    Fixture f;
    WeatherGraphPassesV1 out{};
    const auto clean=out;
    std::string error;
    WeatherGpuRequirementsV1 caps{};
    const auto resourceCount=f.graph.ResourceCount();
    const auto passCount=f.graph.PassCount();
    check(!AddWeatherHdrGraphV1(f.graph,f.inputs,caps,out,error) &&
          !error.empty() && f.graph.ResourceCount()==resourceCount &&
          f.graph.PassCount()==passCount && out.weatherPass==clean.weatherPass,
          "cannot declare sampled-depth weather pass without verified GPU capabilities");
    caps={true,true,true,true};
    auto bad=f.inputs;
    bad.sceneDepth=bad.sceneHdr;
    check(!AddWeatherHdrGraphV1(f.graph,bad,caps,out,error) &&
          f.graph.ResourceCount()==resourceCount &&
          f.graph.PassCount()==passCount,"resource aliases rejected before mutation");
    bad=f.inputs;
    bad.width=0;
    check(!AddWeatherHdrGraphV1(f.graph,bad,caps,out,error) &&
          f.graph.ResourceCount()==resourceCount &&
          f.graph.PassCount()==passCount,"invalid output size rejected");
    check(AddWeatherHdrGraphV1(f.graph,f.inputs,caps,out,error) &&
          error.empty() && out.weatherHdr && out.weatherPass && out.toneMapPass,
          "verified-capability plan declares weather HDR and tone-map passes");
    check(f.graph.ResourceCount()==resourceCount+1 &&
          f.graph.PassCount()==passCount+2,
          "weather graph adds one texture and two passes");
    CompiledFrameGraph compiled{};
    check(f.graph.Compile(compiled,error),"weather graph compiles");
    check(compiled.executionOrder.size()==3 &&
          compiled.executionOrder[0]==f.inputs.scenePass &&
          compiled.executionOrder[1]==out.weatherPass &&
          compiled.executionOrder[2]==out.toneMapPass,
          "scene -> weather -> tone-map dependency order is stable");
    bool colorRead=false,depthRead=false,weatherRead=false;
    for(const auto& barrier:compiled.barriers) {
        if(barrier.resource==f.inputs.sceneHdr &&
           barrier.after==FrameGraphUsage::ShaderRead)colorRead=true;
        if(barrier.resource==f.inputs.sceneDepth &&
           barrier.after==FrameGraphUsage::ShaderRead)depthRead=true;
        if(barrier.resource==out.weatherHdr &&
           barrier.after==FrameGraphUsage::ShaderRead)weatherRead=true;
    }
    check(colorRead&&depthRead&&weatherRead,
          "FrameGraph creates explicit scene-color, depth and weather-color shader read transitions");
    check(compiled.transientAllocationCount>=1,
          "weather HDR output has a transient allocation");
    // Original no-weather path still compiles separately, unchanged.
    Fixture old;
    const auto oldTone=old.graph.AddPass("hdr-tone-map",{
        {old.inputs.sceneHdr,FrameGraphUsage::ShaderRead},
        {old.inputs.swapChain,FrameGraphUsage::ColorAttachmentWrite}
    },{old.inputs.scenePass});
    CompiledFrameGraph oldCompiled{};
    check(old.graph.Compile(oldCompiled,error) &&
          oldCompiled.executionOrder.size()==2 &&
          oldCompiled.executionOrder[1]==oldTone,
          "pre-existing no-weather frame graph remains valid");
    std::cout<<(failures?"FAIL":"PASS")<<" weather graph declaration checks\n";
    return failures?EXIT_FAILURE:EXIT_SUCCESS;
}
