#include "material_asset.h"
#include "scene.h"

#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <memory>
#include <vector>

int main() {
    using namespace black;
    using namespace black::horizon;
    unsigned failures=0;
    auto check=[&](bool condition,const char* message) {
        if(!condition){std::cerr<<"FAIL: "<<message<<"\n";++failures;}
    };
    auto close=[](float a,float b,float tolerance=.00015f) {
        return std::abs(a-b)<tolerance;
    };
    MaterialAssetV1 material{};
    check(ValidateMaterialAssetV1(material),"untextured material defaults valid");
    std::array<float,4> sampled{};
    check(SampleMaterialImageLinearV1(material,.25f,.75f,sampled) &&
          sampled==std::array<float,4>{1,1,1,1},
          "untextured asset samples white in linear space");

    material.baseColor.width=2;
    material.baseColor.height=1;
    material.baseColor.encoding=ColorEncodingV1::SRGB;
    material.baseColor.rgba={0,0,0,0,255,255,255,255};
    material.wrapU=TextureAddressV1::Clamp;
    material.wrapV=TextureAddressV1::Clamp;
    check(ValidateMaterialAssetV1(material),"2x1 sRGB image validated");
    check(SampleMaterialImageLinearV1(material,.25f,.5f,sampled) &&
          close(sampled[0],0) && close(sampled[3],0),
          "left sRGB sample is black with zero alpha");
    check(SampleMaterialImageLinearV1(material,.75f,.5f,sampled) &&
          close(sampled[0],1) && close(sampled[3],1),
          "right sRGB sample is white with opaque alpha");
    check(SampleMaterialImageLinearV1(material,.5f,.5f,sampled) &&
          close(sampled[0],.5f) && close(sampled[1],.5f) &&
          close(sampled[3],.5f),
          "sRGB texel decoding occurs before bilinear filtering");

    material.baseColor.rgba={128,64,32,0,128,64,32,255};
    check(SampleMaterialImageLinearV1(material,.5f,.5f,sampled) &&
          close(sampled[0],.2158605f) &&
          close(sampled[1],.0512695f) &&
          close(sampled[2],.0144438f) &&
          close(sampled[3],.5f),
          "sRGB transfer and alpha-linear filtering correct");
    material.baseColor.encoding=ColorEncodingV1::Linear;
    check(SampleMaterialImageLinearV1(material,.5f,.5f,sampled) &&
          close(sampled[0],128.f/255) &&
          close(sampled[1],64.f/255) &&
          close(sampled[2],32.f/255),
          "explicit linear texture does not undergo accidental sRGB decode");

    material.baseColor.encoding=ColorEncodingV1::SRGB;
    material.baseColorFactor={.5f,.25f,1.0f,.75f};
    check(SampleMaterialImageLinearV1(material,.5f,.5f,sampled) &&
          close(sampled[0],.2158605f*.5f) &&
          close(sampled[1],.0512695f*.25f) &&
          close(sampled[3],.375f),
          "linear base-factor multiply occurs after texture decoding/filtering");
    material.wrapU=TextureAddressV1::Repeat;
    check(SampleMaterialImageLinearV1(material,1.5f,.5f,sampled),
          "repeat wrap handles UV >1");
    const auto previous=sampled;
    check(!SampleMaterialImageLinearV1(material,
        std::numeric_limits<float>::quiet_NaN(),.5f,sampled) &&
        sampled==previous,"NaN UV fails without output mutation");
    check(!SampleMaterialImageLinearV1(material,1.0e30f,.5f,sampled) &&
          sampled==previous,"extreme UV rejected before index conversion");

    // H1.0B.6: authored base-color mips are deterministic CPU bytes. sRGB
    // RGB must be decoded before filtering, while alpha remains linear.
    MaterialImageRgba8V1 mipImage{};
    mipImage.width=2;mipImage.height=2;mipImage.encoding=ColorEncodingV1::SRGB;
    mipImage.rgba={
        0,0,0,0,       255,255,255,255,
        0,0,0,255,     255,255,255,255};
    std::vector<MaterialMipLevelRgba8V1> mips;
    check(BuildMaterialMipChainRgba8V1(mipImage,mips) && mips.size()==2 &&
          mips[0].width==2 && mips[0].height==2 &&
          mips[1].width==1 && mips[1].height==1 &&
          std::abs(int(mips[1].rgba[0])-188)<=1 &&
          std::abs(int(mips[1].rgba[1])-188)<=1 &&
          std::abs(int(mips[1].rgba[2])-188)<=1 &&
          std::abs(int(mips[1].rgba[3])-191)<=1,
          "sRGB mip filtering is linear-light and alpha-linear");
    mipImage.encoding=ColorEncodingV1::Linear;
    check(BuildMaterialMipChainRgba8V1(mipImage,mips) && mips.size()==2 &&
          std::abs(int(mips[1].rgba[0])-128)<=1,
          "linear mip filtering does not apply sRGB encoding");
    mipImage.width=3;mipImage.height=1;mipImage.encoding=ColorEncodingV1::Linear;
    mipImage.rgba={0,0,0,255, 0,0,0,255, 255,0,0,255};
    check(BuildMaterialMipChainRgba8V1(mipImage,mips) && mips.size()==2 &&
          mips[1].rgba[0]==85,
          "odd-size mip area filter includes the complete source footprint");
    MaterialImageRgba8V1 badMipImage=mipImage;
    badMipImage.rgba.pop_back();
    mips={{7,9,{1,2,3,4}}};
    check(!BuildMaterialMipChainRgba8V1(badMipImage,mips) &&
          mips.size()==1 && mips[0].width==7 && mips[0].height==9,
          "invalid mip source fails without output mutation");

    // H1.0D.3: normal-map mips average decoded unit directions then
    // renormalize; treating RGB as ordinary linear color would be wrong.
    MaterialImageRgba8V1 normalMip{};
    normalMip.width=2;normalMip.height=2;
    normalMip.encoding=ColorEncodingV1::Linear;
    normalMip.rgba={
        255,128,128,0,   128,255,128,255,
        128,128,255,255, 128,128,255,255};
    check(BuildNormalMapMipChainRgba8V1(normalMip,mips) &&
          mips.size()==2 && mips[1].width==1 && mips[1].height==1 &&
          std::abs(int(mips[1].rgba[0])-180)<=1 &&
          std::abs(int(mips[1].rgba[1])-180)<=1 &&
          std::abs(int(mips[1].rgba[2])-231)<=1 &&
          std::abs(int(mips[1].rgba[3])-191)<=1,
          "normal-map mip averages unit vectors, renormalizes and keeps alpha linear");
    const auto nx=double(mips[1].rgba[0])/127.5-1.0;
    const auto ny=double(mips[1].rgba[1])/127.5-1.0;
    const auto nz=double(mips[1].rgba[2])/127.5-1.0;
    check(std::abs(std::sqrt(nx*nx+ny*ny+nz*nz)-1.0)<0.01,
          "generated normal-map mip remains approximately unit length after RGBA8 encoding");
    normalMip.rgba={
        255,128,128,255, 0,127,127,255,
        128,255,128,255, 127,0,127,255};
    check(BuildNormalMapMipChainRgba8V1(normalMip,mips) &&
          mips[1].rgba[0]==128 && mips[1].rgba[1]==128 &&
          mips[1].rgba[2]==255,
          "fully cancelling normal footprint deterministically falls back to +Z");
    normalMip.encoding=ColorEncodingV1::SRGB;
    mips={{7,9,{1,2,3,4}}};
    check(!BuildNormalMapMipChainRgba8V1(normalMip,mips) &&
          mips.size()==1 && mips[0].width==7,
          "normal-map mip builder rejects sRGB input transactionally");

    // Scene owns immutable mesh + material through the same shared owner,
    // retaining the existing 24-byte vertex ABI and TEXCOORD_0 sidecar.
    auto mesh=std::make_shared<MeshData>();
    mesh->vertices.resize(3);
    mesh->indices={0,1,2};
    mesh->normals.resize(3,MeshNormal{0,0,1});
    mesh->texcoords0={{0,0},{1,0},{0,1}};
    mesh->material=std::make_shared<const MaterialAssetV1>(material);
    check(Scene::ValidateMeshData(*mesh),"authored UV/material mesh valid");
    Scene scene;
    const auto handle=scene.Add({mesh});
    check(static_cast<bool>(handle) &&
          scene.GetMesh(handle)->material==mesh->material,
          "Scene preserves immutable per-mesh material owner");

    MaterialAssetV1 normalMaterial=material;
    normalMaterial.normalMap.width=1;
    normalMaterial.normalMap.height=1;
    normalMaterial.normalMap.encoding=ColorEncodingV1::Linear;
    normalMaterial.normalMap.rgba={128,128,255,255};
    normalMaterial.normalWrapU=TextureAddressV1::Clamp;
    normalMaterial.normalWrapV=TextureAddressV1::Repeat;
    normalMaterial.normalScale=-2.0f;
    check(ValidateMaterialAssetV1(normalMaterial),
          "linear normal map and signed finite scale are valid");
    MaterialAssetV1 invalidNormal=normalMaterial;
    invalidNormal.normalMap.encoding=ColorEncodingV1::SRGB;
    check(!ValidateMaterialAssetV1(invalidNormal),
          "normal map cannot be mislabeled sRGB");
    invalidNormal=normalMaterial;
    invalidNormal.normalScale=std::numeric_limits<float>::infinity();
    check(!ValidateMaterialAssetV1(invalidNormal),
          "nonfinite normal scale rejected");

    MaterialAssetV1 emissiveMaterial=material;
    emissiveMaterial.emissiveFactor={0.25f,0.5f,1.0f};
    emissiveMaterial.emissive.width=1;
    emissiveMaterial.emissive.height=1;
    emissiveMaterial.emissive.encoding=ColorEncodingV1::SRGB;
    emissiveMaterial.emissive.rgba={200,100,50,17};
    emissiveMaterial.emissiveWrapU=TextureAddressV1::Clamp;
    emissiveMaterial.emissiveWrapV=TextureAddressV1::Repeat;
    check(ValidateMaterialAssetV1(emissiveMaterial),
          "core glTF emissive factor + sRGB emissive texture are valid");
    MaterialAssetV1 invalidEmissive=emissiveMaterial;
    invalidEmissive.emissive.encoding=ColorEncodingV1::Linear;
    check(!ValidateMaterialAssetV1(invalidEmissive),
          "emissive texture cannot be mislabeled linear");
    invalidEmissive=emissiveMaterial;
    invalidEmissive.emissiveFactor[1]=1.01f;
    check(!ValidateMaterialAssetV1(invalidEmissive),
          "core emissiveFactor above one rejected without strength extension");
    invalidEmissive=emissiveMaterial;
    invalidEmissive.emissiveFactor[2]=
        std::numeric_limits<float>::quiet_NaN();
    check(!ValidateMaterialAssetV1(invalidEmissive),
          "nonfinite emissiveFactor rejected");

    MaterialAssetV1 alphaMaterial=material;
    alphaMaterial.alphaMode=AlphaModeV1::Mask;
    alphaMaterial.alphaCutoff=0.375f;
    alphaMaterial.doubleSided=true;
    check(ValidateMaterialAssetV1(alphaMaterial),
          "MASK alpha cutoff and double-sided metadata are valid");
    alphaMaterial.alphaMode=AlphaModeV1::Blend;
    check(ValidateMaterialAssetV1(alphaMaterial),
          "BLEND alpha mode is valid in immutable material contract");
    MaterialAssetV1 invalidAlpha=alphaMaterial;
    invalidAlpha.alphaMode=static_cast<AlphaModeV1>(99);
    check(!ValidateMaterialAssetV1(invalidAlpha),
          "unknown alpha mode rejected");
    invalidAlpha=alphaMaterial;
    invalidAlpha.alphaCutoff=1.01f;
    check(!ValidateMaterialAssetV1(invalidAlpha),
          "alpha cutoff above one rejected");
    invalidAlpha=alphaMaterial;
    invalidAlpha.alphaCutoff=
        std::numeric_limits<float>::quiet_NaN();
    check(!ValidateMaterialAssetV1(invalidAlpha),
          "nonfinite alpha cutoff rejected");

    auto normalMappedMesh=std::make_shared<MeshData>(*mesh);
    normalMappedMesh->material=
        std::make_shared<const MaterialAssetV1>(normalMaterial);
    check(!Scene::ValidateMeshData(*normalMappedMesh),
          "normal map requires authored tangent sidecar in current D.1 path");
    normalMappedMesh->tangents.resize(3,MeshTangent{1,0,0,1});
    check(Scene::ValidateMeshData(*normalMappedMesh),
          "normal map accepts aligned normal/tangent/UV0 basis");

    MaterialAssetV1 invalid=material;
    invalid.baseColor.rgba.pop_back();
    check(!ValidateMaterialAssetV1(invalid),"truncated pixel asset rejected");
    auto badMesh=std::make_shared<MeshData>(*mesh);
    badMesh->material=std::make_shared<const MaterialAssetV1>(invalid);
    check(!Scene::ValidateMeshData(*badMesh) && !scene.Add({badMesh}),
          "Scene rejects invalid material assets");
    invalid=material;
    invalid.metallicFactor=std::numeric_limits<float>::infinity();
    check(!ValidateMaterialAssetV1(invalid),"nonfinite metalness rejected");
    invalid=material;
    invalid.baseColor.width=16384;
    check(!ValidateMaterialAssetV1(invalid),"oversized/truncated image rejected");
    invalid=material;
    invalid.roughnessFactor=0.0f;
    check(ValidateMaterialAssetV1(invalid),"authored zero roughness remains valid for glTF");
    invalid.roughnessFactor=-.01f;
    check(!ValidateMaterialAssetV1(invalid),"negative roughness rejected");
    badMesh=std::make_shared<MeshData>(*mesh);
    badMesh->texcoords0.pop_back();
    check(!Scene::ValidateMeshData(*badMesh),
          "UV0 stream must remain exactly vertex-aligned");

    if(failures)
        std::cerr<<"H1.0B material asset contract: "<<failures
                 <<" failure(s)\n";
    else
        std::cout<<"H1.0B material assets: sRGB-to-linear, bilinear-before-factor, "
                 "UV bounds, ownership and fail-closed Scene validation PASS\n";
    return failures?1:0;
}
