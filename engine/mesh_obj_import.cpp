#include "mesh_obj_import.h"
#include "engine_limits.h"
#include "png_image.h"
#include "jpeg_image.h"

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

bool Escapable(char ch) noexcept {
    return ch==' ' || ch=='\t' || ch=='"' || ch=='#';
}

std::string_view WithoutComment(std::string_view line) noexcept {
    bool quoted = false;
    for (std::size_t i=0; i<line.size(); ++i) {
        const auto ch = line[i];
        if (ch=='\\' && i+1<line.size() && Escapable(line[i+1])) {
            ++i;
        } else if (ch=='"') {
            quoted = !quoted;
        } else if (ch=='#' && !quoted) {
            return Trim(line.substr(0u,i));
        }
    }
    return Trim(line);
}

// An OBJ continuation is a terminal backslash before LF or CRLF. Replace
// the marker and line ending with one space so adjacent fields stay separate.
// A trailing backslash inside a comment is not a continuation.
bool StripObjContinuation(std::string& segment, bool& quoted) noexcept {
    auto end=segment.size();
    if (end && segment[end-1]=='\r') --end;
    if (!end || segment[end-1]!='\\') return false;
    for (std::size_t i=0; i<end-1u; ++i) {
        const auto ch=segment[i];
        if (ch=='\\' && i+1u<end-1u && Escapable(segment[i+1u])) ++i;
        else if (ch=='"') quoted=!quoted;
        else if (ch=='#' && !quoted) return false;
    }
    segment.resize(end);
    segment[end-1u]=' ';
    return true;
}

bool DecodeName(std::string_view input, std::string& decoded) {
    decoded.clear();
    bool quoted = false;
    for (std::size_t i=0; i<input.size(); ++i) {
        const auto ch = input[i];
        if (ch=='\\' && i+1<input.size() && Escapable(input[i+1]))
            decoded.push_back(input[++i]);
        else if (ch=='"')
            quoted = !quoted;
        else
            decoded.push_back(ch);
    }
    return !quoted && !decoded.empty() && decoded.size()<=4096u;
}

bool SplitNames(std::string_view input, std::vector<std::string>& names) {
    std::size_t begin = 0;
    bool quoted = false;
    const auto push = [&](std::size_t end) {
        if (end==begin) return true;
        if (names.size()>=kMaxMaterialLibraries) return false;
        std::string name;
        if (!DecodeName(input.substr(begin,end-begin),name)) return false;
        names.push_back(std::move(name));
        return true;
    };
    for (std::size_t i=0; i<input.size(); ++i) {
        const auto ch = input[i];
        if (ch=='\\' && i+1<input.size() && Escapable(input[i+1])) ++i;
        else if (ch=='"') quoted = !quoted;
        else if ((ch==' ' || ch=='\t') && !quoted) {
            if (!push(i)) return false;
            begin = i+1;
        }
    }
    return !quoted && push(input.size()) && !names.empty();
}

bool IsPortableComponent(const std::filesystem::path& part) {
    // Refuse Windows device names and aliases as well as native absolute/ADS
    // syntax; these names are not portable file dependencies.
    auto name = part.u8string();
    if (name == u8".." || name == u8".") return true;
    if (name.empty() || name.back() == u8' ' || name.back() == u8'.') return false;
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

    const auto isWithin = [&](const std::filesystem::path& candidate) {
        auto within = candidate.begin();
        for (const auto& component : root) {
            if (within == candidate.end() || *within != component) return false;
            ++within;
        }
        return within != candidate.end();
    };
    const auto authored = (from/relative).lexically_normal();
    if (!isWithin(authored)) return false;
    std::error_code ec;
    // Canonicalize the original spelling, not just its lexical normalization:
    // a followed directory symlink and its parent can resolve differently.
    path = std::filesystem::canonical(from/relative, ec);
    return !ec && isWithin(path) && std::filesystem::is_regular_file(path,ec) && !ec;
}

struct MtlUvTransform {
    std::array<float,2> scale{1.f,1.f},offset{0.f,0.f};
    bool operator==(const MtlUvTransform&) const = default;
};

struct MtlTexture {
    std::string filename;
    horizon::TextureAddressV1 wrap = horizon::TextureAddressV1::Repeat;
    std::size_t line = 0;
    char channel = 'r';
    float scalarBase = 0.f, scalarGain = 1.f;
    MtlUvTransform uv;
};

enum class MtlMap : std::size_t { diffuse, emissive, roughness, metallic, opacity, normal, count };


struct MtlDefinition {
    horizon::MaterialAssetV1 asset;
    std::filesystem::path baseDir;
    std::size_t declarationIndex = 0;
    std::array<MtlTexture,static_cast<std::size_t>(MtlMap::count)> maps;
    bool hasDissolve = false;
    bool hasRoughness = false;
    bool hasMetallic = false;
    bool hasEmission = false;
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
            std::string name;
            if (!DecodeName(Trim(tail),name) || definitions.size() >= kMaxMaterialSlots)
                return fail("invalid material name or too many definitions");
            auto [entry, inserted] = definitions.try_emplace(std::move(name));
            if (!inserted) return fail("duplicate material name");
            current = &entry->second;
            current->declarationIndex = definitions.size()-1u;
            current->baseDir = path.parent_path();
            current->asset.roughnessFactor = 0.78f;
            continue;
        }
        const bool scalar = key == "Ns" || key == "Pr" || key == "Pm" ||
                            key == "d" || key == "Tr";
        auto map = MtlMap::count;
        if (key=="map_Kd") map=MtlMap::diffuse;
        if (key=="map_Ke") map=MtlMap::emissive;
        if (key=="map_Pr") map=MtlMap::roughness;
        if (key=="map_Pm") map=MtlMap::metallic;
        if (key=="map_d") map=MtlMap::opacity;
        // Explicit tangent-space RGB normal maps, not scalar height/bump maps.
        if (key=="norm" || key=="map_norm" || key=="normal" || key=="map_normal")
            map=MtlMap::normal;
        if (!scalar && key != "Kd" && key != "Ke" && map==MtlMap::count) {
            if (key.starts_with("map_") || key=="bump" || key=="disp" ||
                key=="decal" || key=="refl") {
                error = "MTL line " + std::to_string(lineNumber) +
                        ": unsupported texture directive " + key;
                return false;
            }
            continue;
        }
        if (!current) return fail("property before newmtl");
        if (map!=MtlMap::count) {
            auto& target = current->maps[static_cast<std::size_t>(map)];
            if (!target.filename.empty()) return fail("duplicate texture statement");
            std::string tail;
            std::getline(fields, tail);
            std::string_view filename = Trim(tail);
            bool clampSeen = false, strengthSeen = false, channelSeen = false, rangeSeen = false;
            bool scaleSeen=false, offsetSeen=false;
            const bool scalarMap = map==MtlMap::opacity || map==MtlMap::roughness || map==MtlMap::metallic;
            if (map==MtlMap::opacity) target.channel='l';
            const auto parseFinite = [](std::string_view token, float& output) {
                if (token.starts_with('+')) token.remove_prefix(1);
                if (token.empty()) return false;
                const auto end=token.data()+token.size();
                const auto parsed=std::from_chars(token.data(),end,output);
                return parsed.ec==std::errc{} && parsed.ptr==end && std::isfinite(output);
            };
            while (!filename.empty() && filename.front()=='-') {
                const auto optionEnd = filename.find_first_of(" \t");
                if (optionEnd==std::string_view::npos)
                    return fail("expected map option argument and filename");
                const auto option=filename.substr(0u,optionEnd);
                filename=Trim(filename.substr(optionEnd));
                const auto valueEnd=filename.find_first_of(" \t");
                if (valueEnd==std::string_view::npos)
                    return fail("expected map option argument and filename");
                auto value=filename.substr(0u,valueEnd);
                filename=Trim(filename.substr(valueEnd));
                if (option=="-clamp") {
                    if (clampSeen || (value!="on" && value!="off"))
                        return fail("expected unique -clamp on/off");
                    clampSeen=true;
                    target.wrap=value=="on" ? horizon::TextureAddressV1::Clamp :
                                              horizon::TextureAddressV1::Repeat;
                } else if (option=="-s" || option=="-o") {
                    auto& seen=option=="-s" ? scaleSeen : offsetSeen;
                    if (seen) return fail("duplicate texture transform");
                    seen=true;
                    const float def=option=="-s" ? 1.f : 0.f;
                    std::array<float,3> values{def,def,def};
                    if (!parseFinite(value,values[0])) return fail("texture transform requires finite values");
                    for (std::size_t component=1;component<values.size();++component) {
                        const auto end=filename.find_first_of(" \t");
                        // Stop at the next option or filename, never consume a nonnumeric token.
                        if (end==std::string_view::npos) break;
                        float next=0.f;
                        if (!parseFinite(filename.substr(0u,end),next)) break;
                        values[component]=next;
                        filename=Trim(filename.substr(end));
                    }
                    if (values[2]!=def)
                        return fail("only -clamp and planar texture transform values are supported; nondefault W unsupported");
                    auto& pair=option=="-s" ? target.uv.scale : target.uv.offset;
                    pair={values[0],values[1]};
                } else if (option=="-imfchan" && scalarMap) {
                    if (channelSeen || value.size()!=1u ||
                        std::string_view("rgbml").find(value.front())==std::string_view::npos)
                        return fail("expected unique -imfchan r/g/b/m/l; depth z is unsupported");
                    channelSeen=true;
                    target.channel=value.front();
                } else if (option=="-mm" && scalarMap) {
                    if (rangeSeen) return fail("duplicate scalar map range");
                    rangeSeen=true;
                    const auto gainEnd=filename.find_first_of(" \t");
                    if (gainEnd==std::string_view::npos ||
                        !parseFinite(value,target.scalarBase) ||
                        !parseFinite(filename.substr(0u,gainEnd),target.scalarGain))
                        return fail("expected -mm finite base and gain followed by filename");
                    filename=Trim(filename.substr(gainEnd));
                } else if (option=="-bm" && map==MtlMap::normal) {
                    if (strengthSeen) return fail("duplicate normal scale");
                    strengthSeen=true;
                    if (value.starts_with('+')) value.remove_prefix(1);
                    float strength=0.f;
                    const auto end=value.data()+value.size();
                    const auto parsed=std::from_chars(value.data(),end,strength);
                    if (value.empty() || parsed.ec!=std::errc{} || parsed.ptr!=end ||
                        !std::isfinite(strength) || strength<0.f || strength>1000.f)
                        return fail("normal -bm scale must be finite in [0,1000]");
                    current->asset.normalScale=strength;
                } else {
                    return fail("expected map filename; only -clamp, planar -s/-o, -bm on RGB normal maps and -imfchan/-mm on scalar maps are supported");
                }
            }
            if (filename.empty() || !DecodeName(filename,target.filename))
                return fail("expected map filename");
            target.line = lineNumber;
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
                    current->hasMetallic = true;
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
            if (key == "Ke") {
                current->hasEmission = true;
                current->asset.emissiveFactor = color;
            } else {
                std::copy(color.begin(), color.end(), current->asset.baseColorFactor.begin());
            }
        }
    }
    return true;
}

bool LoadMtlImage(const std::filesystem::path& root, const std::filesystem::path& dir,
                  const MtlTexture& map, DecodedImageRgba8V1& decoded,
                  std::size_t& decodedBudget, std::string& error) {
    if (map.filename.empty()) return true;
    const auto fail = [&](const std::string& detail) {
        error = "MTL line " + std::to_string(map.line) + ": " + detail;
        return false;
    };
    std::filesystem::path path;
    std::vector<std::uint8_t> bytes;
    if (!ResolveDependency(root,dir,map.filename,path) ||
        !ReadBounded(path,kMaxTextureBytes,bytes))
        return fail("map dependency is missing, outside the asset root, or exceeds 32 MiB");
    if (!DecodeAssetImageRgba8V1(bytes,decoded,error))
        return fail("map requires a supported PNG or JPEG: " + error);
    if (decoded.rgba.size()>decodedBudget)
        return fail("combined decoded MTL textures exceed 128 MiB");
    decodedBudget -= decoded.rgba.size();
    return true;
}

// Map channels are scalar data; no sRGB transform is applied. Luminance uses
// deterministic Rec.709 weights on the decoded channels. The matte selector
// addresses decoded alpha (opaque for RGB-only sources).
std::uint8_t SampleMtlScalar(const MtlTexture& map, const std::uint8_t* rgba) {
    double sample=0.;
    switch (map.channel) {
        case 'g': sample=rgba[1]; break;
        case 'b': sample=rgba[2]; break;
        case 'm': sample=rgba[3]; break;
        case 'l': sample=.2126*rgba[0]+.7152*rgba[1]+.0722*rgba[2]; break;
        default: sample=rgba[0]; break;
    }
    const double result=static_cast<double>(map.scalarBase)+
        static_cast<double>(map.scalarGain)*(sample/255.);
    return static_cast<std::uint8_t>(std::lround(255.*std::clamp(result,0.,1.)));
}

// This native mesh contract has one UV stream. All sampled textures in a
// material must share a planar scale/offset; different materials may differ.
bool ResolveMtlUv(const MtlDefinition& mtl, MtlUvTransform& transform, std::string& error) {
    bool found=false;
    for (const auto& map:mtl.maps) {
        if (map.filename.empty()) continue;
        if (found && !(map.uv==transform)) {
            error="MTL material maps require different UV transforms; engine stores one UV stream";
            return false;
        }
        transform=map.uv;found=true;
    }
    return true;
}

bool BakeMtlUv(MeshData& mesh,const std::vector<MtlUvTransform>& transforms,std::string& error) {
    const auto source=mesh.texcoords0;
    const auto count=mesh.vertices.size();
    constexpr auto unset=std::numeric_limits<std::uint32_t>::max();
    // Equal transforms share domains (including identity/untextured).
    std::map<std::array<float,4>,std::uint32_t> domains;
    std::vector<std::uint32_t> domainIds;
    for (const auto& uv:transforms) {
        const std::array<float,4> key{uv.scale[0],uv.scale[1],uv.offset[0],uv.offset[1]};
        const auto [it,inserted]=domains.try_emplace(key,static_cast<std::uint32_t>(domains.size()));
        (void)inserted;
        domainIds.push_back(it->second);
    }
    std::vector<std::uint32_t> firstDomain(count,unset);
    std::map<std::pair<std::uint32_t,std::uint32_t>,std::uint32_t> seams;
    constexpr double limit=std::numeric_limits<float>::max();
    for (std::size_t corner=0;corner<mesh.indices.size();++corner) {
        const auto original=mesh.indices[corner];
        const auto slot=mesh.triangleMaterialIds[corner/3u];
        const auto domain=domainIds[slot];
        const auto& transform=transforms[slot];
        auto target=original;
        if (firstDomain[original]==unset) firstDomain[original]=domain;
        else if (firstDomain[original]!=domain) {
            const auto key=std::pair{original,domain};
            const auto [it,inserted]=seams.try_emplace(key,static_cast<std::uint32_t>(mesh.vertices.size()));
            target=it->second;
            if (inserted) {
                if (!limits::Within(limits::Kind::ObjGeometryEntries,mesh.vertices.size()+1ull)) {
                    error="MTL UV seam exceeds vertex budget";return false;
                }
                const auto vertex=mesh.vertices[original];
                const auto normal=mesh.normals[original];
                mesh.vertices.push_back(vertex);mesh.normals.push_back(normal);
                mesh.texcoords0.push_back(source[original]);
            }
        }
        const auto& uv=source[original];
        const auto u=double(uv[0])*transform.scale[0]+transform.offset[0];
        // MTL transforms operate in OBJ's authored V-up coordinates, then
        // convert to the engine's image origin (V-down).
        const auto v=1.-(double(uv[1])*transform.scale[1]+transform.offset[1]);
        if (!std::isfinite(u)||!std::isfinite(v)||std::abs(u)>limit||std::abs(v)>limit) {
            error="MTL UV transform exceeds finite float range";return false;
        }
        mesh.texcoords0[target]={static_cast<float>(u),static_cast<float>(v)};
        mesh.indices[corner]=target;
    }
    return true;
}

bool LoadMtlMaps(const std::filesystem::path& root, MtlDefinition& mtl,
                 std::size_t& decodedBudget, std::string& error) {
    std::array<DecodedImageRgba8V1,static_cast<std::size_t>(MtlMap::count)> decoded;
    for (std::size_t i=0; i<decoded.size(); ++i)
        if (!LoadMtlImage(root,mtl.baseDir,mtl.maps[i],decoded[i],decodedBudget,error)) return false;
    const auto idx = [](MtlMap m) { return static_cast<std::size_t>(m); };
    auto& diffuse=decoded[idx(MtlMap::diffuse)];
    auto& opacity=decoded[idx(MtlMap::opacity)];
    auto& emissive=decoded[idx(MtlMap::emissive)];
    auto& roughness=decoded[idx(MtlMap::roughness)];
    auto& metallic=decoded[idx(MtlMap::metallic)];
    auto& normal=decoded[idx(MtlMap::normal)];
    const auto wrap = [&](MtlMap m) { return mtl.maps[idx(m)].wrap; };
    const auto scalar = [&](MtlMap m, const std::uint8_t* rgba) {
        return SampleMtlScalar(mtl.maps[idx(m)],rgba);
    };
    const auto canPack = [&](const DecodedImageRgba8V1& a, const DecodedImageRgba8V1& b,
                             MtlMap am, MtlMap bm) {
        return !a.width || !b.width ||
            (a.width==b.width && a.height==b.height && wrap(am)==wrap(bm));
    };
    if (!canPack(diffuse,opacity,MtlMap::diffuse,MtlMap::opacity) ||
        !canPack(roughness,metallic,MtlMap::roughness,MtlMap::metallic)) {
        error = "MTL maps sharing a packed engine texture must have identical dimensions and wrap";
        return false;
    }

    auto& asset=mtl.asset;
    const bool opacityMapped = opacity.width!=0;
    bool textureHasAlpha = false;
    if (diffuse.width || opacity.width) {
        const bool hasDiffuse = diffuse.width!=0;
        auto& dst = asset.baseColor;
        auto& size = hasDiffuse ? diffuse : opacity;
        dst = {size.width,size.height,horizon::ColorEncodingV1::SRGB,std::move(size.rgba)};
        asset.wrapU=asset.wrapV=wrap(hasDiffuse ? MtlMap::diffuse : MtlMap::opacity);
        for (std::size_t i=0; i<dst.rgba.size(); i+=4) {
            // map_d is an explicit single-channel opacity map. Diffuse RGB is
            // sRGB, while the independent opacity byte remains linear.
            const unsigned diffuseAlpha=hasDiffuse ? dst.rgba[i+3] : 255u;
            const unsigned explicitOpacity=!opacityMapped ? 255u :
                scalar(MtlMap::opacity,hasDiffuse ? opacity.rgba.data()+i : dst.rgba.data()+i);
            const auto alpha=static_cast<std::uint8_t>((diffuseAlpha*explicitOpacity+127u)/255u);
            if (!hasDiffuse) dst.rgba[i]=dst.rgba[i+1]=dst.rgba[i+2]=255;
            dst.rgba[i+3]=alpha;
            textureHasAlpha |= alpha!=255u;
        }
    }
    if (opacityMapped || textureHasAlpha || asset.baseColorFactor[3]<1.f)
        asset.alphaMode=horizon::AlphaModeV1::Blend;
    if (roughness.width || metallic.width) {
        const bool hasRoughness = roughness.width!=0;
        const bool hasMetallic = metallic.width!=0;
        auto& size = hasRoughness ? roughness : metallic;
        auto& dst = asset.metallicRoughness;
        dst = {size.width,size.height,horizon::ColorEncodingV1::Linear,std::move(size.rgba)};
        asset.metallicRoughnessWrapU=asset.metallicRoughnessWrapV=
            wrap(hasRoughness ? MtlMap::roughness : MtlMap::metallic);
        if (hasRoughness && !mtl.hasRoughness) asset.roughnessFactor=1.f;
        if (hasMetallic && !mtl.hasMetallic) asset.metallicFactor=1.f;
        for (std::size_t i=0; i<dst.rgba.size(); i+=4) {
            const auto rough = hasRoughness ? scalar(MtlMap::roughness,dst.rgba.data()+i) : std::uint8_t{255};
            const auto metal = !hasMetallic ? std::uint8_t{255} :
                scalar(MtlMap::metallic,hasRoughness ? metallic.rgba.data()+i : dst.rgba.data()+i);
            dst.rgba[i]=255; dst.rgba[i+1]=rough; dst.rgba[i+2]=metal; dst.rgba[i+3]=255;
        }
    }
    if (emissive.width) {
        asset.emissive={emissive.width,emissive.height,horizon::ColorEncodingV1::SRGB,
                        std::move(emissive.rgba)};
        asset.emissiveWrapU=asset.emissiveWrapV=wrap(MtlMap::emissive);
        if (!mtl.hasEmission) asset.emissiveFactor={1.f,1.f,1.f};
    }
    if (normal.width) {
        asset.normalMap={normal.width,normal.height,horizon::ColorEncodingV1::Linear,
                         std::move(normal.rgba)};
        asset.normalWrapU=asset.normalWrapV=wrap(MtlMap::normal);
    }
    return true;
}

// The mesh renderer consumes a single tangent attribute stream. Generate it
// only when an authored RGB normal map needs it: ordinary OBJ files must retain
// their previous topology and absence of tangents. Use corner-angle weighted
// UV derivatives with explicit splitting of opposite tangent handedness. This
// is a deterministic engine basis, not a byte-identical MikkTSpace bake.
using Vec3d = std::array<double,3>;
Vec3d Sub3(Vec3d a,Vec3d b) noexcept {
    return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};
}
Vec3d Scale3(Vec3d a,double s) noexcept {
    return {a[0]*s,a[1]*s,a[2]*s};
}
double Dot3(Vec3d a,Vec3d b) noexcept {
    return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
}
Vec3d Cross3(Vec3d a,Vec3d b) noexcept {
    return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};
}
double Length3(Vec3d a) noexcept {
    return std::hypot(a[0],a[1],a[2]);
}
bool Unit3(Vec3d& a) noexcept {
    const auto len=Length3(a);
    if (!std::isfinite(len) || len<=0.) return false;
    for (auto& x:a) x/=len;
    return true;
}

bool GenerateNormalMapTangents(MeshData& mesh,
                              const std::vector<ObjMaterialSlotV1>& slots,
                              std::string& error) {
    const auto mapped=[&](std::uint32_t slot) {
        return slot<slots.size() && slots[slot].asset &&
               slots[slot].asset->normalMap.width!=0;
    };
    if (!std::any_of(mesh.triangleMaterialIds.begin(),mesh.triangleMaterialIds.end(),mapped))
        return true;
    const auto originalCount=mesh.vertices.size();
    if (mesh.texcoords0.size()!=originalCount || mesh.normals.size()!=originalCount) {
        error="RGB normal maps require complete UV and normal streams";
        return false;
    }

    constexpr auto unset=std::numeric_limits<std::uint32_t>::max();
    std::vector<std::array<std::uint32_t,2>> domains(originalCount,{unset,unset});
    struct TangentSum { Vec3d value{}; double weight=0.; int sign=0; };
    std::vector<TangentSum> sums(originalCount);
    const auto position=[&](std::uint32_t i) {
        const auto& p=mesh.vertices[i].position;
        return Vec3d{p[0],p[1],p[2]};
    };
    const auto normal=[&](std::uint32_t i) {
        const auto& n=mesh.normals[i];
        return Vec3d{n[0],n[1],n[2]};
    };
    const auto fail=[&](std::size_t tri,const char* why) {
        error="OBJ RGB normal-map tangent generation, triangle "+std::to_string(tri)+": "+why;
        return false;
    };

    for (std::size_t tri=0;tri<mesh.triangleMaterialIds.size();++tri) {
        if (!mapped(mesh.triangleMaterialIds[tri])) continue;
        const auto base=tri*3u;
        const std::array<std::uint32_t,3> ids{
            mesh.indices[base],mesh.indices[base+1u],mesh.indices[base+2u]};
        const auto a=position(ids[0]),b=position(ids[1]),c=position(ids[2]);
        const auto& uv0=mesh.texcoords0[ids[0]];
        const auto& uv1=mesh.texcoords0[ids[1]];
        const auto& uv2=mesh.texcoords0[ids[2]];
        const auto du1=double(uv1[0])-uv0[0],dv1=double(uv1[1])-uv0[1];
        const auto du2=double(uv2[0])-uv0[0],dv2=double(uv2[1])-uv0[1];
        const auto det=du1*dv2-dv1*du2;
        const auto uvScale=std::max({std::abs(du1),std::abs(dv1),std::abs(du2),std::abs(dv2)});
        if (uvScale==0. || !std::isfinite(det) || std::abs(det)<=uvScale*uvScale*1e-12)
            return fail(tri,"degenerate UV chart");
        const auto edge1=Sub3(b,a),edge2=Sub3(c,a);
        auto tangent=Scale3(Sub3(Scale3(edge1,dv2),Scale3(edge2,dv1)),1./det);
        auto bitangent=Scale3(Sub3(Scale3(edge2,du1),Scale3(edge1,du2)),1./det);
        if (!Unit3(tangent) || !Unit3(bitangent))
            return fail(tri,"invalid tangent derivative");
        const std::array<Vec3d,3> points{a,b,c};

        for (std::size_t corner=0;corner<3u;++corner) {
            const auto original=ids[corner];
            auto n=normal(original);
            if (!Unit3(n)) return fail(tri,"zero or invalid vertex normal");
            auto t=Sub3(tangent,Scale3(n,Dot3(n,tangent)));
            if (Length3(t)<1e-10 || !Unit3(t))
                return fail(tri,"tangent parallel to authored normal");
            const double orientation=Dot3(Cross3(n,t),bitangent);
            if (!std::isfinite(orientation) || std::abs(orientation)<1e-10)
                return fail(tri,"invalid bitangent handedness");
            const int sign=orientation<0. ? -1 : 1;
            const auto domain=sign<0 ? 0u : 1u;
            auto& target=domains[original][domain];
            if (target==unset) {
                if (domains[original][1u-domain]==unset) {
                    target=original;
                } else {
                    if (!limits::Within(limits::Kind::ObjGeometryEntries,mesh.vertices.size()+1ull))
                        return fail(tri,"mirrored tangent split exceeds vertex budget");
                    target=static_cast<std::uint32_t>(mesh.vertices.size());
                    const auto v=mesh.vertices[original];
                    const auto sourceNormal=mesh.normals[original];
                    const auto uv=mesh.texcoords0[original];
                    mesh.vertices.push_back(v);
                    mesh.normals.push_back(sourceNormal);
                    mesh.texcoords0.push_back(uv);
                    sums.emplace_back();
                }
                sums[target].sign=sign;
            }

            // Angle weighting makes the basis insensitive to a face being
            // split into multiple triangles with the same UV differential.
            auto e0=Sub3(points[(corner+1u)%3u],points[corner]);
            auto e1=Sub3(points[(corner+2u)%3u],points[corner]);
            if (!Unit3(e0) || !Unit3(e1)) return fail(tri,"degenerate position chart");
            const auto angle=std::atan2(Length3(Cross3(e0,e1)),Dot3(e0,e1));
            if (!std::isfinite(angle) || angle<=0.) return fail(tri,"degenerate corner");
            auto& sum=sums[target];
            for (std::size_t k=0;k<3u;++k) sum.value[k]+=angle*t[k];
            sum.weight+=angle;
            mesh.indices[base+corner]=target;
        }
    }

    mesh.tangents.reserve(mesh.vertices.size());
    for (std::size_t i=0;i<mesh.vertices.size();++i) {
        auto n=normal(static_cast<std::uint32_t>(i));
        auto t=sums[i].value;
        const auto sign=sums[i].sign;
        if (sign) {
            if (!Unit3(n)) { error="OBJ normal-map tangent lost a valid normal"; return false; }
            t=Sub3(t,Scale3(n,Dot3(n,t)));
            if (Length3(t)<=sums[i].weight*1e-10 || !Unit3(t)) {
                error="OBJ normal-map tangent charts cancel; split the UV seam";
                return false;
            }
        } else {
            // Complete the sidecar for unmapped material slots without
            // imposing a valid UV chart on geometry which does not sample it.
            t={1.,0.,0.};
            if (Unit3(n)) {
                const Vec3d axis=std::abs(n[0])<0.9 ? Vec3d{1.,0.,0.}:Vec3d{0.,1.,0.};
                t=Sub3(axis,Scale3(n,Dot3(n,axis)));
                if (!Unit3(t)) { error="OBJ tangent fallback failed"; return false; }
            }
        }
        mesh.tangents.push_back({static_cast<float>(t[0]),static_cast<float>(t[1]),
                                 static_cast<float>(t[2]),sign<0?-1.f:1.f});
    }
    return true;
}

struct Point2 {
    double x, y;
};
constexpr double kOrientationTolerance = 1e-12;
// Work spent on pair/interior checks (triangles need neither), per OBJ file.
constexpr std::size_t kMaxPolygonChecks = 32u * 1024u * 1024u;

double Orient(Point2 a, Point2 b, Point2 c) noexcept {
    return (b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
}

int OrientationSign(double area) noexcept {
    return area > kOrientationTolerance ? 1 :
           area < -kOrientationTolerance ? -1 : 0;
}

bool WithinBounds(Point2 a, Point2 b, Point2 q) noexcept {
    constexpr double eps = kOrientationTolerance;
    return q.x >= std::min(a.x,b.x)-eps && q.x <= std::max(a.x,b.x)+eps &&
           q.y >= std::min(a.y,b.y)-eps && q.y <= std::max(a.y,b.y)+eps;
}

bool SegmentsMeet(Point2 a, Point2 b, Point2 c, Point2 d) noexcept {
    const int abc = OrientationSign(Orient(a,b,c));
    const int abd = OrientationSign(Orient(a,b,d));
    const int cda = OrientationSign(Orient(c,d,a));
    const int cdb = OrientationSign(Orient(c,d,b));
    return (abc*abd < 0 && cda*cdb < 0) ||
           (!abc && WithinBounds(a,b,c)) || (!abd && WithinBounds(a,b,d)) ||
           (!cda && WithinBounds(c,d,a)) || (!cdb && WithinBounds(c,d,b));
}

// Dominant-axis projection gives stable polygon winding even for legacy
// gently nonplanar quads. Fan for strictly convex faces preserves prior mesh
// ordering. For other simple polygons an ear is clipped only when its open
// triangle and all three sides contain no other live polygon corner.
using PolygonAreaNormal = std::array<double,3>;
struct NormalContribution {
    PolygonAreaNormal sum{};
    PolygonAreaNormal first{};
    void Add(const PolygonAreaNormal& area) noexcept {
        if (first == PolygonAreaNormal{}) first=area;
        for (std::size_t k=0;k<3;++k) sum[k]+=area[k];
    }
    MeshNormal Unit() const noexcept {
        auto vec = sum;
        auto length = std::hypot(vec[0],vec[1],vec[2]);
        // Coincident oppositely wound faces can cancel exactly. Keep the
        // first incident direction rather than introducing NaN or a zero vector.
        if (length==0) {
            vec=first;
            length=std::hypot(vec[0],vec[1],vec[2]);
        }
        return {static_cast<float>(vec[0]/length),
                static_cast<float>(vec[1]/length),
                static_cast<float>(vec[2]/length)};
    }
};

bool TriangulateFace(const std::vector<std::uint32_t>& face,
                     const std::vector<MeshVertex>& vertices,
                     std::vector<std::uint32_t>& output,
                     std::size_t& checks, const char*& why,
                     PolygonAreaNormal& normal) {
    const auto count = face.size();
    constexpr auto bad = "face is degenerate or self-intersecting in its dominant plane";
    constexpr auto cap = "OBJ polygon work budget exceeded";
    why = bad;
    const auto point = [&](std::size_t i) {
        const auto& p = vertices[face[i]].position;
        const auto& origin = vertices[face[0]].position;
        return std::array<double,3>{double(p[0])-origin[0], double(p[1])-origin[1],
                                    double(p[2])-origin[2]};
    };
    normal = {};
    double scale = 0;
    for (std::size_t i=0; i<count; ++i) {
        const auto a = point(i);
        const auto b = point((i+1)%count);
        for (std::size_t k=0; k<3; ++k)
            scale = std::max(scale,std::abs(a[k]));
        normal[0] += a[1]*b[2] - a[2]*b[1];
        normal[1] += a[2]*b[0] - a[0]*b[2];
        normal[2] += a[0]*b[1] - a[1]*b[0];
    }
    const auto dominant = static_cast<std::size_t>(std::max_element(
        normal.begin(), normal.end(), [](double a, double b) {
            return std::abs(a) < std::abs(b);
        }) - normal.begin());
    if (!scale || std::abs(normal[dominant]) <= kOrientationTolerance*scale*scale)
        return false;
    const int winding = normal[dominant] > 0 ? 1 : -1;
    if (count == 3u) {
        output.insert(output.end(), face.begin(), face.end());
        return true;
    }

    std::vector<Point2> p;
    p.reserve(count);
    for (std::size_t i=0; i<count; ++i) {
        const auto v = point(i);
        p.push_back({v[(dominant+1)%3]/scale, v[(dominant+2)%3]/scale});
    }
    bool convex = true;
    for (std::size_t i=0; i<count; ++i) {
        const auto ni = (i+1)%count, pi = (i+count-1)%count;
        const auto a = p[pi], b = p[i], c = p[ni];
        if (std::max(std::abs(c.x-b.x),std::abs(c.y-b.y)) <= kOrientationTolerance)
            return false;
        const int orientation = OrientationSign(Orient(a,b,c));
        if (!orientation && (b.x-a.x)*(c.x-b.x)+(b.y-a.y)*(c.y-b.y) < 0)
            return false; // adjacent edges backtrack and overlap
        convex &= orientation == winding;
        for (std::size_t j=i+2; j<count; ++j) {
            if (!i && j+1==count) continue; // last and first edges are adjacent
            if (checks == 0) { why=cap; return false; }
            --checks;
            if (SegmentsMeet(b,c,p[j],p[(j+1)%count])) return false;
        }
    }

    auto emit = [&](std::size_t a, std::size_t b, std::size_t c) {
        output.push_back(face[a]);
        output.push_back(face[b]);
        output.push_back(face[c]);
    };
    if (convex) {
        for (std::size_t i=1; i+1<count; ++i) emit(0,i,i+1);
        return true;
    }

    std::vector<std::size_t> live;
    live.reserve(count);
    for (std::size_t i=0; i<count; ++i) live.push_back(i);
    while (live.size()>3) {
        bool clipped = false;
        for (std::size_t i=0; i<live.size(); ++i) {
            const auto a=live[(i+live.size()-1)%live.size()], b=live[i],
                       c=live[(i+1)%live.size()];
            if (OrientationSign(Orient(p[a],p[b],p[c])) != winding) continue;
            bool filled = false;
            for (const auto q : live) {
                if (q==a || q==b || q==c) continue;
                if (checks == 0) { why=cap; return false; }
                --checks;
                if (winding*Orient(p[a],p[b],p[q]) >= -kOrientationTolerance &&
                    winding*Orient(p[b],p[c],p[q]) >= -kOrientationTolerance &&
                    winding*Orient(p[c],p[a],p[q]) >= -kOrientationTolerance) {
                    filled = true;
                    break;
                }
            }
            if (filled) continue;
            emit(a,b,c);
            live.erase(live.begin()+static_cast<std::ptrdiff_t>(i));
            clipped = true;
            break;
        }
        if (!clipped) return false;
    }
    if (OrientationSign(Orient(p[live[0]],p[live[1]],p[live[2]])) != winding)
        return false;
    emit(live[0],live[1],live[2]);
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
    std::vector<std::array<float, 3>> positionColors;
    std::vector<std::string> objectNames(1);
    std::vector<std::vector<std::string>> groupSets(1);
    std::vector<ObjFaceSpanV1> faceSpans;
    std::map<std::string,std::uint32_t> objectIds;
    std::map<std::vector<std::string>,std::uint32_t> groupSetIds;
    std::uint32_t objectId = 0, groupSetId = 0;
    std::vector<MeshNormal> sourceNormals;
    std::vector<MeshTexcoord> sourceTexcoords;
    std::vector<MeshNormal> vertexNormals;
    std::vector<MeshTexcoord> vertexTexcoords;
    // Lazily aligned only once a generated normal is needed; authored-only
    // meshes retain the previous memory footprint for normal indices.
    std::vector<std::size_t> vertexGeneratedNormalIds;
    constexpr auto authoredNormalId=(std::numeric_limits<std::size_t>::max)();
    std::vector<NormalContribution> normalSums;
    std::map<std::pair<std::uint32_t,std::uint32_t>,std::size_t> smoothSums;
    std::map<std::string,std::uint32_t> smoothingGroups;
    std::uint32_t smoothingGroup = 0;
    std::map<
        std::tuple<std::uint32_t, std::int64_t, std::int64_t, std::int64_t>,
        std::uint32_t> vertexMap;
    std::map<std::string, std::uint32_t> materials;
    std::vector<bool> materialMissingTexcoords;
    MaterialDefinitions definitions;
    std::filesystem::path root;
    std::size_t libraryCount = 0;
    std::size_t polygonChecks = kMaxPolygonChecks;
    std::string currentMaterial; // Empty is reserved for faces before usemtl.
    bool sawTexcoord = false;

    std::string line, segment;
    std::uint32_t lineNumber = 0u, physicalLineNumber = 0u;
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
            lineNumber=++physicalLineNumber;
            // Keep the existing line budget for the entire logical statement,
            // including the consumed markers. Report errors at its first line.
            std::size_t lineBytes=line.size();
            if (lineBytes>kMaxLineBytes || line.find('\0')!=std::string::npos) {
                result.error=ObjImportError::malformed;
                result.line=lineNumber;
                error="ImportObjMesh: invalid line or OBJ input budget exceeded";
                return result;
            }
            bool quoted=false;
            bool continued=StripObjContinuation(line,quoted);
            while (continued) {
                if (!std::getline(input,segment) ||
                    segment.size()>kMaxLineBytes-lineBytes ||
                    segment.find('\0')!=std::string::npos) {
                    result.error=ObjImportError::malformed;
                    result.line=lineNumber;
                    error="ImportObjMesh: incomplete or oversized continued line";
                    return result;
                }
                ++physicalLineNumber;
                lineBytes+=segment.size();
                continued=StripObjContinuation(segment,quoted);
                line.append(segment);
            }
            if (!limits::Within(limits::Kind::ObjGeometryEntries,positions.size()+1ull) ||
                !limits::Within(limits::Kind::ObjGeometryEntries,sourceNormals.size()+1ull) ||
                !limits::Within(limits::Kind::ObjGeometryEntries,sourceTexcoords.size()+1ull)) {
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
                std::array<float,3> extensions{};
                std::size_t extraCount=0;
                for (std::string value; stream>>value;) {
                    std::string_view token=value;
                    if (token.starts_with('+')) token.remove_prefix(1);
                    const auto end=token.data()+token.size();
                    if (extraCount>=extensions.size() || token.empty()) {
                        result.error=ObjImportError::malformed;
                        result.line=lineNumber;
                        error="ImportObjMesh: v expects xyz, xyz w, or xyz RGB";
                        return result;
                    }
                    const auto parsed=std::from_chars(token.data(),end,extensions[extraCount]);
                    if (parsed.ec!=std::errc{} || parsed.ptr!=end ||
                        !std::isfinite(extensions[extraCount++])) {
                        result.error=ObjImportError::malformed;
                        result.line=lineNumber;
                        error="ImportObjMesh: invalid vertex extension";
                        return result;
                    }
                }
                std::array<float,3> color{1,1,1};
                if (extraCount==3u) {
                    if (!std::all_of(extensions.begin(),extensions.end(),[](float v) {
                            return v>=0.f && v<=1.f;
                        })) {
                        result.error=ObjImportError::malformed;
                        result.line=lineNumber;
                        error="ImportObjMesh: vertex RGB must be in [0,1]";
                        return result;
                    }
                    color=extensions;
                } else if (extraCount==2u || (extraCount==1u && extensions[0]==0.f)) {
                    result.error=ObjImportError::malformed;
                    result.line=lineNumber;
                    error="ImportObjMesh: v expects xyz, xyz nonzero w, or xyz RGB";
                    return result;
                }
                positionColors.push_back(color);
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
                std::vector<std::string> dependencies;
                std::string single;
                // Preserve unquoted literal filenames containing spaces when
                // they exactly match a local file; otherwise use the OBJ list.
                std::filesystem::path scratch;
                const auto refs = Trim(name);
                if (!ec && refs.find('"')==std::string_view::npos &&
                    DecodeName(refs,single) && ResolveDependency(root,root,single,scratch)) {
                    dependencies.push_back(std::move(single));
                } else if (!ec) {
                    if (!SplitNames(refs,dependencies)) dependencies.clear();
                }
                if (ec || dependencies.empty() ||
                    dependencies.size()>kMaxMaterialLibraries-libraryCount) {
                    result.error = ObjImportError::invalidDependency;
                    result.line = lineNumber;
                    error = "ImportObjMesh: invalid mtllib list or library limit exceeded";
                    return result;
                }
                libraryCount += dependencies.size();
                for (const auto& dependency : dependencies) {
                    std::filesystem::path resolved;
                    if (!ResolveDependency(root,root,dependency,resolved)) {
                        result.error = ObjImportError::invalidDependency;
                        result.line = lineNumber;
                        error = "ImportObjMesh: invalid or missing mtllib dependency";
                        return result;
                    }
                    if (!ParseMtl(resolved,definitions,error)) {
                        result.error = ObjImportError::unsupportedMaterial;
                        result.line = lineNumber;
                        return result;
                    }
                }
                continue;
            }

            if (directive == "usemtl") {
                std::string name;
                std::getline(stream, name);
                if (!DecodeName(Trim(name),currentMaterial)) {
                    result.error = ObjImportError::malformed;
                    result.line = lineNumber;
                    error = "ImportObjMesh: usemtl requires a material name";
                    return result;
                }
                continue;
            }

            if (directive == "o" || directive == "g") {
                std::string tail;
                std::getline(stream,tail);
                const auto names=Trim(tail);
                if (directive=="o") {
                    if (names.empty()) {
                        objectId=0;
                    } else {
                        std::string object;
                        if (!DecodeName(names,object) ||
                            (objectNames.size()>=limits::Maximum(limits::Kind::ObjGeometryEntries) && !objectIds.contains(object) && !limits::Within(limits::Kind::ObjGeometryEntries,objectNames.size()+1ull))) {
                            result.error=ObjImportError::malformed;
                            result.line=lineNumber;
                            error="ImportObjMesh: invalid object name or object limit exceeded";
                            return result;
                        }
                        auto [entry,inserted]=objectIds.try_emplace(
                            object,static_cast<std::uint32_t>(objectNames.size()));
                        objectId=entry->second;
                        if (inserted) objectNames.push_back(std::move(object));
                    }
                } else if (names.empty()) {
                    groupSetId=0;
                } else {
                    std::vector<std::string> groups;
                    if (!SplitNames(names,groups) ||
                        (groupSets.size()>=limits::Maximum(limits::Kind::ObjGeometryEntries) && !groupSetIds.contains(groups) && !limits::Within(limits::Kind::ObjGeometryEntries,groupSets.size()+1ull))) {
                        result.error=ObjImportError::malformed;
                        result.line=lineNumber;
                        error="ImportObjMesh: invalid group list or group-set limit exceeded";
                        return result;
                    }
                    auto [entry,inserted]=groupSetIds.try_emplace(
                        groups,static_cast<std::uint32_t>(groupSets.size()));
                    groupSetId=entry->second;
                    if (inserted) groupSets.push_back(std::move(groups));
                }
                continue;
            }

            if (directive == "s") {
                std::string name, extra;
                if (!(stream>>name) || (stream>>extra) || name.size()>4096u) {
                    result.error = ObjImportError::malformed;
                    result.line = lineNumber;
                    error = "ImportObjMesh: s requires exactly one smoothing group";
                    return result;
                }
                if (name=="off" || name=="0") {
                    smoothingGroup = 0;
                } else {
                    if (name=="on") name="1";
                    if (smoothingGroups.size()>=limits::Maximum(limits::Kind::ObjGeometryEntries) && !smoothingGroups.contains(name) && !limits::Within(limits::Kind::ObjGeometryEntries,smoothingGroups.size()+1ull)) {
                        result.error = ObjImportError::malformed;
                        result.line = lineNumber;
                        error = "ImportObjMesh: too many smoothing groups";
                        return result;
                    }
                    const auto next = static_cast<std::uint32_t>(smoothingGroups.size()+1u);
                    smoothingGroup = smoothingGroups.try_emplace(std::move(name),next).first->second;
                }
                continue;
            }

            if (directive != "f") {
                // The indexed polygon lane has no point/line or free-form
                // primitive representation. Never succeed by dropping them.
                if (directive=="p" || directive=="l" || directive=="curv" ||
                    directive=="curv2" || directive=="surf") {
                    result.error=ObjImportError::malformed;
                    result.line=lineNumber;
                    error="ImportObjMesh: unsupported geometry directive "+directive;
                    return result;
                }
                continue;
            }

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
                !limits::Within(limits::Kind::ObjGeometryEntries,limits::SaturatingAdd(candidate.triangleMaterialIds.size(),face.size()-2u))) {
                result.error = ObjImportError::malformed;
                result.line = lineNumber;
                error = "ImportObjMesh: face has fewer than three vertices or exceeds triangle budget";
                return result;
            }

            const bool faceHasNormal=face.front().hasNormal;
            const bool faceHasTexcoord=face.front().hasTexcoord;
            // Each polygon must use one reference format. Separate polygons
            // may omit attributes without discarding authored values elsewhere.
            for (const auto& ref : face) {
                if (ref.hasNormal!=faceHasNormal || ref.hasTexcoord!=faceHasTexcoord) {
                    result.error = ObjImportError::inconsistentAttributes;
                    result.line = lineNumber;
                    error = "ImportObjMesh: one face mixes present/missing normal or UV streams";
                    return result;
                }
            }
            sawTexcoord |= faceHasTexcoord;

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
                materialMissingTexcoords.push_back(false);
            }
            if (!faceHasTexcoord) materialMissingTexcoords[materialIt->second]=true;

            auto addNormalSum = [&]() {
                normalSums.emplace_back();
                return normalSums.size()-1u;
            };
            const auto hardSum = !faceHasNormal && !smoothingGroup ? addNormalSum() : 0u;
            // Distinguish authored vn, each hard polygon, and smoothing groups
            // while letting UV indices continue to split vertices independently.
            const auto normalDomain = faceHasNormal ? std::int64_t{0} :
                smoothingGroup ? static_cast<std::int64_t>(smoothingGroup) :
                                 -static_cast<std::int64_t>(lineNumber);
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

                const std::int64_t keyTexcoord =
                    ref.hasTexcoord
                        ? static_cast<std::int64_t>(texcoordIndex)
                        : -1;
                const std::int64_t keyNormal =
                    ref.hasNormal
                        ? static_cast<std::int64_t>(normalIndex)
                        : -1;
                const auto key = std::make_tuple(
                    positionIndex, keyTexcoord, keyNormal, normalDomain);
                auto vertexIt = vertexMap.find(key);
                if (vertexIt == vertexMap.end()) {
                    if (!limits::Within(limits::Kind::ObjGeometryEntries,candidate.vertices.size()+1ull)) {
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
                    const auto& color = positionColors[positionIndex];
                    vertex.color[0] = color[0];
                    vertex.color[1] = color[1];
                    vertex.color[2] = color[2];
                    const auto newIndex =
                        static_cast<std::uint32_t>(
                            candidate.vertices.size());
                    candidate.vertices.push_back(vertex);
                    if (faceHasNormal) {
                        vertexNormals.push_back(sourceNormals[normalIndex]);
                        if (!vertexGeneratedNormalIds.empty())
                            vertexGeneratedNormalIds.push_back(authoredNormalId);
                    } else {
                        vertexNormals.push_back(MeshNormal{});
                        if (vertexGeneratedNormalIds.empty() && newIndex)
                            vertexGeneratedNormalIds.resize(newIndex,authoredNormalId);
                        auto sum = hardSum;
                        if (smoothingGroup) {
                            auto [found, inserted] = smoothSums.try_emplace(
                                std::make_pair(positionIndex,smoothingGroup),normalSums.size());
                            if (inserted) addNormalSum();
                            sum=found->second;
                        }
                        vertexGeneratedNormalIds.push_back(sum);
                    }
                    vertexTexcoords.push_back(
                        ref.hasTexcoord
                            ? sourceTexcoords[texcoordIndex]
                            : MeshTexcoord{});
                    vertexIt =
                        vertexMap.emplace(key, newIndex).first;
                }
                faceVertices.push_back(vertexIt->second);
            }

            const char* polygonError = nullptr;
            PolygonAreaNormal areaNormal{};
            if (!TriangulateFace(faceVertices, candidate.vertices, candidate.indices,
                                 polygonChecks, polygonError, areaNormal)) {
                result.error = ObjImportError::malformed;
                result.line = lineNumber;
                error = std::string("ImportObjMesh: ") + polygonError;
                return result;
            }
            if (!faceHasNormal) {
                if (smoothingGroup) {
                    // One polygon contribution per source corner, independent
                    // of triangulation diagonals or texture-coordinate seams.
                    for (const auto v : faceVertices)
                        normalSums[vertexGeneratedNormalIds[v]].Add(areaNormal);
                } else {
                    normalSums[hardSum].Add(areaNormal);
                }
            }
            const auto faceTriangles = static_cast<std::uint32_t>(faceVertices.size()-2u);
            if (!faceSpans.empty() && faceSpans.back().objectIndex==objectId &&
                faceSpans.back().groupSetIndex==groupSetId) {
                faceSpans.back().triangleCount+=faceTriangles;
            } else {
                faceSpans.push_back({static_cast<std::uint32_t>(candidate.triangleMaterialIds.size()),
                                    faceTriangles,objectId,groupSetId});
            }
            candidate.triangleMaterialIds.insert(candidate.triangleMaterialIds.end(),
                                                 faceVertices.size()-2u, materialIt->second);
        }

        if (positions.empty() || candidate.vertices.empty() ||
            candidate.indices.empty()) {
            result.error = ObjImportError::malformed;
            result.line = lineNumber;
            error = "ImportObjMesh: OBJ contains no indexed triangle geometry";
            return result;
        }
        for (std::size_t i=0;i<vertexGeneratedNormalIds.size();++i)
            if (vertexGeneratedNormalIds[i]!=authoredNormalId)
                vertexNormals[i]=normalSums[vertexGeneratedNormalIds[i]].Unit();
        candidate.normals=std::move(vertexNormals);
        if (sawTexcoord) candidate.texcoords0 = std::move(vertexTexcoords);

        std::vector<ObjMaterialSlotV1> slots(materials.size());
        std::vector<MtlUvTransform> transforms(materials.size());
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
            const bool usesMaps = std::any_of(mtl.maps.begin(),mtl.maps.end(),
                [](const MtlTexture& map) { return !map.filename.empty(); });
            if (usesMaps && (materialMissingTexcoords[id] || !ResolveMtlUv(mtl,transforms[id],error) || !LoadMtlMaps(root,mtl,decodedBudget,error))) {
                result.error = ObjImportError::unsupportedMaterial;
                result.line = lineNumber;
                if (materialMissingTexcoords[id]) error = "MTL maps require UVs on every face using that material";
                return result;
            }
            textured |= usesMaps;
            if (mtl.asset.baseColorFactor[3]<1.f)
                mtl.asset.alphaMode=horizon::AlphaModeV1::Blend;
            if (!horizon::ValidateMaterialAssetV1(mtl.asset)) {
                result.error = ObjImportError::unsupportedMaterial;
                result.line = lineNumber;
                error = "ImportObjMesh: MTL failed material validation";
                return result;
            }
            slots[id].asset = std::make_shared<const horizon::MaterialAssetV1>(
                std::move(mtl.asset));
        }
        if (textured) {
            const bool transformed=std::any_of(transforms.begin(),transforms.end(),
                [](const auto& uv){return !(uv==MtlUvTransform{});});
            if (transformed) {
                if (!BakeMtlUv(candidate,transforms,error)) {
                    result.error=ObjImportError::inconsistentAttributes;
                    result.line=lineNumber;return result;
                }
            } else {
                for (auto& uv : candidate.texcoords0) uv[1] = 1.f - uv[1];
            }
        }
        if (!GenerateNormalMapTangents(candidate,slots,error)) {
            result.error=ObjImportError::inconsistentAttributes;
            result.line=lineNumber;
            return result;
        }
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
        result.objectNames = std::move(objectNames);
        result.groupSets = std::move(groupSets);
        result.faceSpans = std::move(faceSpans);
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

bool ImportMtlLibrary(const std::wstring& path,
                      std::vector<ObjMaterialSlotV1>& output,
                      std::string& error) {
    try {
        const std::filesystem::path sourcePath(path);
        auto parent = sourcePath.parent_path();
        if (parent.empty()) parent = ".";
        std::error_code ec;
        const auto root = std::filesystem::canonical(parent,ec);
        const auto name = sourcePath.filename().u8string();
        std::filesystem::path source;
        if (ec || !ResolveDependency(root,root,
                {reinterpret_cast<const char*>(name.data()),name.size()},source)) {
            error = "ImportMtlLibrary: cannot resolve a local MTL file";
            return false;
        }
        MaterialDefinitions definitions;
        if (!ParseMtl(source,definitions,error)) return false;
        if (definitions.empty()) {
            error = "ImportMtlLibrary: no newmtl definitions";
            return false;
        }

        std::vector<ObjMaterialSlotV1> candidate(definitions.size());
        std::size_t decodedBudget = kMaxDecodedTextureBytes;
        for (auto& [material, definition] : definitions) {
            MtlUvTransform uv;
            if (!ResolveMtlUv(definition,uv,error)) return false;
            if (!(uv==MtlUvTransform{})) {
                error="Standalone MTL cannot bake nonidentity UV transform without geometry";return false;
            }
            if (!LoadMtlMaps(root,definition,decodedBudget,error)) return false;
            if (!horizon::ValidateMaterialAssetV1(definition.asset)) {
                error = "ImportMtlLibrary: invalid material " + material;
                return false;
            }
            candidate[definition.declarationIndex] = {
                material,
                std::make_shared<const horizon::MaterialAssetV1>(std::move(definition.asset))};
        }
        output = std::move(candidate);
        error.clear();
        return true;
    } catch (const std::filesystem::filesystem_error&) {
        error = "ImportMtlLibrary: invalid source or dependency path";
    } catch (const std::bad_alloc&) {
        error = "ImportMtlLibrary: allocation failed";
    }
    return false;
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
