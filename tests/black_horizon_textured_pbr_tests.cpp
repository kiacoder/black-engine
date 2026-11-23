#include "black_horizon_textured_pbr.h"
#include "black_horizon.h"

#include <array>
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>

int main() {
    using namespace black::horizon;
    int failures=0;
    auto check=[&](bool ok,const char* message) {
        if (!ok){std::cerr<<"FAIL: "<<message<<"\n";++failures;}
    };
    DirectionalLight light{};
    light.directionToLight={0.30f,0.0f,0.9539392f};
    light.color={1.0f,0.9f,0.8f};
    light.illuminanceLux=5.0f;
    const Float3 view{0,0,1};
    const Float3 normal{0,0,1};
    const Float3 texel{.8f,.4f,.15f};
    const Float3 envRadiance{4.0f,1.0f,.25f};

    TexturedPbrMaterialV1 material{};
    material.baseColorFactor={.75f,.5f,1.0f};
    material.metallic=0.0f;
    material.perceptualRoughness=.5f;

    GpuTexturedPbrV1 packed{};
    check(PackTexturedPbrV1(material,light,view,packed),
          "valid material/light/view packed");
    check(sizeof(packed)==256 && packed.baseFactorMetallic[0]==.75f &&
          packed.baseFactorMetallic[3]==0.0f &&
          packed.roughnessEnvScale[0]==.5f &&
          std::abs(packed.directionIntensity[2]-.9539392f)<0.0001f &&
          packed.directionIntensity[3]==5.0f &&
          packed.lightRgb[1]==.9f && packed.viewDirection[2]==1.0f &&
          packed.emissiveFactor[0]==0.0f &&
          packed.alphaPolicy[0]==1.0f &&
          packed.alphaPolicy[1]==0.5f &&
          packed.alphaPolicy[2]==0.0f &&
          packed.alphaPolicy[3]==0.0f,
          "stable 256-byte descriptor ABI, normalized direction and opaque alpha defaults");

    Surface expectedSurface{};
    expectedSurface.baseColor={.6f,.2f,.15f};
    expectedSurface.roughness=.5f;
    expectedSurface.metallic=0;
    const Float3 direct=EvaluateDirect(light,expectedSurface,normal,view);
    const Float3 textured=EvaluateTexturedPbrV1(
        material,light,view,normal,texel,envRadiance);
    for (int i=0;i<3;++i)
        check(std::abs(textured[i]-direct[i])<0.00002f,
              "textured material CPU oracle matches existing direct GGX BRDF");

    material.diagnosticEnvironmentWeight=.5f;
    const Float3 withEnvironment=EvaluateTexturedPbrV1(
        material,light,view,normal,texel,envRadiance);
    for (int i=0;i<3;++i) {
        const float expectedIncrease=envRadiance[i]*.5f*expectedSurface.baseColor[i];
        check(std::abs((withEnvironment[i]-direct[i])-expectedIncrease)<0.00003f,
              "diagnostic radiance explicitly separated from direct GGX BRDF");
    }
    material.metallic=1.0f;
    const Float3 metallic=EvaluateTexturedPbrV1(
        material,light,view,normal,texel,envRadiance);
    material.diagnosticEnvironmentWeight=0;
    const Float3 metalDirect=EvaluateTexturedPbrV1(
        material,light,view,normal,texel,envRadiance);
    for (int i=0;i<3;++i)
        check(std::abs(metallic[i]-metalDirect[i])<0.00003f,
              "metal omits diagnostic diffuse environment energy");
    const Float3 backFacing=EvaluateTexturedPbrV1(
        material,light,view,Float3{0,0,-1},texel,envRadiance);
    check(backFacing==Float3{0,0,0},
          "back-facing surface rejects direct illumination");

    material.emissiveFactor={0.25f,0.5f,1.0f};
    const Float3 emissiveTexel{0.4f,0.2f,0.75f};
    const auto withEmissive=EvaluateTexturedPbrV1(
        material,light,view,Float3{0,0,-1},texel,Float3{0,0,0},
        emissiveTexel);
    check(std::abs(withEmissive[0]-0.10f)<0.00002f &&
          std::abs(withEmissive[1]-0.10f)<0.00002f &&
          std::abs(withEmissive[2]-0.75f)<0.00002f,
          "emissive radiance survives back-facing direct-light rejection");
    check(PackTexturedPbrV1(material,light,view,packed) &&
          packed.emissiveFactor[0]==0.25f &&
          packed.emissiveFactor[1]==0.5f &&
          packed.emissiveFactor[2]==1.0f,
          "core emissive factor packs inside stable 256-byte ABI");
    material.emissiveFactor={0,0,0};

    material.baseColorAlpha=0.25f;
    material.alphaMode=AlphaModeV1::Mask;
    material.alphaCutoff=0.5f;
    material.doubleSided=true;
    check(PackTexturedPbrV1(material,light,view,packed) &&
          packed.alphaPolicy[0]==0.25f &&
          packed.alphaPolicy[1]==0.5f &&
          packed.alphaPolicy[2]==1.0f &&
          packed.alphaPolicy[3]==1.0f,
          "core MASK/cutoff/double-sided policy packs inside stable 256-byte ABI");
    float alpha=0.0f;
    bool visible=true;
    check(EvaluateMaterialAlphaV1(material,1.0f,alpha,visible) &&
          !visible && alpha==1.0f,
          "MASK discards factor*texture alpha below cutoff");
    material.baseColorAlpha=0.5f;
    check(EvaluateMaterialAlphaV1(material,1.0f,alpha,visible) &&
          visible && alpha==1.0f,
          "MASK keeps alpha exactly equal to cutoff");
    material.alphaMode=AlphaModeV1::Blend;
    material.baseColorAlpha=0.5f;
    check(EvaluateMaterialAlphaV1(material,0.5f,alpha,visible) &&
          visible && std::abs(alpha-0.25f)<0.000001f,
          "BLEND oracle preserves straight combined source alpha");
    material.alphaMode=AlphaModeV1::Opaque;
    material.baseColorAlpha=0.1f;
    check(EvaluateMaterialAlphaV1(material,0.2f,alpha,visible) &&
          visible && alpha==1.0f,
          "OPAQUE ignores authored base alpha for coverage");

    material.baseColorAlpha=1.0f;
    material.alphaMode=AlphaModeV1::Opaque;
    material.alphaCutoff=0.5f;
    material.doubleSided=false;
    check(PackTexturedPbrV1(material,light,view,packed),
          "valid all-metal zero-emissive opaque texture pack");

    const GpuTexturedPbrV1 original=packed;
    auto refuses=[&](const TexturedPbrMaterialV1& m,
                     const DirectionalLight& l,const Float3& v,
                     const char* message) {
        check(!PackTexturedPbrV1(m,l,v,packed) &&
              std::memcmp(&packed,&original,sizeof(packed))==0,message);
    };
    material.metallic=-.01f;
    refuses(material,light,view,"negative metal rejected without output mutation");
    material.metallic=0.0f;
    material.perceptualRoughness=0.0f;
    GpuTexturedPbrV1 zeroRoughnessPacked{};
    check(PackTexturedPbrV1(material,light,view,zeroRoughnessPacked) &&
          zeroRoughnessPacked.roughnessEnvScale[0]==0.0f,
          "authored zero roughness factor preserved in GPU parameters");
    Surface floorSurface{};
    floorSurface.baseColor={.6f,.2f,.15f};
    floorSurface.roughness=.045f;
    floorSurface.metallic=0.0f;
    const auto zeroRoughnessExpected=
        EvaluateDirect(light,floorSurface,normal,view);
    const auto zeroRoughnessActual=EvaluateTexturedPbrV1(
        material,light,view,normal,texel,Float3{0,0,0});
    for(int i=0;i<3;++i)
        check(std::abs(zeroRoughnessActual[i]-zeroRoughnessExpected[i])<0.00002f,
              "BRDF applies .045 floor after authored roughness factor");
    material.perceptualRoughness=0.5f;
    material.baseColorFactor[1]=1.1f;
    refuses(material,light,view,"invalid color factor rejected");
    material.baseColorFactor[1]=.5f;
    material.diagnosticEnvironmentWeight=17;
    refuses(material,light,view,"unbounded diagnostic ambient rejected");
    material.diagnosticEnvironmentWeight=0;
    material.emissiveFactor[1]=1.01f;
    refuses(material,light,view,"out-of-range core emissive factor rejected");
    material.emissiveFactor[1]=0.0f;
    material.emissiveFactor[2]=std::numeric_limits<float>::quiet_NaN();
    refuses(material,light,view,"NaN emissive factor rejected");
    material.emissiveFactor[2]=0.0f;
    material.baseColorAlpha=1.01f;
    refuses(material,light,view,"out-of-range base alpha factor rejected");
    material.baseColorAlpha=1.0f;
    material.alphaCutoff=std::numeric_limits<float>::quiet_NaN();
    refuses(material,light,view,"NaN alpha cutoff rejected");
    material.alphaCutoff=0.5f;
    material.alphaMode=static_cast<AlphaModeV1>(7);
    refuses(material,light,view,"invalid alpha mode rejected");
    material.alphaMode=AlphaModeV1::Opaque;
    material.metallic=std::numeric_limits<float>::quiet_NaN();
    refuses(material,light,view,"NaN metallic rejected");
    material.metallic=0;
    refuses(material,light,Float3{0,0,0},"zero-length view rejected");
    refuses(material,light,Float3{0,0,std::numeric_limits<float>::infinity()},
            "infinite view rejected");
    auto badLight=light;
    badLight.illuminanceLux=-1;
    refuses(material,badLight,view,"negative light intensity rejected");
    badLight=light;
    badLight.directionToLight={0,0,0};
    refuses(material,badLight,view,"zero-length light direction rejected");

    if (failures)
        std::cerr<<"H1.0A textured PBR parameter/CPU oracle failures: "
                 <<failures<<"\n";
    else
        std::cout<<"H1.0A textured PBR 256-byte ABI, GGX CPU parity, "
                 "diagnostic environment gating and invalid-input refusal verified\n";
    return failures?1:0;
}
