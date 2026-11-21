#include "mesh_obj_import.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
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

} // namespace

ObjImportResult ImportObjMesh(
    const std::wstring& path,
    MeshData& output,
    std::string& error) {
    ObjImportResult result;
    std::ifstream input{std::filesystem::path(path)};
    if (!input) {
        result.error = ObjImportError::ioFailed;
        error = "ImportObjMesh: cannot open OBJ file";
        return result;
    }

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
    std::string currentMaterial = "__default__";
    bool sawNormal = false;
    bool missingNormal = false;
    bool sawTexcoord = false;
    bool missingTexcoord = false;

    std::string line;
    std::uint32_t lineNumber = 0u;
    try {
        while (std::getline(input, line)) {
            ++lineNumber;
            const auto trimmed = Trim(line);
            if (trimmed.empty() || trimmed.front() == '#')
                continue;

            std::istringstream stream{std::string(trimmed)};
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

            if (directive == "usemtl") {
                std::string name;
                std::getline(stream, name);
                const auto material = Trim(name);
                if (material.empty()) {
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
                if (!ParseFaceRef(token, ref)) {
                    result.error = ObjImportError::malformed;
                    result.line = lineNumber;
                    error = "ImportObjMesh: malformed face vertex";
                    return result;
                }
                face.push_back(ref);
            }
            if (face.size() < 3u) {
                result.error = ObjImportError::malformed;
                result.line = lineNumber;
                error = "ImportObjMesh: face has fewer than three vertices";
                return result;
            }

            auto materialIt = materials.find(currentMaterial);
            if (materialIt == materials.end()) {
                if (materials.size() >=
                    static_cast<std::size_t>(
                        (std::numeric_limits<std::uint32_t>::max)())) {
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
                    if (candidate.vertices.size() >=
                        static_cast<std::size_t>(
                            (std::numeric_limits<std::uint32_t>::max)())) {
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

        if (!ValidateMeshAttributeStreams(candidate)) {
            result.error = ObjImportError::inconsistentAttributes;
            result.line = lineNumber;
            error = "ImportObjMesh: imported attribute streams failed MeshData validation";
            return result;
        }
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
    }
    return "unknown OBJ import error";
}

} // namespace black
