#include "crash_diagnostics.h"

#include <windows.h>
#include <dbghelp.h>

#include <atomic>
#include <bit>
#include <cstdio>
#include <cwchar>
#include <cstring>

namespace black {
namespace {
constexpr DWORD kWaitMs = 10000;
constexpr unsigned kMaxRecords = 128;
std::atomic<bool> enabled{false};
std::atomic<unsigned> records{0};
std::atomic<std::uint32_t> lastPhase{0};
std::atomic<std::uint64_t> lastA{0}, lastB{0};
std::atomic<bool> crashClaimed{false};
std::atomic<bool> stopping{false};
HANDLE directoryHandle = INVALID_HANDLE_VALUE;
HANDLE logHandle = INVALID_HANDLE_VALUE;
HANDLE requestEvent = nullptr, completeEvent = nullptr, workerThread = nullptr;
HMODULE dbghelp = nullptr;
using DumpWriter = decltype(&MiniDumpWriteDump);
DumpWriter dumpWriter = nullptr;
LPTOP_LEVEL_EXCEPTION_FILTER previousFilter = nullptr;
EXCEPTION_POINTERS* exceptionPointers = nullptr;
DWORD exceptionThread = 0;
#ifdef BLACK_ENGINE_CRASH_TEST_HOOK
bool syntheticSnapshot = false;
#endif
// Reserve room for the internal extended-path prefix and all evidence suffixes.
constexpr std::size_t kPathCapacity = 32767;
constexpr std::size_t kDirectoryLimit = kPathCapacity - 90;
wchar_t rawDirectoryPath[kPathCapacity]{}, directoryPath[kPathCapacity]{},
    logPath[kPathCapacity]{}, partialPath[kPathCapacity]{}, dumpPath[kPathCapacity]{};

bool ValidLocalDirectory() noexcept {
    const auto* path = rawDirectoryPath;
    const std::size_t n = std::wcslen(path);
    // Preserve the local fixed-drive policy. Only internally generated extended
    // paths are accepted; user-provided device/UNC/stream paths remain refused.
    if (n < 4 || n >= kDirectoryLimit || !((path[0] >= L'A' && path[0] <= L'Z') ||
        (path[0] >= L'a' && path[0] <= L'z')) || path[1] != L':' || path[2] != L'\\' ||
        std::wcschr(path + 2, L':') || std::wcschr(path, L'/')) return false;
    wchar_t root[]{path[0], L':', L'\\', 0};
    if (GetDriveTypeW(root) != DRIVE_FIXED) return false;
    // Extended paths bypass Win32 normalization. Reject empty, dot, dot-dot,
    // trailing-space/dot and invalid components before adding the prefix.
    const wchar_t* component = path + 3;
    for (const wchar_t* end = component; ; ++end) {
        if (*end == L'\\' || !*end) {
            if (end == component || end[-1] == L'.' || end[-1] == L' ' ||
                end - component > 255) return false;
            if (!*end) break;
            component = end + 1;
        } else if (*end < 32 || std::wcschr(L"<>\"|?*", *end)) return false;
    }
    const bool extended = n >= MAX_PATH - 90;
    if (extended) {
        if (swprintf_s(directoryPath, L"\\\\?\\%ls", path) <= 0) return false;
    } else {
        wchar_t canonical[MAX_PATH]{};
        const DWORD length = GetFullPathNameW(path, MAX_PATH, canonical, nullptr);
        if (!length || length >= MAX_PATH || _wcsicmp(canonical, path) != 0) return false;
        if (wcscpy_s(directoryPath, path)) return false;
    }
    // All ancestor directories must exist and must not be reparse points.
    for (wchar_t* end = directoryPath + (extended ? 7 : 3); ; ++end) {
        if (*end != L'\\' && *end != 0) continue;
        const wchar_t saved = *end;
        *end = 0;
        const DWORD attr = GetFileAttributesW(directoryPath);
        *end = saved;
        if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY) ||
            (attr & FILE_ATTRIBUTE_REPARSE_POINT)) return false;
        if (!saved) break;
    }
    return true;
}

void WriteLine(const char* line) noexcept {
    if (logHandle == INVALID_HANDLE_VALUE) return;
    DWORD wrote = 0;
    WriteFile(logHandle, line, static_cast<DWORD>(std::strlen(line)), &wrote, nullptr);
    FlushFileBuffers(logHandle);
}

void WriteStatus(const char* kind, DWORD detail) noexcept {
    char text[128]{};
    if (sprintf_s(text, "%s detail=%08lx\n", kind, detail) > 0) WriteLine(text);
}

struct DumpIo {
    HANDLE file;
    bool started = false, finished = false, failed = false;
};

BOOL CALLBACK BoundedDumpIo(PVOID opaque, const PMINIDUMP_CALLBACK_INPUT in,
                            PMINIDUMP_CALLBACK_OUTPUT out) noexcept {
    if (!opaque || !in || !out) return FALSE;
    auto& io = *static_cast<DumpIo*>(opaque);
    switch (in->CallbackType) {
    case IoStartCallback:
        io.started = true;
        out->Status = S_FALSE; // DbgHelp must route every write through our callback.
        return TRUE;
    case IoWriteAllCallback: {
        const auto& data = in->Io;
        if (!io.started || io.failed || !CrashDumpWriteFits(data.Offset, data.BufferBytes)) {
            io.failed = true;
            return FALSE;
        }
        LARGE_INTEGER pos{};
        pos.QuadPart = static_cast<LONGLONG>(data.Offset);
        DWORD written = 0;
        if (!SetFilePointerEx(io.file, pos, nullptr, FILE_BEGIN) ||
            !WriteFile(io.file, data.Buffer, data.BufferBytes, &written, nullptr) ||
            written != data.BufferBytes) {
            io.failed = true;
            return FALSE;
        }
        out->Status = S_OK;
        return TRUE;
    }
    case IoFinishCallback:
        io.finished = true;
        out->Status = io.failed ? E_FAIL : S_OK;
        return !io.failed;
    case CancelCallback:
        out->CheckCancel = FALSE;
        out->Cancel = FALSE;
        return TRUE;
    case MemoryCallback:
    case WriteKernelMinidumpCallback:
        return FALSE; // No extra memory regions or kernel capture.
    case IsProcessSnapshotCallback:
        out->Status = S_OK; // This process handle is not a process snapshot.
        return TRUE;
    default:
        return TRUE;
    }
}

DWORD WINAPI DumpWorker(void*) noexcept {
    if (WaitForSingleObject(requestEvent, INFINITE) != WAIT_OBJECT_0 || stopping.load()) return 0;
    // Exception pointers remain valid while the unhandled filter waits.
    const DWORD code = exceptionPointers && exceptionPointers->ExceptionRecord
        ? exceptionPointers->ExceptionRecord->ExceptionCode : 0;
#ifdef BLACK_ENGINE_CRASH_TEST_HOOK
    WriteStatus(syntheticSnapshot ? "synthetic_snapshot" : "unhandled_exception", code);
#else
    WriteStatus("unhandled_exception", code);
#endif
    WriteStatus("exception_thread", exceptionThread);
    char last[128]{};
    if (sprintf_s(last, "last_phase=%u a=%llu b=%llu\n", lastPhase.load(),
        static_cast<unsigned long long>(lastA.load()), static_cast<unsigned long long>(lastB.load())) > 0) WriteLine(last);
    if (!ValidLocalDirectory()) {
        WriteStatus("dump_refused_directory", ERROR_ACCESS_DENIED);
        SetEvent(completeEvent);
        return 0;
    }
    HANDLE file = CreateFileW(partialPath, GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        WriteStatus("dump_open_failed", GetLastError());
        SetEvent(completeEvent);
        return 0;
    }
    MINIDUMP_EXCEPTION_INFORMATION info{exceptionThread, exceptionPointers, FALSE};
    DumpIo io{file};
    MINIDUMP_CALLBACK_INFORMATION callback{BoundedDumpIo, &io};
    // No default output handle: unsupported custom I/O must fail rather than
    // bypass the explicit size limit. MiniDumpNormal is not full process memory.
    const BOOL success = dumpWriter(GetCurrentProcess(), GetCurrentProcessId(), nullptr,
        MiniDumpNormal, exceptionPointers ? &info : nullptr, nullptr, &callback);
    const DWORD error = success ? ERROR_SUCCESS : GetLastError();
    const BOOL flushed = FlushFileBuffers(file);
    CloseHandle(file);
    if (success && io.started && io.finished && !io.failed && flushed &&
        MoveFileExW(partialPath, dumpPath, MOVEFILE_WRITE_THROUGH)) {
        WriteStatus("minidump_saved", ERROR_SUCCESS);
    } else {
        WriteStatus("minidump_failed_or_incomplete", error ? error : GetLastError());
        // Retain a clearly marked partial if removal fails; never publish it as a dump.
        DeleteFileW(partialPath);
    }
    SetEvent(completeEvent);
    return 0;
}

LONG WINAPI UnhandledFilter(EXCEPTION_POINTERS* exception) noexcept {
    if (enabled.load() && !crashClaimed.exchange(true)) {
        exceptionPointers = exception;
        exceptionThread = GetCurrentThreadId();
        SetEvent(requestEvent);
        WaitForSingleObject(completeEvent, kWaitMs);
    }
    // Never swallow the fault or change the Windows reporting policy.
    return previousFilter ? previousFilter(exception) : EXCEPTION_CONTINUE_SEARCH;
}

void ReleaseSetup() noexcept {
    if (workerThread) { CloseHandle(workerThread); workerThread = nullptr; }
    if (requestEvent) { CloseHandle(requestEvent); requestEvent = nullptr; }
    if (completeEvent) { CloseHandle(completeEvent); completeEvent = nullptr; }
    if (logHandle != INVALID_HANDLE_VALUE) { CloseHandle(logHandle); logHandle = INVALID_HANDLE_VALUE; }
    if (directoryHandle != INVALID_HANDLE_VALUE) { CloseHandle(directoryHandle); directoryHandle = INVALID_HANDLE_VALUE; }
    if (dbghelp) { FreeLibrary(dbghelp); dbghelp = nullptr; dumpWriter = nullptr; }
}

bool Start() noexcept {
    const DWORD chars = GetEnvironmentVariableW(L"BLACK_ENGINE_CRASH_DIR", rawDirectoryPath, static_cast<DWORD>(kPathCapacity));
    if (!chars) return false; // Default: no handler, files, DLL or worker.
    if (chars >= kPathCapacity || !ValidLocalDirectory()) {
        std::fputs("Black Engine crash diagnostics: existing local fixed directory required.\n", stderr);
        return false;
    }
    directoryHandle = CreateFileW(directoryPath, FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (directoryHandle == INVALID_HANDLE_VALUE) return false;
    BY_HANDLE_FILE_INFORMATION dirInfo{};
    if (!GetFileInformationByHandle(directoryHandle, &dirInfo) ||
        (dirInfo.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) { ReleaseSetup(); return false; }

    SYSTEMTIME now{};
    GetSystemTime(&now);
    wchar_t stem[kPathCapacity]{};
    if (swprintf_s(stem, L"%ls\\black-crash-%04u%02u%02uT%02u%02u%02u-%03u-%lu",
        directoryPath, static_cast<unsigned>(now.wYear), static_cast<unsigned>(now.wMonth),
        static_cast<unsigned>(now.wDay), static_cast<unsigned>(now.wHour),
        static_cast<unsigned>(now.wMinute), static_cast<unsigned>(now.wSecond),
        static_cast<unsigned>(now.wMilliseconds), GetCurrentProcessId()) <= 0 ||
        swprintf_s(logPath, L"%ls.log", stem) <= 0 ||
        swprintf_s(partialPath, L"%ls.dmp.partial", stem) <= 0 ||
        swprintf_s(dumpPath, L"%ls.dmp", stem) <= 0) { ReleaseSetup(); return false; }

    dbghelp = LoadLibraryExW(L"dbghelp.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!dbghelp) { ReleaseSetup(); return false; }
    dumpWriter = std::bit_cast<DumpWriter>(GetProcAddress(dbghelp, "MiniDumpWriteDump"));
    requestEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    completeEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!dumpWriter || !requestEvent || !completeEvent) { ReleaseSetup(); return false; }
    logHandle = CreateFileW(logPath, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
                            CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (logHandle == INVALID_HANDLE_VALUE) { ReleaseSetup(); return false; }
    stopping.store(false);
    crashClaimed.store(false);
    records.store(0);
    workerThread = CreateThread(nullptr, 0, DumpWorker, nullptr, 0, nullptr);
    if (!workerThread) { ReleaseSetup(); DeleteFileW(logPath); return false; }
    previousFilter = SetUnhandledExceptionFilter(UnhandledFilter);
    enabled.store(true);
    RecordCrashPhase(CrashPhase::ProcessStart);
    return true;
}
} // namespace

CrashDiagnosticsScope::CrashDiagnosticsScope() noexcept {
    if (!enabled.load()) active_ = Start();
}
CrashDiagnosticsScope::~CrashDiagnosticsScope() noexcept {
    if (!active_) return;
    RecordCrashPhase(CrashPhase::ProcessExit);
    enabled.store(false);
    SetUnhandledExceptionFilter(previousFilter);
    if (!crashClaimed.load()) {
        stopping.store(true);
        SetEvent(requestEvent);
        if (WaitForSingleObject(workerThread, kWaitMs) == WAIT_OBJECT_0) ReleaseSetup();
    }
}
const wchar_t* CrashDiagnosticsScope::LogPath() const noexcept { return active_ ? logPath : L""; }

bool CrashDiagnosticsEnabled() noexcept { return enabled.load(); }
#ifdef BLACK_ENGINE_CRASH_TEST_HOOK
bool TestRequestOwnProcessSnapshot() noexcept {
    if (!enabled.load() || crashClaimed.load() || syntheticSnapshot) return false;
    syntheticSnapshot = true;
    exceptionPointers = nullptr;
    exceptionThread = GetCurrentThreadId();
    SetEvent(requestEvent);
    return WaitForSingleObject(completeEvent, kWaitMs) == WAIT_OBJECT_0;
}
#endif
void RecordCrashPhase(CrashPhase phase, std::uint64_t a, std::uint64_t b) noexcept {
    if (!enabled.load()) return;
    lastA.store(a); lastB.store(b); lastPhase.store(static_cast<std::uint32_t>(phase));
    if (records.fetch_add(1) >= kMaxRecords) return;
    char line[128]{};
    if (sprintf_s(line, "phase=%u tick=%llu a=%llu b=%llu\n", static_cast<unsigned>(phase),
        static_cast<unsigned long long>(GetTickCount64()), static_cast<unsigned long long>(a),
        static_cast<unsigned long long>(b)) > 0) WriteLine(line);
}
} // namespace black
