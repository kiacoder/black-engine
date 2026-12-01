#pragma once

// H0.2C.2: deterministic CPU-side preparation of linear HDR equirectangular
// pixels for the native six-face, RGBA16_Float cubemap upload contract.
// No dependency on graphics APIs, file formats or external image libraries.
#include <cstdint>
#include "black_horizon_atmosphere.h"
#include <span>
#include <string>
#include <vector>

namespace black::horizon {

struct HdrCubeUploadSlice {
    std::uint32_t face = 0;      // +X, -X, +Y, -Y, +Z, -Z
    std::uint32_t mip = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t rowPitchBytes = 0;  // aligned to 256
    std::uint64_t bufferOffset = 0;   // aligned to 512
};

struct PreparedHdrCube {
    std::uint32_t faceSize = 0;
    std::uint32_t mipLevels = 0;
    std::vector<HdrCubeUploadSlice> slices;  // face-major, then mip
    std::vector<std::uint8_t> bytes;          // RGBA16_Float, padded rows
};

// The input consists of RGB32F triples in top-left-origin, +X-right,
// -Y-down equirectangular layout. Each value is linear, finite, and
// nonnegative; >65504 cannot be represented in binary16 and is refused.
// Longitude maps from -pi..+pi to 0..1 with +X at u=0.5, +Z at u=0.75,
// -Z at u=0.25, +Y at the top. Horizontal sampling wraps at the seam.
// Width/height and output size have explicit memory caps.
//
// This prepares directions and mip-resolution samples, NOT GGX prefiltering,
// diffuse irradiance convolution or physical sky radiance. No file parsing.
bool PrepareHdrCubeFromEquirectangular(
    std::span<const float> rgb32f, std::uint32_t inputWidth,
    std::uint32_t inputHeight, std::uint32_t cubeFaceSize,
    std::uint32_t mipLevels, PreparedHdrCube& out,
    std::string& error);

// 16x16 cube, four power-cosine reflection levels plus final 1x1 diffuse
// level. Fixed local reference altitude; excludes explicit solar disk.
// Low-order approximation, not GGX split-sum or scene reflections.
bool PrepareAtmosphereReflectionCubeV1(const AtmosphereSettingsV1& settings,
    const SunLightV1& sun,float altitude,PreparedHdrCube& out,std::string& error,bool cachedLut=false);

} // namespace black::horizon
