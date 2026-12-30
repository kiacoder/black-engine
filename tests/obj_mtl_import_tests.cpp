
#include "mesh_obj_import.h"

#include <algorithm>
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
    // Ordinary exporter-style multiline OBJ statements must import exactly
    // like their single-line counterparts, including LF and CRLF files.
    {
        const auto plainPath=asset/"plain.obj";
        const auto wrappedPath=asset/"wrapped.obj";
        constexpr std::string_view plain=
            "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\n"
            "vt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\nvn 0 0 1\n"
            "o Panel\ng Front Trim\nusemtl Legacy\n"
            "f 1/1/1 2/2/1 3/3/1 4/4/1";
        constexpr std::string_view wrapped=
            "# comment ending in backslash \\\n"
            "v 0 0 \\\n0\nv 1 0 0\nv 1 1 0\nv 0 1 0\n"
            "vt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\nvn 0 0 1\n"
            "o Panel\ng Front\\\nTrim\nusemtl Legacy\n"
            "f 1/1/1 2/2/1\\\n3/3/1 \\\n4/4/1";
        if (!Write(plainPath,plain)) return EXIT_FAILURE;
        black::MeshData reference;
        std::string continuationError;
        const auto referenceResult=black::ImportObjMesh(plainPath.wstring(),reference,continuationError);
        check(referenceResult && reference.indices.size()==6u,"unwrapped quad fixture imports");
        for (bool crlf : {false,true}) {
            std::string bytes;
            for (const char ch : wrapped) {
                if (crlf && ch=='\n') bytes.push_back('\r');
                bytes.push_back(ch);
            }
            if (!Write(wrappedPath,bytes)) return EXIT_FAILURE;
            black::MeshData continued;
            const auto imported=black::ImportObjMesh(wrappedPath.wstring(),continued,continuationError);
            if (!imported) std::cerr << "Wrapped OBJ: " << continuationError << '\n';
            const auto sameVertex=[](const black::MeshVertex& a,const black::MeshVertex& b) {
                return std::equal(a.position,a.position+3,b.position) &&
                    std::equal(a.color,a.color+3,b.color);
            };
            check(imported && referenceResult &&
                  continued.indices==reference.indices &&
                  continued.vertices.size()==reference.vertices.size() &&
                  std::equal(continued.vertices.begin(),continued.vertices.end(),
                             reference.vertices.begin(),sameVertex) &&
                  continued.normals==reference.normals &&
                  continued.texcoords0==reference.texcoords0 &&
                  continued.triangleMaterialIds==reference.triangleMaterialIds &&
                  imported.objectNames==referenceResult.objectNames &&
                  imported.groupSets==referenceResult.groupSets &&
                  imported.faceSpans.size()==1u &&
                  imported.faceSpans[0].triangleCount==2u &&
                  imported.materialSlots.size()==1u &&
                  imported.materialSlots[0].name=="Legacy",
                  crlf ? "CRLF continued OBJ equals plain geometry and metadata" :
                         "LF continued OBJ equals plain geometry and metadata");
        }
        // A trailing marker without another physical line is incomplete.
        if (!Write(wrappedPath,std::string(plain)+" \\\n")) return EXIT_FAILURE;
        const auto incomplete=black::ImportObjMesh(wrappedPath.wstring(),reference,continuationError);
        check(!incomplete && incomplete.error==black::ObjImportError::malformed &&
              incomplete.line==13u && reference.indices.size()==6u,
              "unfinished continuation reports statement start and preserves prior mesh");
    }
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
    if (!Write(mtl / "material two.mtl",
               "newmtl Packed\nmap_Kd \"diffuse color.png\"\n"
               "map_d -imfchan r ../mask\\ file.png\nmap_Ke \"../mask file.png\"\n"
               "map_Pr \"diffuse color.png\"\nmap_Pm ../mask\\ file.png\n") ||
        !Write(asset / "mask file.png",{reinterpret_cast<const char*>(png),sizeof(png)}) ||
        !Write(obj, std::string("mtllib materials/test.mtl \"materials/material two.mtl\"\n") +
            shape + "usemtl Packed\n" + face))
        return EXIT_FAILURE;
    // Previous invalid MTL fixture is no longer needed for these two libraries.
    if (!Write(mtlPath,"newmtl AnUnusedMaterial\nKd .5 .5 .5\n")) return EXIT_FAILURE;
    black::MeshData packed;
    auto packedResult = black::ImportObjMesh(obj.wstring(),packed,error);
    check(packedResult && packed.material &&
          packed.material->baseColor.rgba==std::vector<std::uint8_t>{17,34,51,17} &&
          packed.material->metallicRoughness.rgba==std::vector<std::uint8_t>{255,17,17,255} &&
          packed.material->metallicRoughness.encoding==black::horizon::ColorEncodingV1::Linear &&
          packed.material->emissive.rgba==std::vector<std::uint8_t>{17,34,51,255} &&
          packed.material->emissiveFactor==std::array<float,3>{1.f,1.f,1.f} &&
          packed.material->alphaMode==black::horizon::AlphaModeV1::Blend,
          "combined maps resolve multi-library paths and pack typed channels");
    if (!Write(mtlPath,"newmtl Mismatch\nmap_Pr -clamp on diffuse\\ color.png\n"
                      "map_Pm diffuse\\ color.png\n"))
        return EXIT_FAILURE;
    rejects(prefix + "usemtl Mismatch\n" + face,black::ObjImportError::unsupportedMaterial,
            "incompatible texture wrap cannot be silently merged");
    if (!Write(mtlPath,"newmtl A\nmap_Kd -s 2 -3 1 -o .25 .5 0 diffuse color.png\n"
                      "map_Pr -o .25 .5 -s 2 -3 diffuse color.png\n"
                      "newmtl B\nmap_Kd -s 1 1 -o -.25 .125 diffuse color.png\n") ||
        !Write(obj,prefix+"s 1\nusemtl A\n"+face+"usemtl B\n"+face)) return EXIT_FAILURE;
    black::MeshData transformed;
    auto uvResult=black::ImportObjMesh(obj.wstring(),transformed,error);
    check(uvResult && transformed.vertices.size()==6u && transformed.indices.size()==6u &&
          transformed.triangleMaterialIds==std::vector<std::uint32_t>{0,1},
          "different material UV transform domains split shared vertices");
    if (uvResult && transformed.indices.size()==6u) {
        const std::array<black::MeshTexcoord,6> expected{{{.25f,.5f},{2.25f,.5f},{.25f,3.5f},
                                                          {-.25f,.875f},{.75f,.875f},{-.25f,-.125f}}};
        for (std::size_t i=0;i<expected.size();++i)
            check(transformed.texcoords0[transformed.indices[i]]==expected[i],
                  "UV transform applies in authored V-up space before image-origin flip");
    }
    if (!Write(mtlPath,"newmtl Divergent\nmap_Kd -s 2 2 diffuse color.png\n"
                      "map_Pr diffuse color.png\n")) return EXIT_FAILURE;
    rejects(prefix+"usemtl Divergent\n"+face,black::ObjImportError::unsupportedMaterial,
            "different maps on one material cannot silently lose transforms");
    constexpr std::string_view concave =
        "v 0 0 0\nv 4 0 0\nv 4 4 0\nv 3 4 0\n"
        "v 3 1 0\nv 1 1 0\nv 1 4 0\nv 0 4 0\n";
    for (const bool reverse : {false,true}) {
        if (!Write(obj, std::string(concave) +
                  (reverse ? "f -1 -2 -3 -4 -5 -6 -7 -8\n" : "f 1 2 3 4 5 6 7 8\n")))
            return EXIT_FAILURE;
        black::MeshData polygon;
        auto poly = black::ImportObjMesh(obj.wstring(), polygon, error);
        double doubledArea = 0;
        bool preservesWinding = true;
        for (std::size_t i=0; i+2<polygon.indices.size(); i+=3) {
            const auto& a = polygon.vertices[polygon.indices[i]].position;
            const auto& b = polygon.vertices[polygon.indices[i+1]].position;
            const auto& c = polygon.vertices[polygon.indices[i+2]].position;
            const double area = (b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0]);
            doubledArea += area;
            preservesWinding &= reverse ? area < 0 : area > 0;
        }
        check(poly && polygon.indices.size()==18 && preservesWinding &&
                  doubledArea==(reverse ? -20. : 20.),
              "concave face triangulates without filling its notch in either winding");
        black::MeshData again;
        poly = black::ImportObjMesh(obj.wstring(), again, error);
        check(poly && polygon.indices==again.indices,
              "concave triangulation is deterministic");
    }
    if (!Write(obj, "v 0 0 0\nv 1 0 0\nv 2 0 0\nv 2 1 0\nv 0 1 0\nf 1 2 3 4 5\n"))
        return EXIT_FAILURE;
    black::MeshData collinear;
    auto col = black::ImportObjMesh(obj.wstring(), collinear, error);
    check(col && collinear.indices.size()==9,
          "straight boundary corner remains without emitting zero-area triangles");
    rejects("v 0 0 0\nv 3 3 0\nv 0 2 0\nv 2 0 0\nf 1 2 3 4\n",
            black::ObjImportError::malformed,
            "crossing face with nonzero signed area is rejected");
    rejects("v 0 0 0\nv 1 0 0\nv 2 0 0\nf 1 2 3\n",
            black::ObjImportError::malformed,
            "collinear triangle is rejected");
    rejects("v 0 0 0\nv 3 0 0\nv 2 0 0\nv 3 3 0\nv 0 3 0\nf 1 2 3 4 5\n",
            black::ObjImportError::malformed,
            "adjacent overlapping edges are rejected");
    rejects("v 0 0 0\nv 3 0 0\nv 3 3 0\nv 0 3 0\nf 1 2 3 4 1\n",
            black::ObjImportError::malformed,
            "repeated closing vertex is rejected");
    const auto standalone = asset/"standalone.mtl";
    if (!Write(standalone, "newmtl Zinc\nKd .1 .2 .3\nmap_Kd \"mask file.png\"\n"
                          "newmtl Amber\nPr .47\nd .5\n"))
        return EXIT_FAILURE;
    std::vector<black::ObjMaterialSlotV1> librarySlots;
    auto loaded = black::ImportMtlLibrary(standalone.wstring(),librarySlots,error);
    check(loaded && librarySlots.size()==2u && librarySlots[0].name=="Zinc" &&
          librarySlots[0].asset &&
          librarySlots[0].asset->baseColor.rgba==std::vector<std::uint8_t>{17,34,51,255} &&
          librarySlots[1].name=="Amber" && librarySlots[1].asset &&
          librarySlots[1].asset->roughnessFactor==.47f &&
          librarySlots[1].asset->alphaMode==black::horizon::AlphaModeV1::Blend,
          "standalone MTL loads all declaration-ordered materials and textures without OBJ");
    const auto saved = librarySlots;
    const auto rejectsLibrary = [&](std::string_view contents,std::string_view expected) {
        if (!Write(standalone,contents)) {
            check(false,"write standalone rejection fixture");
            return;
        }
        const auto rejected = !black::ImportMtlLibrary(standalone.wstring(),librarySlots,error);
        check(rejected && error.find(expected)!=std::string::npos &&
              librarySlots.size()==saved.size() &&
              std::equal(librarySlots.begin(),librarySlots.end(),saved.begin(),
                         [](const auto& a,const auto& b) {
                             return a.name==b.name && a.asset==b.asset;
                         }),
              "standalone failure gives a specific error and preserves old library");
    };
    rejectsLibrary("newmtl A\nKd .1 .2 .3\nnewmtl B\nmap_Kd missing.png\n",
                   "map dependency");
    rejectsLibrary("newmtl A\nmap_Kd ../outside.png\n","map dependency");
    rejectsLibrary("newmtl A\nnorm texture.png\n","map dependency");
    rejectsLibrary("newmtl A\nbump texture.png\n","unsupported texture directive bump");
    rejectsLibrary("newmtl A\nmap_Kd -s 2 2 2 texture.png\n","nondefault W");
    rejectsLibrary("newmtl A\nmap_Kd -s 2 2 mask file.png\n","Standalone MTL cannot bake");
    rejectsLibrary("newmtl A\nmap_Kd -s 2 2 mask file.png\nmap_Pr mask file.png\n",
                   "different UV transforms");
    rejectsLibrary("# no definitions\n","no newmtl definitions");
    // Explicit authored RGB normal maps, not scalar height textures.
    constexpr unsigned char normalPng[]={137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,1,0,0,0,1,8,6,0,0,0,31,21,196,137,0,0,0,13,73,68,65,84,120,156,99,104,104,248,255,31,0,6,130,2,255,179,190,81,51,0,0,0,0,73,69,78,68,174,66,96,130};
    constexpr unsigned char alphaPng[]={137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,1,0,0,0,1,8,6,0,0,0,31,21,196,137,0,0,0,13,73,68,65,84,120,156,99,16,84,50,110,0,0,1,149,0,231,107,152,70,56,0,0,0,0,73,69,78,68,174,66,96,130};
    if (!Write(mtl/"normal.png",{reinterpret_cast<const char*>(normalPng),sizeof(normalPng)}) ||
        !Write(mtl/"alpha.png",{reinterpret_cast<const char*>(alphaPng),sizeof(alphaPng)}) ||
        !Write(mtlPath,"newmtl Painted\nnorm -bm .6 -clamp on normal.png\n") ||
        !Write(obj,prefix+"usemtl Painted\n"+face))
        return EXIT_FAILURE;
    black::MeshData normalMesh;
    const auto normalResult=black::ImportObjMesh(obj.wstring(),normalMesh,error);
    check(normalResult && normalMesh.material && normalMesh.material->normalMap.width==1u &&
          normalMesh.material->normalMap.encoding==black::horizon::ColorEncodingV1::Linear &&
          normalMesh.material->normalMap.rgba==std::vector<std::uint8_t>{128,128,255,255} &&
          normalMesh.material->normalScale==.6f &&
          normalMesh.material->normalWrapU==black::horizon::TextureAddressV1::Clamp &&
          normalMesh.material->normalWrapV==black::horizon::TextureAddressV1::Clamp &&
          normalMesh.tangents.size()==3u &&
          std::all_of(normalMesh.tangents.begin(),normalMesh.tangents.end(),[](const auto& tangent) {
              return tangent==black::MeshTangent{1.f,0.f,0.f,-1.f};
          }) && black::ValidateMeshAttributeStreams(normalMesh),
          "normal maps retain linear RGB strength/wrap and generate a handed frame after V flip");

    const std::string mirrored=std::string(library)+
        "v 0 0 0\nv 1 0 0\nv 0 1 0\nv -1 0 0\n"
        "vt 0 0\nvt 1 0\nvt 0 1\ns 1\nusemtl Painted\n"
        "f 1/1 2/2 3/3\nf 1/1 3/3 4/2\n";
    if (!Write(obj,mirrored)) return EXIT_FAILURE;
    const auto mirrorResult=black::ImportObjMesh(obj.wstring(),normalMesh,error);
    bool correctMirror=mirrorResult && normalMesh.vertices.size()==6u &&
                       normalMesh.indices.size()==6u && normalMesh.tangents.size()==6u;
    if (correctMirror) {
        for (std::size_t i=0;i<6u;++i) {
            const auto idx=normalMesh.indices[i];
            const auto& t=normalMesh.tangents[idx];
            const auto& n=normalMesh.normals[idx];
            const float dot=n[0]*t[0]+n[1]*t[1]+n[2]*t[2];
            correctMirror &= std::abs(dot)<1e-6f &&
                std::abs(std::hypot(t[0],t[1],t[2])-1.f)<1e-6f &&
                t[0]==(i<3u?1.f:-1.f) && t[3]==(i<3u?-1.f:1.f);
        }
        correctMirror &= normalMesh.indices[0]!=normalMesh.indices[3] &&
                         normalMesh.indices[2]!=normalMesh.indices[4];
    }
    check(correctMirror && mirrorResult.faceSpans.size()==1u &&
          normalMesh.triangleMaterialIds==std::vector<std::uint32_t>{0,0},
          "mirrored UV islands split only their shared handedness domains without changing material spans");
    black::MeshData repeatMirror;
    const auto repeat=black::ImportObjMesh(obj.wstring(),repeatMirror,error);
    check(repeat && repeatMirror.indices==normalMesh.indices &&
          repeatMirror.tangents==normalMesh.tangents,
          "mirrored tangent splitting is deterministic");

    // Unmapped material slots may have degenerate UVs. They do not sample the
    // normal map but still get a complete finite sidecar.
    if (!Write(mtlPath,"newmtl Painted\nmap_norm normal.png\nnewmtl Plain\nKd .4 .4 .4\n") ||
        !Write(obj, std::string(library)+shape+"s 1\nusemtl Painted\n"+face+
                   "usemtl Plain\nf 1/1 2/1 3/1\n"))
        return EXIT_FAILURE;
    const auto differentMaterials=black::ImportObjMesh(obj.wstring(),normalMesh,error);
    check(differentMaterials && differentMaterials.materialSlots.size()==2u &&
          !normalMesh.material && normalMesh.tangents.size()==normalMesh.vertices.size() &&
          black::ValidateMeshAttributeStreams(normalMesh),
          "a non-normal-mapped material does not require a valid UV differential");

    if (!Write(obj,std::string(library)+shape+"s 1\nusemtl Painted\n"+face+
                   "usemtl Plain\nf 1 2 3\n")) return EXIT_FAILURE;
    const auto missingPlain=black::ImportObjMesh(obj.wstring(),normalMesh,error);
    check(missingPlain && missingPlain.materialSlots.size()==2u &&
          normalMesh.vertices.size()==6u && normalMesh.texcoords0.size()==6u &&
          normalMesh.tangents.size()==6u && black::ValidateMeshAttributeStreams(normalMesh),
          "normal-mapped face has UVs; plain material may omit its UV stream");
    rejects(std::string(library)+shape+"usemtl Painted\n"+face+"f 1 2 3\n",
            black::ObjImportError::unsupportedMaterial,
            "a mapped material rejects any face with missing UVs despite other mapped faces having UVs");

    rejects(std::string(library)+shape+"usemtl Painted\nf 1/1 2/1 3/1\n",
            black::ObjImportError::inconsistentAttributes,
            "degenerate normal-map UVs fail transactionally");
    rejects(std::string(library)+"v 0 0 0\nv 1 0 0\nv 0 1 0\nusemtl Painted\nf 1 2 3\n",
            black::ObjImportError::unsupportedMaterial,
            "normal map requires complete UVs");
    if (!Write(mtlPath,"newmtl Bad\nbump normal.png\n")) return EXIT_FAILURE;
    rejects(prefix+"usemtl Bad\n"+face,black::ObjImportError::unsupportedMaterial,
            "used height map does not silently disappear or masquerade as an RGB normal map");
    if (!Write(mtlPath,"newmtl Bad\nmap_norm -bm -1 normal.png\n")) return EXIT_FAILURE;
    rejects(prefix+"usemtl Bad\n"+face,black::ObjImportError::unsupportedMaterial,
            "invalid normal strength rejected transactionally");
    rejects(std::string(shape)+face+"l 1 2\n",black::ObjImportError::malformed,
            "valid polygon plus unsupported line geometry fails rather than losing part of the model");
    rejects(std::string(shape)+face+"p 1\n",black::ObjImportError::malformed,
            "valid polygon plus unsupported point geometry fails rather than losing part of the model");

    if (!Write(mtlPath,"newmtl Transparent\nmap_Kd alpha.png\n") ||
        !Write(obj,prefix+"usemtl Transparent\n"+face)) return EXIT_FAILURE;
    auto transparent=black::ImportObjMesh(obj.wstring(),normalMesh,error);
    check(transparent && normalMesh.material &&
          normalMesh.material->baseColor.rgba==std::vector<std::uint8_t>{17,34,51,128} &&
          normalMesh.material->alphaMode==black::horizon::AlphaModeV1::Blend,
          "diffuse PNG transparency remains native alpha even without map_d");
    if (!Write(mtlPath,"newmtl Transparent\nmap_Kd alpha.png\nmap_d -imfchan r diffuse\\ color.png\n")) return EXIT_FAILURE;
    transparent=black::ImportObjMesh(obj.wstring(),normalMesh,error);
    check(transparent && normalMesh.material &&
          normalMesh.material->baseColor.rgba==std::vector<std::uint8_t>{17,34,51,9} &&
          normalMesh.material->alphaMode==black::horizon::AlphaModeV1::Blend,
          "map_d multiplies authored diffuse alpha instead of destroying either channel");

    if (!Write(mtlPath,"newmtl Transparent\nmap_d diffuse color.png\n"
                      "map_Pr -imfchan g -mm .25 .5 diffuse color.png\n"
                      "map_Pm -imfchan b diffuse color.png\n")) return EXIT_FAILURE;
    transparent=black::ImportObjMesh(obj.wstring(),normalMesh,error);
    check(transparent && normalMesh.material &&
          normalMesh.material->baseColor.rgba==std::vector<std::uint8_t>{255,255,255,32} &&
          normalMesh.material->metallicRoughness.rgba==std::vector<std::uint8_t>{255,81,51,255},
          "native scalar channel and range selections pack expected data; dissolve defaults to luminance");
    if (!Write(mtlPath,"newmtl Transparent\nmap_Kd alpha.png\n"
                      "map_d -imfchan m alpha.png\n")) return EXIT_FAILURE;
    transparent=black::ImportObjMesh(obj.wstring(),normalMesh,error);
    check(transparent && normalMesh.material &&
          normalMesh.material->baseColor.rgba==std::vector<std::uint8_t>{17,34,51,64},
          "matte channel multiplies diffuse alpha");
    for (const auto invalid : {"map_d -imfchan z alpha.png\n",
                               "map_Kd -imfchan g alpha.png\n",
                               "map_Pr -imfchan g -imfchan b alpha.png\n",
                               "map_Pm -mm 0 nan alpha.png\n",
                               "map_Pm -mm 0 1 -mm 0 1 alpha.png\n"}) {
        if (!Write(mtlPath,std::string("newmtl Transparent\n")+invalid)) return EXIT_FAILURE;
        rejects(prefix+"usemtl Transparent\n"+face,black::ObjImportError::unsupportedMaterial,
                "invalid scalar map option is rejected transactionally");
    }

    if (!Write(standalone,"newmtl NormalLibrary\nmap_normal -clamp off -bm 1.5 \"materials/normal.png\"\n"))
        return EXIT_FAILURE;
    const auto normalLibrary=black::ImportMtlLibrary(standalone.wstring(),librarySlots,error);
    check(normalLibrary && librarySlots.size()==1u && librarySlots[0].asset &&
          librarySlots[0].asset->normalScale==1.5f &&
          librarySlots[0].asset->normalMap.encoding==black::horizon::ColorEncodingV1::Linear &&
          librarySlots[0].asset->normalMap.rgba==std::vector<std::uint8_t>{128,128,255,255},
          "standalone MTL exposes explicit RGB normal map without requiring geometry");
    constexpr std::string_view crease =
        "v 0 0 0\nv 1 0 0\nv 0 1 0\nv 0 0 2\n";
    for (const std::string_view groups : {"", "s off\n", "s 0\n", "s hardA\n"}) {
        const auto second = groups=="s hardA\n" ? "s hardB\n" : "";
        if (!Write(obj,std::string(crease)+std::string(groups)+"f 1 2 3\n"+second+"f 1 4 2\n"))
            return EXIT_FAILURE;
        black::MeshData hard;
        const auto r = black::ImportObjMesh(obj.wstring(),hard,error);
        check(r && hard.vertices.size()==6 && hard.normals.size()==6 &&
              hard.normals[0]==black::MeshNormal{0,0,1} &&
              hard.normals[3]==black::MeshNormal{0,1,0},
              "default/off/zero and different smoothing groups preserve hard creases");
    }
    const auto near = [](float a,float b) { return std::abs(a-b)<.00001f; };
    const auto blended = [&](const black::MeshNormal& n) {
        return near(n[0],0) && near(n[1],2.f/std::sqrt(5.f)) &&
               near(n[2],1.f/std::sqrt(5.f));
    };
    if (!Write(obj,std::string(crease)+"s on\nf 1 2 3\ns 1\nf 1 4 2\n"))
        return EXIT_FAILURE;
    black::MeshData smooth;
    auto sm = black::ImportObjMesh(obj.wstring(),smooth,error);
    check(sm && smooth.vertices.size()==4 && smooth.normals.size()==4 &&
          blended(smooth.normals[0]) && blended(smooth.normals[1]),
          "s on aliases group 1 and blends normals according to original face area");

    if (!Write(obj,std::string(crease)+"vt 0 0\nvt 1 0\nvt 0 1\nvt .5 .5\n"
            "s named\nusemtl A\nf 1/1 2/2 3/3\nusemtl B\nf 1/4 4/3 2/1\n"))
        return EXIT_FAILURE;
    sm=black::ImportObjMesh(obj.wstring(),smooth,error);
    check(sm && smooth.vertices.size()==6 && smooth.texcoords0.size()==6 &&
          smooth.normals.size()==6 && smooth.normals[0]==smooth.normals[3] &&
          smooth.normals[1]==smooth.normals[5] && blended(smooth.normals[0]) &&
          smooth.texcoords0[0]!=smooth.texcoords0[3],
          "UV and material seams do not split the smoothing accumulation");

    if (!Write(obj,std::string(crease)+"s regular\nf 3 2 1\n"))
        return EXIT_FAILURE;
    sm=black::ImportObjMesh(obj.wstring(),smooth,error);
    check(sm && smooth.normals.size()==3 && smooth.normals[0]==black::MeshNormal{0,0,-1},
          "reverse face winding reverses generated normals");

    if (!Write(obj,std::string(crease)+"vn 0 0 2\ns off\nf 1//1 2//1 3//1\nf 1//1 4//1 2//1\n"))
        return EXIT_FAILURE;
    sm=black::ImportObjMesh(obj.wstring(),smooth,error);
    check(sm && smooth.vertices.size()==4 && smooth.normals.size()==4 &&
          smooth.normals[0]==black::MeshNormal{0,0,2},
          "authored normal values and shared indices are preserved without renormalizing");
    // Legitimate faces may have different complete reference formats; only
    // mixed corners inside a face remain outside the supported OBJ subset.
    if (!Write(obj,std::string(crease)+"vn 0 0 2\nf 1//1 2//1 3//1\nf 1 4 2\n"))
        return EXIT_FAILURE;
    sm=black::ImportObjMesh(obj.wstring(),smooth,error);
    check(sm && smooth.vertices.size()==6 && smooth.normals.size()==6 &&
          smooth.normals[0]==black::MeshNormal{0,0,2} &&
          smooth.normals[3]==black::MeshNormal{0,1,0} &&
          black::ValidateMeshAttributeStreams(smooth),
          "authored-first mixed faces preserve authored normals and generate hard normals");
    if (!Write(obj,std::string(crease)+"vn 0 0 2\nf 1 4 2\nf 1//1 2//1 3//1\n"))
        return EXIT_FAILURE;
    sm=black::ImportObjMesh(obj.wstring(),smooth,error);
    check(sm && smooth.vertices.size()==6 && smooth.normals.size()==6 &&
          smooth.normals[0]==black::MeshNormal{0,1,0} &&
          smooth.normals[3]==black::MeshNormal{0,0,2},
          "generated-first faces retain later authored values");
    if (!Write(obj,std::string(crease)+"vn 0 0 2\ns shared\nf 1//1 2//1 3//1\nf 1 2 3\nf 1 4 2\n"))
        return EXIT_FAILURE;
    sm=black::ImportObjMesh(obj.wstring(),smooth,error);
    check(sm && smooth.vertices.size()==7 && smooth.normals.size()==7 &&
          smooth.normals[0]==black::MeshNormal{0,0,2} && blended(smooth.normals[3]) &&
          blended(smooth.normals[4]),
          "generated faces smooth independently of authored-normal domain");
    if (!Write(obj,std::string(crease)+"vt .25 .5\nvt 1 0\nvt 0 1\ns 1\nf 1/1 2/2 3/3\nf 1 4 2\n"))
        return EXIT_FAILURE;
    sm=black::ImportObjMesh(obj.wstring(),smooth,error);
    check(sm && smooth.vertices.size()==6 && smooth.texcoords0.size()==6 &&
          smooth.texcoords0[0]==black::MeshTexcoord{.25f,.5f} &&
          smooth.texcoords0[3]==black::MeshTexcoord{} && blended(smooth.normals[0]) &&
          smooth.normals[0]==smooth.normals[3],
          "mixed UV faces preserve authored UVs, default unused entries and smooth across UV seam");
    if (!Write(obj,std::string(crease)+"vt .25 .5\nvt 1 0\nvt 0 1\ns 1\nf 1 4 2\nf 1/1 2/2 3/3\n"))
        return EXIT_FAILURE;
    sm=black::ImportObjMesh(obj.wstring(),smooth,error);
    check(sm && smooth.vertices.size()==6 && smooth.texcoords0.size()==6 &&
          smooth.texcoords0[0]==black::MeshTexcoord{} &&
          smooth.texcoords0[3]==black::MeshTexcoord{.25f,.5f} &&
          smooth.normals[0]==smooth.normals[3],
          "missing-first UV stream is completed without changing authored values");
    rejects(std::string(crease)+"vn 0 0 1\nf 1//1 2 3//1\n",
            black::ObjImportError::inconsistentAttributes,
            "mixed normal references within a polygon remain transactionally rejected");
    rejects(std::string(crease)+"vt 0 0\nf 1/1 2 3/1\n",
            black::ObjImportError::inconsistentAttributes,
            "mixed UV references within a polygon remain transactionally rejected");
    if (!Write(obj,"v 0 0 0 .25 .5 .75\nv 1 0 0\nv 0 1 0 1\nv 0 0 1\n"
            "o \"Painted face\"\ng Front \"Layer A\"\nf 1 2 3\nf 1 3 4\n"
            "o Back\ng\nf 1 4 2\n")) return EXIT_FAILURE;
    sm=black::ImportObjMesh(obj.wstring(),smooth,error);
    check(sm && smooth.vertices.size()==9 &&
          smooth.vertices[0].color[0]==.25f && smooth.vertices[0].color[1]==.5f &&
          smooth.vertices[0].color[2]==.75f && smooth.vertices[1].color[0]==1.f &&
          smooth.vertices[3].color[0]==.25f,
          "OBJ RGB survives hard-normal vertex splits and uncolored vertices remain white");
    check(sm && sm.objectNames==std::vector<std::string>{"","Painted face","Back"} &&
          sm.groupSets==std::vector<std::vector<std::string>>{{},{"Front","Layer A"}} &&
          sm.faceSpans.size()==2 && sm.faceSpans[0].firstTriangle==0 &&
          sm.faceSpans[0].triangleCount==2 && sm.faceSpans[0].objectIndex==1 &&
          sm.faceSpans[0].groupSetIndex==1 && sm.faceSpans[1].firstTriangle==2 &&
          sm.faceSpans[1].triangleCount==1 && sm.faceSpans[1].objectIndex==2 &&
          sm.faceSpans[1].groupSetIndex==0,
          "named objects and multiple named groups retain compact triangle spans");
    rejects("v 0 0 0 2 0 1\nv 1 0 0\nv 0 1 0\nf 1 2 3\n",
            black::ObjImportError::malformed,
            "out-of-range vertex RGB is rejected rather than silently clamped");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
