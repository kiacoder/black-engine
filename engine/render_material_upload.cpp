#include "render_material_upload.h"
#include "render_recording_guard.h"
#include <cstring>
#include <new>
#include <utility>

namespace black::render {
void DiscardMaterialImageUploadsV1(rhi::IDevice& device,std::span<PendingMaterialImageUploadV1> batch) {
    for(auto& image:batch){
        if(image.staging)device.Destroy(image.staging);
        if(image.texture)device.Destroy(image.texture);
        image.staging={};image.texture={};
    }
}
bool PrepareMaterialImageGpuV1(rhi::IDevice& device,
    const horizon::MaterialImageRgba8V1& image,PendingMaterialImageUploadV1& pending,
    bool generateColorMips,bool normalVectorMips,std::string& error) {
    auto fail=[&](std::string value){error=std::move(value);return false;};
    if(pending.texture||pending.staging)return fail("Material upload slot already owns resources");
    if (!image.width || !horizon::ValidateMaterialImageRgba8V1(image))
        return fail("Black-Horizon material image upload received invalid image");

    // Single-mip images with an aligned tight row pitch already satisfy
    // the native copy footprint (offset zero, 256-byte row alignment).
    // Borrow the immutable source until CreateBuffer copies initialData.
    const bool directSource=!generateColorMips && (image.width%64u)==0;
    std::vector<horizon::MaterialMipLevelRgba8V1> mipChain;
    std::vector<std::uint64_t> mipOffsets;
    std::vector<std::uint32_t> mipRowPitches;
    std::vector<std::uint8_t> uploadBytes;
    try {
        if (directSource) {
            mipOffsets.push_back(0);
            mipRowPitches.push_back(image.width*4u);
        } else {
            if (generateColorMips) {
                const bool built = normalVectorMips
                    ? horizon::BuildNormalMapMipChainRgba8V1(image,mipChain)
                    : horizon::BuildMaterialMipChainRgba8V1(image,mipChain);
                if (!built || mipChain.empty())
                    return fail(normalVectorMips
                        ? "Black-Horizon normal-map mip generation failed"
                        : "Black-Horizon material mip generation failed");
            } else {
                mipChain.push_back({image.width,image.height,image.rgba});
            }
            mipOffsets.resize(mipChain.size());
            mipRowPitches.resize(mipChain.size());
            std::uint64_t totalBytes=0;
            for (std::size_t mip=0;mip<mipChain.size();++mip) {
                const auto& level=mipChain[mip];
                const std::uint32_t tightPitch=level.width*4u;
                const std::uint32_t rowPitch=(tightPitch+255u)&~255u;
                totalBytes=(totalBytes+511ull)&~511ull;
                mipOffsets[mip]=totalBytes;
                mipRowPitches[mip]=rowPitch;
                totalBytes+=static_cast<std::uint64_t>(rowPitch)*level.height;
            }
            uploadBytes.resize(static_cast<std::size_t>(totalBytes));
            for (std::size_t mip=0;mip<mipChain.size();++mip) {
                const auto& level=mipChain[mip];
                const std::uint32_t tightPitch=level.width*4u;
                for (std::uint32_t y=0;y<level.height;++y) {
                    std::memcpy(uploadBytes.data()+mipOffsets[mip]+
                                    static_cast<std::size_t>(y)*mipRowPitches[mip],
                                level.rgba.data()+static_cast<std::size_t>(y)*tightPitch,
                                tightPitch);
                }
            }
        }
    } catch (const std::bad_alloc&) {
        return fail("Black-Horizon material mip/staging allocation failed");
    }

    rhi::TextureDesc textureDesc{};
    textureDesc.width = image.width;
    textureDesc.height = image.height;
    textureDesc.mipLevels=static_cast<std::uint8_t>(mipOffsets.size());
    textureDesc.format = image.encoding == horizon::ColorEncodingV1::SRGB
        ? rhi::TextureFormat::RGBA8_SRGB
        : rhi::TextureFormat::RGBA8_Unorm;
    textureDesc.usage = static_cast<std::uint16_t>(rhi::TextureUsage::RenderTarget) |
                        static_cast<std::uint16_t>(rhi::TextureUsage::Sampled) |
                        static_cast<std::uint16_t>(rhi::TextureUsage::CopyDestination);
    rhi::TextureHandle texture = device.CreateTexture(textureDesc);
    if (!texture)
        return fail("Black-Horizon material texture: " + device.LastError());

    rhi::BufferDesc uploadDesc{};
    uploadDesc.sizeBytes = directSource?image.rgba.size():uploadBytes.size();
    uploadDesc.usage = static_cast<std::uint16_t>(rhi::BufferUsage::CopySource);
    uploadDesc.residency = rhi::MemoryResidency::HostVisible;
    uploadDesc.initialData = directSource?image.rgba.data():uploadBytes.data();
    rhi::BufferHandle upload = device.CreateBuffer(uploadDesc);
    if (!upload) {
        const std::string uploadError = device.LastError();
        device.Destroy(texture);
        return fail("Black-Horizon material staging buffer: " + uploadError);
    }

    pending.texture=texture;
    pending.staging=upload;
    pending.offsets=std::move(mipOffsets);
    pending.rowPitches=std::move(mipRowPitches);
    return true;
}

bool SubmitMaterialImageUploadsGpuV1(rhi::IDevice& device,std::span<PendingMaterialImageUploadV1> batch,
                                    bool& recoveryRequired,std::string& resultError) {
    auto fail=[&](std::string value){resultError=std::move(value);return false;};
    auto copy = device.BeginCommandList();
    RecordingGuardV1 copyGuard{&device,copy,recoveryRequired};
    bool copied=static_cast<bool>(copy);
    for(const auto& image:batch){
        if(!image.texture)continue;
        copied=copied && device.TransitionTexture(copy,image.texture,rhi::TextureState::CopyDestination);
        for(std::uint32_t mip=0;copied && mip<image.offsets.size();++mip)
            copied=device.CopyBufferToTexture2DMipV1(
                copy,image.staging,image.offsets[mip],image.rowPitches[mip],image.texture,mip);
        copied=copied && device.TransitionTexture(copy,image.texture,rhi::TextureState::ShaderRead);
    }
    if(copied)device.EndCommandList(copy);
    const auto fence=copied?device.Submit(copy):0u;
    copyGuard.Submitted(fence);
    if(!copied||!fence){
        const auto error=device.LastError();
        (void)copyGuard.AbortNow();
        DiscardMaterialImageUploadsV1(device,batch);
        return fail("Black-Horizon material GPU upload: "+error);
    }
    for(auto& image:batch)if(image.staging){
        device.Destroy(image.staging);image.staging={};
    }
    return true;
}

} // namespace black::render
