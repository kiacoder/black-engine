#include "black_mesh_page_residency.h"
#include "black_mesh_lod_runtime.h"
#include "black_mesh_triangle_coverage.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <unordered_set>
#include <vector>

namespace {

int failures = 0;

void Check(bool value,const char* message) {
    if (!value) {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}

std::shared_ptr<black::MeshData> MakeGrid(
    std::uint32_t columns,std::uint32_t rows) {
    auto mesh = std::make_shared<black::MeshData>();
    for (std::uint32_t y = 0; y <= rows; ++y)
        for (std::uint32_t x = 0; x <= columns; ++x) {
            black::MeshVertex vertex{};
            vertex.position[0] =
                (static_cast<float>(x) - columns * 0.5f) * 0.25f;
            vertex.position[1] =
                (static_cast<float>(y) - rows * 0.5f) * 0.25f;
            vertex.position[2] = 0.0f;
            vertex.color[0] = 0.4f;
            vertex.color[1] = 0.7f;
            vertex.color[2] = 0.9f;
            mesh->vertices.push_back(vertex);
        }

    const auto stride = columns + 1u;
    for (std::uint32_t y = 0; y < rows; ++y)
        for (std::uint32_t x = 0; x < columns; ++x) {
            const auto a = y * stride + x;
            const auto b = a + 1u;
            const auto c = a + stride;
            const auto d = c + 1u;
            mesh->indices.insert(mesh->indices.end(), {a,b,d,a,d,c});
        }

    mesh->normals.resize(mesh->vertices.size(), {0.0f,0.0f,1.0f});
    mesh->tangents.resize(
        mesh->vertices.size(), {1.0f,0.0f,0.0f,1.0f});
    mesh->texcoords0.resize(mesh->vertices.size());
    for (std::uint32_t y = 0; y <= rows; ++y)
        for (std::uint32_t x = 0; x <= columns; ++x) {
            const auto i = y * stride + x;
            mesh->texcoords0[i] = {
                static_cast<float>(x) / columns,
                static_cast<float>(y) / rows
            };
        }
    mesh->triangleMaterialIds.resize(mesh->indices.size()/3u);
    for (std::uint32_t tri = 0;
         tri < mesh->triangleMaterialIds.size(); ++tri)
        mesh->triangleMaterialIds[tri] = 0u;
    return mesh;
}

void CheckExactTriangleCoverage() {
    using black::mesh::detail::ExactTriangleCoverage;
    Check(ExactTriangleCoverage::WordCount(UINT32_MAX)==67108864u,
          "maximum ID-domain word count rounds without overflow");
    for (const auto prefix : {1u,63u,64u,65u,127u,128u,129u}) {
        ExactTriangleCoverage coverage(prefix+3u);
        bool exact=true;
        for (std::uint32_t id=0;id<prefix;++id)
            exact=coverage.Visit(id)&&exact;
        exact=!coverage.Complete()&&!coverage.Visit(prefix-1u)&&exact;
        exact=coverage.Visit(prefix+2u)&&!coverage.Complete()&&exact;
        exact=!coverage.Visit(0u)&&!coverage.Visit(prefix-1u)&&exact;
        exact=coverage.Visit(prefix)&&!coverage.Complete()&&exact;
        exact=coverage.Visit(prefix+1u)&&coverage.Complete()&&exact;
        Check(exact,"linear prefix materializes exactly across word boundaries");
    }
    ExactTriangleCoverage sorted(129u);
    bool ordered=true;
    for (std::uint32_t id=0;id<129u;++id)
        ordered=sorted.Visit(id)&&ordered;
    Check(ordered&&sorted.Complete()&&!sorted.Visit(128u),
          "all-linear coverage completes without materializing the prefix");
    constexpr std::uint32_t counts[]{0u,1u,7u,8u,63u,64u,65u,127u,128u,129u,1000003u};
    for (const auto count : counts) {
        ExactTriangleCoverage coverage(count);
        std::vector<std::uint8_t> oracle(count,0u);
        bool exact=coverage.StorageBytes()==
            (std::size_t(count)/64u+(count%64u!=0u?1u:0u))*8u;
        auto compare=[&](std::uint32_t id) {
            const bool expected=id<count&&oracle[id]==0u;
            if(expected) oracle[id]=1u;
            exact=coverage.Visit(id)==expected&&exact;
        };
        compare(count);
        compare(UINT32_MAX);
        // Reverse order crosses word boundaries; visit every second ID twice,
        // then fill the remaining IDs. Completion must depend on unique visits.
        for (std::uint32_t i=count;i>0;--i) {
            const auto id=i-1u;
            if(id%2u==0u) { compare(id); compare(id); }
        }
        exact=(coverage.Complete()==(count<=1u))&&exact;
        for (std::uint32_t i=count;i>0;--i) compare(i-1u);
        exact=coverage.Complete()&&exact;
        compare(count);
        Check(exact&&coverage.Complete(),
              "packed coverage matches byte oracle across boundary, duplicate and missing cases");
    }
}
bool SameLayout(const black::mesh::BlackMeshPageLayout& a,
                const black::mesh::BlackMeshPageLayout& b) {
    if (a.pageClusterIds != b.pageClusterIds ||
        a.clusterToPage != b.clusterToPage ||
        a.clusterPayloadBytes != b.clusterPayloadBytes ||
        a.totalPayloadBytes != b.totalPayloadBytes ||
        a.pinnedPayloadBytes != b.pinnedPayloadBytes ||
        a.pages.size() != b.pages.size())
        return false;
    for (std::size_t i = 0; i < a.pages.size(); ++i) {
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

void CheckResidencyModel(const black::mesh::BlackMeshPageLayout& layout) {
    using namespace black::mesh;
    using State = BlackMeshPageState;
    using Error = BlackMeshPageResidencyError;
    const auto count = static_cast<std::uint32_t>(layout.pages.size());
    const auto pinned = layout.pinnedPayloadBytes;
    const auto total = layout.totalPayloadBytes;
    std::vector<State> states(count, State::nonResident);
    std::vector<std::uint64_t> touched(count);
    std::uint64_t budget = total, resident = pinned;
    std::uint32_t evictions = 0;
    for (std::uint32_t page = 0; page < count; ++page)
        if (layout.pages[page].pinned) states[page] = State::resident;

    BlackMeshPageResidency actual;
    if (!actual.Initialize(layout, budget)) {
        Check(false, "model fixture initialization");
        return;
    }
    auto trim = [&] {
        while (resident > budget) {
            auto oldest = count;
            for (std::uint32_t page = 0; page < count; ++page)
                if (states[page] == State::resident && !layout.pages[page].pinned &&
                    (oldest == count || touched[page] < touched[oldest] ||
                     (touched[page] == touched[oldest] && page < oldest)))
                    oldest = page;
            if (oldest == count) return false;
            states[oldest] = State::nonResident;
            resident -= layout.pages[oldest].payloadBytes;
            ++evictions;
        }
        return true;
    };
    auto compare = [&] {
        std::vector<std::uint32_t> pending;
        std::uint32_t residents = 0;
        bool ok = actual.BudgetBytes() == budget && actual.PinnedBytes() == pinned &&
            actual.ResidentBytes() == resident && actual.EvictionCount() == evictions;
        for (std::uint32_t page = 0; page < count; ++page) {
            ok = ok && actual.PageState(page) == states[page];
            if (states[page] == State::requested) pending.push_back(page);
            if (states[page] == State::resident) ++residents;
        }
        return ok && actual.PendingRequests() == pending &&
            actual.ResidentPageCount() == residents;
    };
    auto step = [&](unsigned op, std::uint32_t page, std::uint64_t serial, std::uint64_t nextBudget) {
        Error expected = Error::none, observed = Error::none;
        if (op == 4) {
            observed = actual.SetBudget(nextBudget).error;
            if (nextBudget < pinned) expected = Error::budgetBelowPinnedBytes;
            else { budget = nextBudget; if (!trim()) return false; }
        } else if (page >= count) {
            expected = Error::invalidPage;
            if (op == 0) observed = actual.RequestPage(page, serial).error;
            else if (op == 1) observed = actual.CommitPage(page, serial).error;
            else if (op == 2) observed = actual.TouchPage(page, serial).error;
            else observed = actual.AbandonPage(page).error;
        } else if (op == 0) {
            observed = actual.RequestPage(page, serial).error;
            if (states[page] == State::nonResident) states[page] = State::requested;
            touched[page] = serial;
        } else if (op == 1) {
            observed = actual.CommitPage(page, serial).error;
            if (states[page] == State::resident) touched[page] = serial;
            else if (states[page] != State::requested) expected = Error::pageNotRequested;
            else if (layout.pages[page].payloadBytes > budget - pinned) expected = Error::pageExceedsBudget;
            else {
                // Independent linear oracle: reserve space before admitting
                // the requested page, which cannot evict itself.
                const auto bytes = layout.pages[page].payloadBytes;
                budget -= bytes;
                const bool ok = trim();
                budget += bytes;
                if (!ok) return false;
                states[page] = State::resident;
                touched[page] = serial;
                resident += bytes;
            }
        } else if (op == 2) {
            observed = actual.TouchPage(page, serial).error;
            if (states[page] != State::resident) expected = Error::pageNotRequested;
            else touched[page] = serial;
        } else {
            observed = actual.AbandonPage(page).error;
            if (states[page] != State::requested) expected = Error::pageNotRequested;
            else { states[page] = State::nonResident; touched[page] = 0; }
        }
        return observed == expected && compare();
    };

    // Dense then sparse pending sets and equal-serial LRU ties.
    for (auto page = count; page > 0; --page)
        if (!step(0, page - 1, 12, 0)) { Check(false, "dense pending oracle"); return; }
    for (std::uint32_t page = 0; page < count; ++page)
        if (!step(1, page, 12, 0)) { Check(false, "admission oracle"); return; }
    if (!step(4, 0, 0, pinned)) { Check(false, "full budget trim oracle"); return; }

    std::uint64_t random = 0x184719b6u;
    auto next = [&] { random = random * 6364136223846793005ull + 1; return random >> 32; };
    for (unsigned i = 0; i < 5000; ++i) {
        const auto op = static_cast<unsigned>(next() % 5);
        const auto page = static_cast<std::uint32_t>(next() % (count + 1));
        const auto serial = next() % 31; // ties and backwards touches
        const auto nextBudget = i % 17 == 0 && pinned != 0 ? pinned - 1 :
            pinned + next() % (total - pinned + 1);
        if (!step(op, page, serial, nextBudget)) {
            std::cerr << "Residency oracle mismatch at step " << i << '\n';
            Check(false, "seeded mixed residency operation oracle");
            return;
        }
    }
    // Copying a live owner preserves its active storage and counters.
    auto copied = actual;
    Check(copied.PendingRequests() == actual.PendingRequests() &&
          copied.ResidentBytes() == actual.ResidentBytes(), "residency copy matches");
    Check(static_cast<bool>(copied.SetBudget(pinned)) && compare(),
          "copy mutations leave original residency unchanged");
    Check(true, "5,000 mixed residency operations match linear oracle");
}

} // namespace

int main() {
    using namespace black::mesh;
    CheckExactTriangleCoverage();

    auto source = MakeGrid(32,16);
    BlackMeshLodRuntime runtime;
    const auto initialized = runtime.Initialize(source);

    Check(static_cast<bool>(initialized),
          "page fixture builds recursive Black-Mesh runtime hierarchy");
    if (!initialized) return EXIT_FAILURE;

    GpuLodHierarchy hierarchy;
    const auto built = BuildGpuLodHierarchy(
        runtime.Hierarchy(), runtime.Links(), hierarchy);
    Check(static_cast<bool>(built) && ValidateGpuLodHierarchy(hierarchy),
          "page fixture converts to a valid GPU LOD hierarchy");
    if (!built) return EXIT_FAILURE;

    BlackMeshPageLayout layout, repeated;
    BlackMeshPageLayoutOptions options;
    options.targetPageBytes = 2048u;
    const auto layoutResult =
        BuildBlackMeshPageLayout(hierarchy, layout, options);
    const auto repeatedResult =
        BuildBlackMeshPageLayout(hierarchy, repeated, options);
    Check(static_cast<bool>(layoutResult) &&
          static_cast<bool>(repeatedResult),
          "GPU hierarchy packs into deterministic virtual pages");
    {
        auto extended=hierarchy;
        extended.geometry.jointIndices1.assign(extended.geometry.vertices.size(),{8,9,10,11});
        extended.geometry.jointWeights1.assign(extended.geometry.vertices.size(),{0,0,0,0});
        auto untouched=layout;
        const auto result=BuildBlackMeshPageLayout(extended,untouched,options);
        Check(!result&&result.error==BlackMeshPageLayoutError::invalidHierarchy&&SameLayout(layout,untouched),
              "legacy page budget refuses secondary sidecars before accounting");
    }
    Check(SameLayout(layout,repeated),
          "virtual page layout is byte-for-byte deterministic");
    if (layoutResult) CheckResidencyModel(layout);
    Check(layout.pages.size() > 2u,
          "small target size forces multiple virtual pages");
    Check(layout.clusterToPage.size() == hierarchy.geometry.clusters.size() &&
          layout.clusterPayloadBytes.size() ==
              hierarchy.geometry.clusters.size(),
          "every logical cluster has one page mapping and payload charge");

    std::unordered_set<std::uint32_t> seen;
    std::uint64_t summedBytes = 0;
    for (std::uint32_t pageId = 0; pageId < layout.pages.size(); ++pageId) {
        const auto& page = layout.pages[pageId];
        Check(page.clusterRefCount > 0u,
              "every page owns at least one complete cluster");
        if (page.payloadBytes > options.targetPageBytes)
            Check(page.clusterRefCount == 1u,
                  "only a single oversized cluster may exceed target page bytes");
        summedBytes += page.payloadBytes;
        for (std::uint32_t i = 0; i < page.clusterRefCount; ++i) {
            const auto cluster =
                layout.pageClusterIds[page.firstClusterRef + i];
            Check(cluster < hierarchy.geometry.clusters.size(),
                  "page cluster ID stays in hierarchy range");
            Check(seen.insert(cluster).second,
                  "logical cluster appears in exactly one page");
            Check(layout.clusterToPage[cluster] == pageId,
                  "cluster-to-page reverse mapping is exact");
        }
    }
    Check(seen.size() == hierarchy.geometry.clusters.size() &&
          summedBytes == layout.totalPayloadBytes,
          "page layout covers all clusters and exact charged bytes");

    std::unordered_set<std::uint32_t> pinnedPages;
    for (const auto root : hierarchy.rootNodes)
        for (const auto cluster :
             hierarchy.nodes[root].coarseClusterIds) {
            const auto page = layout.clusterToPage[cluster];
            Check(page < layout.pages.size() &&
                  layout.pages[page].pinned,
                  "every root fallback cluster lands on a pinned page");
            pinnedPages.insert(page);
        }
    Check(!pinnedPages.empty() && layout.pinnedPayloadBytes > 0u,
          "layout establishes non-empty pinned fallback residency");
    std::vector<std::uint32_t> fallbackClusters;
    const auto fallbackResult =
        BuildBlackMeshPinnedFallbackClusterSet(
            hierarchy, layout, fallbackClusters);
    Check(static_cast<bool>(fallbackResult) &&
          !fallbackClusters.empty() &&
          std::is_sorted(fallbackClusters.begin(), fallbackClusters.end()),
          "pinned fallback frontier is extracted as stable logical cluster IDs");
    std::vector<std::uint8_t> fallbackCoverage(
        hierarchy.sourceTriangleCount, 0u);
    bool fallbackExact = static_cast<bool>(fallbackResult);
    for (const auto cluster : fallbackClusters) {
        const auto page = layout.clusterToPage[cluster];
        fallbackExact = fallbackExact &&
            page < layout.pages.size() && layout.pages[page].pinned;
        const auto first =
            hierarchy.clusterSourceTriangleOffsets[cluster];
        const auto last =
            hierarchy.clusterSourceTriangleOffsets[cluster + 1u];
        for (std::uint64_t i = first; i < last && fallbackExact; ++i) {
            const auto triangle =
                hierarchy.clusterSourceTriangleIds[
                    static_cast<std::size_t>(i)];
            if (triangle >= fallbackCoverage.size() ||
                fallbackCoverage[triangle] != 0u) {
                fallbackExact = false;
                break;
            }
            fallbackCoverage[triangle] = 1u;
        }
    }
    fallbackExact = fallbackExact &&
        std::find(fallbackCoverage.begin(), fallbackCoverage.end(), 0u) ==
            fallbackCoverage.end();
    Check(fallbackExact,
          "pinned root/coarse frontier covers every source triangle exactly once");

    BlackMeshRefinementPrefetchMap refinementMap, repeatedRefinementMap;
    const auto refinementMapResult =
        BuildBlackMeshRefinementPrefetchMap(
            hierarchy, layout, refinementMap);
    const auto repeatedRefinementMapResult =
        BuildBlackMeshRefinementPrefetchMap(
            hierarchy, layout, repeatedRefinementMap);
    Check(static_cast<bool>(refinementMapResult) &&
          static_cast<bool>(repeatedRefinementMapResult) &&
          refinementMap.clusterOffsets ==
              repeatedRefinementMap.clusterOffsets &&
          refinementMap.pageIds == repeatedRefinementMap.pageIds,
          "hierarchy refinement prefetch map builds deterministically");
    Check(refinementMap.clusterOffsets.size() ==
              hierarchy.geometry.clusters.size() + 1u &&
          !refinementMap.clusterOffsets.empty() &&
          refinementMap.clusterOffsets.back() ==
              refinementMap.pageIds.size(),
          "refinement prefetch CSR spans every logical cluster exactly once");

    bool sawRefinementPrediction = false;
    bool refinementMapExact =
        static_cast<bool>(refinementMapResult);
    for (const auto& node : hierarchy.nodes) {
        std::vector<std::uint32_t> expectedChildPages;
        for (const auto& child : node.children) {
            if (child.kind == HierarchyChildKind::cluster) {
                expectedChildPages.push_back(
                    layout.clusterToPage[child.index]);
            } else {
                for (const auto childCluster :
                     hierarchy.nodes[child.index].coarseClusterIds)
                    expectedChildPages.push_back(
                        layout.clusterToPage[childCluster]);
            }
        }
        std::sort(expectedChildPages.begin(),
                  expectedChildPages.end());
        expectedChildPages.erase(
            std::unique(expectedChildPages.begin(),
                        expectedChildPages.end()),
            expectedChildPages.end());

        for (const auto coarseCluster : node.coarseClusterIds) {
            const auto ownPage =
                layout.clusterToPage[coarseCluster];
            auto expected = expectedChildPages;
            expected.erase(
                std::remove(expected.begin(), expected.end(), ownPage),
                expected.end());
            const auto first =
                refinementMap.clusterOffsets[coarseCluster];
            const auto last =
                refinementMap.clusterOffsets[coarseCluster + 1u];
            std::vector<std::uint32_t> actual(
                refinementMap.pageIds.begin() +
                    static_cast<std::ptrdiff_t>(first),
                refinementMap.pageIds.begin() +
                    static_cast<std::ptrdiff_t>(last));
            refinementMapExact =
                refinementMapExact && actual == expected;
            sawRefinementPrediction =
                sawRefinementPrediction || !actual.empty();
        }
    }
    for (std::uint32_t cluster = 0;
         cluster < hierarchy.baseClusterCount; ++cluster)
        refinementMapExact =
            refinementMapExact &&
            refinementMap.clusterOffsets[cluster] ==
                refinementMap.clusterOffsets[cluster + 1u];
    Check(refinementMapExact && sawRefinementPrediction,
          "coarse clusters predict exactly their immediate finer child pages while base clusters predict none");

    // Compare all CSR ranges to an independent set oracle under several
    // page packings. Different packing changes duplicate/own-page filtering.
    for (const std::uint32_t target : {1024u, 4096u, 16384u, 1048576u}) {
        BlackMeshPageLayout alternate;
        auto alternateOptions = options;
        alternateOptions.targetPageBytes = target;
        const auto packed = BuildBlackMeshPageLayout(hierarchy, alternate, alternateOptions);
        Check(static_cast<bool>(packed), "alternate refinement page packing");
        if (!packed) continue;
        BlackMeshRefinementPrefetchMap predicted;
        const auto mapped = BuildBlackMeshRefinementPrefetchMap(hierarchy, alternate, predicted);
        Check(static_cast<bool>(mapped), "alternate refinement map builds");
        if (!mapped) continue;
        std::vector<std::unordered_set<std::uint32_t>> oracle(hierarchy.geometry.clusters.size());
        for (const auto& node : hierarchy.nodes) {
            for (const auto cluster : node.coarseClusterIds) {
                auto& pages = oracle[cluster];
                for (const auto& child : node.children) {
                    if (child.kind == HierarchyChildKind::cluster) {
                        pages.insert(alternate.clusterToPage[child.index]);
                    } else {
                        for (const auto id : hierarchy.nodes[child.index].coarseClusterIds)
                            pages.insert(alternate.clusterToPage[id]);
                    }
                }
                pages.erase(alternate.clusterToPage[cluster]);
            }
        }
        std::vector<std::uint64_t> offsets{0};
        std::vector<std::uint32_t> ids;
        for (const auto& pages : oracle) {
            std::vector<std::uint32_t> ordered(pages.begin(), pages.end());
            std::sort(ordered.begin(), ordered.end());
            ids.insert(ids.end(), ordered.begin(), ordered.end());
            offsets.push_back(static_cast<std::uint64_t>(ids.size()));
        }
        Check(predicted.clusterOffsets == offsets && predicted.pageIds == ids,
              "alternate packing exactly matches independent sorted set oracle");
    }

    if (!fallbackClusters.empty()) {
        auto malformedFallbackHierarchy = hierarchy;
        const auto cluster = fallbackClusters.front();
        const auto first =
            malformedFallbackHierarchy.clusterSourceTriangleOffsets[cluster];
        const auto last =
            malformedFallbackHierarchy.clusterSourceTriangleOffsets[
                cluster + 1u];
        if (last - first >= 2u) {
            malformedFallbackHierarchy.clusterSourceTriangleIds[
                static_cast<std::size_t>(first + 1u)] =
                malformedFallbackHierarchy.clusterSourceTriangleIds[
                    static_cast<std::size_t>(first)];
            Check(ValidateGpuLodHierarchy(malformedFallbackHierarchy),
                  "generic hierarchy validation permits the adversarial coarse ancestry fixture");
            std::vector<std::uint32_t> rejectedFallback{UINT32_MAX};
            const auto rejectedFallbackResult =
                BuildBlackMeshPinnedFallbackClusterSet(
                    malformedFallbackHierarchy, layout,
                    rejectedFallback);
            Check(!rejectedFallbackResult &&
                  rejectedFallback ==
                      std::vector<std::uint32_t>{UINT32_MAX},
                  "fallback proof rejects overlapping/missing coarse ancestry transactionally");
        }
    }

    BlackMeshPageResidency rejectedBudget;
    const auto tooSmall = rejectedBudget.Initialize(
        layout, layout.pinnedPayloadBytes - 1u);
    Check(!tooSmall &&
          tooSmall.error ==
              BlackMeshPageResidencyError::budgetBelowPinnedBytes &&
          rejectedBudget.ResidentBytes() == 0u,
          "budget below pinned fallback bytes is rejected transactionally");

    std::vector<std::uint32_t> streamablePages;
    for (std::uint32_t page = 0; page < layout.pages.size(); ++page)
        if (!layout.pages[page].pinned)
            streamablePages.push_back(page);
    Check(streamablePages.size() >= 3u,
          "fixture exposes at least three streamable pages");
    if (streamablePages.size() < 3u) return EXIT_FAILURE;

    const auto a = streamablePages[0];
    const auto b = streamablePages[1];
    const auto c = streamablePages[2];
    const std::uint64_t workingBudget =
        layout.pinnedPayloadBytes +
        layout.pages[a].payloadBytes +
        (std::max)(layout.pages[b].payloadBytes,
                   layout.pages[c].payloadBytes);

    BlackMeshPageResidency residency;
    Check(static_cast<bool>(
              residency.Initialize(layout, workingBudget)),
          "residency initializes with pinned pages already resident");
    Check(residency.ResidentBytes() == layout.pinnedPayloadBytes &&
          residency.PinnedBytes() == layout.pinnedPayloadBytes &&
          residency.ResidentPageCount() == pinnedPages.size(),
          "initial residency contains exactly the pinned fallback pages");
    for (const auto page : pinnedPages)
        Check(residency.IsPageResident(page),
              "pinned fallback page begins resident");

    Check(static_cast<bool>(residency.RequestPage(a,10u)) &&
          static_cast<bool>(residency.RequestPage(a,11u)),
          "duplicate page request is deduplicated");
    auto pending = residency.PendingRequests();
    Check(pending.size() == 1u && pending.front() == a,
          "pending request list contains one stable page ID");
    Check(static_cast<bool>(residency.CommitPage(a,12u)) &&
          residency.IsPageResident(a),
          "requested page commits into residency");
    Check(static_cast<bool>(residency.RequestPage(b,20u)) &&
          static_cast<bool>(residency.CommitPage(b,21u)) &&
          residency.IsPageResident(a) &&
          residency.IsPageResident(b),
          "two streamable pages fit the bounded working set");

    Check(static_cast<bool>(residency.TouchPage(a,30u)),
          "resident page touch refreshes LRU age");
    Check(static_cast<bool>(residency.RequestPage(c,31u)) &&
          static_cast<bool>(residency.CommitPage(c,32u)),
          "third page commit succeeds by deterministic eviction");
    Check(residency.IsPageResident(a) &&
          !residency.IsPageResident(b) &&
          residency.IsPageResident(c),
          "least-recently-used non-pinned page is evicted first");
    Check(residency.ResidentBytes() <= residency.BudgetBytes() &&
          residency.EvictionCount() >= 1u,
          "successful commits never exceed the residency budget");

    const auto clusterOnA =
        layout.pageClusterIds[layout.pages[a].firstClusterRef];
    const auto clusterOnB =
        layout.pageClusterIds[layout.pages[b].firstClusterRef];
    Check(residency.IsClusterResident(clusterOnA) &&
          !residency.IsClusterResident(clusterOnB),
          "cluster residency follows its owning page state");

    const auto beforeInvalidBytes = residency.ResidentBytes();
    const auto invalidRequest =
        residency.RequestPage(
            static_cast<std::uint32_t>(layout.pages.size()), 40u);
    Check(!invalidRequest &&
          invalidRequest.error ==
              BlackMeshPageResidencyError::invalidPage &&
          residency.ResidentBytes() == beforeInvalidBytes,
          "invalid page request fails without mutating residency");

    BlackMeshPageResidency onePageBudget;
    const auto tinyWorkingBudget =
        layout.pinnedPayloadBytes + layout.pages[a].payloadBytes;
    Check(static_cast<bool>(
              onePageBudget.Initialize(layout, tinyWorkingBudget)) &&
          static_cast<bool>(onePageBudget.RequestPage(a,1u)) &&
          static_cast<bool>(onePageBudget.CommitPage(a,2u)),
          "one-page working set initializes and commits");
    Check(static_cast<bool>(
              onePageBudget.SetBudget(layout.pinnedPayloadBytes)) &&
          !onePageBudget.IsPageResident(a) &&
          onePageBudget.ResidentBytes() == layout.pinnedPayloadBytes,
          "budget shrink evicts all non-pinned pages but preserves fallback");
    const auto rejectedShrink =
        onePageBudget.SetBudget(layout.pinnedPayloadBytes - 1u);
    Check(!rejectedShrink &&
          rejectedShrink.error ==
              BlackMeshPageResidencyError::budgetBelowPinnedBytes &&
          onePageBudget.BudgetBytes() == layout.pinnedPayloadBytes,
          "budget shrink below pinned bytes fails transactionally");

    // Find a page that cannot coexist with pinned residency under this budget.
    const auto impossibleBudget =
        layout.pinnedPayloadBytes +
        (layout.pages[a].payloadBytes > 0u
            ? layout.pages[a].payloadBytes - 1u : 0u);
    BlackMeshPageResidency impossible;
    Check(static_cast<bool>(
              impossible.Initialize(layout, impossibleBudget)) &&
          static_cast<bool>(impossible.RequestPage(a,1u)),
          "oversized-page commit fixture reaches requested state");
    const auto impossibleCommit = impossible.CommitPage(a,2u);
    Check(!impossibleCommit &&
          impossibleCommit.error ==
              BlackMeshPageResidencyError::pageExceedsBudget &&
          impossible.PageState(a) == BlackMeshPageState::requested &&
          impossible.ResidentBytes() == layout.pinnedPayloadBytes,
          "unfittable page commit fails without evicting pinned fallback");


    // Adversarial residency contract coverage.

    // A zero target page size is invalid and must leave an existing
    // destination layout untouched.
    {
        BlackMeshPageLayout untouched = layout;
        BlackMeshPageLayoutOptions invalidOptions;
        invalidOptions.targetPageBytes = 0u;

        const auto rejected =
            BuildBlackMeshPageLayout(hierarchy, untouched, invalidOptions);

        Check(!rejected &&
              rejected.error ==
                  decltype(rejected.error)::invalidOptions &&
              SameLayout(untouched, layout),
              "zero target page size fails transactionally");
    }

    // Construct a tiny deterministic layout specifically for residency
    // state-machine and equal-age LRU tie testing.
    BlackMeshPageLayout synthetic;
    synthetic.pageClusterIds = {0u, 1u, 2u, 3u};
    synthetic.clusterToPage = {0u, 1u, 2u, 3u};
    synthetic.clusterPayloadBytes = {4u, 4u, 4u, 4u};
    synthetic.totalPayloadBytes = 16u;
    synthetic.pinnedPayloadBytes = 4u;

    for (std::uint32_t pageId = 0u; pageId < 4u; ++pageId) {
        BlackMeshPage page{};
        page.firstClusterRef = pageId;
        page.clusterRefCount = 1u;
        page.payloadBytes = 4u;
        page.pinned = pageId == 0u;
        synthetic.pages.push_back(page);
    }

    {
        BlackMeshPageResidency invalidSequence;
        const auto initializedSynthetic =
            invalidSequence.Initialize(synthetic, 12u);

        Check(static_cast<bool>(initializedSynthetic),
              "synthetic residency fixture initializes");

        const auto unrequestedCommit =
            invalidSequence.CommitPage(1u, 1u);

        Check(!unrequestedCommit &&
              unrequestedCommit.error ==
                  decltype(unrequestedCommit.error)::pageNotRequested &&
              invalidSequence.PageState(1u) ==
                  BlackMeshPageState::nonResident &&
              invalidSequence.ResidentBytes() ==
                  synthetic.pinnedPayloadBytes,
              "commit without request fails without mutation");
    }

    {
        BlackMeshPageLayout malformed = synthetic;

        // Page 3 now references cluster 2 as well, so cluster 3 is absent
        // and cluster 2 appears twice.
        malformed.pageClusterIds[3] = 2u;

        BlackMeshPageResidency malformedResidency;
        const auto malformedResult =
            malformedResidency.Initialize(malformed, 12u);

        Check(!malformedResult &&
              malformedResult.error ==
                  decltype(malformedResult.error)::invalidLayout &&
              malformedResidency.ResidentBytes() == 0u &&
              malformedResidency.ResidentPageCount() == 0u,
              "duplicate/missing cluster mapping is rejected transactionally");
    }

    {
        BlackMeshPageResidency tieResidency;

        Check(static_cast<bool>(
                  tieResidency.Initialize(synthetic, 12u)),
              "equal-size LRU fixture initializes");

        // All streamable pages deliberately receive the same age.
        Check(static_cast<bool>(tieResidency.RequestPage(1u, 10u)) &&
              static_cast<bool>(tieResidency.CommitPage(1u, 10u)) &&
              static_cast<bool>(tieResidency.RequestPage(2u, 10u)) &&
              static_cast<bool>(tieResidency.CommitPage(2u, 10u)),
              "equal-age LRU fixture fills working set");

        Check(tieResidency.IsPageResident(0u) &&
              tieResidency.IsPageResident(1u) &&
              tieResidency.IsPageResident(2u),
              "pinned and two streamable pages begin resident");

        Check(static_cast<bool>(tieResidency.RequestPage(3u, 10u)) &&
              static_cast<bool>(tieResidency.CommitPage(3u, 10u)),
              "third equal-age page commits under bounded budget");

        Check(tieResidency.IsPageResident(0u) &&
              !tieResidency.IsPageResident(1u) &&
              tieResidency.IsPageResident(2u) &&
              tieResidency.IsPageResident(3u) &&
              tieResidency.ResidentBytes() == 12u &&
              tieResidency.EvictionCount() == 1u,
              "equal-age LRU tie deterministically evicts lower page ID");
    }

    {
        BlackMeshPageResidency repeated;

        Check(static_cast<bool>(
                  repeated.Initialize(synthetic, 8u)),
              "repeated request/eviction fixture initializes");

        for (std::uint64_t cycle = 1u; cycle <= 32u; ++cycle) {
            const std::uint32_t page =
                1u + static_cast<std::uint32_t>(cycle % 3u);

            Check(static_cast<bool>(
                      repeated.RequestPage(page, cycle * 2u)) &&
                  static_cast<bool>(
                      repeated.CommitPage(page, cycle * 2u + 1u)),
                  "repeated page request/commit cycle succeeds");

            Check(repeated.IsPageResident(0u),
                  "pinned page survives repeated eviction pressure");

            Check(repeated.ResidentBytes() <= repeated.BudgetBytes(),
                  "repeated residency cycles never exceed budget");
        }

        Check(repeated.IsPageResident(0u) &&
              repeated.PinnedBytes() == 4u &&
              repeated.ResidentBytes() <= 8u,
              "repeated churn preserves pinned fallback and budget");
    }
    std::cout
        << (failures
            ? "Black-Mesh page residency tests FAILED\n"
            : "Black-Mesh page residency tests passed: deterministic layout + pinned fallback + bounded LRU eviction\n");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
