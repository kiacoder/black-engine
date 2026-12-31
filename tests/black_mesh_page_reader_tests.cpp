#include "black_mesh_page_reader.h"
#include "black_mesh_streaming_runtime.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <fstream>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <new>
#include <cstdlib>
#include <utility>
#if (!defined(BLACK_PLATFORM_WASM) && !defined(__EMSCRIPTEN__)) || defined(BLACK_PAGE_READER_COOPERATIVE_SIMULATION)
#include <thread>
#endif

// TSan owns the global allocation interceptors. Keep ordinary admission and
// completion checks instrumented there; fault injection runs in other builds.
#if defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define BLACK_PAGE_READER_TSAN 1
#endif
#endif
#if defined(__SANITIZE_THREAD__) && !defined(BLACK_PAGE_READER_TSAN)
#define BLACK_PAGE_READER_TSAN 1
#endif
#if !defined(BLACK_PAGE_READER_TSAN)
// Test-only allocation faults: owner admission or all background allocations.
namespace {
thread_local int allocationsUntilFailure=-1;
thread_local bool allocationTestOwner=false;
std::atomic<bool> failBackgroundAllocations{false};
#if defined(BLACK_PAGE_READER_COOPERATIVE_SIMULATION)
std::atomic<bool> pauseCooperativeRead{false};
std::atomic<bool> cooperativeReadPaused{false};
std::atomic<bool> releaseCooperativeRead{false};
#endif
}
#if defined(__GNUC__) && !defined(__clang__)
[[gnu::noinline]]
#endif
void* operator new(std::size_t size) {
#if defined(BLACK_PAGE_READER_COOPERATIVE_SIMULATION)
    // The fixture's encoded page is exactly 336 bytes. Pause one background
    // allocation inside ReadPage, not the admission path or main thread.
    if(!allocationTestOwner && size==336 && pauseCooperativeRead.exchange(false)) {
        cooperativeReadPaused.store(true);
        while(!releaseCooperativeRead.load())std::this_thread::yield();
    }
#endif
    if(!allocationTestOwner && failBackgroundAllocations.load(std::memory_order_relaxed)) throw std::bad_alloc{};
    if(allocationsUntilFailure==0){allocationsUntilFailure=-1;throw std::bad_alloc{};}
    if(allocationsUntilFailure>0)--allocationsUntilFailure;
    if(auto* p=std::malloc(size?size:1))return p;
    throw std::bad_alloc{};
}
#if defined(__GNUC__) && !defined(__clang__)
[[gnu::noinline]]
#endif
void operator delete(void* p) noexcept { std::free(p); }
#if defined(__GNUC__) && !defined(__clang__)
[[gnu::noinline]]
#endif
void operator delete(void* p,std::size_t) noexcept {std::free(p);}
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

constexpr std::size_t kDoublePageSize=480;
std::array<std::uint8_t,kDoublePageSize> DoublePage() {
    std::array<std::uint8_t,kDoublePageSize> bytes{};
    const auto a=Page(1), b=Page(2);
    std::memcpy(bytes.data(),a.data(),144);
    auto put=[&](std::size_t at,const auto& value){std::memcpy(bytes.data()+at,&value,sizeof(value));};
    put(16,std::uint32_t{2});put(28,std::uint32_t{6});put(32,std::uint32_t{6});
    put(36,std::uint32_t{2});put(48,2*kResident);put(56,std::uint64_t{kDoublePageSize});
    put(72,std::uint64_t{304});put(80,std::uint64_t{448});put(88,std::uint64_t{464});
    std::memcpy(bytes.data()+144,a.data()+144,80);
    std::memcpy(bytes.data()+224,b.data()+144,80);
    put(228,std::uint32_t{3});put(236,std::uint32_t{3});put(244,std::uint32_t{1});
    put(304,kVertices);put(376,kVertices);put(448,kIndices);put(454,kIndices);
    put(464,std::uint32_t{1});put(468,std::uint32_t{2});
    return bytes;
}

constexpr std::uint64_t kExtendedResident=kResident+
    6*(sizeof(black::MeshJointIndices)+sizeof(black::MeshJointWeights));
constexpr std::size_t kExtendedPageSize=512;
std::array<std::uint8_t,kExtendedPageSize> ExtendedPage(std::uint32_t id) {
    std::array<std::uint8_t,kExtendedPageSize> bytes{};
    auto put=[&](std::size_t offset,const auto& value) {
        std::memcpy(bytes.data()+offset,&value,sizeof(value));
    };
    static_assert(sizeof(black::MeshJointIndices)==8 && sizeof(black::MeshJointWeights)==16);
    std::memcpy(bytes.data(),"BLKPGP01",8);
    put(8,std::uint32_t{2}); put(12,id); put(16,std::uint32_t{1});
    put(20,std::uint32_t{80}); put(24,std::uint32_t{(1u<<3)|(1u<<5)|(1u<<7)});
    put(28,std::uint32_t{3}); put(32,std::uint32_t{3}); put(36,std::uint32_t{1});
    put(48,kExtendedResident); put(56,std::uint64_t{kExtendedPageSize});
    put(64,std::uint64_t{160}); put(72,std::uint64_t{240});
    put(80,std::uint64_t{320}); put(88,std::uint64_t{336});
    put(120,std::uint64_t{352}); put(128,std::uint64_t{384});
    put(144,std::uint64_t{432}); put(152,std::uint64_t{464});
    put(160,id); put(168,std::uint32_t{3}); put(176,std::uint32_t{3});
    put(184,std::uint32_t{1});
    ClusterBounds bounds{};
    bounds.max[0]=1; bounds.max[1]=1; bounds.sphereCenter[0]=.5f;
    bounds.sphereCenter[1]=.5f; bounds.sphereRadius=.71f; bounds.maxEdgeLength=1.42f;
    put(192,bounds); put(240,kVertices); put(320,kIndices); put(336,id);
    const auto joint=static_cast<std::uint16_t>(8u+4u*id);
    const black::MeshJointIndices q{joint,static_cast<std::uint16_t>(joint+1),
        static_cast<std::uint16_t>(joint+2),static_cast<std::uint16_t>(joint+3)};
    for(std::size_t i=0;i<3;++i) {
        put(352+i*8,black::MeshJointIndices{0,1,2,3});
        put(384+i*16,black::MeshJointWeights{.125f,.125f,.125f,.125f});
        put(432+i*8,q);
        put(464+i*16,black::MeshJointWeights{.125f,.125f,.125f,.125f});
    }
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

bool RunAdmissionTransactions() {
    constexpr std::uint32_t pages=130;
    BlackMeshPageLayout layout;
    std::vector<BlackMeshPageFileRange> ranges;
    FixtureFile fixture{std::filesystem::temp_directory_path()/
        ("black-admission-page-reader-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bin")};
    {
        std::ofstream f(fixture.path,std::ios::binary);
        for(std::uint32_t page=0;page<pages;++page){
            layout.pages.push_back({page,1,kResident,page==0});
            layout.pageClusterIds.push_back(page);layout.clusterToPage.push_back(page);
            layout.clusterPayloadBytes.push_back(kResident);
            ranges.push_back({page*kPageSize,kPageSize,kResident,page==0});
            const auto bytes=Page(page);
            f.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());
        }
        if(!Check(bool(f),"write admission fixtures"))return false;
    }
    layout.pinnedPayloadBytes=kResident;layout.totalPayloadBytes=pages*kResident;
    Reader::Limits limits{pages,pages*(kPageSize+kResident)};
    Reader reader;Reader::Completion completion;std::string error;
    if(!Check(reader.Start(fixture.path.wstring(),layout,ranges,limits,error),"admission reader start"))return false;
#if !defined(BLACK_PAGE_READER_TSAN)
    unsigned laterAllocationFailures=0;
    for(std::uint32_t page=0;page<pages;++page){
        allocationsUntilFailure=0;
        Reader::RequestResult first=Reader::RequestResult::stopped;
        try{first=reader.Request(page);}
        catch(const std::bad_alloc&){allocationsUntilFailure=-1;return Check(false,"reader leaked allocation exception");}
        allocationsUntilFailure=-1;
        if(!Check(first==Reader::RequestResult::allocationFailed,"first allocation rejection is typed"))return false;
        allocationsUntilFailure=1;
        Reader::RequestResult later=Reader::RequestResult::stopped;
        try{later=reader.Request(page);}
        catch(const std::bad_alloc&){allocationsUntilFailure=-1;return Check(false,"reader leaked later allocation exception");}
        allocationsUntilFailure=-1;
        if(later==Reader::RequestResult::allocationFailed){
            ++laterAllocationFailures;
            if(!Check(reader.Request(page)==Reader::RequestResult::accepted,"later allocation rollback permits retry"))return false;
        }else if(!Check(later==Reader::RequestResult::accepted,"no phantom duplicate on retry"))return false;
    }
    if(!Check(laterAllocationFailures>0,"exercised second or later allocation rejection"))return false;
#else
    for(std::uint32_t page=0;page<pages;++page)
        if(!Check(reader.Request(page)==Reader::RequestResult::accepted,"concurrent reader admission"))return false;
#endif
    if(!Check(reader.Request(0)==Reader::RequestResult::duplicate,"accepted request remains active"))return false;
    for(std::uint32_t page=0;page<pages;++page)
        if(!Check(Await(reader,completion)&&completion.success&&completion.pageId==page&&
                  completion.payload.clusterIds==std::vector<std::uint32_t>{page},"exact ordered completion after admission"))return false;
    if(!Check(reader.Request(0)==Reader::RequestResult::accepted&&Await(reader,completion)&&completion.success,
              "all reservations released after completion"))return false;
#if !defined(BLACK_PAGE_READER_TSAN)
    // All accepted requests must publish a failed completion even when
    // background allocation remains unavailable throughout decoding/publication.
    struct ResetFault {
        ~ResetFault() { failBackgroundAllocations.store(false,std::memory_order_relaxed); allocationsUntilFailure=-1; }
    } reset;
    failBackgroundAllocations.store(!Reader::kCooperative,std::memory_order_relaxed);
    for(std::uint32_t page=0;page<pages;++page)
        if(!Check(reader.Request(page)==Reader::RequestResult::accepted,"pressure request accepted"))return false;
    for(std::uint32_t page=0;page<pages;++page) {
        if constexpr(Reader::kCooperative) allocationsUntilFailure=0;
        const bool ready=Await(reader,completion);
        allocationsUntilFailure=-1;
        if(!Check(ready&&!completion.success&&completion.pageId==page&&
                  completion.generation==reader.Generation(),"allocation failure publishes exact failed completion"))return false;
    }
    failBackgroundAllocations.store(false,std::memory_order_relaxed);
    if(!Check(reader.Request(0)==Reader::RequestResult::accepted&&Await(reader,completion)&&completion.success,
              "all failed completions released reservations and reader recovered"))return false;
    std::cout << "PASS: allocation-pressure completion recovery\n";
#endif
    reader.Stop();

    BlackMeshStreamingRuntime stream;
    using Request=BlackMeshStreamingRuntime::StagedRequestV1;
    using State=BlackMeshPageState;
    using Result=BlackMeshStreamingRuntime::RequestResult;
#if !defined(BLACK_PAGE_READER_TSAN)
    // All input copies are prepared before arming the owner-thread fault.
    // A valid initialization must either succeed or return a typed failure,
    // leaving the same runtime stopped and safe to initialize again.
    unsigned failedStarts=0, escapedAllocations=0;
    for(int failAfter=0;failAfter<32;++failAfter) {
        auto pathCopy=fixture.path.wstring();
        auto layoutCopy=layout;
        auto rangesCopy=ranges;
        error.clear();error.reserve(256u);
        allocationsUntilFailure=failAfter;
        bool started=false,escaped=false;
        try {
            started=stream.Initialize(std::move(pathCopy),std::move(layoutCopy),
                                      std::move(rangesCopy),layout.totalPayloadBytes,limits,error);
        } catch(const std::bad_alloc&) {
            escaped=true;
            ++escapedAllocations;
        }
        allocationsUntilFailure=-1;
        if(!started) {
            ++failedStarts;
            if(!Check((escaped||!error.empty()) &&
                      stream.ReadyPageCount()==0u && stream.ReadyPayloadBytes()==0u &&
                      stream.RequestPage(0,1u)==Result::invalidPage,
                      "failed streaming start leaves stopped state"))return false;
        }
        stream.Stop();
    }
    if(!Check(escapedAllocations==0u&&failedStarts>0u,
              "streaming runtime initialization never leaks allocation exceptions")) {
        std::cerr<<"Escaped allocations: "<<escapedAllocations<<", failed starts: "<<failedStarts<<'\n';
        return false;
    }
    std::cout<<"PASS: streaming runtime 32 initialization allocation fault points ("
             <<failedStarts<<" returned failure)\n";
#endif
    if(!Check(stream.Initialize(fixture.path.wstring(),layout,ranges,layout.totalPayloadBytes,limits,error),"stage runtime start"))return false;
    const std::array<Request,2> invalid{{{1,10},{pages,10}}};
    if(!Check(!stream.StageRequestsV1(invalid)&&stream.Residency().PendingRequests().empty()&&
              stream.Residency().PageState(1)==State::nonResident,"invalid staged batch changes no intent"))return false;
    const std::array<Request,2> valid{{{1,10},{2,11}}};
#if !defined(BLACK_PAGE_READER_TSAN)
    allocationsUntilFailure=0;
#endif
    const bool staged=stream.StageRequestsV1(valid);
#if !defined(BLACK_PAGE_READER_TSAN)
    allocationsUntilFailure=-1;
#endif
    if(!Check(staged&&stream.Residency().PendingRequests()==std::vector<std::uint32_t>{1,2},
              "valid staged batch publishes both requests"))return false;
    std::uint64_t serial=0;
    auto await=[&](std::uint32_t page){
        for(unsigned i=0;i<2000;++i){
            const auto n=stream.Pump(++serial);
            if(!Check(!Reader::kCooperative||n<=1,"staged cooperative bound"))return false;
            if(stream.IsPageReady(page))return true;
#if !defined(BLACK_PLATFORM_WASM) && !defined(__EMSCRIPTEN__)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
#endif
        }
        return false;
    };
    if(!Check(await(0)&&await(1)&&await(2),"staged intents reach exact residency"))return false;
#if !defined(BLACK_PAGE_READER_TSAN)
    allocationsUntilFailure=0;
    const auto direct=stream.RequestPage(3,20);
    allocationsUntilFailure=-1;
    if(!Check(direct==Result::failed&&stream.Residency().PageState(3)==State::nonResident&&
              stream.Residency().PendingRequests().empty(),"failed direct admission rolls back new intent")||
       !Check(stream.RequestPage(3,20)==Result::queued&&await(3),"direct admission retry succeeds"))return false;
#else
    if(!Check(stream.RequestPage(3,20)==Result::queued&&await(3),"direct admission succeeds"))return false;
#endif
    const std::array<Request,1> retry{{{4,21}}};
    if(!Check(stream.StageRequestsV1(retry),"stage retry fixture"))return false;
#if !defined(BLACK_PAGE_READER_TSAN)
    const auto failures=stream.FailureCount();
    allocationsUntilFailure=0;
    (void)stream.Pump(++serial);
    allocationsUntilFailure=-1;
    if(!Check(stream.FailureCount()==failures+1&&stream.Residency().PageState(4)==State::requested,
              "failed staged admission retains intent and reports failure")||
       !Check(await(4)&&stream.Residency().PendingRequests().empty(),"later pump retries staged admission"))return false;
    std::cout << "PASS: owner-thread allocation fault injection\n";
#else
    if(!Check(await(4)&&stream.Residency().PendingRequests().empty()&&stream.FailureCount()==0,
              "staged admission completes under TSan"))return false;
    std::cout << "PASS: TSan admission and completion (allocation fault injection excluded)\n";
#endif
    stream.Stop();
    return true;
}

bool RunMixedCharge() {
    BlackMeshPageLayout layout;
    layout.pages={{0,1,kResident,true},{1,2,2*kResident,true},{3,1,kResident,true},{4,1,kResident,true}};
    layout.pageClusterIds={0,1,2,3,4};layout.clusterToPage={0,1,1,2,3};
    layout.clusterPayloadBytes.assign(5,kResident);
    layout.pinnedPayloadBytes=layout.totalPayloadBytes=5*kResident;
    const std::vector<BlackMeshPageFileRange> ranges{
        {0,kPageSize,kResident,true},{kPageSize,kDoublePageSize,2*kResident,true},
        {kPageSize+kDoublePageSize,kPageSize,kResident,true},
        {2*kPageSize+kDoublePageSize,kPageSize,kResident,true}};
    FixtureFile fixture{std::filesystem::temp_directory_path()/
        ("black-mixed-page-reader-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bin")};
    {
        std::ofstream f(fixture.path,std::ios::binary);
        const auto first=Page(0);const auto middle=DoublePage();
        auto small=Page(2),last=Page(3);
        const std::uint32_t cluster=3,lastCluster=4;
        std::memcpy(small.data()+144,&cluster,sizeof(cluster));
        std::memcpy(small.data()+320,&cluster,sizeof(cluster));
        std::memcpy(last.data()+144,&lastCluster,sizeof(lastCluster));
        std::memcpy(last.data()+320,&lastCluster,sizeof(lastCluster));
        for(const auto& range:{std::span<const std::uint8_t>(first),
                              std::span<const std::uint8_t>(middle),
                              std::span<const std::uint8_t>(small),
                              std::span<const std::uint8_t>(last)})
            f.write(reinterpret_cast<const char*>(range.data()),range.size());
        if(!Check(bool(f),"write mixed-charge valid pages"))return false;
    }
    Reader::Limits limits;
    limits.maxPending=3;limits.maxBufferedBytes=2*(kPageSize+kResident);
    std::string error;Reader reader;Reader::Saturation reason;
    Reader::Completion completion;
    if(!Check(reader.Start(fixture.path.wstring(),layout,ranges,limits,error),"mixed-charge reader start")||
       !Check(reader.Request(0,reason)==Reader::RequestResult::accepted&&reason==Reader::Saturation::none,"small accepted")||
       !Check(reader.Request(1,reason)==Reader::RequestResult::saturated&&reason==Reader::Saturation::byteLimit,"large bytes blocked despite free slot")||
       !Check(reader.Request(2,reason)==Reader::RequestResult::accepted&&reason==Reader::Saturation::none,"later smaller page fits")||
       !Check(Await(reader,completion)&&completion.success&&completion.pageId==0,"first small exact")||
       !Check(Await(reader,completion)&&completion.success&&completion.pageId==2&&completion.payload.clusterIds==std::vector<std::uint32_t>{3},"later small exact")||
       !Check(reader.Request(1,reason)==Reader::RequestResult::accepted&&reason==Reader::Saturation::none,"deferred large fits released capacity")||
       !Check(Await(reader,completion)&&completion.success&&completion.pageId==1&&completion.payload.clusterIds==std::vector<std::uint32_t>{1,2},"large exact"))return false;
    reader.Stop();

    BlackMeshStreamingRuntime stream;
    if(!Check(stream.Initialize(fixture.path.wstring(),layout,ranges,layout.totalPayloadBytes,limits,error),
              "mixed-charge runtime start"))return false;
    bool backfilled=false;
    for(unsigned i=0;i<2000&&!stream.FallbackReady();++i){
        const auto consumed=stream.Pump(i+1);
        if(!Check(!Reader::kCooperative||consumed<=1,"mixed cooperative pump bound"))return false;
        if(stream.IsPageReady(2)&&!stream.IsPageReady(1))backfilled=true;
        if(!Check(!stream.IsPageReady(3)||stream.IsPageReady(1),
                  "second backfill waits behind previously deferred larger page"))return false;
#if !defined(BLACK_PLATFORM_WASM) && !defined(__EMSCRIPTEN__)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
#endif
    }
    if(!Check(backfilled&&stream.FallbackReady()&&stream.FailureCount()==0&&
        stream.ReadyPayloadBytes()==layout.totalPayloadBytes,"scheduler backfills then finishes deferred pinned page"))return false;
    stream.Stop();
    return true;
}

bool RunExtended() {
    BlackMeshPageLayout layout;
    layout.extendedSkinning=true;
    layout.dualQuaternionSkinning=true;
    layout.pages={{0,1,kExtendedResident,true},{1,1,kExtendedResident,false},
                  {2,1,kExtendedResident,false}};
    layout.pageClusterIds={0,1,2}; layout.clusterToPage={0,1,2};
    layout.clusterPayloadBytes.assign(3,kExtendedResident);
    layout.totalPayloadBytes=3*kExtendedResident;
    layout.pinnedPayloadBytes=kExtendedResident;
    std::vector<BlackMeshPageFileRange> ranges;
    FixtureFile fixture{std::filesystem::temp_directory_path()/
        ("black-extended-page-reader-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bin")};
    {
        std::ofstream file(fixture.path,std::ios::binary);
        for(std::uint32_t id=0;id<3;++id) {
            const auto bytes=ExtendedPage(id);
            file.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());
            ranges.push_back({id*kExtendedPageSize,kExtendedPageSize,kExtendedResident,id==0});
        }
        if(!Check(bool(file),"write three extended page fixtures")) return false;
    }
    const auto path=fixture.path.wstring();
    Reader::Limits limits;
    limits.maxPending=1;
    limits.maxBufferedBytes=4096;
    BlackMeshStreamingRuntime streaming;
    std::string error;
    if(!Check(streaming.Initialize(path,layout,ranges,2*kExtendedResident,limits,error),
              "extended CPU stream runtime with bounded residency")) return false;
    std::uint64_t serial=0;
    const auto awaitPage=[&](std::uint32_t id) {
        for(unsigned i=0;i<2000;++i) {
            const auto count=streaming.Pump(++serial);
            if(!Check(!Reader::kCooperative || count<=1,"extended cooperative pump bound")) return false;
            if(streaming.IsPageReady(id)) return true;
#if !defined(BLACK_PLATFORM_WASM) && !defined(__EMSCRIPTEN__)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
#endif
        }
        return false;
    };
    const auto exactPage=[&](std::uint32_t id) {
        const auto* payload=streaming.PagePayload(id);
        if(!payload || !payload->geometry.dualQuaternionSkinning ||
           payload->residentBytes!=kExtendedResident ||
           payload->geometry.jointIndices1.size()!=3 || payload->geometry.jointWeights1.size()!=3 ||
           payload->geometry.jointIndices.size()!=3 || payload->geometry.jointWeights.size()!=3) return false;
        for(std::size_t i=0;i<3;++i) {
            const auto joint=static_cast<std::uint16_t>(8u+4u*id);
            if(payload->geometry.jointIndices[i]!=black::MeshJointIndices{0,1,2,3} ||
               payload->geometry.jointIndices1[i]!=black::MeshJointIndices{joint,static_cast<std::uint16_t>(joint+1),
                   static_cast<std::uint16_t>(joint+2),static_cast<std::uint16_t>(joint+3)} ||
               payload->geometry.jointWeights[i]!=black::MeshJointWeights{.125f,.125f,.125f,.125f} ||
               payload->geometry.jointWeights1[i]!=black::MeshJointWeights{.125f,.125f,.125f,.125f}) return false;
        }
        return true;
    };
    if(!Check(awaitPage(0)&&streaming.FallbackReady()&&exactPage(0),"extended pinned fallback exact")) return false;
    streaming.RequestPage(1,++serial);
    if(!Check(awaitPage(1)&&exactPage(1)&&streaming.ReadyPayloadBytes()==2*kExtendedResident,
              "extended fine page reaches CPU residency under budget")) return false;
    streaming.RequestPage(2,++serial);
    if(!Check(awaitPage(2)&&exactPage(2)&&!streaming.IsPageReady(1)&&exactPage(0),
              "second fine page evicts first, exact pinned page survives")) return false;
    streaming.RequestPage(1,++serial);
    if(!Check(awaitPage(1)&&exactPage(1)&&!streaming.IsPageReady(2)&&
              streaming.ReadyPayloadBytes()==2*kExtendedResident && streaming.FailureCount()==0,
              "evicted eight-influence page reloads exactly without budget drift")) return false;
    streaming.Stop();
    return true;
}

#if defined(BLACK_PAGE_READER_COOPERATIVE_SIMULATION) && !defined(BLACK_PAGE_READER_TSAN)
bool RunCooperativeAdmissionWhileReading() {
    static_assert(Reader::kCooperative);
    BlackMeshPageLayout layout;
    layout.pages={{0,1,kResident,true},{1,1,kResident,false}};
    layout.pageClusterIds={0,1};layout.clusterToPage={0,1};
    layout.clusterPayloadBytes={kResident,kResident};
    layout.totalPayloadBytes=2*kResident;layout.pinnedPayloadBytes=kResident;
    std::vector<BlackMeshPageFileRange> ranges{{0,kPageSize,kResident,true},
                                              {kPageSize,kPageSize,kResident,false}};
    FixtureFile fixture{std::filesystem::temp_directory_path()/
        ("black-cooperative-lock-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bin")};
    {
        std::ofstream f(fixture.path,std::ios::binary);
        for(std::uint32_t id=0;id<2;++id) {
            const auto bytes=Page(id);
            f.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());
        }
        if(!Check(bool(f),"cooperative lock fixtures"))return false;
    }
    Reader reader;std::string error;
    Reader::Limits limits{2,2*(kPageSize+kResident)};
    if(!Check(reader.Start(fixture.path.wstring(),layout,ranges,limits,error),"cooperative lock start")||
       !Check(reader.Request(0)==Reader::RequestResult::accepted,"cooperative old request"))return false;
    const auto previous=reader.Generation();
    Reader::Completion old;old.pageId=99;
    bool published=false,controllerOk=false;
    std::atomic<bool> controllerDone{false};
    pauseCooperativeRead.store(true);cooperativeReadPaused.store(false);releaseCooperativeRead.store(false);
    std::thread poller([&]{published=reader.Poll(old);});
    const auto waitFor=[](const std::atomic<bool>& flag) {
        const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(3);
        while(!flag.load()&&std::chrono::steady_clock::now()<until)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        return flag.load();
    };
    const bool paused=waitFor(cooperativeReadPaused);
    if(!paused) {
        pauseCooperativeRead.store(false);releaseCooperativeRead.store(true);poller.join();
        return Check(false,"cooperative read pause reached");
    }
    std::thread controller([&]{
        allocationTestOwner=true;
        const bool admitted=reader.Request(1)==Reader::RequestResult::accepted;
        reader.Cancel();
        controllerOk=admitted&&reader.Generation()!=previous&&
            reader.Request(0)==Reader::RequestResult::duplicate&&
            reader.Request(1)==Reader::RequestResult::accepted;
        controllerDone.store(true);
    });
    // Always release the paused read and join both threads. On the old
    // implementation the controller waits on the owner mutex, so this
    // bounded check fails without hanging or racing the backing file.
    const bool available=waitFor(controllerDone);
    releaseCooperativeRead.store(true);poller.join();controller.join();
    if(!Check(available&&controllerOk,"cooperative admission/cancellation remains available during read")||
       !Check(!published&&old.pageId==99,"cancelled cooperative read is not published"))return false;
    Reader::Completion fresh;
    if(!Check(Await(reader,fresh)&&fresh.success&&fresh.pageId==1&&
              fresh.generation==reader.Generation()&&fresh.payload.clusterIds==std::vector<std::uint32_t>{1},
              "fresh cooperative request remains exact")||
       !Check(!reader.Poll(fresh)&&reader.FileOpenCount()==1,"no stale completion; file handle retained")||
       !Check(reader.Request(0)==Reader::RequestResult::accepted&&Await(reader,fresh)&&fresh.success&&fresh.pageId==0,
              "cancelled reservation released for retry"))return false;
    reader.Stop();
    std::cout<<"PASS: cooperative admission/cancel during paused read; stale completion suppressed and retry exact\n";
    return true;
}
#endif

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
    Reader::Saturation reason;
    if (!Check(reader.Start(path, layout, ranges, limits, error), "start") ||
        !Check(reader.Request(0) == Reader::RequestResult::accepted, "request") ||
        !Check(reader.Request(0) == Reader::RequestResult::duplicate, "duplicate") ||
        !Check(reader.Request(1,reason) == Reader::RequestResult::saturated && reason==Reader::Saturation::slotLimit, "pending slot budget") ||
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
#if !defined(BLACK_PAGE_READER_TSAN)
    allocationTestOwner=true;
#endif
    if (!Run() || !RunExtended() || !RunMixedCharge() || !RunAdmissionTransactions()) return 1;
#if defined(BLACK_PAGE_READER_COOPERATIVE_SIMULATION) && !defined(BLACK_PAGE_READER_TSAN)
    if(!RunCooperativeAdmissionWhileReading())return 1;
#endif
    std::cout << "PASS: " << (Reader::kCooperative ? "cooperative" : "native worker")
              << " page reader; exact legacy/extended payload, budgets, cancellation, restart, failure, fallback, eviction/reload\n";
    return 0;
}
