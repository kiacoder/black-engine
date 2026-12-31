#include "black_mesh_asset.h"
#include "black_mesh_page_reader.h"
#include "black_mesh_streaming_runtime.h"
#include "black_mesh_gpu_page_cache.h"
#include "black_mesh_virtual_geometry_runtime.h"
#include <algorithm>
#include <chrono>
#include <thread>
#include "black_mesh_page_residency.h"
#include "black_mesh_recursive_spatial_lod.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>
#include <new>
#include <utility>
#include <string>
#include <string_view>
#include <windows.h>

// Controlled single-shot failures on the initialization test owner thread.
namespace { thread_local int initializationAllocationsUntilFailure = -1; }
void* operator new(std::size_t size) {
    if (initializationAllocationsUntilFailure == 0) {
        initializationAllocationsUntilFailure = -1;
        throw std::bad_alloc{};
    }
    if (initializationAllocationsUntilFailure > 0) --initializationAllocationsUntilFailure;
    if (auto* p = std::malloc(size ? size : 1u)) return p;
    throw std::bad_alloc{};
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p,std::size_t) noexcept { std::free(p); }

namespace {

int failures = 0;

void Check(bool value, const char* message) {
    if (!value) {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}

black::MeshData MakeGrid(std::uint32_t width, std::uint32_t height) {
    black::MeshData mesh;
    const std::uint32_t stride = width + 1u;
    for (std::uint32_t y = 0; y <= height; ++y) {
        for (std::uint32_t x = 0; x <= width; ++x) {
            mesh.vertices.push_back({
                {static_cast<float>(x), static_cast<float>(y), 0.0f},
                {0.25f, 0.65f, 0.9f}
            });
        }
    }
    for (std::uint32_t y = 0; y < height; ++y) {
        for (std::uint32_t x = 0; x < width; ++x) {
            const auto a = y * stride + x;
            const auto b = a + 1u;
            const auto c = a + stride;
            const auto d = c + 1u;
            mesh.indices.insert(mesh.indices.end(), {a,b,d,a,d,c});
        }
    }

    mesh.normals.resize(mesh.vertices.size(), {0.0f,0.0f,1.0f});
    mesh.tangents.resize(mesh.vertices.size(), {1.0f,0.0f,0.0f,1.0f});
    mesh.texcoords0.resize(mesh.vertices.size());
    mesh.jointIndices.resize(mesh.vertices.size(), {1u,3u,0u,0u});
    mesh.jointWeights.resize(mesh.vertices.size(), {0.7f,0.3f,0.0f,0.0f});
    for (std::uint32_t y = 0; y <= height; ++y)
        for (std::uint32_t x = 0; x <= width; ++x) {
            const auto i = y * stride + x;
            mesh.texcoords0[i] = {
                static_cast<float>(x) / static_cast<float>(width),
                static_cast<float>(y) / static_cast<float>(height)
            };
        }
    mesh.triangleMaterialIds.resize(mesh.indices.size()/3u, 10u);
    return mesh;
}

bool SameMeshData(const black::MeshData& a,const black::MeshData& b) {
    if (a.vertices.size() != b.vertices.size() ||
        a.indices != b.indices ||
        a.normals != b.normals ||
        a.tangents != b.tangents ||
        a.texcoords0 != b.texcoords0 ||
        a.jointIndices != b.jointIndices ||
        a.jointWeights != b.jointWeights ||
        a.triangleMaterialIds != b.triangleMaterialIds)
        return false;
    for (std::size_t i = 0; i < a.vertices.size(); ++i)
        if (std::memcmp(&a.vertices[i], &b.vertices[i],
                        sizeof(black::MeshVertex)) != 0)
            return false;
    return true;
}

bool SameBounds(const black::mesh::ClusterBounds& a,
                const black::mesh::ClusterBounds& b) {
    return std::memcmp(&a, &b, sizeof(a)) == 0;
}

bool SameHierarchy(const black::mesh::GpuLodHierarchy& a,
                   const black::mesh::GpuLodHierarchy& b) {
    if (a.baseClusterCount != b.baseClusterCount ||
        a.sourceTriangleCount != b.sourceTriangleCount ||
        a.clusterSourceTriangleOffsets != b.clusterSourceTriangleOffsets ||
        a.clusterSourceTriangleIds != b.clusterSourceTriangleIds ||
        a.rootNodes != b.rootNodes ||
        a.nodeSourceGroups != b.nodeSourceGroups ||
        a.geometry.indices != b.geometry.indices ||
        a.geometry.sourceTriangleIds != b.geometry.sourceTriangleIds ||
        a.geometry.normals != b.geometry.normals ||
        a.geometry.tangents != b.geometry.tangents ||
        a.geometry.texcoords0 != b.geometry.texcoords0 ||
        a.geometry.jointIndices != b.geometry.jointIndices ||
        a.geometry.jointWeights != b.geometry.jointWeights ||
        a.geometry.triangleMaterialIds != b.geometry.triangleMaterialIds ||
        a.geometry.vertices.size() != b.geometry.vertices.size() ||
        a.geometry.clusters.size() != b.geometry.clusters.size() ||
        a.nodes.size() != b.nodes.size())
        return false;

    for (std::size_t i = 0; i < a.geometry.vertices.size(); ++i)
        if (std::memcmp(&a.geometry.vertices[i], &b.geometry.vertices[i],
                        sizeof(black::MeshVertex)) != 0)
            return false;

    for (std::size_t i = 0; i < a.geometry.clusters.size(); ++i) {
        const auto& x = a.geometry.clusters[i];
        const auto& y = b.geometry.clusters[i];
        if (x.vertexOffset != y.vertexOffset ||
            x.vertexCount != y.vertexCount ||
            x.indexOffset != y.indexOffset ||
            x.indexCount != y.indexCount ||
            x.sourceTriangleOffset != y.sourceTriangleOffset ||
            x.triangleCount != y.triangleCount ||
            !SameBounds(x.bounds, y.bounds))
            return false;
    }

    for (std::size_t i = 0; i < a.nodes.size(); ++i) {
        const auto& x = a.nodes[i];
        const auto& y = b.nodes[i];
        if (x.level != y.level ||
            x.localGeometricError != y.localGeometricError ||
            x.cumulativeGeometricError != y.cumulativeGeometricError ||
            !SameBounds(x.bounds, y.bounds) ||
            x.coarseClusterIds != y.coarseClusterIds ||
            x.children.size() != y.children.size())
            return false;
        for (std::size_t child = 0; child < x.children.size(); ++child)
            if (x.children[child].index != y.children[child].index ||
                x.children[child].kind != y.children[child].kind)
                return false;
    }
    return true;
}

bool OverwriteAt(const std::wstring& path, std::uint64_t offset,
                 const void* data, DWORD bytes) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER position{};
    position.QuadPart = static_cast<LONGLONG>(offset);
    DWORD written = 0;
    const bool ok =
        SetFilePointerEx(file, position, nullptr, FILE_BEGIN) &&
        WriteFile(file, data, bytes, &written, nullptr) &&
        written == bytes;
    CloseHandle(file);
    return ok;
}

} // namespace

bool SamePageLayout(
    const black::mesh::BlackMeshPageLayout& a,
    const black::mesh::BlackMeshPageLayout& b) {
    if (a.pageClusterIds != b.pageClusterIds ||
        a.clusterToPage != b.clusterToPage ||
        a.clusterPayloadBytes != b.clusterPayloadBytes ||
        a.totalPayloadBytes != b.totalPayloadBytes ||
        a.pinnedPayloadBytes != b.pinnedPayloadBytes ||
        a.pages.size() != b.pages.size())
        return false;

    for (std::size_t i = 0u; i < a.pages.size(); ++i) {
        const auto& x = a.pages[i];
        const auto& y = b.pages[i];

        if (x.firstClusterRef != y.firstClusterRef ||
            x.clusterRefCount != y.clusterRefCount ||
            x.payloadBytes != y.payloadBytes ||
            x.pinned != y.pinned)
            return false;
    }

    return true;
}
template <typename T>
bool SameRawSlice(
    const std::vector<T>& local,
    std::size_t localOffset,
    const std::vector<T>& global,
    std::size_t globalOffset,
    std::size_t count) {
    if (localOffset > local.size() ||
        count > local.size() - localOffset ||
        globalOffset > global.size() ||
        count > global.size() - globalOffset)
        return false;

    if (count == 0u)
        return true;

    return std::memcmp(
        local.data() + localOffset,
        global.data() + globalOffset,
        count * sizeof(T)) == 0;
}

bool PagePayloadMatchesHierarchy(
    const black::mesh::BlackMeshPageLayout& layout,
    const black::mesh::GpuLodHierarchy& hierarchy,
    std::uint32_t pageId,
    const black::mesh::BlackMeshPagePayload& payload) {
    if (pageId >= layout.pages.size() ||
        payload.pageId != pageId ||
        payload.pinned != layout.pages[pageId].pinned ||
        payload.residentBytes !=
            layout.pages[pageId].payloadBytes)
        return false;

    const auto& page = layout.pages[pageId];
    const auto& source = hierarchy.geometry;
    const auto& decoded = payload.geometry;

    if (payload.clusterIds.size() !=
            page.clusterRefCount ||
        decoded.clusters.size() !=
            page.clusterRefCount)
        return false;

    std::size_t vertexCursor = 0u;
    std::size_t indexCursor = 0u;
    std::size_t triangleCursor = 0u;

    for (std::uint32_t i = 0u;
         i < page.clusterRefCount;
         ++i) {
        const auto logical =
            layout.pageClusterIds[
                page.firstClusterRef + i];

        if (logical >= source.clusters.size() ||
            payload.clusterIds[i] != logical)
            return false;

        const auto& expected =
            source.clusters[logical];
        const auto& actual =
            decoded.clusters[i];

        if (actual.vertexOffset != vertexCursor ||
            actual.indexOffset != indexCursor ||
            actual.sourceTriangleOffset !=
                triangleCursor ||
            actual.vertexCount !=
                expected.vertexCount ||
            actual.indexCount !=
                expected.indexCount ||
            actual.triangleCount !=
                expected.triangleCount)
            return false;

        if (!SameRawSlice(
                decoded.vertices,
                vertexCursor,
                source.vertices,
                expected.vertexOffset,
                expected.vertexCount) ||
            !SameRawSlice(
                decoded.indices,
                indexCursor,
                source.indices,
                expected.indexOffset,
                expected.indexCount) ||
            !SameRawSlice(
                decoded.sourceTriangleIds,
                triangleCursor,
                source.sourceTriangleIds,
                expected.sourceTriangleOffset,
                expected.triangleCount))
            return false;

        if (!source.normals.empty() &&
            !SameRawSlice(
                decoded.normals,
                vertexCursor,
                source.normals,
                expected.vertexOffset,
                expected.vertexCount))
            return false;

        if (!source.tangents.empty() &&
            !SameRawSlice(
                decoded.tangents,
                vertexCursor,
                source.tangents,
                expected.vertexOffset,
                expected.vertexCount))
            return false;

        if (!source.texcoords0.empty() &&
            !SameRawSlice(
                decoded.texcoords0,
                vertexCursor,
                source.texcoords0,
                expected.vertexOffset,
                expected.vertexCount))
            return false;

        if (!source.jointIndices.empty() &&
            (!SameRawSlice(
                 decoded.jointIndices,
                 vertexCursor,
                 source.jointIndices,
                 expected.vertexOffset,
                 expected.vertexCount) ||
             !SameRawSlice(
                 decoded.jointWeights,
                 vertexCursor,
                 source.jointWeights,
                 expected.vertexOffset,
                 expected.vertexCount)))
            return false;

        if (!source.triangleMaterialIds.empty() &&
            !SameRawSlice(
                decoded.triangleMaterialIds,
                triangleCursor,
                source.triangleMaterialIds,
                expected.sourceTriangleOffset,
                expected.triangleCount))
            return false;

        vertexCursor +=
            expected.vertexCount;
        indexCursor +=
            expected.indexCount;
        triangleCursor +=
            expected.triangleCount;
    }

    return vertexCursor ==
               decoded.vertices.size() &&
           indexCursor ==
               decoded.indices.size() &&
           triangleCursor ==
               decoded.sourceTriangleIds.size() &&
           decoded.normals.empty() ==
               source.normals.empty() &&
           decoded.tangents.empty() ==
               source.tangents.empty() &&
           decoded.texcoords0.empty() ==
               source.texcoords0.empty() &&
           decoded.jointIndices.empty() ==
               source.jointIndices.empty() &&
           decoded.jointWeights.empty() ==
               source.jointWeights.empty() &&
           decoded.triangleMaterialIds.empty() ==
               source.triangleMaterialIds.empty();
}
int main() {
    using namespace black::mesh;

    const auto source = MakeGrid(16, 8);
    RecursiveSpatialLodOptions options;
    options.maximumLevels = 2;
    options.minimumTriangles = 8;
    options.mergedClustering.maxTrianglesPerCluster = 16;
    options.spatial.maximumTrianglesPerGroup = 32;
    options.spatial.targetTriangleRatio = 0.6;
    options.spatial.parent.parentClustering.maxTrianglesPerCluster = 16;
    options.spatial.parent.geometricError.subdivisionDepth = 2;

    RecursiveSpatialLodHierarchy recursive;
    const auto built =
        BuildRecursiveSpatialLodHierarchy(source, recursive, options);
    Check(static_cast<bool>(built),
          "asset fixture builds recursive spatial LOD hierarchy");
    if (!built) return EXIT_FAILURE;

    std::vector<RecursiveSpatialLodGroupLink> links;
    const auto linked = BuildRecursiveSpatialLodGroupLinks(recursive, links);
    Check(static_cast<bool>(linked),
          "asset fixture builds persistent recursive group links");
    if (!linked) return EXIT_FAILURE;

    GpuLodHierarchy original;
    const auto gpuBuilt = BuildGpuLodHierarchy(recursive, links, original);
    Check(static_cast<bool>(gpuBuilt) && ValidateGpuLodHierarchy(original),
          "asset fixture builds a valid post-preprocess GPU hierarchy");
    if (!gpuBuilt) return EXIT_FAILURE;
    BlackMeshPageLayout pageLayout;
    BlackMeshPageLayoutOptions pageOptions;
    pageOptions.targetPageBytes = 2048u;

    const auto pagesBuilt =
        BuildBlackMeshPageLayout(
            original,
            pageLayout,
            pageOptions);

    Check(static_cast<bool>(pagesBuilt),
          "asset fixture builds deterministic virtual pages");
    if (!pagesBuilt) return EXIT_FAILURE;

    wchar_t tempDir[MAX_PATH]{};
    GetTempPathW(MAX_PATH, tempDir);
    const std::wstring path =
        std::wstring(tempDir) + L"black_mesh_preprocessed_roundtrip.bsx";

    std::string error;
    const auto written =
        WriteBlackMeshAsset(path, source, original, error, &pageLayout);
    if (!written) std::cerr << "WRITE ERROR: " << error << '\n';
    Check(static_cast<bool>(written),
          "preprocessed GPU hierarchy writes into BSX v2 sections");
    if (!written) return EXIT_FAILURE;

    black::MappedBsxAsset mapped;
    const bool opened = mapped.Open(path, error);
    if (!opened) std::cerr << "OPEN ERROR: " << error << '\n';
    Check(opened, "preprocessed BSX asset maps successfully");
    if (!opened) return EXIT_FAILURE;

    Check(mapped.Header()->version == black::kBsxVersion2,
          "preprocessed Black-Mesh payload uses BSX v2");
    Check(mapped.FindSection(black::BsxSectionType::blackMeshHeader) &&
          mapped.FindSection(black::BsxSectionType::blackMeshNodes) &&
          mapped.FindSection(black::BsxSectionType::blackMeshGeometryClusters) &&
          mapped.FindSection(black::BsxSectionType::blackMeshRootNodes),
          "mapped asset exposes required Black-Mesh hierarchy sections");
    Check(mapped.FindSection(
              black::BsxSectionType::blackMeshPageHeader) &&
          mapped.FindSection(
              black::BsxSectionType::blackMeshPageDirectory) &&
          mapped.FindSection(
              black::BsxSectionType::blackMeshPageClusterIds) &&
          mapped.FindSection(
              black::BsxSectionType::blackMeshClusterToPage) &&
          mapped.FindSection(
              black::BsxSectionType::blackMeshClusterPageBytes),
          "mapped asset exposes persisted Black-Mesh page topology");

    GpuLodHierarchy loaded;
    const auto loadedResult =
        LoadBlackMeshGpuLodHierarchy(mapped, loaded, error);
    if (!loadedResult) std::cerr << "LOAD ERROR: " << error << '\n';
    Check(static_cast<bool>(loadedResult),
          "mapped preprocessed hierarchy reconstructs without QEM rebuild");
    Check(ValidateGpuLodHierarchy(loaded),
          "reconstructed hierarchy passes the production validator");
    Check(SameHierarchy(original, loaded),
          "preprocessed hierarchy round-trip is structurally exact");
    BlackMeshPageLayout loadedPageLayout;

    const auto pagesLoaded =
        LoadBlackMeshPageLayout(
            mapped,
            loaded,
            loadedPageLayout,
            error);

    if (!pagesLoaded)
        std::cerr << "PAGE LOAD ERROR: " << error << '\n';

    Check(static_cast<bool>(pagesLoaded),
          "mapped BSX reconstructs persisted virtual page topology");
    Check(SamePageLayout(pageLayout, loadedPageLayout),
          "virtual page topology round-trip is structurally exact");
    Check(mapped.FindSection(
              black::BsxSectionType::
                  blackMeshPagePayloadDirectory) &&
          mapped.FindSection(
              black::BsxSectionType::
                  blackMeshPagePayloadData),
          "streamable payload directory and byte blob are present");

    BlackMeshPageFileRange firstPayloadRange;
    BlackMeshPagePayload firstPagePayload;

    std::uint64_t previousPayloadEnd = 0u;

    for (std::uint32_t pageId = 0u;
         pageId < pageLayout.pages.size();
         ++pageId) {
        BlackMeshPageFileRange range;

        const auto rangeResult =
            GetBlackMeshPagePayloadFileRange(
                mapped,
                loadedPageLayout,
                pageId,
                range,
                error);

        Check(static_cast<bool>(rangeResult),
              "each logical page resolves to an exact BSX byte range");

        if (!rangeResult)
            continue;

        Check(range.sizeBytes != 0u &&
              range.residentBytes ==
                  pageLayout.pages[pageId].payloadBytes &&
              range.pinned ==
                  pageLayout.pages[pageId].pinned,
              "page byte-range metadata matches logical residency metadata");

        if (pageId != 0u)
            Check(range.offset >= previousPayloadEnd,
                  "serialized page byte ranges are monotonic and non-overlapping");

        previousPayloadEnd =
            range.offset + range.sizeBytes;

        if (pageId == 0u)
            firstPayloadRange = range;
    }

    // BM-70: exact-range asynchronous reader integration, with owner-thread polling.
    {
        std::vector<BlackMeshPageFileRange> ranges;
        for (std::uint32_t id = 0; id < loadedPageLayout.pages.size(); ++id) {
            BlackMeshPageFileRange range;
            const auto ok = GetBlackMeshPagePayloadFileRange(
                mapped, loadedPageLayout, id, range, error);
            if (ok) ranges.push_back(range);
        }
        if (ranges.size() == loadedPageLayout.pages.size()) {
            BlackMeshPageReader reader;
            BlackMeshPageReader::Limits limits;
            limits.maxPending = 2;
            limits.maxBufferedBytes = 64ull * 1024 * 1024;
            Check(reader.Start(path, loadedPageLayout, ranges, limits, error),
                  "async reader starts with validated BSX page ranges");
            const auto accepted = reader.Request(0u);
            Check(accepted == BlackMeshPageReader::RequestResult::accepted,
                  "async page request accepted");
            Check(reader.Request(0u) == BlackMeshPageReader::RequestResult::duplicate,
                  "async duplicate request coalesced");
            Check(reader.Request(static_cast<std::uint32_t>(ranges.size())) ==
                      BlackMeshPageReader::RequestResult::invalidPage,
                  "async invalid page rejected");
            BlackMeshPageReader::Completion completed;
            bool got = false;
            for (int retry = 0; retry < 2000 && !got; ++retry) {
                got = reader.Poll(completed);
                if (!got) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            Check(got && completed.success && completed.pageId == 0u &&
                      PagePayloadMatchesHierarchy(pageLayout, original, 0u,
                                                  completed.payload),
                  "async random-access page matches source hierarchy");
            const auto oldGeneration = reader.Generation();
            Check(reader.Request(0u) == BlackMeshPageReader::RequestResult::accepted,
                  "repeat async request accepted");
            reader.Cancel();
            Check(reader.Generation() != oldGeneration,
                  "async cancellation advances generation");
            BlackMeshPageReader::Completion stale;
            Check(!reader.Poll(stale), "canceled completion is not published");
            // Bounds and error tests use a separate reader so the verified
            // live source file remains unchanged.
            BlackMeshPageReader constrained;
            auto tiny = limits;
            tiny.maxBufferedBytes = 1;
            Check(!constrained.Start(path, loadedPageLayout, ranges, tiny, error),
                  "reader rejects ranges above configured byte budget");
            auto badRanges = ranges;
            badRanges[0].offset = UINT64_MAX - badRanges[0].sizeBytes;
            Check(constrained.Start(path, loadedPageLayout, badRanges, limits, error),
                  "reader accepts nonoverflowing range for asynchronous I/O validation");
            Check(constrained.Request(0u) ==
                      BlackMeshPageReader::RequestResult::accepted,
                  "bad-range request queues without blocking caller");
            BlackMeshPageReader::Completion failed;
            bool failedReady = false;
            for (int retry = 0; retry < 2000 && !failedReady; ++retry) {
                failedReady = constrained.Poll(failed);
                if (!failedReady)
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            Check(failedReady && !failed.success && !failed.error.empty(),
                  "out-of-file-range read fails without publishing a payload");
            constrained.Stop();
            reader.Stop();
            Check(reader.Request(0u) == BlackMeshPageReader::RequestResult::stopped,
                  "stopped async reader rejects new work");
            // BM-71: owner-thread streaming runtime couples decode success to
            // residency and makes pinned fallback readiness explicit.
            std::vector<std::uint32_t> streamable;
            for (std::uint32_t page = 0; page < loadedPageLayout.pages.size(); ++page)
                if (!loadedPageLayout.pages[page].pinned)
                    streamable.push_back(page);
            if (streamable.size() >= 2u) {
                BlackMeshStreamingRuntime streaming;
                const auto a = streamable[0];
                const auto b = streamable[1];
                const auto streamingBudget =
                    loadedPageLayout.pinnedPayloadBytes +
                    (std::max)(loadedPageLayout.pages[a].payloadBytes,
                               loadedPageLayout.pages[b].payloadBytes);
                Check(streaming.Initialize(path, loadedPageLayout, ranges,
                                           streamingBudget, limits, error),
                      "streaming runtime initializes and schedules pinned fallback");

                for (int retry = 0; retry < 4000 && !streaming.FallbackReady(); ++retry) {
                    streaming.Pump(static_cast<std::uint64_t>(retry + 1));
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
                Check(streaming.FallbackReady(),
                      "all pinned fallback pages are decoded before fallback is ready");

                Check(streaming.RequestPage(a, 5000u) !=
                          BlackMeshStreamingRuntime::RequestResult::failed,
                      "streamable page request enters async runtime");
                for (int retry = 0; retry < 4000 && !streaming.IsPageReady(a); ++retry) {
                    streaming.Pump(5001u + static_cast<std::uint64_t>(retry));
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
                Check(streaming.IsPageReady(a) &&
                      streaming.PagePayload(a) != nullptr,
                      "decoded non-pinned page commits to residency");

                Check(streaming.RequestPage(b, 10000u) !=
                          BlackMeshStreamingRuntime::RequestResult::failed,
                      "second streamable page request enters async runtime");
                for (int retry = 0; retry < 4000 && !streaming.IsPageReady(b); ++retry) {
                    streaming.Pump(10001u + static_cast<std::uint64_t>(retry));
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
                Check(streaming.IsPageReady(b) && !streaming.IsPageReady(a),
                      "LRU eviction removes the evicted CPU payload with residency");
                Check(streaming.FallbackReady(),
                      "pinned fallback survives streamable-page eviction");
                streaming.Stop();

                auto runtimeBadRanges = ranges;
                runtimeBadRanges[a].offset =
                    UINT64_MAX - runtimeBadRanges[a].sizeBytes;
                BlackMeshStreamingRuntime failingRuntime;
                Check(failingRuntime.Initialize(path, loadedPageLayout,
                                                runtimeBadRanges,
                                                streamingBudget, limits, error),
                      "failure runtime initializes with structurally valid ranges");
                for (int retry = 0; retry < 4000 &&
                     !failingRuntime.FallbackReady(); ++retry) {
                    failingRuntime.Pump(static_cast<std::uint64_t>(retry + 1));
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
                Check(failingRuntime.RequestPage(a, 9000u) !=
                          BlackMeshStreamingRuntime::RequestResult::failed,
                      "failing page request is queued asynchronously");
                for (int retry = 0; retry < 4000 &&
                     failingRuntime.FailureCount() == 0u; ++retry) {
                    failingRuntime.Pump(9001u + static_cast<std::uint64_t>(retry));
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
                Check(failingRuntime.FailureCount() > 0u &&
                      !failingRuntime.IsPageReady(a) &&
                      failingRuntime.Residency().PageState(a) ==
                          BlackMeshPageState::nonResident,
                      "failed async read rolls requested residency back transactionally");
                failingRuntime.Stop();
                // BM-72: real DeviceLocal page buffers + fence-gated readiness.
                std::vector<BlackMeshPagePayload> gpuPayloads(
                    loadedPageLayout.pages.size());
                bool gpuFixtureReady = true;
                for (std::uint32_t page = 0;
                     page < loadedPageLayout.pages.size(); ++page) {
                    if (!loadedPageLayout.pages[page].pinned &&
                        page != a && page != b)
                        continue;
                    const auto loaded = LoadBlackMeshPagePayload(
                        mapped, loadedPageLayout, page,
                        gpuPayloads[page], error);
                    Check(static_cast<bool>(loaded),
                          "GPU page fixture decodes required logical page");
                    gpuFixtureReady = gpuFixtureReady &&
                                      static_cast<bool>(loaded);
                }
                const auto gpuBytesFor = [&](std::uint32_t page) {
                    const auto& geometry = gpuPayloads[page].geometry;
                    return static_cast<std::uint64_t>(geometry.vertices.size()) *
                               sizeof(black::MeshVertex) +
                           static_cast<std::uint64_t>(geometry.indices.size()) *
                               sizeof(std::uint32_t) +
                           static_cast<std::uint64_t>(geometry.normals.size()) *
                               sizeof(black::MeshNormal) +
                           static_cast<std::uint64_t>(geometry.tangents.size()) *
                               sizeof(black::MeshTangent) +
                           static_cast<std::uint64_t>(geometry.texcoords0.size()) *
                               sizeof(black::MeshTexcoord) +
                           static_cast<std::uint64_t>(geometry.jointIndices.size()) *
                               sizeof(black::MeshJointIndices) +
                           static_cast<std::uint64_t>(geometry.jointWeights.size()) *
                               sizeof(black::MeshJointWeights) +
                           static_cast<std::uint64_t>(geometry.triangleMaterialIds.size()) *
                               sizeof(std::uint32_t);
                };

                if (gpuFixtureReady) {
                    std::uint64_t pinnedGpuBytes = 0;
                    for (std::uint32_t page = 0;
                         page < loadedPageLayout.pages.size(); ++page)
                        if (loadedPageLayout.pages[page].pinned)
                            pinnedGpuBytes += gpuBytesFor(page);
                    const auto gpuBudget =
                        pinnedGpuBytes +
                        (std::max)(gpuBytesFor(a), gpuBytesFor(b));

                    const auto runGpuCache = [&](black::rhi::IDevice& device) {
                        // Two prepared pages must stay invisible until one
                        // actual submission. The old one-page API still works.
                        BlackMeshGpuPageCache batched;
                        Check(bool(batched.Initialize(device,loadedPageLayout,pinnedGpuBytes+gpuBytesFor(a)+gpuBytesFor(b))),
                              "batch cache initializes");
                        const auto beforeBatch=device.LastSubmittedSerial();
                        Check(batched.BeginUploadBatch(2)&&
                              bool(batched.QueueUploadPage(gpuPayloads[a],1))&&
                              bool(batched.QueueUploadPage(gpuPayloads[b],1))&&
                              !batched.IsPageResident(a)&&!batched.IsPageResident(b)&&
                              batched.ResidentBytes()==0&&device.LastSubmittedSerial()==beforeBatch,
                              "two pages prepared without publication or submission");
                        Check(bool(batched.FinishUploadBatch())&&batched.UploadSubmissionCount()==1&&
                              device.LastSubmittedSerial()==beforeBatch+1&&batched.WaitPageReady(a)&&batched.WaitPageReady(b)&&
                              batched.ResidentBytes()==gpuBytesFor(a)+gpuBytesFor(b),
                              "two ready pages share one submission with exact bytes accounting");
                        batched.Reset();
                        // Opt-in packed streams leave the legacy whole-buffer
                        // cache unchanged but read back every stream from one
                        // actual resource with exact aligned offsets.
                        BlackMeshGpuPageCache packedCache;
                        Check(bool(packedCache.Initialize(device,loadedPageLayout,gpuBytesFor(a)+2048,true)),
                              "packed page cache initializes");
                        Check(bool(packedCache.UploadPage(gpuPayloads[a],1))&&packedCache.WaitPageReady(a),
                              "packed rich page fence ready");
                        const auto packed=packedCache.PageView(a);
                        Check(packed.packedBuffer&&packed.vertices==packed.packedBuffer&&packed.indices==packed.packedBuffer&&
                              packed.normals==packed.packedBuffer&&packed.tangents==packed.packedBuffer&&
                              packed.texcoords0==packed.packedBuffer&&packed.jointIndices==packed.packedBuffer&&
                              packed.jointWeights==packed.packedBuffer&&packed.triangleMaterialIds==packed.packedBuffer&&
                              packed.gpuBytes==packed.packedLayout.bytes&&packed.gpuBytes>=gpuBytesFor(a)&&
                              packedCache.ResidentBytes()==packed.gpuBytes,"one packed buffer and exact padded budget accounting");
                        const auto& geom=gpuPayloads[a].geometry;
                        std::vector<std::uint32_t> indices32(geom.indices.begin(),geom.indices.end());
                        const std::array<const void*,8> streamData{geom.vertices.data(),indices32.data(),geom.normals.data(),
                            geom.tangents.data(),geom.texcoords0.data(),geom.jointIndices.data(),geom.jointWeights.data(),
                            geom.triangleMaterialIds.data()};
                        const std::array<std::uint64_t,8> sizes{
                            geom.vertices.size()*sizeof(black::MeshVertex),indices32.size()*4ull,
                            geom.normals.size()*sizeof(black::MeshNormal),geom.tangents.size()*sizeof(black::MeshTangent),
                            geom.texcoords0.size()*sizeof(black::MeshTexcoord),geom.jointIndices.size()*sizeof(black::MeshJointIndices),
                            geom.jointWeights.size()*sizeof(black::MeshJointWeights),geom.triangleMaterialIds.size()*4ull};
                        black::rhi::BufferDesc readDesc{};
                        readDesc.sizeBytes=packed.gpuBytes;
                        readDesc.usage=static_cast<std::uint16_t>(black::rhi::BufferUsage::CopyDestination);
                        readDesc.residency=black::rhi::MemoryResidency::Readback;
                        const auto readback=device.CreateBuffer(readDesc);
                        const auto copy=device.BeginCommandList();
                        bool copied=readback&&copy&&device.TransitionBuffer(copy,packed.packedBuffer,black::rhi::BufferState::CopySource)&&
                            device.TransitionBuffer(copy,readback,black::rhi::BufferState::CopyDestination)&&
                            device.CopyBuffer(copy,packed.packedBuffer,0,readback,0,packed.gpuBytes)&&
                            device.TransitionBuffer(copy,readback,black::rhi::BufferState::HostRead);
                        if(copied)device.EndCommandList(copy);
                        const auto serial=copied?device.Submit(copy):0;
                        std::vector<std::uint8_t> actual(static_cast<std::size_t>(packed.gpuBytes));
                        bool exact=serial&&device.WaitForValue(serial)&&device.ReadBuffer(readback,0,actual.data(),actual.size());
                        std::uint64_t previousEnd=0;
                        for(std::size_t i=0;exact&&i<sizes.size();++i){
                            const auto& span=packed.packedLayout.streams[i];
                            exact=span.bytes==sizes[i]&&span.offset%256==0&&span.offset>=previousEnd&&
                                span.offset<=actual.size()&&span.bytes<=actual.size()-span.offset&&
                                std::memcmp(actual.data()+span.offset,streamData[i],static_cast<std::size_t>(span.bytes))==0;
                            if(exact)for(auto byte=previousEnd;byte<span.offset;++byte)exact&=actual[byte]==0;
                            previousEnd=span.offset+span.bytes;
                        }
                        Check(exact&&previousEnd==packed.gpuBytes,"all eight physical page streams and padding byte-exact");
                        std::cout<<"Packed page streams 8 in one buffer bytes="<<packed.gpuBytes<<" exact="<<exact<<"\n";
                        if(readback)device.Destroy(readback);
                        packedCache.Reset();
                        BlackMeshGpuPageCache tightCache;
                        Check(bool(tightCache.Initialize(device,loadedPageLayout,gpuBytesFor(a),true))&&
                              bool(tightCache.UploadPage(gpuPayloads[a],1))&&tightCache.WaitPageReady(a)&&
                              !tightCache.PageView(a).packedBuffer&&tightCache.ResidentBytes()==gpuBytesFor(a),
                              "tight preexisting budget preserves separate-stream fallback");
                        tightCache.Reset();
                        BlackMeshGpuPageCache cache;
                        const auto cacheInit = cache.Initialize(
                            device, loadedPageLayout, gpuBudget);
                        Check(static_cast<bool>(cacheInit),
                              "GPU page cache initializes with bounded budget");
                        if (!cacheInit) return;

                        for (std::uint32_t page = 0;
                             page < loadedPageLayout.pages.size(); ++page) {
                            if (!loadedPageLayout.pages[page].pinned)
                                continue;
                            const auto uploaded = cache.UploadPage(
                                gpuPayloads[page], 1u + page);
                            Check(static_cast<bool>(uploaded) &&
                                  cache.WaitPageReady(page),
                                  "pinned page upload reaches fence-complete GPU readiness");
                            Check(!cache.EvictPage(page),
                                  "GPU pinned fallback page cannot be evicted");
                        }
                        Check(cache.PinnedBytes() == pinnedGpuBytes,
                              "GPU cache accounts exact pinned geometry/attribute bytes");

                        const auto uploadedA =
                            cache.UploadPage(gpuPayloads[a], 100u);
                        Check(static_cast<bool>(uploadedA) &&
                              cache.WaitPageReady(a) &&
                              cache.IsPageResident(a),
                              "streamable page A becomes GPU-ready after upload fence");
                        const auto firstClusterA =
                            loadedPageLayout.pageClusterIds[
                                loadedPageLayout.pages[a].firstClusterRef];
                        const auto* drawA =
                            cache.ClusterDraw(firstClusterA);
                        const auto pageViewA = cache.PageView(a);
                        Check(drawA && drawA->clusterId == firstClusterA &&
                              drawA->indexCount != 0u,
                              "GPU-ready page exposes stable global cluster draw metadata");
                        Check(pageViewA.vertices && pageViewA.indices &&
                              pageViewA.normals && pageViewA.tangents &&
                              pageViewA.texcoords0 && pageViewA.jointIndices &&
                              pageViewA.jointWeights &&
                              pageViewA.triangleMaterialIds &&
                              pageViewA.gpuBytes == gpuBytesFor(a),
                              "rich GPU page exposes fence-resident material/deformation sidecars with exact byte accounting");

                        const auto beforeCancel=device.LastSubmittedSerial();
                        Check(cache.BeginUploadBatch(1)&&bool(cache.QueueUploadPage(gpuPayloads[b],199u))&&
                              cache.IsPageResident(a)&&!cache.IsPageResident(b),
                              "planned eviction remains transactional before submission");
                        cache.CancelUploadBatch();
                        Check(cache.IsPageResident(a)&&!cache.IsPageResident(b)&&
                              device.LastSubmittedSerial()==beforeCancel,
                              "cancel preserves old resident page and publishes no serial");
                        const auto uploadedB =
                            cache.UploadPage(gpuPayloads[b], 200u);
                        Check(static_cast<bool>(uploadedB) &&
                              cache.WaitPageReady(b),
                              "streamable page B becomes GPU-ready after upload fence");
                        Check(cache.IsPageResident(b) &&
                              !cache.IsPageResident(a) &&
                              cache.IsClusterResident(
                                  loadedPageLayout.pageClusterIds[
                                      loadedPageLayout.pages[b].firstClusterRef]),
                              "bounded GPU LRU evicts A while preserving B and pinned fallback");
                        Check(cache.ResidentBytes() <= cache.BudgetBytes() &&
                              cache.EvictionCount() >= 1u,
                              "GPU page cache stays within measured byte budget");
                        for (std::uint32_t page = 0;
                             page < loadedPageLayout.pages.size(); ++page)
                            if (loadedPageLayout.pages[page].pinned)
                                Check(cache.IsPageResident(page),
                                      "GPU pinned fallback survives streamable eviction");
                        cache.Reset();
                    };

                    const auto runVirtualRuntime = [&](black::rhi::IDevice& device) {
                        BlackMeshVirtualGeometryRuntime::Options options;
                        options.cpuBudgetBytes = streamingBudget;
                        options.gpuBudgetBytes = gpuBudget;
                        options.readerLimits = limits;
                        options.maxUploadsPerPump = 1u;
                        options.prefetchRadiusPages = 0u;

                        BlackMeshVirtualGeometryRuntime runtime;
                        const int startFailures=failures;
                        unsigned rejectedStarts=0,escapedAllocations=0;
                        error.reserve(256u);
                        for(int failAfter=0;failAfter<48;++failAfter) {
                            auto pathCopy=path;
                            auto layoutCopy=loadedPageLayout;
                            auto rangesCopy=ranges;
                            error.clear();
                            initializationAllocationsUntilFailure=failAfter;
                            bool started=false;
                            try {
                                started=runtime.Initialize(device,std::move(pathCopy),
                                    std::move(layoutCopy),std::move(rangesCopy),options,error);
                            } catch(const std::bad_alloc&) {
                                ++escapedAllocations;
                            }
                            initializationAllocationsUntilFailure=-1;
                            if(!started) {
                                ++rejectedStarts;
                                Check(runtime.CpuReadyBytes()==0u && runtime.GpuResidentBytes()==0u &&
                                      !runtime.FallbackReady() &&
                                      runtime.RequestPage(0u,1u,false)==BlackMeshVirtualGeometryRuntime::RequestResult::invalidPage,
                                      "failed virtual geometry start is stopped without residency");
                            }
                            runtime.Stop();
                        }
                        Check(escapedAllocations==0u&&rejectedStarts>0u,
                              "virtual geometry initialization returns allocation failures");
                        if(failures==startFailures)
                            std::cout<<"PASS: virtual geometry 48 initialization allocation fault points ("
                                     <<rejectedStarts<<" returned failure)\n";
                        Check(runtime.Initialize(
                                  device, path, loadedPageLayout, ranges,
                                  options, error),
                              "virtual geometry runtime initializes disk-to-GPU pipeline");
                        for (int retry = 0;
                             retry < 8000 && !runtime.FallbackReady(); ++retry) {
                            runtime.Pump(static_cast<std::uint64_t>(retry + 1));
                            std::this_thread::sleep_for(
                                std::chrono::milliseconds(1));
                        }
                        Check(runtime.FallbackReady(),
                              "virtual geometry runtime makes pinned CPU+GPU fallback ready");

                        const auto clusterA =
                            loadedPageLayout.pageClusterIds[
                                loadedPageLayout.pages[a].firstClusterRef];
                        const auto requestA =
                            runtime.RequestCluster(clusterA, 10000u, false);
                        Check(requestA !=
                                  BlackMeshVirtualGeometryRuntime::RequestResult::failed &&
                              requestA !=
                                  BlackMeshVirtualGeometryRuntime::RequestResult::invalidPage,
                              "cluster demand queues complete virtual-geometry pipeline");
                        for (int retry = 0;
                             retry < 8000 && !runtime.IsClusterReady(clusterA);
                             ++retry) {
                            runtime.Pump(
                                10001u + static_cast<std::uint64_t>(retry));
                            std::this_thread::sleep_for(
                                std::chrono::milliseconds(1));
                        }
                        const auto* clusterDraw = runtime.ClusterDraw(clusterA);
                        Check(runtime.IsClusterReady(clusterA) &&
                              clusterDraw &&
                              clusterDraw->clusterId == clusterA,
                              "disk request reaches fence-complete GPU cluster readiness");

                        const auto clusterB =
                            loadedPageLayout.pageClusterIds[
                                loadedPageLayout.pages[b].firstClusterRef];
                        Check(runtime.RequestCluster(clusterB, 20000u, false) !=
                                  BlackMeshVirtualGeometryRuntime::RequestResult::failed,
                              "second cluster demand queues under bounded working set");
                        for (int retry = 0;
                             retry < 8000 && !runtime.IsClusterReady(clusterB);
                             ++retry) {
                            runtime.Pump(
                                20001u + static_cast<std::uint64_t>(retry));
                            std::this_thread::sleep_for(
                                std::chrono::milliseconds(1));
                        }
                        Check(runtime.IsClusterReady(clusterB) &&
                              !runtime.IsClusterReady(clusterA) &&
                              runtime.FallbackReady() &&
                              runtime.GpuResidentBytes() <= options.gpuBudgetBytes,
                              "end-to-end bounded GPU working set evicts old demand but preserves fallback");
                        runtime.Stop();

                        // The first two streamable pages are consecutive because
                        // deterministic layout packs pinned pages first and then
                        // the non-pinned set. With room for both, a demand for A
                        // should speculatively bring B through the entire pipeline.
                        Check(b == a + 1u,
                              "streamable fixture exposes adjacent pages for prefetch");
                        if (b == a + 1u) {
                            BlackMeshVirtualGeometryRuntime::Options prefetchOptions;
                            prefetchOptions.cpuBudgetBytes =
                                loadedPageLayout.pinnedPayloadBytes +
                                loadedPageLayout.pages[a].payloadBytes +
                                loadedPageLayout.pages[b].payloadBytes;
                            prefetchOptions.gpuBudgetBytes =
                                pinnedGpuBytes + gpuBytesFor(a) + gpuBytesFor(b)+2048ull*loadedPageLayout.pages.size();
                            prefetchOptions.packGpuPageStreams=true;
                            prefetchOptions.readerLimits = limits;
                            prefetchOptions.maxUploadsPerPump = 2u;
                            prefetchOptions.prefetchRadiusPages = 1u;

                            // No Pump is needed to reproduce priority demotion:
                            // keep both explicit requests pending on the owner.
                            {
                                auto priorityOptions=prefetchOptions;
                                priorityOptions.prefetchRadiusPages=(std::numeric_limits<std::uint32_t>::max)();
                                BlackMeshVirtualGeometryRuntime priorityRuntime;
                                const bool initialized=priorityRuntime.Initialize(device,path,loadedPageLayout,
                                    ranges,priorityOptions,error);
                                Check(initialized,"priority fixture initializes with maximum neighbor radius");
                                if(initialized){
                                    using RR=BlackMeshVirtualGeometryRuntime::RequestResult;
                                    Check(priorityRuntime.RequestPage(b,40000u,false)!=RR::failed &&
                                          priorityRuntime.RequestPage(a,30000u,true)!=RR::failed,
                                          "explicit newer B demand and older neighboring A demand queue");
                                    Check(priorityRuntime.PageDemandSerialV1(b)==std::optional<std::uint64_t>{40000u} &&
                                          priorityRuntime.PageDemandSerialV1(a)==std::optional<std::uint64_t>{30000u},
                                          "neighbor prefetch preserves newer B demand without radius wrap");
                                    const std::array<std::uint32_t,1> speculative{b};
                                    Check(priorityRuntime.PrefetchPages(speculative,100u)&&
                                          priorityRuntime.PageDemandSerialV1(b)==std::optional<std::uint64_t>{40000u},
                                          "explicit refinement prefetch cannot demote demand");
                                    Check(priorityRuntime.RequestPage(a,20u,false)!=RR::failed &&
                                          priorityRuntime.PageDemandSerialV1(a)==std::optional<std::uint64_t>{30000u},
                                          "out-of-order direct request preserves newest demand");
                                    const auto before=priorityRuntime.RefinementPrefetchRequestCount();
                                    const std::array<std::uint32_t,2> invalid{a,(std::numeric_limits<std::uint32_t>::max)()};
                                    Check(!priorityRuntime.PrefetchPages(invalid,50000u)&&
                                          priorityRuntime.RefinementPrefetchRequestCount()==before&&
                                          priorityRuntime.PageDemandSerialV1(a)==std::optional<std::uint64_t>{30000u},
                                          "invalid batch preflights without changing demand");
                                    Check(priorityRuntime.SetActivePages(speculative,40001u)&&
                                          priorityRuntime.RequestPage(a,50000u,true)!=RR::failed &&
                                          priorityRuntime.PageDemandSerialV1(b)==std::optional<std::uint64_t>{40001u},
                                          "speculation does not overwrite active B demand");
                                    Check(!priorityRuntime.PageDemandSerialV1(invalid[1]),"invalid diagnostic page refused");
                                    priorityRuntime.Stop();
                                    Check(!priorityRuntime.PageDemandSerialV1(a),"stopped runtime diagnostic refused");
                                }
                            }

                            // Explicit refinement admission is a logical
                            // all-or-none batch, then Pump performs I/O and uploads.
                            {
                                auto explicitOptions=prefetchOptions;
                                explicitOptions.prefetchRadiusPages=0u;
                                BlackMeshVirtualGeometryRuntime explicitRuntime;
                                const bool initialized=explicitRuntime.Initialize(device,path,loadedPageLayout,
                                    ranges,explicitOptions,error);
                                Check(initialized,"explicit staged prefetch initializes");
                                if(initialized){
                                    for(int retry=0;retry<8000&&!explicitRuntime.FallbackReady();++retry){
                                        explicitRuntime.Pump(1u+static_cast<std::uint64_t>(retry));
                                        std::this_thread::sleep_for(std::chrono::milliseconds(1));
                                    }
                                    const std::array<std::uint32_t,2> invalid{a,(std::numeric_limits<std::uint32_t>::max)()};
                                    const auto priorA=explicitRuntime.PageDemandSerialV1(a);
                                    Check(!explicitRuntime.PrefetchPages(invalid,30000u)&&
                                          explicitRuntime.RefinementPrefetchRequestCount()==0&&
                                          explicitRuntime.PageDemandSerialV1(a)==priorA,
                                          "invalid explicit prefetch leaves earlier valid demand unchanged");
                                    const std::array<std::uint32_t,2> batch{a,b};
                                    Check(explicitRuntime.FallbackReady()&&explicitRuntime.PrefetchPages(batch,30000u)&&
                                          explicitRuntime.RefinementPrefetchRequestCount()==2&&
                                          explicitRuntime.PageDemandSerialV1(a)==std::optional<std::uint64_t>{29999u}&&
                                          explicitRuntime.PageDemandSerialV1(b)==std::optional<std::uint64_t>{29999u},
                                          "valid explicit prefetch stages both member intents");
                                    for(int retry=0;retry<8000&&!(explicitRuntime.IsPageReady(a)&&explicitRuntime.IsPageReady(b));++retry){
                                        explicitRuntime.Pump(30001u+static_cast<std::uint64_t>(retry));
                                        std::this_thread::sleep_for(std::chrono::milliseconds(1));
                                    }
                                    Check(explicitRuntime.IsPageReady(a)&&explicitRuntime.IsPageReady(b)&&
                                          explicitRuntime.FallbackReady()&&explicitRuntime.FailureCount()==0,
                                          "explicit staged prefetch reaches both GPU pages through Pump");
                                    explicitRuntime.Stop();
                                }
                            }

                            BlackMeshVirtualGeometryRuntime prefetchRuntime;
                            Check(prefetchRuntime.Initialize(
                                      device, path, loadedPageLayout, ranges,
                                      prefetchOptions, error),
                                  "prefetch runtime initializes with two-page working set");
                            for (int retry = 0;
                                 retry < 8000 &&
                                 !prefetchRuntime.FallbackReady(); ++retry) {
                                prefetchRuntime.Pump(
                                    static_cast<std::uint64_t>(retry + 1));
                                std::this_thread::sleep_for(
                                    std::chrono::milliseconds(1));
                            }
                            Check(prefetchRuntime.RequestPage(
                                      a, 30000u, true) !=
                                      BlackMeshVirtualGeometryRuntime::RequestResult::failed,
                                  "page demand enables deterministic neighboring prefetch");
                            for (int retry = 0;
                                 retry < 8000 &&
                                 !(prefetchRuntime.IsPageReady(a) &&
                                   prefetchRuntime.IsPageReady(b)); ++retry) {
                                prefetchRuntime.Pump(
                                    30001u + static_cast<std::uint64_t>(retry));
                                std::this_thread::sleep_for(
                                    std::chrono::milliseconds(1));
                            }
                            Check(prefetchRuntime.IsPageReady(a) &&
                                  prefetchRuntime.IsPageReady(b) &&
                                  prefetchRuntime.FallbackReady(),
                                  "neighbor prefetch reaches GPU readiness without explicit B demand");
                            std::vector<BlackMeshResidentDrawBatch> drawPlan;
                            const std::array<std::uint32_t, 3> drawDemand{
                                clusterB, clusterA, clusterA};
                            const auto drawPlanResult =
                                prefetchRuntime.BuildResidentDrawPlan(
                                    drawDemand, 40000u, drawPlan);
                            Check(drawPlanResult == BlackMeshDrawPlanResult::ready &&
                                  drawPlan.size() == 2u &&
                                  drawPlan[0].pageId == a &&
                                  drawPlan[1].pageId == b,
                                  "resident draw planner groups selected clusters deterministically by page");
                            Check(drawPlan.size() == 2u &&
                                  drawPlan[0].clusterIds.size() == 1u &&
                                  drawPlan[0].clusterIds[0] == clusterA &&
                                  drawPlan[1].clusterIds.size() == 1u &&
                                  drawPlan[1].clusterIds[0] == clusterB,
                                  "resident draw planner de-duplicates logical cluster demand");
                            if (drawPlan.size() == 2u) {
                                for(const auto& batch:drawPlan){
                                    const auto view=prefetchRuntime.PageView(batch.pageId);
                                    Check(batch.packedBuffer&&batch.vertices==batch.packedBuffer&&batch.indices==batch.packedBuffer&&
                                          batch.packedBuffer==view.packedBuffer&&batch.packedLayout.streams[1].offset==
                                          view.packedLayout.streams[1].offset&&batch.packedLayout.streams[1].bytes>0,
                                          "packed page range metadata survives runtime draw planning");
                                }
                                const auto* drawA =
                                    prefetchRuntime.ClusterDraw(clusterA);
                                const auto* drawB =
                                    prefetchRuntime.ClusterDraw(clusterB);
                                Check(drawPlan[0].normals && drawPlan[0].tangents &&
                                      drawPlan[0].texcoords0 &&
                                      drawPlan[0].jointIndices &&
                                      drawPlan[0].jointWeights &&
                                      drawPlan[0].triangleMaterialIds &&
                                      drawPlan[1].normals && drawPlan[1].tangents &&
                                      drawPlan[1].texcoords0 &&
                                      drawPlan[1].jointIndices &&
                                      drawPlan[1].jointWeights &&
                                      drawPlan[1].triangleMaterialIds,
                                      "resident draw batches carry page-local material/deformation sidecars");
                                Check(drawA && drawB &&
                                      drawPlan[0].arguments.size() == 1u &&
                                      drawPlan[1].arguments.size() == 1u &&
                                      drawPlan[0].arguments[0].indexCountPerInstance ==
                                          drawA->indexCount &&
                                      drawPlan[0].arguments[0].firstIndex ==
                                          drawA->firstIndex &&
                                      drawPlan[0].arguments[0].vertexOffset ==
                                          drawA->vertexOffset &&
                                      drawPlan[1].arguments[0].indexCountPerInstance ==
                                          drawB->indexCount,
                                      "resident draw plan preserves page-local indirect draw offsets");
                            }
                            const std::array<std::uint32_t, 1> invalidDemand{
                                UINT32_MAX};
                            Check(prefetchRuntime.BuildResidentDrawPlan(
                                      invalidDemand, 40001u, drawPlan) ==
                                      BlackMeshDrawPlanResult::invalidCluster &&
                                  drawPlan.empty(),
                                  "resident draw planner rejects invalid cluster IDs transactionally");
                            prefetchRuntime.Stop();
                            BlackMeshVirtualGeometryRuntime::Options protectedOptions;
                            protectedOptions.cpuBudgetBytes =
                                loadedPageLayout.pinnedPayloadBytes +
                                loadedPageLayout.pages[a].payloadBytes +
                                loadedPageLayout.pages[b].payloadBytes;
                            protectedOptions.gpuBudgetBytes =
                                pinnedGpuBytes +
                                (std::max)(gpuBytesFor(a), gpuBytesFor(b));
                            protectedOptions.readerLimits = limits;
                            protectedOptions.maxUploadsPerPump = 2u;
                            protectedOptions.prefetchRadiusPages = 1u;

                            BlackMeshVirtualGeometryRuntime protectedRuntime;
                            Check(protectedRuntime.Initialize(
                                      device, path, loadedPageLayout, ranges,
                                      protectedOptions, error),
                                  "protected-residency runtime initializes with one streamable GPU slot");
                            for (int retry = 0;
                                 retry < 8000 &&
                                 !protectedRuntime.FallbackReady(); ++retry) {
                                protectedRuntime.Pump(
                                    static_cast<std::uint64_t>(retry + 1));
                                std::this_thread::sleep_for(
                                    std::chrono::milliseconds(1));
                            }
                            const std::array<std::uint32_t, 1> activeA{a};
                            Check(protectedRuntime.SetActivePages(
                                      activeA, 50000u),
                                  "active page set accepts visible streamable page A");
                            Check(protectedRuntime.RequestPage(
                                      a, 50000u, true) !=
                                      BlackMeshVirtualGeometryRuntime::RequestResult::failed,
                                  "active page A demand also seeds neighboring speculative prefetch");
                            for (int retry = 0;
                                 retry < 8000 &&
                                 !protectedRuntime.IsPageReady(a); ++retry) {
                                protectedRuntime.Pump(
                                    50001u + static_cast<std::uint64_t>(retry));
                                std::this_thread::sleep_for(
                                    std::chrono::milliseconds(1));
                            }
                            for (int retry = 0; retry < 64; ++retry) {
                                Check(protectedRuntime.SetActivePages(
                                          activeA,
                                          59000u + static_cast<std::uint64_t>(retry)),
                                      "active page A working set refresh succeeds");
                                protectedRuntime.Pump(
                                    59000u + static_cast<std::uint64_t>(retry));
                            }
                            Check(protectedRuntime.IsPageReady(a) &&
                                  !protectedRuntime.IsPageReady(b) &&
                                  protectedRuntime.FailureCount() == 0u,
                                  "speculative page B cannot evict protected visible page A under one-slot GPU pressure");

                            const std::array<std::uint32_t, 1> invalidActive{
                                UINT32_MAX};
                            Check(!protectedRuntime.SetActivePages(
                                      invalidActive, 59999u) &&
                                  protectedRuntime.IsPageReady(a),
                                  "invalid active-page replacement is rejected transactionally");

                            const std::array<std::uint32_t, 1> activeB{b};
                            Check(protectedRuntime.SetActivePages(
                                      activeB, 60000u),
                                  "active working set switches from A to B");
                            Check(protectedRuntime.RequestPage(
                                      b, 60000u, false) !=
                                      BlackMeshVirtualGeometryRuntime::RequestResult::failed,
                                  "new active page B demand queues after protection switch");
                            for (int retry = 0;
                                 retry < 8000 &&
                                 !protectedRuntime.IsPageReady(b); ++retry) {
                                protectedRuntime.Pump(
                                    60001u + static_cast<std::uint64_t>(retry));
                                std::this_thread::sleep_for(
                                    std::chrono::milliseconds(1));
                            }
                            Check(protectedRuntime.IsPageReady(b) &&
                                  !protectedRuntime.IsPageReady(a),
                                  "former active page A becomes evictable after working-set switch");
                            protectedRuntime.Stop();
                            Check(streamable.size() >= 3u,
                                  "asset fixture exposes three streamable pages for temporal locality");
                            if (streamable.size() >= 3u) {
                                const auto c = streamable[2];
                                const auto gpuA = gpuBytesFor(a);
                                const auto gpuB = gpuBytesFor(b);
                                const auto gpuC = gpuBytesFor(c);
                                std::array<std::uint64_t, 3> temporalGpuSizes{
                                    gpuA, gpuB, gpuC};
                                std::sort(temporalGpuSizes.begin(),
                                          temporalGpuSizes.end());

                                BlackMeshVirtualGeometryRuntime::Options temporalOptions;
                                temporalOptions.cpuBudgetBytes =
                                    loadedPageLayout.pinnedPayloadBytes +
                                    loadedPageLayout.pages[a].payloadBytes +
                                    loadedPageLayout.pages[b].payloadBytes +
                                    loadedPageLayout.pages[c].payloadBytes;
                                temporalOptions.gpuBudgetBytes =
                                    pinnedGpuBytes +
                                    temporalGpuSizes[1] +
                                    temporalGpuSizes[2];
                                temporalOptions.readerLimits = limits;
                                temporalOptions.maxUploadsPerPump = 2u;
                                temporalOptions.prefetchRadiusPages = 0u;
                                temporalOptions.temporalWarmFrames = 4u;

                                BlackMeshVirtualGeometryRuntime temporalRuntime;
                                Check(temporalRuntime.Initialize(
                                          device, path, loadedPageLayout,
                                          ranges, temporalOptions, error),
                                      "temporal runtime initializes with a two-page streamable GPU working set");
                                for (int retry = 0;
                                     retry < 8000 &&
                                     !temporalRuntime.FallbackReady(); ++retry) {
                                    temporalRuntime.Pump(
                                        static_cast<std::uint64_t>(retry + 1));
                                    std::this_thread::sleep_for(
                                        std::chrono::milliseconds(1));
                                }

                                Check(temporalRuntime.RequestPage(
                                          c, 70000u, false) !=
                                          BlackMeshVirtualGeometryRuntime::RequestResult::failed,
                                      "older page C enters residency before temporal working-set motion");
                                for (int retry = 0;
                                     retry < 8000 &&
                                     !temporalRuntime.IsPageReady(c); ++retry) {
                                    temporalRuntime.Pump(
                                        70001u + static_cast<std::uint64_t>(retry));
                                    std::this_thread::sleep_for(
                                        std::chrono::milliseconds(1));
                                }

                                const std::array<std::uint32_t, 1> temporalA{a};
                                Check(temporalRuntime.SetActivePages(
                                          temporalA, 71000u),
                                      "temporal active set enters page A");
                                for (int retry = 0;
                                     retry < 8000 &&
                                     !temporalRuntime.IsPageReady(a); ++retry) {
                                    temporalRuntime.Pump(
                                        71001u + static_cast<std::uint64_t>(retry));
                                    std::this_thread::sleep_for(
                                        std::chrono::milliseconds(1));
                                }
                                Check(temporalRuntime.IsPageReady(a) &&
                                      temporalRuntime.IsPageReady(c),
                                      "two-page GPU working set initially contains active A and older C");

                                const std::array<std::uint32_t, 1> temporalB{b};
                                Check(temporalRuntime.SetActivePages(
                                          temporalB, 72000u),
                                      "temporal active set moves from A to B");
                                for (int retry = 0;
                                     retry < 8000 &&
                                     !temporalRuntime.IsPageReady(b); ++retry) {
                                    temporalRuntime.Pump(
                                        72001u + static_cast<std::uint64_t>(retry));
                                    std::this_thread::sleep_for(
                                        std::chrono::milliseconds(1));
                                }
                                Check(temporalRuntime.IsPageReady(b) &&
                                      temporalRuntime.IsPageReady(a) &&
                                      !temporalRuntime.IsPageReady(c) &&
                                      temporalRuntime.TemporalWarmResidentPages() >= 1u,
                                      "recently visible A stays warm while stale C is evicted for new active B");

                                const auto warmHitsBefore =
                                    temporalRuntime.TemporalWarmHitCount();
                                Check(temporalRuntime.SetActivePages(
                                          temporalA, 72001u) &&
                                      temporalRuntime.IsPageReady(a) &&
                                      temporalRuntime.TemporalWarmHitCount() ==
                                          warmHitsBefore + 1u,
                                      "camera-style return to warm A is a temporal residency hit with no reload");
                                temporalRuntime.Stop();
                            }
                        }
                    };

                    const char* backendEnv =
                        std::getenv("BLACK_ENGINE_ASSET_GPU_BACKEND");
                    const bool useVulkan =
                        backendEnv &&
                        std::string_view(backendEnv) == "vulkan";
                    const bool useWarp = backendEnv&&std::string_view(backendEnv)=="warp";
                    const auto selectedApi = useVulkan
                        ? black::rhi::Api::Vulkan
                        : black::rhi::Api::Direct3D;
                    std::string deviceError;
                    black::rhi::DeviceDesc deviceDesc;
                    const char* gpuHint=std::getenv("BLACK_ENGINE_GPU");
                    const bool explicitNvidia=!useWarp&&gpuHint&&std::string_view(gpuHint)=="nvidia";
                    if(useWarp)deviceDesc.gpuHint="warp";
                    else if(explicitNvidia)deviceDesc.gpuHint="nvidia";
                    auto device = black::rhi::CreateDevice(
                        selectedApi, deviceDesc, deviceError);
                    if (!device) {
                        std::cerr << "BLACK-MESH GPU TEST DEVICE ERROR: "
                                  << deviceError << '\n';
                        Check(false,
                              "selected backend creates one shared Black-Mesh GPU test device");
                    } else if(useWarp&&!device->IsVerifiedSoftwareAdapterV1()){
                        Check(false,"explicit WARP path must verify software identity");
                    } else if(explicitNvidia&&(device->IsVerifiedSoftwareAdapterV1()||
                              device->AdapterName().find("NVIDIA")==std::string::npos)){
                        Check(false,"explicit NVIDIA path must verify physical adapter identity");
                    } else {
                        if(useWarp)std::cout<<"BLACK-MESH ASSET WARP verified software adapter\n";
                        if(explicitNvidia)std::cout<<"BLACK-MESH ASSET native NVIDIA adapter: "
                            <<device->AdapterName()<<" backend="<<device->BackendName()<<"\n";
                        runGpuCache(*device);
                        runVirtualRuntime(*device);
                    }

                }
            }

        }
    }

    const auto firstPayloadLoaded =
        LoadBlackMeshPagePayload(
            mapped,
            loadedPageLayout,
            0u,
            firstPagePayload,
            error);

    if (!firstPayloadLoaded)
        std::cerr
            << "PAGE PAYLOAD ERROR: "
            << error << '\n';

    Check(static_cast<bool>(firstPayloadLoaded),
          "one logical page decodes independently from its serialized byte range");

    Check(firstPayloadLoaded &&
          PagePayloadMatchesHierarchy(
              pageLayout,
              original,
              0u,
              firstPagePayload),
          "independently decoded page exactly matches its source hierarchy clusters");

    std::uint8_t originalPayloadMagic = 0u;

    const auto* payloadDataSection =
        mapped.FindSection(
            black::BsxSectionType::
                blackMeshPagePayloadData);

    if (payloadDataSection &&
        firstPayloadRange.offset >=
            payloadDataSection->offset) {
        const auto* payloadData =
            static_cast<const std::uint8_t*>(
                mapped.SectionData(
                    payloadDataSection));

        const auto relative =
            firstPayloadRange.offset -
            payloadDataSection->offset;

        if (payloadData &&
            relative <
                payloadDataSection->sizeBytes)
            originalPayloadMagic =
                payloadData[relative];
    }

    std::vector<std::uint8_t> firstPayloadBytes;

    if (payloadDataSection &&
        firstPayloadRange.offset >=
            payloadDataSection->offset) {
        const auto* payloadData =
            static_cast<const std::uint8_t*>(
                mapped.SectionData(
                    payloadDataSection));

        const auto relative =
            firstPayloadRange.offset -
            payloadDataSection->offset;

        if (payloadData &&
            relative <=
                payloadDataSection->sizeBytes &&
            firstPayloadRange.sizeBytes <=
                payloadDataSection->sizeBytes -
                    relative) {
            firstPayloadBytes.assign(
                payloadData +
                    static_cast<std::size_t>(
                        relative),
                payloadData +
                    static_cast<std::size_t>(
                        relative +
                        firstPayloadRange.sizeBytes));
        }
    }

    Check(firstPayloadBytes.size() ==
              firstPayloadRange.sizeBytes,
          "test copies exactly one page byte range out of the BSX mapping");

    BlackMeshPagePayload rawBufferPayload;

    const auto rawBufferDecoded =
        DecodeBlackMeshPagePayload(
            std::span<const std::uint8_t>(
                firstPayloadBytes.data(),
                firstPayloadBytes.size()),
            loadedPageLayout,
            0u,
            rawBufferPayload,
            error);

    Check(static_cast<bool>(rawBufferDecoded) &&
          PagePayloadMatchesHierarchy(
              pageLayout,
              original,
              0u,
              rawBufferPayload),
          "raw page bytes decode without MappedBsxAsset dependency");
    BlackMeshRuntimeAsset runtimeAsset;
    const auto runtimeLoaded =
        LoadBlackMeshRuntimeAsset(mapped, runtimeAsset, error);
    if (!runtimeLoaded)
        std::cerr << "RUNTIME LOAD ERROR: " << error << '\n';
    Check(static_cast<bool>(runtimeLoaded) && runtimeAsset,
          "mapped BSX reconstructs a runtime-ready immutable mesh/hierarchy pair");
    if (runtimeAsset) {
        Check(SameMeshData(source, *runtimeAsset.sourceMesh),
              "runtime asset source mesh exactly matches the persisted BSX base payload");
        Check(SameHierarchy(original, *runtimeAsset.hierarchy),
              "runtime asset hierarchy exactly matches the preprocessed GPU payload");
        Check(runtimeAsset.pageLayout &&
              SamePageLayout(pageLayout, *runtimeAsset.pageLayout),
              "runtime asset owns the persisted virtual page layout");
    }

    const auto* nodeSection =
        mapped.FindSection(black::BsxSectionType::blackMeshNodes);
    BsxBlackMeshNode corruptNode{};
    std::uint64_t nodeOffset = 0;
    if (nodeSection) {
        nodeOffset = nodeSection->offset;
        const auto* nodeData =
            static_cast<const BsxBlackMeshNode*>(
                mapped.SectionData(nodeSection));
        if (nodeData) corruptNode = nodeData[0];
    }
    const auto* pageClusterSection =
        mapped.FindSection(
            black::BsxSectionType::blackMeshPageClusterIds);

    std::uint64_t pageClusterOffset = 0u;
    std::uint32_t firstPageCluster = 0u;

    if (pageClusterSection) {
        pageClusterOffset = pageClusterSection->offset;

        const auto* pageClusters =
            static_cast<const std::uint32_t*>(
                mapped.SectionData(pageClusterSection));

        if (pageClusters)
            firstPageCluster = pageClusters[0];
    }
    mapped.Close();
    Check(runtimeAsset &&
          SameMeshData(source, *runtimeAsset.sourceMesh) &&
          SameHierarchy(original, *runtimeAsset.hierarchy) &&
          runtimeAsset.pageLayout &&
          SamePageLayout(pageLayout, *runtimeAsset.pageLayout) &&
          PagePayloadMatchesHierarchy(
              pageLayout,
              original,
              0u,
              firstPagePayload),
          "runtime asset metadata and decoded page remain valid after the BSX file mapping closes");

    BlackMeshPagePayload postClosePayload;

    const auto postCloseDecoded =
        DecodeBlackMeshPagePayload(
            std::span<const std::uint8_t>(
                firstPayloadBytes.data(),
                firstPayloadBytes.size()),
            loadedPageLayout,
            0u,
            postClosePayload,
            error);

    Check(static_cast<bool>(postCloseDecoded) &&
          PagePayloadMatchesHierarchy(
              pageLayout,
              original,
              0u,
              postClosePayload),
          "raw page bytes still decode after the BSX mapping closes");

    if (firstPayloadBytes.size() > 1u) {
        BlackMeshPagePayload preservedRaw =
            postClosePayload;

        const auto truncated =
            DecodeBlackMeshPagePayload(
                std::span<const std::uint8_t>(
                    firstPayloadBytes.data(),
                    firstPayloadBytes.size() - 1u),
                loadedPageLayout,
                0u,
                preservedRaw,
                error);

        Check(!truncated &&
              truncated.error ==
                  BlackMeshAssetError::invalidPayload,
              "raw decoder rejects a truncated page buffer");

        Check(PagePayloadMatchesHierarchy(
                  pageLayout,
                  original,
                  0u,
                  preservedRaw),
              "truncated raw decode preserves prior output transactionally");
    }

    if (!firstPayloadBytes.empty()) {
        auto corruptRawBytes =
            firstPayloadBytes;

        corruptRawBytes[0] ^= 0xFFu;

        BlackMeshPagePayload preservedRaw =
            postClosePayload;

        const auto corruptedRaw =
            DecodeBlackMeshPagePayload(
                std::span<const std::uint8_t>(
                    corruptRawBytes.data(),
                    corruptRawBytes.size()),
                loadedPageLayout,
                0u,
                preservedRaw,
                error);

        Check(!corruptedRaw &&
              corruptedRaw.error ==
                  BlackMeshAssetError::invalidPayload,
              "raw decoder rejects corrupted page bytes");

        Check(PagePayloadMatchesHierarchy(
                  pageLayout,
                  original,
                  0u,
                  preservedRaw),
              "corrupt raw decode preserves prior output transactionally");
    }
    const std::uint32_t invalidCluster = 0xFFFFFFFFu;

    Check(pageClusterOffset != 0u &&
          OverwriteAt(
              path,
              pageClusterOffset,
              &invalidCluster,
              static_cast<DWORD>(sizeof(invalidCluster))),
          "test corrupts one persisted page cluster ID");

    Check(mapped.Open(path, error),
          "generic BSX mapping accepts bounded page semantic corruption");

    BlackMeshPageLayout preservedPageLayout =
        loadedPageLayout;

    const auto rejectedPages =
        LoadBlackMeshPageLayout(
            mapped,
            loaded,
            preservedPageLayout,
            error);

    Check(!rejectedPages &&
          rejectedPages.error ==
              BlackMeshAssetError::invalidPayload,
          "page loader rejects corrupted cluster ownership");

    Check(SamePageLayout(
              preservedPageLayout,
              loadedPageLayout),
          "failed page-layout load preserves prior output transactionally");

    mapped.Close();

    Check(pageClusterOffset != 0u &&
          OverwriteAt(
              path,
              pageClusterOffset,
              &firstPageCluster,
              static_cast<DWORD>(sizeof(firstPageCluster))),
          "test restores persisted page cluster ID");
    const std::uint8_t corruptPayloadMagic = 0u;

    Check(firstPayloadRange.offset != 0u &&
          originalPayloadMagic != 0u &&
          OverwriteAt(
              path,
              firstPayloadRange.offset,
              &corruptPayloadMagic,
              static_cast<DWORD>(
                  sizeof(corruptPayloadMagic))),
          "test corrupts one streamable page payload header");

    Check(mapped.Open(path, error),
          "generic BSX mapping accepts bounded page-payload semantic corruption");

    BlackMeshPagePayload preservedPagePayload =
        firstPagePayload;

    const auto preservedPayloadPageId =
        preservedPagePayload.pageId;
    const auto preservedPayloadClusterIds =
        preservedPagePayload.clusterIds;
    const auto preservedPayloadVertexCount =
        preservedPagePayload.geometry.vertices.size();
    const auto preservedPayloadIndexCount =
        preservedPagePayload.geometry.indices.size();

    const auto rejectedPayload =
        LoadBlackMeshPagePayload(
            mapped,
            loadedPageLayout,
            0u,
            preservedPagePayload,
            error);

    Check(!rejectedPayload &&
          rejectedPayload.error ==
              BlackMeshAssetError::invalidPayload,
          "single-page loader rejects corrupted page magic");

    Check(preservedPagePayload.pageId ==
              preservedPayloadPageId &&
          preservedPagePayload.clusterIds ==
              preservedPayloadClusterIds &&
          preservedPagePayload.geometry.vertices.size() ==
              preservedPayloadVertexCount &&
          preservedPagePayload.geometry.indices.size() ==
              preservedPayloadIndexCount,
          "failed single-page load preserves prior output transactionally");

    mapped.Close();

    Check(firstPayloadRange.offset != 0u &&
          OverwriteAt(
              path,
              firstPayloadRange.offset,
              &originalPayloadMagic,
              static_cast<DWORD>(
                  sizeof(originalPayloadMagic))),
          "test restores streamable page payload header");
    corruptNode.level = 0u;
    Check(nodeOffset != 0u &&
          OverwriteAt(path, nodeOffset, &corruptNode,
                      static_cast<DWORD>(sizeof(corruptNode))),
          "test corrupts one persisted hierarchy node");

    Check(mapped.Open(path, error),
          "generic BSX mapping still accepts structurally bounded corruption");
    GpuLodHierarchy preserved = loaded;
    const auto rejected =
        LoadBlackMeshGpuLodHierarchy(mapped, preserved, error);
    Check(!rejected &&
          rejected.error == BlackMeshAssetError::invalidHierarchy,
          "Black-Mesh payload loader rejects corrupted hierarchy semantics");
    Check(SameHierarchy(preserved, loaded),
          "failed hierarchy load is transactional and preserves prior output");

    const auto preservedSourceOwner = runtimeAsset.sourceMesh;
    const auto preservedHierarchyOwner = runtimeAsset.hierarchy;
    const auto preservedPageLayoutOwner =
        runtimeAsset.pageLayout;
    const auto rejectedRuntime =
        LoadBlackMeshRuntimeAsset(mapped, runtimeAsset, error);
    Check(!rejectedRuntime &&
          runtimeAsset.sourceMesh == preservedSourceOwner &&
          runtimeAsset.hierarchy == preservedHierarchyOwner &&
          runtimeAsset.pageLayout == preservedPageLayoutOwner,
          "failed runtime-asset load is transactional and preserves prior owners");

    mapped.Close();
    DeleteFileW(path.c_str());

    std::cout
        << (failures
            ? "Black-Mesh asset tests FAILED\n"
            : "Black-Mesh asset tests passed: GPU hierarchy + page topology + "
              "streamable/raw-buffer page decode + semantic corruption rejection\n");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
