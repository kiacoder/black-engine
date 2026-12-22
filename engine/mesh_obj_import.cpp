#include "mesh_obj_import.h"
#include "png_image.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <locale>
#include <map>
#include <new>
#include <sstream>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace black {
namespace {

struct ObjFaceRef {
    int position = 0;
    int texcoord = 0;
    int normal = 0;
    bool hasTexcoord = false;
    bool hasNormal = false;
};

std::string_view Trim(std::string_view text) noexcept {
    while (!text.empty() &&
           (text.front() == ' ' || text.front() == '\t' ||
            text.front() == '\r' || text.front() == '\n'))
        text.remove_prefix(1);
    while (!text.empty() &&
           (text.back() == ' ' || text.back() == '\t' ||
            text.back() == '\r' || text.back() == '\n'))
        text.remove_suffix(1);
    return text;
}

bool ParseInt(std::string_view text, int& value) noexcept {
    if (text.empty()) return false;
    const char* first = text.data();
    const char* last = first + text.size();
    const auto parsed = std::from_chars(first, last, value);
    return parsed.ec == std::errc{} && parsed.ptr == last && value != 0;
}

bool ParseFaceRef(std::string_view token, ObjFaceRef& output) noexcept {
    output = {};
    const auto firstSlash = token.find('/');
    if (firstSlash == std::string_view::npos)
        return ParseInt(token, output.position);

    if (!ParseInt(token.substr(0, firstSlash), output.position))
        return false;

    const auto secondSlash = token.find('/', firstSlash + 1);
    if (secondSlash == std::string_view::npos) {
        const auto texcoord = token.substr(firstSlash + 1);
        if (texcoord.empty() || !ParseInt(texcoord, output.texcoord))
            return false;
        output.hasTexcoord = true;
        return true;
    }

    const auto texcoord =
        token.substr(firstSlash + 1, secondSlash - firstSlash - 1);
    const auto normal = token.substr(secondSlash + 1);
    if (!texcoord.empty()) {
        if (!ParseInt(texcoord, output.texcoord)) return false;
        output.hasTexcoord = true;
    }
    if (!normal.empty()) {
        if (!ParseInt(normal, output.normal)) return false;
        output.hasNormal = true;
    }
    return secondSlash + 1 < token.size() || output.hasTexcoord;
}

bool ResolveIndex(int raw, std::size_t count, std::uint32_t& output) noexcept {
    if (raw == 0 || count == 0u ||
        count > static_cast<std::size_t>(
            (std::numeric_limits<std::int64_t>::max)()))
        return false;
    const std::int64_t resolved =
        raw > 0
            ? static_cast<std::int64_t>(raw) - 1
            : static_cast<std::int64_t>(count) +
                  static_cast<std::int64_t>(raw);
    if (resolved < 0 ||
        resolved >= static_cast<std::int64_t>(count) ||
        resolved > static_cast<std::int64_t>(
            (std::numeric_limits<std::uint32_t>::max)()))
        return false;
    output = static_cast<std::uint32_t>(resolved);
    return true;
}

bool Finite3(const std::array<float, 3>& value) noexcept {
    return std::isfinite(value[0]) &&
           std::isfinite(value[1]) &&
           std::isfinite(value[2]);
}

bool Finite2(const MeshTexcoord& value) noexcept {
    return std::isfinite(value[0]) && std::isfinite(value[1]);
}

constexpr std::size_t kMaxObjBytes = 64u * 1024u * 1024u;
constexpr std::size_t kMaxMtlBytes = 2u * 1024u * 1024u;
constexpr std::size_t kMaxTextureBytes = 32u * 1024u * 1024u;
constexpr std::size_t kMaxDecodedTextureBytes = 128u * 1024u * 1024u;
constexpr std::size_t kMaxLineBytes = 256u * 1024u;
constexpr std::size_t kMaxGeometryEntries = 2'000'000u;
constexpr std::size_t kMaxMaterialLibraries = 32u;
constexpr std::size_t kMaxMaterialSlots = 4096u;
constexpr std::size_t kMaxFaceCorners = 4096u;

template<class Buffer>
bool ReadBounded(const std::filesystem::path& path, std::size_t limit, Buffer& data) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) return false;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec || size > limit) return false;
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;
    data.resize(static_cast<std::size_t>(size));
    if (!input.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(size)))
        return false;
    return input.peek() == std::char_traits<char>::eof() && input.eof() && !input.bad();
}

std::string_view WithoutComment(std::string_view line) noexcept {
    return Trim(line.substr(0u, line.find('#')));
}

bool IsPortableComponent(const std::filesystem::path& part) {
    // Refuse Windows device names and aliases as well as native absolute/ADS
    // syntax; these names are not portable file dependencies.
    auto name = part.u8string();
    if (name.empty() || name == u8".." || name.back() == u8' ' ||
        (name.back() == u8'.' && name != u8".")) return false;
    auto stem = name.substr(0u, name.find(u8'.'));
    for (auto& ch : stem)
        if (ch >= u8'a' && ch <= u8'z')
            ch = static_cast<char8_t>(ch - u8'a' + u8'A');
    if (stem == u8"CON" || stem == u8"PRN" || stem == u8"AUX" || stem == u8"NUL" ||
        stem == u8"CONIN$" || stem == u8"CONOUT$") return false;
    if (stem.starts_with(u8"COM") || stem.starts_with(u8"LPT")) {
        const auto suffix = stem.substr(3);
        if ((suffix.size() == 1 && suffix[0] >= u8'0' && suffix[0] <= u8'9') ||
            suffix == u8"\u00b9" || suffix == u8"\u00b2" || suffix == u8"\u00b3") return false;
    }
    return true;
}

bool ResolveDependency(const std::filesystem::path& root,
                       const std::filesystem::path& from,
                       std::string_view reference, std::filesystem::path& path) {
    if (reference.empty() || reference.size() > 4096u) return false;
    std::string portable(reference);
    for (char& ch : portable) {
        const auto byte = static_cast<unsigned char>(ch);
        if (byte < 32u || byte == 127u || ch == ':' || ch == '?' || ch == '*' ||
            ch == '"' || ch == '<' || ch == '>' || ch == '|') return false;
        if (ch == '\\') ch = '/';
    }
    const std::u8string utf8(portable.begin(), portable.end());
    const std::filesystem::path relative(utf8);
    if (relative.has_root_path()) return false;
    for (const auto& part : relative) if (!IsPortableComponent(part)) return false;

    std::error_code ec;
    path = std::filesystem::canonical(from / relative, ec);
    if (ec || !std::filesystem::is_regular_file(path, ec) || ec) return false;
    auto within = path.begin();
    for (const auto& component : root) {
        if (within == path.end() || *within != component) return false;
        ++within;
    }
    return within != path.end();
}

struct MtlDefinition {
    horizon::MaterialAssetV1 asset;
    std::filesystem::path baseDir;
    std::string diffuseTexture;
    bool hasDissolve = false;
    bool hasRoughness = false;
    std::size_t textureLine = 0;
};
using MaterialDefinitions = std::map<std::string, MtlDefinition>;

bool ParseMtl(const std::filesystem::path& path, MaterialDefinitions& definitions,
              std::string& error) {
    std::string bytes;
    if (!ReadBounded(path, kMaxMtlBytes, bytes)) {
        error = "MTL is unreadable or larger than 2 MiB";
        return false;
    }
    if (bytes.starts_with("\xEF\xBB\xBF")) bytes.erase(0, 3);
    std::istringstream input(std::move(bytes));
    MtlDefinition* current = nullptr;
    std::size_t lineNumber = 0;
    std::string line;
    while (std::getline(input, line)) {
        ++lineNumber;
        const auto fail = [&](const char* reason) {
            error = "MTL line " + std::to_string(lineNumber) + ": " + reason;
            return false;
        };
        if (line.size() > kMaxLineBytes || line.find('\0') != std::string::npos)
            return fail("invalid or oversized line");
        std::istringstream fields{std::string(WithoutComment(line))};
        fields.imbue(std::locale::classic());
        std::string key;
        if (!(fields >> key)) continue;
        if (key == "newmtl") {
            std::string tail;
            std::getline(fields, tail);
            const auto name = Trim(tail);
            if (name.empty() || name.size() > 4096u ||
                definitions.size() >= kMaxMaterialSlots)
                return fail("invalid material name or too many definitions");
            auto [entry, inserted] = definitions.try_emplace(std::string(name));
            if (!inserted) return fail("duplicate material name");
            current = &entry->second;
            current->baseDir = path.parent_path();
            current->asset.roughnessFactor = 0.78f;
            continue;
        }
        const bool scalar = key == "Ns" || key == "Pr" || key == "Pm" ||
                            key == "d" || key == "Tr";
        if (!scalar && key != "Kd" && key != "Ke" && key != "map_Kd") continue;
        if (!current) return fail("property before newmtl");
        if (key == "map_Kd") {
            std::string tail;
            std::getline(fields, tail);
            std::string_view filename = Trim(tail);
            if (filename.starts_with("-clamp ") || filename.starts_with("-clamp\t")) {
                filename = Trim(filename.substr(6u));
                const auto split = filename.find_first_of(" \t");
                const auto clamp = filename.substr(0u, split);
                if (split == std::string_view::npos || (clamp != "on" && clamp != "off"))
                    return fail("expected -clamp on/off followed by a filename");
                current->asset.wrapU = current->asset.wrapV =
                    clamp == "on" ? horizon::TextureAddressV1::Clamp :
                                    horizon::TextureAddressV1::Repeat;
                filename = Trim(filename.substr(split));
            }
            if (filename.empty() || filename.front() == '-' || filename.size() > 4096u)
                return fail("expected map_Kd filename; only -clamp is supported");
            current->diffuseTexture = filename;
            current->textureLine = lineNumber;
            continue;
        }
        auto validUnit = [](float val) { return std::isfinite(val) && val >= 0.f && val <= 1.f; };
        std::string extra;
        if (scalar) {
            float val = 0.f;
            if (!(fields >> val) || (fields >> extra) || !std::isfinite(val))
                return fail("expected a finite scalar");
            if (key == "Ns") {
                if (val < 0.f || val > 1000.f) return fail("Ns outside [0,1000]");
                if (!current->hasRoughness)
                    current->asset.roughnessFactor = std::sqrt(2.f / (val + 2.f));
            } else {
                if (!validUnit(val)) return fail("scalar outside [0,1]");
                if (key == "Pr") {
                    current->hasRoughness = true;
                    current->asset.roughnessFactor = val;
                } else if (key == "Pm") {
                    current->asset.metallicFactor = val;
                } else if (key == "d") {
                    current->hasDissolve = true;
                    current->asset.baseColorFactor[3] = val;
                } else if (!current->hasDissolve) {
                    current->asset.baseColorFactor[3] = 1.f - val;
                }
            }
        } else {
            std::array<float, 3> color{};
            if (!(fields >> color[0] >> color[1] >> color[2]) || (fields >> extra) ||
                !std::all_of(color.begin(), color.end(), validUnit))
                return fail("expected an RGB triple in [0,1]");
            if (key == "Ke") current->asset.emissiveFactor = color;
            else std::copy(color.begin(), color.end(), current->asset.baseColorFactor.begin());
        }
    }
    return true;
}

bool LoadDiffuse(const std::filesystem::path& root, MtlDefinition& definition,
                 std::size_t& decodedBudget, std::string& error) {
    std::filesystem::path path;
    std::vector<std::uint8_t> bytes;
    if (!ResolveDependency(root, definition.baseDir, definition.diffuseTexture, path) ||
        !ReadBounded(path, kMaxTextureBytes, bytes)) {
        error = "map_Kd dependency is missing, outside the asset root, or exceeds 32 MiB";
        return false;
    }
    DecodedImageRgba8V1 decoded;
    if (!DecodePngRgba8V1(bytes, decoded, error)) {
        error = "map_Kd requires a supported PNG: " + error;
        return false;
    }
    if (decoded.rgba.size() > decodedBudget) {
        error = "combined decoded map_Kd textures exceed 128 MiB";
        return false;
    }
    decodedBudget -= decoded.rgba.size();
    definition.asset.baseColor = {
        decoded.width, decoded.height, horizon::ColorEncodingV1::SRGB, std::move(decoded.rgba)};
    return true;
}

} // namespace

ObjImportResult ImportObjMesh(
    const std::wstring& path,
    MeshData& output,
    std::string& error) {
    ObjImportResult result;
    const std::filesystem::path sourcePath(path);

    MeshData candidate;
    std::vector<std::array<float, 3>> positions;
    std::vector<MeshNormal> sourceNormals;
    std::vector<MeshTexcoord> sourceTexcoords;
    std::vector<MeshNormal> vertexNormals;
    std::vector<MeshTexcoord> vertexTexcoords;
    std::vector<std::uint8_t> vertexHasNormal;
    std::vector<std::uint8_t> vertexHasTexcoord;
    std::map<
        std::tuple<std::uint32_t, std::int64_t, std::int64_t>,
        std::uint32_t> vertexMap;
    std::map<std::string, std::uint32_t> materials;
    MaterialDefinitions definitions;
    std::filesystem::path root;
    std::size_t libraryCount = 0;
    std::string currentMaterial; // Empty is reserved for faces before usemtl.
    bool sawNormal = false;
    bool missingNormal = false;
    bool sawTexcoord = false;
    bool missingTexcoord = false;

    std::string line;
    std::uint32_t lineNumber = 0u;
    try {
        std::string bytes;
        if (!ReadBounded(sourcePath, kMaxObjBytes, bytes)) {
            result.error = ObjImportError::ioFailed;
            error = "ImportObjMesh: cannot read OBJ or file exceeds 64 MiB";
            return result;
        }
        if (bytes.starts_with("\xEF\xBB\xBF")) bytes.erase(0, 3);
        std::istringstream input(std::move(bytes));
        while (std::getline(input, line)) {
            ++lineNumber;
            if (line.size() > kMaxLineBytes || line.find('\0') != std::string::npos ||
                positions.size() >= kMaxGeometryEntries ||
                sourceNormals.size() >= kMaxGeometryEntries ||
                sourceTexcoords.size() >= kMaxGeometryEntries) {
                result.error = ObjImportError::malformed;
                result.line = lineNumber;
                error = "ImportObjMesh: invalid line or OBJ input budget exceeded";
                return result;
            }
            const auto trimmed = WithoutComment(line);
            if (trimmed.empty() || trimmed.front() == '#')
                continue;

            std::istringstream stream{std::string(trimmed)};
            stream.imbue(std::locale::classic());
            std::string directive;
            stream >> directive;

            if (directive == "v") {
                std::array<float, 3> position{};
                if (!(stream >> position[0] >> position[1] >> position[2]) ||
                    !Finite3(position)) {
                    result.error = ObjImportError::malformed;
                    result.line = lineNumber;
                    error = "ImportObjMesh: invalid vertex position";
                    return result;
                }
                positions.push_back(position);
                continue;
            }

            if (directive == "vn") {
                MeshNormal normal{};
                if (!(stream >> normal[0] >> normal[1] >> normal[2]) ||
                    !Finite3(normal)) {
                    result.error = ObjImportError::malformed;
                    result.line = lineNumber;
                    error = "ImportObjMesh: invalid normal";
                    return result;
                }
                sourceNormals.push_back(normal);
                continue;
            }

            if (directive == "vt") {
                MeshTexcoord uv{};
                if (!(stream >> uv[0] >> uv[1]) || !Finite2(uv)) {
                    result.error = ObjImportError::malformed;
                    result.line = lineNumber;
                    error = "ImportObjMesh: invalid texture coordinate";
                    return result;
                }
                sourceTexcoords.push_back(uv);
                continue;
            }

            if (directive == "mtllib") {
                std::string name;
                std::getline(stream, name);
                std::error_code ec;
                if (root.empty()) {
                    auto directory = sourcePath.parent_path();
                    if (directory.empty()) directory = ".";
                    root = std::filesystem::canonical(directory, ec);
                }
                std::filesystem::path dependency;
                if (ec || ++libraryCount > kMaxMaterialLibraries ||
                    !ResolveDependency(root, root, Trim(name), dependency)) {
                    result.error = ObjImportError::invalidDependency;
                    result.line = lineNumber;
                    error = "ImportObjMesh: invalid or missing mtllib dependency, or library limit exceeded";
                    return result;
                }
                if (!ParseMtl(dependency, definitions, error)) {
                    result.error = ObjImportError::unsupportedMaterial;
                    result.line = lineNumber;
                    return result;
                }
                continue;
            }

            if (directive == "usemtl") {
                std::string name;
                std::getline(stream, name);
                const auto material = Trim(name);
                if (material.empty() || material.size() > 4096u) {
                    result.error = ObjImportError::malformed;
                    result.line = lineNumber;
                    error = "ImportObjMesh: usemtl requires a material name";
                    return result;
                }
                currentMaterial.assign(material);
                continue;
            }

            if (directive != "f")
                continue;

            std::vector<ObjFaceRef> face;
            std::string token;
            while (stream >> token) {
                ObjFaceRef ref;
                if (face.size() >= kMaxFaceCorners || !ParseFaceRef(token, ref)) {
                    result.error = ObjImportError::malformed;
                    result.line = lineNumber;
                    error = "ImportObjMesh: malformed face vertex";
                    return result;
                }
                face.push_back(ref);
            }
            if (face.size() < 3u ||
                face.size() - 2u > kMaxGeometryEntries - candidate.triangleMaterialIds.size()) {
                result.error = ObjImportError::malformed;
                result.line = lineNumber;
                error = "ImportObjMesh: face has fewer than three vertices or exceeds triangle budget";
                return result;
            }

            auto materialIt = materials.find(currentMaterial);
            if (materialIt == materials.end()) {
                if (materials.size() >= kMaxMaterialSlots) {
                    result.error = ObjImportError::malformed;
                    result.line = lineNumber;
                    error = "ImportObjMesh: too many materials";
                    return result;
                }
                materialIt = materials.emplace(
                    currentMaterial,
                    static_cast<std::uint32_t>(materials.size())).first;
            }

            std::vector<std::uint32_t> faceVertices;
            faceVertices.reserve(face.size());
            for (const auto& ref : face) {
                std::uint32_t positionIndex = 0u;
                std::uint32_t texcoordIndex = 0u;
                std::uint32_t normalIndex = 0u;
                if (!ResolveIndex(
                        ref.position, positions.size(), positionIndex) ||
                    (ref.hasTexcoord &&
                     !ResolveIndex(
                         ref.texcoord, sourceTexcoords.size(),
                         texcoordIndex)) ||
                    (ref.hasNormal &&
                     !ResolveIndex(
                         ref.normal, sourceNormals.size(),
                         normalIndex))) {
                    result.error = ObjImportError::malformed;
                    result.line = lineNumber;
                    error = "ImportObjMesh: face index is out of range";
                    return result;
                }

                sawTexcoord |= ref.hasTexcoord;
                missingTexcoord |= !ref.hasTexcoord;
                sawNormal |= ref.hasNormal;
                missingNormal |= !ref.hasNormal;

                const std::int64_t keyTexcoord =
                    ref.hasTexcoord
                        ? static_cast<std::int64_t>(texcoordIndex)
                        : -1;
                const std::int64_t keyNormal =
                    ref.hasNormal
                        ? static_cast<std::int64_t>(normalIndex)
                        : -1;
                const auto key = std::make_tuple(
                    positionIndex, keyTexcoord, keyNormal);
                auto vertexIt = vertexMap.find(key);
                if (vertexIt == vertexMap.end()) {
                    if (candidate.vertices.size() >= kMaxGeometryEntries) {
                        result.error = ObjImportError::malformed;
                        result.line = lineNumber;
                        error = "ImportObjMesh: too many unique vertices";
                        return result;
                    }
                    MeshVertex vertex{};
                    const auto& position = positions[positionIndex];
                    vertex.position[0] = position[0];
                    vertex.position[1] = position[1];
                    vertex.position[2] = position[2];
                    vertex.color[0] = 1.0f;
                    vertex.color[1] = 1.0f;
                    vertex.color[2] = 1.0f;
                    const auto newIndex =
                        static_cast<std::uint32_t>(
                            candidate.vertices.size());
                    candidate.vertices.push_back(vertex);
                    vertexNormals.push_back(
                        ref.hasNormal
                            ? sourceNormals[normalIndex]
                            : MeshNormal{});
                    vertexTexcoords.push_back(
                        ref.hasTexcoord
                            ? sourceTexcoords[texcoordIndex]
                            : MeshTexcoord{});
                    vertexHasNormal.push_back(
                        ref.hasNormal ? 1u : 0u);
                    vertexHasTexcoord.push_back(
                        ref.hasTexcoord ? 1u : 0u);
                    vertexIt =
                        vertexMap.emplace(key, newIndex).first;
                }
                faceVertices.push_back(vertexIt->second);
            }

            for (std::size_t i = 1u;
                 i + 1u < faceVertices.size(); ++i) {
                candidate.indices.push_back(faceVertices[0]);
                candidate.indices.push_back(faceVertices[i]);
                candidate.indices.push_back(faceVertices[i + 1u]);
                candidate.triangleMaterialIds.push_back(
                    materialIt->second);
            }
        }

        if (positions.empty() || candidate.vertices.empty() ||
            candidate.indices.empty()) {
            result.error = ObjImportError::malformed;
            result.line = lineNumber;
            error = "ImportObjMesh: OBJ contains no indexed triangle geometry";
            return result;
        }
        if ((sawNormal && missingNormal) ||
            (sawTexcoord && missingTexcoord)) {
            result.error = ObjImportError::inconsistentAttributes;
            result.line = lineNumber;
            error =
                "ImportObjMesh: face corners mix present/missing normal or UV streams";
            return result;
        }

        if (sawNormal) {
            candidate.normals = std::move(vertexNormals);
            if (std::find(
                    vertexHasNormal.begin(), vertexHasNormal.end(), 0u) !=
                vertexHasNormal.end()) {
                result.error = ObjImportError::inconsistentAttributes;
                result.line = lineNumber;
                error = "ImportObjMesh: normal stream is incomplete";
                return result;
            }
        }
        if (sawTexcoord) {
            candidate.texcoords0 = std::move(vertexTexcoords);
            if (std::find(
                    vertexHasTexcoord.begin(), vertexHasTexcoord.end(), 0u) !=
                vertexHasTexcoord.end()) {
                result.error = ObjImportError::inconsistentAttributes;
                result.line = lineNumber;
                error = "ImportObjMesh: UV stream is incomplete";
                return result;
            }
        }

        std::vector<ObjMaterialSlotV1> slots(materials.size());
        std::size_t decodedBudget = kMaxDecodedTextureBytes;
        bool textured = false;
        for (const auto& [name, id] : materials) {
            slots[id].name = name;
            const auto definition = definitions.find(name);
            if (definition == definitions.end()) {
                if (libraryCount && !name.empty()) {
                    result.error = ObjImportError::invalidDependency;
                    result.line = lineNumber;
                    error = "ImportObjMesh: usemtl names a material not defined by mtllib: " + name;
                    return result;
                }
                continue;
            }
            auto& mtl = definition->second;
            if (!mtl.diffuseTexture.empty()) {
                if (!sawTexcoord || !LoadDiffuse(root, mtl, decodedBudget, error)) {
                    result.error = ObjImportError::unsupportedMaterial;
                    result.line = lineNumber;
                    if (!sawTexcoord) error = "map_Kd requires a complete UV stream";
                    error = "MTL line " + std::to_string(mtl.textureLine) + ": " + error;
                    return result;
                }
                textured = true;
            }
            // MTL opacity comes from d/Tr, not from map_Kd's alpha channel.
            if (mtl.asset.baseColorFactor[3] < 1.f)
                mtl.asset.alphaMode = horizon::AlphaModeV1::Blend;
            if (!horizon::ValidateMaterialAssetV1(mtl.asset)) {
                result.error = ObjImportError::unsupportedMaterial;
                result.line = lineNumber;
                error = "ImportObjMesh: MTL failed material validation";
                return result;
            }
            slots[id].asset = std::make_shared<const horizon::MaterialAssetV1>(
                std::move(mtl.asset));
        }
        if (textured)
            for (auto& uv : candidate.texcoords0) uv[1] = 1.f - uv[1];
        if (slots.size() == 1u && slots[0].asset) {
            candidate.material = slots[0].asset;
            candidate.pbrMetallic = candidate.material->metallicFactor;
            candidate.pbrRoughness = std::max(0.045f, candidate.material->roughnessFactor);
        }

        if (!ValidateMeshAttributeStreams(candidate)) {
            result.error = ObjImportError::inconsistentAttributes;
            result.line = lineNumber;
            error = "ImportObjMesh: imported attribute streams failed MeshData validation";
            return result;
        }
        result.materialSlots = std::move(slots);
    } catch (const std::filesystem::filesystem_error&) {
        result.error = ObjImportError::invalidDependency;
        result.line = lineNumber;
        error = "ImportObjMesh: invalid source or dependency path";
        return result;
    } catch (const std::bad_alloc&) {
        result.error = ObjImportError::allocationFailed;
        result.line = lineNumber;
        error = "ImportObjMesh: allocation failed";
        return result;
    }

    output = std::move(candidate);
    error.clear();
    return result;
}

const char* ObjImportErrorMessage(ObjImportError error) noexcept {
    switch (error) {
    case ObjImportError::none: return "none";
    case ObjImportError::ioFailed: return "I/O failure";
    case ObjImportError::malformed: return "malformed OBJ";
    case ObjImportError::inconsistentAttributes:
        return "inconsistent OBJ attribute streams";
    case ObjImportError::allocationFailed: return "allocation failure";
    case ObjImportError::invalidDependency: return "invalid OBJ dependency";
    case ObjImportError::unsupportedMaterial: return "invalid or unsupported MTL";
    }
    return "unknown OBJ import error";
}

} // namespace black
