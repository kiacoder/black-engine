#pragma once

#include <cstdint>

namespace black {

// Fixed numeric diagnostics only: no arbitrary message, project path, input,
// command line or environment value is copied into the breadcrumb stream.
enum class CrashPhase : std::uint32_t {
    ProcessStart = 1, RendererInitBegin, RendererInitSuccess, RendererInitFailure,
    FirstFrameSuccess, FirstFrameFailure, ProcessExit,
    D3D12Adapter, D3D12DriverVersion, D3D12TeardownBegin, D3D12QueueWaitComplete,
    D3D12QueueWaitUnproven, D3D12CommandListRelease, D3D12MappedResources,
    D3D12RetiredResources, D3D12LivePipelines, D3D12Resources, D3D12Allocators,
    D3D12QueueRelease, D3D12DeviceRelease, D3D12TeardownComplete,
};

constexpr std::uint64_t kCrashDumpLimit = 64ull * 1024 * 1024;
constexpr bool CrashDumpWriteFits(std::uint64_t offset, std::uint64_t bytes) noexcept {
    return offset <= kCrashDumpLimit && bytes <= kCrashDumpLimit - offset;
}

// Windows-only, process-wide; construct at application entry before creating
// native devices and destroy after their teardown. Default off. One active
// scope, not intended for concurrent start/stop or library-owned installation.
class CrashDiagnosticsScope final {
public:
    CrashDiagnosticsScope() noexcept;
    ~CrashDiagnosticsScope() noexcept;
    CrashDiagnosticsScope(const CrashDiagnosticsScope&) = delete;
    CrashDiagnosticsScope& operator=(const CrashDiagnosticsScope&) = delete;

    [[nodiscard]] bool Enabled() const noexcept { return active_; }
    [[nodiscard]] const wchar_t* LogPath() const noexcept;

private:
    bool active_ = false;
};

[[nodiscard]] bool CrashDiagnosticsEnabled() noexcept;
void RecordCrashPhase(CrashPhase phase, std::uint64_t a = 0, std::uint64_t b = 0) noexcept;
#ifdef BLACK_ENGINE_CRASH_TEST_HOOK
// Compiled only into the isolated CPU test executable, never the engine.
[[nodiscard]] bool TestRequestOwnProcessSnapshot() noexcept;
#endif

} // namespace black
