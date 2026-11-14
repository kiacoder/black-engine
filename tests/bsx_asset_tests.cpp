#include "bsx_asset.h"
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <windows.h>

int main() {
    int failures = 0;
    auto check = [&](bool v, const char* m) {
        if (!v) { std::cerr << "FAIL: " << m << '\n'; ++failures; }
    };

    black::MeshData mesh;
    mesh.vertices = {
        {{-1.0f, -1.0f, 0.0f}, {1.0f, 0.0f, 0.0f}},
        {{ 1.0f, -1.0f, 0.0f}, {0.0f, 1.0f, 0.0f}},
        {{ 0.0f,  1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}},
    };
    mesh.indices = {0, 1, 2};

    wchar_t tempDir[MAX_PATH]{};
    GetTempPathW(MAX_PATH, tempDir);
    const std::wstring bsxPath = std::wstring(tempDir) + L"black_engine_test_mesh.bsx";

    std::string err;
    check(black::MappedBsxAsset::WriteFile(bsxPath, mesh, err), "WriteFile creates valid .bsx");

    black::MappedBsxAsset mapped;
    check(mapped.Open(bsxPath, err), "Open memory-maps .bsx without parsing");
    check(mapped.IsOpen(), "IsOpen reports true");
    check(mapped.VertexCount() == 3 && mapped.IndexCount() == 3, "mapped header counts match");
    check(mapped.Header()->boundsMin[0] == -1.0f && mapped.Header()->boundsMax[1] == 1.0f,
          "AABB bounds stored in 64-byte header");
    check(mapped.Vertices()[2].position[1] == 1.0f && mapped.Indices()[2] == 2,
          "zero-copy vertex and index pointers match source data");

    mapped.Close();
    DeleteFileW(bsxPath.c_str());

    std::cout << (failures ? "BSX asset tests FAILED\n" : "BSX asset tests passed\n");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
