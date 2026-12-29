#include "process_diagnostics.h"
#include <cstdlib>
#include <iostream>
#include <thread>
#include <array>
#include <windows.h>
#include <pdh.h>
#include <cwchar>

int main() {
    int failures = 0;
    auto check = [&](bool v, const char* m) {
        if (!v) { std::cerr << "FAIL: " << m << '\n'; ++failures; }
    };

    using black::diagnostics_detail::GpuDiscoveryCadence;
    GpuDiscoveryCadence discovery;
    const auto epoch=GpuDiscoveryCadence::Clock::time_point{};
    check(discovery.Due(epoch),"first discovery is immediate");
    for(int ms=1;ms<2000;++ms)
        check(!discovery.Due(epoch+std::chrono::milliseconds(ms)),"rapid samples reuse discovery");
    check(discovery.Due(epoch+std::chrono::seconds(2))&&discovery.passes==2,"refresh at two seconds");
    check(discovery.Due(epoch+std::chrono::seconds(60))&&discovery.passes==3,"long idle refreshes once");
    check(!discovery.Due(epoch+std::chrono::seconds(60)),"no catch-up storm");
    using black::diagnostics_detail::GpuCounterSignature;
    GpuCounterSignature a{{L"engineB",L"engineA",L"engineB"},{L"memory"}};
    GpuCounterSignature b{{L"engineA",L"engineB"},{L"memory"}};
    a.Canonicalize();b.Canonicalize();
    check(a==b,"stable combined engine and memory signature reuses query");
    check(a.engines.size()==2,"duplicate engine instances deduplicated");
    b.memory.push_back(L"newMemory");b.Canonicalize();
    check(a!=b,"memory instance change rebuilds query");
    GpuCounterSignature c{{L"same"},{}};GpuCounterSignature d{{},{L"same"}};
    check(c!=d,"engine and memory namespaces distinguished");
    // Inspect only the counter schema, not another process's sample.
    DWORD counters=0,instances=0;
    PdhEnumObjectItemsW(nullptr,nullptr,L"GPU Engine",nullptr,&counters,nullptr,&instances,PERF_DETAIL_WIZARD,0);
    if(counters) {
        std::vector<wchar_t> list(counters),instanceList(instances);
        if(PdhEnumObjectItemsW(nullptr,nullptr,L"GPU Engine",list.data(),&counters,instanceList.data(),&instances,PERF_DETAIL_WIZARD,0)==ERROR_SUCCESS) {
            bool found=false;
            for(const wchar_t* item=list.data();*item;item+=std::wcslen(item)+1)
                found|=std::wstring_view(item)==black::diagnostics_detail::kGpuUtilizationCounter;
            check(found,"Windows GPU Engine utilization counter schema matches");
            std::cout<<"GPU Engine counter schema "<<(found?"PASS":"FAIL")<<"\n";
        } else std::cout<<"note: GPU counter schema unavailable\n";
    } else std::cout<<"note: GPU counter schema unavailable\n";
    // RAM accounting must always work; two calls give a usable snapshot.
    const auto first = black::QueryProcessDiagnostics();
    check(first.ramWorkingSetBytes > 0, "working set is reported");
    check(first.ramPrivateBytes > 0, "private commit is reported");
    check(first.ramWorkingSetBytes <= first.ramPrivateBytes + (256ull << 20),
          "working set is not absurdly larger than private commit");

    // A second call must be safe (PDH query rebuild/collect paths).
    const auto sampledAt=GpuDiscoveryCadence::Clock::now();
    const auto second = black::QueryProcessDiagnostics();
    check(second.gpuCounterDiscoveryPasses>=first.gpuCounterDiscoveryPasses,"discovery count monotonic");
    const auto burstStart=GpuDiscoveryCadence::Clock::now();
    for(unsigned i=0;i<32;++i) {
        const auto sample=black::QueryProcessDiagnostics();
        if(burstStart-sampledAt<std::chrono::milliseconds(100) &&
           GpuDiscoveryCadence::Clock::now()-burstStart<std::chrono::seconds(1))
            check(sample.gpuCounterDiscoveryPasses<=second.gpuCounterDiscoveryPasses+1,
                  "burst permits at most one discovery, not one per sample");
    }
    std::cout<<"DISCOVERY PASS count="<<first.gpuCounterDiscoveryPasses
             <<" -> "<<black::QueryProcessDiagnostics().gpuCounterDiscoveryPasses<<" (32 rapid samples)\n";
    check(second.ramWorkingSetBytes > 0, "second query keeps RAM reporting");
    check(second.gpuUtilizationPercent >= 0.0, "utilization is never negative");
    if (!second.gpuCountersAvailable) {
        std::cout << "note: GPU counters unavailable in this environment; RAM paths verified only\n";
    }
    // Existing caller remains main-thread, but concurrent diagnostic callers
    // must not corrupt PDH or DXGI state.
    std::array<black::ProcessDiagnostics,4> concurrent{};
    std::array<std::thread,4> threads;
    for(std::size_t i=0;i<threads.size();++i)
        threads[i]=std::thread([&,i]{concurrent[i]=black::QueryProcessDiagnostics();});
    for(auto& thread:threads)thread.join();
    for(const auto& sample:concurrent) {
        check(sample.ramWorkingSetBytes>0,"concurrent diagnostics return valid RAM");
        check(sample.gpuCounterQueryRebuilds==second.gpuCounterQueryRebuilds,
              "stable CPU-only counter signature does not rebuild");
    }
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
