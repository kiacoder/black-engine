#pragma once
#include "asset_import_parts.h"
#include <cstdint>
#include <filesystem>
#include <span>
namespace black::detail {
// Shared bounded MeshData wire encoding from the character cooker. The outer
// geometry cache container has its own magic/version/CRC and sample timeline.
bool EncodeCacheFramePartsV1(std::span<const ImportedStaticPart> parts,
    std::vector<std::uint8_t>& output,std::string& error);
bool DecodeCacheFramePartsV1(std::span<const std::uint8_t> bytes,
    std::vector<ImportedStaticPart>& output,std::string& error);
std::uint32_t CacheCrc32V1(std::span<const std::uint8_t> bytes) noexcept;
bool SaveCacheBytesAtomicV1(const std::filesystem::path& output,
    std::span<const std::uint8_t> bytes,std::string& error);
}
