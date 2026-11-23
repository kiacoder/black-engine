#pragma once

// Deterministic independent Radiance RGBE byte fixtures for CPU & GPU tests.
#include <array>
#include <span>
#include <chrono>
#include <filesystem>
#include <fstream>
#include "black_horizon_rgbe.h"
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace rhi_test {

inline std::vector<std::uint8_t> MakeRadianceRleFixture(
    std::uint32_t width=16, std::uint32_t height=8,
    std::string_view extraHeader={},
    std::array<std::uint8_t,4> rgbe = {128,32,8,131}) {
    const std::string header =
        "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n" +
        std::string(extraHeader) + "\n-Y " +
        std::to_string(height) + " +X " + std::to_string(width) + "\n";
    std::vector<std::uint8_t> result(header.begin(),header.end());
    for (std::uint32_t y=0;y<height;++y) {
        result.push_back(2);
        result.push_back(2);
        result.push_back(static_cast<std::uint8_t>(width >> 8));
        result.push_back(static_cast<std::uint8_t>(width & 255));
        // 4.015625, 1.015625, 0.265625 (all brighter than white
        // in R; quantization is intentional for RGBE file format).
        for (const std::uint8_t channel:rgbe) {
            std::uint32_t remaining=width;
            while (remaining) {
                const auto count=static_cast<std::uint8_t>(
                    remaining > 127 ? 127 : remaining);
                result.push_back(static_cast<std::uint8_t>(128u + count));
                result.push_back(channel);
                remaining-=count;
            }
        }
    }
    return result;
}

inline std::vector<std::uint8_t> MakeRadianceFlatFixture(
    std::string_view resolution,
    std::span<const std::array<std::uint8_t,4>> pixels,
    std::string_view extraHeader={}) {
    const std::string header =
        "#?RGBE\nFORMAT=32-bit_rle_rgbe\n" +
        std::string(extraHeader) + "\n" +
        std::string(resolution) + "\n";
    std::vector<std::uint8_t> bytes(header.begin(),header.end());
    for (const auto& pixel:pixels)
        bytes.insert(bytes.end(),pixel.begin(),pixel.end());
    return bytes;
}

// Disk-backed HDR fixture: the actual bytes travel through the
// production LoadRadianceHdrFile API (not just an in-memory decoder).
inline bool LoadTemporaryRadianceFixture(
    const std::vector<std::uint8_t>& bytes,
    black::horizon::DecodedRadianceHdr& image,
    std::string& error) {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path = std::filesystem::temp_directory_path() /
        ("black_horizon_hdr_gpu_" + std::to_string(stamp) + ".hdr");
    {
        std::ofstream file(path,std::ios::binary);
        if (!file) { error="Cannot create temporary .hdr file";return false; }
        file.write(reinterpret_cast<const char*>(bytes.data()),
                   static_cast<std::streamsize>(bytes.size()));
        if (!file.good()) {
            error="Cannot write temporary .hdr bytes";
            std::error_code ec;
            std::filesystem::remove(path,ec);
            return false;
        }
    }
    const bool ok = black::horizon::LoadRadianceHdrFile(path,image,error);
    std::error_code ec;
    std::filesystem::remove(path,ec);
    if (ec && ok) {
        error="Failed to remove temporary HDR test file";
        return false;
    }
    return ok;
}

} // namespace rhi_test
