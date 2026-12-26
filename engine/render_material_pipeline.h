#pragma once
#include "rhi/rhi_types.h"
#include <array>
#include <cstdint>

namespace black::render {
enum class MaterialPipelineFamilyV1 : std::uint8_t { Textured,NormalMapped,Emissive,EmissiveNormalMapped };
struct MaterialRasterKeyV1 {
    std::uint32_t key=0;
    std::uint8_t samplerMode=0;
    bool normalMapped=false,emissive=false,rasterReflected=false;
};
// Only sampler axes used by a family participate. Double-sided pipelines
// share both world parities because culling is disabled.
inline constexpr MaterialRasterKeyV1 MakeMaterialRasterKeyV1(
    MaterialPipelineFamilyV1 family,std::uint8_t mode,bool doubleSided,bool reflected,
    bool blend,std::uint32_t anisotropy=1) noexcept {
    using F=MaterialPipelineFamilyV1;
    const bool normal=family==F::NormalMapped||family==F::EmissiveNormalMapped;
    const bool emissive=family==F::Emissive||family==F::EmissiveNormalMapped;
    if(family==F::Textured)mode&=15u;
    else if(family==F::NormalMapped)mode&=63u;
    else if(family==F::Emissive)mode=static_cast<std::uint8_t>((mode&0x0fu)|((mode>>2u)&0x30u));
    const bool rasterReflected=!doubleSided&&reflected;
    const std::uint32_t key=std::uint32_t(mode)|(std::uint32_t(family)<<8u)|
        (doubleSided?(1u<<10u):0u)|(rasterReflected?(1u<<11u):0u)|
        (blend?(1u<<12u):0u)|(anisotropy<<13u);
    return {key,mode,normal,emissive,rasterReflected};
}
struct MaterialBindingPlanV1 {
    std::array<rhi::GraphicsResourceBindingV1,13> bindings{};
    std::uint32_t count=0;
    constexpr rhi::GraphicsResourceLayoutV1 Layout() const noexcept {return {1,bindings.data(),count};}
};
// Build only on a pipeline-cache miss; the plan owns its binding memory and
// Layout() is a borrowed synchronous CreatePipeline view.
inline constexpr MaterialBindingPlanV1 BuildMaterialBindingPlanV1(
    MaterialRasterKeyV1 plan,bool localLight,bool sunShadow,bool pointShadow,
    std::uint32_t anisotropy=1) noexcept {
    using K=rhi::GraphicsResourceKindV1;
    using A=rhi::GraphicsTextureAddressV1;
    using S=rhi::GraphicsResourceStageV1;
    MaterialBindingPlanV1 out{};
    auto& bindings=out.bindings;auto& count=out.count;
    auto texture=[&](std::uint32_t binding,std::uint32_t mode){
        bindings[count++]={binding,K::SampledTexture2D,S::Fragment,
            mode&1u?A::Repeat:A::Clamp,mode&2u?A::Repeat:A::Clamp,anisotropy};
    };
    texture(3,plan.samplerMode&3u);texture(4,(plan.samplerMode>>2u)&3u);
    bindings[count++]={5,K::UniformBuffer,S::Fragment};
    if(plan.normalMapped)texture(6,(plan.samplerMode>>4u)&3u);
    bindings[count++]={7,K::SampledTextureCube,S::Fragment};
    if(plan.emissive)texture(8,(plan.samplerMode>>(plan.normalMapped?6u:4u))&3u);
    bindings[count++]={9,K::UniformBuffer,S::Fragment};
    if(localLight){bindings[count++]={10,K::ReadOnlyStorageBuffer};bindings[count++]={11,K::ReadOnlyStorageBuffer};}
    if(sunShadow){bindings[count++]={12,K::SampledTexture2D};bindings[count++]={13,K::UniformBuffer};}
    if(pointShadow){bindings[count++]={14,K::SampledTexture2D};bindings[count++]={15,K::ReadOnlyStorageBuffer};}
    return out;
}
} // namespace black::render
