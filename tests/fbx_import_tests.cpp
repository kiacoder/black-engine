#include "fbx_import.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string_view>

int main() {
    namespace fs = std::filesystem;
    black::MeshData mesh;
    std::string error;
    auto fixture=fs::path(BLACK_ENGINE_SOURCE_DIR)/"tests/assets/interchange_quad/quad.fbx";
    if(!black::ImportFbxMesh(fixture.wstring(),mesh,error)) {
        std::cerr << error << '\n'; return EXIT_FAILURE;
    }
    if(mesh.indices.size()!=6 || mesh.vertices.empty() || mesh.normals.size()!=mesh.vertices.size() ||
       mesh.texcoords0.size()!=mesh.vertices.size() || !mesh.material) return EXIT_FAILURE;
    // A non-FBX file must not mutate the previously imported CPU mesh.
    const auto saved=mesh.material;
    const auto n=mesh.indices.size();
    if(black::ImportFbxMesh((fixture.parent_path()/"quad.obj").wstring(),mesh,error) ||
       mesh.material!=saved || mesh.indices.size()!=n) return EXIT_FAILURE;
    black::MeshData ascii;
    if(!black::ImportFbxMesh((fixture.parent_path()/"triangle_ascii.fbx").wstring(),ascii,error)) {
        std::cerr << error << '\n'; return EXIT_FAILURE;
    }
    if(ascii.vertices.size()!=3 || ascii.indices.size()!=3 || ascii.normals.size()!=3 ||
       !ascii.texcoords0.empty()) return EXIT_FAILURE;
    std::cout << "FBX ASCII and generated normals: PASS\n";
    std::cout << "FBX Blender export and transactional mismatch: PASS\n";
    const auto partsFixture=fs::path(BLACK_ENGINE_SOURCE_DIR)/"tests/assets/interchange_parts/panels.fbx";
    std::vector<black::ImportedStaticPart> parts;
    if (!black::ImportFbxStaticParts(partsFixture.wstring(),parts,error)) {
        std::cerr << error << '\n'; return EXIT_FAILURE;
    }
    const auto near=[](float a, float b) { return std::abs(a-b)<0.0001f; };
    if (parts.size()!=3) return EXIT_FAILURE;
    std::size_t offsetParts=0;
    std::vector<float> blues;
    for (const auto& part : parts) {
        const auto& m=part.mesh;
        if (m.vertices.empty() || !m.material ||
            m.texcoords0.size()!=m.vertices.size() ||
            m.normals.size()!=m.vertices.size() ||
            m.triangleMaterialIds.size()!=m.indices.size()/3) return EXIT_FAILURE;
        blues.push_back(m.material->baseColorFactor[2]);
        if (part.name.starts_with("OffsetPanel/")) {
            ++offsetParts;
            if (m.indices.size()!=6) return EXIT_FAILURE;
            float minX=4.0f,maxX=3.5f,minZ=-2.0f,maxZ=-4.0f;
            for (const auto& v : m.vertices) {
                minX=std::min(minX,v.position[0]); maxX=std::max(maxX,v.position[0]);
                minZ=std::min(minZ,v.position[2]); maxZ=std::max(maxZ,v.position[2]);
                if (!near(v.position[1],0)) return EXIT_FAILURE;
            }
            if (!near(minX,3.5f) || !near(maxX,4) || !near(minZ,-4) || !near(maxZ,-2))
                return EXIT_FAILURE;
        } else if (!part.name.starts_with("TwoMaterialPanel/") || m.indices.size()!=3) {
            return EXIT_FAILURE;
        }
    }
    std::sort(blues.begin(),blues.end());
    if (offsetParts!=1 || !near(blues[0],.4f) || !near(blues[1],.75f) || !near(blues[2],.8f))
        return EXIT_FAILURE;
    if (black::ImportFbxMesh(partsFixture.wstring(),mesh,error) ||
        mesh.material!=saved || mesh.indices.size()!=n) return EXIT_FAILURE;
    const auto savedPart=parts.front().name;
    if (black::ImportFbxStaticParts((fixture.parent_path()/"quad.obj").wstring(),parts,error) ||
        parts.size()!=3 || parts.front().name!=savedPart) return EXIT_FAILURE;
    std::cout << "FBX material partitions, world transforms and atomic failure: PASS\n";
    for (const auto* name : {"texture_local.fbx","texture_embedded.fbx"}) {
        black::MeshData textured;
        const auto textureFixture=partsFixture.parent_path()/name;
        if (!black::ImportFbxMesh(textureFixture.wstring(),textured,error)) {
            std::cerr << name << ": " << error << '\n'; return EXIT_FAILURE;
        }
        if (!textured.material || textured.material->baseColor.width!=2 ||
            textured.material->baseColor.height!=1 ||
            textured.material->baseColor.encoding!=black::horizon::ColorEncodingV1::SRGB ||
            textured.material->baseColor.rgba!=std::vector<std::uint8_t>{255,0,0,255,0,255,0,255})
            return EXIT_FAILURE;
    }
    const auto mirrors=partsFixture.parent_path()/"mirrored_instances.fbx";
    if (!black::ImportFbxStaticParts(mirrors.wstring(),parts,error)) {
        std::cerr << error << '\n'; return EXIT_FAILURE;
    }
    if (parts.size()!=2) return EXIT_FAILURE;
    bool sawMirror=false;
    for (const auto& part : parts) {
        const auto& m=part.mesh;
        if (m.indices.size()!=6 || m.normals.size()!=m.vertices.size()) return EXIT_FAILURE;
        const auto& a=m.vertices[m.indices[0]];
        const auto& b=m.vertices[m.indices[1]];
        const auto& c=m.vertices[m.indices[2]];
        const auto geometricY=(b.position[2]-a.position[2])*(c.position[0]-a.position[0])-
            (b.position[0]-a.position[0])*(c.position[2]-a.position[2]);
        if (geometricY<0.1 || m.normals[m.indices[0]][1]<0.99) return EXIT_FAILURE;
        if (part.name.starts_with("MirroredPanel/")) {
            sawMirror=true;
            if (a.position[0]<3.99f || a.position[0]>6.01f) return EXIT_FAILURE;
        }
    }
    if (!sawMirror) return EXIT_FAILURE;
    std::cout << "FBX embedded and relative PNG, and mirrored-instance normals: PASS\n";
    if (!black::ImportFbxStaticParts((partsFixture.parent_path()/"fidelity.fbx").wstring(),parts,error)) {
        std::cerr << error << '\n'; return EXIT_FAILURE;
    }
    if (parts.size()!=2) return EXIT_FAILURE;
    const auto sameImage=[](const black::horizon::MaterialImageRgba8V1& image,
                           black::horizon::ColorEncodingV1 encoding,
                           std::array<std::uint8_t,4> expected) {
        return image.width==1 && image.height==1 && image.encoding==encoding &&
               std::equal(image.rgba.begin(),image.rgba.end(),expected.begin(),expected.end());
    };
    const auto srgb=black::horizon::ColorEncodingV1::SRGB;
    const auto linear=black::horizon::ColorEncodingV1::Linear;
    bool sawPositiveBasis=false;
    bool sawNegativeBasis=false;
    for (const auto& part : parts) {
        const auto& m=part.mesh;
        const bool mirrored=part.name.starts_with("MirroredPanel/");
        if (!mirrored && !part.name.starts_with("BasePanel/")) return EXIT_FAILURE;
        sawPositiveBasis|=mirrored;
        sawNegativeBasis|=!mirrored;
        if (!m.material ||
            !sameImage(m.material->baseColor,srgb,{63,127,231,255}) ||
            !sameImage(m.material->emissive,srgb,{252,42,19,255}) ||
            !sameImage(m.material->normalMap,linear,{128,64,255,255}) ||
            m.material->emissiveFactor!=std::array<float,3>{1,1,1} ||
            m.vertices.size()!=4 || m.tangents.size()!=m.vertices.size()) return EXIT_FAILURE;
        for (std::size_t j=0;j<m.vertices.size();++j) {
            const auto& v=m.vertices[j];
            const auto& t=m.tangents[j];
            const float originalX=mirrored?(5-v.position[0])*0.5f:v.position[0];
            const float originalY=v.position[2]*(mirrored?-2.0f:-1.0f);
            if (!near(v.color[0],originalX<0?0.2f:0.6f) ||
                !near(v.color[1],originalY<0?0.3f:0.7f) || !near(v.color[2],0.4f) ||
                !near(t[0],mirrored?-1.0f:1.0f) || !near(t[1],0) || !near(t[2],0) ||
                !near(t[3],mirrored?1.0f:-1.0f))
                return EXIT_FAILURE;
        }
    }
    if (!sawPositiveBasis || !sawNegativeBasis) return EXIT_FAILURE;
    const auto savedFidelity=parts.front().mesh.material;
    for (const auto* name : {"normal_missing_tangents.fbx","extra_uv.fbx"}) {
        const std::string_view expected=std::string_view(name).starts_with("normal")
            ?"normal texture requires authored":"multiple UV sets cannot be represented";
        if (black::ImportFbxStaticParts((partsFixture.parent_path()/name).wstring(),parts,error) ||
            error.find(expected)==std::string::npos || parts.size()!=2 ||
            parts.front().mesh.material!=savedFidelity) return EXIT_FAILURE;
    }
    std::cout << "FBX vertex RGB, transformed tangent handedness, three PNG channels and transactional rejection: PASS\n";
    return EXIT_SUCCESS;
}
