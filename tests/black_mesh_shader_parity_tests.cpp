#include "shaders/black_mesh_topdown_sources.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <string_view>

#ifndef BLACK_ENGINE_SOURCE_DIR
#error BLACK_ENGINE_SOURCE_DIR must be defined for shader parity tests
#endif

namespace {

std::string ReadText(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return {};
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

std::string Normalize(std::string_view text) {
    std::string result;
    result.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\r') {
            if (i + 1 < text.size() && text[i + 1] == '\n') ++i;
            result.push_back('\n');
        } else {
            result.push_back(text[i]);
        }
    }
    while (!result.empty() && result.back() == '\n') result.pop_back();
    return result;
}

std::uint64_t SourceFnv64(std::string_view source) {
    const std::string normalized = Normalize(source);
    std::uint64_t hash = 14695981039346656037ull;
    for (const unsigned char byte : normalized) {
        hash ^= static_cast<std::uint64_t>(byte);
        hash *= 1099511628211ull;
    }
    return hash;
}

bool CheckGeneratedProvenance(const char* name, std::string_view source,
                              const std::filesystem::path& generatedHeader) {
    constexpr std::string_view prefix = "// BLACK_SHADER_SOURCE_FNV1A64: ";
    const std::string header = ReadText(generatedHeader);
    if (header.empty()) {
        std::cerr << "FAIL: " << name << " generated header missing/empty: "
                  << generatedHeader.string() << '\n';
        return false;
    }
    const std::size_t lineEnd = header.find_first_of("\r\n");
    const std::string_view firstLine(header.data(),
        lineEnd == std::string::npos ? header.size() : lineEnd);
    if (!firstLine.starts_with(prefix)) {
        std::cerr << "FAIL: " << name << " generated header has no source provenance stamp\n";
        return false;
    }
    const std::string stamped(firstLine.substr(prefix.size()));
    std::uint64_t expected = 0;
    try {
        expected = std::stoull(stamped, nullptr, 16);
    } catch (...) {
        std::cerr << "FAIL: " << name << " has malformed source provenance stamp: "
                  << stamped << '\n';
        return false;
    }
    const std::uint64_t actual = SourceFnv64(source);
    if (expected != actual) {
        std::cerr << "FAIL: " << name
                  << " generated SPIR-V is stale relative to canonical source"
                  << " | stamped=0x" << std::hex << expected
                  << " actual=0x" << actual << std::dec << '\n';
        return false;
    }
    std::cout << "PASS: " << name << " generated-source provenance\n";
    return true;
}

bool CheckVulkanBindingOnly(const char* name, std::size_t count, std::string_view canonical, std::string_view vulkan) {
    std::string plain = Normalize(vulkan);
    // Vulkan differs only in the explicit descriptor binding declarations.
    // Preserve all actual shader instructions and the resource declarations.
    for (std::size_t binding = 0; binding < count; ++binding) {
        const std::string annotation = "[[vk::binding(" + std::to_string(binding) + ", 0)]] ";
        const auto pos = plain.find(annotation);
        if (pos == std::string::npos) {
            std::cerr << "FAIL: missing Vulkan " << name << " binding " << binding << '\n';
            return false;
        }
        plain.erase(pos, annotation.size());
    }
    if (plain != Normalize(canonical)) {
        std::cerr << "FAIL: Vulkan " << name << " logic differs from the canonical HLSL\n";
        return false;
    }
    std::cout << "PASS: Vulkan " << name << " logic and capacity contract parity\n";
    return true;
}

bool CheckPair(const char* name, std::string_view embedded,
               const std::filesystem::path& standalone) {
    const std::string fileText = ReadText(standalone);
    if (fileText.empty()) {
        std::cerr << "FAIL: " << name << " standalone source missing/empty: "
                  << standalone.string() << '\n';
        return false;
    }
    const std::string normalizedEmbedded = Normalize(embedded);
    const std::string normalizedFile = Normalize(fileText);
    if (normalizedEmbedded == normalizedFile) {
        std::cout << "PASS: " << name << " source parity\n";
        return true;
    }

    std::size_t mismatch = 0;
    const std::size_t shared = (std::min)(normalizedEmbedded.size(), normalizedFile.size());
    while (mismatch < shared &&
           normalizedEmbedded[mismatch] == normalizedFile[mismatch]) ++mismatch;
    std::cerr << "FAIL: " << name << " embedded/standalone shader drift"
              << " | embedded=" << normalizedEmbedded.size()
              << " bytes standalone=" << normalizedFile.size()
              << " bytes firstMismatch=" << mismatch << '\n';
    return false;
}

// The older HZB embedded strings differ from the standalone source only
// in formatting (blank lines and GLSL storage block line wrapping).
std::string CompactWhitespace(std::string_view text) {
    std::string result;
    result.reserve(text.size());
    for(char c:text)if(c!=' '&&c!='\t'&&c!='\r'&&c!='\n')result.push_back(c);
    return result;
}
std::string HzbPolicy(std::string_view text) {
    const auto begin=text.find("uint spanX = maxX - minX;");
    const auto end=text.find("results[resultBase + 1u] = level;",begin);
    if(begin==std::string_view::npos||end==std::string_view::npos)return {};
    return CompactWhitespace(text.substr(begin,end-begin));
}
bool CheckHzbQueryParity(const std::filesystem::path& shaderDir) {
    const auto hlsl=ReadText(shaderDir/"black_mesh_hzb_query.hlsl");
    const auto glsl=ReadText(shaderDir/"black_mesh_hzb_query.comp");
    const auto policy=HzbPolicy(hlsl);
    const bool equal=!hlsl.empty()&&!glsl.empty()&&!policy.empty()&&
        CompactWhitespace(hlsl)==CompactWhitespace(black::shaders::kHzbQueryHlsl)&&
        CompactWhitespace(glsl)==CompactWhitespace(black::shaders::kHzbQueryGlsl)&&
        policy==HzbPolicy(glsl);
    if(!equal)std::cerr<<"FAIL: HZB canonical/embedded source or cross-dialect mip policy drift"<<std::endl;
    else std::cout<<"PASS: HZB canonical/embedded source and cross-dialect mip policy parity"<<std::endl;
    return equal;
}

} // namespace

int main() {
    const std::filesystem::path root = BLACK_ENGINE_SOURCE_DIR;
    const auto shaderDir = root / "engine" / "shaders";

    bool ok = true;
    ok &= CheckVulkanBindingOnly("leaf", 5, black::shaders::kLeafCullHlsl, black::shaders::kLeafCullVulkanHlsl);
    ok &= CheckVulkanBindingOnly("hierarchy", 8, black::shaders::kHierarchyCullHlsl, black::shaders::kHierarchyCullVulkanHlsl);
    ok &= CheckVulkanBindingOnly("LOD", 7, black::shaders::kLodSelectHlsl, black::shaders::kLodSelectVulkanHlsl);
    ok &= CheckPair("hierarchy HLSL", black::shaders::kHierarchyCullHlsl,
                    shaderDir / "black_mesh_hierarchy_cull.hlsl");
    ok &= CheckPair("hierarchy GLSL", black::shaders::kHierarchyCullGlsl,
                    shaderDir / "black_mesh_hierarchy_cull.comp");
    ok &= CheckPair("leaf HLSL", black::shaders::kLeafCullHlsl,
                    shaderDir / "black_mesh_leaf_cull.hlsl");
    ok &= CheckPair("leaf GLSL", black::shaders::kLeafCullGlsl,
                    shaderDir / "black_mesh_leaf_cull.comp");
    ok &= CheckPair("LOD HLSL", black::shaders::kLodSelectHlsl,
                    shaderDir / "black_mesh_lod_select.hlsl");
    ok &= CheckPair("LOD Vulkan HLSL", black::shaders::kLodSelectVulkanHlsl,
                    shaderDir / "black_mesh_lod_select_vulkan.hlsl");
    ok &= CheckPair("LOD GLSL", black::shaders::kLodSelectGlsl,
                    shaderDir / "black_mesh_lod_select.comp");
    ok &= CheckPair("page-request HLSL", black::shaders::kPageRequestsHlsl,
                    shaderDir / "black_mesh_page_requests.hlsl");
    ok &= CheckPair("page-request GLSL", black::shaders::kPageRequestsGlsl,
                    shaderDir / "black_mesh_page_requests.comp");

    ok &= CheckHzbQueryParity(shaderDir);

    const auto generatedDir = shaderDir / "generated";
    const std::string flatCullGlsl = ReadText(shaderDir / "black_mesh_cull.comp");
    ok &= CheckGeneratedProvenance(
        "HZB query GLSL", ReadText(shaderDir / "black_mesh_hzb_query.comp"),
        generatedDir / "black_mesh_hzb_query_comp.h");
    ok &= CheckGeneratedProvenance(
        "flat cull GLSL", flatCullGlsl,
        generatedDir / "black_mesh_cull_comp.h");
    ok &= CheckGeneratedProvenance(
        "hierarchy GLSL", black::shaders::kHierarchyCullGlsl,
        generatedDir / "black_mesh_hierarchy_cull_comp.h");
    ok &= CheckGeneratedProvenance(
        "leaf GLSL", black::shaders::kLeafCullGlsl,
        generatedDir / "black_mesh_leaf_cull_comp.h");
    ok &= CheckGeneratedProvenance(
        "LOD GLSL", black::shaders::kLodSelectGlsl,
        generatedDir / "black_mesh_lod_select_comp.h");
    ok &= CheckGeneratedProvenance(
        "page-request GLSL", black::shaders::kPageRequestsGlsl,
        generatedDir / "black_mesh_page_requests_comp.h");
    ok &= CheckGeneratedProvenance(
        "hierarchy Vulkan HLSL", black::shaders::kHierarchyCullVulkanHlsl,
        generatedDir / "black_mesh_hierarchy_cull_vulkan_hlsl_spv.h");
    ok &= CheckGeneratedProvenance(
        "leaf Vulkan HLSL", black::shaders::kLeafCullVulkanHlsl,
        generatedDir / "black_mesh_leaf_cull_vulkan_hlsl_spv.h");

    if (ok)
        std::cout << "Black-Mesh shader source parity and SPIR-V provenance verified\n";
    return ok ? 0 : 1;
}
