#include "black_mesh_gpu_page_cache.h"

#include <algorithm>
#include <limits>
#include <new>
#include <unordered_set>
#include <utility>

namespace black::mesh {
namespace {

bool CheckedAdd(std::uint64_t a, std::uint64_t b,
                std::uint64_t& out) noexcept {
    if (b > std::numeric_limits<std::uint64_t>::max() - a) return false;
    out = a + b;
    return true;
}

bool ValidLayout(const BlackMeshPageLayout& layout) {
    if (layout.pages.empty() || layout.clusterToPage.empty() ||
        layout.pageClusterIds.size() != layout.clusterToPage.size())
        return false;
    std::vector<std::uint8_t> seen(layout.clusterToPage.size(), 0u);
    for (std::uint32_t page = 0; page < layout.pages.size(); ++page) {
        const auto& p = layout.pages[page];
        const std::uint64_t end =
            static_cast<std::uint64_t>(p.firstClusterRef) + p.clusterRefCount;
        if (!p.clusterRefCount || end > layout.pageClusterIds.size())
            return false;
        for (std::uint32_t i = 0; i < p.clusterRefCount; ++i) {
            const auto cluster = layout.pageClusterIds[p.firstClusterRef + i];
            if (cluster >= layout.clusterToPage.size() || seen[cluster] ||
                layout.clusterToPage[cluster] != page)
                return false;
            seen[cluster] = 1u;
        }
    }
    return std::find(seen.begin(), seen.end(), 0u) == seen.end();
}

} // namespace

BlackMeshGpuPageCache::~BlackMeshGpuPageCache() { Reset(); }

BlackMeshGpuPageResult BlackMeshGpuPageCache::Initialize(
    rhi::IDevice& device,
    BlackMeshPageLayout layout,
    std::uint64_t budgetBytes) {
    Reset();
    BlackMeshGpuPageResult result;
    if ((device.Api() != rhi::Api::Direct3D &&
         device.Api() != rhi::Api::Vulkan) ||
        device.CapabilityTier() < rhi::Tier::Modern) {
        result.error = BlackMeshGpuPageError::unsupportedBackend;
        return result;
    }
    if (!budgetBytes || !ValidLayout(layout)) {
        result.error = BlackMeshGpuPageError::invalidPayload;
        return result;
    }
    try {
        entries_.resize(layout.pages.size());
    } catch (const std::bad_alloc&) {
        result.error = BlackMeshGpuPageError::allocationFailed;
        return result;
    }
    layout_ = std::move(layout);
    device_ = &device;
    budgetBytes_ = budgetBytes;
    return result;
}

void BlackMeshGpuPageCache::Reset() {
    if (device_) {
        for (std::uint32_t page = 0; page < entries_.size(); ++page)
            DestroyEntry(page);
    }
    entries_.clear();
    layout_ = {};
    device_ = nullptr;
    budgetBytes_ = 0;
    residentBytes_ = 0;
    pinnedBytes_ = 0;
    evictionCount_ = 0;
}

BlackMeshGpuPageResult BlackMeshGpuPageCache::UploadPage(
    const BlackMeshPagePayload& payload,
    std::uint64_t frameSerial,
    std::span<const std::uint32_t> protectedPages) {
    BlackMeshGpuPageResult result;
    if (!device_) {
        result.error = BlackMeshGpuPageError::notInitialized;
        return result;
    }
    const auto pageId = payload.pageId;
    if (pageId >= entries_.size()) {
        result.error = BlackMeshGpuPageError::invalidPage;
        return result;
    }
    const auto& page = layout_.pages[pageId];
    const auto vertexCount = payload.geometry.vertices.size();
    const auto triangleCount = payload.geometry.sourceTriangleIds.size();
    const auto validVertexSidecar = [vertexCount](std::size_t count) {
        return count == 0u || count == vertexCount;
    };
    if (payload.pinned != page.pinned ||
        payload.residentBytes != page.payloadBytes ||
        payload.clusterIds.size() != page.clusterRefCount ||
        payload.geometry.clusters.size() != page.clusterRefCount ||
        payload.geometry.vertices.empty() || payload.geometry.indices.empty() ||
        payload.geometry.indices.size() % 3u != 0u ||
        triangleCount != payload.geometry.indices.size() / 3u ||
        !validVertexSidecar(payload.geometry.normals.size()) ||
        !validVertexSidecar(payload.geometry.tangents.size()) ||
        !validVertexSidecar(payload.geometry.texcoords0.size()) ||
        !validVertexSidecar(payload.geometry.jointIndices.size()) ||
        !validVertexSidecar(payload.geometry.jointWeights.size()) ||
        payload.geometry.jointIndices.empty() !=
            payload.geometry.jointWeights.empty() ||
        (!payload.geometry.triangleMaterialIds.empty() &&
         payload.geometry.triangleMaterialIds.size() != triangleCount)) {
        result.error = BlackMeshGpuPageError::invalidPayload;
        return result;
    }
    for (std::uint32_t i = 0; i < page.clusterRefCount; ++i) {
        if (payload.clusterIds[i] !=
            layout_.pageClusterIds[page.firstClusterRef + i]) {
            result.error = BlackMeshGpuPageError::invalidPayload;
            return result;
        }
        const auto& cluster = payload.geometry.clusters[i];
        if (static_cast<std::uint64_t>(cluster.vertexOffset) +
                cluster.vertexCount > payload.geometry.vertices.size() ||
            static_cast<std::uint64_t>(cluster.indexOffset) +
                cluster.indexCount > payload.geometry.indices.size()) {
            result.error = BlackMeshGpuPageError::invalidPayload;
            return result;
        }
        for (std::uint32_t k = 0; k < cluster.indexCount; ++k)
            if (payload.geometry.indices[cluster.indexOffset + k] >=
                cluster.vertexCount) {
                result.error = BlackMeshGpuPageError::invalidPayload;
                return result;
            }
    }

    auto& existing = entries_[pageId];
    if (existing.vertices && existing.indices) {
        existing.lastTouch = frameSerial;
        PollCompleted();
        return result;
    }

    const std::uint64_t vertexBytes =
        static_cast<std::uint64_t>(payload.geometry.vertices.size()) *
        sizeof(MeshVertex);
    const std::uint64_t indexBytes =
        static_cast<std::uint64_t>(payload.geometry.indices.size()) *
        sizeof(std::uint32_t);
    const std::uint64_t normalBytes =
        static_cast<std::uint64_t>(payload.geometry.normals.size()) *
        sizeof(MeshNormal);
    const std::uint64_t tangentBytes =
        static_cast<std::uint64_t>(payload.geometry.tangents.size()) *
        sizeof(MeshTangent);
    const std::uint64_t texcoordBytes =
        static_cast<std::uint64_t>(payload.geometry.texcoords0.size()) *
        sizeof(MeshTexcoord);
    const std::uint64_t jointIndexBytes =
        static_cast<std::uint64_t>(payload.geometry.jointIndices.size()) *
        sizeof(MeshJointIndices);
    const std::uint64_t jointWeightBytes =
        static_cast<std::uint64_t>(payload.geometry.jointWeights.size()) *
        sizeof(MeshJointWeights);
    const std::uint64_t materialBytes =
        static_cast<std::uint64_t>(payload.geometry.triangleMaterialIds.size()) *
        sizeof(std::uint32_t);
    std::uint64_t gpuBytes = 0;
    const auto addGpuBytes = [&](std::uint64_t bytes) {
        std::uint64_t next = 0u;
        if (!CheckedAdd(gpuBytes, bytes, next)) return false;
        gpuBytes = next;
        return true;
    };
    if (!addGpuBytes(vertexBytes) || !addGpuBytes(indexBytes) ||
        !addGpuBytes(normalBytes) || !addGpuBytes(tangentBytes) ||
        !addGpuBytes(texcoordBytes) || !addGpuBytes(jointIndexBytes) ||
        !addGpuBytes(jointWeightBytes) || !addGpuBytes(materialBytes) ||
        !gpuBytes || gpuBytes > budgetBytes_) {
        result.error = BlackMeshGpuPageError::budgetExceeded;
        return result;
    }

    std::vector<std::uint32_t> expandedIndices;
    std::vector<BlackMeshGpuClusterDraw> draws;
    std::vector<std::uint32_t> evict;
    try {
        expandedIndices.reserve(payload.geometry.indices.size());
        for (auto index : payload.geometry.indices)
            expandedIndices.push_back(index);
        draws.reserve(page.clusterRefCount);
        for (std::uint32_t i = 0; i < page.clusterRefCount; ++i) {
            const auto& cluster = payload.geometry.clusters[i];
            draws.push_back({
                payload.clusterIds[i],
                cluster.indexCount,
                cluster.indexOffset,
                static_cast<std::int32_t>(cluster.vertexOffset)
            });
        }

        std::uint64_t candidate = 0;
        if (!CheckedAdd(residentBytes_, gpuBytes, candidate)) {
            result.error = BlackMeshGpuPageError::budgetExceeded;
            return result;
        }
        if (candidate > budgetBytes_) {
            const std::unordered_set<std::uint32_t> protectedSet(
                protectedPages.begin(), protectedPages.end());
            for (std::uint32_t id = 0; id < entries_.size(); ++id) {
                const bool protectedPage = protectedSet.contains(id);
                if (id != pageId && entries_[id].vertices &&
                    entries_[id].ready && !entries_[id].pinned &&
                    !protectedPage)
                    evict.push_back(id);
            }
            std::sort(evict.begin(), evict.end(), [&](auto a, auto b) {
                if (entries_[a].lastTouch != entries_[b].lastTouch)
                    return entries_[a].lastTouch < entries_[b].lastTouch;
                return a < b;
            });
            std::size_t count = 0;
            while (candidate > budgetBytes_ && count < evict.size()) {
                candidate -= entries_[evict[count]].gpuBytes;
                ++count;
            }
            if (candidate > budgetBytes_) {
                result.error = BlackMeshGpuPageError::budgetExceeded;
                return result;
            }
            evict.resize(count);
        }
    } catch (const std::bad_alloc&) {
        result.error = BlackMeshGpuPageError::allocationFailed;
        return result;
    }

    rhi::BufferDesc vertexDesc;
    vertexDesc.sizeBytes = vertexBytes;
    vertexDesc.usage = static_cast<std::uint16_t>(rhi::BufferUsage::Vertex);
    vertexDesc.residency = rhi::MemoryResidency::DeviceLocal;
    vertexDesc.initialData = payload.geometry.vertices.data();
    vertexDesc.debugName = L"BlackMeshPageVertices";
    auto vertices = device_->CreateBuffer(vertexDesc);
    if (!vertices) {
        result.error = BlackMeshGpuPageError::allocationFailed;
        return result;
    }

    rhi::BufferDesc indexDesc;
    indexDesc.sizeBytes = indexBytes;
    indexDesc.usage = static_cast<std::uint16_t>(rhi::BufferUsage::Index);
    indexDesc.residency = rhi::MemoryResidency::DeviceLocal;
    indexDesc.initialData = expandedIndices.data();
    indexDesc.debugName = L"BlackMeshPageIndicesR32";
    auto indices = device_->CreateBuffer(indexDesc);
    if (!indices) {
        device_->Destroy(vertices);
        result.error = BlackMeshGpuPageError::allocationFailed;
        return result;
    }

    rhi::BufferHandle normals{};
    rhi::BufferHandle tangents{};
    rhi::BufferHandle texcoords0{};
    rhi::BufferHandle jointIndices{};
    rhi::BufferHandle jointWeights{};
    rhi::BufferHandle triangleMaterialIds{};

    const auto destroyCreated = [&]() {
        if (triangleMaterialIds) device_->Destroy(triangleMaterialIds);
        if (jointWeights) device_->Destroy(jointWeights);
        if (jointIndices) device_->Destroy(jointIndices);
        if (texcoords0) device_->Destroy(texcoords0);
        if (tangents) device_->Destroy(tangents);
        if (normals) device_->Destroy(normals);
        if (indices) device_->Destroy(indices);
        if (vertices) device_->Destroy(vertices);
    };
    const auto createSidecar = [&](
        std::uint64_t bytes, const void* data, const wchar_t* debugName,
        rhi::BufferHandle& output) {
        if (bytes == 0u) return true;
        rhi::BufferDesc desc;
        desc.sizeBytes = bytes;
        desc.usage = static_cast<std::uint16_t>(rhi::BufferUsage::Storage);
        desc.residency = rhi::MemoryResidency::DeviceLocal;
        desc.initialData = data;
        desc.debugName = debugName;
        output = device_->CreateBuffer(desc);
        return static_cast<bool>(output);
    };

    if (!createSidecar(
            normalBytes, payload.geometry.normals.data(),
            L"BlackMeshPageNormals", normals) ||
        !createSidecar(
            tangentBytes, payload.geometry.tangents.data(),
            L"BlackMeshPageTangents", tangents) ||
        !createSidecar(
            texcoordBytes, payload.geometry.texcoords0.data(),
            L"BlackMeshPageTexcoords0", texcoords0) ||
        !createSidecar(
            jointIndexBytes, payload.geometry.jointIndices.data(),
            L"BlackMeshPageJointIndices", jointIndices) ||
        !createSidecar(
            jointWeightBytes, payload.geometry.jointWeights.data(),
            L"BlackMeshPageJointWeights", jointWeights) ||
        !createSidecar(
            materialBytes, payload.geometry.triangleMaterialIds.data(),
            L"BlackMeshPageMaterialIds", triangleMaterialIds)) {
        destroyCreated();
        result.error = BlackMeshGpuPageError::allocationFailed;
        return result;
    }

    // Every optional sidecar shares the same staged upload submission as the
    // draw geometry. The page is published only after this fence completes,
    // making geometry/material/deformation residency atomic.
    const auto uploadCommands = device_->BeginCommandList();
    if (!uploadCommands) {
        destroyCreated();
        result.error = BlackMeshGpuPageError::submissionFailed;
        return result;
    }
    device_->EndCommandList(uploadCommands);
    const auto uploadSerial = device_->Submit(uploadCommands);
    if (!uploadSerial) {
        destroyCreated();
        result.error = BlackMeshGpuPageError::submissionFailed;
        return result;
    }

    for (const auto id : evict) {
        DestroyEntry(id);
        ++evictionCount_;
    }

    auto& entry = entries_[pageId];
    entry.vertices = vertices;
    entry.indices = indices;
    entry.normals = normals;
    entry.tangents = tangents;
    entry.texcoords0 = texcoords0;
    entry.jointIndices = jointIndices;
    entry.jointWeights = jointWeights;
    entry.triangleMaterialIds = triangleMaterialIds;
    entry.draws = std::move(draws);
    entry.gpuBytes = gpuBytes;
    entry.lastTouch = frameSerial;
    entry.uploadSerial = uploadSerial;
    entry.pinned = page.pinned;
    entry.ready = device_->CompletedValue() >= uploadSerial;
    residentBytes_ += gpuBytes;
    if (entry.pinned) pinnedBytes_ += gpuBytes;
    return result;
}

bool BlackMeshGpuPageCache::TouchPage(
    std::uint32_t pageId, std::uint64_t frameSerial) {
    if (!IsPageResident(pageId)) return false;
    entries_[pageId].lastTouch = frameSerial;
    return true;
}

bool BlackMeshGpuPageCache::EvictPage(std::uint32_t pageId) {
    if (!IsPageResident(pageId) || entries_[pageId].pinned)
        return false;
    DestroyEntry(pageId);
    ++evictionCount_;
    return true;
}

void BlackMeshGpuPageCache::DestroyEntry(std::uint32_t pageId) {
    if (!device_ || pageId >= entries_.size()) return;
    auto& entry = entries_[pageId];
    if (entry.vertices) device_->Destroy(entry.vertices);
    if (entry.indices) device_->Destroy(entry.indices);
    if (entry.normals) device_->Destroy(entry.normals);
    if (entry.tangents) device_->Destroy(entry.tangents);
    if (entry.texcoords0) device_->Destroy(entry.texcoords0);
    if (entry.jointIndices) device_->Destroy(entry.jointIndices);
    if (entry.jointWeights) device_->Destroy(entry.jointWeights);
    if (entry.triangleMaterialIds)
        device_->Destroy(entry.triangleMaterialIds);
    if (entry.gpuBytes <= residentBytes_)
        residentBytes_ -= entry.gpuBytes;
    else
        residentBytes_ = 0;
    if (entry.pinned) {
        if (entry.gpuBytes <= pinnedBytes_) pinnedBytes_ -= entry.gpuBytes;
        else pinnedBytes_ = 0;
    }
    entry = {};
}

void BlackMeshGpuPageCache::PollCompleted() noexcept {
    if (!device_) return;
    const auto completed = device_->CompletedValue();
    for (auto& entry : entries_)
        if (entry.vertices && entry.indices && !entry.ready &&
            entry.uploadSerial != 0u && completed >= entry.uploadSerial)
            entry.ready = true;
}

bool BlackMeshGpuPageCache::WaitPageReady(std::uint32_t pageId) {
    if (!device_ || pageId >= entries_.size()) return false;
    auto& entry = entries_[pageId];
    if (!entry.vertices || !entry.indices || entry.uploadSerial == 0u)
        return false;
    if (!entry.ready) {
        if (!device_->SupportsCompletionWait() ||
            !device_->WaitForValue(entry.uploadSerial))
            return false;
        PollCompleted();
    }
    return entry.ready;
}

bool BlackMeshGpuPageCache::IsPageResident(
    std::uint32_t pageId) const noexcept {
    return pageId < entries_.size() && entries_[pageId].ready &&
           entries_[pageId].vertices && entries_[pageId].indices;
}

bool BlackMeshGpuPageCache::IsClusterResident(
    std::uint32_t clusterId) const noexcept {
    return clusterId < layout_.clusterToPage.size() &&
           IsPageResident(layout_.clusterToPage[clusterId]);
}

BlackMeshGpuPageView BlackMeshGpuPageCache::PageView(
    std::uint32_t pageId) const noexcept {
    if (!IsPageResident(pageId)) return {};
    const auto& e = entries_[pageId];
    return {
        e.vertices, e.indices,
        e.normals, e.tangents, e.texcoords0,
        e.jointIndices, e.jointWeights,
        e.triangleMaterialIds,
        e.draws.empty() ? nullptr : e.draws.data(),
        static_cast<std::uint32_t>(e.draws.size()),
        e.gpuBytes, e.pinned
    };
}

const BlackMeshGpuClusterDraw* BlackMeshGpuPageCache::ClusterDraw(
    std::uint32_t clusterId) const noexcept {
    if (clusterId >= layout_.clusterToPage.size()) return nullptr;
    const auto pageId = layout_.clusterToPage[clusterId];
    if (!IsPageResident(pageId)) return nullptr;
    const auto& page = layout_.pages[pageId];
    for (std::uint32_t i = 0; i < page.clusterRefCount; ++i)
        if (layout_.pageClusterIds[page.firstClusterRef + i] == clusterId)
            return i < entries_[pageId].draws.size()
                ? &entries_[pageId].draws[i] : nullptr;
    return nullptr;
}

std::uint32_t BlackMeshGpuPageCache::ResidentPageCount() const noexcept {
    return static_cast<std::uint32_t>(std::count_if(
        entries_.begin(), entries_.end(),
        [](const Entry& e) { return e.ready && static_cast<bool>(e.vertices); }));
}

const char* BlackMeshGpuPageErrorMessage(
    BlackMeshGpuPageError error) noexcept {
    switch (error) {
    case BlackMeshGpuPageError::none: return "no error";
    case BlackMeshGpuPageError::notInitialized: return "GPU page cache not initialized";
    case BlackMeshGpuPageError::invalidPage: return "invalid GPU page id";
    case BlackMeshGpuPageError::invalidPayload: return "invalid GPU page payload";
    case BlackMeshGpuPageError::unsupportedBackend: return "backend cannot host Black-Mesh GPU pages";
    case BlackMeshGpuPageError::budgetExceeded: return "GPU page residency budget exceeded";
    case BlackMeshGpuPageError::allocationFailed: return "GPU page buffer allocation failed";
    case BlackMeshGpuPageError::submissionFailed: return "GPU page upload submission failed";
    }
    return "unknown GPU page cache error";
}

} // namespace black::mesh
