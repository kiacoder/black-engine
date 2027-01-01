#pragma once

#include <cstdint>
#include <chrono>
#include <algorithm>
#include <string>
#include <vector>

namespace black {

namespace diagnostics_detail {
// Engine and process-memory instance namespaces are distinct. Canonicalize
// both before comparing, so a stable set never resets a PDH rate query.
struct GpuCounterSignature {
    std::vector<std::wstring> engines, memory;
    void Canonicalize() {
        for(auto* values:{&engines,&memory}) {
            std::sort(values->begin(),values->end());
            values->erase(std::unique(values->begin(),values->end()),values->end());
        }
    }
    bool operator==(const GpuCounterSignature&) const = default;
};
inline constexpr wchar_t kGpuUtilizationCounter[]=L"Utilization Percentage";
// PDH instance discovery is expensive; sampling existing counters is independent.
struct GpuDiscoveryCadence {
    using Clock=std::chrono::steady_clock;
    static constexpr auto interval=std::chrono::seconds(2);
    bool Due(Clock::time_point now) noexcept {
        if(started && now<next) return false;
        started=true;next=now+interval;++passes;return true;
    }
    bool started=false;
    Clock::time_point next{};
    std::uint64_t passes=0;
};
}

// Per-process resource diagnostics for Black Engine itself — no other
// process's usage is included.
struct ProcessDiagnostics {
    double gpuUtilizationPercent = 0.0;    // Sum over this process's GPU engine instances.
    std::uint64_t gpuDedicatedBytes = 0;   // VRAM reserved for this process.
    std::uint64_t gpuSharedBytes = 0;      // Shared GPU memory used by this process.
    std::uint64_t ramPrivateBytes = 0;     // Private commit charged to this process.
    std::uint64_t ramWorkingSetBytes = 0;  // Physical RAM mapped into this process.
    std::uint64_t dxgiVramBudgetBytes = 0; // OS-granted local VRAM budget (IDXGIAdapter3).
    std::uint64_t dxgiVramUsageBytes = 0;  // Current local VRAM usage reported by DXGI.
    bool vramPressureWarning = false;      // True when usage > 85% of budget or OS budget event fired.
    bool gpuCountersAvailable = false;     // True only when a valid rate sample is available.
    std::uint64_t gpuCounterQueryRebuilds = 0; // Lifetime count; stable signatures reuse the query.
    std::uint64_t gpuCounterDiscoveryPasses = 0; // Lifetime count; discovery is throttled.
};

// Windows-only. GPU numbers come from the PDH "GPU Engine" and "GPU Process
// Memory" counter sets filtered to the calling process id. Utilization
// reflects the interval since the previous call; call about once per second.
// Concurrent callers are serialized; utilization is the shared sampling interval.
ProcessDiagnostics QueryProcessDiagnostics(const wchar_t* adapterName = nullptr);

} // namespace black
