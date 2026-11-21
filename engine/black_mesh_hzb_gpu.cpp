#include "black_mesh_hzb_gpu.h"

#include "shaders/black_mesh_topdown_sources.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
#include <utility>

namespace black::mesh {
namespace {

bool CheckedMul(
    std::uint64_t a,
    std::uint64_t b,
    std::uint64_t& out) noexcept {
    if (a != 0u && b > (std::numeric_limits<std::uint64_t>::max)() / a)
        return false;
    out = a * b;
    return true;
}

bool CheckedAdd(
    std::uint64_t a,
    std::uint64_t b,
    std::uint64_t& out) noexcept {
    if (b > (std::numeric_limits<std::uint64_t>::max)() - a)
        return false;
    out = a + b;
    return true;
}

} // namespace

BlackMeshGpuHzb::~BlackMeshGpuHzb() { Reset(); }

bool BlackMeshGpuHzb::Initialize(
    rhi::IDevice& device,
    std::uint32_t width,
    std::uint32_t height,
    bool enableReadback,
    std::string& error) {
    Reset();
    if (!width || !height || !device.SupportsCompute() ||
        !device.SupportsStorageBuffers()) {
        error = "GPU HZB requires nonzero extent and native compute/storage support";
        return false;
    }
    if (device.Api() != rhi::Api::Direct3D &&
        device.Api() != rhi::Api::Vulkan) {
        error = "GPU HZB currently supports D3D12/Vulkan only";
        return false;
    }
    // Publish ownership before the first GPU allocation so every failure path
    // can transactionally retire partially-created resources through Reset().
    device_ = &device;

    std::vector<BlackMeshHzbLevel> nextLevels;
    std::vector<BuildDispatch> nextBuildDispatches;
    std::vector<std::uint8_t> params;
    std::uint64_t totalPixels = 0u;
    std::uint64_t paramsBytes = 0u;
    try {
        nextLevels.reserve(32u);
        std::uint32_t w = width;
        std::uint32_t h = height;
        for (;;) {
            const std::uint64_t levelPixels =
                static_cast<std::uint64_t>(w) * h;
            const std::uint64_t offset = totalPixels;
            if (!CheckedAdd(totalPixels, levelPixels, totalPixels) ||
                totalPixels >
                    static_cast<std::uint64_t>(
                        (std::numeric_limits<std::uint32_t>::max)())) {
                error = "GPU HZB pyramid exceeds uint32 shader addressing";
                return false;
            }
            nextLevels.push_back({w, h, offset});
            if (w == 1u && h == 1u) break;
            w = (w + 1u) / 2u;
            h = (h + 1u) / 2u;
        }

        paramsBytes =
            static_cast<std::uint64_t>(nextLevels.size()) *
            paramsStrideBytes_;
        if (paramsBytes >
            static_cast<std::uint64_t>(
                (std::numeric_limits<std::size_t>::max)())) {
            error = "GPU HZB parameter allocation overflow";
            return false;
        }
        params.assign(static_cast<std::size_t>(paramsBytes), 0u);
        const std::uint32_t rowPitchBytes = static_cast<std::uint32_t>(
            ((static_cast<std::uint64_t>(width) * 4u + 255u) / 256u) *
            256u);
        const std::uint32_t sourceStrideFloats = rowPitchBytes / 4u;
        for (std::size_t i = 0; i < nextLevels.size(); ++i) {
            const auto& dst = nextLevels[i];
            const BlackMeshHzbLevel* src =
                i == 0u ? nullptr : &nextLevels[i - 1u];
            std::uint32_t record[8] = {
                i == 0u ? 0u : 1u,
                src ? static_cast<std::uint32_t>(src->offset) : 0u,
                src ? src->width : width,
                src ? src->height : height,
                src ? src->width : sourceStrideFloats,
                static_cast<std::uint32_t>(dst.offset),
                dst.width,
                dst.height,
            };
            std::memcpy(
                params.data() + i * paramsStrideBytes_,
                record, sizeof(record));
        }
    } catch (const std::bad_alloc&) {
        error = "GPU HZB CPU allocation failed";
        return false;
    }

    std::uint64_t depthBytes = 0u;
    const std::uint32_t rowPitchBytes = static_cast<std::uint32_t>(
        ((static_cast<std::uint64_t>(width) * 4u + 255u) / 256u) *
        256u);
    if (!CheckedMul(rowPitchBytes, height, depthBytes)) {
        error = "GPU HZB depth buffer size overflow";
        return false;
    }
    std::uint64_t pyramidBytes = 0u;
    if (!CheckedMul(totalPixels, sizeof(float), pyramidBytes) ||
        !pyramidBytes) {
        error = "GPU HZB pyramid buffer size overflow";
        return false;
    }
    rhi::BufferDesc depthDesc;
    depthDesc.sizeBytes = depthBytes;
    depthDesc.usage =
        static_cast<std::uint16_t>(rhi::BufferUsage::StorageReadOnly) |
        static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
    depthDesc.residency = rhi::MemoryResidency::DeviceLocal;
    depthDesc.debugName = L"BlackMeshHzbDepthCopy";
    depthBuffer_ = device.CreateBuffer(depthDesc);
    if (!depthBuffer_) {
        error = device.LastError();
        Reset();
        return false;
    }

    rhi::BufferDesc paramsDesc;
    paramsDesc.sizeBytes = paramsBytes;
    paramsDesc.usage =
        static_cast<std::uint16_t>(rhi::BufferUsage::StorageReadOnly);
    paramsDesc.residency = rhi::MemoryResidency::DeviceLocal;
    paramsDesc.initialData = params.data();
    paramsDesc.debugName = L"BlackMeshHzbParams";
    paramsBuffer_ = device.CreateBuffer(paramsDesc);
    if (!paramsBuffer_) {
        error = device.LastError();
        Reset();
        return false;
    }

    rhi::BufferDesc pyramidDesc;
    pyramidDesc.sizeBytes = pyramidBytes;
    pyramidDesc.usage =
        static_cast<std::uint16_t>(rhi::BufferUsage::Storage) |
        static_cast<std::uint16_t>(rhi::BufferUsage::CopySource) |
        static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
    pyramidDesc.residency = rhi::MemoryResidency::DeviceLocal;
    pyramidDesc.debugName = L"BlackMeshHzbPyramid";
    pyramidBuffer_ = device.CreateBuffer(pyramidDesc);
    if (!pyramidBuffer_) {
        error = device.LastError();
        Reset();
        return false;
    }

    std::vector<std::uint32_t> levelMetadata;
    try {
        levelMetadata.reserve(4u + nextLevels.size() * 3u);
        levelMetadata.push_back(width);
        levelMetadata.push_back(height);
        levelMetadata.push_back(
            static_cast<std::uint32_t>(nextLevels.size()));
        levelMetadata.push_back(0u);
        for (const auto& level : nextLevels) {
            levelMetadata.push_back(level.width);
            levelMetadata.push_back(level.height);
            levelMetadata.push_back(
                static_cast<std::uint32_t>(level.offset));
        }
    } catch (const std::bad_alloc&) {
        error = "GPU HZB level metadata allocation failed";
        Reset();
        return false;
    }
    levelMetadataBytes_ =
        static_cast<std::uint64_t>(levelMetadata.size()) *
        sizeof(std::uint32_t);
    rhi::BufferDesc metadataDesc;
    metadataDesc.sizeBytes = levelMetadataBytes_;
    metadataDesc.usage =
        static_cast<std::uint16_t>(rhi::BufferUsage::StorageReadOnly);
    metadataDesc.residency = rhi::MemoryResidency::DeviceLocal;
    metadataDesc.initialData = levelMetadata.data();
    metadataDesc.debugName = L"BlackMeshHzbLevels";
    levelMetadataBuffer_ = device.CreateBuffer(metadataDesc);
    if (!levelMetadataBuffer_) {
        error = device.LastError();
        Reset();
        return false;
    }

    if (enableReadback) {
        rhi::BufferDesc readbackDesc;
        readbackDesc.sizeBytes = pyramidBytes;
        readbackDesc.usage =
            static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
        readbackDesc.residency = rhi::MemoryResidency::Readback;
        readbackDesc.debugName = L"BlackMeshHzbReadback";
        readbackBuffer_ = device.CreateBuffer(readbackDesc);
        if (!readbackBuffer_) {
            error = device.LastError();
            Reset();
            return false;
        }
    } else if (device.Api() == rhi::Api::Direct3D) {
        // D3D12 production stability guard. DRED/GPU validation isolated a
        // reproducible NVIDIA device removal to the first depth-copy SRV HZB
        // dispatch after several atlas instances. A readback-heap reserve the
        // size of the HZB pyramid makes the 10M+ multi-atlas path reliable.
        // This resource is never bound/read and lives only with the HZB.
        rhi::BufferDesc guardDesc;
        guardDesc.sizeBytes = pyramidBytes;
        guardDesc.usage =
            static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
        guardDesc.residency = rhi::MemoryResidency::Readback;
        guardDesc.debugName = L"BlackMeshHzbD3D12StabilityGuard";
        d3d12StabilityGuardBuffer_ = device.CreateBuffer(guardDesc);
        if (!d3d12StabilityGuardBuffer_) {
            error = device.LastError();
            Reset();
            return false;
        }
    }

    const char* source = nullptr;
    const char* target = nullptr;
    std::uint64_t sourceBytes = 0u;
    if (device.Api() == rhi::Api::Direct3D) {
        source = shaders::kHzbReduceHlsl;
        sourceBytes = sizeof(shaders::kHzbReduceHlsl) - 1u;
        target = "cs_5_0";
    } else {
        source = shaders::kHzbReduceGlsl;
        sourceBytes = sizeof(shaders::kHzbReduceGlsl) - 1u;
        target = "comp";
    }
    shader_ = device.CreateShader(
        rhi::ShaderStage::Compute,
        source, sourceBytes, "main", target);
    if (!shader_) {
        error = device.LastError();
        Reset();
        return false;
    }

    const rhi::ComputeStorageBindingDesc bindings[] = {
        {0u, rhi::StorageBufferAccess::ReadOnly},
        {1u, rhi::StorageBufferAccess::ReadOnly},
        {2u, rhi::StorageBufferAccess::ReadWrite},
    };
    rhi::ComputePipelineDesc pipelineDesc;
    pipelineDesc.computeShader = shader_;
    pipelineDesc.storageBindings = bindings;
    pipelineDesc.storageBindingCount = 3u;
    pipeline_ = device.CreateComputePipeline(pipelineDesc);
    if (!pipeline_) {
        error = device.LastError();
        Reset();
        return false;
    }

    const char* querySource = nullptr;
    const char* queryTarget = nullptr;
    std::uint64_t querySourceBytes = 0u;
    if (device.Api() == rhi::Api::Direct3D) {
        querySource = shaders::kHzbQueryHlsl;
        querySourceBytes = sizeof(shaders::kHzbQueryHlsl) - 1u;
        queryTarget = "cs_5_0";
    } else {
        querySource = shaders::kHzbQueryGlsl;
        querySourceBytes = sizeof(shaders::kHzbQueryGlsl) - 1u;
        queryTarget = "comp";
    }
    queryShader_ = device.CreateShader(
        rhi::ShaderStage::Compute,
        querySource, querySourceBytes, "main", queryTarget);
    if (!queryShader_) {
        error = device.LastError();
        Reset();
        return false;
    }
    const rhi::ComputeStorageBindingDesc queryBindings[] = {
        {0u, rhi::StorageBufferAccess::ReadOnly},
        {1u, rhi::StorageBufferAccess::ReadOnly},
        {2u, rhi::StorageBufferAccess::ReadOnly},
        {3u, rhi::StorageBufferAccess::ReadWrite},
    };
    rhi::ComputePipelineDesc queryPipelineDesc;
    queryPipelineDesc.computeShader = queryShader_;
    queryPipelineDesc.storageBindings = queryBindings;
    queryPipelineDesc.storageBindingCount = 4u;
    queryPipeline_ = device.CreateComputePipeline(queryPipelineDesc);
    if (!queryPipeline_) {
        error = device.LastError();
        Reset();
        return false;
    }

    device_ = &device;
    width_ = width;
    height_ = height;
    rowPitchBytes_ = rowPitchBytes;
    depthBufferBytes_ = depthBytes;
    paramsBytes_ = paramsBytes;
    pyramidBytes_ = pyramidBytes;
    levels_ = std::move(nextLevels);
    readbackEnabled_ = enableReadback;
    error.clear();
    return true;
}

void BlackMeshGpuHzb::Reset() noexcept {
    if (device_) {
        if (queryPipeline_) device_->Destroy(queryPipeline_);
        if (pipeline_) device_->Destroy(pipeline_);
        if (queryShader_) device_->Destroy(queryShader_);
        if (shader_) device_->Destroy(shader_);
        if (queryReadbackBuffer_) device_->Destroy(queryReadbackBuffer_);
        if (queryResultBuffer_) device_->Destroy(queryResultBuffer_);
        if (queryBuffer_) device_->Destroy(queryBuffer_);
        if (queryUploadBuffer_) device_->Destroy(queryUploadBuffer_);
        if (levelMetadataBuffer_) device_->Destroy(levelMetadataBuffer_);
        if (d3d12StabilityGuardBuffer_) device_->Destroy(d3d12StabilityGuardBuffer_);
        if (readbackBuffer_) device_->Destroy(readbackBuffer_);
        if (pyramidBuffer_) device_->Destroy(pyramidBuffer_);
        if (paramsBuffer_) device_->Destroy(paramsBuffer_);
        if (depthBuffer_) device_->Destroy(depthBuffer_);
    }
    device_ = nullptr;
    depthBuffer_ = {};
    paramsBuffer_ = {};
    pyramidBuffer_ = {};
    readbackBuffer_ = {};
    d3d12StabilityGuardBuffer_ = {};
    levelMetadataBuffer_ = {};
    queryUploadBuffer_ = {};
    queryBuffer_ = {};
    queryResultBuffer_ = {};
    queryReadbackBuffer_ = {};
    shader_ = {};
    queryShader_ = {};
    pipeline_ = {};
    queryPipeline_ = {};
    levels_.clear();
    width_ = 0u;
    height_ = 0u;
    rowPitchBytes_ = 0u;
    depthBufferBytes_ = 0u;
    paramsBytes_ = 0u;
    pyramidBytes_ = 0u;
    levelMetadataBytes_ = 0u;
    queryCapacity_ = 0u;
    queryBufferBytes_ = 0u;
    queryResultBytes_ = 0u;
    readbackEnabled_ = false;
}

bool BlackMeshGpuHzb::RecordBuild(
    rhi::CommandListHandle commandList,
    rhi::TextureHandle depth,
    bool captureReadback,
    std::string& error) {
    if (!device_ || !commandList || !depth || !pipeline_ ||
        levels_.empty()) {
        error = "GPU HZB is not initialized or received invalid handles";
        return false;
    }
    if (captureReadback && (!readbackEnabled_ || !readbackBuffer_)) {
        error = "GPU HZB readback was not enabled at initialization";
        return false;
    }

    // On D3D12, standard render widths (multiples of 64 pixels) already have
    // a tight texture-copy row pitch. Copy D32 bits directly into HZB level 0
    // and begin compute reduction at level 1. This avoids the NVIDIA driver
    // hang observed when a root-SRV compute dispatch reads the copied-depth
    // buffer at 1080p+ while preserving the generic padded-row path for odd
    // widths and Vulkan.
    const bool directBaseCopy =
        device_->Api() == rhi::Api::Direct3D &&
        static_cast<std::uint64_t>(rowPitchBytes_) ==
            static_cast<std::uint64_t>(width_) * sizeof(float);

    if (directBaseCopy) {
        if (!device_->TransitionTexture(
                commandList, depth, rhi::TextureState::CopySource) ||
            !device_->TransitionBuffer(
                commandList, pyramidBuffer_,
                rhi::BufferState::CopyDestination) ||
            !device_->CopyTextureToBuffer(
                commandList, depth, pyramidBuffer_, 0u, rowPitchBytes_) ||
            !device_->TransitionTexture(
                commandList, depth, rhi::TextureState::DepthAttachment) ||
            // The compute root signature still declares t0 even though every
            // dispatched level uses the pyramid as its source. Bind a valid
            // read-only buffer so the generic RHI binding contract remains
            // satisfied without reading it.
            !device_->TransitionBuffer(
                commandList, depthBuffer_,
                rhi::BufferState::StorageRead) ||
            !device_->TransitionBuffer(
                commandList, paramsBuffer_,
                rhi::BufferState::StorageRead) ||
            !device_->TransitionBuffer(
                commandList, pyramidBuffer_,
                rhi::BufferState::StorageReadWrite)) {
            error = device_->LastError();
            return false;
        }
    } else if (!device_->TransitionTexture(
                   commandList, depth, rhi::TextureState::CopySource) ||
               !device_->TransitionBuffer(
                   commandList, depthBuffer_,
                   rhi::BufferState::CopyDestination) ||
               !device_->CopyTextureToBuffer(
                   commandList, depth, depthBuffer_, 0u, rowPitchBytes_) ||
               !device_->TransitionTexture(
                   commandList, depth, rhi::TextureState::DepthAttachment) ||
               !device_->TransitionBuffer(
                   commandList, depthBuffer_,
                   rhi::BufferState::StorageRead) ||
               !device_->TransitionBuffer(
                   commandList, paramsBuffer_,
                   rhi::BufferState::StorageRead) ||
               !device_->TransitionBuffer(
                   commandList, pyramidBuffer_,
                   rhi::BufferState::StorageReadWrite)) {
        error = device_->LastError();
        return false;
    }

    const std::size_t firstDispatch = directBaseCopy ? 1u : 0u;
    for (std::size_t i = firstDispatch; i < levels_.size(); ++i) {
        const auto& level = levels_[i];
        if (!device_->BindComputePipeline(commandList, pipeline_) ||
            !device_->BindStorageBuffer(
                commandList, 0u, depthBuffer_,
                0u, depthBufferBytes_) ||
            !device_->BindStorageBuffer(
                commandList, 1u, paramsBuffer_,
                i * paramsStrideBytes_, 8u * sizeof(std::uint32_t)) ||
            !device_->BindStorageBuffer(
                commandList, 2u, pyramidBuffer_,
                0u, pyramidBytes_) ||
            !device_->Dispatch(
                commandList,
                (level.width + 7u) / 8u,
                (level.height + 7u) / 8u,
                1u)) {
            error = device_->LastError();
            return false;
        }
        if (i + 1u < levels_.size() &&
            !device_->TransitionBuffer(
                commandList, pyramidBuffer_,
                rhi::BufferState::StorageReadWrite)) {
            error = device_->LastError();
            return false;
        }
    }

    if (captureReadback) {
        if (!device_->TransitionBuffer(
                commandList, pyramidBuffer_,
                rhi::BufferState::CopySource) ||
            !device_->TransitionBuffer(
                commandList, readbackBuffer_,
                rhi::BufferState::CopyDestination) ||
            !device_->CopyBuffer(
                commandList, pyramidBuffer_, 0u,
                readbackBuffer_, 0u, pyramidBytes_) ||
            !device_->TransitionBuffer(
                commandList, readbackBuffer_,
                rhi::BufferState::HostRead) ||
            !device_->TransitionBuffer(
                commandList, pyramidBuffer_,
                rhi::BufferState::StorageRead)) {
            error = device_->LastError();
            return false;
        }
    } else if (!device_->TransitionBuffer(
                   commandList, pyramidBuffer_,
                   rhi::BufferState::StorageRead)) {
        error = device_->LastError();
        return false;
    }

    error.clear();
    return true;
}

bool BlackMeshGpuHzb::ReadbackPyramid(
    std::vector<float>& depths,
    std::string& error) const {
    depths.clear();
    if (!device_ || !readbackEnabled_ || !readbackBuffer_ ||
        pyramidBytes_ == 0u) {
        error = "GPU HZB readback is unavailable";
        return false;
    }
    if (pyramidBytes_ % sizeof(float) != 0u ||
        pyramidBytes_ / sizeof(float) >
            static_cast<std::uint64_t>(
                (std::numeric_limits<std::size_t>::max)())) {
        error = "GPU HZB readback size is invalid";
        return false;
    }
    try {
        depths.resize(
            static_cast<std::size_t>(
                pyramidBytes_ / sizeof(float)));
    } catch (const std::bad_alloc&) {
        error = "GPU HZB readback allocation failed";
        return false;
    }
    if (!device_->ReadBuffer(
            readbackBuffer_, 0u,
            depths.data(), pyramidBytes_)) {
        error = device_->LastError();
        depths.clear();
        return false;
    }
    error.clear();
    return true;
}

bool BlackMeshGpuHzb::EnsureQueryCapacity(
    std::uint32_t queryCount,
    std::string& error) {
    if (!device_ || !queryPipeline_ || !levelMetadataBuffer_) {
        error = "GPU HZB query pipeline is unavailable";
        return false;
    }
    if (queryCount == 0u || queryCount <= queryCapacity_) {
        error.clear();
        return true;
    }

    std::uint32_t nextCapacity = 1u;
    while (nextCapacity < queryCount) {
        if (nextCapacity >
            (std::numeric_limits<std::uint32_t>::max)() / 2u) {
            nextCapacity = queryCount;
            break;
        }
        nextCapacity *= 2u;
    }

    const std::uint64_t queryWords =
        1u + static_cast<std::uint64_t>(nextCapacity) * 6u;
    const std::uint64_t resultWords =
        static_cast<std::uint64_t>(nextCapacity) * 2u;
    std::uint64_t nextQueryBytes = 0u;
    std::uint64_t nextResultBytes = 0u;
    if (!CheckedMul(queryWords, sizeof(std::uint32_t), nextQueryBytes) ||
        !CheckedMul(resultWords, sizeof(std::uint32_t), nextResultBytes)) {
        error = "GPU HZB query buffer size overflow";
        return false;
    }

    rhi::BufferDesc uploadDesc;
    uploadDesc.sizeBytes = nextQueryBytes;
    uploadDesc.usage =
        static_cast<std::uint16_t>(rhi::BufferUsage::CopySource);
    uploadDesc.residency = rhi::MemoryResidency::HostVisible;
    uploadDesc.persistentMap = true;
    uploadDesc.debugName = L"BlackMeshHzbQueryUpload";
    const auto nextUpload = device_->CreateBuffer(uploadDesc);
    if (!nextUpload) {
        error = device_->LastError();
        return false;
    }

    rhi::BufferDesc queryDesc;
    queryDesc.sizeBytes = nextQueryBytes;
    queryDesc.usage =
        static_cast<std::uint16_t>(rhi::BufferUsage::Storage) |
        static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
    queryDesc.residency = rhi::MemoryResidency::DeviceLocal;
    queryDesc.debugName = L"BlackMeshHzbQueries";
    const auto nextQuery = device_->CreateBuffer(queryDesc);
    if (!nextQuery) {
        device_->Destroy(nextUpload);
        error = device_->LastError();
        return false;
    }

    rhi::BufferDesc resultDesc;
    resultDesc.sizeBytes = nextResultBytes;
    resultDesc.usage =
        static_cast<std::uint16_t>(rhi::BufferUsage::Storage) |
        static_cast<std::uint16_t>(rhi::BufferUsage::CopySource);
    resultDesc.residency = rhi::MemoryResidency::DeviceLocal;
    resultDesc.debugName = L"BlackMeshHzbQueryResults";
    const auto nextResult = device_->CreateBuffer(resultDesc);
    if (!nextResult) {
        device_->Destroy(nextQuery);
        device_->Destroy(nextUpload);
        error = device_->LastError();
        return false;
    }

    rhi::BufferDesc queryReadbackDesc;
    queryReadbackDesc.sizeBytes = nextResultBytes;
    queryReadbackDesc.usage =
        static_cast<std::uint16_t>(
            rhi::BufferUsage::CopyDestination);
    queryReadbackDesc.residency = rhi::MemoryResidency::Readback;
    queryReadbackDesc.debugName = L"BlackMeshHzbQueryReadback";
    const auto nextReadback =
        device_->CreateBuffer(queryReadbackDesc);
    if (!nextReadback) {
        device_->Destroy(nextResult);
        device_->Destroy(nextQuery);
        device_->Destroy(nextUpload);
        error = device_->LastError();
        return false;
    }

    if (queryReadbackBuffer_) device_->Destroy(queryReadbackBuffer_);
    if (queryResultBuffer_) device_->Destroy(queryResultBuffer_);
    if (queryBuffer_) device_->Destroy(queryBuffer_);
    if (queryUploadBuffer_) device_->Destroy(queryUploadBuffer_);
    queryUploadBuffer_ = nextUpload;
    queryBuffer_ = nextQuery;
    queryResultBuffer_ = nextResult;
    queryReadbackBuffer_ = nextReadback;
    queryCapacity_ = nextCapacity;
    queryBufferBytes_ = nextQueryBytes;
    queryResultBytes_ = nextResultBytes;
    error.clear();
    return true;
}

bool BlackMeshGpuHzb::RecordOcclusionQueries(
    rhi::CommandListHandle commandList,
    std::span<const BlackMeshHzbRect> queries,
    bool captureReadback,
    std::string& error) {
    if (!device_ || !commandList || !queryPipeline_ ||
        !pyramidBuffer_ || !levelMetadataBuffer_) {
        error = "GPU HZB query state is not initialized";
        return false;
    }
    if (queries.empty()) {
        error.clear();
        return true;
    }
    if (queries.size() >
        static_cast<std::size_t>(
            (std::numeric_limits<std::uint32_t>::max)())) {
        error = "GPU HZB query count exceeds uint32";
        return false;
    }
    const auto queryCount =
        static_cast<std::uint32_t>(queries.size());
    if (!EnsureQueryCapacity(queryCount, error))
        return false;
    if (captureReadback && !queryReadbackBuffer_) {
        error = "GPU HZB query readback buffer is unavailable";
        return false;
    }

    std::vector<std::uint32_t> words;
    try {
        words.resize(
            1u + static_cast<std::size_t>(queryCount) * 6u);
    } catch (const std::bad_alloc&) {
        error = "GPU HZB query upload allocation failed";
        return false;
    }
    words[0] = queryCount;
    for (std::uint32_t i = 0u; i < queryCount; ++i) {
        const auto& rect = queries[i];
        const std::size_t q =
            1u + static_cast<std::size_t>(i) * 6u;
        words[q + 0u] = rect.minX;
        words[q + 1u] = rect.minY;
        words[q + 2u] = rect.maxX;
        words[q + 3u] = rect.maxY;
        static_assert(sizeof(float) == sizeof(std::uint32_t));
        std::memcpy(&words[q + 4u], &rect.nearestDepth, sizeof(float));
        std::memcpy(&words[q + 5u], &rect.depthBias, sizeof(float));
    }
    const std::uint64_t uploadBytes =
        static_cast<std::uint64_t>(words.size()) *
        sizeof(std::uint32_t);
    if (!queryUploadBuffer_ ||
        !device_->UpdateBuffer(
            queryUploadBuffer_, 0u, words.data(), uploadBytes)) {
        error = device_->LastError();
        return false;
    }

    const std::uint64_t activeResultBytes =
        static_cast<std::uint64_t>(queryCount) * 2u *
        sizeof(std::uint32_t);
    if (!device_->TransitionBuffer(
            commandList, queryUploadBuffer_,
            rhi::BufferState::CopySource) ||
        !device_->TransitionBuffer(
            commandList, queryBuffer_,
            rhi::BufferState::CopyDestination) ||
        !device_->CopyBuffer(
            commandList, queryUploadBuffer_, 0u,
            queryBuffer_, 0u, uploadBytes) ||
        !device_->TransitionBuffer(
            commandList, queryBuffer_,
            rhi::BufferState::StorageRead) ||
        !device_->TransitionBuffer(
            commandList, pyramidBuffer_,
            rhi::BufferState::StorageRead) ||
        !device_->TransitionBuffer(
            commandList, levelMetadataBuffer_,
            rhi::BufferState::StorageRead) ||
        !device_->TransitionBuffer(
            commandList, queryResultBuffer_,
            rhi::BufferState::StorageReadWrite) ||
        !device_->BindComputePipeline(
            commandList, queryPipeline_) ||
        !device_->BindStorageBuffer(
            commandList, 0u, pyramidBuffer_,
            0u, pyramidBytes_) ||
        !device_->BindStorageBuffer(
            commandList, 1u, levelMetadataBuffer_,
            0u, levelMetadataBytes_) ||
        !device_->BindStorageBuffer(
            commandList, 2u, queryBuffer_,
            0u, uploadBytes) ||
        !device_->BindStorageBuffer(
            commandList, 3u, queryResultBuffer_,
            0u, activeResultBytes) ||
        !device_->Dispatch(
            commandList, (queryCount + 63u) / 64u, 1u, 1u)) {
        error = device_->LastError();
        return false;
    }

    if (captureReadback) {
        if (!queryReadbackBuffer_ ||
            !device_->TransitionBuffer(
                commandList, queryResultBuffer_,
                rhi::BufferState::CopySource) ||
            !device_->TransitionBuffer(
                commandList, queryReadbackBuffer_,
                rhi::BufferState::CopyDestination) ||
            !device_->CopyBuffer(
                commandList, queryResultBuffer_, 0u,
                queryReadbackBuffer_, 0u,
                activeResultBytes) ||
            !device_->TransitionBuffer(
                commandList, queryReadbackBuffer_,
                rhi::BufferState::HostRead) ||
            !device_->TransitionBuffer(
                commandList, queryResultBuffer_,
                rhi::BufferState::StorageRead)) {
            error = device_->LastError();
            return false;
        }
    } else if (!device_->TransitionBuffer(
                   commandList, queryResultBuffer_,
                   rhi::BufferState::StorageRead)) {
        error = device_->LastError();
        return false;
    }

    if (!device_->TransitionBuffer(
            commandList, queryBuffer_,
            rhi::BufferState::Undefined) ||
        !device_->TransitionBuffer(
            commandList, queryUploadBuffer_,
            rhi::BufferState::Undefined)) {
        error = device_->LastError();
        return false;
    }
    error.clear();
    return true;
}

bool BlackMeshGpuHzb::ReadbackOcclusionResults(
    std::uint32_t queryCount,
    std::vector<BlackMeshGpuHzbQueryResult>& results,
    std::string& error) const {
    results.clear();
    if (!device_ || !queryReadbackBuffer_ ||
        queryCount == 0u || queryCount > queryCapacity_) {
        error = "GPU HZB query readback is unavailable";
        return false;
    }
    std::vector<std::uint32_t> words;
    try {
        words.resize(
            static_cast<std::size_t>(queryCount) * 2u);
        results.resize(queryCount);
    } catch (const std::bad_alloc&) {
        error = "GPU HZB query readback allocation failed";
        return false;
    }
    const std::uint64_t bytes =
        static_cast<std::uint64_t>(words.size()) *
        sizeof(std::uint32_t);
    if (!device_->ReadBuffer(
            queryReadbackBuffer_, 0u,
            words.data(), bytes)) {
        error = device_->LastError();
        results.clear();
        return false;
    }
    for (std::uint32_t i = 0u; i < queryCount; ++i) {
        results[i].visibility =
            words[static_cast<std::size_t>(i) * 2u] != 0u
                ? BlackMeshHzbVisibility::occluded
                : BlackMeshHzbVisibility::visible;
        results[i].selectedLevel =
            words[static_cast<std::size_t>(i) * 2u + 1u];
    }
    error.clear();
    return true;
}

} // namespace black::mesh
