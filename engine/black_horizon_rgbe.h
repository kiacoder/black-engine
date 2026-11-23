#pragma once

// H0.2C.3A: strict, bounded Radiance RGBE (.hdr/.pic) byte/file decoder.
// Output is decoded, linear RGB32F in canonical top-left, +X-right/-Y-down
// order, ready for PrepareHdrCubeFromEquirectangular.
// No GPU API, file-format library, tone mapping or color-space conversion.
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace black::horizon {

struct DecodedRadianceHdr {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    double cumulativeExposure = 1.0; // all EXPOSURE metadata multiplied
    std::vector<float> rgb32f;        // normalized by exposure metadata
};

// Supports FORMAT=32-bit_rle_rgbe, modern per-channel RLE, flat raw RGBE
// and the eight +/-X,+/-Y major/minor axis layouts. Deliberately rejects
// XYZE, old Radiance sentinel runs, unsupported PRIMARIES/COLORCORR,
// malformed scanlines, and excessive allocation/image dimensions.
// EXPosure metadata is cumulative: decoded values are divided by its
// product (per the Radiance file-format specification). Gamma metadata
// does not affect the linear floating-point result.
bool DecodeRadianceHdr(std::span<const std::uint8_t> bytes,
                       DecodedRadianceHdr& out, std::string& error);

// Reads a bounded file then invokes the same memory decoder. No implicit
// color management or automatic GPU upload. Returns no partial image.
bool LoadRadianceHdrFile(const std::filesystem::path& file,
                         DecodedRadianceHdr& out, std::string& error);

} // namespace black::horizon
