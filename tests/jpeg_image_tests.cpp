#include "jpeg_image.h"
#include "asset_import.h"
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>

int main() {
    namespace fs=std::filesystem;
    const auto root=fs::path(BLACK_ENGINE_SOURCE_DIR)/"tests/assets/jpeg";
    std::string error;
    black::DecodedImageRgba8V1 decoded;
    auto read=[](const fs::path& file) {
        std::ifstream in(file,std::ios::binary);
        return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in),{});
    };
    for(const auto* name:{"baseline.jpg","progressive.jpg"}) {
        const auto bytes=read(root/name);
        if(!black::DecodeJpegRgba8V1(bytes,decoded,error)) {
            std::cerr<<name<<": "<<error<<'\n';return EXIT_FAILURE;
        }
        if(decoded.width!=16||decoded.height!=8||decoded.rgba.size()!=16*8*4) return EXIT_FAILURE;
        const auto* left=decoded.rgba.data()+(4*16+3)*4;
        const auto* right=decoded.rgba.data()+(4*16+12)*4;
        if(left[0]<215||left[1]>40||left[2]>50||left[3]!=255||
           right[0]>30||right[1]<200||right[2]<50||right[3]!=255)
            return EXIT_FAILURE;
    }
    const auto gray=read(root/"gray.jpg");
    if(!black::DecodeAssetImageRgba8V1(gray,decoded,error)||decoded.width!=4||
       decoded.height!=4||decoded.rgba[0]!=128||decoded.rgba[1]!=128||
       decoded.rgba[2]!=128||decoded.rgba[3]!=255) return EXIT_FAILURE;
    const auto saved=decoded.rgba;
    auto truncated=read(root/"progressive.jpg");truncated.resize(truncated.size()/2);
    if(black::DecodeJpegRgba8V1(truncated,decoded,error)||decoded.rgba!=saved) return EXIT_FAILURE;
    for(const auto* name:{"textured.glb","textured.gltf","textured.obj","textured.fbx"}) {
        black::MeshData mesh;
        if(!black::ImportStaticAsset((root/name).wstring(),mesh,error)||!mesh.material||
            mesh.material->baseColor.width!=16||mesh.material->baseColor.height!=8) {
            std::cerr<<name<<": "<<error<<'\n';return EXIT_FAILURE;
        }
    }
    std::vector<black::ObjMaterialSlotV1> materials;
    if(!black::ImportMtlLibrary((root/"textured.mtl").wstring(),materials,error)||
       materials.size()!=1||!materials[0].asset||materials[0].asset->baseColor.width!=16)
        return EXIT_FAILURE;
    std::cout<<"JPEG baseline, progressive, grayscale, truncation and GLB/glTF/OBJ/MTL/FBX ingress: PASS\n";
    return EXIT_SUCCESS;
}
