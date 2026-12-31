#include "black_mesh_asset.h"
#include "black_mesh_page_residency.h"
#include "scene.h"

#include <cstring>
#include <cmath>
#include <limits>
#include <new>
#include <utility>
#include <vector>

namespace black::mesh {
namespace {

// The serialized source is lossless at the atlas base. Parent clusters
// refer to their own simplified meshes, so compare only the base range.
bool ValidExtendedBaseSkinning(const MeshData& source,const GpuLodHierarchy& hierarchy) noexcept {
    const auto& g=hierarchy.geometry;
    if(source.jointIndices1.empty() || g.jointIndices1.empty() ||
       source.jointInverseTransposeNormals!=g.jointInverseTransposeNormals ||
       source.dualQuaternionSkinning!=g.dualQuaternionSkinning ||
       hierarchy.baseClusterCount>g.clusters.size() ||
       source.indices.size()/3!=hierarchy.sourceTriangleCount) return false;
    for(std::size_t cid=0;cid<hierarchy.baseClusterCount;++cid) {
        const auto& c=g.clusters[cid];
        for(std::size_t i=0;i<c.triangleCount;++i) {
            const auto tid=g.sourceTriangleIds[c.sourceTriangleOffset+i];
            if(tid>=source.indices.size()/3) return false;
            for(std::size_t corner=0;corner<3;++corner) {
                const auto src=source.indices[static_cast<std::size_t>(tid)*3+corner];
                const auto dst=static_cast<std::size_t>(c.vertexOffset)+
                    g.indices[static_cast<std::size_t>(c.indexOffset)+3*i+corner];
                if(g.jointIndices[dst]!=source.jointIndices[src] ||
                   g.jointWeights[dst]!=source.jointWeights[src] ||
                   g.jointIndices1[dst]!=source.jointIndices1[src] ||
                   g.jointWeights1[dst]!=source.jointWeights1[src]) return false;
            }
        }
    }
    return true;
}

bool FitsU32(std::size_t value) noexcept {
    return value <= std::numeric_limits<std::uint32_t>::max();
}

template <class T>
BsxWriteSection Section(BsxSectionType type, const std::vector<T>& values) {
    return {
        type,
        1u,
        values.data(),
        static_cast<std::uint32_t>(values.size()),
        static_cast<std::uint32_t>(sizeof(T))
    };
}

bool ExactSection(const MappedBsxAsset& asset, BsxSectionType type,
                  std::uint32_t count, std::uint32_t stride,
                  const BsxSectionEntry*& out) noexcept {
    out = asset.FindSection(type);
    return out && out->version == 1u &&
        out->elementCount == count &&
        out->elementStride == stride &&
        out->sizeBytes == static_cast<std::uint64_t>(count) * stride &&
        asset.SectionData(out) != nullptr;
}

template <class T>
bool OptionalVectorSection(const MappedBsxAsset& asset, BsxSectionType type,
                           std::uint32_t expectedCount,
                           std::vector<T>& output) {
    const auto* section = asset.FindSection(type);
    if (!section) return true;
    if (section->version != 1u ||
        section->elementCount != expectedCount ||
        section->elementStride != sizeof(T) ||
        section->sizeBytes !=
            static_cast<std::uint64_t>(expectedCount) * sizeof(T))
        return false;
    const auto* data = static_cast<const T*>(asset.SectionData(section));
    if (!data) return false;
    output.assign(data, data + expectedCount);
    return true;
}

inline constexpr std::uint32_t kBlackMeshPagePayloadVersion = 1u;
inline constexpr std::uint32_t kBlackMeshPagePinnedFlag = 1u << 0;

struct BsxBlackMeshPageHeader {
    char magic[8];
    std::uint32_t version;
    std::uint32_t flags;
    std::uint32_t pageCount;
    std::uint32_t clusterRefCount;
    std::uint32_t clusterCount;
    std::uint32_t reserved;
    std::uint64_t totalPayloadBytes;
    std::uint64_t pinnedPayloadBytes;
};
static_assert(sizeof(BsxBlackMeshPageHeader) == 48u);

struct BsxBlackMeshPage {
    std::uint32_t firstClusterRef;
    std::uint32_t clusterRefCount;
    std::uint64_t payloadBytes;
    std::uint32_t flags;
    std::uint32_t reserved;
};
static_assert(sizeof(BsxBlackMeshPage) == 24u);

bool CheckedAddPageBytes(
    std::uint64_t a,
    std::uint64_t b,
    std::uint64_t& output) noexcept {
    if (b > (std::numeric_limits<std::uint64_t>::max)() - a)
        return false;
    output = a + b;
    return true;
}

bool ExpectedClusterPayloadBytes(
    const GpuLodHierarchy& hierarchy,
    const MeshCluster& cluster,
    std::uint64_t& output) noexcept {
    const auto& geometry = hierarchy.geometry;
    std::uint64_t bytes = sizeof(MeshCluster);

    const auto addProduct =
        [&](std::uint64_t count, std::uint64_t stride) {
            if (count != 0u &&
                stride >
                    (std::numeric_limits<std::uint64_t>::max)() / count)
                return false;

            std::uint64_t next = 0;
            if (!CheckedAddPageBytes(bytes, count * stride, next))
                return false;

            bytes = next;
            return true;
        };

    if (!addProduct(cluster.vertexCount, sizeof(MeshVertex)) ||
        !addProduct(cluster.indexCount, sizeof(std::uint16_t)) ||
        !addProduct(cluster.triangleCount, sizeof(std::uint32_t)))
        return false;

    if (!geometry.normals.empty() &&
        !addProduct(cluster.vertexCount, sizeof(MeshNormal)))
        return false;
    if (!geometry.tangents.empty() &&
        !addProduct(cluster.vertexCount, sizeof(MeshTangent)))
        return false;
    if (!geometry.texcoords0.empty() &&
        !addProduct(cluster.vertexCount, sizeof(MeshTexcoord)))
        return false;
    if (!geometry.jointIndices.empty() &&
        !addProduct(cluster.vertexCount, sizeof(MeshJointIndices)))
        return false;
    if (!geometry.jointWeights.empty() &&
        !addProduct(cluster.vertexCount, sizeof(MeshJointWeights)))
        return false;
    if (!geometry.jointIndices1.empty() &&
        !addProduct(cluster.vertexCount, sizeof(MeshJointIndices))) return false;
    if (!geometry.jointWeights1.empty() &&
        !addProduct(cluster.vertexCount, sizeof(MeshJointWeights))) return false;
    if (!geometry.triangleMaterialIds.empty() &&
        !addProduct(cluster.triangleCount, sizeof(std::uint32_t)))
        return false;

    output = bytes;
    return true;
}

bool ValidatePageLayoutForHierarchy(
    const BlackMeshPageLayout& layout,
    const GpuLodHierarchy& hierarchy) {
    if (!ValidateGpuLodHierarchy(hierarchy,layout.extendedSkinning) ||
        layout.extendedSkinning!=hierarchy.geometry.RequiresExtendedSkinning() ||
        layout.jointInverseTransposeNormals!=hierarchy.geometry.jointInverseTransposeNormals ||
        layout.dualQuaternionSkinning!=hierarchy.geometry.dualQuaternionSkinning ||
        (layout.extendedSkinning && hierarchy.geometry.jointIndices1.empty()))
        return false;

    const auto clusterCount = hierarchy.geometry.clusters.size();

    if (layout.pages.empty() ||
        layout.pageClusterIds.size() != clusterCount ||
        layout.clusterToPage.size() != clusterCount ||
        layout.clusterPayloadBytes.size() != clusterCount)
        return false;

    std::vector<std::uint8_t> seen(clusterCount, 0u);

    std::uint64_t totalBytes = 0u;
    std::uint64_t pinnedBytes = 0u;

    for (std::uint32_t pageId = 0u;
         pageId < layout.pages.size();
         ++pageId) {
        const auto& page = layout.pages[pageId];

        const std::uint64_t end =
            static_cast<std::uint64_t>(page.firstClusterRef) +
            page.clusterRefCount;

        if (page.clusterRefCount == 0u ||
            end > layout.pageClusterIds.size())
            return false;

        std::uint64_t pageBytes = 0u;

        for (std::uint32_t i = 0u;
             i < page.clusterRefCount;
             ++i) {
            const auto cluster =
                layout.pageClusterIds[page.firstClusterRef + i];

            if (cluster >= clusterCount ||
                seen[cluster] != 0u ||
                layout.clusterToPage[cluster] != pageId)
                return false;

            std::uint64_t expectedBytes = 0u;
            if (!ExpectedClusterPayloadBytes(
                    hierarchy,
                    hierarchy.geometry.clusters[cluster],
                    expectedBytes) ||
                expectedBytes != layout.clusterPayloadBytes[cluster])
                return false;

            seen[cluster] = 1u;

            if (!CheckedAddPageBytes(
                    pageBytes,
                    expectedBytes,
                    pageBytes))
                return false;
        }

        if (pageBytes != page.payloadBytes ||
            !CheckedAddPageBytes(
                totalBytes,
                page.payloadBytes,
                totalBytes))
            return false;

        if (page.pinned &&
            !CheckedAddPageBytes(
                pinnedBytes,
                page.payloadBytes,
                pinnedBytes))
            return false;
    }

    for (const auto value : seen)
        if (value == 0u)
            return false;

    if (totalBytes != layout.totalPayloadBytes ||
        pinnedBytes != layout.pinnedPayloadBytes)
        return false;

    for (const auto root : hierarchy.rootNodes) {
        if (root >= hierarchy.nodes.size())
            return false;

        for (const auto cluster :
             hierarchy.nodes[root].coarseClusterIds) {
            if (cluster >= clusterCount)
                return false;

            const auto pageId = layout.clusterToPage[cluster];

            if (pageId >= layout.pages.size() ||
                !layout.pages[pageId].pinned)
                return false;
        }
    }

    // The pinned root/coarse frontier is not merely a residency hint: it must
    // be a complete non-overlapping geometric fallback. Reject loaded assets
    // that pin root clusters but fail exact original-source coverage.
    std::vector<std::uint32_t> fallbackClusters;
    if (!BuildBlackMeshPinnedFallbackClusterSet(
            hierarchy, layout, fallbackClusters,layout.extendedSkinning))
        return false;

    return true;
}

bool HasAnyPageSection(const MappedBsxAsset& asset) noexcept {
    return
        asset.FindSection(BsxSectionType::blackMeshPageHeader) ||
        asset.FindSection(BsxSectionType::blackMeshPageDirectory) ||
        asset.FindSection(BsxSectionType::blackMeshPageClusterIds) ||
        asset.FindSection(BsxSectionType::blackMeshClusterToPage) ||
        asset.FindSection(BsxSectionType::blackMeshClusterPageBytes) ||
        asset.FindSection(BsxSectionType::blackMeshPagePayloadDirectory) ||
        asset.FindSection(BsxSectionType::blackMeshPagePayloadData);
}
inline constexpr std::uint32_t kBlackMeshStreamPageVersion = 1u;
inline constexpr std::uint32_t kBlackMeshExtendedStreamPageVersion = 2u;

inline constexpr std::uint32_t kPageAttributeNormals =
    1u << 0;
inline constexpr std::uint32_t kPageAttributeTangents =
    1u << 1;
inline constexpr std::uint32_t kPageAttributeTexcoords0 =
    1u << 2;
inline constexpr std::uint32_t kPageAttributeJoints =
    1u << 3;
inline constexpr std::uint32_t kPageAttributeMaterials =
    1u << 4;
inline constexpr std::uint32_t kPageAttributeSecondaryJoints = 1u << 5;
inline constexpr std::uint32_t kPageAttributeInverseTranspose = 1u << 6;
inline constexpr std::uint32_t kPageAttributeDualQuaternion = 1u << 7;
inline constexpr std::uint32_t kPageAttributeExtendedMask =
    kPageAttributeSecondaryJoints | kPageAttributeInverseTranspose | kPageAttributeDualQuaternion;
inline constexpr std::uint32_t kPageAttributeMask =
    kPageAttributeNormals |
    kPageAttributeTangents |
    kPageAttributeTexcoords0 |
    kPageAttributeJoints |
    kPageAttributeMaterials;

struct BsxBlackMeshPagePayloadDirectoryEntry {
    // Relative byte offset inside blackMeshPagePayloadData.
    std::uint64_t offset = 0;
    std::uint64_t sizeBytes = 0;
    std::uint64_t residentBytes = 0;
    std::uint32_t clusterCount = 0;
    std::uint32_t flags = 0;
};
static_assert(
    sizeof(BsxBlackMeshPagePayloadDirectoryEntry) == 32u);

struct BsxBlackMeshPagePayloadCluster {
    std::uint32_t logicalClusterId = 0;
    std::uint32_t vertexOffset = 0;
    std::uint32_t vertexCount = 0;
    std::uint32_t indexOffset = 0;
    std::uint32_t indexCount = 0;
    std::uint32_t sourceTriangleOffset = 0;
    std::uint32_t triangleCount = 0;
    std::uint32_t reserved = 0;
    ClusterBounds bounds{};
};

struct BsxBlackMeshPagePayloadHeader {
    char magic[8];
    std::uint32_t version = 0;
    std::uint32_t pageId = 0;
    std::uint32_t clusterCount = 0;
    std::uint32_t clusterStride = 0;
    std::uint32_t attributeMask = 0;
    std::uint32_t vertexCount = 0;
    std::uint32_t indexCount = 0;
    std::uint32_t triangleCount = 0;
    std::uint32_t reserved = 0;

    std::uint64_t residentBytes = 0;
    std::uint64_t pageBytes = 0;

    std::uint64_t clustersOffset = 0;
    std::uint64_t verticesOffset = 0;
    std::uint64_t indicesOffset = 0;
    std::uint64_t sourceTriangleIdsOffset = 0;

    std::uint64_t normalsOffset = 0;
    std::uint64_t tangentsOffset = 0;
    std::uint64_t texcoords0Offset = 0;
    std::uint64_t jointIndicesOffset = 0;
    std::uint64_t jointWeightsOffset = 0;
    std::uint64_t materialIdsOffset = 0;
};
static_assert(sizeof(BsxBlackMeshPagePayloadHeader) == 144u);
// v2 appends secondary offsets. The v1 prefix and all v1 payload bytes
// remain unchanged; old readers reject v2 rather than drop the extra pair.
struct BsxBlackMeshPagePayloadExtendedOffsets {
    std::uint64_t jointIndices1Offset=0;
    std::uint64_t jointWeights1Offset=0;
};
static_assert(sizeof(BsxBlackMeshPagePayloadExtendedOffsets)==16u);

bool AlignPagePayload16(
    std::uint64_t value,
    std::uint64_t& output) noexcept {
    if (value >
        (std::numeric_limits<std::uint64_t>::max)() - 15u)
        return false;

    output = (value + 15u) & ~std::uint64_t{15u};
    return true;
}

bool PadPagePayload16(
    std::vector<std::uint8_t>& output) {
    std::uint64_t aligned = 0;

    if (!AlignPagePayload16(
            static_cast<std::uint64_t>(output.size()),
            aligned) ||
        aligned > output.max_size())
        return false;

    output.resize(
        static_cast<std::size_t>(aligned),
        0u);

    return true;
}

template <typename T>
bool AppendPagePayloadArray(
    std::vector<std::uint8_t>& output,
    const std::vector<T>& values,
    std::uint64_t& outOffset) {
    if (values.empty()) {
        outOffset = 0u;
        return true;
    }

    if (!PadPagePayload16(output))
        return false;

    outOffset =
        static_cast<std::uint64_t>(output.size());

    if (values.size() >
        (std::numeric_limits<std::size_t>::max)() /
            sizeof(T))
        return false;

    const auto bytes =
        values.size() * sizeof(T);

    if (bytes > output.max_size() - output.size())
        return false;

    const auto oldSize = output.size();

    output.resize(oldSize + bytes);

    std::memcpy(
        output.data() + oldSize,
        values.data(),
        bytes);

    return true;
}

std::uint32_t PageAttributeMask(
    const GpuLodHierarchy& hierarchy) noexcept {
    const auto& geometry = hierarchy.geometry;

    std::uint32_t mask = 0u;

    if (!geometry.normals.empty())
        mask |= kPageAttributeNormals;
    if (!geometry.tangents.empty())
        mask |= kPageAttributeTangents;
    if (!geometry.texcoords0.empty())
        mask |= kPageAttributeTexcoords0;
    if (!geometry.jointIndices.empty() ||
        !geometry.jointWeights.empty())
        mask |= kPageAttributeJoints;
    if (!geometry.triangleMaterialIds.empty())
        mask |= kPageAttributeMaterials;

    if (!geometry.jointIndices1.empty()) mask|=kPageAttributeSecondaryJoints;
    if (geometry.jointInverseTransposeNormals) mask|=kPageAttributeInverseTranspose;
    if (geometry.dualQuaternionSkinning) mask|=kPageAttributeDualQuaternion;
    return mask;
}

bool ClusterPayloadBytesFromMask(
    std::uint32_t vertexCount,
    std::uint32_t indexCount,
    std::uint32_t triangleCount,
    std::uint32_t attributeMask,
    std::uint64_t& output) noexcept {
    std::uint64_t bytes = sizeof(MeshCluster);

    const auto addProduct =
        [&](std::uint64_t count,
            std::uint64_t stride) {
            if (count != 0u &&
                stride >
                    (std::numeric_limits<std::uint64_t>::max)() /
                        count)
                return false;

            return CheckedAddPageBytes(
                bytes,
                count * stride,
                bytes);
        };

    if (!addProduct(vertexCount, sizeof(MeshVertex)) ||
        !addProduct(indexCount, sizeof(std::uint16_t)) ||
        !addProduct(triangleCount, sizeof(std::uint32_t)))
        return false;

    if ((attributeMask & kPageAttributeNormals) != 0u &&
        !addProduct(vertexCount, sizeof(MeshNormal)))
        return false;

    if ((attributeMask & kPageAttributeTangents) != 0u &&
        !addProduct(vertexCount, sizeof(MeshTangent)))
        return false;

    if ((attributeMask & kPageAttributeTexcoords0) != 0u &&
        !addProduct(vertexCount, sizeof(MeshTexcoord)))
        return false;

    if ((attributeMask & kPageAttributeJoints) != 0u &&
        (!addProduct(vertexCount, sizeof(MeshJointIndices)) ||
         !addProduct(vertexCount, sizeof(MeshJointWeights))))
        return false;

    if ((attributeMask & kPageAttributeSecondaryJoints) != 0u &&
        (!addProduct(vertexCount,sizeof(MeshJointIndices)) ||
         !addProduct(vertexCount,sizeof(MeshJointWeights)))) return false;
    if ((attributeMask & kPageAttributeMaterials) != 0u &&
        !addProduct(triangleCount, sizeof(std::uint32_t)))
        return false;

    output = bytes;
    return true;
}

template <typename T>
bool CopyPagePayloadArray(
    std::span<const std::uint8_t> pageBytes,
    std::uint64_t offset,
    std::uint64_t count,
    std::vector<T>& output) {
    if (count >
        static_cast<std::uint64_t>(
            (std::numeric_limits<std::size_t>::max)()) /
            sizeof(T))
        return false;

    const std::uint64_t byteCount =
        count * sizeof(T);

    if (offset >
            static_cast<std::uint64_t>(
                pageBytes.size()) ||
        byteCount >
            static_cast<std::uint64_t>(
                pageBytes.size()) -
                offset ||
        offset >
            static_cast<std::uint64_t>(
                (std::numeric_limits<std::size_t>::max)()) ||
        byteCount >
            static_cast<std::uint64_t>(
                (std::numeric_limits<std::size_t>::max)()) ||
        count >
            static_cast<std::uint64_t>(
                output.max_size()))
        return false;

    output.resize(
        static_cast<std::size_t>(count));

    if (byteCount != 0u) {
        std::memcpy(
            output.data(),
            pageBytes.data() +
                static_cast<std::size_t>(offset),
            static_cast<std::size_t>(byteCount));
    }

    return true;
}
bool BuildSerializedPagePayloads(
    const GpuLodHierarchy& hierarchy,
    const BlackMeshPageLayout& layout,
    std::vector<BsxBlackMeshPagePayloadDirectoryEntry>&
        outDirectory,
    std::vector<std::uint8_t>& outData) {
    const auto& geometry = hierarchy.geometry;

    const bool extended=layout.extendedSkinning;
    if(extended!=geometry.RequiresExtendedSkinning()) return false;
    outDirectory.clear();
    outData.clear();

    outDirectory.reserve(layout.pages.size());

    const auto attributeMask =
        PageAttributeMask(hierarchy);

    if ((attributeMask & kPageAttributeJoints) != 0u &&
        (geometry.jointIndices.empty() ||
         geometry.jointWeights.empty()))
        return false;

    for (std::uint32_t pageId = 0u;
         pageId < layout.pages.size();
         ++pageId) {
        const auto& page = layout.pages[pageId];

        std::vector<BsxBlackMeshPagePayloadCluster>
            pageClusters;
        std::vector<MeshVertex> pageVertices;
        std::vector<std::uint16_t> pageIndices;
        std::vector<std::uint32_t> pageSourceTriangleIds;

        std::vector<MeshNormal> pageNormals;
        std::vector<MeshTangent> pageTangents;
        std::vector<MeshTexcoord> pageTexcoords0;
        std::vector<MeshJointIndices> pageJointIndices;
        std::vector<MeshJointWeights> pageJointWeights;
        std::vector<MeshJointIndices> pageJointIndices1;
        std::vector<MeshJointWeights> pageJointWeights1;
        std::vector<std::uint32_t> pageMaterialIds;

        pageClusters.reserve(page.clusterRefCount);

        for (std::uint32_t ref = 0u;
             ref < page.clusterRefCount;
             ++ref) {
            const auto logicalClusterId =
                layout.pageClusterIds[
                    page.firstClusterRef + ref];

            if (logicalClusterId >=
                geometry.clusters.size())
                return false;

            const auto& source =
                geometry.clusters[logicalClusterId];

            const std::uint64_t vertexEnd =
                static_cast<std::uint64_t>(
                    source.vertexOffset) +
                source.vertexCount;
            const std::uint64_t indexEnd =
                static_cast<std::uint64_t>(
                    source.indexOffset) +
                source.indexCount;
            const std::uint64_t triangleEnd =
                static_cast<std::uint64_t>(
                    source.sourceTriangleOffset) +
                source.triangleCount;

            if (vertexEnd > geometry.vertices.size() ||
                indexEnd > geometry.indices.size() ||
                triangleEnd >
                    geometry.sourceTriangleIds.size())
                return false;

            if (!FitsU32(pageVertices.size()) ||
                !FitsU32(pageIndices.size()) ||
                !FitsU32(pageSourceTriangleIds.size()))
                return false;

            BsxBlackMeshPagePayloadCluster diskCluster{};
            diskCluster.logicalClusterId =
                logicalClusterId;
            diskCluster.vertexOffset =
                static_cast<std::uint32_t>(
                    pageVertices.size());
            diskCluster.vertexCount =
                source.vertexCount;
            diskCluster.indexOffset =
                static_cast<std::uint32_t>(
                    pageIndices.size());
            diskCluster.indexCount =
                source.indexCount;
            diskCluster.sourceTriangleOffset =
                static_cast<std::uint32_t>(
                    pageSourceTriangleIds.size());
            diskCluster.triangleCount =
                source.triangleCount;
            diskCluster.bounds =
                source.bounds;

            pageClusters.push_back(diskCluster);

            pageVertices.insert(
                pageVertices.end(),
                geometry.vertices.begin() +
                    source.vertexOffset,
                geometry.vertices.begin() +
                    source.vertexOffset +
                    source.vertexCount);

            pageIndices.insert(
                pageIndices.end(),
                geometry.indices.begin() +
                    source.indexOffset,
                geometry.indices.begin() +
                    source.indexOffset +
                    source.indexCount);

            pageSourceTriangleIds.insert(
                pageSourceTriangleIds.end(),
                geometry.sourceTriangleIds.begin() +
                    source.sourceTriangleOffset,
                geometry.sourceTriangleIds.begin() +
                    source.sourceTriangleOffset +
                    source.triangleCount);

            if (!geometry.normals.empty()) {
                if (vertexEnd > geometry.normals.size())
                    return false;

                pageNormals.insert(
                    pageNormals.end(),
                    geometry.normals.begin() +
                        source.vertexOffset,
                    geometry.normals.begin() +
                        source.vertexOffset +
                        source.vertexCount);
            }

            if (!geometry.tangents.empty()) {
                if (vertexEnd > geometry.tangents.size())
                    return false;

                pageTangents.insert(
                    pageTangents.end(),
                    geometry.tangents.begin() +
                        source.vertexOffset,
                    geometry.tangents.begin() +
                        source.vertexOffset +
                        source.vertexCount);
            }

            if (!geometry.texcoords0.empty()) {
                if (vertexEnd > geometry.texcoords0.size())
                    return false;

                pageTexcoords0.insert(
                    pageTexcoords0.end(),
                    geometry.texcoords0.begin() +
                        source.vertexOffset,
                    geometry.texcoords0.begin() +
                        source.vertexOffset +
                        source.vertexCount);
            }

            if (!geometry.jointIndices.empty()) {
                if (vertexEnd >
                        geometry.jointIndices.size() ||
                    vertexEnd >
                        geometry.jointWeights.size())
                    return false;

                pageJointIndices.insert(
                    pageJointIndices.end(),
                    geometry.jointIndices.begin() +
                        source.vertexOffset,
                    geometry.jointIndices.begin() +
                        source.vertexOffset +
                        source.vertexCount);

                pageJointWeights.insert(
                    pageJointWeights.end(),
                    geometry.jointWeights.begin() +
                        source.vertexOffset,
                    geometry.jointWeights.begin() +
                        source.vertexOffset +
                        source.vertexCount);
            }

            if(extended) {
                if(vertexEnd>geometry.jointIndices1.size() || vertexEnd>geometry.jointWeights1.size()) return false;
                pageJointIndices1.insert(pageJointIndices1.end(),
                    geometry.jointIndices1.begin()+source.vertexOffset,
                    geometry.jointIndices1.begin()+source.vertexOffset+source.vertexCount);
                pageJointWeights1.insert(pageJointWeights1.end(),
                    geometry.jointWeights1.begin()+source.vertexOffset,
                    geometry.jointWeights1.begin()+source.vertexOffset+source.vertexCount);
            }
            if (!geometry.triangleMaterialIds.empty()) {
                if (triangleEnd >
                    geometry.triangleMaterialIds.size())
                    return false;

                pageMaterialIds.insert(
                    pageMaterialIds.end(),
                    geometry.triangleMaterialIds.begin() +
                        source.sourceTriangleOffset,
                    geometry.triangleMaterialIds.begin() +
                        source.sourceTriangleOffset +
                        source.triangleCount);
            }
        }

        if (pageClusters.empty() ||
            pageVertices.empty() ||
            pageIndices.empty() ||
            pageSourceTriangleIds.empty() ||
            pageIndices.size() !=
                pageSourceTriangleIds.size() * 3u ||
            !FitsU32(pageClusters.size()) ||
            !FitsU32(pageVertices.size()) ||
            !FitsU32(pageIndices.size()) ||
            !FitsU32(pageSourceTriangleIds.size()))
            return false;

        BsxBlackMeshPagePayloadHeader header{};
        std::memcpy(header.magic, "BLKPGP01", 8);
        header.version = extended?kBlackMeshExtendedStreamPageVersion:kBlackMeshStreamPageVersion;
        BsxBlackMeshPagePayloadExtendedOffsets extension{};
        header.pageId = pageId;
        header.clusterCount =
            static_cast<std::uint32_t>(
                pageClusters.size());
        header.clusterStride =
            static_cast<std::uint32_t>(
                sizeof(BsxBlackMeshPagePayloadCluster));
        header.attributeMask =
            attributeMask;
        header.vertexCount =
            static_cast<std::uint32_t>(
                pageVertices.size());
        header.indexCount =
            static_cast<std::uint32_t>(
                pageIndices.size());
        header.triangleCount =
            static_cast<std::uint32_t>(
                pageSourceTriangleIds.size());
        header.residentBytes =
            page.payloadBytes;

        std::vector<std::uint8_t> pageData(
            sizeof(BsxBlackMeshPagePayloadHeader)+(extended?sizeof(extension):0u),
            0u);

        if (!AppendPagePayloadArray(
                pageData,
                pageClusters,
                header.clustersOffset) ||
            !AppendPagePayloadArray(
                pageData,
                pageVertices,
                header.verticesOffset) ||
            !AppendPagePayloadArray(
                pageData,
                pageIndices,
                header.indicesOffset) ||
            !AppendPagePayloadArray(
                pageData,
                pageSourceTriangleIds,
                header.sourceTriangleIdsOffset) ||
            !AppendPagePayloadArray(
                pageData,
                pageNormals,
                header.normalsOffset) ||
            !AppendPagePayloadArray(
                pageData,
                pageTangents,
                header.tangentsOffset) ||
            !AppendPagePayloadArray(
                pageData,
                pageTexcoords0,
                header.texcoords0Offset) ||
            !AppendPagePayloadArray(
                pageData,
                pageJointIndices,
                header.jointIndicesOffset) ||
            !AppendPagePayloadArray(
                pageData,
                pageJointWeights,
                header.jointWeightsOffset) ||
            !AppendPagePayloadArray(
                pageData,
                pageMaterialIds,
                header.materialIdsOffset) ||
            (extended &&
             (!AppendPagePayloadArray(pageData,pageJointIndices1,extension.jointIndices1Offset) ||
              !AppendPagePayloadArray(pageData,pageJointWeights1,extension.jointWeights1Offset))) ||
            !PadPagePayload16(pageData))
            return false;

        header.pageBytes =
            static_cast<std::uint64_t>(
                pageData.size());

        std::memcpy(
            pageData.data(),
            &header,
            sizeof(header));
        if(extended) std::memcpy(pageData.data()+sizeof(header),&extension,sizeof(extension));

        if (!PadPagePayload16(outData))
            return false;

        BsxBlackMeshPagePayloadDirectoryEntry entry{};
        entry.offset =
            static_cast<std::uint64_t>(
                outData.size());
        entry.sizeBytes =
            static_cast<std::uint64_t>(
                pageData.size());
        entry.residentBytes =
            page.payloadBytes;
        entry.clusterCount =
            page.clusterRefCount;
        entry.flags =
            page.pinned
                ? kBlackMeshPagePinnedFlag
                : 0u;

        if (pageData.size() >
            outData.max_size() - outData.size())
            return false;

        outData.insert(
            outData.end(),
            pageData.begin(),
            pageData.end());

        if (outData.size() >
            (std::numeric_limits<std::uint32_t>::max)())
            return false;

        outDirectory.push_back(entry);
    }

    return !outDirectory.empty() &&
           !outData.empty() &&
           FitsU32(outDirectory.size()) &&
           FitsU32(outData.size());
}
} // namespace

BlackMeshAssetResult WriteBlackMeshAsset(
    const std::wstring& path,
    const MeshData& sourceMesh,
    const GpuLodHierarchy& hierarchy,
    std::string& outError,
    const BlackMeshPageLayout* pageLayout) {
    BlackMeshAssetResult result;
    const bool extended=hierarchy.geometry.RequiresExtendedSkinning() ||
        !sourceMesh.jointIndices1.empty() || !sourceMesh.jointWeights1.empty() ||
        sourceMesh.jointInverseTransposeNormals || sourceMesh.dualQuaternionSkinning;
    if (extended && (sourceMesh.jointIndices1.empty() ||
                     hierarchy.geometry.jointIndices1.empty() ||
                     (pageLayout && !pageLayout->extendedSkinning))) {
        result.error = BlackMeshAssetError::invalidSourceMesh;
        outError = "WriteBlackMeshAsset: extended CPU hierarchy requires both skinning streams and compatible page layout";
        return result;
    }
    if (!Scene::ValidateMeshData(sourceMesh)) {
        result.error = BlackMeshAssetError::invalidSourceMesh;
        outError = "WriteBlackMeshAsset: source mesh failed validation";
        return result;
    }
    if (!ValidateGpuLodHierarchy(hierarchy,extended) ||
        (extended && !ValidExtendedBaseSkinning(sourceMesh,hierarchy))) {
        result.error = BlackMeshAssetError::invalidHierarchy;
        outError = "WriteBlackMeshAsset: GPU LOD hierarchy failed validation";
        return result;
    }

    const auto& geometry = hierarchy.geometry;
    if (!FitsU32(geometry.vertices.size()) ||
        !FitsU32(geometry.indices.size()) ||
        !FitsU32(geometry.clusters.size()) ||
        !FitsU32(geometry.sourceTriangleIds.size()) ||
        geometry.clusters.size() >=
            std::numeric_limits<std::uint32_t>::max() ||
        !FitsU32(hierarchy.clusterSourceTriangleIds.size()) ||
        !FitsU32(hierarchy.nodes.size()) ||
        !FitsU32(hierarchy.rootNodes.size()) ||
        !FitsU32(hierarchy.nodeSourceGroups.size())) {
        result.error = BlackMeshAssetError::numericOverflow;
        outError = "WriteBlackMeshAsset: payload exceeds 32-bit section counts";
        return result;
    }
    if (hierarchy.nodeSourceGroups.size() != hierarchy.nodes.size()) {
        result.error = BlackMeshAssetError::invalidHierarchy;
        outError = "WriteBlackMeshAsset: node provenance count mismatch";
        return result;
    }

    if (pageLayout &&
        (!FitsU32(pageLayout->pages.size()) ||
         !FitsU32(pageLayout->pageClusterIds.size()) ||
         !FitsU32(pageLayout->clusterToPage.size()) ||
         !FitsU32(pageLayout->clusterPayloadBytes.size()))) {
        result.error = BlackMeshAssetError::numericOverflow;
        outError =
            "WriteBlackMeshAsset: page layout exceeds 32-bit section counts";
        return result;
    }

    try {
        if (pageLayout &&
            !ValidatePageLayoutForHierarchy(*pageLayout, hierarchy)) {
            result.error = BlackMeshAssetError::invalidPayload;
            outError =
                "WriteBlackMeshAsset: page layout failed hierarchy validation";
            return result;
        }

        std::vector<BsxBlackMeshCluster> clusters;
        clusters.reserve(geometry.clusters.size());
        for (const auto& cluster : geometry.clusters) {
            clusters.push_back({
                cluster.vertexOffset,
                cluster.vertexCount,
                cluster.indexOffset,
                cluster.indexCount,
                cluster.sourceTriangleOffset,
                cluster.triangleCount,
                cluster.bounds
            });
        }

        std::vector<BsxBlackMeshNode> nodes;
        std::vector<BsxBlackMeshChildRef> childRefs;
        std::vector<std::uint32_t> coarseClusterIds;
        nodes.reserve(hierarchy.nodes.size());
        for (const auto& node : hierarchy.nodes) {
            if (!FitsU32(childRefs.size()) || !FitsU32(node.children.size()) ||
                !FitsU32(coarseClusterIds.size()) ||
                !FitsU32(node.coarseClusterIds.size()) ||
                childRefs.size() + node.children.size() >
                    std::numeric_limits<std::uint32_t>::max() ||
                coarseClusterIds.size() + node.coarseClusterIds.size() >
                    std::numeric_limits<std::uint32_t>::max()) {
                result.error = BlackMeshAssetError::numericOverflow;
                outError = "WriteBlackMeshAsset: flattened node arrays overflow";
                return result;
            }

            BsxBlackMeshNode diskNode{};
            diskNode.localGeometricError = node.localGeometricError;
            diskNode.cumulativeGeometricError = node.cumulativeGeometricError;
            diskNode.bounds = node.bounds;
            diskNode.level = node.level;
            diskNode.childOffset =
                static_cast<std::uint32_t>(childRefs.size());
            diskNode.childCount =
                static_cast<std::uint32_t>(node.children.size());
            diskNode.coarseClusterOffset =
                static_cast<std::uint32_t>(coarseClusterIds.size());
            diskNode.coarseClusterCount =
                static_cast<std::uint32_t>(node.coarseClusterIds.size());
            nodes.push_back(diskNode);

            for (const auto& child : node.children) {
                childRefs.push_back({
                    child.index,
                    child.kind == HierarchyChildKind::node ? 1u : 0u
                });
            }
            coarseClusterIds.insert(
                coarseClusterIds.end(),
                node.coarseClusterIds.begin(),
                node.coarseClusterIds.end());
        }

        std::vector<BsxBlackMeshSourceGroup> sourceGroups;
        sourceGroups.reserve(hierarchy.nodeSourceGroups.size());
        for (const auto& [level, group] : hierarchy.nodeSourceGroups)
            sourceGroups.push_back({level, group});

        BsxBlackMeshHeader header{};
        std::memcpy(header.magic, "BLKMESH1", 8);
        header.version = extended?kBlackMeshExtendedAssetPayloadVersion:kBlackMeshAssetPayloadVersion;
        if(extended) {
            if(geometry.jointInverseTransposeNormals) header.flags|=kBlackMeshInverseTransposeFlag;
            if(geometry.dualQuaternionSkinning) header.flags|=kBlackMeshDualQuaternionFlag;
        }
        header.baseClusterCount = hierarchy.baseClusterCount;
        header.geometryVertexCount =
            static_cast<std::uint32_t>(geometry.vertices.size());
        header.geometryIndexCount =
            static_cast<std::uint32_t>(geometry.indices.size());
        header.geometryClusterCount =
            static_cast<std::uint32_t>(geometry.clusters.size());
        header.sourceTriangleIdCount =
            static_cast<std::uint32_t>(geometry.sourceTriangleIds.size());
        header.nodeCount = static_cast<std::uint32_t>(nodes.size());
        header.childRefCount = static_cast<std::uint32_t>(childRefs.size());
        header.coarseClusterIdCount =
            static_cast<std::uint32_t>(coarseClusterIds.size());
        header.rootNodeCount =
            static_cast<std::uint32_t>(hierarchy.rootNodes.size());
        header.sourceGroupCount =
            static_cast<std::uint32_t>(sourceGroups.size());
        header.sourceTriangleCount = hierarchy.sourceTriangleCount;
        header.clusterAncestryIdCount =
            static_cast<std::uint32_t>(
                hierarchy.clusterSourceTriangleIds.size());

        BsxBlackMeshPageHeader pageHeader{};
        std::vector<BsxBlackMeshPage> diskPages;

        std::vector<
            BsxBlackMeshPagePayloadDirectoryEntry>
            pagePayloadDirectory;
        std::vector<std::uint8_t> pagePayloadData;

        if (pageLayout) {
            std::memcpy(pageHeader.magic, "BLKPAGE1", 8);
            pageHeader.version = extended?kBlackMeshExtendedPageLayoutVersion:kBlackMeshPagePayloadVersion;
            pageHeader.flags = extended?header.flags:0u;
            pageHeader.pageCount =
                static_cast<std::uint32_t>(pageLayout->pages.size());
            pageHeader.clusterRefCount =
                static_cast<std::uint32_t>(
                    pageLayout->pageClusterIds.size());
            pageHeader.clusterCount =
                static_cast<std::uint32_t>(
                    pageLayout->clusterToPage.size());
            pageHeader.reserved = 0u;
            pageHeader.totalPayloadBytes =
                pageLayout->totalPayloadBytes;
            pageHeader.pinnedPayloadBytes =
                pageLayout->pinnedPayloadBytes;

            diskPages.reserve(pageLayout->pages.size());

            for (const auto& page : pageLayout->pages) {
                diskPages.push_back({
                    page.firstClusterRef,
                    page.clusterRefCount,
                    page.payloadBytes,
                    page.pinned ? kBlackMeshPagePinnedFlag : 0u,
                    0u
                });
            }
        }
        if (pageLayout &&
            !BuildSerializedPagePayloads(
                hierarchy,
                *pageLayout,
                pagePayloadDirectory,
                pagePayloadData)) {
            result.error =
                BlackMeshAssetError::numericOverflow;
            outError =
                "WriteBlackMeshAsset: streamable page payload serialization failed";
            return result;
        }
        std::vector<BsxWriteSection> sections;
        sections.reserve(pageLayout ? 24u : 17u);
        sections.push_back({
            BsxSectionType::blackMeshHeader, 1u, &header, 1u,
            static_cast<std::uint32_t>(sizeof(header))
        });
        sections.push_back(Section(
            BsxSectionType::blackMeshGeometryVertices, geometry.vertices));
        sections.push_back(Section(
            BsxSectionType::blackMeshGeometryIndices, geometry.indices));
        sections.push_back(Section(
            BsxSectionType::blackMeshGeometryClusters, clusters));
        sections.push_back(Section(
            BsxSectionType::blackMeshSourceTriangleIds,
            geometry.sourceTriangleIds));
        if (!geometry.normals.empty())
            sections.push_back(Section(
                BsxSectionType::blackMeshGeometryNormals, geometry.normals));
        if (!geometry.tangents.empty())
            sections.push_back(Section(
                BsxSectionType::blackMeshGeometryTangents, geometry.tangents));
        if (!geometry.texcoords0.empty())
            sections.push_back(Section(
                BsxSectionType::blackMeshGeometryTexcoords0,
                geometry.texcoords0));
        if (!geometry.jointIndices.empty())
            sections.push_back(Section(
                BsxSectionType::blackMeshGeometryJointIndices,
                geometry.jointIndices));
        if (!geometry.jointWeights.empty())
            sections.push_back(Section(
                BsxSectionType::blackMeshGeometryJointWeights,
                geometry.jointWeights));
        if (!geometry.jointIndices1.empty())
            sections.push_back(Section(BsxSectionType::blackMeshGeometryJointIndices1,geometry.jointIndices1));
        if (!geometry.jointWeights1.empty())
            sections.push_back(Section(BsxSectionType::blackMeshGeometryJointWeights1,geometry.jointWeights1));
        if (!geometry.triangleMaterialIds.empty())
            sections.push_back(Section(
                BsxSectionType::blackMeshGeometryMaterialIds,
                geometry.triangleMaterialIds));
        sections.push_back(Section(
            BsxSectionType::blackMeshClusterAncestryOffsets,
            hierarchy.clusterSourceTriangleOffsets));
        sections.push_back(Section(
            BsxSectionType::blackMeshClusterAncestryIds,
            hierarchy.clusterSourceTriangleIds));
        sections.push_back(Section(BsxSectionType::blackMeshNodes, nodes));
        sections.push_back(Section(
            BsxSectionType::blackMeshChildRefs, childRefs));
        sections.push_back(Section(
            BsxSectionType::blackMeshCoarseClusterIds, coarseClusterIds));
        sections.push_back(Section(
            BsxSectionType::blackMeshRootNodes, hierarchy.rootNodes));
        sections.push_back(Section(
            BsxSectionType::blackMeshNodeSourceGroups, sourceGroups));
        if (pageLayout) {
            sections.push_back({
                BsxSectionType::blackMeshPageHeader,
                1u,
                &pageHeader,
                1u,
                static_cast<std::uint32_t>(sizeof(pageHeader))
            });

            sections.push_back(Section(
                BsxSectionType::blackMeshPageDirectory,
                diskPages));

            sections.push_back(Section(
                BsxSectionType::blackMeshPageClusterIds,
                pageLayout->pageClusterIds));

            sections.push_back(Section(
                BsxSectionType::blackMeshClusterToPage,
                pageLayout->clusterToPage));

            sections.push_back(Section(
                BsxSectionType::blackMeshClusterPageBytes,
                pageLayout->clusterPayloadBytes));
        }

        if (pageLayout) {
            sections.push_back(Section(
                BsxSectionType::blackMeshPagePayloadDirectory,
                pagePayloadDirectory));

            sections.push_back(Section(
                BsxSectionType::blackMeshPagePayloadData,
                pagePayloadData));
        }
        if (!MappedBsxAsset::WriteFileWithSections(
                path, sourceMesh, sections, outError)) {
            result.error = BlackMeshAssetError::writeFailed;
            return result;
        }
    } catch (const std::bad_alloc&) {
        result.error = BlackMeshAssetError::allocationFailed;
        outError = "WriteBlackMeshAsset: allocation failed";
        return result;
    }
    return result;
}

BlackMeshAssetResult LoadBlackMeshGpuLodHierarchy(
    const MappedBsxAsset& asset,
    GpuLodHierarchy& output,
    std::string& outError,bool allowExtendedCpuAsset) {
    BlackMeshAssetResult result;
    if (!asset.IsOpen() || !asset.Header() ||
        (asset.Header()->version != kBsxVersion2 &&
         !(allowExtendedCpuAsset && asset.Header()->version==kBsxVersion3))) {
        result.error = BlackMeshAssetError::invalidPayload;
        outError = "LoadBlackMeshGpuLodHierarchy: BSX v2 asset is not open";
        return result;
    }

    const BsxSectionEntry* headerSection = nullptr;
    if (!ExactSection(asset, BsxSectionType::blackMeshHeader, 1u,
                      sizeof(BsxBlackMeshHeader), headerSection)) {
        result.error = BlackMeshAssetError::missingSection;
        outError = "LoadBlackMeshGpuLodHierarchy: missing payload header";
        return result;
    }
    const auto* diskHeader =
        static_cast<const BsxBlackMeshHeader*>(
            asset.SectionData(headerSection));
    if (!diskHeader || std::memcmp(diskHeader->magic, "BLKMESH1", 8) != 0) {
        result.error = BlackMeshAssetError::invalidPayload;
        outError = "LoadBlackMeshGpuLodHierarchy: invalid payload magic";
        return result;
    }
    const bool extended=asset.Header()->version==kBsxVersion3;
    if (diskHeader->version != (extended?kBlackMeshExtendedAssetPayloadVersion:kBlackMeshAssetPayloadVersion)) {
        result.error = BlackMeshAssetError::unsupportedVersion;
        outError = "LoadBlackMeshGpuLodHierarchy: unsupported payload version";
        return result;
    }
    if ((!extended && (diskHeader->flags!=0u ||
         asset.FindSection(BsxSectionType::blackMeshGeometryJointIndices1) ||
         asset.FindSection(BsxSectionType::blackMeshGeometryJointWeights1))) ||
        (extended && ((diskHeader->flags&~kBlackMeshSkinningFlags)!=0u ||
         diskHeader->flags==kBlackMeshSkinningFlags)) ||
        diskHeader->baseClusterCount == 0u ||
        diskHeader->geometryVertexCount == 0u ||
        diskHeader->geometryIndexCount == 0u ||
        diskHeader->geometryClusterCount == 0u ||
        diskHeader->sourceTriangleIdCount == 0u ||
        diskHeader->nodeCount == 0u ||
        diskHeader->childRefCount == 0u ||
        diskHeader->coarseClusterIdCount == 0u ||
        diskHeader->rootNodeCount == 0u ||
        diskHeader->sourceGroupCount != diskHeader->nodeCount ||
        diskHeader->sourceTriangleCount == 0u ||
        diskHeader->clusterAncestryIdCount == 0u ||
        diskHeader->geometryClusterCount ==
            std::numeric_limits<std::uint32_t>::max()) {
        result.error = BlackMeshAssetError::invalidPayload;
        outError = "LoadBlackMeshGpuLodHierarchy: invalid payload summary";
        return result;
    }

    const BsxSectionEntry* vertexSection = nullptr;
    const BsxSectionEntry* indexSection = nullptr;
    const BsxSectionEntry* clusterSection = nullptr;
    const BsxSectionEntry* ancestrySection = nullptr;
    const BsxSectionEntry* clusterAncestryOffsetSection = nullptr;
    const BsxSectionEntry* clusterAncestryIdSection = nullptr;
    const BsxSectionEntry* nodeSection = nullptr;
    const BsxSectionEntry* childSection = nullptr;
    const BsxSectionEntry* coarseSection = nullptr;
    const BsxSectionEntry* rootSection = nullptr;
    const BsxSectionEntry* provenanceSection = nullptr;
    const bool mandatory =
        ExactSection(asset, BsxSectionType::blackMeshGeometryVertices,
                     diskHeader->geometryVertexCount, sizeof(MeshVertex),
                     vertexSection) &&
        ExactSection(asset, BsxSectionType::blackMeshGeometryIndices,
                     diskHeader->geometryIndexCount, sizeof(std::uint16_t),
                     indexSection) &&
        ExactSection(asset, BsxSectionType::blackMeshGeometryClusters,
                     diskHeader->geometryClusterCount,
                     sizeof(BsxBlackMeshCluster), clusterSection) &&
        ExactSection(asset, BsxSectionType::blackMeshSourceTriangleIds,
                     diskHeader->sourceTriangleIdCount,
                     sizeof(std::uint32_t), ancestrySection) &&
        ExactSection(asset,
                     BsxSectionType::blackMeshClusterAncestryOffsets,
                     diskHeader->geometryClusterCount + 1u,
                     sizeof(std::uint64_t),
                     clusterAncestryOffsetSection) &&
        ExactSection(asset,
                     BsxSectionType::blackMeshClusterAncestryIds,
                     diskHeader->clusterAncestryIdCount,
                     sizeof(std::uint32_t),
                     clusterAncestryIdSection) &&
        ExactSection(asset, BsxSectionType::blackMeshNodes,
                     diskHeader->nodeCount, sizeof(BsxBlackMeshNode),
                     nodeSection) &&
        ExactSection(asset, BsxSectionType::blackMeshChildRefs,
                     diskHeader->childRefCount,
                     sizeof(BsxBlackMeshChildRef), childSection) &&
        ExactSection(asset, BsxSectionType::blackMeshCoarseClusterIds,
                     diskHeader->coarseClusterIdCount,
                     sizeof(std::uint32_t), coarseSection) &&
        ExactSection(asset, BsxSectionType::blackMeshRootNodes,
                     diskHeader->rootNodeCount,
                     sizeof(std::uint32_t), rootSection) &&
        ExactSection(asset, BsxSectionType::blackMeshNodeSourceGroups,
                     diskHeader->sourceGroupCount,
                     sizeof(BsxBlackMeshSourceGroup), provenanceSection);
    if (!mandatory) {
        result.error = BlackMeshAssetError::missingSection;
        outError = "LoadBlackMeshGpuLodHierarchy: required section missing or mismatched";
        return result;
    }

    try {
        GpuLodHierarchy candidate;
        candidate.baseClusterCount = diskHeader->baseClusterCount;

        const auto* vertices =
            static_cast<const MeshVertex*>(asset.SectionData(vertexSection));
        candidate.geometry.vertices.assign(
            vertices, vertices + diskHeader->geometryVertexCount);

        const auto* indices =
            static_cast<const std::uint16_t*>(asset.SectionData(indexSection));
        candidate.geometry.indices.assign(
            indices, indices + diskHeader->geometryIndexCount);

        const auto* sourceTriangleIds =
            static_cast<const std::uint32_t*>(
                asset.SectionData(ancestrySection));
        candidate.geometry.sourceTriangleIds.assign(
            sourceTriangleIds,
            sourceTriangleIds + diskHeader->sourceTriangleIdCount);

        candidate.sourceTriangleCount = diskHeader->sourceTriangleCount;
        const auto* clusterAncestryOffsets =
            static_cast<const std::uint64_t*>(
                asset.SectionData(clusterAncestryOffsetSection));
        candidate.clusterSourceTriangleOffsets.assign(
            clusterAncestryOffsets,
            clusterAncestryOffsets +
                static_cast<std::size_t>(
                    diskHeader->geometryClusterCount) + 1u);
        const auto* clusterAncestryIds =
            static_cast<const std::uint32_t*>(
                asset.SectionData(clusterAncestryIdSection));
        candidate.clusterSourceTriangleIds.assign(
            clusterAncestryIds,
            clusterAncestryIds + diskHeader->clusterAncestryIdCount);

        if (!OptionalVectorSection(
                asset, BsxSectionType::blackMeshGeometryNormals,
                diskHeader->geometryVertexCount, candidate.geometry.normals) ||
            !OptionalVectorSection(
                asset, BsxSectionType::blackMeshGeometryTangents,
                diskHeader->geometryVertexCount, candidate.geometry.tangents) ||
            !OptionalVectorSection(
                asset, BsxSectionType::blackMeshGeometryTexcoords0,
                diskHeader->geometryVertexCount, candidate.geometry.texcoords0) ||
            !OptionalVectorSection(
                asset, BsxSectionType::blackMeshGeometryJointIndices,
                diskHeader->geometryVertexCount,
                candidate.geometry.jointIndices) ||
            !OptionalVectorSection(
                asset, BsxSectionType::blackMeshGeometryJointWeights,
                diskHeader->geometryVertexCount,
                candidate.geometry.jointWeights) ||
            !OptionalVectorSection(
                asset,BsxSectionType::blackMeshGeometryJointIndices1,
                diskHeader->geometryVertexCount,candidate.geometry.jointIndices1) ||
            !OptionalVectorSection(
                asset,BsxSectionType::blackMeshGeometryJointWeights1,
                diskHeader->geometryVertexCount,candidate.geometry.jointWeights1) ||
            (extended && (candidate.geometry.jointIndices1.empty() || candidate.geometry.jointWeights1.empty())) ||
            !OptionalVectorSection(
                asset, BsxSectionType::blackMeshGeometryMaterialIds,
                diskHeader->sourceTriangleIdCount,
                candidate.geometry.triangleMaterialIds) ||
            (candidate.geometry.jointIndices.empty() !=
             candidate.geometry.jointWeights.empty())) {
            result.error = BlackMeshAssetError::invalidPayload;
            outError =
                "LoadBlackMeshGpuLodHierarchy: optional geometry section mismatch";
            return result;
        }

        if(extended) {
            candidate.geometry.jointInverseTransposeNormals=(diskHeader->flags&kBlackMeshInverseTransposeFlag)!=0u;
            candidate.geometry.dualQuaternionSkinning=(diskHeader->flags&kBlackMeshDualQuaternionFlag)!=0u;
        }
        const auto* diskClusters =
            static_cast<const BsxBlackMeshCluster*>(
                asset.SectionData(clusterSection));
        candidate.geometry.clusters.reserve(
            diskHeader->geometryClusterCount);
        for (std::uint32_t i = 0; i < diskHeader->geometryClusterCount; ++i) {
            const auto& source = diskClusters[i];
            MeshCluster cluster{};
            cluster.vertexOffset = source.vertexOffset;
            cluster.vertexCount = source.vertexCount;
            cluster.indexOffset = source.indexOffset;
            cluster.indexCount = source.indexCount;
            cluster.sourceTriangleOffset = source.sourceTriangleOffset;
            cluster.triangleCount = source.triangleCount;
            cluster.bounds = source.bounds;
            candidate.geometry.clusters.push_back(cluster);
        }

        const auto* diskChildren =
            static_cast<const BsxBlackMeshChildRef*>(
                asset.SectionData(childSection));
        const auto* diskCoarseIds =
            static_cast<const std::uint32_t*>(
                asset.SectionData(coarseSection));
        const auto* diskNodes =
            static_cast<const BsxBlackMeshNode*>(
                asset.SectionData(nodeSection));
        candidate.nodes.reserve(diskHeader->nodeCount);
        for (std::uint32_t i = 0; i < diskHeader->nodeCount; ++i) {
            const auto& source = diskNodes[i];
            const std::uint64_t childEnd =
                static_cast<std::uint64_t>(source.childOffset) +
                source.childCount;
            const std::uint64_t coarseEnd =
                static_cast<std::uint64_t>(source.coarseClusterOffset) +
                source.coarseClusterCount;
            if (source.reserved != 0u ||
                childEnd > diskHeader->childRefCount ||
                coarseEnd > diskHeader->coarseClusterIdCount) {
                result.error = BlackMeshAssetError::invalidPayload;
                outError =
                    "LoadBlackMeshGpuLodHierarchy: node range exceeds flattened arrays";
                return result;
            }

            GpuLodHierarchyNode node{};
            node.level = source.level;
            node.bounds = source.bounds;
            node.localGeometricError = source.localGeometricError;
            node.cumulativeGeometricError =
                source.cumulativeGeometricError;
            node.children.reserve(source.childCount);
            for (std::uint32_t child = 0; child < source.childCount; ++child) {
                const auto& ref =
                    diskChildren[source.childOffset + child];
                if (ref.kind > 1u) {
                    result.error = BlackMeshAssetError::invalidPayload;
                    outError =
                        "LoadBlackMeshGpuLodHierarchy: invalid child kind";
                    return result;
                }
                node.children.push_back({
                    ref.index,
                    ref.kind == 1u ? HierarchyChildKind::node
                                   : HierarchyChildKind::cluster
                });
            }
            node.coarseClusterIds.assign(
                diskCoarseIds + source.coarseClusterOffset,
                diskCoarseIds + source.coarseClusterOffset +
                    source.coarseClusterCount);
            candidate.nodes.push_back(std::move(node));
        }

        const auto* roots =
            static_cast<const std::uint32_t*>(
                asset.SectionData(rootSection));
        candidate.rootNodes.assign(
            roots, roots + diskHeader->rootNodeCount);

        const auto* sourceGroups =
            static_cast<const BsxBlackMeshSourceGroup*>(
                asset.SectionData(provenanceSection));
        candidate.nodeSourceGroups.reserve(
            diskHeader->sourceGroupCount);
        for (std::uint32_t i = 0; i < diskHeader->sourceGroupCount; ++i)
            candidate.nodeSourceGroups.emplace_back(
                sourceGroups[i].level, sourceGroups[i].group);

        if (!ValidateGpuLodHierarchy(candidate,extended)) {
            result.error = BlackMeshAssetError::invalidHierarchy;
            outError =
                "LoadBlackMeshGpuLodHierarchy: reconstructed hierarchy failed validation";
            return result;
        }
        output = std::move(candidate);
    } catch (const std::bad_alloc&) {
        result.error = BlackMeshAssetError::allocationFailed;
        outError = "LoadBlackMeshGpuLodHierarchy: allocation failed";
        return result;
    }

    return result;
}

BlackMeshAssetResult LoadBlackMeshPageLayout(
    const MappedBsxAsset& asset,
    const GpuLodHierarchy& hierarchy,
    BlackMeshPageLayout& output,
    std::string& outError,bool allowExtendedCpuAsset) {
    BlackMeshAssetResult result;

    if (!asset.IsOpen() ||
        !asset.Header() ||
        (asset.Header()->version != kBsxVersion2 &&
         !(allowExtendedCpuAsset && asset.Header()->version==kBsxVersion3))) {
        result.error = BlackMeshAssetError::invalidPayload;
        outError =
            "LoadBlackMeshPageLayout: BSX v2 asset is not open";
        return result;
    }

    const BsxSectionEntry* headerSection = nullptr;

    if (!ExactSection(
            asset,
            BsxSectionType::blackMeshPageHeader,
            1u,
            sizeof(BsxBlackMeshPageHeader),
            headerSection)) {
        result.error = BlackMeshAssetError::missingSection;
        outError =
            "LoadBlackMeshPageLayout: missing page-layout header";
        return result;
    }

    const auto* diskHeader =
        static_cast<const BsxBlackMeshPageHeader*>(
            asset.SectionData(headerSection));

    const bool extended=asset.Header()->version==kBsxVersion3;
    const auto expectedFlags=(hierarchy.geometry.jointInverseTransposeNormals?kBlackMeshInverseTransposeFlag:0u) |
        (hierarchy.geometry.dualQuaternionSkinning?kBlackMeshDualQuaternionFlag:0u);
    if (!diskHeader ||
        std::memcmp(diskHeader->magic, "BLKPAGE1", 8) != 0 ||
        diskHeader->flags != (extended?expectedFlags:0u) ||
        diskHeader->reserved != 0u ||
        diskHeader->pageCount == 0u ||
        diskHeader->clusterCount == 0u ||
        diskHeader->clusterRefCount != diskHeader->clusterCount ||
        diskHeader->clusterCount !=
            hierarchy.geometry.clusters.size() ||
        diskHeader->pinnedPayloadBytes >
            diskHeader->totalPayloadBytes) {
        result.error = BlackMeshAssetError::invalidPayload;
        outError =
            "LoadBlackMeshPageLayout: invalid page-layout header";
        return result;
    }

    if (diskHeader->version != (extended?kBlackMeshExtendedPageLayoutVersion:kBlackMeshPagePayloadVersion)) {
        result.error = BlackMeshAssetError::unsupportedVersion;
        outError =
            "LoadBlackMeshPageLayout: unsupported page-layout version";
        return result;
    }

    const BsxSectionEntry* pageSection = nullptr;
    const BsxSectionEntry* clusterIdSection = nullptr;
    const BsxSectionEntry* clusterToPageSection = nullptr;
    const BsxSectionEntry* clusterBytesSection = nullptr;

    const bool mandatory =
        ExactSection(
            asset,
            BsxSectionType::blackMeshPageDirectory,
            diskHeader->pageCount,
            sizeof(BsxBlackMeshPage),
            pageSection) &&
        ExactSection(
            asset,
            BsxSectionType::blackMeshPageClusterIds,
            diskHeader->clusterRefCount,
            sizeof(std::uint32_t),
            clusterIdSection) &&
        ExactSection(
            asset,
            BsxSectionType::blackMeshClusterToPage,
            diskHeader->clusterCount,
            sizeof(std::uint32_t),
            clusterToPageSection) &&
        ExactSection(
            asset,
            BsxSectionType::blackMeshClusterPageBytes,
            diskHeader->clusterCount,
            sizeof(std::uint64_t),
            clusterBytesSection);

    if (!mandatory) {
        result.error = BlackMeshAssetError::missingSection;
        outError =
            "LoadBlackMeshPageLayout: required page section missing or mismatched";
        return result;
    }

    try {
        BlackMeshPageLayout candidate;
        candidate.extendedSkinning=extended;
        candidate.jointInverseTransposeNormals=(diskHeader->flags&kBlackMeshInverseTransposeFlag)!=0u;
        candidate.dualQuaternionSkinning=(diskHeader->flags&kBlackMeshDualQuaternionFlag)!=0u;

        const auto* diskPages =
            static_cast<const BsxBlackMeshPage*>(
                asset.SectionData(pageSection));

        candidate.pages.reserve(diskHeader->pageCount);

        for (std::uint32_t i = 0u;
             i < diskHeader->pageCount;
             ++i) {
            const auto& page = diskPages[i];

            if ((page.flags & ~kBlackMeshPagePinnedFlag) != 0u ||
                page.reserved != 0u) {
                result.error = BlackMeshAssetError::invalidPayload;
                outError =
                    "LoadBlackMeshPageLayout: invalid page flags";
                return result;
            }

            candidate.pages.push_back({
                page.firstClusterRef,
                page.clusterRefCount,
                page.payloadBytes,
                (page.flags & kBlackMeshPagePinnedFlag) != 0u
            });
        }

        const auto* pageClusterIds =
            static_cast<const std::uint32_t*>(
                asset.SectionData(clusterIdSection));

        candidate.pageClusterIds.assign(
            pageClusterIds,
            pageClusterIds + diskHeader->clusterRefCount);

        const auto* clusterToPage =
            static_cast<const std::uint32_t*>(
                asset.SectionData(clusterToPageSection));

        candidate.clusterToPage.assign(
            clusterToPage,
            clusterToPage + diskHeader->clusterCount);

        const auto* clusterBytes =
            static_cast<const std::uint64_t*>(
                asset.SectionData(clusterBytesSection));

        candidate.clusterPayloadBytes.assign(
            clusterBytes,
            clusterBytes + diskHeader->clusterCount);

        candidate.totalPayloadBytes =
            diskHeader->totalPayloadBytes;
        candidate.pinnedPayloadBytes =
            diskHeader->pinnedPayloadBytes;

        if (!ValidatePageLayoutForHierarchy(
                candidate,
                hierarchy)) {
            result.error = BlackMeshAssetError::invalidPayload;
            outError =
                "LoadBlackMeshPageLayout: reconstructed layout failed validation";
            return result;
        }

        output = std::move(candidate);
    } catch (const std::bad_alloc&) {
        result.error = BlackMeshAssetError::allocationFailed;
        outError =
            "LoadBlackMeshPageLayout: allocation failed";
        return result;
    }

    return result;
}
BlackMeshAssetResult GetBlackMeshPagePayloadFileRange(
    const MappedBsxAsset& asset,
    const BlackMeshPageLayout& layout,
    std::uint32_t pageId,
    BlackMeshPageFileRange& output,
    std::string& outError) {
    BlackMeshAssetResult result;

    if (!asset.IsOpen() ||
        !asset.Header() ||
        asset.Header()->version != (layout.extendedSkinning?kBsxVersion3:kBsxVersion2)) {
        result.error =
            BlackMeshAssetError::invalidPayload;
        outError =
            "GetBlackMeshPagePayloadFileRange: asset version does not match layout";
        return result;
    }

    if (layout.pages.empty() ||
        pageId >= layout.pages.size() ||
        !FitsU32(layout.pages.size())) {
        result.error =
            BlackMeshAssetError::invalidPayload;
        outError =
            "GetBlackMeshPagePayloadFileRange: invalid page ID/layout";
        return result;
    }

    const BsxSectionEntry* directorySection = nullptr;

    if (!ExactSection(
            asset,
            BsxSectionType::blackMeshPagePayloadDirectory,
            static_cast<std::uint32_t>(
                layout.pages.size()),
            sizeof(
                BsxBlackMeshPagePayloadDirectoryEntry),
            directorySection)) {
        result.error =
            BlackMeshAssetError::missingSection;
        outError =
            "GetBlackMeshPagePayloadFileRange: missing payload directory";
        return result;
    }

    const auto* dataSection =
        asset.FindSection(
            BsxSectionType::blackMeshPagePayloadData);

    if (!dataSection ||
        dataSection->version != 1u ||
        dataSection->elementStride !=
            sizeof(std::uint8_t) ||
        dataSection->elementCount == 0u ||
        dataSection->sizeBytes !=
            dataSection->elementCount) {
        result.error =
            BlackMeshAssetError::missingSection;
        outError =
            "GetBlackMeshPagePayloadFileRange: missing payload data";
        return result;
    }

    const auto* entries =
        static_cast<
            const BsxBlackMeshPagePayloadDirectoryEntry*>(
                asset.SectionData(directorySection));

    if (!entries ||
        !asset.SectionData(dataSection)) {
        result.error =
            BlackMeshAssetError::invalidPayload;
        outError =
            "GetBlackMeshPagePayloadFileRange: inaccessible payload sections";
        return result;
    }

    std::uint64_t previousEnd = 0u;

    for (std::uint32_t i = 0u;
         i < layout.pages.size();
         ++i) {
        const auto& entry = entries[i];
        const auto& page = layout.pages[i];

        std::uint64_t expectedOffset = 0u;

        if (!AlignPagePayload16(
                previousEnd,
                expectedOffset) ||
            entry.offset != expectedOffset ||
            entry.sizeBytes == 0u ||
            (entry.offset % 16u) != 0u ||
            (entry.sizeBytes % 16u) != 0u ||
            entry.offset >
                dataSection->sizeBytes ||
            entry.sizeBytes >
                dataSection->sizeBytes -
                    entry.offset ||
            entry.clusterCount !=
                page.clusterRefCount ||
            entry.residentBytes !=
                page.payloadBytes ||
            (entry.flags &
                ~kBlackMeshPagePinnedFlag) != 0u ||
            (((entry.flags &
                kBlackMeshPagePinnedFlag) != 0u) !=
                page.pinned)) {
            result.error =
                BlackMeshAssetError::invalidPayload;
            outError =
                "GetBlackMeshPagePayloadFileRange: invalid payload directory";
            return result;
        }

        const std::uint64_t clusterEnd =
            static_cast<std::uint64_t>(
                page.firstClusterRef) +
            page.clusterRefCount;

        if (page.clusterRefCount == 0u ||
            clusterEnd >
                layout.pageClusterIds.size()) {
            result.error =
                BlackMeshAssetError::invalidPayload;
            outError =
                "GetBlackMeshPagePayloadFileRange: page cluster range invalid";
            return result;
        }

        previousEnd =
            entry.offset + entry.sizeBytes;
    }

    if (previousEnd != dataSection->sizeBytes) {
        result.error =
            BlackMeshAssetError::invalidPayload;
        outError =
            "GetBlackMeshPagePayloadFileRange: payload directory does not cover blob";
        return result;
    }

    const auto& selected = entries[pageId];

    std::uint64_t absoluteOffset = 0u;

    if (!CheckedAddPageBytes(
            dataSection->offset,
            selected.offset,
            absoluteOffset)) {
        result.error =
            BlackMeshAssetError::numericOverflow;
        outError =
            "GetBlackMeshPagePayloadFileRange: absolute offset overflow";
        return result;
    }

    BlackMeshPageFileRange candidate;
    candidate.offset = absoluteOffset;
    candidate.sizeBytes = selected.sizeBytes;
    candidate.residentBytes =
        selected.residentBytes;
    candidate.pinned =
        (selected.flags &
            kBlackMeshPagePinnedFlag) != 0u;

    output = candidate;
    return result;
}

BlackMeshAssetResult DecodeBlackMeshPagePayload(
    std::span<const std::uint8_t> pageBytes,
    const BlackMeshPageLayout& layout,
    std::uint32_t pageId,
    BlackMeshPagePayload& output,
    std::string& outError) {
    BlackMeshAssetResult result;

    if (layout.pages.empty() ||
        pageId >= layout.pages.size()) {
        result.error =
            BlackMeshAssetError::invalidPayload;
        outError =
            "DecodeBlackMeshPagePayload: invalid page ID/layout";
        return result;
    }

    const auto& page =
        layout.pages[pageId];

    const std::uint64_t clusterEnd =
        static_cast<std::uint64_t>(
            page.firstClusterRef) +
        page.clusterRefCount;

    if (page.clusterRefCount == 0u ||
        clusterEnd >
            layout.pageClusterIds.size() ||
        pageBytes.size() <
            sizeof(BsxBlackMeshPagePayloadHeader)) {
        result.error =
            BlackMeshAssetError::invalidPayload;
        outError =
            "DecodeBlackMeshPagePayload: truncated page or invalid layout";
        return result;
    }

    BsxBlackMeshPagePayloadHeader header{};
    BsxBlackMeshPagePayloadExtendedOffsets extension{};
    const bool extended=layout.extendedSkinning;
    const std::size_t headerBytes=sizeof(header)+(extended?sizeof(extension):0u);
    if(pageBytes.size()<headerBytes) {
        result.error=BlackMeshAssetError::invalidPayload;
        outError="DecodeBlackMeshPagePayload: truncated extended header";
        return result;
    }
    if(extended) std::memcpy(&extension,pageBytes.data()+sizeof(header),sizeof(extension));

    std::memcpy(
        &header,
        pageBytes.data(),
        sizeof(header));

    if (std::memcmp(
            header.magic,
            "BLKPGP01",
            8) != 0 ||
        header.version != (extended?kBlackMeshExtendedStreamPageVersion:kBlackMeshStreamPageVersion) ||
        header.pageId != pageId ||
        header.clusterCount !=
            page.clusterRefCount ||
        header.clusterStride !=
            sizeof(
                BsxBlackMeshPagePayloadCluster) ||
        (header.attributeMask &
            ~(kPageAttributeMask|(extended?kPageAttributeExtendedMask:0u))) != 0u ||
        (extended && ((header.attributeMask&kPageAttributeSecondaryJoints)==0u ||
                      (header.attributeMask&kPageAttributeJoints)==0u ||
                      ((header.attributeMask&kPageAttributeInverseTranspose)!=0u)!=layout.jointInverseTransposeNormals ||
                      ((header.attributeMask&kPageAttributeDualQuaternion)!=0u)!=layout.dualQuaternionSkinning ||
                      (layout.jointInverseTransposeNormals && layout.dualQuaternionSkinning) ||
                      (layout.jointInverseTransposeNormals && (header.attributeMask&kPageAttributeNormals)==0u))) ||
        header.reserved != 0u ||
        header.vertexCount == 0u ||
        header.indexCount == 0u ||
        header.triangleCount == 0u ||
        static_cast<std::uint64_t>(
            header.triangleCount) * 3u !=
                header.indexCount ||
        header.residentBytes !=
            page.payloadBytes ||
        header.pageBytes !=
            static_cast<std::uint64_t>(
                pageBytes.size())) {
        result.error =
            BlackMeshAssetError::invalidPayload;
        outError =
            "DecodeBlackMeshPagePayload: invalid page payload header";
        return result;
    }

    std::uint64_t cursor = headerBytes;

    auto consume =
        [&](std::uint64_t actualOffset,
            std::uint64_t count,
            std::uint64_t stride) mutable {
            std::uint64_t expectedOffset = 0u;

            if (!AlignPagePayload16(
                    cursor,
                    expectedOffset) ||
                actualOffset != expectedOffset ||
                (count != 0u &&
                 stride >
                    (std::numeric_limits<
                        std::uint64_t>::max)() /
                        count))
                return false;

            const auto bytes =
                count * stride;

            if (actualOffset >
                    static_cast<std::uint64_t>(
                        pageBytes.size()) ||
                bytes >
                    static_cast<std::uint64_t>(
                        pageBytes.size()) -
                        actualOffset)
                return false;

            cursor =
                actualOffset + bytes;

            return true;
        };

    auto optional =
        [&](std::uint32_t flag,
            std::uint64_t actualOffset,
            std::uint64_t count,
            std::uint64_t stride) mutable {
            if ((header.attributeMask & flag) == 0u)
                return actualOffset == 0u;

            return consume(
                actualOffset,
                count,
                stride);
        };

    if (!consume(
            header.clustersOffset,
            header.clusterCount,
            sizeof(
                BsxBlackMeshPagePayloadCluster)) ||
        !consume(
            header.verticesOffset,
            header.vertexCount,
            sizeof(MeshVertex)) ||
        !consume(
            header.indicesOffset,
            header.indexCount,
            sizeof(std::uint16_t)) ||
        !consume(
            header.sourceTriangleIdsOffset,
            header.triangleCount,
            sizeof(std::uint32_t)) ||
        !optional(
            kPageAttributeNormals,
            header.normalsOffset,
            header.vertexCount,
            sizeof(MeshNormal)) ||
        !optional(
            kPageAttributeTangents,
            header.tangentsOffset,
            header.vertexCount,
            sizeof(MeshTangent)) ||
        !optional(
            kPageAttributeTexcoords0,
            header.texcoords0Offset,
            header.vertexCount,
            sizeof(MeshTexcoord)) ||
        !optional(
            kPageAttributeJoints,
            header.jointIndicesOffset,
            header.vertexCount,
            sizeof(MeshJointIndices)) ||
        !optional(
            kPageAttributeJoints,
            header.jointWeightsOffset,
            header.vertexCount,
            sizeof(MeshJointWeights)) ||
        !optional(
            kPageAttributeMaterials,
            header.materialIdsOffset,
            header.triangleCount,
            sizeof(std::uint32_t)) ||
        !optional(kPageAttributeSecondaryJoints,extension.jointIndices1Offset,
                  header.vertexCount,sizeof(MeshJointIndices)) ||
        !optional(kPageAttributeSecondaryJoints,extension.jointWeights1Offset,
                  header.vertexCount,sizeof(MeshJointWeights))) {
        result.error =
            BlackMeshAssetError::invalidPayload;
        outError =
            "DecodeBlackMeshPagePayload: malformed stream offsets";
        return result;
    }

    std::uint64_t alignedEnd = 0u;

    if (!AlignPagePayload16(
            cursor,
            alignedEnd) ||
        alignedEnd !=
            static_cast<std::uint64_t>(
                pageBytes.size())) {
        result.error =
            BlackMeshAssetError::invalidPayload;
        outError =
            "DecodeBlackMeshPagePayload: page payload size mismatch";
        return result;
    }

    try {
        std::vector<
            BsxBlackMeshPagePayloadCluster>
            diskClusters;

        BlackMeshPagePayload candidate;

        candidate.pageId = pageId;
        candidate.residentBytes =
            page.payloadBytes;
        candidate.pinned =
            page.pinned;

        candidate.clusterIds.assign(
            layout.pageClusterIds.begin() +
                page.firstClusterRef,
            layout.pageClusterIds.begin() +
                page.firstClusterRef +
                page.clusterRefCount);

        if (!CopyPagePayloadArray(
                pageBytes,
                header.clustersOffset,
                header.clusterCount,
                diskClusters) ||
            !CopyPagePayloadArray(
                pageBytes,
                header.verticesOffset,
                header.vertexCount,
                candidate.geometry.vertices) ||
            !CopyPagePayloadArray(
                pageBytes,
                header.indicesOffset,
                header.indexCount,
                candidate.geometry.indices) ||
            !CopyPagePayloadArray(
                pageBytes,
                header.sourceTriangleIdsOffset,
                header.triangleCount,
                candidate.geometry.sourceTriangleIds)) {
            result.error =
                BlackMeshAssetError::invalidPayload;
            outError =
                "DecodeBlackMeshPagePayload: required stream copy failed";
            return result;
        }

        if ((header.attributeMask &
                kPageAttributeNormals) != 0u &&
            !CopyPagePayloadArray(
                pageBytes,
                header.normalsOffset,
                header.vertexCount,
                candidate.geometry.normals)) {
            result.error =
                BlackMeshAssetError::invalidPayload;
            outError =
                "DecodeBlackMeshPagePayload: normal stream copy failed";
            return result;
        }

        if ((header.attributeMask &
                kPageAttributeTangents) != 0u &&
            !CopyPagePayloadArray(
                pageBytes,
                header.tangentsOffset,
                header.vertexCount,
                candidate.geometry.tangents)) {
            result.error =
                BlackMeshAssetError::invalidPayload;
            outError =
                "DecodeBlackMeshPagePayload: tangent stream copy failed";
            return result;
        }

        if ((header.attributeMask &
                kPageAttributeTexcoords0) != 0u &&
            !CopyPagePayloadArray(
                pageBytes,
                header.texcoords0Offset,
                header.vertexCount,
                candidate.geometry.texcoords0)) {
            result.error =
                BlackMeshAssetError::invalidPayload;
            outError =
                "DecodeBlackMeshPagePayload: texcoord stream copy failed";
            return result;
        }

        if ((header.attributeMask &
                kPageAttributeJoints) != 0u &&
            (!CopyPagePayloadArray(
                 pageBytes,
                 header.jointIndicesOffset,
                 header.vertexCount,
                 candidate.geometry.jointIndices) ||
             !CopyPagePayloadArray(
                 pageBytes,
                 header.jointWeightsOffset,
                 header.vertexCount,
                 candidate.geometry.jointWeights))) {
            result.error =
                BlackMeshAssetError::invalidPayload;
            outError =
                "DecodeBlackMeshPagePayload: joint stream copy failed";
            return result;
        }

        if(extended) {
            candidate.geometry.jointInverseTransposeNormals=layout.jointInverseTransposeNormals;
            candidate.geometry.dualQuaternionSkinning=layout.dualQuaternionSkinning;
            if(!CopyPagePayloadArray(pageBytes,extension.jointIndices1Offset,header.vertexCount,candidate.geometry.jointIndices1) ||
               !CopyPagePayloadArray(pageBytes,extension.jointWeights1Offset,header.vertexCount,candidate.geometry.jointWeights1)) {
                result.error=BlackMeshAssetError::invalidPayload;
                outError="DecodeBlackMeshPagePayload: secondary joint pair copy failed";
                return result;
            }
            for(std::size_t i=0;i<candidate.geometry.jointWeights.size();++i) {
                double sum=0.0;
                const auto add=[&](const MeshJointWeights& weights) {
                    for(float v:weights) {
                        if(!std::isfinite(v) || v<0.0f || v>1.0f) return false;
                        sum+=v;
                    }
                    return true;
                };
                if(!add(candidate.geometry.jointWeights[i]) ||
                   !add(candidate.geometry.jointWeights1[i]) || std::abs(sum-1.0)>1.0e-4) {
                    result.error=BlackMeshAssetError::invalidPayload;
                    outError="DecodeBlackMeshPagePayload: invalid combined skinning weights";
                    return result;
                }
            }
        }
        if ((header.attributeMask &
                kPageAttributeMaterials) != 0u &&
            !CopyPagePayloadArray(
                pageBytes,
                header.materialIdsOffset,
                header.triangleCount,
                candidate.geometry.triangleMaterialIds)) {
            result.error =
                BlackMeshAssetError::invalidPayload;
            outError =
                "DecodeBlackMeshPagePayload: material stream copy failed";
            return result;
        }

        candidate.geometry.clusters.reserve(
            header.clusterCount);

        std::uint64_t expectedVertices = 0u;
        std::uint64_t expectedIndices = 0u;
        std::uint64_t expectedTriangles = 0u;
        std::uint64_t residentBytes = 0u;

        for (std::uint32_t i = 0u;
             i < header.clusterCount;
             ++i) {
            const auto& source =
                diskClusters[i];

            if (source.reserved != 0u ||
                source.logicalClusterId !=
                    candidate.clusterIds[i] ||
                source.vertexOffset !=
                    expectedVertices ||
                source.indexOffset !=
                    expectedIndices ||
                source.sourceTriangleOffset !=
                    expectedTriangles ||
                source.vertexCount == 0u ||
                source.triangleCount == 0u ||
                static_cast<std::uint64_t>(
                    source.triangleCount) * 3u !=
                    source.indexCount) {
                result.error =
                    BlackMeshAssetError::invalidPayload;
                outError =
                    "DecodeBlackMeshPagePayload: invalid cluster table";
                return result;
            }

            const std::uint64_t vertexEnd =
                static_cast<std::uint64_t>(
                    source.vertexOffset) +
                source.vertexCount;

            const std::uint64_t indexEnd =
                static_cast<std::uint64_t>(
                    source.indexOffset) +
                source.indexCount;

            const std::uint64_t triangleEnd =
                static_cast<std::uint64_t>(
                    source.sourceTriangleOffset) +
                source.triangleCount;

            if (vertexEnd >
                    candidate.geometry.vertices.size() ||
                indexEnd >
                    candidate.geometry.indices.size() ||
                triangleEnd >
                    candidate.geometry.sourceTriangleIds.size() ||
                source.logicalClusterId >=
                    layout.clusterPayloadBytes.size()) {
                result.error =
                    BlackMeshAssetError::invalidPayload;
                outError =
                    "DecodeBlackMeshPagePayload: cluster range exceeds page";
                return result;
            }

            std::uint64_t clusterBytes = 0u;

            if (!ClusterPayloadBytesFromMask(
                    source.vertexCount,
                    source.indexCount,
                    source.triangleCount,
                    header.attributeMask,
                    clusterBytes) ||
                clusterBytes !=
                    layout.clusterPayloadBytes[
                        source.logicalClusterId] ||
                !CheckedAddPageBytes(
                    residentBytes,
                    clusterBytes,
                    residentBytes)) {
                result.error =
                    BlackMeshAssetError::invalidPayload;
                outError =
                    "DecodeBlackMeshPagePayload: cluster resident-byte mismatch";
                return result;
            }

            for (std::uint32_t j = 0u;
                 j < source.indexCount;
                 ++j) {
                if (candidate.geometry.indices[
                        source.indexOffset + j] >=
                    source.vertexCount) {
                    result.error =
                        BlackMeshAssetError::invalidPayload;
                    outError =
                        "DecodeBlackMeshPagePayload: cluster-local index out of range";
                    return result;
                }
            }

            MeshCluster cluster{};
            cluster.vertexOffset =
                source.vertexOffset;
            cluster.vertexCount =
                source.vertexCount;
            cluster.indexOffset =
                source.indexOffset;
            cluster.indexCount =
                source.indexCount;
            cluster.sourceTriangleOffset =
                source.sourceTriangleOffset;
            cluster.triangleCount =
                source.triangleCount;
            cluster.bounds =
                source.bounds;

            candidate.geometry.clusters.push_back(
                cluster);

            expectedVertices +=
                source.vertexCount;
            expectedIndices +=
                source.indexCount;
            expectedTriangles +=
                source.triangleCount;
        }

        if (expectedVertices !=
                header.vertexCount ||
            expectedIndices !=
                header.indexCount ||
            expectedTriangles !=
                header.triangleCount ||
            residentBytes !=
                header.residentBytes) {
            result.error =
                BlackMeshAssetError::invalidPayload;
            outError =
                "DecodeBlackMeshPagePayload: aggregate page counts mismatch";
            return result;
        }

        output = std::move(candidate);
    }
    catch (const std::bad_alloc&) {
        result.error =
            BlackMeshAssetError::allocationFailed;
        outError =
            "DecodeBlackMeshPagePayload: allocation failed";
        return result;
    }

    return result;
}

bool ValidateBlackMeshPageAgainstHierarchy(
    const BlackMeshPagePayload& payload, const BlackMeshPageLayout& layout,
    const GpuLodHierarchy& hierarchy) noexcept {
    if (payload.pageId>=layout.pages.size()) return false;
    const auto& page=layout.pages[payload.pageId];
    const auto& actual=payload.geometry;
    const auto& expected=hierarchy.geometry;
    if (payload.pinned!=page.pinned || payload.residentBytes!=page.payloadBytes ||
        !page.clusterRefCount || payload.clusterIds.size()!=page.clusterRefCount ||
        actual.clusters.size()!=page.clusterRefCount ||
        layout.extendedSkinning!=expected.RequiresExtendedSkinning()||
        layout.jointInverseTransposeNormals!=expected.jointInverseTransposeNormals||
        layout.dualQuaternionSkinning!=expected.dualQuaternionSkinning||
        std::uint64_t(page.firstClusterRef)+page.clusterRefCount>layout.pageClusterIds.size() ||
        actual.jointInverseTransposeNormals!=expected.jointInverseTransposeNormals ||
        actual.dualQuaternionSkinning!=expected.dualQuaternionSkinning)
        return false;
    const auto sameSlice=[](const auto& a,std::size_t ai,const auto& b,std::size_t bi,std::size_t count){
        if(a.empty()||b.empty())return a.empty()&&b.empty();
        if(ai>a.size()||count>a.size()-ai||bi>b.size()||count>b.size()-bi)return false;
        return std::memcmp(a.data()+ai,b.data()+bi,count*sizeof(a[0]))==0;
    };
    const auto sameStreamSize=[](const auto& a,const auto& b,std::size_t count){
        return a.empty()==b.empty()&&(a.empty()||a.size()==count);
    };
    std::size_t v=0,i=0,t=0;
    for(std::size_t slot=0;slot<page.clusterRefCount;++slot){
        const auto cid=layout.pageClusterIds[std::size_t(page.firstClusterRef)+slot];
        if(cid>=expected.clusters.size()||cid>=layout.clusterToPage.size()||
           layout.clusterToPage[cid]!=payload.pageId||payload.clusterIds[slot]!=cid)return false;
        const auto& a=actual.clusters[slot];const auto& b=expected.clusters[cid];
        if(a.vertexOffset!=v||a.indexOffset!=i||a.sourceTriangleOffset!=t||
           !a.vertexCount||!a.indexCount||!a.triangleCount||
           a.vertexCount!=b.vertexCount||a.indexCount!=b.indexCount||a.triangleCount!=b.triangleCount||
           std::memcmp(&a.bounds,&b.bounds,sizeof(ClusterBounds)))return false;
        if(!sameSlice(actual.vertices,v,expected.vertices,b.vertexOffset,b.vertexCount)||
           !sameSlice(actual.indices,i,expected.indices,b.indexOffset,b.indexCount)||
           !sameSlice(actual.sourceTriangleIds,t,expected.sourceTriangleIds,b.sourceTriangleOffset,b.triangleCount)||
           !sameSlice(actual.normals,v,expected.normals,b.vertexOffset,b.vertexCount)||
           !sameSlice(actual.tangents,v,expected.tangents,b.vertexOffset,b.vertexCount)||
           !sameSlice(actual.texcoords0,v,expected.texcoords0,b.vertexOffset,b.vertexCount)||
           !sameSlice(actual.jointIndices,v,expected.jointIndices,b.vertexOffset,b.vertexCount)||
           !sameSlice(actual.jointWeights,v,expected.jointWeights,b.vertexOffset,b.vertexCount)||
           !sameSlice(actual.jointIndices1,v,expected.jointIndices1,b.vertexOffset,b.vertexCount)||
           !sameSlice(actual.jointWeights1,v,expected.jointWeights1,b.vertexOffset,b.vertexCount)||
           !sameSlice(actual.triangleMaterialIds,t,expected.triangleMaterialIds,b.sourceTriangleOffset,b.triangleCount))
            return false;
        v+=a.vertexCount;i+=a.indexCount;t+=a.triangleCount;
    }
    return v==actual.vertices.size()&&i==actual.indices.size()&&t==actual.sourceTriangleIds.size()&&
        sameStreamSize(actual.normals,expected.normals,v)&&sameStreamSize(actual.tangents,expected.tangents,v)&&
        sameStreamSize(actual.texcoords0,expected.texcoords0,v)&&sameStreamSize(actual.jointIndices,expected.jointIndices,v)&&
        sameStreamSize(actual.jointWeights,expected.jointWeights,v)&&sameStreamSize(actual.jointIndices1,expected.jointIndices1,v)&&
        sameStreamSize(actual.jointWeights1,expected.jointWeights1,v)&&sameStreamSize(actual.triangleMaterialIds,expected.triangleMaterialIds,t);
}

BlackMeshAssetResult LoadBlackMeshPagePayload(
    const MappedBsxAsset& asset,
    const BlackMeshPageLayout& layout,
    std::uint32_t pageId,
    BlackMeshPagePayload& output,
    std::string& outError) {
    BlackMeshPageFileRange range;

    const auto rangeResult =
        GetBlackMeshPagePayloadFileRange(
            asset,
            layout,
            pageId,
            range,
            outError);

    if (!rangeResult)
        return rangeResult;

    BlackMeshAssetResult result;

    const auto* dataSection =
        asset.FindSection(
            BsxSectionType::blackMeshPagePayloadData);

    const auto* sectionData =
        static_cast<const std::uint8_t*>(
            asset.SectionData(dataSection));

    if (!dataSection ||
        !sectionData ||
        range.offset < dataSection->offset) {
        result.error =
            BlackMeshAssetError::invalidPayload;
        outError =
            "LoadBlackMeshPagePayload: payload data unavailable";
        return result;
    }

    const auto relativeOffset =
        range.offset -
        dataSection->offset;

    if (relativeOffset >
            dataSection->sizeBytes ||
        range.sizeBytes >
            dataSection->sizeBytes -
                relativeOffset ||
        relativeOffset >
            static_cast<std::uint64_t>(
                (std::numeric_limits<std::size_t>::max)()) ||
        range.sizeBytes >
            static_cast<std::uint64_t>(
                (std::numeric_limits<std::size_t>::max)())) {
        result.error =
            BlackMeshAssetError::invalidPayload;
        outError =
            "LoadBlackMeshPagePayload: page range exceeds payload section";
        return result;
    }

    return DecodeBlackMeshPagePayload(
        std::span<const std::uint8_t>(
            sectionData +
                static_cast<std::size_t>(
                    relativeOffset),
            static_cast<std::size_t>(
                range.sizeBytes)),
        layout,
        pageId,
        output,
        outError);
}
BlackMeshAssetResult LoadBlackMeshRuntimeAsset(
    const MappedBsxAsset& asset,
    BlackMeshRuntimeAsset& output,
    std::string& outError,bool allowExtendedCpuAsset) {
    BlackMeshAssetResult result;
    if (!asset.IsOpen() || !asset.Header() ||
        !asset.Vertices() || !asset.Indices()) {
        result.error = BlackMeshAssetError::invalidPayload;
        outError = "LoadBlackMeshRuntimeAsset: mapped BSX payload is not open";
        return result;
    }

    const bool extended=asset.Header()->version==kBsxVersion3;
    if((asset.Header()->version!=kBsxVersion2 && !extended) ||
       (extended && !allowExtendedCpuAsset)) {
        result.error=BlackMeshAssetError::invalidPayload;
        outError="LoadBlackMeshRuntimeAsset: extended CPU assets require opt-in";
        return result;
    }

    try {
        auto sourceMesh = std::make_shared<MeshData>();
        const auto vertexCount = asset.VertexCount();
        const auto indexCount = asset.IndexCount();
        sourceMesh->vertices.assign(
            asset.Vertices(), asset.Vertices() + vertexCount);
        sourceMesh->indices.assign(
            asset.Indices(), asset.Indices() + indexCount);

        if (const auto* values = asset.Normals())
            sourceMesh->normals.assign(values, values + vertexCount);
        if (const auto* values = asset.Tangents())
            sourceMesh->tangents.assign(values, values + vertexCount);
        if (const auto* values = asset.Texcoords0())
            sourceMesh->texcoords0.assign(values, values + vertexCount);
        if (const auto* values = asset.JointIndices())
            sourceMesh->jointIndices.assign(values, values + vertexCount);
        if (const auto* values = asset.JointWeights())
            sourceMesh->jointWeights.assign(values, values + vertexCount);
        if(extended) {
            if(const auto* values=asset.JointIndices1())
                sourceMesh->jointIndices1.assign(values,values+vertexCount);
            if(const auto* values=asset.JointWeights1())
                sourceMesh->jointWeights1.assign(values,values+vertexCount);
        }
        if (const auto* values = asset.TriangleMaterialIds()) {
            const auto triangleCount = indexCount / 3u;
            sourceMesh->triangleMaterialIds.assign(
                values, values + triangleCount);
        }

        auto hierarchy = std::make_shared<GpuLodHierarchy>();
        const auto hierarchyResult =
            LoadBlackMeshGpuLodHierarchy(asset, *hierarchy, outError,allowExtendedCpuAsset);
        if (!hierarchyResult) return hierarchyResult;
        if(extended) {
            sourceMesh->jointInverseTransposeNormals=hierarchy->geometry.jointInverseTransposeNormals;
            sourceMesh->dualQuaternionSkinning=hierarchy->geometry.dualQuaternionSkinning;
        }
        if (!Scene::ValidateMeshData(*sourceMesh) ||
            (extended && !ValidExtendedBaseSkinning(*sourceMesh,*hierarchy))) {
            result.error = BlackMeshAssetError::invalidSourceMesh;
            outError =
                "LoadBlackMeshRuntimeAsset: reconstructed source mesh failed validation or does not match atlas";
            return result;
        }

        const auto sourceTriangleCount =
            static_cast<std::uint32_t>(sourceMesh->indices.size() / 3u);
        if (hierarchy->sourceTriangleCount != sourceTriangleCount) {
            result.error = BlackMeshAssetError::invalidPayload;
            outError =
                "LoadBlackMeshRuntimeAsset: hierarchy/source triangle count mismatch";
            return result;
        }


        std::shared_ptr<BlackMeshPageLayout> pageLayout;

        if (HasAnyPageSection(asset)) {
            pageLayout =
                std::make_shared<BlackMeshPageLayout>();

            const auto pageResult =
                LoadBlackMeshPageLayout(
                    asset,
                    *hierarchy,
                    *pageLayout,
                    outError,allowExtendedCpuAsset);

            if (!pageResult)
                return pageResult;
        }

        BlackMeshRuntimeAsset candidate;
        candidate.sourceMesh = std::move(sourceMesh);
        candidate.hierarchy = std::move(hierarchy);
        candidate.pageLayout = std::move(pageLayout);
        output = std::move(candidate);
    } catch (const std::bad_alloc&) {
        result.error = BlackMeshAssetError::allocationFailed;
        outError = "LoadBlackMeshRuntimeAsset: allocation failed";
        return result;
    }
    return result;
}

const char* BlackMeshAssetErrorMessage(BlackMeshAssetError error) noexcept {
    switch (error) {
    case BlackMeshAssetError::none: return "no error";
    case BlackMeshAssetError::invalidSourceMesh: return "invalid source mesh";
    case BlackMeshAssetError::invalidHierarchy: return "invalid GPU LOD hierarchy";
    case BlackMeshAssetError::invalidPayload: return "invalid Black-Mesh asset payload";
    case BlackMeshAssetError::missingSection: return "missing Black-Mesh asset section";
    case BlackMeshAssetError::unsupportedVersion: return "unsupported Black-Mesh payload version";
    case BlackMeshAssetError::numericOverflow: return "Black-Mesh asset numeric overflow";
    case BlackMeshAssetError::allocationFailed: return "Black-Mesh asset allocation failed";
    case BlackMeshAssetError::writeFailed: return "Black-Mesh asset write failed";
    }
    return "unknown Black-Mesh asset error";
}

} // namespace black::mesh
