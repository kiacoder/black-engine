#include "black_horizon_textured_pbr_rhi_test.h"
#include "shaders/black_horizon_uv_normal_sources.h"
#include "shaders/black_horizon_uv_textured_pbr_sources.h"
#include "shaders/black_horizon_normal_mapped_pbr_sources.h"
#include "shaders/black_horizon_sampled_sources.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string_view>
#include <vector>

using namespace black::rhi;
namespace shaders=black::horizon::shaders;
namespace {
constexpr char baseVertexDx[] = R"(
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
constexpr char baseVertexVk[] = R"(#version 450
layout(push_constant) uniform Push { mat4 worldViewProjection; } pushConstants;
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 color;
layout(location = 2) in vec4 instanceRow0;
layout(location = 3) in vec4 instanceRow1;
layout(location = 4) in vec4 instanceRow2;
layout(location = 5) in vec4 instanceRow3;
layout(location = 0) out vec3 fragColor;
void main() {
    mat4 instanceWvp = mat4(instanceRow0, instanceRow1, instanceRow2, instanceRow3);
    mat4 wvp = (instanceRow3.w != 0.0 || instanceRow0.x != 0.0 || instanceRow1.y != 0.0 || instanceRow2.z != 0.0)
        ? instanceWvp : pushConstants.worldViewProjection;
    gl_Position = wvp * vec4(position, 1.0);
    fragColor = color;
}
)";

int Run(const std::string_view mode) {
    const bool warp=mode=="warp",vk=mode=="vulkan";
    if(!warp&&!vk&&mode!="d3d12")return EXIT_FAILURE;
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackMeshMaterialSidecarRanges");
    if(!hwnd)return EXIT_FAILURE;
    struct Window{HWND h;~Window(){DestroyWindow(h);}} window{hwnd};
    RECT rect{};GetClientRect(hwnd,&rect);
    const auto w=static_cast<std::uint32_t>(rect.right),h=static_cast<std::uint32_t>(rect.bottom);
    DeviceDesc dd{};dd.nativeWindow=hwnd;dd.surfaceWidth=w;dd.surfaceHeight=h;dd.vsync=false;dd.gpuHint=warp?"warp":"nvidia";
    std::string error;auto device=CreateDevice(vk?Api::Vulkan:Api::Direct3D,dd,error);
    if(!device){std::cerr<<error<<'\n';return EXIT_FAILURE;}
    const bool software=device->IsVerifiedSoftwareAdapterV1();
    std::cout<<"Packed material adapter="<<device->AdapterName()<<" backend="<<(vk?"Vulkan":"Direct3D 12")
             <<" software verified="<<(software?"yes":"no")<<'\n';
    if(software!=warp||(!warp&&device->AdapterName().find("NVIDIA")==std::string::npos)||
       !device->SupportsMaterialVertexBufferRangesV1())return EXIT_FAILURE;
    const auto choose=[&](const char* dx,const char* gl){return vk?gl:dx;};
    const auto* baseVs=choose(baseVertexDx,baseVertexVk);
    const auto baseVertex=device->CreateShader(ShaderStage::Vertex,baseVs,std::strlen(baseVs),"VSMain","vs_5_0");
    if(!baseVertex)return EXIT_FAILURE;
    PipelineDesc base{};base.vertexShader=baseVertex;base.renderTargetFormats[0]=TextureFormat::RGBA8_Unorm;base.depthFormat=TextureFormat::Depth32_Float;
    const auto swap=device->CreateSwapChain(dd);
    TextureDesc depthDesc{};depthDesc.width=w;depthDesc.height=h;depthDesc.format=TextureFormat::Depth32_Float;
    depthDesc.usage=static_cast<std::uint16_t>(TextureUsage::DepthStencil)|static_cast<std::uint16_t>(TextureUsage::CopySource);
    const auto depth=device->CreateTexture(depthDesc);
    BufferDesc vd{};vd.sizeBytes=sizeof(rhi_test::ReferenceTriangle::vertices);vd.usage=static_cast<std::uint16_t>(BufferUsage::Vertex);
    vd.residency=MemoryResidency::HostVisible;vd.initialData=rhi_test::ReferenceTriangle::vertices;
    const auto vertex=device->CreateBuffer(vd);
    constexpr std::uint32_t indices[]{0,1,2};
    BufferDesc id{};id.sizeBytes=sizeof(indices);id.usage=static_cast<std::uint16_t>(BufferUsage::Index);id.residency=MemoryResidency::HostVisible;id.initialData=indices;
    const auto index=device->CreateBuffer(id);
    if(!swap||!depth||!vertex||!index)return EXIT_FAILURE;
    constexpr float identity[]{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    const auto* tone=choose(shaders::kHdrSceneCompositePixelHlsl,shaders::kHdrSceneCompositePixelGlsl);
    std::vector<std::uint8_t> plain,mappedReference;
    for(bool mapped:{false,true}){
        const auto* materialVs=mapped?choose(shaders::kNormalMappedPbrVertexHlsl,shaders::kNormalMappedPbrVertexGlsl):
            choose(shaders::kUvNormalVertexHlsl,shaders::kUvNormalVertexGlsl);
        const auto* materialPs=mapped?choose(shaders::kNormalMappedPbrPixelHlsl,shaders::kNormalMappedPbrPixelGlsl):
            choose(shaders::kUvTexturedPbrPixelHlsl,shaders::kUvTexturedPbrPixelGlsl);
        std::vector<std::uint8_t> separate,packed;
        for(bool packedMode:{false,true}){
            std::string report;
            auto& out=packedMode?packed:separate;
            bool ok=rhi_test::VerifyVaryingUvGpu(*device,base,swap,depth,vertex,index,w,h,identity,!vk,
                materialVs,std::strlen(materialVs),materialPs,std::strlen(materialPs),tone,std::strlen(tone),
                report,mapped,packedMode,&out);
            std::cout<<(mapped?"Normal mapped":"Textured")<<" "<<(packedMode?"packed":"separate")<<": "<<report<<'\n';
            if(!ok)return EXIT_FAILURE;
        }
        if(separate!=packed||separate.empty())return EXIT_FAILURE;
        (mapped?mappedReference:plain)=std::move(separate);
        std::cout<<"Exact packed/separate "<<(mapped?"normal-mapped":"textured")<<" pixels="<<std::size_t(w)*h<<'\n';
    }
    if(plain==mappedReference)return EXIT_FAILURE;
    std::cout<<"PASS: native textured and normal-mapped PBR sidecar ranges match separate streams and CPU oracle\n";
    return EXIT_SUCCESS;
}
}
int main(int argc,char**argv){
    return argc<=2?Run(argc==1?"warp":argv[1]):EXIT_FAILURE;
}
