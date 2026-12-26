#pragma once

#include "black_mesh_hzb.h"
#include "rhi/rhi_device.h"

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace black::mesh {

struct BlackMeshGpuHzbQueryResult {
    BlackMeshHzbVisibility visibility = BlackMeshHzbVisibility::visible;
    std::uint32_t selectedLevel = 0;
};

// Hardware forward-Z HZB builder. Raster depth is copied into a padded GPU
// buffer, then D3D12 copy-compacts or Vulkan compute-compacts level 0 and max-reduces later levels into
// one tight DeviceLocal pyramid buffer matching BlackMeshHzbPyramid layout.
class BlackMeshGpuHzb {
public:
    BlackMeshGpuHzb() = default;
    ~BlackMeshGpuHzb();
    BlackMeshGpuHzb(const BlackMeshGpuHzb&) = delete;
    BlackMeshGpuHzb& operator=(const BlackMeshGpuHzb&) = delete;

    bool Initialize(
        rhi::IDevice& device,
        std::uint32_t width,
        std::uint32_t height,
        bool enableReadback,
        std::string& error);

    void Reset() noexcept;

    // Records depth copy + all reduction levels on an existing command list.
    // The depth texture must be D32 and include CopySource usage. The method
    // transitions it to CopySource; callers can return it to DepthAttachment
    // on the next raster frame.
    bool RecordBuild(
        rhi::CommandListHandle commandList,
        rhi::TextureHandle depth,
        bool captureReadback,
        std::string& error);

    // Valid after the submission containing RecordBuild(capture=true) completes.
    bool ReadbackPyramid(
        std::vector<float>& depths,
        std::string& error) const;

    // Records conservative HZB tests against the current pyramid. The caller
    // must not reuse/update the query storage until the consuming submission
    // fence completes; no implicit CPU wait is introduced.
    bool RecordOcclusionQueries(
        rhi::CommandListHandle commandList,
        std::span<const BlackMeshHzbRect> queries,
        bool captureReadback,
        std::string& error);
    bool ReadbackOcclusionResults(
        std::uint32_t queryCount,
        std::vector<BlackMeshGpuHzbQueryResult>& results,
        std::string& error) const;

    bool Valid() const noexcept { return device_ != nullptr; }
    std::uint32_t Width() const noexcept { return width_; }
    std::uint32_t Height() const noexcept { return height_; }
    std::uint32_t RowPitchBytes() const noexcept { return rowPitchBytes_; }
    std::uint64_t PyramidBytes() const noexcept { return pyramidBytes_; }
    const std::vector<BlackMeshHzbLevel>& Levels() const noexcept {
        return levels_;
    }
    rhi::BufferHandle PyramidBuffer() const noexcept { return pyramidBuffer_; }

private:
    struct BuildDispatch {
        std::uint32_t width = 0;
        std::uint32_t height = 0;
        std::uint32_t paramRecord = 0;
    };

    bool EnsureQueryCapacity(std::uint32_t queryCount, std::string& error);

    rhi::IDevice* device_ = nullptr;
    rhi::BufferHandle depthBuffer_{};
    rhi::BufferHandle paramsBuffer_{};
    rhi::BufferHandle pyramidBuffer_{};
    rhi::BufferHandle readbackBuffer_{};
    // D3D12 driver-stability guard. A tiny readback allocation prevents a
    // reproducible device hang observed when the first depth-copy SRV HZB
    // dispatch follows several atlas instances on some drivers. It is never
    // bound or read; the historical pyramid-sized reserve is retained until
    // large production workloads establish that it is unnecessary.
    rhi::BufferHandle d3d12StabilityGuardBuffer_{};
    rhi::BufferHandle levelMetadataBuffer_{};
    rhi::BufferHandle queryUploadBuffer_{};
    rhi::BufferHandle queryBuffer_{};
    rhi::BufferHandle queryResultBuffer_{};
    rhi::BufferHandle queryReadbackBuffer_{};
    rhi::ShaderHandle shader_{};
    rhi::ShaderHandle queryShader_{};
    rhi::ComputePipelineHandle pipeline_{};
    rhi::ComputePipelineHandle queryPipeline_{};
    std::vector<BlackMeshHzbLevel> levels_;
    std::vector<BuildDispatch> buildDispatches_;
    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    std::uint32_t rowPitchBytes_ = 0;
    std::uint64_t depthBufferBytes_ = 0;
    std::uint64_t paramsStrideBytes_ = 256;
    std::uint64_t paramsBytes_ = 0;
    std::uint64_t pyramidBytes_ = 0;
    std::uint64_t levelMetadataBytes_ = 0;
    std::uint32_t queryCapacity_ = 0;
    std::uint64_t queryBufferBytes_ = 0;
    std::uint64_t queryResultBytes_ = 0;
    bool readbackEnabled_ = false;
};

} // namespace black::mesh
