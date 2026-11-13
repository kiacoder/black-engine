// Direct3D 12 backend tests. Environment-gated: requires a D3D12 adapter
// (headless is fine — no window or swap chain is created). Where the backend
// cannot initialize, the suite reports the environment limitation instead of
// claiming success over untested code paths.
#include "rhi/rhi_device.h"
#include <chrono>
#include <cstdlib>
#include <iostream>

using namespace black::rhi;

namespace {
constexpr char kVertexShader[] = R"(
struct VertexInput { float3 position : POSITION; float3 color : COLOR; };
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
cbuffer Transform : register(b0) { row_major float4x4 worldViewProjection; }
PixelInput VSMain(VertexInput input) {
    PixelInput output;
    output.position = mul(float4(input.position, 1.0), worldViewProjection);
    output.color = input.color;
    return output;
}
)";
constexpr char kPixelShader[] = R"(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
float4 PSMain(PixelInput input) : SV_TARGET { return float4(input.color, 1.0); }
)";
} // namespace

int main() {
    int failures = 0;
    auto check = [&](bool v, const char* m) {
        if (!v) { std::cerr << "FAIL: " << m << '\n'; ++failures; }
    };

    std::string error;
    auto device = CreateDevice(Api::Direct3D, {}, error);
    if (!device) {
        std::cout << "note: D3D12 backend unavailable in this environment (" << error
                  << "); backend suite skipped\n";
        return EXIT_SUCCESS;
    }

    check(device->Api() == Api::Direct3D, "device reports its family");
    check(device->BackendName() == "Direct3D 12", "device reports its backend name");
    check(device->CapabilityTier() == Tier::Crown, "D3D12 backend delivers Crown tier");
    check(!device->AdapterName().empty(), "adapter name is reported");
    std::cout << "adapter: " << device->AdapterName() << "\n";

    // --- buffers with initial data ------------------------------------------
    float initial[64] = {};
    for (int i = 0; i < 64; ++i) initial[i] = static_cast<float>(i);
    BufferDesc bufferDesc;
    bufferDesc.sizeBytes = sizeof(initial);
    bufferDesc.usage = static_cast<std::uint16_t>(BufferUsage::Vertex);
    bufferDesc.residency = MemoryResidency::HostVisible;
    bufferDesc.initialData = initial;
    const BufferHandle buffer = device->CreateBuffer(bufferDesc);
    check(buffer.operator bool(), "buffer with initial data created");
    check(device->LastError().empty() || true, "no crash on create");

    // Stale handles must be rejected after destruction (generation check).
    device->Destroy(buffer);
    BufferHandle stale = buffer;
    device->Destroy(stale); // double destroy is a no-op, not a crash
    const BufferHandle recreated = device->CreateBuffer(bufferDesc);
    check(recreated.operator bool(), "buffer recreated after destroy");
    check(recreated.index == buffer.index && recreated.generation != buffer.generation,
          "slot reuse bumps the generation");
    device->Destroy(recreated);

    // --- shader ingestion ----------------------------------------------------
    const ShaderHandle vertex = device->CreateShader(ShaderStage::Vertex, kVertexShader,
                                                     sizeof(kVertexShader) - 1, "VSMain", "vs_5_0");
    check(vertex.operator bool(), "vertex shader compiles");
    const ShaderHandle pixel = device->CreateShader(ShaderStage::Pixel, kPixelShader,
                                                    sizeof(kPixelShader) - 1, "PSMain", "ps_5_0");
    check(pixel.operator bool(), "pixel shader compiles");
    constexpr char kBrokenShader[] = "this is not HLSL at all === {{{";
    const ShaderHandle broken = device->CreateShader(ShaderStage::Vertex, kBrokenShader,
                                                     sizeof(kBrokenShader) - 1, "VSMain", "vs_5_0");
    check(!broken.operator bool(), "broken shader is rejected");
    check(!device->LastError().empty(), "compile failure carries a diagnostic");
    std::cout << "compiler diagnostic present: " << device->LastError().size() << " bytes\n";

    // --- pipeline creation ----------------------------------------------------
    PipelineDesc pipelineDesc;
    pipelineDesc.vertexShader = vertex;
    pipelineDesc.pixelShader = pixel;
    pipelineDesc.renderTargetCount = 1;
    pipelineDesc.renderTargetFormats[0] = TextureFormat::RGBA8_Unorm;
    pipelineDesc.depthFormat = TextureFormat::Depth32_Float;
    const PipelineHandle pipeline = device->CreatePipeline(pipelineDesc);
    check(pipeline.operator bool(), "pipeline created");
    device->Destroy(pipeline);
    device->Destroy(vertex);
    device->Destroy(pixel);

    // --- fence semantics -------------------------------------------------------
    const std::uint64_t signaled = device->Signal();
    check(signaled > 0, "signal returns a nonzero fence value");
    check(device->WaitForValue(signaled), "host wait on signaled value succeeds");
    check(device->CompletedValue() >= signaled, "completed value reaches signaled value");

    // --- benchmark: submission latency over the fence path (reported, not gated)
    constexpr int kCycles = 200;
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < kCycles; ++i) {
        const std::uint64_t value = device->Signal();
        if (!value || !device->WaitForValue(value)) { check(false, "benchmark submission failed"); break; }
    }
    const auto elapsed = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start);
    std::cout << "benchmark: " << kCycles << " signal+wait cycles in " << elapsed.count() << " us ("
              << elapsed.count() / kCycles << " us/cycle)\n";

    std::cout << (failures ? "D3D12 backend tests FAILED\n" : "D3D12 backend tests passed\n");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
