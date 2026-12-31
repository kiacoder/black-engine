#pragma once

#include "mesh.h"
#include <cstdint>
#include <span>
#include <string>

namespace black {

// Zero-deserialization memory-mapped .bsx asset container (open tasks §4.12).
//
// Binary layout on disk matches in-memory C++ structs byte-for-byte.
// Version 1:
//   [BsxHeader (64 bytes, one cache line)]
//   [MeshVertex array (vertexCount * 24 bytes)]
//   [uint32_t index array (indexCount * 4 bytes)]
// Version 2 may append a generic extension directory plus typed zero-copy
// sections. Version 3 adds the secondary joint index/weight pair. The base
// header remains exactly 64 bytes and all v1/v2 layouts stay readable. v3 is
// used only for the paired eight-influence payload, so old loaders reject it
// instead of silently consuming an incomplete primary-only weight stream.
//
// Win32 mapping with optional prefetch, or POSIX read-only mmap. The file
// has no text parsing or copied mesh payload; section pointers retain the
// mapping lifetime.
inline constexpr std::uint32_t kBsxVersion1 = 1u;
inline constexpr std::uint32_t kBsxVersion2 = 2u;
inline constexpr std::uint32_t kBsxVersion3 = 3u;
inline constexpr std::uint32_t kBsxFlagExtensionDirectory = 1u << 0;

struct alignas(64) BsxHeader {
    char magic[8];              // "BLACKBSX" (8)
    std::uint32_t version;      // kBsxVersion1, 2 or 3 (12)
    std::uint32_t flags;        // kBsxFlag* bitset (16)
    std::uint32_t vertexOffset; // byte offset from file start, 64-byte aligned (20)
    std::uint32_t vertexCount;  // (24)
    std::uint32_t vertexStride; // sizeof(MeshVertex) == 24 (28)
    std::uint32_t indexOffset;  // byte offset from file start, 16-byte aligned (32)
    std::uint32_t indexCount;   // (36)
    // v1: must be zero. v2/v3 + extension flag: directory byte offset.
    std::uint32_t extensionDirectoryOffset; // (40)
    float boundsMin[3];         // (52)
    float boundsMax[3];         // (64)
};
static_assert(sizeof(BsxHeader) == 64, "BsxHeader must fit in one 64-byte cache line");

enum class BsxSectionType : std::uint32_t {
    normals = 1,
    tangents = 2,
    texcoords0 = 3,
    jointIndices = 4,
    jointWeights = 5,
    triangleMaterialIds = 6,
    jointIndices1 = 7,            // v3 only: secondary four-slot stream
    jointWeights1 = 8,            // v3 only: joint weights normalized across both pairs

    // Preprocessed Black-Mesh GPU-LOD payload namespace.
    blackMeshHeader = 0x1000,
    blackMeshGeometryVertices = 0x1001,
    blackMeshGeometryIndices = 0x1002,
    blackMeshGeometryClusters = 0x1003,
    blackMeshSourceTriangleIds = 0x1004,
    blackMeshGeometryNormals = 0x1005,
    blackMeshGeometryTangents = 0x1006,
    blackMeshGeometryTexcoords0 = 0x1007,
    blackMeshGeometryJointIndices = 0x1008,
    blackMeshGeometryJointWeights = 0x1009,
    blackMeshGeometryMaterialIds = 0x100A,
    blackMeshClusterAncestryOffsets = 0x100B,
    blackMeshClusterAncestryIds = 0x100C,
    blackMeshGeometryJointIndices1 = 0x100D, // BlackMesh payload v2
    blackMeshGeometryJointWeights1 = 0x100E,
    blackMeshNodes = 0x1010,
    blackMeshChildRefs = 0x1011,
    blackMeshCoarseClusterIds = 0x1012,
    blackMeshRootNodes = 0x1013,
    blackMeshNodeSourceGroups = 0x1014,


    // Deterministic Black-Mesh virtual-page topology.
    blackMeshPageHeader = 0x1020,
    blackMeshPageDirectory = 0x1021,
    blackMeshPageClusterIds = 0x1022,
    blackMeshClusterToPage = 0x1023,
    blackMeshClusterPageBytes = 0x1024,

    // Independently addressable Black-Mesh page geometry payloads.
    blackMeshPagePayloadDirectory = 0x1025,
    blackMeshPagePayloadData = 0x1026,
};

struct BsxExtensionDirectoryHeader {
    char magic[8];                 // "BSXEXT01"
    std::uint32_t version;         // 1
    std::uint32_t entryCount;
    std::uint32_t entryStride;     // sizeof(BsxSectionEntry)
    std::uint32_t reserved;
    std::uint64_t entriesOffset;   // byte offset from file start
};
static_assert(sizeof(BsxExtensionDirectoryHeader) == 32);

struct BsxSectionEntry {
    std::uint32_t type;            // BsxSectionType or future unknown value
    std::uint32_t version;         // section-local schema version
    std::uint64_t offset;          // byte offset from file start
    std::uint64_t sizeBytes;
    std::uint32_t elementCount;
    std::uint32_t elementStride;
};
static_assert(sizeof(BsxSectionEntry) == 32);

struct BsxWriteSection {
    BsxSectionType type{};
    std::uint32_t version = 1;
    const void* data = nullptr;
    std::uint32_t elementCount = 0;
    std::uint32_t elementStride = 0;
};

class MappedBsxAsset {
public:
    MappedBsxAsset() = default;
    ~MappedBsxAsset();
    MappedBsxAsset(const MappedBsxAsset&) = delete;
    MappedBsxAsset& operator=(const MappedBsxAsset&) = delete;
    MappedBsxAsset(MappedBsxAsset&& other) noexcept;
    MappedBsxAsset& operator=(MappedBsxAsset&& other) noexcept;

    // Memory-maps a .bsx file read-only, validates header & bounds without
    // allocating mesh buffers, with optional OS prefetch/advice.
    bool Open(const std::wstring& path, std::string& outError);
    void Close() noexcept;

    bool IsOpen() const noexcept { return view_ != nullptr; }
    // Logical bytes selected for OS validation hints, not physical I/O or RSS.
    // The OS can round requests to pages or ignore the advisory operation.
    std::uint64_t ValidationHintLogicalBytesV1() const noexcept {
        return validationHintLogicalBytes_;
    }
    const BsxHeader* Header() const noexcept { return static_cast<const BsxHeader*>(view_); }
    const MeshVertex* Vertices() const noexcept;
    const std::uint32_t* Indices() const noexcept;
    const BsxExtensionDirectoryHeader* ExtensionDirectory() const noexcept;
    const BsxSectionEntry* SectionEntries() const noexcept;
    const BsxSectionEntry* FindSection(BsxSectionType type) const noexcept;
    // Accepts an entry borrowed from this mapping's validated directory.
    // Copies and entries from other mappings are not interchangeable.
    // Pointers remain borrowed; keep the underlying file immutable and
    // the mapping alive while using them (the owning mapping can be moved).
    const void* SectionData(const BsxSectionEntry* section) const noexcept;
    const MeshNormal* Normals() const noexcept;
    const MeshTangent* Tangents() const noexcept;
    const MeshTexcoord* Texcoords0() const noexcept;
    const MeshJointIndices* JointIndices() const noexcept;
    const MeshJointWeights* JointWeights() const noexcept;
    const MeshJointIndices* JointIndices1() const noexcept;
    const MeshJointWeights* JointWeights1() const noexcept;
    const std::uint32_t* TriangleMaterialIds() const noexcept;
    std::uint32_t VertexCount() const noexcept { return Header() ? Header()->vertexCount : 0; }
    std::uint32_t IndexCount() const noexcept { return Header() ? Header()->indexCount : 0; }

    // Writes v1 when no optional sidecars/extra sections are present. Rich
    // meshes use v2; a secondary joint pair selects v3. A fully assembled,
    // flushed sibling is published atomically, retaining any previous asset
    // if validation, writing, or replacement fails.
    static bool WriteFile(const std::wstring& path, const MeshData& mesh,
                          std::string& outError);
    // Adds caller-owned typed extension sections (for example preprocessed
    // Black-Mesh payloads) while preserving all built-in MeshData sidecars.
    // Section types must be unique and may not use built-in IDs. Legacy
    // Black-Mesh hierarchy sections cannot represent v3 secondary streams.
    static bool WriteFileWithSections(
        const std::wstring& path, const MeshData& mesh,
        std::span<const BsxWriteSection> sections, std::string& outError);

private:
    void* fileHandle_ = nullptr;
    void* mappingHandle_ = nullptr;
    const void* view_ = nullptr;
    std::uint64_t mappedBytes_ = 0;
    std::uint64_t validationHintLogicalBytes_ = 0;
};

} // namespace black
