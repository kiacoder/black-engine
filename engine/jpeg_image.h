#pragma once
#include "png_image.h"
#include <string_view>

namespace black {
std::string_view AssetImageMime(std::span<const std::uint8_t> bytes) noexcept;
bool DecodeAssetImageRgba8V1(std::span<const std::uint8_t> bytes,
                            DecodedImageRgba8V1& output,std::string& error);
// Bounded 8-bit RGB/grayscale JPEG decode to RGBA8. Transactional on failure.
// Does not perform ICC conversion or EXIF orientation; caller owns color semantics.
bool DecodeJpegRgba8V1(std::span<const std::uint8_t> jpeg,
                      DecodedImageRgba8V1& output,std::string& error);
}
