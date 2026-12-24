// BE-001: repeatedly load a serialized PSO library and destroy its device.
// A warm cache must actually hit; merely creating empty devices is not proof.
#include "rhi/rhi_device.h"
#include <windows.h>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

using namespace black::rhi;
namespace fs = std::filesystem;
constexpr char kVertex[] = R"(
struct Input { float3 p : POSITION; float3 c : COLOR; };
struct Output { float4 p : SV_POSITION; float3 c : COLOR; };
cbuffer Transform : register(b0) { row_major float4x4 worldViewProjection; }
Output VSMain(Input v) { Output o; o.p=mul(float4(v.p,1),worldViewProjection); o.c=v.c; return o; }
)";
constexpr char kPixel[] = R"(
struct Input { float4 p : SV_POSITION; float3 c : COLOR; };
float4 PSMain(Input v) : SV_TARGET { return float4(v.c,1); }
)";

int main() {
    std::cout << std::unitbuf;
    // Isolate from the user's existing cache, never remove it.
    wchar_t temp[MAX_PATH]{};
    if (!GetTempPathW(MAX_PATH, temp)) return 1;
    const auto runId = std::to_wstring(GetCurrentProcessId()) + L"-" +
        std::to_wstring(std::chrono::steady_clock::now().time_since_epoch().count());
    const fs::path testRoot = fs::path(temp) / (L"black-d3d12-lifetime-" + runId);
    if (!fs::create_directory(testRoot)) return 1;
    if (!SetEnvironmentVariableW(L"LOCALAPPDATA", testRoot.c_str())) return 1;
    DeviceDesc desc{};
    desc.gpuHint = std::getenv("BLACK_ENGINE_GPU");
    constexpr unsigned loops = 12;
    unsigned hits = 0;
    fs::path cacheFile;
    for (unsigned i = 0; i < loops; ++i) {
        std::string error;
        auto device = CreateDevice(Api::Direct3D, desc, error);
        if (!device) {
            std::cerr << "D3D12 unavailable: " << error << '\n';
            return i == 0 ? 77 : 1;
        }
        if (!i) std::cout << "Adapter: " << device->AdapterName() << '\n';
        const auto vs=device->CreateShader(ShaderStage::Vertex,kVertex,sizeof(kVertex)-1,"VSMain","vs_5_0");
        const auto ps=device->CreateShader(ShaderStage::Pixel,kPixel,sizeof(kPixel)-1,"PSMain","ps_5_0");
        PipelineDesc pd{};
        pd.vertexShader=vs;pd.pixelShader=ps;pd.renderTargetCount=1;
        pd.renderTargetFormats[0]=TextureFormat::RGBA8_Unorm;pd.depthFormat=TextureFormat::Depth32_Float;
        const auto pipeline=device->CreatePipeline(pd);
        if(!vs||!ps||!pipeline) { std::cerr << device->LastError() << '\n';return 1; }
        const auto ss=device->ShaderStartupStats();
        if (i==0 && ss.graphicsPsoCreates!=1) return 1;
        if (i>0 && ss.graphicsLibraryHits!=1) {
            std::cerr<<"Warm pipeline failed to load from the persisted library at iteration "<<i<<'\n';
            return 1;
        }
        hits+=static_cast<unsigned>(ss.graphicsLibraryHits);
        // Retire one real pipeline and prove the queue fence before destroying it.
        device->Destroy(pipeline);device->Destroy(vs);device->Destroy(ps);
        auto serial=device->Signal();
        if(!serial||!device->WaitForValue(serial)||device->CompletedValue()<serial)return 1;
        device.reset();
        std::cout<<"Cycle "<<i+1<<"/"<<loops<<" teardown succeeded; cache hits "<<hits<<'\n';
        if(i==0){
            const auto dir=testRoot/L"BlackEngine"/L"pso_cache";
            if(fs::exists(dir))for(auto const& entry:fs::directory_iterator(dir)) {
                if(entry.is_regular_file() && entry.path().extension()==L".bin" && entry.file_size()>0) {
                    if(!cacheFile.empty()) return 1;
                    cacheFile=entry.path();
                }
            }
            if(cacheFile.empty()){std::cerr<<"Pipeline library not persisted by this adapter\n";return 77;}
        }
    }
    if (hits != loops-1) return 1;
    // A real replacement refusal must leave the previous known-good cache
    // byte-for-byte intact. Use only this test's private disposable cache.
    const auto readCache = [&]() {
        std::ifstream in(cacheFile, std::ios::binary);
        return std::vector<char>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>{});
    };
    const auto baseline = readCache();
    if (baseline.empty()) return 1;
    {
        struct Lock { HANDLE h; ~Lock() { if(h!=INVALID_HANDLE_VALUE) CloseHandle(h); } } lock{
            CreateFileW(cacheFile.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr)};
        if(lock.h==INVALID_HANDLE_VALUE) return 1;
        std::string error;
        auto device=CreateDevice(Api::Direct3D,desc,error);
        if(!device) return 1;
        constexpr char kNewPixel[]=R"(
struct Input { float4 p : SV_POSITION; float3 c : COLOR; };
float4 PSMain(Input v) : SV_TARGET { return float4(v.c*0.5,1); }
)";
        const auto vs=device->CreateShader(ShaderStage::Vertex,kVertex,sizeof(kVertex)-1,"VSMain","vs_5_0");
        const auto ps=device->CreateShader(ShaderStage::Pixel,kNewPixel,sizeof(kNewPixel)-1,"PSMain","ps_5_0");
        PipelineDesc pd{};pd.vertexShader=vs;pd.pixelShader=ps;pd.renderTargetCount=1;
        pd.renderTargetFormats[0]=TextureFormat::RGBA8_Unorm;pd.depthFormat=TextureFormat::Depth32_Float;
        const auto pipeline=device->CreatePipeline(pd);
        if(!vs||!ps||!pipeline||device->ShaderStartupStats().graphicsPsoCreates!=1) return 1;
        device->Destroy(pipeline);device->Destroy(vs);device->Destroy(ps);
        const auto serial=device->Signal();
        if(!serial||!device->WaitForValue(serial)||device->CompletedValue()<serial) return 1;
        device.reset(); // the open read handle disallows replacement of the existing cache file
    }
    if(readCache()!=baseline) {std::cerr<<"Locked cache changed unexpectedly\n";return 1;}
    for(auto const& entry:fs::directory_iterator(cacheFile.parent_path()))
        if(entry.path()!=cacheFile) {std::cerr<<"Unexpected cache residue\n";return 1;}
    {
        std::string error;
        auto device=CreateDevice(Api::Direct3D,desc,error);
        if(!device) return 1;
        const auto vs=device->CreateShader(ShaderStage::Vertex,kVertex,sizeof(kVertex)-1,"VSMain","vs_5_0");
        const auto ps=device->CreateShader(ShaderStage::Pixel,kPixel,sizeof(kPixel)-1,"PSMain","ps_5_0");
        PipelineDesc pd{};pd.vertexShader=vs;pd.pixelShader=ps;pd.renderTargetCount=1;
        pd.renderTargetFormats[0]=TextureFormat::RGBA8_Unorm;pd.depthFormat=TextureFormat::Depth32_Float;
        const auto pipeline=device->CreatePipeline(pd);
        if(!vs||!ps||!pipeline||device->ShaderStartupStats().graphicsLibraryHits!=1) return 1;
        device->Destroy(pipeline);device->Destroy(vs);device->Destroy(ps);
        const auto serial=device->Signal();
        if(!serial||!device->WaitForValue(serial)||device->CompletedValue()<serial) return 1;
    }
    std::cout<<"Locked cache publication refusal and original warm reload PASS\n";
    std::cout<<"BE-001 cache-lifetime PASS; "<<loops+2<<" device lifetimes, "<<hits+1<<" warm cache hits\n";
    // The test directory contains only newly generated, uniquely named cache evidence.
    return 0;
}
