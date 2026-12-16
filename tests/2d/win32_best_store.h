#pragma once
#include <windows.h>
#include "best_run.h"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace black::two_d::sample {
namespace fs=std::filesystem;

struct LocalFileHandle {
    HANDLE value;
    ~LocalFileHandle(){ if(value!=INVALID_HANDLE_VALUE) CloseHandle(value); }
    LocalFileHandle(const LocalFileHandle&)=delete;
    LocalFileHandle& operator=(const LocalFileHandle&)=delete;
    explicit LocalFileHandle(HANDLE h):value(h){}
};
inline fs::path best_profile_directory() {
    const auto needed=GetEnvironmentVariableW(L"LOCALAPPDATA",nullptr,0);
    if (!needed||needed>32768) throw std::runtime_error("local profile unavailable");
    std::wstring buffer(needed,L'\0');
    const auto copied=GetEnvironmentVariableW(L"LOCALAPPDATA",buffer.data(),needed);
    if (!copied||copied>=needed) throw std::runtime_error("local profile unavailable");
    buffer.resize(copied);
    const fs::path base(buffer);
    if (!base.is_absolute()) throw std::runtime_error("invalid local profile");
    return base/L"BlackEngine"/L"GhostTrial";
}
inline std::optional<InputTrace2D> load_local_best(const fs::path& directory,
                                                   Course2D course=Course2D::classic) {
    const auto path=directory/course_spec_2d(course).record_file;
    if (!fs::exists(path)) return std::nullopt;
    constexpr auto max_bytes=8u*InputTrace2D::max_ticks+7u;
    if (fs::file_size(path)>max_bytes) throw std::invalid_argument("oversized personal best");
    std::ifstream in(path,std::ios::binary);
    if (!in) throw std::runtime_error("cannot open personal best");
    return read_best_run(in,course);
}
// Keep the previous file until a flushed, verified replacement is ready.
// The fixed lock serializes the read/compare/replace across app windows.
inline bool save_local_best(const fs::path& directory,const InputTrace2D& trace,
                            Course2D course=Course2D::classic) {
    validate_best_run(trace,course);
    const auto& spec=course_spec_2d(course);
    fs::create_directories(directory);
    const auto lock_path=directory/spec.lock_file;
    const LocalFileHandle lock(CreateFileW(lock_path.c_str(),GENERIC_WRITE,0,nullptr,
                                          OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr));
    if (lock.value==INVALID_HANDLE_VALUE) throw std::runtime_error("personal best is busy");
    try {
        const auto old=load_local_best(directory,course);
        if (old&&old->ticks()<=trace.ticks()) return false;
    } catch (const std::invalid_argument&) {
        // Repair a malformed record only when replacing it with a verified win.
    }
    std::ostringstream stream;
    encode_trace_2d(stream,trace);
    const auto contents=stream.str();
    wchar_t temporary[MAX_PATH]{};
    if (!GetTempFileNameW(directory.c_str(),L"bgt",0,temporary))
        throw std::runtime_error("cannot create temporary personal best");
    struct Cleanup {
        const wchar_t* path;
        ~Cleanup(){ DeleteFileW(path); }
    } cleanup{temporary};
    {
        const LocalFileHandle f(CreateFileW(temporary,GENERIC_WRITE,0,nullptr,TRUNCATE_EXISTING,
                                            FILE_ATTRIBUTE_NORMAL,nullptr));
        DWORD written=0;
        const auto expected=static_cast<DWORD>(contents.size());
        if (f.value==INVALID_HANDLE_VALUE||
            !WriteFile(f.value,contents.data(),expected,&written,nullptr)||
            written!=expected||!FlushFileBuffers(f.value))
            throw std::runtime_error("cannot write personal best");
    }
    const auto destination=directory/spec.record_file;
    if (!MoveFileExW(temporary,destination.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error("cannot replace personal best");
    return true;
}
} // namespace black::two_d::sample
