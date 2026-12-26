#include "black_mesh_gpu_page_cache.h"

#include <algorithm>
#include <cstring>
#include <cmath>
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

bool ValidLayout(const BlackMeshPageLayout& layout,bool allowExtended) {
    if ((!allowExtended && layout.extendedSkinning) ||
        (!layout.extendedSkinning && (layout.jointInverseTransposeNormals || layout.dualQuaternionSkinning)) ||
        (layout.jointInverseTransposeNormals && layout.dualQuaternionSkinning) ||
        layout.pages.empty() || layout.clusterToPage.empty() ||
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

template<std::size_t N,class Layout>
bool BuildPackedLayout(const std::array<std::uint64_t,N>& sizes,Layout& output) noexcept {
    Layout next{};
    if(!sizes[0]||!sizes[1])return false;
    for(std::size_t i=0;i<sizes.size();++i){
        if(!sizes[i])continue;
        if(next.bytes>UINT64_MAX-255u)return false;
        const auto offset=(next.bytes+255u)&~255ull;
        if(!CheckedAdd(offset,sizes[i],next.bytes))return false;
        next.streams[i]={offset,sizes[i]};
    }
    output=next;return true;
}
bool BuildBlackMeshPackedPageLayoutV1(const std::array<std::uint64_t,8>& sizes,
                                    BlackMeshPackedPageLayoutV1& output) noexcept {
    return BuildPackedLayout(sizes,output);
}
bool BuildBlackMeshPackedPageLayoutV2(const std::array<std::uint64_t,10>& sizes,
                                    BlackMeshPackedPageLayoutV2& output) noexcept {
    if(!sizes[5]||!sizes[6]||!sizes[8]||!sizes[9])return false;
    return BuildPackedLayout(sizes,output);
}
BlackMeshGpuPageCache::~BlackMeshGpuPageCache() { Reset(); }

BlackMeshGpuPageResult BlackMeshGpuPageCache::Initialize(
    rhi::IDevice& device,
    BlackMeshPageLayout layout,
    std::uint64_t budgetBytes,bool packStreams,bool allowExtendedPageUpload) {
    Reset();
    BlackMeshGpuPageResult result;
    if ((device.Api() != rhi::Api::Direct3D &&
         device.Api() != rhi::Api::Vulkan) ||
        device.CapabilityTier() < rhi::Tier::Modern ||
        (packStreams&&!device.SupportsVertexIndexBufferRangesV1())) {
        result.error = BlackMeshGpuPageError::unsupportedBackend;
        return result;
    }
    if (!budgetBytes || !ValidLayout(layout,allowExtendedPageUpload)) {
        result.error = BlackMeshGpuPageError::invalidPayload;
        return result;
    }
    try {
        entries_.resize(layout.pages.size());
        batchEvictionMask_.resize(layout.pages.size());
    } catch (const std::bad_alloc&) {
        result.error = BlackMeshGpuPageError::allocationFailed;
        return result;
    }
    layout_ = std::move(layout);
    device_ = &device;
    budgetBytes_ = budgetBytes;
    packStreams_=packStreams;
    return result;
}

void BlackMeshGpuPageCache::Reset() {
    CancelUploadBatch();
    if (device_) {
        for (std::uint32_t page = 0; page < entries_.size(); ++page)
            DestroyEntry(page);
    }
    entries_.clear();
    batchEvictionMask_.clear();
    uploadSubmissionCount_=0;
    packStreams_=false;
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
    if(!device_)return {BlackMeshGpuPageError::notInitialized};
    if(!BeginUploadBatch(1))return {BlackMeshGpuPageError::allocationFailed};
    const auto queued=QueueUploadPage(payload,frameSerial,protectedPages);
    if(!queued){CancelUploadBatch();return queued;}
    return FinishUploadBatch();
}

bool BlackMeshGpuPageCache::BeginUploadBatch(std::uint32_t maxPages) {
    if(!device_||batchActive_||!maxPages)return false;
    try{batchPages_.reserve((std::min)(std::size_t(maxPages),entries_.size()));}
    catch(const std::bad_alloc&){return false;}
    batchLimit_=static_cast<std::uint32_t>((std::min)(std::size_t(maxPages),entries_.size()));
    batchProjectedBytes_=residentBytes_;
    batchActive_=true;
    return true;
}

BlackMeshGpuPageResult BlackMeshGpuPageCache::QueueUploadPage(
    const BlackMeshPagePayload& payload,std::uint64_t frameSerial,
    std::span<const std::uint32_t> protectedPages) {
    BlackMeshGpuPageResult result;
    if (!device_||!batchActive_) {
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
    const bool extended=layout_.extendedSkinning;
    if (payload.geometry.RequiresExtendedSkinning()!=extended ||
        payload.geometry.jointInverseTransposeNormals!=layout_.jointInverseTransposeNormals ||
        payload.geometry.dualQuaternionSkinning!=layout_.dualQuaternionSkinning ||
        payload.pinned != page.pinned ||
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
        !validVertexSidecar(payload.geometry.jointIndices1.size()) ||
        !validVertexSidecar(payload.geometry.jointWeights1.size()) ||
        (extended && (payload.geometry.jointIndices.empty() || payload.geometry.jointIndices1.empty() ||
                      payload.geometry.jointWeights1.empty() ||
                      (layout_.jointInverseTransposeNormals && payload.geometry.normals.empty()))) ||
        payload.geometry.jointIndices.empty() !=
            payload.geometry.jointWeights.empty() ||
        (!payload.geometry.triangleMaterialIds.empty() &&
         payload.geometry.triangleMaterialIds.size() != triangleCount)) {
        result.error = BlackMeshGpuPageError::invalidPayload;
        return result;
    }
    std::array<float,3> bindMin{},bindMax{};
    if(extended) {
        bindMin.fill((std::numeric_limits<float>::max)());
        bindMax.fill(-(std::numeric_limits<float>::max)());
        for(const auto& v:payload.geometry.vertices) {
            for(std::size_t k=0;k<3;++k) {
                if(!std::isfinite(v.position[k]) || !std::isfinite(v.color[k]))
                    return {BlackMeshGpuPageError::invalidPayload};
                bindMin[k]=(std::min)(bindMin[k],v.position[k]);
                bindMax[k]=(std::max)(bindMax[k],v.position[k]);
            }
        }
        for(std::size_t i=0;i<vertexCount;++i) {
            double sum=0.0;
            const auto add=[&](const MeshJointWeights& weights) {
                for(float v:weights) {
                    if(!std::isfinite(v) || v<0.0f || v>1.0f)return false;
                    sum+=v;
                }
                return true;
            };
            if(!add(payload.geometry.jointWeights[i]) ||
               !add(payload.geometry.jointWeights1[i]) || std::abs(sum-1.0)>1.0e-4)
                return {BlackMeshGpuPageError::invalidPayload};
        }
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
    if(batchEvictionMask_[pageId])return {BlackMeshGpuPageError::budgetExceeded};
    // A queued page is not globally usable before its submission succeeds.
    for(const auto& pending:batchPages_)if(pending.id==pageId)return result;
    if (existing.vertices && existing.indices) {
        existing.lastTouch = frameSerial;
        PollCompleted();
        return result;
    }

    if(batchPages_.size()>=batchLimit_)return {BlackMeshGpuPageError::budgetExceeded};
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
    const std::uint64_t jointIndex1Bytes =
        static_cast<std::uint64_t>(payload.geometry.jointIndices1.size())*sizeof(MeshJointIndices);
    const std::uint64_t jointWeight1Bytes =
        static_cast<std::uint64_t>(payload.geometry.jointWeights1.size())*sizeof(MeshJointWeights);
    const std::uint64_t materialBytes =
        static_cast<std::uint64_t>(payload.geometry.triangleMaterialIds.size()) *
        sizeof(std::uint32_t);
    const std::array<std::uint64_t,10> streamBytes{vertexBytes,indexBytes,normalBytes,tangentBytes,
        texcoordBytes,jointIndexBytes,jointWeightBytes,materialBytes,jointIndex1Bytes,jointWeight1Bytes};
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
        !addGpuBytes(jointIndex1Bytes) || !addGpuBytes(jointWeight1Bytes) ||
        !gpuBytes) {
        result.error = BlackMeshGpuPageError::budgetExceeded;
        return result;
    }

    BlackMeshPackedPageLayoutV1 packedLayout;
    BlackMeshPackedPageLayoutV2 packedLayoutV2;
    const auto unpaddedBytes=gpuBytes;
    bool usePackedPage=packStreams_;
    if(usePackedPage){
        const bool packedValid=extended?
            BuildBlackMeshPackedPageLayoutV2({vertexBytes,indexBytes,normalBytes,tangentBytes,texcoordBytes,
                    jointIndexBytes,jointWeightBytes,materialBytes,jointIndex1Bytes,jointWeight1Bytes},packedLayoutV2):
            BuildBlackMeshPackedPageLayoutV1({vertexBytes,indexBytes,normalBytes,tangentBytes,texcoordBytes,
                    jointIndexBytes,jointWeightBytes,materialBytes},packedLayout);
        if(!packedValid)return {BlackMeshGpuPageError::budgetExceeded};
        const auto packedBytes=extended?packedLayoutV2.bytes:packedLayout.bytes;
        // Alignment overhead is real GPU residency. If the original whole
        // streams fit a tight budget but packing would evict/refuse them,
        // preserve the existing separate-stream fallback.
        if(packedBytes>budgetBytes_||packedBytes>SIZE_MAX||
           (batchProjectedBytes_<=budgetBytes_&&unpaddedBytes<=budgetBytes_-batchProjectedBytes_&&
            packedBytes>budgetBytes_-batchProjectedBytes_))usePackedPage=false;
        if(usePackedPage)gpuBytes=packedBytes;
    }
    if(gpuBytes>budgetBytes_||gpuBytes>SIZE_MAX)return {BlackMeshGpuPageError::budgetExceeded};

    std::vector<std::uint32_t> expandedIndices;
    std::vector<BlackMeshGpuClusterDraw> draws;
    std::vector<std::uint32_t> evict;
    std::uint64_t candidate=0;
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

        if(!CheckedAdd(batchProjectedBytes_,gpuBytes,candidate)){
            if(!usePackedPage||!CheckedAdd(batchProjectedBytes_,unpaddedBytes,candidate))
                return {BlackMeshGpuPageError::budgetExceeded};
            usePackedPage=false;gpuBytes=unpaddedBytes;
        }
        if (candidate > budgetBytes_) {
            const std::unordered_set<std::uint32_t> protectedSet(
                protectedPages.begin(), protectedPages.end());
            for (std::uint32_t id = 0; id < entries_.size(); ++id) {
                const bool protectedPage = protectedSet.contains(id);
                if (id != pageId && !batchEvictionMask_[id] && entries_[id].vertices &&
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
            if(candidate>budgetBytes_&&usePackedPage){
                usePackedPage=false;
                gpuBytes=unpaddedBytes;
                if(!CheckedAdd(batchProjectedBytes_,gpuBytes,candidate))
                    return {BlackMeshGpuPageError::budgetExceeded};
                count=0;
                while(candidate>budgetBytes_&&count<evict.size())candidate-=entries_[evict[count++]].gpuBytes;
            }
            if(candidate>budgetBytes_)return {BlackMeshGpuPageError::budgetExceeded};
            evict.resize(count);
        }
        batchEvictions_.reserve(batchEvictions_.size()+evict.size());
    } catch (const std::bad_alloc&) {
        result.error = BlackMeshGpuPageError::allocationFailed;
        return result;
    }

    if(usePackedPage){
        std::vector<std::uint8_t> bytes;
        try{bytes.resize(static_cast<std::size_t>(gpuBytes));}
        catch(const std::bad_alloc&){return {BlackMeshGpuPageError::allocationFailed};}
        const std::array<const void*,10> data{
            payload.geometry.vertices.data(),expandedIndices.data(),payload.geometry.normals.data(),
            payload.geometry.tangents.data(),payload.geometry.texcoords0.data(),
            payload.geometry.jointIndices.data(),payload.geometry.jointWeights.data(),
            payload.geometry.triangleMaterialIds.data(),
            payload.geometry.jointIndices1.data(),payload.geometry.jointWeights1.data()};
        const std::size_t streamCount=extended?packedLayoutV2.streams.size():packedLayout.streams.size();
        for(std::size_t i=0;i<streamCount;++i){
            const auto& range=extended?packedLayoutV2.streams[i]:packedLayout.streams[i];
            if(range.bytes)std::memcpy(bytes.data()+static_cast<std::size_t>(range.offset),data[i],static_cast<std::size_t>(range.bytes));
        }
        rhi::BufferDesc desc{};
        desc.sizeBytes=gpuBytes;
        desc.usage=static_cast<std::uint16_t>(rhi::BufferUsage::Vertex)|
                   static_cast<std::uint16_t>(rhi::BufferUsage::Index)|
                   static_cast<std::uint16_t>(rhi::BufferUsage::StorageReadOnly)|
                   static_cast<std::uint16_t>(rhi::BufferUsage::CopySource)|
                   static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
        desc.residency=rhi::MemoryResidency::DeviceLocal;
        desc.initialData=bytes.data();desc.debugName=L"BlackMeshPackedPage";
        const auto buffer=device_->CreateBuffer(desc);
        if(!buffer)return {BlackMeshGpuPageError::allocationFailed};
        PendingPage pending;pending.id=pageId;
        auto& e=pending.entry;e.packedBuffer=buffer;e.packedLayout=packedLayout;
        e.packedLayoutV2=packedLayoutV2;e.extendedSkinning=extended;e.streamBytes=streamBytes;
        e.bindMin=bindMin;e.bindMax=bindMax;
        e.jointInverseTransposeNormals=layout_.jointInverseTransposeNormals;
        e.dualQuaternionSkinning=layout_.dualQuaternionSkinning;
        e.vertices=e.indices=buffer;
        if(normalBytes)e.normals=buffer;
        if(tangentBytes)e.tangents=buffer;
        if(texcoordBytes)e.texcoords0=buffer;
        if(jointIndexBytes)e.jointIndices=buffer;
        if(jointWeightBytes)e.jointWeights=buffer;
        if(materialBytes)e.triangleMaterialIds=buffer;
        if(jointIndex1Bytes)e.jointIndices1=buffer;
        if(jointWeight1Bytes)e.jointWeights1=buffer;
        e.draws=std::move(draws);e.gpuBytes=gpuBytes;e.lastTouch=frameSerial;e.pinned=page.pinned;
        batchPages_.push_back(std::move(pending));
        for(auto id:evict){batchEvictionMask_[id]=true;batchEvictions_.push_back(id);}
        batchProjectedBytes_=candidate;
        return {};
    }

    rhi::BufferDesc vertexDesc;
    vertexDesc.sizeBytes = vertexBytes;
    vertexDesc.usage = static_cast<std::uint16_t>(rhi::BufferUsage::Vertex);
    if(extended)vertexDesc.usage|=static_cast<std::uint16_t>(rhi::BufferUsage::CopySource)|
        static_cast<std::uint16_t>(rhi::BufferUsage::StorageReadOnly);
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
    if(extended)indexDesc.usage|=static_cast<std::uint16_t>(rhi::BufferUsage::CopySource);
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
    rhi::BufferHandle jointIndices1{};
    rhi::BufferHandle jointWeights1{};
    rhi::BufferHandle triangleMaterialIds{};

    const auto destroyCreated = [&]() {
        if (jointWeights1) device_->Destroy(jointWeights1);
        if (jointIndices1) device_->Destroy(jointIndices1);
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
        if(extended)desc.usage|=static_cast<std::uint16_t>(rhi::BufferUsage::CopySource);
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
            L"BlackMeshPageMaterialIds", triangleMaterialIds) ||
        !createSidecar(jointIndex1Bytes,payload.geometry.jointIndices1.data(),
            L"BlackMeshPageJointIndices1",jointIndices1) ||
        !createSidecar(jointWeight1Bytes,payload.geometry.jointWeights1.data(),
            L"BlackMeshPageJointWeights1",jointWeights1)) {
        destroyCreated();
        result.error = BlackMeshGpuPageError::allocationFailed;
        return result;
    }

    PendingPage pending;
    pending.id=pageId;
    auto& entry=pending.entry;
    entry.vertices=vertices;entry.indices=indices;entry.normals=normals;
    entry.tangents=tangents;entry.texcoords0=texcoords0;
    entry.jointIndices=jointIndices;entry.jointWeights=jointWeights;
    entry.jointIndices1=jointIndices1;entry.jointWeights1=jointWeights1;
    entry.extendedSkinning=extended;entry.streamBytes=streamBytes;
    entry.bindMin=bindMin;entry.bindMax=bindMax;
    entry.jointInverseTransposeNormals=layout_.jointInverseTransposeNormals;
    entry.dualQuaternionSkinning=layout_.dualQuaternionSkinning;
    entry.triangleMaterialIds=triangleMaterialIds;
    entry.draws=std::move(draws);
    entry.gpuBytes=gpuBytes;entry.lastTouch=frameSerial;entry.pinned=page.pinned;
    // Both vectors have reserved capacity before any native allocations.
    batchPages_.push_back(std::move(pending));
    for(auto id:evict){batchEvictionMask_[id]=true;batchEvictions_.push_back(id);}
    batchProjectedBytes_=candidate;
    return result;
}

void BlackMeshGpuPageCache::CancelUploadBatch() {
    if(device_)for(auto& page:batchPages_)DestroyHandles(page.entry);
    for(auto id:batchEvictions_)batchEvictionMask_[id]=false;
    batchPages_.clear();batchEvictions_.clear();batchActive_=false;batchLimit_=0;
    batchProjectedBytes_=0;
}

BlackMeshGpuPageResult BlackMeshGpuPageCache::FinishUploadBatch() {
    if(!device_||!batchActive_)return {BlackMeshGpuPageError::notInitialized};
    if(batchPages_.empty()){CancelUploadBatch();return {};}
    // Backend Begin drains staged copies for every prepared page, and one
    // serial gates publication of all pages. Old entries survive failed submit.
    const auto commands=device_->BeginCommandList();
    if(!commands){CancelUploadBatch();return {BlackMeshGpuPageError::submissionFailed};}
    device_->EndCommandList(commands);
    const auto serial=device_->Submit(commands);
    if(!serial){
        (void)device_->AbortCommandList(commands);
        CancelUploadBatch();
        return {BlackMeshGpuPageError::submissionFailed};
    }
    ++uploadSubmissionCount_;
    for(auto id:batchEvictions_){DestroyEntry(id);++evictionCount_;batchEvictionMask_[id]=false;}
    const auto completed=device_->CompletedValue();
    for(auto& pending:batchPages_){
        auto& entry=entries_[pending.id];
        entry=std::move(pending.entry);
        entry.uploadSerial=serial;entry.ready=completed>=serial;
        residentBytes_+=entry.gpuBytes;
        if(entry.pinned)pinnedBytes_+=entry.gpuBytes;
    }
    batchPages_.clear();batchEvictions_.clear();batchActive_=false;batchLimit_=0;
    batchProjectedBytes_=0;
    return {};
}

bool BlackMeshGpuPageCache::TouchPage(
    std::uint32_t pageId, std::uint64_t frameSerial) {
    if (!IsPageResident(pageId)) return false;
    entries_[pageId].lastTouch = frameSerial;
    return true;
}

bool BlackMeshGpuPageCache::EvictPage(std::uint32_t pageId) {
    if (batchActive_ || !IsPageResident(pageId) || entries_[pageId].pinned)
        return false;
    DestroyEntry(pageId);
    ++evictionCount_;
    return true;
}

void BlackMeshGpuPageCache::DestroyHandles(Entry& entry) {
    if(entry.packedBuffer){device_->Destroy(entry.packedBuffer);return;}
    if (entry.vertices) device_->Destroy(entry.vertices);
    if (entry.indices) device_->Destroy(entry.indices);
    if (entry.normals) device_->Destroy(entry.normals);
    if (entry.tangents) device_->Destroy(entry.tangents);
    if (entry.texcoords0) device_->Destroy(entry.texcoords0);
    if (entry.jointIndices) device_->Destroy(entry.jointIndices);
    if (entry.jointWeights) device_->Destroy(entry.jointWeights);
    if (entry.jointIndices1) device_->Destroy(entry.jointIndices1);
    if (entry.jointWeights1) device_->Destroy(entry.jointWeights1);
    if (entry.triangleMaterialIds)
        device_->Destroy(entry.triangleMaterialIds);
}

void BlackMeshGpuPageCache::DestroyEntry(std::uint32_t pageId) {
    if (!device_ || pageId >= entries_.size()) return;
    auto& entry = entries_[pageId];
    DestroyHandles(entry);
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
        e.gpuBytes, e.pinned,e.packedBuffer,e.packedLayout,
        e.jointIndices1,e.jointWeights1,e.extendedSkinning,
        e.jointInverseTransposeNormals,e.dualQuaternionSkinning,e.packedLayoutV2,e.streamBytes,e.bindMin,e.bindMax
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
