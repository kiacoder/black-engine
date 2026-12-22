
#include "mesh_obj_import.h"

#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string_view>

namespace fs = std::filesystem;
namespace {
bool Write(const fs::path& path, std::string_view value) {
    std::ofstream out(path, std::ios::binary);
    out.write(value.data(), static_cast<std::streamsize>(value.size()));
    out.close();
    return bool(out);
}
struct TempDirectory {
    fs::path path;
    ~TempDirectory() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};
}
int main() {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    TempDirectory fixture{fs::temp_directory_path() / ("black-obj-mtl-" + std::to_string(stamp))};
    const auto asset = fixture.path / "asset";
    const auto mtl = asset / "materials";
    if (!fs::create_directories(mtl)) return EXIT_FAILURE;
    const auto obj = asset / "test.obj";
    constexpr auto shape = "v 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 0 1\n";
    constexpr auto face = "f -3/1 -2/2 -1/3 # inline comment\n";
    constexpr auto library = "mtllib materials/test.mtl\n";
    const std::string prefix = std::string(library) + shape;
    const auto mtlPath = mtl / "test.mtl";
    // Original 1 x 1 RGBA8 fixture: {17, 34, 51, 255}.
    constexpr unsigned char png[] = { 137, 80, 78, 71, 13, 10, 26, 10, 0, 0, 0, 13, 73, 72, 68, 82, 0, 0, 0, 1, 0, 0, 0, 1, 8, 6, 0, 0, 0, 31, 21, 196, 137, 0, 0, 0, 16, 73, 68, 65, 84, 120, 1, 1, 5, 0, 250, 255, 0, 17, 34, 51, 255, 2, 20, 1, 102, 185, 225, 250, 193, 0, 0, 0, 0, 73, 69, 78, 68, 174, 66, 96, 130 };
    if (!Write(mtl / "diffuse color.png", {reinterpret_cast<const char*>(png), sizeof(png)}) ||
        !Write(mtlPath, "newmtl Metallic paint\nKd .25 .5 .75\nKe 0 .1 .2\n"
                        "Ns 90\nPr .32\nPm .8\nd .9\nTr .8\n"
                        "map_Kd -clamp on diffuse color.png\n"
                        "newmtl Ceramic\nKd .8 .9 1\nNs 98\nTr .3\n") ||
        !Write(obj, prefix + "usemtl Metallic paint\n" + face))
        return EXIT_FAILURE;
    int failures = 0;
    auto check = [&](bool pass, const char* message) {
        if (!pass) {
            std::cerr << "FAIL: " << message << '\n';
            ++failures;
        }
    };
    black::MeshData mesh;
    std::string error;
    auto result = black::ImportObjMesh(obj.wstring(), mesh, error);
    if (!result) std::cerr << "OBJ/MTL: " << error << '\n';
    check(result && mesh.indices.size() == 3 && result.materialSlots.size() == 1 &&
          mesh.material && mesh.material == result.materialSlots[0].asset &&
          result.materialSlots[0].name == "Metallic paint",
          "material slot resolves and binds on the single-material mesh");
    if (mesh.material) {
        const auto& material = *mesh.material;
        check(material.baseColorFactor == std::array<float, 4>{.25f, .5f, .75f, .9f} &&
              material.emissiveFactor == std::array<float, 3>{0.f, .1f, .2f} &&
              material.metallicFactor == .8f && material.roughnessFactor == .32f &&
              material.alphaMode == black::horizon::AlphaModeV1::Blend,
              "Kd, Ke, Pm, Pr and dissolve are mapped; explicit d wins over Tr");
        check(material.baseColor.width == 1 && material.baseColor.height == 1 &&
              material.baseColor.encoding == black::horizon::ColorEncodingV1::SRGB &&
              material.baseColor.rgba == std::vector<std::uint8_t>{17, 34, 51, 255} &&
              material.wrapU == black::horizon::TextureAddressV1::Clamp &&
              material.wrapV == black::horizon::TextureAddressV1::Clamp,
              "relative PNG decodes with sRGB tagging and clamp");
    }
    check(!mesh.texcoords0.empty() && mesh.texcoords0[0][1] == 1.f,
          "textured OBJ converts V to the engine image origin");

    if (!Write(obj, prefix + "usemtl Ceramic\n" + face + "usemtl Metallic paint\n" + face))
        return EXIT_FAILURE;
    result = black::ImportObjMesh(obj.wstring(), mesh, error);
    check(result && !mesh.material && result.materialSlots.size() == 2 &&
          result.materialSlots[0].name == "Ceramic" && result.materialSlots[0].asset &&
          result.materialSlots[1].name == "Metallic paint" &&
          mesh.triangleMaterialIds == std::vector<std::uint32_t>{0, 1},
          "multiple materials preserve stable first-use slot indexing");
    if (result && result.materialSlots.size() == 2 && result.materialSlots[0].asset)
        check(std::abs(result.materialSlots[0].asset->roughnessFactor - std::sqrt(.02f)) < .0001f &&
              std::abs(result.materialSlots[0].asset->baseColorFactor[3] - .7f) < .0001f,
              "Ns approximates roughness and Tr supplies opacity");

    if (!Write(obj, std::string(shape) + "usemtl Legacy\n" + face)) return EXIT_FAILURE;
    result = black::ImportObjMesh(obj.wstring(), mesh, error);
    check(result && result.materialSlots.size() == 1 && !result.materialSlots[0].asset &&
          !mesh.texcoords0.empty() && mesh.texcoords0[0][1] == 0.f,
          "legacy OBJ without MTL keeps UV and label behavior");
    const auto previous = mesh.indices;
    auto rejects = [&](std::string_view text, black::ObjImportError expected, const char* what) {
        if (!Write(obj, text)) {
            check(false, "write rejected fixture");
            return;
        }
        const auto reject = black::ImportObjMesh(obj.wstring(), mesh, error);
        check(!reject && reject.error == expected && reject.materialSlots.empty() &&
              mesh.indices == previous && !error.empty(), what);
    };
    rejects("mtllib missing.mtl\n", black::ObjImportError::invalidDependency,
            "missing MTL rejected transactionally");
    rejects("mtllib ../outer.mtl\n", black::ObjImportError::invalidDependency,
            "out-of-root MTL rejected transactionally");
    rejects("mtllib C:/outer.mtl\n", black::ObjImportError::invalidDependency,
            "absolute drive path rejected transactionally");
    rejects(prefix + "usemtl Unknown\n" + face, black::ObjImportError::invalidDependency,
            "unknown name rejected when a material library is declared");
    if (!Write(mtlPath, "newmtl Unsafe\nmap_Kd ../../external.png\n"))
        return EXIT_FAILURE;
    rejects(prefix + "usemtl Unsafe\n" + face, black::ObjImportError::unsupportedMaterial,
            "out-of-root map_Kd rejected transactionally");
    if (!Write(mtlPath, "newmtl Options\nmap_Kd -s 2 2 2 diffuse.png\n"))
        return EXIT_FAILURE;
    rejects(prefix + "usemtl Options\n" + face, black::ObjImportError::unsupportedMaterial,
            "unsupported map transform rejected rather than ignored");
    if (!Write(mtlPath, "newmtl Duplicate\nnewmtl Duplicate\n"))
        return EXIT_FAILURE;
    rejects(prefix + "usemtl Duplicate\n" + face, black::ObjImportError::unsupportedMaterial,
            "ambiguous duplicate material definitions rejected transactionally");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
