#include "black_mesh_page_reader.h"
#include "black_mesh_streaming_runtime.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <fstream>
#include <cstring>
#include <filesystem>
#include <iostream>
#if !defined(BLACK_PLATFORM_WASM) && !defined(__EMSCRIPTEN__)
#include <thread>
#endif

namespace {
using namespace black::mesh;
using Reader = BlackMeshPageReader;

bool Check(bool condition, const char* message) {
    if (!condition) std::cerr << "FAIL: " << message << '\n';
    return condition;
}

// Two minimal independent BLKPGP01 fixtures. The native BSX writer/mapping
// is intentionally unavailable on the WASM preview, but the page decoder and
// budgeted reader can consume byte ranges already present in its filesystem.
constexpr std::uint64_t kResident = sizeof(MeshCluster) + 3*sizeof(black::MeshVertex) +
                                    3*sizeof(std::uint16_t) + sizeof(std::uint32_t);
constexpr std::size_t kPageSize = 336;
const std::array<black::MeshVertex, 3> kVertices{{
    {{0.f, 0.f, 0.f}, {1.f, 0.f, 0.f}},
    {{1.f, 0.f, 0.f}, {0.f, 1.f, 0.f}},
    {{0.f, 1.f, 0.f}, {0.f, 0.f, 1.f}}
}};
const std::array<std::uint16_t, 3> kIndices{0, 1, 2};

std::array<std::uint8_t, kPageSize> Page(std::uint32_t id) {
    std::array<std::uint8_t, kPageSize> bytes{};
    auto put = [&](std::size_t offset, const auto& value) {
        std::memcpy(bytes.data()+offset, &value, sizeof(value));
    };
    static_assert(sizeof(black::MeshVertex) == 24 && sizeof(ClusterBounds) == 48);
    std::memcpy(bytes.data(), "BLKPGP01", 8);
    // Header: canonical 16-byte aligned required arrays; no optional streams.
    put(8, std::uint32_t{1}); put(12,id); put(16,std::uint32_t{1});
    put(20,std::uint32_t{80}); put(28,std::uint32_t{3});
    put(32,std::uint32_t{3}); put(36,std::uint32_t{1});
    put(48,kResident); put(56,std::uint64_t{kPageSize});
    put(64,std::uint64_t{144}); put(72,std::uint64_t{224});
    put(80,std::uint64_t{304}); put(88,std::uint64_t{320});
    // One cluster with the exact logical ID, local offsets and counts.
    put(144,id); put(152,std::uint32_t{3}); put(160,std::uint32_t{3});
    put(168,std::uint32_t{1});
    ClusterBounds bounds{};
    bounds.max[0]=1; bounds.max[1]=1; bounds.sphereCenter[0]=0.5f;
    bounds.sphereCenter[1]=0.5f; bounds.sphereRadius=0.71f; bounds.maxEdgeLength=1.42f;
    put(176,bounds); put(224,kVertices); put(304,kIndices); put(320,id);
    return bytes;
}

bool Await(Reader& reader, Reader::Completion& result) {
    for (unsigned i = 0; i < 2000; ++i) {
        if (reader.Poll(result)) return true;
#if !defined(BLACK_PLATFORM_WASM) && !defined(__EMSCRIPTEN__)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
#endif
    }
    return false;
}

struct FixtureFile {
    std::filesystem::path path;
    ~FixtureFile() { std::error_code ec; std::filesystem::remove(path, ec); }
};

bool Run() {
    BlackMeshPageLayout layout;
    layout.pages = {{0,1,kResident,true},{1,1,kResident,true}};
    layout.pageClusterIds = {0,1};
    layout.clusterToPage = {0,1};
    layout.clusterPayloadBytes = {kResident,kResident};
    layout.totalPayloadBytes = layout.pinnedPayloadBytes = 2*kResident;
    std::vector<BlackMeshPageFileRange> ranges{{0,kPageSize,kResident,true},
                                               {kPageSize,kPageSize,kResident,true}};
    FixtureFile fixture{std::filesystem::temp_directory_path() /
        ("black-page-reader-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".bin")};
    const auto path = fixture.path.wstring();
    {
        std::ofstream file(fixture.path, std::ios::binary);
        for (std::uint32_t id = 0; id < 2; ++id) {
            const auto bytes = Page(id);
            file.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        }
        if (!Check(bool(file), "write page fixtures")) return false;
    }
    std::string error;
    Reader reader;
    Reader::Limits limits;
    limits.maxPending = 1;
    limits.maxBufferedBytes = 64ull * 1024 * 1024;
    Reader::Completion result;
    if (!Check(reader.Start(path, layout, ranges, limits, error), "start") ||
        !Check(reader.Request(0) == Reader::RequestResult::accepted, "request") ||
        !Check(reader.Request(0) == Reader::RequestResult::duplicate, "duplicate") ||
        !Check(reader.Request(1) == Reader::RequestResult::saturated, "pending budget") ||
        !Check(reader.Request(static_cast<std::uint32_t>(ranges.size())) == Reader::RequestResult::invalidPage, "invalid id") ||
        !Check(Await(reader, result) && result.success && result.pageId == 0 &&
            result.generation == reader.Generation(), "completed current generation")) return false;

    const auto& actual = result.payload;
    if (!Check(actual.clusterIds == std::vector<std::uint32_t>{0} &&
        actual.residentBytes == kResident &&
        actual.geometry.indices.size() == kIndices.size() &&
        std::equal(actual.geometry.indices.begin(), actual.geometry.indices.end(), kIndices.begin()) &&
        actual.geometry.vertices.size() == kVertices.size() &&
        std::memcmp(actual.geometry.vertices.data(), kVertices.data(), sizeof(kVertices)) == 0, "exact payload")) return false;
    if (!Check(reader.Request(1) == Reader::RequestResult::accepted, "released budget") ||
        !Check(Await(reader,result) && result.success && result.pageId==1, "second page") ||
        !Check(reader.Request(0) == Reader::RequestResult::accepted, "seek backwards") ||
        !Check(Await(reader,result) && result.success && result.pageId==0, "backwards completion") ||
        !Check(reader.FileOpenCount()==1,"three successful reads use one file handle") ||
        !Check(reader.Request(1) == Reader::RequestResult::accepted, "cancel request")) return false;
    const auto generation = reader.Generation();
    reader.Cancel();
    if (!Check(reader.Generation() != generation && !reader.Poll(result), "cancel suppresses stale work")) return false;
    reader.Stop();
    if (!Check(reader.Request(0) == Reader::RequestResult::stopped, "stopped")) return false;

    // Repeatedly replace a queued/in-flight generation with fresh work.
    // Two charged slots let native in-flight work finish without dropping
    // its reservation. Cooperative WASM uses the same bounded contract.
    auto churnLimits=limits;
    churnLimits.maxPending=2;
    if (!Check(reader.Start(path,layout,ranges,churnLimits,error),"generation churn start")) return false;
    for(unsigned i=0;i<16;++i) {
        if (!Check(reader.Request(0)==Reader::RequestResult::accepted,"churn old request")) return false;
        const auto previous=reader.Generation();
        reader.Cancel();
        const auto current=reader.Generation();
        if (!Check(current!=previous,"churn generation advanced") ||
            !Check(reader.Request(1)==Reader::RequestResult::accepted,"churn fresh request") ||
            !Check(Await(reader,result)&&result.success&&result.pageId==1&&
                   result.generation==current&&result.payload.clusterIds==std::vector<std::uint32_t>{1},
                   "churn only current generation published") ||
            !Check(!reader.Poll(result),"churn no extra stale completion")) return false;
    }
    if (!Check(reader.FileOpenCount()==1,"16 generation changes retain one file handle")) return false;
    reader.Stop();

    auto bad = ranges;
    bad[0].offset = UINT64_MAX - bad[0].sizeBytes;
    if (!Check(reader.Start(path, layout, bad, limits, error), "restart") ||
        !Check(reader.Request(0) == Reader::RequestResult::accepted, "queue bad range") ||
        !Check(Await(reader, result) && !result.success && !result.error.empty(), "safe failed read")) return false;
    reader.Stop();
    auto shortRanges=ranges;
    shortRanges[0].offset=2*kPageSize-1;
    if (!Check(reader.Start(path,layout,shortRanges,limits,error),"short-read restart") ||
        !Check(reader.Request(0)==Reader::RequestResult::accepted,"short request") ||
        !Check(Await(reader,result) && !result.success,"short read rejected") ||
        !Check(reader.Request(1)==Reader::RequestResult::accepted,"recover request") ||
        !Check(Await(reader,result) && result.success && result.pageId==1,"EOF recovery on existing stream") ||
        !Check(reader.FileOpenCount()==1,"recovered without reopening"))return false;
    reader.Stop();
    auto tiny = limits; tiny.maxBufferedBytes = 1;
    if (!Check(!reader.Start(path, layout, ranges, tiny, error), "byte budget refusal")) return false;

    BlackMeshStreamingRuntime streaming;
    limits.maxPending = 4;
    if (!Check(streaming.Initialize(path, layout, ranges, layout.totalPayloadBytes, limits, error), "stream runtime")) return false;
    for (unsigned i = 0; i < 2000 && !streaming.FallbackReady(); ++i) {
        const auto count = streaming.Pump(i+1);
        if (!Check(!Reader::kCooperative || count <= 1, "cooperative pump page bound")) return false;
#if !defined(BLACK_PLATFORM_WASM) && !defined(__EMSCRIPTEN__)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
#endif
    }
    if (!Check(streaming.FallbackReady(), "pinned fallback ready")) return false;
    streaming.Stop();
    return true;
}
}

int main() {
    if (!Run()) return 1;
    std::cout << "PASS: " << (Reader::kCooperative ? "cooperative" : "native worker")
              << " page reader; exact payload, budgets, cancellation, restart, failure, fallback\n";
    return 0;
}
