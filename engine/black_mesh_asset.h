#pragma once

#include <span>
#include "black_mesh_gpu_lod.h"
#include "bsx_asset.h"

#include <cstdint>
#include <memory>
#include <string>

namespace black::mesh {

struct BlackMeshPageLayout;

inline constexpr std::uint32_t kBlackMeshAssetPayloadVersion = 1u;
inline constexpr std::uint32_t kBlackMeshExtendedAssetPayloadVersion = 2u;
inline constexpr std::uint32_t kBlackMeshExtendedPageLayoutVersion = 2u;
inline constexpr std::uint32_t kBlackMeshInverseTransposeFlag = 1u << 0;
inline constexpr std::uint32_t kBlackMeshDualQuaternionFlag = 1u << 1;
inline constexpr std::uint32_t kBlackMeshSkinningFlags =
    kBlackMeshInverseTransposeFlag | kBlackMeshDualQuaternionFlag;

struct alignas(8) BsxBlackMeshHeader {
    char magic[8]; // "BLKMESH1"
    std::uint32_t version;
    std::uint32_t flags;
    std::uint32_t baseClusterCount;
    std::uint32_t geometryVertexCount;
    std::uint32_t geometryIndexCount;
    std::uint32_t geometryClusterCount;
    std::uint32_t sourceTriangleIdCount;
    std::uint32_t nodeCount;
    std::uint32_t childRefCount;
    std::uint32_t coarseClusterIdCount;
    std::uint32_t rootNodeCount;
    std::uint32_t sourceGroupCount;
    std::uint32_t sourceTriangleCount;
    std::uint32_t clusterAncestryIdCount;
};
static_assert(sizeof(BsxBlackMeshHeader) == 64);

struct BsxBlackMeshCluster {
    std::uint32_t vertexOffset;
    std::uint32_t vertexCount;
    std::uint32_t indexOffset;
    std::uint32_t indexCount;
    std::uint32_t sourceTriangleOffset;
    std::uint32_t triangleCount;
    ClusterBounds bounds;
};
static_assert(sizeof(BsxBlackMeshCluster) == 72);

struct alignas(8) BsxBlackMeshNode {
    double localGeometricError;
    double cumulativeGeometricError;
    ClusterBounds bounds;
    std::uint32_t level;
    std::uint32_t childOffset;
    std::uint32_t childCount;
    std::uint32_t coarseClusterOffset;
    std::uint32_t coarseClusterCount;
    std::uint32_t reserved;
};
static_assert(sizeof(BsxBlackMeshNode) == 88);

struct BsxBlackMeshChildRef {
    std::uint32_t index;
    std::uint32_t kind; // 0 = cluster, 1 = node
};
static_assert(sizeof(BsxBlackMeshChildRef) == 8);

struct BsxBlackMeshSourceGroup {
    std::uint32_t level;
    std::uint32_t group;
};
static_assert(sizeof(BsxBlackMeshSourceGroup) == 8);

enum class BlackMeshAssetError : std::uint8_t {
    none,
    invalidSourceMesh,
    invalidHierarchy,
    invalidPayload,
    missingSection,
    unsupportedVersion,
    numericOverflow,
    allocationFailed,
    writeFailed,
};

struct BlackMeshAssetResult {
    BlackMeshAssetError error = BlackMeshAssetError::none;
    explicit operator bool() const noexcept {
        return error == BlackMeshAssetError::none;
    }
};

// Persists the original source mesh as the normal BSX base payload plus a
// flattened, validated GPU-LOD hierarchy in typed BSX v2 extension sections.
// Extended CPU assets use outer BSX v3, hierarchy v2 and optional page schema v2.
BlackMeshAssetResult WriteBlackMeshAsset(
    const std::wstring& path,
    const MeshData& sourceMesh,
    const GpuLodHierarchy& hierarchy,
    std::string& outError,
    const BlackMeshPageLayout* pageLayout = nullptr);

// Reconstructs the preprocessed hierarchy from an already-open mapped BSX.
// This skips recursive clustering/QEM preprocessing, but currently materializes
// vector containers; direct zero-copy renderer consumption is a later stage.
// Extended CPU assets require explicit opt-in; legacy renderer callers refuse.
BlackMeshAssetResult LoadBlackMeshGpuLodHierarchy(
    const MappedBsxAsset& asset,
    GpuLodHierarchy& output,
    std::string& outError,
    bool allowExtendedCpuAsset = false);

// Reconstructs deterministic virtual-page topology and exact cluster/page byte
// accounting. The supplied hierarchy must match the stored logical clusters.
BlackMeshAssetResult LoadBlackMeshPageLayout(
    const MappedBsxAsset& asset,
    const GpuLodHierarchy& hierarchy,
    BlackMeshPageLayout& output,
    std::string& outError,
    bool allowExtendedCpuAsset = false);
// Exact file byte range of one serialized Black-Mesh page payload.
// offset is absolute from the beginning of the BSX file, ready for later
// asynchronous random-access reads.
struct BlackMeshPageFileRange {
    std::uint64_t offset = 0;
    std::uint64_t sizeBytes = 0;
    std::uint64_t residentBytes = 0;
    bool pinned = false;
};

// One independently decoded logical page. Geometry offsets are page-local;
// clusterIds retain stable global Black-Mesh logical cluster identities.
struct BlackMeshPagePayload {
    std::uint32_t pageId = 0;
    std::uint64_t residentBytes = 0;
    bool pinned = false;
    std::vector<std::uint32_t> clusterIds;
    ClusteredMesh geometry;
};

// Resolves one page to an exact absolute BSX byte range without decoding its
// geometry. The persistent BlackMeshPageLayout is used as immutable metadata
// and is cross-checked against the serialized payload directory.
BlackMeshAssetResult GetBlackMeshPagePayloadFileRange(
    const MappedBsxAsset& asset,
    const BlackMeshPageLayout& layout,
    std::uint32_t pageId,
    BlackMeshPageFileRange& output,
    std::string& outError);

// Decodes one complete serialized page from caller-owned bytes. The decoder
// does not depend on MappedBsxAsset or file lifetime, making this the boundary
// used by future random-access/asynchronous I/O.
BlackMeshAssetResult DecodeBlackMeshPagePayload(
    std::span<const std::uint8_t> pageBytes,
    const BlackMeshPageLayout& layout,
    std::uint32_t pageId,
    BlackMeshPagePayload& output,
    std::string& outError);
// Verifies a decoded page against the immutable registered atlas, including
// its logical cluster identities, bounds and all authored streams. The check
// is allocation-free and does not read/materialize any other page.
bool ValidateBlackMeshPageAgainstHierarchy(
    const BlackMeshPagePayload& payload, const BlackMeshPageLayout& layout,
    const GpuLodHierarchy& hierarchy) noexcept;

// Decodes only one serialized page payload from the mapped BSX payload-data
// section. No recursive clustering/QEM preprocessing and no full-page-set
// materialization are performed.
BlackMeshAssetResult LoadBlackMeshPagePayload(
    const MappedBsxAsset& asset,
    const BlackMeshPageLayout& layout,
    std::uint32_t pageId,
    BlackMeshPagePayload& output,
    std::string& outError);
// Immutable pair reconstructed from one mapped BSX asset. Extended assets
// are CPU-only until streaming and GPU deformation are implemented. The
// source mesh and preprocessed hierarchy are copied out of the file mapping so
// the mapped file may be closed immediately after this function returns.
struct BlackMeshRuntimeAsset {
    std::shared_ptr<const MeshData> sourceMesh;
    std::shared_ptr<const GpuLodHierarchy> hierarchy;
    std::shared_ptr<const BlackMeshPageLayout> pageLayout;
    explicit operator bool() const noexcept {
        return sourceMesh && hierarchy;
    }
};

// Loads both the BSX base MeshData payload and its preprocessed Black-Mesh
// hierarchy transactionally. The hierarchy must cover the exact base-mesh
// triangle count. No recursive clustering/QEM preprocessing is performed.
BlackMeshAssetResult LoadBlackMeshRuntimeAsset(
    const MappedBsxAsset& asset,
    BlackMeshRuntimeAsset& output,
    std::string& outError,
    bool allowExtendedCpuAsset = false);

const char* BlackMeshAssetErrorMessage(BlackMeshAssetError error) noexcept;

} // namespace black::mesh
