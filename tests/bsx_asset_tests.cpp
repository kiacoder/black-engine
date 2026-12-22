#include "bsx_asset.h"

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string>
#include <windows.h>

namespace {

bool OverwriteAt(const std::wstring& path, std::uint64_t offset,
                 const void* data, DWORD bytes) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER position{};
    position.QuadPart = static_cast<LONGLONG>(offset);
    DWORD written = 0;
    const bool ok = SetFilePointerEx(file, position, nullptr, FILE_BEGIN) &&
        WriteFile(file, data, bytes, &written, nullptr) && written == bytes;
    CloseHandle(file);
    return ok;
}

black::MeshData MakeBaseMesh() {
    black::MeshData mesh;
    mesh.vertices = {
        {{-1.0f, -1.0f, 0.0f}, {1.0f, 0.0f, 0.0f}},
        {{ 1.0f, -1.0f, 0.0f}, {0.0f, 1.0f, 0.0f}},
        {{ 0.0f,  1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}},
    };
    mesh.indices = {0, 1, 2};
    return mesh;
}

black::MeshData MakeRichMesh() {
    auto mesh = MakeBaseMesh();
    mesh.normals = {{
        {0.0f, 0.0f, 1.0f},
        {0.0f, 0.0f, 1.0f},
        {0.0f, 0.0f, 1.0f},
    }};
    mesh.tangents = {{
        {1.0f, 0.0f, 0.0f, 1.0f},
        {1.0f, 0.0f, 0.0f, 1.0f},
        {1.0f, 0.0f, 0.0f, -1.0f},
    }};
    mesh.texcoords0 = {{
        {0.0f, 0.0f},
        {1.0f, 0.0f},
        {0.5f, 1.0f},
    }};
    mesh.jointIndices = {{
        {0u, 1u, 0u, 0u},
        {0u, 1u, 0u, 0u},
        {1u, 2u, 0u, 0u},
    }};
    mesh.jointWeights = {{
        {0.75f, 0.25f, 0.0f, 0.0f},
        {0.50f, 0.50f, 0.0f, 0.0f},
        {0.25f, 0.75f, 0.0f, 0.0f},
    }};
    mesh.triangleMaterialIds = {17u};
    return mesh;
}

} // namespace

int main() {
    int failures = 0;
    auto check = [&](bool value, const char* message) {
        if (!value) {
            std::cerr << "FAIL: " << message << '\n';
            ++failures;
        }
    };

    wchar_t tempDir[MAX_PATH]{};
    GetTempPathW(MAX_PATH, tempDir);
    const std::wstring base = tempDir;
    const std::wstring plainPath = base + L"black_engine_test_mesh_v1.bsx";
    const std::wstring richPath = base + L"black_engine_test_mesh_v2.bsx";
    const std::wstring invalidPath = base + L"black_engine_test_mesh_invalid.bsx";

    std::string error;

    const auto plain = MakeBaseMesh();
    check(black::MappedBsxAsset::WriteFile(plainPath, plain, error),
          "plain mesh writes a valid BSX asset");

    black::MappedBsxAsset mapped;
    check(mapped.Open(plainPath, error),
          "v1 BSX memory-maps without parsing");
    check(mapped.IsOpen(), "v1 IsOpen reports true");
    check(mapped.Header() &&
          mapped.Header()->version == black::kBsxVersion1 &&
          mapped.Header()->flags == 0u &&
          mapped.Header()->extensionDirectoryOffset == 0u,
          "plain mesh remains v1-compatible with no extension directory");
    check(mapped.VertexCount() == 3u && mapped.IndexCount() == 3u,
          "v1 mapped header counts match");
    check(mapped.Header()->boundsMin[0] == -1.0f &&
          mapped.Header()->boundsMax[1] == 1.0f,
          "v1 AABB bounds stay in the 64-byte header");
    check(mapped.Vertices()[2].position[1] == 1.0f &&
          mapped.Indices()[2] == 2u,
          "v1 zero-copy vertex/index pointers match source data");
    check(mapped.ExtensionDirectory() == nullptr &&
          mapped.Normals() == nullptr &&
          mapped.TriangleMaterialIds() == nullptr,
          "v1 exposes no extension sections");
    mapped.Close();

    const auto rich = MakeRichMesh();
    check(black::MappedBsxAsset::WriteFile(richPath, rich, error),
          "rich mesh writes a v2 BSX asset");
    auto extended=rich;
    for(auto& weights:extended.jointWeights) for(auto& w:weights) w*=.5f;
    extended.jointIndices1.assign(rich.vertices.size(),{3,4,5,6});
    extended.jointWeights1.assign(rich.vertices.size(),{.25f,.25f,0,0});
    const black::BsxWriteSection extra{};
    check(black::ValidateMeshAttributeStreams(extended)&&
          !black::MappedBsxAsset::WriteFile(richPath,extended,error)&&
          !black::MappedBsxAsset::WriteFileWithSections(richPath,extended,std::span(&extra,1),error),
          "legacy BSX writer rejects eight influences without replacing existing asset");
    check(mapped.Open(richPath, error),
          "v2 BSX memory-maps with zero-copy extension sections");
    check(mapped.Header() &&
          mapped.Header()->version == black::kBsxVersion2 &&
          (mapped.Header()->flags & black::kBsxFlagExtensionDirectory) != 0u,
          "rich mesh selects v2 extension-directory format");

    const auto* directory = mapped.ExtensionDirectory();
    check(directory && directory->version == 1u &&
          directory->entryCount == 6u &&
          directory->entryStride == sizeof(black::BsxSectionEntry),
          "v2 extension directory reports six typed sidecar sections");
    check(mapped.FindSection(black::BsxSectionType::normals) &&
          mapped.FindSection(black::BsxSectionType::normals)->elementStride ==
              sizeof(black::MeshNormal) &&
          mapped.FindSection(black::BsxSectionType::triangleMaterialIds) &&
          mapped.FindSection(black::BsxSectionType::triangleMaterialIds)
                  ->elementCount == 1u,
          "v2 section metadata preserves count and stride contracts");

    check(mapped.Normals() && mapped.Normals()[1][2] == 1.0f &&
          mapped.Tangents() && mapped.Tangents()[2][3] == -1.0f &&
          mapped.Texcoords0() && mapped.Texcoords0()[2][1] == 1.0f,
          "v2 normal/tangent/UV0 sections round-trip zero-copy");
    check(mapped.JointIndices() && mapped.JointIndices()[2][0] == 1u &&
          mapped.JointWeights() && mapped.JointWeights()[0][0] == 0.75f &&
          mapped.TriangleMaterialIds() &&
          mapped.TriangleMaterialIds()[0] == 17u,
          "v2 skinning/material sidecars round-trip zero-copy");

    const auto* firstEntry = mapped.SectionEntries();
    const std::uint64_t firstEntryFileOffset =
        directory ? directory->entriesOffset : 0u;
    black::BsxSectionEntry corruptEntry =
        firstEntry ? firstEntry[0] : black::BsxSectionEntry{};
    mapped.Close();

    auto invalid = rich;
    invalid.normals.pop_back();
    check(!black::MappedBsxAsset::WriteFile(invalidPath, invalid, error),
          "writer rejects misaligned optional attribute streams");

    corruptEntry.offset = (std::numeric_limits<std::uint64_t>::max)() - 15u;
    check(firstEntryFileOffset != 0u &&
          OverwriteAt(richPath, firstEntryFileOffset, &corruptEntry,
                      sizeof(corruptEntry)),
          "test corrupts one mapped v2 section entry");
    check(!mapped.Open(richPath, error),
          "v2 loader rejects out-of-bounds extension section before exposure");
    check(!mapped.IsOpen(),
          "failed v2 validation leaves mapping closed");

    DeleteFileW(plainPath.c_str());
    DeleteFileW(richPath.c_str());
    DeleteFileW(invalidPath.c_str());

    std::cout << (failures ? "BSX asset tests FAILED\n"
                           : "BSX asset tests passed: v1 compatibility + "
                             "v2 zero-copy sidecars + bounds validation\n");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
