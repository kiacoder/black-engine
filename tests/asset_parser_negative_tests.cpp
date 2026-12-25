#include "fbx_import.h"
#include "gltf_import.h"
#include "jpeg_image.h"
#include "mesh_obj_import.h"
#include "png_image.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
namespace fs = std::filesystem;

// Deliberately small, fixed, ordinary invalid-format cases. This is a
// transactional API regression test, not a fuzzing or exploit test harness.
struct TemporaryFixtureDirectory {
    fs::path path;
    TemporaryFixtureDirectory() {
        const auto seed = std::chrono::steady_clock::now().time_since_epoch().count();
        const auto root = fs::temp_directory_path();
        for (int i = 0; i != 16; ++i) {
            const auto candidate = root / ("black-parser-regression-" +
                std::to_string(seed) + "-" + std::to_string(i));
            if (fs::create_directory(candidate)) {
                path = candidate;
                return;
            }
        }
        throw std::runtime_error("could not create fixture directory");
    }
    TemporaryFixtureDirectory(const TemporaryFixtureDirectory&) = delete;
    TemporaryFixtureDirectory& operator=(const TemporaryFixtureDirectory&) = delete;
    ~TemporaryFixtureDirectory() {
        std::error_code error;
        if (!path.empty()) fs::remove_all(path, error);
    }
    fs::path write(std::string_view name, std::string_view bytes) const {
        const auto file = path / std::string(name);
        std::ofstream out(file, std::ios::binary);
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        out.close();
        if (!out) throw std::runtime_error("could not write fixture");
        return file;
    }
};

black::MeshData SeedMesh() {
    black::MeshData mesh;
    mesh.vertices = {{{1.0f, 2.0f, 3.0f}, {0.25f, 0.5f, 0.75f}}};
    mesh.indices = {0, 0, 0};
    mesh.pbrMetallic = 0.25f;
    mesh.pbrRoughness = 0.5f;
    return mesh;
}

bool SameSeedMesh(const black::MeshData& mesh) {
    return mesh.vertices.size() == 1 && mesh.indices == std::vector<std::uint32_t>{0, 0, 0}
        && mesh.vertices[0].position[0] == 1.0f
        && mesh.vertices[0].position[1] == 2.0f
        && mesh.vertices[0].position[2] == 3.0f
        && mesh.vertices[0].color[0] == 0.25f
        && mesh.vertices[0].color[1] == 0.5f
        && mesh.vertices[0].color[2] == 0.75f
        && mesh.pbrMetallic == 0.25f && mesh.pbrRoughness == 0.5f
        && !mesh.material && mesh.normals.empty() && mesh.tangents.empty()
        && mesh.texcoords0.empty() && mesh.jointIndices.empty()
        && mesh.jointWeights.empty() && mesh.triangleMaterialIds.empty()
        && mesh.jointIndices1.empty() && mesh.jointWeights1.empty()
        && !mesh.jointInverseTransposeNormals && !mesh.dualQuaternionSkinning;
}

template <typename Import>
bool RejectMesh(const fs::path& file, Import importer) {
    auto output = SeedMesh();
    std::string error;
    if (importer(file.wstring(), output, error) ||
        error.empty() || !SameSeedMesh(output)) {
        std::cerr << "Expected rejection, nonempty diagnostic, and unchanged mesh: "
                  << file.filename().string() << '\n';
        return false;
    }
    return true;
}

template <typename Decode>
bool RejectImage(std::string_view name, std::span<const std::uint8_t> bytes, Decode decode) {
    black::DecodedImageRgba8V1 output{1, 1, {17, 18, 19, 255}};
    std::string error;
    if (decode(bytes, output, error) || error.empty() ||
        output.width != 1 || output.height != 1 ||
        output.rgba != std::vector<std::uint8_t>{17, 18, 19, 255}) {
        std::cerr << "Expected rejection, diagnostic, and unchanged image: " << name << '\n';
        return false;
    }
    return true;
}
}

int main() {
    try {
        constexpr std::array<std::uint8_t, 4> nonImage{'n', 'o', 'p', 'e'};
        constexpr std::array<std::uint8_t, 8> pngSignature{137, 80, 78, 71, 13, 10, 26, 10};
        constexpr std::array<std::uint8_t, 2> jpegSignature{255, 216};
        if (!RejectImage("PNG wrong signature", nonImage, black::DecodePngRgba8V1)
            || !RejectImage("PNG incomplete file", pngSignature, black::DecodePngRgba8V1)
            || !RejectImage("JPEG wrong signature", nonImage, black::DecodeJpegRgba8V1)
            || !RejectImage("JPEG incomplete file", jpegSignature, black::DecodeJpegRgba8V1)
            || !RejectImage("asset image unknown format", nonImage, black::DecodeAssetImageRgba8V1))
            return 1;

        const TemporaryFixtureDirectory fixtures;
        const auto gltf = fixtures.write("incomplete.gltf", R"({"asset":)");
        const auto glb = fixtures.write("incomplete.glb", "glTF");
        const auto fbx = fixtures.write("not-fbx.fbx", "not an FBX document\n");
        const auto emptyFbx = fixtures.write("empty.fbx", "");
        const auto obj = fixtures.write("invalid-vertex.obj", "v 0 not-a-number 0\n");
        const auto emptyObj = fixtures.write("empty.obj", "");
        if (!RejectMesh(gltf, black::ImportGltfMeshV1)
            || !RejectMesh(glb, black::ImportGlbMeshV1)
            || !RejectMesh(fbx, black::ImportFbxMesh)
            || !RejectMesh(emptyFbx, black::ImportFbxMesh)
            || !RejectMesh(obj, black::ImportObjMesh)
            || !RejectMesh(emptyObj, black::ImportObjMesh))
            return 1;
    } catch (const std::exception& error) {
        std::cerr << "Parser regression fixture setup: " << error.what() << '\n';
        return 1;
    }
    std::cout << "11 fixed invalid-format regressions: rejection and output preservation PASS\n";
    return 0;
}
