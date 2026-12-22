#pragma once
#include "skin_deform.h"

namespace black::rhi { class IDevice; }

namespace black {
inline constexpr std::size_t kSkinGpuMaxVerticesV1=65'536;
inline constexpr std::size_t kSkinGpuMaxJointsV1=8'192;
// Reusable synchronous diagnostic deformer. The initialized device must outlive
// the deformer; calls are serialized on the owning device thread. Same-sized
// dispatches reuse shader, pipeline, and buffers on ordered-update backends.
class SkinGpuDeformerV1 {
public:
    explicit SkinGpuDeformerV1(rhi::IDevice& device) noexcept;
    ~SkinGpuDeformerV1();
    SkinGpuDeformerV1(const SkinGpuDeformerV1&)=delete;
    SkinGpuDeformerV1& operator=(const SkinGpuDeformerV1&)=delete;
    bool Deform(const MeshData& bindMesh,std::span<const math::Mat4> palette,
                MeshData& output,std::string& error);
private:
    struct State;
    rhi::IDevice& device_;
    std::unique_ptr<State> state_;
};
// Bounded, synchronous GPU compute and readback. The caller must exclusively
// own an idle D3D12/Vulkan device on this thread (no open command list/pass).
// Does not create a device, fall back silently, or claim render-time skinning.
// The caller can use DeformSkinMeshWorldV1 for unsupported/error paths.
// Palette convention is identical to DeformSkinMeshWorldV1. The input and
// output are unchanged on failure. Precision is ordinary FP32, not bit exact.
bool DeformSkinMeshGpuWorldV1(rhi::IDevice& device,const MeshData& bindMesh,
    std::span<const math::Mat4> palette,MeshData& output,std::string& error);
}
