#pragma once
// H3.6B-003: FrameGraph *declaration* for depth-aware HDR weather.
// No native backend capabilities are implied. The calling renderer must
// provide evidence that depth sampling and dual texture bindings work.
#include "frame_graph.h"
#include <cstdint>
#include <string>

namespace black::horizon {

struct WeatherGpuRequirementsV1 {
    bool sampledDepth32 = false;
    bool sampledHdr16 = false;
    bool dualSampledTextures = false;
    bool depthShaderReadTransition = false;
};

struct WeatherGraphInputsV1 {
    FrameGraphResource sceneHdr{};
    FrameGraphResource sceneDepth{};
    FrameGraphResource swapChain{};
    FrameGraphPass scenePass{};
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

struct WeatherGraphPassesV1 {
    FrameGraphResource weatherHdr{};
    FrameGraphPass weatherPass{};
    FrameGraphPass toneMapPass{};
};

// Only declares resources and dependencies. Shader dispatch, depth views,
// command buffer recording, pipeline execution and device retirement are NOT
// implemented by this function. Failure before graph mutation is guaranteed
// for invalid inputs/unsupported capabilities. The caller's output remains
// unchanged on failure.
bool AddWeatherHdrGraphV1(FrameGraph& graph,
                          const WeatherGraphInputsV1& inputs,
                          const WeatherGpuRequirementsV1& capabilities,
                          WeatherGraphPassesV1& output,
                          std::string& error);

} // namespace black::horizon
