#pragma once
#include "skin_deform.h"

namespace black::rhi { class IDevice; enum class Api : std::uint8_t; }

namespace black {
inline constexpr std::size_t kSkinGpuMaxVerticesV1=65'536;
inline constexpr std::size_t kSkinGpuMaxJointsV1=8'192;
// Reusable synchronous diagnostic deformer. The initialized device is borrowed;
// its owner destroys the deformer before resetting or destroying the device.
// Construction, dispatch and destruction are serialized on the owning device
// thread. Same-sized dispatches reuse shader, pipeline and ordered-update buffers.
struct SkinGpuMorphTargetViewV1;
class SkinGpuDeformerV1 {
public:
    explicit SkinGpuDeformerV1(rhi::IDevice& device) noexcept;
    ~SkinGpuDeformerV1();
    SkinGpuDeformerV1(const SkinGpuDeformerV1&)=delete;
    SkinGpuDeformerV1& operator=(const SkinGpuDeformerV1&)=delete;
    bool Deform(const MeshData& bindMesh,std::span<const math::Mat4> palette,
                MeshData& output,std::string& error);
    bool Deform(const MeshData& bindMesh,std::span<const math::Mat4> palette,
                std::span<const SkinGpuMorphTargetViewV1> targets,std::span<const float> weights,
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
// Flat-color native GPU-resident preview lane. Geometry is uploaded once,
// only joint palettes are streamed thereafter, and compute writes the actual
// 24-byte MeshVertex graphics stream on the same queue/device as rasterization.
// No mesh readback or CPU re-upload; verification optionally reads status
// words and final swap chain pixels. This scope is not a PBR/Scene renderer.
// All calls on the owning thread, with device lifetime managed internally.
// Borrowed views; AddMesh copies all deltas into immutable bind storage.
struct SkinGpuMorphTargetViewV1 {
    std::span<const MeshNormal> position,normal,tangent;
};
class SkinGpuResidentRendererV1 {
public:
    SkinGpuResidentRendererV1() noexcept;
    ~SkinGpuResidentRendererV1();
    SkinGpuResidentRendererV1(const SkinGpuResidentRendererV1&)=delete;
    SkinGpuResidentRendererV1& operator=(const SkinGpuResidentRendererV1&)=delete;
    bool Open(void* nativeWindow,unsigned width,unsigned height,rhi::Api backend,
              bool vsync,std::string& error);
    // Bind mesh immutable; subsequent palette count must match initialPalette.
    bool AddMesh(const MeshData& bindMesh,std::span<const math::Mat4> initialPalette,
                 std::string& error);
    bool AddMesh(const MeshData& bindMesh,std::span<const math::Mat4> initialPalette,
                 std::span<const SkinGpuMorphTargetViewV1> morphTargets,std::string& error);
    // One palette per mesh in insertion order. Invalid/ill-conditioned
    // GPU poses get a conspicuous magenta vertex at the bind position; optional
    // verification catches every status (including occluded vertices).
    bool Render(std::span<const std::vector<math::Mat4>> palettes,
                const math::Mat4& viewProjection,std::string& error,
                std::vector<std::uint8_t>* verifyPixels=nullptr);
    // Weights are per mesh, same target order supplied to AddMesh. For
    // unskinned morph-only source, supply a one-joint synthetic skin and
    // its object-to-world matrix, not a CPU-deformed mesh.
    bool Render(std::span<const std::vector<math::Mat4>> palettes,
                std::span<const std::vector<float>> morphWeights,
                const math::Mat4& viewProjection,std::string& error,
                std::vector<std::uint8_t>* verifyPixels=nullptr);
    bool Resize(unsigned width,unsigned height,std::string& error);
private:
    struct State;
    std::unique_ptr<State> state_;
};
}
