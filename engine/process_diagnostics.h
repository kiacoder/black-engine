#pragma once

#include <cstdint>

namespace black {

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
    bool gpuCountersAvailable = false;     // False when the GPU performance counters are absent.
};

// Windows-only. GPU numbers come from the PDH "GPU Engine" and "GPU Process
// Memory" counter sets filtered to the calling process id. Utilization
// reflects the interval since the previous call; call about once per second.
// Call from one thread only.
ProcessDiagnostics QueryProcessDiagnostics();

} // namespace black
