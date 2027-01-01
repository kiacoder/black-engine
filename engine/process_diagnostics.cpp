#include "process_diagnostics.h"

#include <windows.h>
#include <dxgi1_4.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <psapi.h>
#include <wrl/client.h>

#include <algorithm>
#include <mutex>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace black {

namespace {

// OS VRAM budget listener (open tasks §4.6b): registers a kernel event with
// IDXGIAdapter3::RegisterVideoMemoryBudgetChangeNotificationEvent so Windows
// wakes us whenever available VRAM shrinks on 4 GB cards.
struct DxgiVramWatcher {
    Microsoft::WRL::ComPtr<IDXGIAdapter3> adapter3;
    HANDLE budgetEvent = nullptr;
    DWORD cookie = 0;
    bool initialized = false;
    std::wstring requestedAdapter;

    void Reset() {
        if (adapter3 && cookie) adapter3->UnregisterVideoMemoryBudgetChangeNotification(cookie);
        if (budgetEvent) CloseHandle(budgetEvent);
        adapter3.Reset();
        budgetEvent = nullptr;
        cookie = 0;
        initialized = false;
    }

    ~DxgiVramWatcher() {
        if (adapter3 && cookie) {
            adapter3->UnregisterVideoMemoryBudgetChangeNotification(cookie);
        }
        if (budgetEvent) {
            CloseHandle(budgetEvent);
        }
    }

    void EnsureInit() {
        if (initialized) return;
        initialized = true;
        Microsoft::WRL::ComPtr<IDXGIFactory4> factory;
        if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return;
        Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter1;
        for (UINT i = 0; factory->EnumAdapters1(i, &adapter1) != DXGI_ERROR_NOT_FOUND; ++i) {
            DXGI_ADAPTER_DESC1 desc{};
            if (FAILED(adapter1->GetDesc1(&desc))) { adapter1.Reset(); continue; }
            if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE ||
                (!requestedAdapter.empty() && requestedAdapter != desc.Description)) {
                adapter1.Reset();
                continue;
            }
            if (SUCCEEDED(adapter1.As(&adapter3))) {
                budgetEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
                if (budgetEvent) {
                    if (FAILED(adapter3->RegisterVideoMemoryBudgetChangeNotificationEvent(
                            budgetEvent, &cookie))) {
                        CloseHandle(budgetEvent);
                        budgetEvent = nullptr;
                        cookie = 0;
                    }
                }
                break;
            }
            adapter1.Reset();
        }
    }

    void Query(const wchar_t* adapterName, std::uint64_t& outBudget,
               std::uint64_t& outUsage, bool& outPressure) {
        const std::wstring requested = adapterName ? adapterName : L"";
        if (requested != requestedAdapter) {
            Reset();
            requestedAdapter = requested;
        }
        EnsureInit();
        if (!adapter3) return;
        if (!adapter3) return;
        const bool eventSignaled = budgetEvent &&
                                   (WaitForSingleObject(budgetEvent, 0) == WAIT_OBJECT_0);
        DXGI_QUERY_VIDEO_MEMORY_INFO info{};
        if (SUCCEEDED(adapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info))) {
            outBudget = info.Budget;
            outUsage = info.CurrentUsage;
            outPressure = eventSignaled ||
                          (info.Budget > 0 && info.CurrentUsage * 100 >= info.Budget * 85);
        }
    }
};

// Rate counters (GPU utilization) need two samples over an interval, so the
// PDH query is kept alive across calls. When the set of GPU engine instances
// for this process changes (D3D usage appears, moves engines, or goes idle),
// the query is rebuilt; the first sample remains unavailable until a valid rate is collected.
struct GpuSampler {
    PDH_HQUERY query = nullptr;
    std::vector<PDH_HCOUNTER> utilization;
    std::vector<PDH_HCOUNTER> dedicated;
    std::vector<PDH_HCOUNTER> shared;
    diagnostics_detail::GpuCounterSignature counterSources;
    diagnostics_detail::GpuDiscoveryCadence discovery;
    std::uint64_t rebuilds = 0;
    ~GpuSampler() { if(query) PdhCloseQuery(query); }
    bool hasCounters = false;
};

bool EnumerateInstanceNames(const wchar_t* object, std::vector<std::wstring>& names) {
    // PDH has TWO independent multi-string buffers: counter names and
    // instance names. Filtering counter names for pid_* always yields none.
    for(unsigned attempt=0;attempt<3;++attempt) {
        DWORD counterSize=0,instanceSize=0;
        const auto initial=PdhEnumObjectItemsW(nullptr,nullptr,object,nullptr,&counterSize,
            nullptr,&instanceSize,PERF_DETAIL_WIZARD,0);
        if(initial!=PDH_MORE_DATA&&initial!=ERROR_SUCCESS)return false;
        if(!instanceSize){names.clear();return true;}
        if(counterSize>1024*1024||instanceSize>4*1024*1024)return false;
        std::vector<wchar_t> counters(counterSize),instances(instanceSize);
        const auto status=PdhEnumObjectItemsW(nullptr,nullptr,object,counters.data(),&counterSize,
            instances.data(),&instanceSize,PERF_DETAIL_WIZARD,0);
        if(status==PDH_MORE_DATA)continue;
        if(status!=ERROR_SUCCESS)return false;
        names.clear();
        // Parse bounded multi-string storage, never scan beyond the returned buffer.
        for(auto it=instances.begin();it!=instances.end()&&*it!=L'\0';) {
            const auto end=std::find(it,instances.end(),L'\0');
            if(end==instances.end())return false;
            names.emplace_back(it,end);
            it=end+1;
        }
        return true;
    }
    return false;
}

bool AddEnglishCounter(PDH_HQUERY query, const std::wstring& path, PDH_HCOUNTER& counter) {
    return PdhAddEnglishCounterW(query, path.c_str(), 0, &counter) == ERROR_SUCCESS;
}

void RebuildCounters(GpuSampler& sampler, const diagnostics_detail::GpuCounterSignature& sources) {
    ++sampler.rebuilds;
    sampler.counterSources=sources;
    const auto& engineInstances=sources.engines;
    const auto& memoryInstances=sources.memory;
    if (sampler.query) {
        PdhCloseQuery(sampler.query);
        sampler.query = nullptr;
    }
    sampler.utilization.clear();
    sampler.dedicated.clear();
    sampler.shared.clear();
    sampler.hasCounters = false;
    if (engineInstances.empty() && memoryInstances.empty()) return;
    if (PdhOpenQueryW(nullptr, 0, &sampler.query) != ERROR_SUCCESS) return;

    bool added = false;
    for (const auto& instance : engineInstances) {
        PDH_HCOUNTER counter = nullptr;
        if (AddEnglishCounter(sampler.query, L"\\GPU Engine(" + instance + L")\\" + diagnostics_detail::kGpuUtilizationCounter, counter)) {
            sampler.utilization.push_back(counter);
            added = true;
        }
    }
    for (const auto& instance : memoryInstances) {
        PDH_HCOUNTER counter = nullptr;
        if (AddEnglishCounter(sampler.query, L"\\GPU Process Memory(" + instance + L")\\Dedicated Usage", counter)) {
            sampler.dedicated.push_back(counter);
            added = true;
        }
        counter = nullptr;
        if (AddEnglishCounter(sampler.query, L"\\GPU Process Memory(" + instance + L")\\Shared Usage", counter)) {
            sampler.shared.push_back(counter);
            added = true;
        }
    }
    sampler.hasCounters = added;
    if (!added) {
        PdhCloseQuery(sampler.query);
        sampler.query = nullptr;
    }
}

double SumFormattedDouble(const std::vector<PDH_HCOUNTER>& counters, bool& valid) {
    valid=false;
    double sum = 0.0;
    PDH_FMT_COUNTERVALUE value{};
    for (const PDH_HCOUNTER counter : counters) {
        if (PdhGetFormattedCounterValue(counter, PDH_FMT_DOUBLE, nullptr, &value) == ERROR_SUCCESS &&
            (value.CStatus == PDH_CSTATUS_VALID_DATA || value.CStatus == PDH_CSTATUS_NEW_DATA) &&
            std::isfinite(value.doubleValue) && value.doubleValue >= 0.0) {
            sum += value.doubleValue;
            valid=true;
        }
    }
    return sum;
}

std::uint64_t SumFormattedLarge(const std::vector<PDH_HCOUNTER>& counters) {
    std::uint64_t sum = 0;
    PDH_FMT_COUNTERVALUE value{};
    for (const PDH_HCOUNTER counter : counters) {
        if (PdhGetFormattedCounterValue(counter, PDH_FMT_LARGE, nullptr, &value) == ERROR_SUCCESS &&
            (value.CStatus == PDH_CSTATUS_VALID_DATA || value.CStatus == PDH_CSTATUS_NEW_DATA) &&
            value.largeValue > 0) {
            sum += static_cast<std::uint64_t>(value.largeValue);
        }
    }
    return sum;
}

} // namespace

ProcessDiagnostics QueryProcessDiagnostics(const wchar_t* adapterName) {
    ProcessDiagnostics result;

    // RAM: private commit and working set of this process only.
    PROCESS_MEMORY_COUNTERS_EX memoryCounters{};
    memoryCounters.cb = sizeof(memoryCounters);
    if (GetProcessMemoryInfo(GetCurrentProcess(),
                             reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memoryCounters), sizeof(memoryCounters))) {
        result.ramPrivateBytes = static_cast<std::uint64_t>(memoryCounters.PrivateUsage);
        result.ramWorkingSetBytes = static_cast<std::uint64_t>(memoryCounters.WorkingSetSize);
    }

    // GPU: PDH counters filtered to this process id.
    static std::mutex samplingMutex;
    const std::lock_guard lock(samplingMutex);
    static GpuSampler sampler;
    static const std::wstring prefix = L"pid_" + std::to_wstring(GetCurrentProcessId()) + L"_";
    if(sampler.discovery.Due(diagnostics_detail::GpuDiscoveryCadence::Clock::now())) {
        // A transient discovery failure is not proof that existing counters
        // disappeared. Replace each namespace only after successful enumeration.
        auto signature=sampler.counterSources;
        const auto refresh=[&](const wchar_t* object, std::vector<std::wstring>& destination) {
            std::vector<std::wstring> names;
            if(!EnumerateInstanceNames(object,names))return;
            destination.clear();
            for(auto& name:names)if(name.compare(0,prefix.size(),prefix)==0)
                destination.push_back(std::move(name));
        };
        refresh(L"GPU Engine",signature.engines);
        refresh(L"GPU Process Memory",signature.memory);
        signature.Canonicalize();
        if(signature!=sampler.counterSources ||
           (!sampler.hasCounters&&(!signature.engines.empty()||!signature.memory.empty())))
            RebuildCounters(sampler,signature);
    }
    result.gpuCounterQueryRebuilds=sampler.rebuilds;
    result.gpuCounterDiscoveryPasses=sampler.discovery.passes;

    if (sampler.query && sampler.hasCounters &&
        PdhCollectQueryData(sampler.query) == ERROR_SUCCESS) {
        result.gpuUtilizationPercent = SumFormattedDouble(sampler.utilization,result.gpuCountersAvailable);
        result.gpuDedicatedBytes = SumFormattedLarge(sampler.dedicated);
        result.gpuSharedBytes = SumFormattedLarge(sampler.shared);
    }

    static DxgiVramWatcher vramWatcher;
    vramWatcher.Query(adapterName, result.dxgiVramBudgetBytes, result.dxgiVramUsageBytes,
                      result.vramPressureWarning);
    return result;
}

} // namespace black
