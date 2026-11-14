#include "bsx_asset.h"
#include "scene.h"

#if !defined(BLACK_PLATFORM_WASM)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <utility>

namespace black {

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

bool MappedBsxAsset::Open(const std::wstring& path, std::string& outError) {
    Close();
#if defined(BLACK_PLATFORM_WASM)
    (void)path;
    outError = "MappedBsxAsset: Win32 file mapping unavailable on WASM";
    return false;
#else
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
                              nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        outError = "MappedBsxAsset: CreateFileW failed";
        return false;
    }
    LARGE_INTEGER fileSize{};
    if (!GetFileSizeEx(file, &fileSize) || fileSize.QuadPart < static_cast<LONGLONG>(sizeof(BsxHeader))) {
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

    // Issue asynchronous OS page prefetch so the mapped pages enter RAM in the background.
    WIN32_MEMORY_RANGE_ENTRY range{view, static_cast<SIZE_T>(mappedBytes_)};
    PrefetchVirtualMemory(GetCurrentProcess(), 1, &range, 0);

    const BsxHeader* h = Header();
    if (std::memcmp(h->magic, "BLACKBSX", 8) != 0 || h->version != 1) {
        Close();
        outError = "MappedBsxAsset: invalid magic or unsupported version";
        return false;
    }
    if (h->vertexStride != sizeof(MeshVertex) || h->vertexCount == 0 ||
        h->indexCount == 0 || (h->indexCount % 3) != 0) {
        Close();
        outError = "MappedBsxAsset: invalid vertex/index counts or stride";
        return false;
    }
    const std::uint64_t vertexBytes = static_cast<std::uint64_t>(h->vertexCount) * sizeof(MeshVertex);
    const std::uint64_t indexBytes = static_cast<std::uint64_t>(h->indexCount) * sizeof(std::uint32_t);
    if (h->vertexOffset < sizeof(BsxHeader) ||
        h->vertexOffset + vertexBytes > mappedBytes_ ||
        h->indexOffset < h->vertexOffset + vertexBytes ||
        h->indexOffset + indexBytes > mappedBytes_) {
        Close();
        outError = "MappedBsxAsset: section offsets exceed mapped file bounds";
        return false;
    }
    const std::uint32_t* indices = Indices();
    for (std::uint32_t i = 0; i < h->indexCount; ++i) {
        if (indices[i] >= h->vertexCount) {
            Close();
            outError = "MappedBsxAsset: out-of-range vertex index";
            return false;
        }
    }
    return true;
#endif
}

bool MappedBsxAsset::WriteFile(const std::wstring& path, const MeshData& mesh, std::string& outError) {
#if defined(BLACK_PLATFORM_WASM)
    (void)path;
    (void)mesh;
    outError = "MappedBsxAsset::WriteFile unavailable on WASM";
    return false;
#else
    if (!Scene::ValidateMeshData(mesh)) {
        outError = "MappedBsxAsset::WriteFile: mesh failed validation";
        return false;
    }
    BsxHeader header{};
    std::memcpy(header.magic, "BLACKBSX", 8);
    header.version = 1;
    header.vertexOffset = sizeof(BsxHeader);
    header.vertexCount = static_cast<std::uint32_t>(mesh.vertices.size());
    header.vertexStride = sizeof(MeshVertex);
    const std::uint64_t vertexBytes = static_cast<std::uint64_t>(header.vertexCount) * sizeof(MeshVertex);
    const std::uint64_t alignedIndexOffset = (static_cast<std::uint64_t>(header.vertexOffset) + vertexBytes + 15ull) & ~15ull;
    if (alignedIndexOffset > UINT32_MAX) {
        outError = "MappedBsxAsset::WriteFile: mesh exceeds 4 GiB offset limit";
        return false;
    }
    header.indexOffset = static_cast<std::uint32_t>(alignedIndexOffset);
    header.indexCount = static_cast<std::uint32_t>(mesh.indices.size());

    for (int axis = 0; axis < 3; ++axis) {
        header.boundsMin[axis] = std::numeric_limits<float>::max();
        header.boundsMax[axis] = std::numeric_limits<float>::lowest();
    }
    for (const auto& v : mesh.vertices) {
        for (int axis = 0; axis < 3; ++axis) {
            header.boundsMin[axis] = (std::min)(header.boundsMin[axis], v.position[axis]);
            header.boundsMax[axis] = (std::max)(header.boundsMax[axis], v.position[axis]);
        }
    }

    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        outError = "MappedBsxAsset::WriteFile: CreateFileW failed";
        return false;
    }
    DWORD written = 0;
    if (!::WriteFile(file, &header, sizeof(header), &written, nullptr) || written != sizeof(header)) {
        CloseHandle(file);
        outError = "MappedBsxAsset::WriteFile: header write failed";
        return false;
    }
    if (!::WriteFile(file, mesh.vertices.data(), static_cast<DWORD>(vertexBytes), &written, nullptr) ||
        written != static_cast<DWORD>(vertexBytes)) {
        CloseHandle(file);
        outError = "MappedBsxAsset::WriteFile: vertex write failed";
        return false;
    }
    const std::uint64_t padBytes = alignedIndexOffset - (header.vertexOffset + vertexBytes);
    if (padBytes > 0) {
        const std::uint8_t zeros[16]{};
        if (!::WriteFile(file, zeros, static_cast<DWORD>(padBytes), &written, nullptr) ||
            written != static_cast<DWORD>(padBytes)) {
            CloseHandle(file);
            outError = "MappedBsxAsset::WriteFile: padding write failed";
            return false;
        }
    }
    const std::uint64_t indexBytes = static_cast<std::uint64_t>(header.indexCount) * sizeof(std::uint32_t);
    if (!::WriteFile(file, mesh.indices.data(), static_cast<DWORD>(indexBytes), &written, nullptr) ||
        written != static_cast<DWORD>(indexBytes)) {
        CloseHandle(file);
        outError = "MappedBsxAsset::WriteFile: index write failed";
        return false;
    }
    CloseHandle(file);
    return true;
#endif
}

} // namespace black
