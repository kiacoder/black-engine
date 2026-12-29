#include "crash_diagnostics.h"

#include <windows.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

int main(int argc, char** argv) {
#ifdef BLACK_ENGINE_CRASH_TEST_HOOK
    if (argc == 2 && std::string(argv[1]) == "--snapshot-self-test") {
        // Explicit opt-in; run this isolated test only with a sanitized
        // process environment. Never inspect beyond the four-byte signature.
        SetEnvironmentVariableW(L"BLACK_ENGINE_CRASH_DIR", std::filesystem::current_path().c_str());
        std::filesystem::path log;
        bool completed = false;
        {
            black::CrashDiagnosticsScope scope;
            if (scope.Enabled()) {
                log = scope.LogPath();
                completed = black::TestRequestOwnProcessSnapshot();
            }
        }
        if (log.empty()) return 1;
        auto dump = log; dump.replace_extension(".dmp");
        auto partial = log; partial.replace_extension(".dmp.partial");
        bool valid = false;
        if (completed && std::filesystem::is_regular_file(dump)) {
            const auto bytes = std::filesystem::file_size(dump);
            std::ifstream input(dump, std::ios::binary);
            char signature[4]{};
            input.read(signature, sizeof(signature));
            const bool signatureValid = input.gcount() == 4 && std::string(signature, 4) == "MDMP";
            input.close();
            valid = signatureValid && bytes >= 32 && bytes <= black::kCrashDumpLimit;
            std::cout << "Synthetic current-process dump signature "
                      << (signatureValid ? "MDMP" : "invalid") << "; bytes=" << bytes << '\n';
        }
        if (!valid) {
            std::ifstream status(log);
            std::cout << "Synthetic snapshot diagnostic statuses:\n" << status.rdbuf();
        }
        // Never preserve the synthetic dump or inspect its payload.
        for (const auto& ownFile : {dump, partial, log}) {
            if (std::filesystem::exists(ownFile)) std::filesystem::remove(ownFile);
        }
        return valid ? 0 : 1;
    }
#endif
    if (argc != 1) return 1;
    int failures = 0;
    auto check = [&](bool value, const char* text) {
        if (!value) { std::cerr << "FAIL: " << text << '\n'; ++failures; }
    };
    check(black::CrashDumpWriteFits(0, black::kCrashDumpLimit), "exact dump cap");
    check(black::CrashDumpWriteFits(black::kCrashDumpLimit, 0), "zero bytes at cap");
    check(!black::CrashDumpWriteFits(black::kCrashDumpLimit, 1), "one-byte overflow refused");
    check(!black::CrashDumpWriteFits(UINT64_MAX, 0), "offset overflow refused");
    check(!black::CrashDumpWriteFits(1, UINT64_MAX), "length overflow refused");

    // This test process owns its environment, never changes registry or WER.
    SetEnvironmentVariableW(L"BLACK_ENGINE_CRASH_DIR", nullptr);
    {
        black::CrashDiagnosticsScope scope;
        check(!scope.Enabled() && !black::CrashDiagnosticsEnabled() && !*scope.LogPath(),
              "default off");
    }
    SetEnvironmentVariableW(L"BLACK_ENGINE_CRASH_DIR", L"..");
    {
        black::CrashDiagnosticsScope scope;
        check(!scope.Enabled(), "relative destination refused");
    }
    // Build trees may be junctions; use the existing private OS temp directory
    // rather than weakening the production destination's reparse refusal.
    const auto cwd = std::filesystem::canonical(std::filesystem::temp_directory_path());
    SetEnvironmentVariableW(L"BLACK_ENGINE_CRASH_DIR", cwd.c_str());
    std::filesystem::path log;
    {
        black::CrashDiagnosticsScope scope;
        check(scope.Enabled() && black::CrashDiagnosticsEnabled(), "explicit local opt-in registers");
        if (scope.Enabled()) {
            log = scope.LogPath();
            black::RecordCrashPhase(black::CrashPhase::RendererInitBegin);
            black::RecordCrashPhase(black::CrashPhase::D3D12Adapter, 0x8086, 42);
            for (int i = 0; i < 256; ++i) black::RecordCrashPhase(black::CrashPhase::D3D12QueueWaitComplete);
        }
    }
    check(!black::CrashDiagnosticsEnabled(), "normal teardown unregisters");
    if (!log.empty()) {
        auto dump = log; dump.replace_extension(".dmp");
        auto partial = log; partial.replace_extension(".dmp.partial");
        check(log.parent_path() == cwd, "log confined to explicit directory");
        check(std::filesystem::is_regular_file(log), "breadcrumb log exists");
        check(std::filesystem::file_size(log) < 128 * 128, "breadcrumb byte cap");
        std::ifstream input(log, std::ios::binary);
        const std::string contents((std::istreambuf_iterator<char>(input)), {});
        input.close();
        check(contents.find("phase=1 ") != std::string::npos, "start breadcrumb");
        check(contents.find("a=32902 b=42") != std::string::npos, "numeric adapter breadcrumb");
        check(!std::filesystem::exists(dump) && !std::filesystem::exists(partial),
              "no dump on normal exit");
        // Remove only this process's test-created log. No dump or crash invoked.
        std::filesystem::remove(log);
    }
    // A genuinely deep, private fixture. No crash, dump or recursive deletion.
    const std::wstring fixture=(cwd/(L"black-crash-test-"+std::to_wstring(GetCurrentProcessId())+
        L"-"+std::to_wstring(GetTickCount64()))).wstring();
    std::wstring deep=fixture;
    std::vector<std::wstring> created;
    for (unsigned i=0;i<6;++i) {
        if(i)deep+=L"\\"+std::wstring(72,L'x')+std::to_wstring(i);
        const std::wstring extended=L"\\\\?\\"+deep;
        if(!CreateDirectoryW(extended.c_str(),nullptr))break;
        created.push_back(extended);
    }
    check(created.size()==6 && deep.size()>260,"deep fixture exceeds MAX_PATH");
    if(created.size()==6){
        SetEnvironmentVariableW(L"BLACK_ENGINE_CRASH_DIR",deep.c_str());
        std::filesystem::path longLog;
        {
            black::CrashDiagnosticsScope scope;
            check(scope.Enabled(),"deep fixed local directory accepted");
            if(scope.Enabled()){
                longLog=scope.LogPath();
                black::RecordCrashPhase(black::CrashPhase::RendererInitBegin);
            }
        }
        check(!black::CrashDiagnosticsEnabled(),"deep log normal teardown");
        if(!longLog.empty()){
            check(longLog.parent_path().wstring()==created.back(),"deep log confined to exact directory");
            check(std::filesystem::is_regular_file(longLog),"deep breadcrumb exists");
            auto dump=longLog;dump.replace_extension(".dmp");
            auto partial=longLog;partial.replace_extension(".dmp.partial");
            check(!std::filesystem::exists(dump)&&!std::filesystem::exists(partial),"no dump on exit");
            check(DeleteFileW(longLog.c_str())!=FALSE,"remove own long test log");
        }
        for(const auto& bad:{deep+L"\\..",deep+L"\\.",deep+L"\\",deep+L"\\missing",L"\\\\?\\"+deep,deep+L":stream"}){
            SetEnvironmentVariableW(L"BLACK_ENGINE_CRASH_DIR",bad.c_str());
            black::CrashDiagnosticsScope scope;
            check(!scope.Enabled(),"noncanonical, missing or stream destination refused");
        }
        const auto link=fixture+L"\\link";
        if(CreateSymbolicLinkW(link.c_str(),cwd.c_str(),
                SYMBOLIC_LINK_FLAG_DIRECTORY|SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE)){
            SetEnvironmentVariableW(L"BLACK_ENGINE_CRASH_DIR",link.c_str());
            {black::CrashDiagnosticsScope scope;check(!scope.Enabled(),"reparse destination refused");}
            check(RemoveDirectoryW(link.c_str())!=FALSE,"remove own test link");
            std::cout<<"Reparse destination refusal checked\n";
        }else std::cout<<"Reparse fixture unavailable; not qualified by this run\n";
        std::cout<<"Long-path fixture length="<<deep.size()<<" (normal exit, no dump)\n";
    }
    for(auto it=created.rbegin();it!=created.rend();++it)
        check(RemoveDirectoryW(it->c_str())!=FALSE,"remove only own empty test directory");
    SetEnvironmentVariableW(L"BLACK_ENGINE_CRASH_DIR", nullptr);
    return failures ? 1 : 0;
}
