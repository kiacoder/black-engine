#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace black {

enum class PngDecodeError : std::uint8_t {
    none,
    malformed,
    unsupported,
    checksumMismatch,
    allocationFailed,
};

struct DecodedImageRgba8V1 {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> rgba;
};

struct PngDecodeResult {
    PngDecodeError error = PngDecodeError::none;
    std::size_t byteOffset = 0;
    explicit operator bool() const noexcept {
        return error == PngDecodeError::none;
    }
};

// H1.0C.2 first-party bounded PNG decoder for glTF base-color ingress.
// Supported now: non-interlaced PNG, 8-bit grayscale/RGB/indexed/gray-alpha/
// RGBA, all five PNG scanline filters, PLTE/tRNS transparency, zlib wrapper,
// and DEFLATE stored/fixed/dynamic Huffman blocks (including literal-only
// blocks). CRC32 and Adler32 are validated; structural zlib/DEFLATE failures
// are malformed, while actual CRC/Adler mismatches are checksumMismatch.
// Unknown ancillary chunks are skipped; unknown critical chunks,
// preset dictionaries, other bit depths/color modes and Adam7 fail closed.
//
// Output is tightly packed RGBA8 in PNG row order (top-left origin). The
// caller owns color-space semantics; glTF base-color marks these bytes sRGB.
PngDecodeResult DecodePngRgba8V1(
    std::span<const std::uint8_t> png,
    DecodedImageRgba8V1& output,
    std::string& error);

const char* PngDecodeErrorMessage(PngDecodeError error) noexcept;

} // namespace black
