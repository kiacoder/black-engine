#pragma once

// H0.2B: native D3D12/Vulkan GPU oracle for six cube faces and two mips.
// Tests actual direction sampling and explicit SampleLevel LOD through
// a fragment TextureCube/samplerCube pipeline, not just image creation.
#include "rhi_test_common.h"
#include "../engine/black_horizon_environment_asset.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <string>

namespace rhi_test {

inline bool VerifyHdrCubeFaceMips(
    black::rhi::IDevice& device,
    const black::rhi::PipelineDesc& baseDesc,
    black::rhi::SwapChainHandle swapChain,
    black::rhi::TextureHandle swapDepth,
    black::rhi::BufferHandle indexBuffer,
    std::uint32_t surfaceW, std::uint32_t surfaceH,
    const float identity[16], bool flipY,
    const char* shader0, std::size_t shader0Bytes,
    const char* shader1, std::size_t shader1Bytes,
    std::string& report, bool uploadFromCpu = false,
    const black::horizon::PreparedHdrCube* preparedEquirect = nullptr) {

    using namespace black::rhi;
    report.clear();
    auto fail = [&](const char* stage) {
        if (report.empty()) report = std::string(stage) + ": " + device.LastError();
        return false;
    };
    TextureDesc cubeDesc{};
    cubeDesc.width = cubeDesc.height = 64;
    cubeDesc.dimension = TextureDimensionV1::Cube;
    cubeDesc.mipLevels = 2;
    cubeDesc.format = TextureFormat::RGBA16_Float;
    cubeDesc.usage = static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
        static_cast<std::uint16_t>(TextureUsage::Sampled);
    if (uploadFromCpu)
        cubeDesc.usage |= static_cast<std::uint16_t>(TextureUsage::CopyDestination);

    TextureDesc invalid = cubeDesc;
    invalid.height = 32;
    if (device.CreateTexture(invalid)) return fail("accepted non-square cube");
    invalid = cubeDesc;
    invalid.mipLevels = 8; // > floor(log2(64)) + 1
    if (device.CreateTexture(invalid)) return fail("accepted excessive cube mips");
    TextureMemoryRequirements requirements{};
    if (!device.GetTextureMemoryRequirements(cubeDesc, requirements) ||
        !requirements.sizeBytes)
        return fail("cube native memory requirements");

    const auto cube = device.CreateTexture(cubeDesc);
    if (!cube) return fail("CreateTexture HDR cube");
    TextureDesc depthDesc{};
    depthDesc.width = depthDesc.height = 64;
    depthDesc.format = TextureFormat::Depth32_Float;
    depthDesc.usage = static_cast<std::uint16_t>(TextureUsage::DepthStencil);
    const auto depth0 = device.CreateTexture(depthDesc);
    depthDesc.width = depthDesc.height = 32;
    const auto depth1 = device.CreateTexture(depthDesc);

    const auto pixel0 = device.CreateShader(ShaderStage::Pixel, shader0,
        shader0Bytes, "PSMain", "ps_5_0");
    const auto pixel1 = device.CreateShader(ShaderStage::Pixel, shader1,
        shader1Bytes, "PSMain", "ps_5_0");
    GraphicsResourceBindingV1 cubeBinding{};
    cubeBinding.binding = 3;
    cubeBinding.kind = GraphicsResourceKindV1::SampledTextureCube;
    cubeBinding.stage = GraphicsResourceStageV1::Fragment;
    GraphicsResourceLayoutV1 cubeLayout{1, &cubeBinding, 1};
    PipelineDesc desc = baseDesc;
    desc.graphicsResourceLayoutV1 = &cubeLayout;
    desc.sampledColorTextureV1 = false;
    desc.depthTest = false;
    desc.depthWrite = false;
    desc.pixelShader = pixel0;
    const auto pipe0 = pixel0 ? device.CreatePipeline(desc) : PipelineHandle{};
    desc.pixelShader = pixel1;
    const auto pipe1 = pixel1 ? device.CreatePipeline(desc) : PipelineHandle{};

    constexpr float directions[6][3] = {
        {1,0,0}, {-1,0,0}, {0,1,0},
        {0,-1,0}, {0,0,1}, {0,0,-1}
    };
    constexpr float faceColor[6][4] = {
        {4,0,0,1}, {0,4,0,1}, {0,0,4,1},
        {4,4,0,1}, {4,0,4,1}, {0,4,4,1}
    };
    constexpr int expected[6][3] = {
        {204,0,0}, {0,204,0}, {0,0,204},
        {204,204,0}, {204,0,204}, {0,204,204}
    };
    std::array<BufferHandle, 6> faceVertices{};
    for (std::uint32_t face = 0; face < 6; ++face) {
        std::array<ReferenceTriangle::Vertex,3> vertices{};
        for (int k=0;k<3;++k) {
            vertices[k] = ReferenceTriangle::vertices[k];
            std::memcpy(vertices[k].color,directions[face],sizeof(directions[face]));
        }
        BufferDesc vb{};
        vb.sizeBytes = sizeof(vertices);
        vb.usage = static_cast<std::uint16_t>(BufferUsage::Vertex);
        vb.residency = MemoryResidency::HostVisible;
        vb.initialData = vertices.data();
        faceVertices[face] = device.CreateBuffer(vb);
    }

    bool ok = depth0 && depth1 && pipe0 && pipe1;
    for (auto v : faceVertices) ok = ok && static_cast<bool>(v);
    if (!ok) fail("cubemap test resources");

    // H0.2C.1: independently populate the SAME six-face/two-mip shape from
    // CPU-owned binary RGBA16_Float data, never by rendering a cube face.
    // The deliberately padded rows catch tight-row/byte-vs-texel mistakes.
    BufferHandle upload{};
    std::vector<std::uint8_t> uploadBytes;
    constexpr std::uint32_t rowPitches[2] = {768u,512u};
    constexpr std::uint32_t mipSizes[2] = {64u,32u};
    constexpr std::uint64_t faceStride = 768ull*64ull + 512ull*32ull;
    if (ok && uploadFromCpu) {
        if (preparedEquirect) {
            if (preparedEquirect->faceSize != 64 ||
                preparedEquirect->mipLevels != 2 ||
                preparedEquirect->slices.size() != 12 ||
                preparedEquirect->bytes.empty())
                ok = fail("prepared HDR equirectangular cube shape invalid");
            else uploadBytes = preparedEquirect->bytes;
        } else {
        uploadBytes.resize(static_cast<std::size_t>(6*faceStride), 0xcd);
        constexpr std::uint16_t faceHalf[6][4] = {
            {0x4400,0,0,0x3c00}, {0,0x4400,0,0x3c00},
            {0,0,0x4400,0x3c00}, {0x4400,0x4400,0,0x3c00},
            {0x4400,0,0x4400,0x3c00}, {0,0x4400,0x4400,0x3c00}
        };
        constexpr std::uint16_t mipHalf[4] = {0x3800,0x3800,0x3800,0x3c00};
        for (std::uint32_t face=0;face<6;++face) {
            for (std::uint32_t mip=0;mip<2;++mip) {
                const std::uint64_t base = face*faceStride +
                    (mip == 0 ? 0ull : 768ull*64ull);
                const auto* texel = mip == 0 ? faceHalf[face] : mipHalf;
                for (std::uint32_t y=0;y<mipSizes[mip];++y) {
                    for (std::uint32_t x=0;x<mipSizes[mip];++x) {
                        const auto at = base +
                            static_cast<std::uint64_t>(y)*rowPitches[mip] + x*8u;
                        std::memcpy(uploadBytes.data()+at,texel,8u);
                    }
                }
            }
        }
        }
        BufferDesc stage{};
        stage.sizeBytes = uploadBytes.size();
        stage.usage = static_cast<std::uint16_t>(BufferUsage::CopySource);
        stage.residency = MemoryResidency::HostVisible;
        stage.initialData = uploadBytes.data();
        upload = device.CreateBuffer(stage);
        if (!upload) ok = fail("CreateBuffer CPU HDR cube upload");
    }

    if (ok) {
        auto command = device.BeginCommandList();
        if (!command) ok = fail("cube command");
        if (ok && uploadFromCpu) {
            // Source is a coherent HostVisible COPY_SOURCE upload heap,
            // not a transitioned device-local buffer.
            if (!device.TransitionTexture(command,cube,TextureState::CopyDestination))
                ok = fail("cube copy-destination transition");
            if (ok && (
                device.CopyBufferToCubeFaceMipV1(command,upload,0,768,cube,6,0) ||
                device.CopyBufferToCubeFaceMipV1(command,upload,0,768,cube,0,2) ||
                device.CopyBufferToCubeFaceMipV1(command,upload,1,768,cube,0,0) ||
                device.CopyBufferToCubeFaceMipV1(command,upload,0,511,cube,0,0) ||
                device.CopyBufferToCubeFaceMipV1(command,upload,uploadBytes.size(),
                                                 768,cube,0,0) ||
                device.CopyBufferToCubeFaceMipV1(command,faceVertices[0],
                                                 0,768,cube,0,0)))
                ok = fail("cube upload invalid face/mip/pitch/offset/buffer accepted");
            for (std::uint32_t face=0;face<6 && ok;++face) {
                for (std::uint32_t mip=0;mip<2 && ok;++mip) {
                    const auto offset = preparedEquirect
                        ? preparedEquirect->slices[face*2u+mip].bufferOffset
                        : face*faceStride + (mip == 0 ? 0ull : 768ull*64ull);
                    const auto pitch = preparedEquirect
                        ? preparedEquirect->slices[face*2u+mip].rowPitchBytes
                        : rowPitches[mip];
                    if (!device.CopyBufferToCubeFaceMipV1(
                            command,upload,offset,pitch,cube,face,mip))
                        ok = fail("H0.2C.1 real CPU cube face/mip upload");
                }
            }
        } else if (ok) {
            if (!device.TransitionTexture(command,cube,TextureState::ColorAttachment))
                ok = fail("cube color attachment transition");
            if (ok) {
                const float zero[4] = {0,0,0,1};
                if (device.BeginTextureCubeFacePass(command,cube,depth0,6,0,zero) ||
                    device.BeginTextureCubeFacePass(command,cube,depth0,0,2,zero) ||
                    device.BeginTextureCubeFacePass(command,cube,depth1,0,0,zero))
                    ok = fail("cube invalid face/mip/depth accepted");
            }
            for (std::uint32_t mip=0;mip<2 && ok;++mip) {
                for (std::uint32_t face=0;face<6 && ok;++face) {
                    auto z = mip == 0 ? depth0 : depth1;
                    const float mipColor[4] = {0.5f,0.5f,0.5f,1.0f};
                    if (!device.TransitionTexture(command,z,TextureState::DepthAttachment) ||
                        !device.BeginTextureCubeFacePass(
                            command,cube,z,face,mip,mip==0 ? faceColor[face] : mipColor)) {
                        ok = fail("cube face/mip render clear");
                    } else {
                        device.EndRenderPass(command);
                    }
                }
            }
        }
        if (ok && !device.TransitionTexture(command,cube,TextureState::ShaderRead))
            ok = fail("cube shader-read transition");
        if (command) {
            device.EndCommandList(command);
            const auto fence = device.Submit(command);
            if (upload && fence) {
                // The GPU upload source must retire behind the submit fence,
                // not disappear when its CPU-side BufferHandle is destroyed.
                device.Destroy(upload);
                upload = {};
            }
            if (!fence || !device.WaitForValue(fence))
                ok = fail("cube upload/render GPU fence");
        }
    }

    std::uint32_t centroidX=0,centroidY=0;
    ReferenceTriangle::CentroidPixel(
        surfaceW,surfaceH,flipY,centroidX,centroidY);
    std::string values;
    bool cubeRetiredInFlight = false;
    for (std::uint32_t index=0; index<7 && ok; ++index) {
        const auto face = index % 6u;
        auto command = device.BeginCommandList();
        const float clear[4] = {0,0,0,1};
        if (!command ||
            !device.TransitionTexture(command,swapDepth,TextureState::DepthAttachment) ||
            !device.BeginRenderPass(command,swapChain,swapDepth,clear)) {
            ok = fail("cube sampling render pass");
            if (command) { device.EndCommandList(command); }
            break;
        }
        device.SetViewport(command,surfaceW,surfaceH);
        device.SetPipeline(command,index==6 ? pipe1 : pipe0);
        device.SetPushConstants(command,identity,64);
        device.BindVertexBuffer(command,faceVertices[face],
            sizeof(ReferenceTriangle::Vertex));
        device.BindIndexBuffer(command,indexBuffer);
        if (device.BindGraphicsTexture2DV1(command,3,cube) ||
            device.BindGraphicsCubeV1(command,0,cube) ||
            device.BindGraphicsCubeV1(command,3,swapDepth) ||
            !device.BindGraphicsCubeV1(command,3,cube))
            ok = fail("cube binding type/slot enforcement");
        if (ok) device.DrawIndexed(command,3);
        device.EndRenderPass(command);
        device.EndCommandList(command);
        const auto fence = device.Submit(command);
        if (index == 6 && fence) {
            // The cube SRV, six-face attachment views and image must remain
            // live until this already-submitted draw has actually finished.
            device.Destroy(cube);
            cubeRetiredInFlight = true;
        }
        if (!fence || !device.WaitForValue(fence))
            ok = fail("cube sampling GPU fence");
        std::vector<std::uint8_t> pixel;
        if (ok && (!device.ReadSwapChainPixels(
                swapChain,centroidX,centroidY,1,1,pixel) || pixel.size() < 3))
            ok = fail("cube face/mip GPU readback");
        if (ok) {
            const int* expectedRgb = index == 6
                ? nullptr : expected[face];
            for (int c=0;c<3;++c) {
                const int wanted = preparedEquirect ? (c==0 ? 204 : (c==1 ? 127 : 51))
                    : (index == 6 ? 85 : expectedRgb[c]);
                if (std::abs(int(pixel[c]) - wanted) > 3)
                    ok = fail("cube sampled GPU pixel mismatch");
            }
            if (ok) {
                values += (index == 6 ? " mip1=" : " face" + std::to_string(face) + "=");
                values += std::to_string(pixel[0]) + "," +
                          std::to_string(pixel[1]) + "," +
                          std::to_string(pixel[2]);
            }
        }
        if (!device.Present(swapChain)) ok = fail("cube frame present");
    }
    if (ok) report = (preparedEquirect ? "equirect-prepared" :
                        (uploadFromCpu ? "uploaded" : "rendered")) + values;

    for (auto v : faceVertices) if (v) device.Destroy(v);
    if (pipe0) device.Destroy(pipe0);
    if (pipe1) device.Destroy(pipe1);
    if (pixel0) device.Destroy(pixel0);
    if (pixel1) device.Destroy(pixel1);
    if (depth0) device.Destroy(depth0);
    if (depth1) device.Destroy(depth1);
    if (!cubeRetiredInFlight) device.Destroy(cube);
    if (upload) device.Destroy(upload);
    return ok;
}

} // namespace rhi_test
