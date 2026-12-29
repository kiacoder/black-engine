#pragma once
#include "scene_editor_project_manifest.h"
#include <windows.h>
#include <shobjidl.h>
#include <wrl/client.h>
#include <filesystem>

namespace black::app::document {
inline bool IsProjectPath(const std::filesystem::path& path){
    return CompareStringOrdinal(path.extension().c_str(),-1,L".beproject",-1,TRUE)==CSTR_EQUAL;
}
inline bool IsDocumentPath(const std::filesystem::path& path){
    return IsProjectPath(path)||CompareStringOrdinal(path.extension().c_str(),-1,L".bescene",-1,TRUE)==CSTR_EQUAL;
}
inline std::size_t FileLimit(const std::filesystem::path& path){return IsProjectPath(path)?portable::kMaxProjectFileBytes:kMaxDocumentBytes;}
class FileHandle {
    HANDLE value_=INVALID_HANDLE_VALUE;
public:
    explicit FileHandle(HANDLE value):value_(value){}
    ~FileHandle(){Close();}
    FileHandle(const FileHandle&)=delete;
    FileHandle& operator=(const FileHandle&)=delete;
    explicit operator bool()const{return value_!=INVALID_HANDLE_VALUE;}
    HANDLE Get()const{return value_;}
    bool Close(){if(!*this)return true;const auto value=value_;value_=INVALID_HANDLE_VALUE;return CloseHandle(value)!=0;}
};
inline std::optional<std::string> ReadHandleBytes(const FileHandle& file,std::size_t limit=kMaxDocumentBytes);
// Both save modes publish only a completely written and flushed sibling file.
inline bool WriteDocumentFile(const std::filesystem::path& path,std::string_view bytes,bool replace,std::string_view expected={}){
    if(!IsDocumentPath(path)||bytes.empty()||bytes.size()>FileLimit(path))return false;
    GUID id{};wchar_t suffix[40]{};
    if(FAILED(CoCreateGuid(&id))||!StringFromGUID2(id,suffix,40))return false;
    auto temporary=path;temporary+=L".tmp-";temporary+=suffix;
    FileHandle file(CreateFileW(temporary.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
    if(!file)return false;
    struct Cleanup {const std::filesystem::path& path;bool moved=false;~Cleanup(){if(!moved)DeleteFileW(path.c_str());}} cleanup{temporary};
    DWORD written=0;
    const bool success=WriteFile(file.Get(),bytes.data(),static_cast<DWORD>(bytes.size()),&written,nullptr)&&
        written==bytes.size()&&FlushFileBuffers(file.Get());
    const bool closed=file.Close();
    if(!success||!closed)return false;
    if(replace){
        auto backup=path;backup+=L".recovery-";backup+=suffix;
        // ReplaceFile preserves the previous file's attributes and ACLs.
        // On its unusual partial-failure outcomes, the backup preserves the
        // old valid document. Never overwrite another file during recovery.
        if(GetFileAttributesW(backup.c_str())!=INVALID_FILE_ATTRIBUTES||GetLastError()!=ERROR_FILE_NOT_FOUND)return false;
        if(!ReplaceFileW(path.c_str(),temporary.c_str(),backup.c_str(),0,nullptr,nullptr)){
            if(GetFileAttributesW(backup.c_str())!=INVALID_FILE_ATTRIBUTES&&
               GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES&&GetLastError()==ERROR_FILE_NOT_FOUND)
                MoveFileExW(backup.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH);
            return false; // Any surviving uniquely named recovery file is retained.
        }
        cleanup.moved=true;
        // A separate process could rename a path despite the held read handle.
        // Never delete the displaced file unless it is the expected snapshot.
        FileHandle displaced(CreateFileW(backup.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,
            nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
        const auto old=ReadHandleBytes(displaced,FileLimit(path));
        if(!old||*old!=expected)return false; // Preserve both document versions.
        displaced.Close();DeleteFileW(backup.c_str()); // Best effort; recovery may remain.
    }else if(!MoveFileExW(temporary.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH))return false;
    cleanup.moved=true;return true;
}
// Save As never replaces an existing destination, including a late arrival.
inline bool SaveNewFile(const std::filesystem::path& path,std::string_view bytes){
    return WriteDocumentFile(path,bytes,false);
}
inline std::optional<std::string> ReadHandleBytes(const FileHandle& file,std::size_t limit){
    LARGE_INTEGER size{};
    if(!file||GetFileType(file.Get())!=FILE_TYPE_DISK||!GetFileSizeEx(file.Get(),&size)||size.QuadPart<=0||
       size.QuadPart>static_cast<LONGLONG>(limit))return {};
    std::string bytes(static_cast<std::size_t>(size.QuadPart),'\0');DWORD read=0;
    if(!ReadFile(file.Get(),bytes.data(),static_cast<DWORD>(bytes.size()),&read,nullptr)||read!=bytes.size())return {};
    return bytes;
}
// A direct reader owns a single stable file handle, excludes other ordinary
// writers/renames, and validates every requested chunk. It never loads the
// complete compressed project just to inspect its index or read a range.
class ProjectChunkDiskReader {
    FileHandle file_{INVALID_HANDLE_VALUE};
    std::shared_ptr<const std::string> memory_;
    std::optional<project::Directory> projectDirectory_;
    std::uint64_t fileBytes_=0,bytesRead_=0,archiveOffset_=0,archiveBytes_=0;
    std::wstring archiveName_;
    std::optional<portable::ChunkIndex> index_;
    std::vector<std::uint64_t> sharedChunkOffsets_;
    const project::Range* semanticScene_=nullptr;
    std::uint64_t logicalBytes_=0;
    bool v4_=false,v5_=false;
    std::optional<portable::SemanticDirectory> semantic_;
    std::optional<std::string> ReadAt(std::uint64_t offset,std::size_t length){
        if(offset>fileBytes_||length>fileBytes_-offset||length>portable::kChunkBytes)return {};
        if(memory_){try{auto out=memory_->substr(static_cast<std::size_t>(offset),length);bytesRead_+=length;return out;}catch(const std::bad_alloc&){return {};}}
        if(!file_)return {};
        LARGE_INTEGER position{};position.QuadPart=static_cast<LONGLONG>(offset);
        if(!SetFilePointerEx(file_.Get(),position,nullptr,FILE_BEGIN))return {};
        try{
            std::string data(length,'\0');DWORD read=0;
            if(length&&(!ReadFile(file_.Get(),data.data(),static_cast<DWORD>(length),&read,nullptr)||read!=length))return {};
            bytesRead_+=read;return data;
        }catch(const std::bad_alloc&){return {};}
    }
    void Init(std::uint32_t sceneId){
        constexpr auto prefix=portable::kMagic.size()+16;
        auto header=ReadAt(0,prefix);if(!header)return;
        archiveBytes_=fileBytes_;
        if(project::IsProject(*header)){
            std::uint32_t headerBytes=0;std::memcpy(&headerBytes,header->data()+project::kMagic.size(),4);
            const auto maxHeader=header->starts_with(project::kMagicV8)?project::kMaxSemanticHeader:project::kMaxHeader;
            if(headerBytes>maxHeader||headerBytes>fileBytes_)return;
            std::string directory;directory.reserve(headerBytes);
            for(std::size_t done=0;done<headerBytes;){
                const auto n=(std::min)(std::size_t(portable::kChunkBytes),std::size_t(headerBytes)-done);
                auto page=ReadAt(done,n);if(!page)return;directory.append(*page);done+=n;
            }
            projectDirectory_=project::Inspect(directory,fileBytes_);if(!projectDirectory_)return;
            const auto* scene=projectDirectory_->Find(sceneId?sceneId:projectDirectory_->startup);if(!scene||scene->length<prefix)return;
            archiveOffset_=scene->offset;archiveBytes_=scene->length;archiveName_=scene->name;
            if(projectDirectory_->semanticStorage){semanticScene_=scene;logicalBytes_=scene->length;v4_=v5_=true;return;}
            if(projectDirectory_->packed){
                index_=portable::InspectChunkDirectory(scene->innerHeader,archiveBytes_);
                if(!index_||index_->entries.size()!=scene->refs.size()){index_.reset();return;}
                sharedChunkOffsets_.reserve(scene->refs.size());
                for(const auto ref:scene->refs)sharedChunkOffsets_.push_back(projectDirectory_->blobs[ref-1].offset);
                logicalBytes_=index_->decodedBytes;v4_=v5_=true;return;
            }
            header=ReadAt(archiveOffset_,prefix);
            if(!header||!header->starts_with(portable::kMagicV5))return;
        }else if(sceneId)return;
        if(!header||!portable::IsChunkProject(*header))return;
        std::uint32_t count=0;std::memcpy(&count,header->data()+portable::kMagic.size()+12,sizeof(count));
        if(!count||count>portable::kMaxChunks)return;
        const auto directoryBytes=prefix+8+std::size_t(count)*portable::kChunkEntryBytes;
        if(directoryBytes>archiveBytes_)return;
        const auto directory=ReadAt(archiveOffset_,directoryBytes);
        if(directory)index_=portable::InspectChunkDirectory(*directory,archiveBytes_);
        v5_=index_&&header->starts_with(portable::kMagicV5);
        v4_=v5_||(index_&&header->starts_with(portable::kMagicV4));if(index_)logicalBytes_=index_->decodedBytes;
    }
public:
    explicit ProjectChunkDiskReader(const std::filesystem::path& path,std::uint32_t sceneId=0):
        file_(IsProjectPath(path)?CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr):INVALID_HANDLE_VALUE){
        LARGE_INTEGER size{};
        if(!file_||GetFileType(file_.Get())!=FILE_TYPE_DISK||!GetFileSizeEx(file_.Get(),&size)||size.QuadPart<=0||
           size.QuadPart>static_cast<LONGLONG>(portable::kMaxProjectFileBytes))return;
        fileBytes_=static_cast<std::uint64_t>(size.QuadPart);Init(sceneId);
    }
    explicit ProjectChunkDiskReader(std::shared_ptr<const std::string> bytes,std::wstring name={},std::uint32_t sceneId=0):memory_(std::move(bytes)){
        if(!memory_||memory_->empty()||memory_->size()>portable::kMaxProjectFileBytes)return;
        fileBytes_=memory_->size();Init(sceneId);if(!name.empty())archiveName_=std::move(name);
    }
    const project::Directory* ProjectDirectory()const noexcept{return projectDirectory_?&*projectDirectory_:nullptr;}
    const portable::ChunkIndex* Index()const{return index_?&*index_:nullptr;}
    std::uint64_t BytesRead()const{return bytesRead_;}
    std::uint64_t FileBytes()const{return fileBytes_;}
    std::wstring_view ArchiveName()const noexcept{return archiveName_;}
    std::optional<std::string> ReadChunk(std::size_t i){
        if(semanticScene_){if(i>=(logicalBytes_+portable::kChunkBytes-1)/portable::kChunkBytes)return {};
            const auto start=std::uint64_t(i)*portable::kChunkBytes;return ReadRange(start,static_cast<std::size_t>((std::min)(logicalBytes_-start,std::uint64_t(portable::kChunkBytes))));}
        if(!index_||i>=index_->entries.size())return {};
        const auto& e=index_->entries[i];
        const auto offset=sharedChunkOffsets_.empty()?archiveOffset_+index_->payloadOffset+e.offset:sharedChunkOffsets_[i];
        const auto stored=ReadAt(offset,e.storedBytes);
        return stored?portable::DecodeStoredChunk(*stored,e):std::nullopt;
    }
    std::optional<std::string> ReadRange(std::uint64_t offset,std::size_t length){
        if(semanticScene_)return project::ReadSemanticRange(*projectDirectory_,*semanticScene_,offset,length,[this](const portable::ChunkEntry& e){
            auto bytes=ReadAt(e.offset,e.storedBytes);return bytes?portable::DecodeStoredChunk(*bytes,e):std::nullopt;});
        if(!index_)return {};
        return portable::ReadChunkRange(*index_,offset,length,[this](std::size_t i){return ReadChunk(i);});
    }
    const portable::SemanticDirectory* SemanticDirectory(){
        if(!v4_||!logicalBytes_)return nullptr;
        if(!semantic_){
            auto first=semanticScene_?ReadRange(0,portable::kSemanticHeaderBytes):ReadChunk(0);if(!first||first->size()<portable::kSemanticHeaderBytes||first->starts_with("BESN")!=v5_)return nullptr;
            std::uint32_t prefixBytes=0;std::memcpy(&prefixBytes,first->data()+4,4);
            if(prefixBytes>(v5_?portable::kMaxNamedSemanticBytes:portable::kMaxSemanticBytes)||prefixBytes>logicalBytes_)return nullptr;
            while(first->size()<prefixBytes){
                auto next=semanticScene_?ReadRange(first->size(),(std::min)(std::size_t(portable::kChunkBytes),prefixBytes-first->size())):
                    ReadChunk(first->size()/portable::kChunkBytes);
                if(!next)return nullptr;first->append(*next);
            }
            semantic_=portable::InspectSemanticDirectory(*first,logicalBytes_);
        }
        return semantic_?&*semantic_:nullptr;
    }
private:
    std::optional<std::string> ReadAssetSpan(const portable::SemanticDirectory& directory,portable::AssetSpan span){
        try{
            if(!v4_||!logicalBytes_||!span.length||directory.prefixBytes>logicalBytes_)return {};
            const std::uint64_t start=std::uint64_t(directory.prefixBytes)+span.offset;
            if(start>logicalBytes_||span.length>logicalBytes_-start)return {};
            std::string result;result.reserve(span.length);
            for(std::uint64_t pos=start,end=start+span.length;pos<end;){
                const auto n=static_cast<std::size_t>((std::min)(end-pos,std::uint64_t(portable::kChunkBytes)-pos%portable::kChunkBytes));
                auto piece=ReadRange(pos,n);if(!piece)return {};result.append(*piece);pos+=n;
            }
            return result;
        }catch(const std::bad_alloc&){return {};}
    }
public:
    std::optional<MeshData> ReadMeshSource(std::uint32_t id){
        try{
            const auto* directory=SemanticDirectory();if(!directory||!id||id>directory->index.meshes.size())return {};
            const auto& record=directory->index.meshes[id-1];
            const auto bytes=ReadAssetSpan(*directory,record.data);if(!bytes)return {};
            portable::Reader r(*bytes);std::uint32_t material=0;r.Scalar(material);MeshData mesh;
            portable::MeshFields(r,mesh);
            if(!r.ok||r.Remaining()||(material==UINT32_MAX?0:std::uint64_t(material)+1)!=record.materialId||!Scene::ValidateMeshData(mesh))return {};
            return mesh; // caller can resolve the separate material dependency
        }catch(const std::bad_alloc&){return {};}
    }
    std::optional<horizon::MaterialAssetV1> ReadMaterial(std::uint32_t id){
        try{
            const auto* directory=SemanticDirectory();if(!directory||!id||id>directory->index.materials.size())return {};
            const auto bytes=ReadAssetSpan(*directory,directory->index.materials[id-1].data);if(!bytes)return {};
            portable::Reader r(*bytes);horizon::MaterialAssetV1 material;portable::MaterialFields(r,material);
            if(!r.ok||r.Remaining()||!horizon::ValidateMaterialAssetV1(material))return {};
            return material;
        }catch(const std::bad_alloc&){return {};}
    }
    std::optional<horizon::MaterialImageRgba8V1> ReadTexture(std::uint32_t materialId,std::size_t slot){
        try{
            const auto* directory=SemanticDirectory();if(!directory||!materialId||materialId>directory->index.materials.size()||slot>=4)return {};
            const auto bytes=ReadAssetSpan(*directory,directory->index.materials[materialId-1].textures[slot]);if(!bytes)return {};
            portable::Reader r(*bytes);horizon::MaterialImageRgba8V1 image;portable::ImageFields(r,image);
            if(!r.ok||r.Remaining())return {};return image;
        }catch(const std::bad_alloc&){return {};}
    }
};
inline std::optional<std::string> ReadFileBytes(const std::filesystem::path& path){
    if(!IsDocumentPath(path))return {};
    FileHandle file(CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                                FILE_ATTRIBUTE_NORMAL,nullptr));
    return ReadHandleBytes(file,FileLimit(path));
}
// Explicit Save is limited to the exact document last opened/saved. Compare
// bytes while holding a read handle that excludes ordinary concurrent writes;
// permit deletion sharing only for the atomic same-directory rename.
inline bool SaveExistingFile(const std::filesystem::path& path,std::string_view expected,std::string_view bytes){
    if(!IsDocumentPath(path)||!path.is_absolute()||expected.empty())return false;
    FileHandle previous(CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,
        OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
    BY_HANDLE_FILE_INFORMATION info{};
    if(!previous||!GetFileInformationByHandle(previous.Get(),&info)||
        (info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)))return false;
    const auto existing=ReadHandleBytes(previous,FileLimit(path));
    if(!existing||*existing!=expected)return false;
    return WriteDocumentFile(path,bytes,true,expected);
}
inline std::optional<std::filesystem::path> ChooseFile(HWND owner,bool save,bool portableProject=false){
    Microsoft::WRL::ComPtr<IFileDialog> dialog;
    const CLSID cls=save?CLSID_FileSaveDialog:CLSID_FileOpenDialog;
    if(FAILED(CoCreateInstance(cls,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(dialog.GetAddressOf()))))return {};
    const COMDLG_FILTERSPEC types[]={{L"Black Engine editor scene / portable project",L"*.bescene;*.beproject"},{L"Portable project (embedded assets)",L"*.beproject"},{L"Reference scene",L"*.bescene"}};
    DWORD options=0;
    if(FAILED(dialog->GetOptions(&options))||
       FAILED(dialog->SetOptions(options|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|(save?FOS_NOREADONLYRETURN:FOS_FILEMUSTEXIST)))||
       FAILED(dialog->SetFileTypes(3,types))||FAILED(dialog->SetFileTypeIndex(portableProject?2:save?3:1))||FAILED(dialog->SetDefaultExtension(portableProject?L"beproject":L"bescene")))return {};
    dialog->SetTitle(save?L"Save editable scene as a new document":L"Open editable scene");
    if(save)dialog->SetFileName(portableProject?L"Black Engine Portable Project.beproject":L"Black Engine Edited Scene.bescene");
    if(FAILED(dialog->Show(owner)))return {};
    Microsoft::WRL::ComPtr<IShellItem> item;
    if(FAILED(dialog->GetResult(item.GetAddressOf())))return {};
    PWSTR raw=nullptr;if(FAILED(item->GetDisplayName(SIGDN_FILESYSPATH,&raw)))return {};
    struct FreeName{PWSTR value;~FreeName(){CoTaskMemFree(value);}} release{raw};
    return std::filesystem::path(raw);
}
} // namespace black::app::document
