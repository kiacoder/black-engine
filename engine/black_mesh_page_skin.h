#pragma once
#include "black_mesh_virtual_geometry_runtime.h"
#include <memory>
#include <vector>

namespace black::mesh {
// GPU-produced, draw-ready page with a conservative posed interval.
// Source index/UV handles are borrowed from the runtime: the caller keeps
// each source page protected until the draw fence completes. The result owns
// its deformed streams, optional copied UVs and indirect argument buffer.
class BlackMeshDeformedResidentBatch {
public:
    explicit BlackMeshDeformedResidentBatch(rhi::IDevice& device) noexcept : device_(&device) {}
    ~BlackMeshDeformedResidentBatch();
    BlackMeshDeformedResidentBatch(const BlackMeshDeformedResidentBatch&)=delete;
    BlackMeshDeformedResidentBatch& operator=(const BlackMeshDeformedResidentBatch&)=delete;
    BlackMeshResidentDrawBatch source;
    rhi::BufferHandle vertices{},normals{},tangents{},texcoords{},arguments{};
    std::array<float,3> posedMin{},posedMax{};
    // Absent tangents bind a distinct, minimal storage-only UAV. It is
    // never written by the shader or exposed as a drawable tangent stream.
    rhi::BufferHandle unusedTangentUav{};
    std::uint64_t vertexBytes=0,normalBytes=0,tangentBytes=0;
    std::uint64_t TangentStorageBytes() const noexcept {
        return tangentBytes?tangentBytes:(unusedTangentUav?sizeof(MeshTangent):0u);
    }
    bool ownsTexcoords=false;
    // The renderer sets its material/pipeline/constants and calls this inside
    // the render pass. Deformed positions, original R32 indices and the
    // selected cluster offsets are bound; no bind-pose vertex fallback.
    bool RecordDraws(rhi::CommandListHandle command,bool materialStreams=false) const;
private:
    rhi::IDevice* device_=nullptr;
};

// Bounded synchronous integration: repack actual GPU-resident page streams
// with compute, dispatch the shared Scene skin shader, verify all GPU status
// words, and publish draw-ready buffers only after their completion fences.
// Not a CPU vertex upload. Device and source runtime must outlive the result.
class BlackMeshPageSkinDeformerV1 {
public:
    explicit BlackMeshPageSkinDeformerV1(rhi::IDevice& device) noexcept;
    ~BlackMeshPageSkinDeformerV1();
    BlackMeshPageSkinDeformerV1(const BlackMeshPageSkinDeformerV1&)=delete;
    BlackMeshPageSkinDeformerV1& operator=(const BlackMeshPageSkinDeformerV1&)=delete;
    // Counts only fully allocated scratch sets and successfully reused sets;
    // each set contains four buffers that never escape in a draw result.
    struct ScratchDiagnosticsV1 {
        std::uint64_t setsAllocated=0, successfulReuses=0;
    };
    ScratchDiagnosticsV1 ScratchDiagnostics() const noexcept {return scratchDiagnostics_;}
    // At most four pages per submission: separate metadata, palette, status
    // and packed scratch per page. The existing vertex cap also bounds the
    // retained scratch memory. No result is published until all chunks pass.
    static constexpr std::size_t kPagesPerSubmissionV1=4;
    bool Deform(const BlackMeshResidentDrawBatch& source,
                std::span<const math::Mat4> palette,
                std::unique_ptr<BlackMeshDeformedResidentBatch>& output,std::string& error);
    bool DeformMany(std::span<const BlackMeshResidentDrawBatch> sources,
                    std::span<const math::Mat4> palette,
                    std::vector<std::unique_ptr<BlackMeshDeformedResidentBatch>>& output,
                    std::string& error);
private:
    struct State;
    rhi::IDevice& device_;
    std::unique_ptr<State> state_;
    ScratchDiagnosticsV1 scratchDiagnostics_{};
};
}
