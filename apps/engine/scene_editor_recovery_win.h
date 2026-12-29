#pragma once
#include "scene_editor_document_win.h"
#include "scene_editor_recovery.h"

namespace black::app::document::recovery {
inline constexpr std::size_t kMaxSnapshots=8;
inline constexpr std::uint64_t kMaxStoredBytes=2ull*1024u*1024u*1024u;
inline constexpr std::wstring_view kPrefix=L"BE-Recovery-";
inline bool RegularDirectory(const std::filesystem::path& path){
    const auto flags=GetFileAttributesW(path.c_str());
    return flags!=INVALID_FILE_ATTRIBUTES&&(flags&FILE_ATTRIBUTE_DIRECTORY)&&!(flags&FILE_ATTRIBUTE_REPARSE_POINT);
}
inline std::filesystem::path DefaultDirectory(){
    wchar_t local[32768]{};const auto n=GetEnvironmentVariableW(L"LOCALAPPDATA",local,32768);
    if(!n||n>=32768)return {};
    return std::filesystem::path(local)/L"Black Engine"/L"Recovery";
}
inline bool EnsureDirectory(const std::filesystem::path& folder){
    if(folder.empty()||!folder.is_absolute()||!RegularDirectory(folder.parent_path()))return false;
    if(RegularDirectory(folder))return true;
    return CreateDirectoryW(folder.c_str(),nullptr)&&RegularDirectory(folder);
}
inline bool ManagedName(const std::filesystem::path& path){
    const auto name=path.filename().wstring();return IsProjectPath(path)&&name.starts_with(kPrefix);
}
struct Snapshot {
    std::filesystem::path path;
    std::uint64_t bytes=0;
    FILETIME modified{};
};
inline std::optional<std::vector<Snapshot>> List(const std::filesystem::path& folder){
    try{
        std::vector<Snapshot> out;
        if(!RegularDirectory(folder)||!RegularDirectory(folder.parent_path()))return out;
        WIN32_FIND_DATAW data{};
        const HANDLE search=FindFirstFileW((folder/L"BE-Recovery-*.beproject").c_str(),&data);
        if(search==INVALID_HANDLE_VALUE)return GetLastError()==ERROR_FILE_NOT_FOUND?std::optional{out}:std::nullopt;
        struct Guard{HANDLE h;~Guard(){FindClose(h);}} guard{search};
        do{
            if(data.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))continue;
            auto p=folder/data.cFileName;if(!ManagedName(p))continue;
            const auto bytes=(std::uint64_t(data.nFileSizeHigh)<<32)|data.nFileSizeLow;
            if(out.size()>=128)return {};
            out.push_back({std::move(p),bytes,data.ftLastWriteTime});
        }while(FindNextFileW(search,&data));
        if(GetLastError()!=ERROR_NO_MORE_FILES)return {};
        std::sort(out.begin(),out.end(),[](const auto& a,const auto& b){return CompareFileTime(&a.modified,&b.modified)>0;});
        return out;
    }catch(const std::bad_alloc&){return {};}
}
inline bool ManagedFile(const std::filesystem::path& folder,const std::filesystem::path& file){
    return RegularDirectory(folder)&&RegularDirectory(folder.parent_path())&&file.parent_path()==folder&&ManagedName(file);
}
inline std::optional<std::string> ReadManaged(const std::filesystem::path& folder,const std::filesystem::path& file){
    if(!ManagedFile(folder,file))return {};
    FileHandle handle(CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
    BY_HANDLE_FILE_INFORMATION info{};if(!handle||!GetFileInformationByHandle(handle.Get(),&info)||(info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)))return {};
    return ReadHandleBytes(handle,portable::kMaxProjectFileBytes);
}
inline bool DeleteExpected(const std::filesystem::path& folder,const std::filesystem::path& file,std::string_view expected={}){
    if(!ManagedFile(folder,file))return false;
    FileHandle handle(CreateFileW(file.c_str(),GENERIC_READ|DELETE,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                    FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
    BY_HANDLE_FILE_INFORMATION info{};
    if(!handle||!GetFileInformationByHandle(handle.Get(),&info)||
       (info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)))return false;
    if(!expected.empty()){
        const auto actual=ReadHandleBytes(handle,portable::kMaxProjectFileBytes);
        if(!actual||*actual!=expected)return false;
    }
    FILE_DISPOSITION_INFO disposition{TRUE};
    return SetFileInformationByHandle(handle.Get(),FileDispositionInfo,&disposition,sizeof(disposition))!=0;
}
class Slot {
    std::filesystem::path path_;
    std::shared_ptr<const std::string> expected_;
public:
    const auto& Path()const noexcept{return path_;}
    std::string_view Previous()const noexcept{return expected_?std::string_view(*expected_):std::string_view{};}
    // Existing snapshots from other sessions remain untouched. Quota refusal
    // is preferable to automatically deleting the user's only recovery copy.
    bool Save(const std::filesystem::path& folder,std::string bytes,std::wstring_view title){
        try{
            if(bytes.empty()||bytes.size()>portable::kMaxProjectFileBytes||!EnsureDirectory(folder))return false;
            if(expected_&&bytes==*expected_&&!path_.empty()){
                const auto actual=ReadFileBytes(path_);return actual&&*actual==*expected_;
            }
            const auto list=List(folder);if(!list)return false;
            std::uint64_t total=0;std::size_t count=0;
            for(const auto& record:*list)if(record.path!=path_){++count;if(record.bytes>kMaxStoredBytes-total)return false;total+=record.bytes;}
            if(count>=kMaxSnapshots||bytes.size()>kMaxStoredBytes-total)return false;
            ULARGE_INTEGER available{};if(!GetDiskFreeSpaceExW(folder.c_str(),&available,nullptr,nullptr)||available.QuadPart<bytes.size()+32ull*1024u*1024u)return false;
            // Allocate an immutable shared baseline before touching disk; copying a Slot is cheap.
            auto published=std::make_shared<const std::string>(std::move(bytes));
            if(path_.empty()){
                GUID guid{};wchar_t id[40]{};if(FAILED(CoCreateGuid(&guid))||!StringFromGUID2(guid,id,40))return false;
                std::wstring label;for(wchar_t c:title.substr(0,40))label+=((c>=L'a'&&c<=L'z')||(c>=L'A'&&c<=L'Z')||(c>=L'0'&&c<=L'9'))?c:L'_';
                if(label.empty())label=L"Untitled";
                auto path=folder/(std::wstring(kPrefix)+label+L"-"+id+L".beproject");
                if(!SaveNewFile(path,*published))return false;
                path_.swap(path);
            }else if(!ManagedFile(folder,path_)||!expected_||!SaveExistingFile(path_,*expected_,*published))return false;
            expected_.swap(published);return true;
        }catch(const std::bad_alloc&){return false;}
    }
    // A successful explicit save supersedes this session's recovery only.
    // A changed/locked snapshot is deliberately left for inspection.
    void Superseded(const std::filesystem::path& folder){
        if(!path_.empty()&&expected_&&!expected_->empty())try{(void)DeleteExpected(folder,path_,*expected_);}catch(const std::bad_alloc&){}
        Forget();
    }
    void Forget()noexcept{path_.clear();expected_.reset();}
};
} // namespace black::app::document::recovery
