#include "bsx_asset.h"
#include "scene.h"

#if !defined(BLACK_PLATFORM_WASM)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <utility>
#include <vector>

namespace black {
namespace {

constexpr std::uint64_t AlignUp(std::uint64_t value, std::uint64_t alignment) noexcept {
    return (value + alignment - 1u) & ~(alignment - 1u);
}

bool RangeWithin(std::uint64_t offset, std::uint64_t bytes,
                 std::uint64_t total) noexcept {
    return offset <= total && bytes <= total - offset;
}

bool ExactSectionBytes(std::uint32_t count, std::uint32_t stride,
                       std::uint64_t sizeBytes) noexcept {
    return count != 0u && stride != 0u &&
        static_cast<std::uint64_t>(count) * stride == sizeBytes;
}

#if !defined(BLACK_PLATFORM_WASM)
bool WriteExact(HANDLE file, const void* data, std::uint64_t bytes,
                std::uint64_t& cursor) {
    const auto* source = static_cast<const std::uint8_t*>(data);
    while (bytes != 0u) {
        const DWORD chunk = static_cast<DWORD>((std::min<std::uint64_t>)(
            bytes, static_cast<std::uint64_t>(std::numeric_limits<DWORD>::max())));
        DWORD written = 0;
        if (!::WriteFile(file, source, chunk, &written, nullptr) ||
            written != chunk)
            return false;
        source += chunk;
        bytes -= chunk;
        cursor += chunk;
    }
    return true;
}

bool PadTo(HANDLE file, std::uint64_t target, std::uint64_t& cursor) {
    if (cursor > target) return false;
    const std::array<std::uint8_t, 64> zeros{};
    while (cursor < target) {
        const auto remaining = target - cursor;
        const auto chunk = static_cast<std::uint64_t>(
            (std::min<std::uint64_t>)(remaining, zeros.size()));
        if (!WriteExact(file, zeros.data(), chunk, cursor)) return false;
    }
    return true;
}
#endif

} // namespace

MappedBsxAsset::~MappedBsxAsset() { Close(); }

MappedBsxAsset::MappedBsxAsset(MappedBsxAsset&& other) noexcept
    : fileHandle_(std::exchange(other.fileHandle_, nullptr)),
      mappingHandle_(std::exchange(other.mappingHandle_, nullptr)),
      view_(std::exchange(other.view_, nullptr)),
      mappedBytes_(std::exchange(other.mappedBytes_, 0)) {}

MappedBsxAsset& MappedBsxAsset::operator=(MappedBsxAsset&& other) noexcept {
    if (this != &other) {
        Close();
        fileHandle_ = std::exchange(other.fileHandle_, nullptr);
        mappingHandle_ = std::exchange(other.mappingHandle_, nullptr);
        view_ = std::exchange(other.view_, nullptr);
        mappedBytes_ = std::exchange(other.mappedBytes_, 0);
    }
    return *this;
}

void MappedBsxAsset::Close() noexcept {
#if !defined(BLACK_PLATFORM_WASM)
    if (view_) {
        UnmapViewOfFile(view_);
        view_ = nullptr;
    }
    if (mappingHandle_) {
        CloseHandle(static_cast<HANDLE>(mappingHandle_));
        mappingHandle_ = nullptr;
    }
    if (fileHandle_) {
        CloseHandle(static_cast<HANDLE>(fileHandle_));
        fileHandle_ = nullptr;
    }
#endif
    mappedBytes_ = 0;
}

const MeshVertex* MappedBsxAsset::Vertices() const noexcept {
    const BsxHeader* h = Header();
    if (!h) return nullptr;
    return reinterpret_cast<const MeshVertex*>(
        static_cast<const std::uint8_t*>(view_) + h->vertexOffset);
}

const std::uint32_t* MappedBsxAsset::Indices() const noexcept {
    const BsxHeader* h = Header();
    if (!h) return nullptr;
    return reinterpret_cast<const std::uint32_t*>(
        static_cast<const std::uint8_t*>(view_) + h->indexOffset);
}

const BsxExtensionDirectoryHeader*
MappedBsxAsset::ExtensionDirectory() const noexcept {
    const BsxHeader* h = Header();
    if (!h || h->version < kBsxVersion2 ||
        (h->flags & kBsxFlagExtensionDirectory) == 0u ||
        h->extensionDirectoryOffset == 0u)
        return nullptr;
    return reinterpret_cast<const BsxExtensionDirectoryHeader*>(
        static_cast<const std::uint8_t*>(view_) +
        h->extensionDirectoryOffset);
}

const BsxSectionEntry* MappedBsxAsset::SectionEntries() const noexcept {
    const auto* directory = ExtensionDirectory();
    if (!directory) return nullptr;
    return reinterpret_cast<const BsxSectionEntry*>(
        static_cast<const std::uint8_t*>(view_) + directory->entriesOffset);
}

const BsxSectionEntry*
MappedBsxAsset::FindSection(BsxSectionType type) const noexcept {
    const auto* directory = ExtensionDirectory();
    const auto* entries = SectionEntries();
    if (!directory || !entries) return nullptr;
    const auto wanted = static_cast<std::uint32_t>(type);
    for (std::uint32_t i = 0; i < directory->entryCount; ++i)
        if (entries[i].type == wanted) return &entries[i];
    return nullptr;
}

const void*
MappedBsxAsset::SectionData(const BsxSectionEntry* section) const noexcept {
    if (!view_ || !section ||
        !RangeWithin(section->offset, section->sizeBytes, mappedBytes_))
        return nullptr;
    return static_cast<const std::uint8_t*>(view_) + section->offset;
}

const MeshNormal* MappedBsxAsset::Normals() const noexcept {
    const auto* section = FindSection(BsxSectionType::normals);
    return static_cast<const MeshNormal*>(SectionData(section));
}
const MeshTangent* MappedBsxAsset::Tangents() const noexcept {
    const auto* section = FindSection(BsxSectionType::tangents);
    return static_cast<const MeshTangent*>(SectionData(section));
}
const MeshTexcoord* MappedBsxAsset::Texcoords0() const noexcept {
    const auto* section = FindSection(BsxSectionType::texcoords0);
    return static_cast<const MeshTexcoord*>(SectionData(section));
}
const MeshJointIndices* MappedBsxAsset::JointIndices() const noexcept {
    const auto* section = FindSection(BsxSectionType::jointIndices);
    return static_cast<const MeshJointIndices*>(SectionData(section));
}
const MeshJointWeights* MappedBsxAsset::JointWeights() const noexcept {
    const auto* section = FindSection(BsxSectionType::jointWeights);
    return static_cast<const MeshJointWeights*>(SectionData(section));
}
const std::uint32_t* MappedBsxAsset::TriangleMaterialIds() const noexcept {
    const auto* section = FindSection(BsxSectionType::triangleMaterialIds);
    return static_cast<const std::uint32_t*>(SectionData(section));
}

bool MappedBsxAsset::Open(const std::wstring& path, std::string& outError) {
    Close();
#if defined(BLACK_PLATFORM_WASM)
    (void)path;
    outError = "MappedBsxAsset: Win32 file mapping unavailable on WASM";
    return false;
#else
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
                              nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        outError = "MappedBsxAsset: CreateFileW failed";
        return false;
    }
    LARGE_INTEGER fileSize{};
    if (!GetFileSizeEx(file, &fileSize) ||
        fileSize.QuadPart < static_cast<LONGLONG>(sizeof(BsxHeader))) {
        CloseHandle(file);
        outError = "MappedBsxAsset: file smaller than BsxHeader";
        return false;
    }
    HANDLE mapping = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
    if (!mapping) {
        CloseHandle(file);
        outError = "MappedBsxAsset: CreateFileMappingW failed";
        return false;
    }
    void* view = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    if (!view) {
        CloseHandle(mapping);
        CloseHandle(file);
        outError = "MappedBsxAsset: MapViewOfFile failed";
        return false;
    }
    fileHandle_ = file;
    mappingHandle_ = mapping;
    view_ = view;
    mappedBytes_ = static_cast<std::uint64_t>(fileSize.QuadPart);

    WIN32_MEMORY_RANGE_ENTRY range{view, static_cast<SIZE_T>(mappedBytes_)};
    PrefetchVirtualMemory(GetCurrentProcess(), 1, &range, 0);

    const BsxHeader* h = Header();
    if (std::memcmp(h->magic, "BLACKBSX", 8) != 0 ||
        (h->version != kBsxVersion1 && h->version != kBsxVersion2)) {
        Close();
        outError = "MappedBsxAsset: invalid magic or unsupported version";
        return false;
    }
    if (h->version == kBsxVersion1 &&
        (h->flags != 0u || h->extensionDirectoryOffset != 0u)) {
        Close();
        outError = "MappedBsxAsset: v1 header contains unsupported extension data";
        return false;
    }
    if (h->version == kBsxVersion2) {
        if ((h->flags & ~kBsxFlagExtensionDirectory) != 0u ||
            (((h->flags & kBsxFlagExtensionDirectory) != 0u) !=
             (h->extensionDirectoryOffset != 0u))) {
            Close();
            outError = "MappedBsxAsset: invalid v2 extension flags";
            return false;
        }
    }
    if (h->vertexStride != sizeof(MeshVertex) || h->vertexCount == 0u ||
        h->indexCount == 0u || (h->indexCount % 3u) != 0u) {
        Close();
        outError = "MappedBsxAsset: invalid vertex/index counts or stride";
        return false;
    }

    const std::uint64_t vertexBytes =
        static_cast<std::uint64_t>(h->vertexCount) * sizeof(MeshVertex);
    const std::uint64_t indexBytes =
        static_cast<std::uint64_t>(h->indexCount) * sizeof(std::uint32_t);
    if (h->vertexOffset < sizeof(BsxHeader) ||
        (h->vertexOffset % 64u) != 0u ||
        !RangeWithin(h->vertexOffset, vertexBytes, mappedBytes_) ||
        h->indexOffset < h->vertexOffset + vertexBytes ||
        (h->indexOffset % 16u) != 0u ||
        !RangeWithin(h->indexOffset, indexBytes, mappedBytes_)) {
        Close();
        outError = "MappedBsxAsset: section offsets exceed mapped file bounds";
        return false;
    }

    const MeshVertex* vertices = Vertices();
    for (std::uint32_t i = 0; i < h->vertexCount; ++i) {
        for (float value : vertices[i].position)
            if (!std::isfinite(value)) {
                Close();
                outError = "MappedBsxAsset: non-finite vertex position";
                return false;
            }
        for (float value : vertices[i].color)
            if (!std::isfinite(value)) {
                Close();
                outError = "MappedBsxAsset: non-finite vertex color";
                return false;
            }
    }
    const std::uint32_t* indices = Indices();
    for (std::uint32_t i = 0; i < h->indexCount; ++i) {
        if (indices[i] >= h->vertexCount) {
            Close();
            outError = "MappedBsxAsset: out-of-range vertex index";
            return false;
        }
    }

    if ((h->flags & kBsxFlagExtensionDirectory) == 0u) return true;

    const std::uint64_t indexEnd =
        static_cast<std::uint64_t>(h->indexOffset) + indexBytes;
    if (h->extensionDirectoryOffset < indexEnd ||
        (h->extensionDirectoryOffset % 16u) != 0u ||
        !RangeWithin(h->extensionDirectoryOffset,
                     sizeof(BsxExtensionDirectoryHeader), mappedBytes_)) {
        Close();
        outError = "MappedBsxAsset: extension directory is out of bounds";
        return false;
    }

    const auto* directory = ExtensionDirectory();
    if (!directory || std::memcmp(directory->magic, "BSXEXT01", 8) != 0 ||
        directory->version != 1u ||
        directory->entryStride != sizeof(BsxSectionEntry) ||
        directory->reserved != 0u ||
        directory->entryCount == 0u || directory->entryCount > 1024u) {
        Close();
        outError = "MappedBsxAsset: invalid extension directory header";
        return false;
    }
    const std::uint64_t entryBytes =
        static_cast<std::uint64_t>(directory->entryCount) *
        sizeof(BsxSectionEntry);
    const std::uint64_t minimumEntriesOffset =
        static_cast<std::uint64_t>(h->extensionDirectoryOffset) +
        sizeof(BsxExtensionDirectoryHeader);
    if (directory->entriesOffset < minimumEntriesOffset ||
        (directory->entriesOffset % alignof(BsxSectionEntry)) != 0u ||
        !RangeWithin(directory->entriesOffset, entryBytes, mappedBytes_)) {
        Close();
        outError = "MappedBsxAsset: extension entry table is out of bounds";
        return false;
    }

    const auto* entries = SectionEntries();
    const std::uint64_t entryTableEnd = directory->entriesOffset + entryBytes;
    std::uint64_t previousEnd = entryTableEnd;
    for (std::uint32_t i = 0; i < directory->entryCount; ++i) {
        const auto& entry = entries[i];
        if (entry.type == 0u || entry.version == 0u ||
            !ExactSectionBytes(entry.elementCount, entry.elementStride,
                               entry.sizeBytes) ||
            entry.offset < previousEnd || (entry.offset % 16u) != 0u ||
            !RangeWithin(entry.offset, entry.sizeBytes, mappedBytes_)) {
            Close();
            outError = "MappedBsxAsset: invalid extension section range";
            return false;
        }
        for (std::uint32_t j = 0; j < i; ++j) {
            if (entries[j].type == entry.type) {
                Close();
                outError = "MappedBsxAsset: duplicate extension section type";
                return false;
            }
        }
        previousEnd = entry.offset + entry.sizeBytes;
    }

    const auto validateKnown = [&](BsxSectionType type,
                                   std::uint32_t expectedCount,
                                   std::uint32_t expectedStride) {
        const auto* section = FindSection(type);
        return !section ||
            (section->version == 1u &&
             section->elementCount == expectedCount &&
             section->elementStride == expectedStride);
    };
    if (!validateKnown(BsxSectionType::normals, h->vertexCount,
                       sizeof(MeshNormal)) ||
        !validateKnown(BsxSectionType::tangents, h->vertexCount,
                       sizeof(MeshTangent)) ||
        !validateKnown(BsxSectionType::texcoords0, h->vertexCount,
                       sizeof(MeshTexcoord)) ||
        !validateKnown(BsxSectionType::jointIndices, h->vertexCount,
                       sizeof(MeshJointIndices)) ||
        !validateKnown(BsxSectionType::jointWeights, h->vertexCount,
                       sizeof(MeshJointWeights)) ||
        !validateKnown(BsxSectionType::triangleMaterialIds,
                       h->indexCount / 3u, sizeof(std::uint32_t))) {
        Close();
        outError = "MappedBsxAsset: known extension section has invalid schema";
        return false;
    }

    const bool hasJointIndices = FindSection(BsxSectionType::jointIndices) != nullptr;
    const bool hasJointWeights = FindSection(BsxSectionType::jointWeights) != nullptr;
    if (hasJointIndices != hasJointWeights) {
        Close();
        outError = "MappedBsxAsset: joint index/weight sections must be paired";
        return false;
    }

    if (const auto* values = Normals()) {
        for (std::uint32_t i = 0; i < h->vertexCount; ++i)
            for (float value : values[i])
                if (!std::isfinite(value)) {
                    Close();
                    outError = "MappedBsxAsset: non-finite normal data";
                    return false;
                }
    }
    if (const auto* values = Tangents()) {
        for (std::uint32_t i = 0; i < h->vertexCount; ++i)
            for (float value : values[i])
                if (!std::isfinite(value)) {
                    Close();
                    outError = "MappedBsxAsset: non-finite tangent data";
                    return false;
                }
    }
    if (const auto* values = Texcoords0()) {
        for (std::uint32_t i = 0; i < h->vertexCount; ++i)
            for (float value : values[i])
                if (!std::isfinite(value)) {
                    Close();
                    outError = "MappedBsxAsset: non-finite texcoord data";
                    return false;
                }
    }
    if (const auto* values = JointWeights()) {
        for (std::uint32_t i = 0; i < h->vertexCount; ++i) {
            double sum = 0.0;
            for (float value : values[i]) {
                if (!std::isfinite(value) || value < 0.0f) {
                    Close();
                    outError = "MappedBsxAsset: invalid joint weight data";
                    return false;
                }
                sum += value;
            }
            if (!std::isfinite(sum) || std::abs(sum - 1.0) > 1.0e-4) {
                Close();
                outError = "MappedBsxAsset: non-normalized joint weights";
                return false;
            }
        }
    }

    return true;
#endif
}

bool MappedBsxAsset::WriteFile(const std::wstring& path, const MeshData& mesh,
                               std::string& outError) {
#if defined(BLACK_PLATFORM_WASM)
    (void)path;
    (void)mesh;
    outError = "MappedBsxAsset::WriteFile unavailable on WASM";
    return false;
#else
    if (!mesh.jointIndices1.empty() || !mesh.jointWeights1.empty()) {
        outError = "BSX legacy file format does not encode secondary joint influences";
        return false;
    }
    if (!Scene::ValidateMeshData(mesh)) {
        outError = "MappedBsxAsset::WriteFile: mesh failed validation";
        return false;
    }

    const bool hasExtensions =
        !mesh.normals.empty() || !mesh.tangents.empty() ||
        !mesh.texcoords0.empty() || !mesh.jointIndices.empty() ||
        !mesh.jointWeights.empty() || !mesh.triangleMaterialIds.empty();

    BsxHeader header{};
    std::memcpy(header.magic, "BLACKBSX", 8);
    header.version = hasExtensions ? kBsxVersion2 : kBsxVersion1;
    header.flags = hasExtensions ? kBsxFlagExtensionDirectory : 0u;
    header.vertexOffset = sizeof(BsxHeader);
    header.vertexCount = static_cast<std::uint32_t>(mesh.vertices.size());
    header.vertexStride = sizeof(MeshVertex);
    const std::uint64_t vertexBytes =
        static_cast<std::uint64_t>(header.vertexCount) * sizeof(MeshVertex);
    const std::uint64_t alignedIndexOffset =
        AlignUp(static_cast<std::uint64_t>(header.vertexOffset) + vertexBytes, 16u);
    if (alignedIndexOffset > UINT32_MAX) {
        outError = "MappedBsxAsset::WriteFile: mesh exceeds 4 GiB offset limit";
        return false;
    }
    header.indexOffset = static_cast<std::uint32_t>(alignedIndexOffset);
    header.indexCount = static_cast<std::uint32_t>(mesh.indices.size());
    const std::uint64_t indexBytes =
        static_cast<std::uint64_t>(header.indexCount) * sizeof(std::uint32_t);

    for (int axis = 0; axis < 3; ++axis) {
        header.boundsMin[axis] = std::numeric_limits<float>::max();
        header.boundsMax[axis] = std::numeric_limits<float>::lowest();
    }
    for (const auto& vertex : mesh.vertices) {
        for (int axis = 0; axis < 3; ++axis) {
            header.boundsMin[axis] =
                (std::min)(header.boundsMin[axis], vertex.position[axis]);
            header.boundsMax[axis] =
                (std::max)(header.boundsMax[axis], vertex.position[axis]);
        }
    }

    BsxExtensionDirectoryHeader directory{};
    std::array<BsxSectionEntry, 6> entries{};
    std::array<const void*, 6> sectionData{};
    std::uint32_t entryCount = 0;
    std::uint64_t finalBytes =
        static_cast<std::uint64_t>(header.indexOffset) + indexBytes;

    if (hasExtensions) {
        const auto addSection = [&](BsxSectionType type, const void* data,
                                    std::uint32_t count, std::uint32_t stride) {
            auto& entry = entries[entryCount];
            entry.type = static_cast<std::uint32_t>(type);
            entry.version = 1u;
            entry.elementCount = count;
            entry.elementStride = stride;
            entry.sizeBytes = static_cast<std::uint64_t>(count) * stride;
            sectionData[entryCount] = data;
            ++entryCount;
        };
        if (!mesh.normals.empty())
            addSection(BsxSectionType::normals, mesh.normals.data(),
                       header.vertexCount, sizeof(MeshNormal));
        if (!mesh.tangents.empty())
            addSection(BsxSectionType::tangents, mesh.tangents.data(),
                       header.vertexCount, sizeof(MeshTangent));
        if (!mesh.texcoords0.empty())
            addSection(BsxSectionType::texcoords0, mesh.texcoords0.data(),
                       header.vertexCount, sizeof(MeshTexcoord));
        if (!mesh.jointIndices.empty())
            addSection(BsxSectionType::jointIndices, mesh.jointIndices.data(),
                       header.vertexCount, sizeof(MeshJointIndices));
        if (!mesh.jointWeights.empty())
            addSection(BsxSectionType::jointWeights, mesh.jointWeights.data(),
                       header.vertexCount, sizeof(MeshJointWeights));
        if (!mesh.triangleMaterialIds.empty())
            addSection(BsxSectionType::triangleMaterialIds,
                       mesh.triangleMaterialIds.data(),
                       header.indexCount / 3u, sizeof(std::uint32_t));

        const std::uint64_t directoryOffset = AlignUp(finalBytes, 16u);
        if (directoryOffset > UINT32_MAX) {
            outError = "MappedBsxAsset::WriteFile: extension directory exceeds 4 GiB";
            return false;
        }
        header.extensionDirectoryOffset =
            static_cast<std::uint32_t>(directoryOffset);
        std::memcpy(directory.magic, "BSXEXT01", 8);
        directory.version = 1u;
        directory.entryCount = entryCount;
        directory.entryStride = sizeof(BsxSectionEntry);
        directory.entriesOffset =
            directoryOffset + sizeof(BsxExtensionDirectoryHeader);

        std::uint64_t cursor = AlignUp(
            directory.entriesOffset +
                static_cast<std::uint64_t>(entryCount) * sizeof(BsxSectionEntry),
            16u);
        for (std::uint32_t i = 0; i < entryCount; ++i) {
            entries[i].offset = cursor;
            cursor = AlignUp(cursor + entries[i].sizeBytes, 16u);
        }
        finalBytes = cursor;
    }

    if (finalBytes > UINT32_MAX) {
        outError = "MappedBsxAsset::WriteFile: asset exceeds current 4 GiB file limit";
        return false;
    }

    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                              CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        outError = "MappedBsxAsset::WriteFile: CreateFileW failed";
        return false;
    }

    std::uint64_t cursor = 0;
    const auto failWrite = [&](const char* message) {
        CloseHandle(file);
        outError = message;
        return false;
    };
    if (!WriteExact(file, &header, sizeof(header), cursor))
        return failWrite("MappedBsxAsset::WriteFile: header write failed");
    if (!PadTo(file, header.vertexOffset, cursor) ||
        !WriteExact(file, mesh.vertices.data(), vertexBytes, cursor))
        return failWrite("MappedBsxAsset::WriteFile: vertex write failed");
    if (!PadTo(file, header.indexOffset, cursor) ||
        !WriteExact(file, mesh.indices.data(), indexBytes, cursor))
        return failWrite("MappedBsxAsset::WriteFile: index write failed");

    if (hasExtensions) {
        if (!PadTo(file, header.extensionDirectoryOffset, cursor) ||
            !WriteExact(file, &directory, sizeof(directory), cursor) ||
            !PadTo(file, directory.entriesOffset, cursor) ||
            !WriteExact(file, entries.data(),
                        static_cast<std::uint64_t>(entryCount) *
                            sizeof(BsxSectionEntry),
                        cursor))
            return failWrite("MappedBsxAsset::WriteFile: extension directory write failed");

        for (std::uint32_t i = 0; i < entryCount; ++i) {
            if (!PadTo(file, entries[i].offset, cursor) ||
                !WriteExact(file, sectionData[i], entries[i].sizeBytes, cursor))
                return failWrite("MappedBsxAsset::WriteFile: extension section write failed");
        }
        if (!PadTo(file, finalBytes, cursor))
            return failWrite("MappedBsxAsset::WriteFile: final padding write failed");
    }

    CloseHandle(file);
    return true;
#endif
}

bool MappedBsxAsset::WriteFileWithSections(
    const std::wstring& path, const MeshData& mesh,
    std::span<const BsxWriteSection> extraSections, std::string& outError) {
#if defined(BLACK_PLATFORM_WASM)
    (void)path;
    (void)mesh;
    (void)extraSections;
    outError = "MappedBsxAsset::WriteFileWithSections unavailable on WASM";
    return false;
#else
    if (extraSections.empty()) return WriteFile(path, mesh, outError);
    if (!mesh.jointIndices1.empty() || !mesh.jointWeights1.empty()) {
        outError = "BSX legacy file format does not encode secondary joint influences";
        return false;
    }
    if (!Scene::ValidateMeshData(mesh)) {
        outError = "MappedBsxAsset::WriteFileWithSections: mesh failed validation";
        return false;
    }

    std::vector<BsxWriteSection> sections;
    try {
        sections.reserve(6u + extraSections.size());
    } catch (const std::bad_alloc&) {
        outError = "MappedBsxAsset::WriteFileWithSections: section allocation failed";
        return false;
    }
    const auto append = [&](BsxSectionType type, const void* data,
                            std::uint32_t count, std::uint32_t stride) {
        sections.push_back({type, 1u, data, count, stride});
    };
    if (!mesh.normals.empty())
        append(BsxSectionType::normals, mesh.normals.data(),
               static_cast<std::uint32_t>(mesh.normals.size()), sizeof(MeshNormal));
    if (!mesh.tangents.empty())
        append(BsxSectionType::tangents, mesh.tangents.data(),
               static_cast<std::uint32_t>(mesh.tangents.size()), sizeof(MeshTangent));
    if (!mesh.texcoords0.empty())
        append(BsxSectionType::texcoords0, mesh.texcoords0.data(),
               static_cast<std::uint32_t>(mesh.texcoords0.size()), sizeof(MeshTexcoord));
    if (!mesh.jointIndices.empty())
        append(BsxSectionType::jointIndices, mesh.jointIndices.data(),
               static_cast<std::uint32_t>(mesh.jointIndices.size()),
               sizeof(MeshJointIndices));
    if (!mesh.jointWeights.empty())
        append(BsxSectionType::jointWeights, mesh.jointWeights.data(),
               static_cast<std::uint32_t>(mesh.jointWeights.size()),
               sizeof(MeshJointWeights));
    if (!mesh.triangleMaterialIds.empty())
        append(BsxSectionType::triangleMaterialIds,
               mesh.triangleMaterialIds.data(),
               static_cast<std::uint32_t>(mesh.triangleMaterialIds.size()),
               sizeof(std::uint32_t));

    for (const auto& section : extraSections) {
        if (section.type == BsxSectionType{} || section.version == 0u ||
            !section.data || section.elementCount == 0u ||
            section.elementStride == 0u) {
            outError = "MappedBsxAsset::WriteFileWithSections: invalid extra section";
            return false;
        }
        sections.push_back(section);
    }
    if (sections.empty() || sections.size() > 1024u) {
        outError = "MappedBsxAsset::WriteFileWithSections: invalid section count";
        return false;
    }
    for (std::size_t i = 0; i < sections.size(); ++i) {
        for (std::size_t j = 0; j < i; ++j) {
            if (sections[i].type == sections[j].type) {
                outError =
                    "MappedBsxAsset::WriteFileWithSections: duplicate section type";
                return false;
            }
        }
    }

    BsxHeader header{};
    std::memcpy(header.magic, "BLACKBSX", 8);
    header.version = kBsxVersion2;
    header.flags = kBsxFlagExtensionDirectory;
    header.vertexOffset = sizeof(BsxHeader);
    header.vertexCount = static_cast<std::uint32_t>(mesh.vertices.size());
    header.vertexStride = sizeof(MeshVertex);
    const std::uint64_t vertexBytes =
        static_cast<std::uint64_t>(header.vertexCount) * sizeof(MeshVertex);
    const std::uint64_t alignedIndexOffset =
        AlignUp(static_cast<std::uint64_t>(header.vertexOffset) + vertexBytes, 16u);
    if (alignedIndexOffset > UINT32_MAX) {
        outError =
            "MappedBsxAsset::WriteFileWithSections: mesh exceeds 4 GiB offset limit";
        return false;
    }
    header.indexOffset = static_cast<std::uint32_t>(alignedIndexOffset);
    header.indexCount = static_cast<std::uint32_t>(mesh.indices.size());
    const std::uint64_t indexBytes =
        static_cast<std::uint64_t>(header.indexCount) * sizeof(std::uint32_t);

    for (int axis = 0; axis < 3; ++axis) {
        header.boundsMin[axis] = std::numeric_limits<float>::max();
        header.boundsMax[axis] = std::numeric_limits<float>::lowest();
    }
    for (const auto& vertex : mesh.vertices) {
        for (int axis = 0; axis < 3; ++axis) {
            header.boundsMin[axis] =
                (std::min)(header.boundsMin[axis], vertex.position[axis]);
            header.boundsMax[axis] =
                (std::max)(header.boundsMax[axis], vertex.position[axis]);
        }
    }

    BsxExtensionDirectoryHeader directory{};
    const std::uint64_t indexEnd =
        static_cast<std::uint64_t>(header.indexOffset) + indexBytes;
    const std::uint64_t directoryOffset = AlignUp(indexEnd, 16u);
    if (directoryOffset > UINT32_MAX) {
        outError =
            "MappedBsxAsset::WriteFileWithSections: extension directory exceeds 4 GiB";
        return false;
    }
    header.extensionDirectoryOffset =
        static_cast<std::uint32_t>(directoryOffset);
    std::memcpy(directory.magic, "BSXEXT01", 8);
    directory.version = 1u;
    directory.entryCount = static_cast<std::uint32_t>(sections.size());
    directory.entryStride = sizeof(BsxSectionEntry);
    directory.entriesOffset =
        directoryOffset + sizeof(BsxExtensionDirectoryHeader);

    std::vector<BsxSectionEntry> entries(sections.size());
    std::uint64_t fileCursor = AlignUp(
        directory.entriesOffset +
            static_cast<std::uint64_t>(entries.size()) * sizeof(BsxSectionEntry),
        16u);
    for (std::size_t i = 0; i < sections.size(); ++i) {
        const auto& source = sections[i];
        auto& entry = entries[i];
        entry.type = static_cast<std::uint32_t>(source.type);
        entry.version = source.version;
        entry.offset = fileCursor;
        entry.elementCount = source.elementCount;
        entry.elementStride = source.elementStride;
        entry.sizeBytes =
            static_cast<std::uint64_t>(source.elementCount) * source.elementStride;
        if (entry.sizeBytes == 0u ||
            entry.sizeBytes / source.elementStride != source.elementCount) {
            outError =
                "MappedBsxAsset::WriteFileWithSections: section size overflow";
            return false;
        }
        fileCursor = AlignUp(fileCursor + entry.sizeBytes, 16u);
        if (fileCursor > UINT32_MAX) {
            outError =
                "MappedBsxAsset::WriteFileWithSections: asset exceeds current 4 GiB limit";
            return false;
        }
    }

    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                              CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        outError = "MappedBsxAsset::WriteFileWithSections: CreateFileW failed";
        return false;
    }
    std::uint64_t cursor = 0;
    const auto failWrite = [&](const char* message) {
        CloseHandle(file);
        outError = message;
        return false;
    };
    if (!WriteExact(file, &header, sizeof(header), cursor) ||
        !PadTo(file, header.vertexOffset, cursor) ||
        !WriteExact(file, mesh.vertices.data(), vertexBytes, cursor))
        return failWrite(
            "MappedBsxAsset::WriteFileWithSections: base vertex write failed");
    if (!PadTo(file, header.indexOffset, cursor) ||
        !WriteExact(file, mesh.indices.data(), indexBytes, cursor))
        return failWrite(
            "MappedBsxAsset::WriteFileWithSections: base index write failed");
    if (!PadTo(file, header.extensionDirectoryOffset, cursor) ||
        !WriteExact(file, &directory, sizeof(directory), cursor) ||
        !PadTo(file, directory.entriesOffset, cursor) ||
        !WriteExact(file, entries.data(),
                    static_cast<std::uint64_t>(entries.size()) *
                        sizeof(BsxSectionEntry),
                    cursor))
        return failWrite(
            "MappedBsxAsset::WriteFileWithSections: directory write failed");

    for (std::size_t i = 0; i < entries.size(); ++i) {
        if (!PadTo(file, entries[i].offset, cursor) ||
            !WriteExact(file, sections[i].data, entries[i].sizeBytes, cursor))
            return failWrite(
                "MappedBsxAsset::WriteFileWithSections: section write failed");
    }
    if (!PadTo(file, fileCursor, cursor))
        return failWrite(
            "MappedBsxAsset::WriteFileWithSections: final padding write failed");

    CloseHandle(file);
    return true;
#endif
}

} // namespace black
