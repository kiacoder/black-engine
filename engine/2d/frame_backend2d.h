#pragma once
#include "reference_raster2d.h"

namespace black::two_d {
// The existing CPU reference semantics are the parity target, not a feature subset.
// A native GPU adapter must implement all advertised bits and return RGBA8 readback.
enum class FrameBackendKind2D { cpu, gpu };
enum class FrameBackendPolicy2D { cpu_only, gpu_required, gpu_preferred };
enum class FrameFallback2D { none, gpu_unavailable, gpu_missing_features };
enum FrameFeature2D : std::uint32_t {
    frame_flat=1u<<0, frame_texture=1u<<1, frame_nearest=1u<<2,
    frame_linear=1u<<3, frame_clip=1u<<4, frame_opaque=1u<<5,
    frame_alpha=1u<<6, frame_additive=1u<<7
};
inline constexpr std::uint32_t frame_all_features_2d=0xffu;
struct FrameCapabilities2D {
    bool available=false;
    std::uint32_t features=0;
    std::uint32_t max_width=0,max_height=0;
    bool supports(std::uint32_t required,std::uint32_t width,std::uint32_t height) const noexcept {
        return available && (features&required)==required && width<=max_width && height<=max_height;
    }
};
class FrameBackend2D {
public:
    virtual ~FrameBackend2D()=default;
    virtual FrameBackendKind2D kind() const noexcept=0;
    virtual FrameCapabilities2D capabilities() const noexcept=0;
    // Synchronous contract: read the initial pixels, preserve untouched pixels,
    // execute ordered draws, return the complete RGBA8 result or throw.
    // No implicit CPU substitution inside a GPU adapter.
    virtual void render(ReferenceImage2D& target,const Prepared2D& draws,
                        const TextureStore2D* textures,ReferenceRenderBudget2D budget)=0;
};
class CpuFrameBackend2D final : public FrameBackend2D {
public:
    FrameBackendKind2D kind() const noexcept override {return FrameBackendKind2D::cpu;}
    FrameCapabilities2D capabilities() const noexcept override {return {true,frame_all_features_2d,4096,4096};}
    void render(ReferenceImage2D& target,const Prepared2D& draws,const TextureStore2D* textures,
                ReferenceRenderBudget2D budget) override {
        render_reference_2d(target,draws,textures,budget);
    }
};
inline std::uint32_t required_frame_features_2d(const Prepared2D& prepared) noexcept {
    std::uint32_t features=frame_flat;
    for(const auto& batch:prepared.batches) {
        if(batch.clip) features|=frame_clip;
        if(batch.material.texture) {
            features|=frame_texture;
            features|=batch.material.filter==Filter2D::nearest?frame_nearest:frame_linear;
        }
        switch(batch.material.blend) {
        case Blend2D::opaque: features|=frame_opaque; break;
        case Blend2D::alpha: features|=frame_alpha; break;
        case Blend2D::additive: features|=frame_additive; break;
        }
    }
    return features;
}
struct FrameDispatchResult2D {
    FrameBackendKind2D backend=FrameBackendKind2D::cpu;
    FrameFallback2D fallback=FrameFallback2D::none;
    std::uint32_t required_features=0;
};
// Shared validated, bounded readback path. CPU-only uses the same original renderer.
// No runtime-error fallback: a selected backend failure is observable and leaves target intact.
inline FrameDispatchResult2D dispatch_frame_2d(ReferenceImage2D& target,const Prepared2D& prepared,
    FrameBackendPolicy2D policy=FrameBackendPolicy2D::cpu_only,FrameBackend2D* gpu=nullptr,
    const TextureStore2D* textures=nullptr,ReferenceRenderBudget2D budget={}) {
    if(policy!=FrameBackendPolicy2D::cpu_only&&policy!=FrameBackendPolicy2D::gpu_required&&
       policy!=FrameBackendPolicy2D::gpu_preferred)
        throw std::invalid_argument("invalid frame backend policy");
    if(gpu&&gpu->kind()!=FrameBackendKind2D::gpu)
        throw std::invalid_argument("GPU adapter has wrong backend kind");
    validate_reference_frame_2d(target,prepared,textures,budget);
    FrameDispatchResult2D result;
    result.required_features=required_frame_features_2d(prepared);
    CpuFrameBackend2D cpu;
    FrameBackend2D* selected=&cpu;
    if(policy!=FrameBackendPolicy2D::cpu_only) {
        const auto caps=gpu?gpu->capabilities():FrameCapabilities2D{};
        if(caps.supports(result.required_features,target.width(),target.height())) {
            selected=gpu;
            result.backend=FrameBackendKind2D::gpu;
        } else {
            if(policy==FrameBackendPolicy2D::gpu_required)
                throw std::runtime_error("required GPU frame capability unavailable");
            result.fallback=caps.available?FrameFallback2D::gpu_missing_features:FrameFallback2D::gpu_unavailable;
        }
    }
    auto staged=target;
    selected->render(staged,prepared,textures,budget);
    if(!staged.valid()||staged.width()!=target.width()||staged.height()!=target.height())
        throw std::runtime_error("backend returned invalid frame extent");
    target=std::move(staged);
    return result;
}
} // namespace black::two_d
