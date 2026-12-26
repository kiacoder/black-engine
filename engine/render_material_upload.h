#pragma once
#include "material_asset.h"
#include "rhi/rhi_device.h"
#include <span>
#include <string>
#include <vector>

namespace black::render {
struct PendingMaterialImageUploadV1 {
    rhi::TextureHandle texture{};
    rhi::BufferHandle staging{};
    std::vector<std::uint64_t> offsets;
    std::vector<std::uint32_t> rowPitches;
};
// The caller owns prepared resources until Submit or Discard. On successful
// Submit, staging is retired and texture handles transfer to the caller.
void DiscardMaterialImageUploadsV1(rhi::IDevice&,std::span<PendingMaterialImageUploadV1>);
bool PrepareMaterialImageGpuV1(rhi::IDevice&,const horizon::MaterialImageRgba8V1&,
    PendingMaterialImageUploadV1&,bool generateColorMips,bool normalVectorMips,std::string& error);
bool SubmitMaterialImageUploadsGpuV1(rhi::IDevice&,std::span<PendingMaterialImageUploadV1>,
    bool& recoveryRequired,std::string& error);
} // namespace black::render
