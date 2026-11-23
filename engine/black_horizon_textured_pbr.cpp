#include "black_horizon_textured_pbr.h"

#include <algorithm>
#include <cmath>

namespace black::horizon {
namespace {
bool Finite3(const Float3& value) noexcept {
    for (float v : value) if (!std::isfinite(v)) return false;
    return true;
}
bool Normalize(Float3& v) noexcept {
    if (!Finite3(v)) return false;
    const double d = double(v[0])*v[0]+double(v[1])*v[1]+double(v[2])*v[2];
    if (!std::isfinite(d) || !(d>1.0e-12)) return false;
    const double scale=1.0/std::sqrt(d);
    for (auto& x : v) x=static_cast<float>(x*scale);
    return true;
}
bool ValidateMaterial(const TexturedPbrMaterialV1& material) noexcept {
    if (!std::isfinite(material.metallic) || material.metallic<0 ||
        material.metallic>1 ||
        !std::isfinite(material.perceptualRoughness) ||
        material.perceptualRoughness<0.0f ||
        material.perceptualRoughness>1 ||
        !std::isfinite(material.normalScale) ||
        !std::isfinite(material.baseColorAlpha) ||
        material.baseColorAlpha<0.0f || material.baseColorAlpha>1.0f ||
        (material.alphaMode!=AlphaModeV1::Opaque &&
         material.alphaMode!=AlphaModeV1::Mask &&
         material.alphaMode!=AlphaModeV1::Blend) ||
        !std::isfinite(material.alphaCutoff) ||
        material.alphaCutoff<0.0f || material.alphaCutoff>1.0f ||
        !std::isfinite(material.diagnosticEnvironmentWeight) ||
        material.diagnosticEnvironmentWeight<0 ||
        material.diagnosticEnvironmentWeight>16 ||
        !Finite3(material.baseColorFactor) ||
        !Finite3(material.emissiveFactor)) return false;
    for (float x : material.baseColorFactor)
        if (x<0 || x>1) return false;
    for (float x : material.emissiveFactor)
        if (x<0 || x>1) return false;
    return true;
}
}

bool PackTexturedPbrV1(const TexturedPbrMaterialV1& material,
                       const DirectionalLight& light,
                       const Float3& directionToViewer,
                       GpuTexturedPbrV1& out) noexcept {
    if (!ValidateMaterial(material) || !Validate(light)) return false;
    auto view=directionToViewer, direction=light.directionToLight;
    if (!Normalize(view) || !Normalize(direction)) return false;
    GpuTexturedPbrV1 result{};
    for (int i=0;i<3;++i) {
        result.baseFactorMetallic[i]=material.baseColorFactor[i];
        result.directionIntensity[i]=direction[i];
        result.lightRgb[i]=light.color[i];
        result.viewDirection[i]=view[i];
        result.emissiveFactor[i]=material.emissiveFactor[i];
    }
    result.baseFactorMetallic[3]=material.metallic;
    result.roughnessEnvScale[0]=material.perceptualRoughness;
    result.roughnessEnvScale[1]=material.diagnosticEnvironmentWeight;
    result.roughnessEnvScale[2]=material.normalScale;
    result.alphaPolicy[0]=material.baseColorAlpha;
    result.alphaPolicy[1]=material.alphaCutoff;
    result.alphaPolicy[2]=static_cast<float>(
        static_cast<std::uint8_t>(material.alphaMode));
    result.alphaPolicy[3]=material.doubleSided ? 1.0f : 0.0f;
    result.directionIntensity[3]=light.illuminanceLux;
    out=result;
    return true;
}

Float3 EvaluateTexturedPbrV1(const TexturedPbrMaterialV1& material,
                            const DirectionalLight& light,
                            const Float3& directionToViewer,
                            const Float3& normal,
                            const Float3& linearAlbedoTexel,
                            const Float3& environmentRadiance,
                            const Float3& linearEmissiveTexel) noexcept {
    if (!ValidateMaterial(material) || !Finite3(linearAlbedoTexel) ||
        !Finite3(environmentRadiance) || !Finite3(linearEmissiveTexel))
        return {};
    for (int i=0;i<3;++i)
        if (linearAlbedoTexel[i]<0 || linearAlbedoTexel[i]>1 ||
            linearEmissiveTexel[i]<0 || linearEmissiveTexel[i]>1 ||
            environmentRadiance[i]<0) return {};
    Surface surface{};
    surface.metallic=material.metallic;
    surface.roughness=(std::max)(material.perceptualRoughness,0.045f);
    for (int i=0;i<3;++i)
        surface.baseColor[i]=material.baseColorFactor[i]*linearAlbedoTexel[i];
    Float3 result=EvaluateDirect(light,surface,normal,directionToViewer);
    if (!Validate(light)) return {};
    if (material.diagnosticEnvironmentWeight>0) {
        for (int i=0;i<3;++i)
            result[i]+=environmentRadiance[i]*
                material.diagnosticEnvironmentWeight*
                surface.baseColor[i]*(1.0f-material.metallic);
    }
    // Core glTF emissive radiance is independent of direct-light visibility.
    for (int i=0;i<3;++i)
        result[i]+=material.emissiveFactor[i]*linearEmissiveTexel[i];
    return result;
}

bool EvaluateMaterialAlphaV1(const TexturedPbrMaterialV1& material,
                             float sampledBaseAlpha,
                             float& outAlpha,
                             bool& outVisible) noexcept {
    if (!ValidateMaterial(material) || !std::isfinite(sampledBaseAlpha) ||
        sampledBaseAlpha<0.0f || sampledBaseAlpha>1.0f) return false;
    const float combined=std::clamp(
        material.baseColorAlpha*sampledBaseAlpha,0.0f,1.0f);
    float alpha=1.0f;
    bool visible=true;
    switch(material.alphaMode) {
    case AlphaModeV1::Opaque:
        break;
    case AlphaModeV1::Mask:
        visible=combined>=material.alphaCutoff;
        break;
    case AlphaModeV1::Blend:
        alpha=combined;
        break;
    default:
        return false;
    }
    outAlpha=alpha;
    outVisible=visible;
    return true;
}
} // namespace black::horizon
