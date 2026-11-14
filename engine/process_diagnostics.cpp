#include "process_diagnostics.h"

#include <windows.h>
#include <dxgi1_4.h>
#include <pdh.h>
#include <psapi.h>
#include <wrl/client.h>

#include <algorithm>
#include <string>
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
            adapter1->GetDesc1(&desc);
            if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) {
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

    void Query(std::uint64_t& outBudget, std::uint64_t& outUsage, bool& outPressure) {
        EnsureInit();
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
// the query is rebuilt; the first sample after a rebuild reports zero.
struct GpuSampler {
    PDH_HQUERY query = nullptr;
    std::vector<PDH_HCOUNTER> utilization;
    std::vector<PDH_HCOUNTER> dedicated;
    std::vector<PDH_HCOUNTER> shared;
    std::vector<std::wstring> counterSources; // instance names the counters were built from
    bool hasCounters = false;
};

bool EnumerateInstanceNames(const wchar_t* object, std::vector<std::wstring>& names) {
    DWORD listSize = 0;
    DWORD detailSize = 0;
    // First call only sizes the buffer; any status is fine as long as a size came back.
    PdhEnumObjectItemsW(nullptr, nullptr, object, nullptr, &listSize,
                        nullptr, &detailSize, PERF_DETAIL_WIZARD, 0);
    if (listSize == 0) return false;
    std::vector<wchar_t> buffer(listSize);
    const PDH_STATUS status = PdhEnumObjectItemsW(nullptr, nullptr, object, buffer.data(), &listSize,
                                                  nullptr, &detailSize, PERF_DETAIL_WIZARD, 0);
    if (status != ERROR_SUCCESS) return false;
    names.clear();
    for (const wchar_t* entry = buffer.data(); *entry != L'\0'; entry += std::wcslen(entry) + 1) {
        names.emplace_back(entry);
    }
    return true;
}

bool AddEnglishCounter(PDH_HQUERY query, const std::wstring& path, PDH_HCOUNTER& counter) {
    return PdhAddEnglishCounterW(query, path.c_str(), 0, &counter) == ERROR_SUCCESS;
}

void RebuildCounters(GpuSampler& sampler, const std::vector<std::wstring>& engineInstances,
                     const std::vector<std::wstring>& memoryInstances) {
    if (sampler.query) {
        PdhCloseQuery(sampler.query);
        sampler.query = nullptr;
    }
    sampler.utilization.clear();
    sampler.dedicated.clear();
    sampler.shared.clear();
    sampler.counterSources.clear();
    sampler.hasCounters = false;
    if (engineInstances.empty()) return;
    if (PdhOpenQueryW(nullptr, 0, &sampler.query) != ERROR_SUCCESS) return;

    bool added = false;
    for (const auto& instance : engineInstances) {
        PDH_HCOUNTER counter = nullptr;
        if (AddEnglishCounter(sampler.query, L"\\GPU Engine(" + instance + L")\\UtilizationPercentage", counter)) {
            sampler.utilization.push_back(counter);
            sampler.counterSources.push_back(instance);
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
    sampler.counterSources.shrink_to_fit();
    sampler.hasCounters = added;
    if (!added) {
        PdhCloseQuery(sampler.query);
        sampler.query = nullptr;
    }
}

double SumFormattedDouble(const std::vector<PDH_HCOUNTER>& counters) {
    double sum = 0.0;
    PDH_FMT_COUNTERVALUE value{};
    for (const PDH_HCOUNTER counter : counters) {
        if (PdhGetFormattedCounterValue(counter, PDH_FMT_DOUBLE, nullptr, &value) == ERROR_SUCCESS) {
            sum += value.doubleValue;
        }
    }
    return sum;
}

std::uint64_t SumFormattedLarge(const std::vector<PDH_HCOUNTER>& counters) {
    std::uint64_t sum = 0;
    PDH_FMT_COUNTERVALUE value{};
    for (const PDH_HCOUNTER counter : counters) {
        if (PdhGetFormattedCounterValue(counter, PDH_FMT_LARGE, nullptr, &value) == ERROR_SUCCESS &&
            value.largeValue > 0) {
            sum += static_cast<std::uint64_t>(value.largeValue);
        }
    }
    return sum;
}

} // namespace

ProcessDiagnostics QueryProcessDiagnostics() {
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
    static GpuSampler sampler;
    const std::wstring prefix = L"pid_" + std::to_wstring(GetCurrentProcessId()) + L"_";

    std::vector<std::wstring> engineInstances;
    std::vector<std::wstring> memoryInstances;
    std::vector<std::wstring> processEngineInstances;
    std::vector<std::wstring> processMemoryInstances;
    std::vector<std::wstring> signature;
    if (EnumerateInstanceNames(L"GPU Engine", engineInstances) &&
        EnumerateInstanceNames(L"GPU Process Memory", memoryInstances)) {
        const auto matches = [&](const std::wstring& name) {
            return name.compare(0, prefix.size(), prefix) == 0;
        };
        for (const auto& name : engineInstances) {
            if (matches(name)) {
                processEngineInstances.push_back(name);
                signature.push_back(name);
            }
        }
        for (const auto& name : memoryInstances) {
            if (matches(name)) {
                processMemoryInstances.push_back(name);
                signature.push_back(name);
            }
        }
    }

    std::sort(signature.begin(), signature.end());
    std::vector<std::wstring> previous = sampler.counterSources;
    std::sort(previous.begin(), previous.end());
    if (signature != previous) {
        RebuildCounters(sampler, processEngineInstances, processMemoryInstances);
    }

    if (sampler.query && sampler.hasCounters &&
        PdhCollectQueryData(sampler.query) == ERROR_SUCCESS) {
        result.gpuUtilizationPercent = SumFormattedDouble(sampler.utilization);
        result.gpuDedicatedBytes = SumFormattedLarge(sampler.dedicated);
        result.gpuSharedBytes = SumFormattedLarge(sampler.shared);
        result.gpuCountersAvailable = true;
    }

    static DxgiVramWatcher vramWatcher;
    vramWatcher.Query(result.dxgiVramBudgetBytes, result.dxgiVramUsageBytes,
                      result.vramPressureWarning);
    return result;
}

} // namespace black
