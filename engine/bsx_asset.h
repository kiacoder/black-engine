#pragma once

#include "mesh.h"
#include <cstdint>
#include <string>

namespace black {

// Zero-deserialization memory-mapped .bsx asset container (open tasks §4.12).
//
// Binary layout on disk matches in-memory C++ structs byte-for-byte:
//   [BsxHeader (64 bytes, one cache line)]
//   [MeshVertex array (vertexCount * 24 bytes)]
//   [uint32_t index array (indexCount * 4 bytes)]
//
// Loaded via CreateFileW + CreateFileMappingW + MapViewOfFile +
// PrefetchVirtualMemory: zero malloc, zero JSON/text parsing CPU cost, and
// the OS demand-pages only touched 4 KiB pages.
struct alignas(64) BsxHeader {
    char magic[8];              // "BLACKBSX" (8)
    std::uint32_t version;      // 1 (12)
    std::uint32_t flags;        // reserved 0 (16)
    std::uint32_t vertexOffset; // byte offset from file start, 64-byte aligned (20)
    std::uint32_t vertexCount;  // (24)
    std::uint32_t vertexStride; // sizeof(MeshVertex) == 24 (28)
    std::uint32_t indexOffset;  // byte offset from file start, 16-byte aligned (32)
    std::uint32_t indexCount;   // (36)
    std::uint32_t reserved0;    // (40)
    float boundsMin[3];         // (52)
    float boundsMax[3];         // (64)
};
static_assert(sizeof(BsxHeader) == 64, "BsxHeader must fit in one 64-byte cache line");

class MappedBsxAsset {
public:
    MappedBsxAsset() = default;
    ~MappedBsxAsset();
    MappedBsxAsset(const MappedBsxAsset&) = delete;
    MappedBsxAsset& operator=(const MappedBsxAsset&) = delete;
    MappedBsxAsset(MappedBsxAsset&& other) noexcept;
    MappedBsxAsset& operator=(MappedBsxAsset&& other) noexcept;

    // Memory-maps a .bsx file read-only, validates header & bounds without
    // allocating heap buffers, and issues PrefetchVirtualMemory.
    bool Open(const std::wstring& path, std::string& outError);
    void Close() noexcept;

    bool IsOpen() const noexcept { return view_ != nullptr; }
    const BsxHeader* Header() const noexcept { return static_cast<const BsxHeader*>(view_); }
    const MeshVertex* Vertices() const noexcept;
    const std::uint32_t* Indices() const noexcept;
    std::uint32_t VertexCount() const noexcept { return Header() ? Header()->vertexCount : 0; }
    std::uint32_t IndexCount() const noexcept { return Header() ? Header()->indexCount : 0; }

    // Writes a valid zero-parse .bsx file from validated MeshData.
    static bool WriteFile(const std::wstring& path, const MeshData& mesh, std::string& outError);

private:
    void* fileHandle_ = nullptr;
    void* mappingHandle_ = nullptr;
    const void* view_ = nullptr;
    std::uint64_t mappedBytes_ = 0;
};

} // namespace black
