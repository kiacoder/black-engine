#pragma once

#include <array>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <cmath>

namespace black {
namespace horizon_assets {
namespace fs = std::filesystem;
inline constexpr const char* kScene = "scenes/v63_operations_repaired/scene.txt";
inline constexpr const char* kRemaster = "scenes/blender_remaster_v1/scene.txt";
inline constexpr std::uintmax_t kMaxGlb = 64ull * 1024 * 1024;

inline bool Inside(const fs::path& root, const fs::path& file) {
    auto a = root.begin(), b = file.begin();
    for (; a != root.end(); ++a, ++b)
        if (b == file.end() || *a != *b) return false;
    return b != file.end();
}

inline bool AssetName(std::string_view name) {
    if (name.size() > 240 || !name.ends_with(".glb")) return false;
    name.remove_suffix(4);
    if (name.find('/') == std::string_view::npos) return false;
    bool segment = false;
    for (char c : name) {
        if (c == '/') { if (!segment) return false; segment = false; continue; }
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '_' || c == '-')) return false;
        segment = true;
    }
    return segment;
}

inline bool ResolveFile(const fs::path& root, const fs::path& relative,
                        std::uintmax_t limit, fs::path& output) {
    std::error_code ec;
    if (relative.empty() || relative.has_root_path()) return false;
    for (const auto& part : relative) if (part == "." || part == "..") return false;
    auto path = fs::canonical(root / relative, ec);
    if (ec || !Inside(root, path) || !fs::is_regular_file(path, ec) || ec) return false;
    const auto size = fs::file_size(path, ec);
    if (ec || size == 0 || size > limit) return false;
    output = std::move(path);
    return true;
}

inline bool ResolveWorld(const fs::path& bundle, fs::path& world) {
    if(bundle.empty()||!bundle.is_absolute())return false;
    std::error_code ec;
    const auto root = fs::canonical(bundle, ec);
    if (ec) return false;
    world = fs::canonical(root / "artifacts/project-horizon", ec);
    return !ec && Inside(root, world) && fs::is_directory(world, ec) && !ec;
}

// Manifest fields: eye(3), target(3), FOV degrees, near plane,
// sun azimuth/elevation degrees and illuminance. Azimuth may wrap.
inline bool ValidSceneHeader(const std::array<float,11>& values) noexcept {
    for (float v : values) if (!std::isfinite(v)) return false;
    return values[6]>0.f && values[6]<180.f && values[7]>0.f &&
           values[9]>=-90.f && values[9]<=90.f && values[10]>=0.f;
}

// CPU-only filesystem and manifest closure preflight. It deliberately does not
// import meshes, create renderers or allocate a graphics device; the package
// verifier separately checks every GLB's embedded resource table and hash.
inline bool Verify(const fs::path& bundle, bool remaster = false) {
    std::error_code ec;
    const auto root = fs::canonical(bundle, ec);
    fs::path world, manifest, sky, atlas;
    if (ec || !ResolveWorld(root, world) ||
        !ResolveFile(world, remaster ? kRemaster : kScene, 65536, manifest) ||
        !ResolveFile(root, "assets/horizon/project-horizon-cumulus.sky", 4096, sky) ||
        !ResolveFile(root, "assets/horizon/project-horizon-cumulus.png", 64ull*1024*1024, atlas)) return false;
    std::ifstream in(manifest);
    std::string magic, weather, name;
    unsigned count=0;
    if (!(in >> magic >> count) || magic != "HORIZON_SCENE_V3" || count != 151) return false;
    std::array<float,11> header{};
    for (float& value : header) if (!(in >> value)) return false;
    if (!ValidSceneHeader(header)) return false;
    if (!(in >> weather) || weather != "clear") return false;
    for (unsigned i=0; i<count; ++i) {
        float x,y,z,scale,normal; unsigned flag;
        if (!(in >> name >> x >> y >> z >> scale >> normal >> flag) ||
            !AssetName(name) || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) ||
            !std::isfinite(scale) || !std::isfinite(normal) ||
            scale < .01f || scale > 100 || normal < 0 || normal > 2 || flag > 1) return false;
        fs::path asset;
        if (!ResolveFile(world, fs::path(name), kMaxGlb, asset)) return false;
        std::ifstream binary(asset, std::ios::binary);
        unsigned char h[12]{};
        if (!binary.read(reinterpret_cast<char*>(h), sizeof(h)) ||
            h[0]!='g'||h[1]!='l'||h[2]!='T'||h[3]!='F' ||
            h[4]!=2||h[5]||h[6]||h[7]) return false;
        const std::uintmax_t length = std::uintmax_t(h[8]) | (std::uintmax_t(h[9])<<8) |
            (std::uintmax_t(h[10])<<16) | (std::uintmax_t(h[11])<<24);
        if (length != fs::file_size(asset, ec) || ec) return false;
    }
    unsigned lights=0;
    if (!(in >> lights) || lights > 64) return false;
    for (unsigned i=0; i<lights; ++i)
        for (unsigned j=0; j<8; ++j) { float value; if (!(in >> value) || !std::isfinite(value)) return false; }
    if (in >> name) return false;
    std::ifstream image(atlas, std::ios::binary);
    unsigned char png[8]{};
    constexpr unsigned char sig[]{137,80,78,71,13,10,26,10};
    if (!image.read(reinterpret_cast<char*>(png), sizeof(png))) return false;
    for (unsigned i=0; i<8; ++i) if (png[i]!=sig[i]) return false;
    return true;
}
} // namespace horizon_assets
} // namespace black
