#include "bsx_asset.h"
#include "geometry_validation.h"
#include "black_mesh_asset.h"

#if !defined(BLACK_PLATFORM_WASM) && defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif !defined(BLACK_PLATFORM_WASM)
#include <cerrno>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <filesystem>
#include <string_view>
#include <type_traits>
#include <stdexcept>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <limits>
#include <utility>
#include <vector>

namespace black {
namespace {

constexpr std::uint64_t AlignUp(std::uint64_t value, std::uint64_t alignment) noexcept {
    return (value + alignment - 1u) & ~(alignment - 1u);
}

bool RangeWithin(std::uint64_t offset, std::uint64_t bytes,
                 std::uint64_t total) noexcept {
    return offset <= total && bytes <= total - offset;
}

bool ExactSectionBytes(std::uint32_t count, std::uint32_t stride,
                       std::uint64_t sizeBytes) noexcept {
    return count != 0u && stride != 0u &&
        static_cast<std::uint64_t>(count) * stride == sizeBytes;
}

// Generic BSX v3 may carry Black-Mesh only with its explicitly versioned
// extended CPU atlas envelope. Page schema v1 remains incompatible with v3.
bool ExtendedBlackMeshHeader(const void* data,std::uint32_t count,
                             std::uint32_t stride,mesh::BsxBlackMeshHeader& header) noexcept {
    if(!data || count!=1u || stride!=sizeof(header)) return false;
    std::memcpy(&header,data,sizeof(header));
    return std::memcmp(header.magic,"BLKMESH1",8)==0 &&
           header.version==mesh::kBlackMeshExtendedAssetPayloadVersion &&
           header.geometryVertexCount!=0u &&
           (header.flags&~mesh::kBlackMeshSkinningFlags)==0u &&
           header.flags!=mesh::kBlackMeshSkinningFlags;
}

bool ExtendedBlackMeshPageHeader(const void* data,std::uint32_t count,
                                 std::uint32_t stride,std::uint32_t expectedFlags) noexcept {
    if(!data || count!=1u || stride!=48u || std::memcmp(data,"BLKPAGE1",8)!=0) return false;
    std::uint32_t fields[2]{};
    std::memcpy(fields,static_cast<const std::uint8_t*>(data)+8u,sizeof(fields));
    return fields[0]==mesh::kBlackMeshExtendedPageLayoutVersion && fields[1]==expectedFlags;
}

static_assert(std::endian::native==std::endian::little,
              "BSX on-disk scalar layout requires little-endian host");

#if !defined(BLACK_PLATFORM_WASM)
// std::filesystem::path(wstring) on POSIX may depend on the ambient locale.
// Convert validated Unicode to UTF-8 explicitly for paths supplied by callers.
std::filesystem::path AssetPath(const std::wstring& path) {
    if(path.empty()||path.find(wchar_t{})!=std::wstring::npos)
        throw std::invalid_argument("invalid BSX path");
#if defined(_WIN32)
    return std::filesystem::path(path);
#else
    std::u8string utf8;
    for(wchar_t v:path) {
        const auto cp=static_cast<std::uint32_t>(v);
        if(cp>0x10ffffu||(cp>=0xd800u&&cp<=0xdfffu))
            throw std::invalid_argument("invalid BSX path Unicode");
        auto byte=[&](std::uint32_t x){utf8.push_back(static_cast<char8_t>(x));};
        if(cp<=0x7fu)byte(cp);
        else if(cp<=0x7ffu){byte(0xc0u|(cp>>6));byte(0x80u|(cp&63u));}
        else if(cp<=0xffffu){byte(0xe0u|(cp>>12));byte(0x80u|((cp>>6)&63u));byte(0x80u|(cp&63u));}
        else{byte(0xf0u|(cp>>18));byte(0x80u|((cp>>12)&63u));byte(0x80u|((cp>>6)&63u));byte(0x80u|(cp&63u));}
    }
    return std::filesystem::path(utf8);
#endif
}

bool ValidMeshForSerialization(const MeshData& mesh) noexcept {
    if(mesh.vertices.size()>UINT32_MAX||mesh.indices.size()>UINT32_MAX||
       !ValidateMeshAttributeStreams(mesh))return false;
    for(const auto& v:mesh.vertices) {
        for(float x:v.position)if(!std::isfinite(x))return false;
        for(float x:v.color)if(!std::isfinite(x))return false;
    }
    const geometry::MeshInput input{mesh.vertices.size(),sizeof(MeshVertex),
        mesh.indices.empty()?nullptr:mesh.indices.data(),mesh.indices.size(),
        UINT32_MAX,UINT32_MAX,!mesh.vertices.empty()};
    return static_cast<bool>(geometry::ValidateMesh(input));
}

// Never CREATE_ALWAYS an existing asset. A private sibling is exclusively
// created, written, flushed and closed before the atomic namespace commit.
class AtomicFile {
public:
    explicit AtomicFile(const std::filesystem::path& target):target_(target){}
    ~AtomicFile() {
        CloseHandleOnly();
        if(!temporary_.empty()) {
#if defined(_WIN32)
            ::DeleteFileW(temporary_.c_str());
#else
            ::unlink(temporary_.c_str());
#endif
        }
    }
    AtomicFile(const AtomicFile&)=delete;
    AtomicFile& operator=(const AtomicFile&)=delete;
    bool Create() {
#if defined(_WIN32)
        static std::atomic<std::uint64_t> sequence{0};
        for(unsigned tries=0;tries<32u;++tries) {
            auto path=target_;
            path+=L".bsx-tmp-"+std::to_wstring(GetCurrentProcessId())+L"-"+
                std::to_wstring(sequence.fetch_add(1,std::memory_order_relaxed));
            const HANDLE candidate=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,
                CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(candidate!=INVALID_HANDLE_VALUE){temporary_=std::move(path);handle_=candidate;return true;}
            const auto code=GetLastError();
            if(code!=ERROR_FILE_EXISTS&&code!=ERROR_ALREADY_EXISTS)return false;
        }
        return false;
#else
        auto pattern=target_.native()+".bsx-tmp-XXXXXX";
        const int file=mkstemp(pattern.data());
        if(file<0)return false;
        // The mkstemp-created path must be removed even if storing its
        // filename fails before ownership has been established.
        try {temporary_=std::filesystem::path(pattern);}
        catch(...) {(void)::close(file);(void)::unlink(pattern.c_str());throw;}
        handle_=file;
        (void)fcntl(handle_,F_SETFD,FD_CLOEXEC);
        return true;
#endif
    }
    bool Write(const void* data,std::uint64_t bytes,std::uint64_t& cursor) {
        auto source=static_cast<const std::uint8_t*>(data);
        while(bytes) {
            const auto chunk=static_cast<std::uint32_t>((std::min<std::uint64_t>)(bytes,1ull<<30));
#if defined(_WIN32)
            DWORD written=0;
            if(!::WriteFile(handle_,source,chunk,&written,nullptr)||written!=chunk)return false;
            const auto consumed=static_cast<std::uint64_t>(written);
#else
            const ssize_t written=::write(handle_,source,chunk);
            if(written<0&&errno==EINTR)continue;
            if(written<=0)return false;
            const auto consumed=static_cast<std::uint64_t>(written);
#endif
            source+=consumed;bytes-=consumed;cursor+=consumed;
        }
        return true;
    }
    bool PadTo(std::uint64_t target,std::uint64_t& cursor) {
        if(cursor>target)return false;
        constexpr std::array<std::uint8_t,64> zeros{};
        while(cursor<target) {
            const auto chunk=(std::min<std::uint64_t>)(target-cursor,zeros.size());
            if(!Write(zeros.data(),chunk,cursor))return false;
        }
        return true;
    }
    bool Publish() {
#if defined(_WIN32)
        if(!FlushFileBuffers(handle_))return false;
        const HANDLE file=std::exchange(handle_,INVALID_HANDLE_VALUE);
        if(!CloseHandle(file))return false;
        if(!MoveFileExW(temporary_.c_str(),target_.c_str(),
                        MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return false;
#else
        int rc=0;do {rc=::fsync(handle_);} while(rc<0&&errno==EINTR);
        if(rc<0)return false;
        const int file=std::exchange(handle_,-1);
        if(::close(file)<0)return false;
        // Resolve the parent before the commit so no allocation or path
        // conversion can fail after existing data is replaced.
        const auto parent=target_.parent_path();
        if(::rename(temporary_.c_str(),target_.c_str())<0)return false;
        // File contents are flushed before replacement; request directory
        // persistence best-effort after the namespace commit.
        const int directory=::open(parent.empty()?".":parent.c_str(),O_RDONLY|O_DIRECTORY|O_CLOEXEC);
        if(directory>=0){(void)::fsync(directory);(void)::close(directory);}
#endif
        temporary_.clear();
        return true;
    }
private:
    void CloseHandleOnly() noexcept {
#if defined(_WIN32)
        if(handle_!=INVALID_HANDLE_VALUE)CloseHandle(std::exchange(handle_,INVALID_HANDLE_VALUE));
#else
        if(handle_>=0)::close(std::exchange(handle_,-1));
#endif
    }
    std::filesystem::path target_,temporary_;
#if defined(_WIN32)
    HANDLE handle_=INVALID_HANDLE_VALUE;
#else
    int handle_=-1;
#endif
};
#endif

} // namespace

MappedBsxAsset::~MappedBsxAsset() { Close(); }

MappedBsxAsset::MappedBsxAsset(MappedBsxAsset&& other) noexcept
    : fileHandle_(std::exchange(other.fileHandle_, nullptr)),
      mappingHandle_(std::exchange(other.mappingHandle_, nullptr)),
      view_(std::exchange(other.view_, nullptr)),
      mappedBytes_(std::exchange(other.mappedBytes_, 0)),
      validationHintLogicalBytes_(std::exchange(other.validationHintLogicalBytes_, 0)) {}

MappedBsxAsset& MappedBsxAsset::operator=(MappedBsxAsset&& other) noexcept {
    if (this != &other) {
        Close();
        fileHandle_ = std::exchange(other.fileHandle_, nullptr);
        mappingHandle_ = std::exchange(other.mappingHandle_, nullptr);
        view_ = std::exchange(other.view_, nullptr);
        mappedBytes_ = std::exchange(other.mappedBytes_, 0);
        validationHintLogicalBytes_ = std::exchange(other.validationHintLogicalBytes_, 0);
    }
    return *this;
}

void MappedBsxAsset::Close() noexcept {
#if !defined(BLACK_PLATFORM_WASM) && defined(_WIN32)
    if(view_)UnmapViewOfFile(view_);
    if(mappingHandle_)CloseHandle(static_cast<HANDLE>(mappingHandle_));
    if(fileHandle_)CloseHandle(static_cast<HANDLE>(fileHandle_));
#elif !defined(BLACK_PLATFORM_WASM)
    if(view_)::munmap(const_cast<void*>(view_),static_cast<std::size_t>(mappedBytes_));
#endif
    view_=nullptr;mappingHandle_=nullptr;fileHandle_=nullptr;mappedBytes_=0;
    validationHintLogicalBytes_=0;
}

const MeshVertex* MappedBsxAsset::Vertices() const noexcept {
    const BsxHeader* h = Header();
    if (!h) return nullptr;
    return reinterpret_cast<const MeshVertex*>(
        static_cast<const std::uint8_t*>(view_) + h->vertexOffset);
}

const std::uint32_t* MappedBsxAsset::Indices() const noexcept {
    const BsxHeader* h = Header();
    if (!h) return nullptr;
    return reinterpret_cast<const std::uint32_t*>(
        static_cast<const std::uint8_t*>(view_) + h->indexOffset);
}

const BsxExtensionDirectoryHeader*
MappedBsxAsset::ExtensionDirectory() const noexcept {
    const BsxHeader* h = Header();
    if (!h || h->version < kBsxVersion2 ||
        (h->flags & kBsxFlagExtensionDirectory) == 0u ||
        h->extensionDirectoryOffset == 0u)
        return nullptr;
    return reinterpret_cast<const BsxExtensionDirectoryHeader*>(
        static_cast<const std::uint8_t*>(view_) +
        h->extensionDirectoryOffset);
}

const BsxSectionEntry* MappedBsxAsset::SectionEntries() const noexcept {
    const auto* directory = ExtensionDirectory();
    if (!directory) return nullptr;
    return reinterpret_cast<const BsxSectionEntry*>(
        static_cast<const std::uint8_t*>(view_) + directory->entriesOffset);
}

const BsxSectionEntry*
MappedBsxAsset::FindSection(BsxSectionType type) const noexcept {
    const auto* directory = ExtensionDirectory();
    const auto* entries = SectionEntries();
    if (!directory || !entries) return nullptr;
    const auto wanted = static_cast<std::uint32_t>(type);
    for (std::uint32_t i = 0; i < directory->entryCount; ++i)
        if (entries[i].type == wanted) return &entries[i];
    return nullptr;
}

const void*
MappedBsxAsset::SectionData(const BsxSectionEntry* section) const noexcept {
    if (!view_ || !section) return nullptr;
    const auto* directory = ExtensionDirectory();
    const auto* entries = SectionEntries();
    if (!directory || !entries) return nullptr;
    // Entries are borrowed from this mapping, not portable descriptors.
    // Check identity using integer addresses before accessing an entry;
    // subtraction/comparison of unrelated C++ array pointers is not valid.
    const auto begin = reinterpret_cast<std::uintptr_t>(entries);
    const auto address = reinterpret_cast<std::uintptr_t>(section);
    if (address < begin) return nullptr;
    const auto offset = address - begin;
    if (offset % sizeof(BsxSectionEntry) != 0 ||
        offset / sizeof(BsxSectionEntry) >= directory->entryCount)
        return nullptr;
    const auto& entry = entries[offset / sizeof(BsxSectionEntry)];
    if (!RangeWithin(entry.offset, entry.sizeBytes, mappedBytes_)) return nullptr;
    return static_cast<const std::uint8_t*>(view_) + entry.offset;
}

const MeshNormal* MappedBsxAsset::Normals() const noexcept {
    const auto* section = FindSection(BsxSectionType::normals);
    return static_cast<const MeshNormal*>(SectionData(section));
}
const MeshTangent* MappedBsxAsset::Tangents() const noexcept {
    const auto* section = FindSection(BsxSectionType::tangents);
    return static_cast<const MeshTangent*>(SectionData(section));
}
const MeshTexcoord* MappedBsxAsset::Texcoords0() const noexcept {
    const auto* section = FindSection(BsxSectionType::texcoords0);
    return static_cast<const MeshTexcoord*>(SectionData(section));
}
const MeshJointIndices* MappedBsxAsset::JointIndices() const noexcept {
    const auto* section = FindSection(BsxSectionType::jointIndices);
    return static_cast<const MeshJointIndices*>(SectionData(section));
}
const MeshJointWeights* MappedBsxAsset::JointWeights() const noexcept {
    const auto* section = FindSection(BsxSectionType::jointWeights);
    return static_cast<const MeshJointWeights*>(SectionData(section));
}
const MeshJointIndices* MappedBsxAsset::JointIndices1() const noexcept {
    const auto* section=FindSection(BsxSectionType::jointIndices1);
    return static_cast<const MeshJointIndices*>(SectionData(section));
}
const MeshJointWeights* MappedBsxAsset::JointWeights1() const noexcept {
    const auto* section=FindSection(BsxSectionType::jointWeights1);
    return static_cast<const MeshJointWeights*>(SectionData(section));
}
const std::uint32_t* MappedBsxAsset::TriangleMaterialIds() const noexcept {
    const auto* section = FindSection(BsxSectionType::triangleMaterialIds);
    return static_cast<const std::uint32_t*>(SectionData(section));
}

bool MappedBsxAsset::Open(const std::wstring& path, std::string& outError) {
    Close();
#if defined(BLACK_PLATFORM_WASM)
    (void)path;
    outError="MappedBsxAsset: file mapping unavailable on WASM";
    return false;
#else
    std::filesystem::path nativePath;
    try {nativePath=AssetPath(path);} catch(const std::exception&) {
        outError="MappedBsxAsset: invalid path";return false;
    }
#if defined(_WIN32)
    HANDLE file = CreateFileW(nativePath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
                              nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        outError = "MappedBsxAsset: CreateFileW failed";
        return false;
    }
    LARGE_INTEGER fileSize{};
    if (!GetFileSizeEx(file, &fileSize) ||
        fileSize.QuadPart < static_cast<LONGLONG>(sizeof(BsxHeader)) ||
        static_cast<std::uint64_t>(fileSize.QuadPart)>UINT32_MAX) {
        CloseHandle(file);
        outError = "MappedBsxAsset: file size invalid (outside header/4 GiB bounds)";
        return false;
    }
    HANDLE mapping = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
    if (!mapping) {
        CloseHandle(file);
        outError = "MappedBsxAsset: CreateFileMappingW failed";
        return false;
    }
    void* view = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    if (!view) {
        CloseHandle(mapping);
        CloseHandle(file);
        outError = "MappedBsxAsset: MapViewOfFile failed";
        return false;
    }
    fileHandle_ = file;
    mappingHandle_ = mapping;
    view_ = view;
    mappedBytes_ = static_cast<std::uint64_t>(fileSize.QuadPart);


#else
    const int file=::open(nativePath.c_str(),O_RDONLY|O_CLOEXEC);
    if(file<0){outError="MappedBsxAsset: open failed";return false;}
    struct stat status{};
    if(::fstat(file,&status)!=0||!S_ISREG(status.st_mode)||
       status.st_size<static_cast<off_t>(sizeof(BsxHeader))||
       static_cast<std::uint64_t>(status.st_size)>UINT32_MAX) {
        ::close(file);outError="MappedBsxAsset: invalid file size/type";return false;
    }
    const auto size=static_cast<std::size_t>(status.st_size);
    void* view=::mmap(nullptr,size,PROT_READ,MAP_PRIVATE,file,0);
    ::close(file);
    if(view==MAP_FAILED){outError="MappedBsxAsset: mmap failed";return false;}
    view_=view;mappedBytes_=size;

#endif

    const BsxHeader* h = Header();
    if (std::memcmp(h->magic, "BLACKBSX", 8) != 0 ||
        (h->version != kBsxVersion1 && h->version != kBsxVersion2 && h->version != kBsxVersion3)) {
        Close();
        outError = "MappedBsxAsset: invalid magic or unsupported version";
        return false;
    }
    if (h->version == kBsxVersion1 &&
        (h->flags != 0u || h->extensionDirectoryOffset != 0u)) {
        Close();
        outError = "MappedBsxAsset: v1 header contains unsupported extension data";
        return false;
    }
    if (h->version >= kBsxVersion2) {
        if ((h->flags & ~kBsxFlagExtensionDirectory) != 0u ||
            (((h->flags & kBsxFlagExtensionDirectory) != 0u) !=
             (h->extensionDirectoryOffset != 0u))) {
            Close();
            outError = "MappedBsxAsset: invalid extension flags";
            return false;
        }
    }
    if (h->vertexStride != sizeof(MeshVertex) || h->vertexCount == 0u ||
        h->indexCount == 0u || (h->indexCount % 3u) != 0u) {
        Close();
        outError = "MappedBsxAsset: invalid vertex/index counts or stride";
        return false;
    }

    const std::uint64_t vertexBytes =
        static_cast<std::uint64_t>(h->vertexCount) * sizeof(MeshVertex);
    const std::uint64_t indexBytes =
        static_cast<std::uint64_t>(h->indexCount) * sizeof(std::uint32_t);
    if (h->vertexOffset < sizeof(BsxHeader) ||
        (h->vertexOffset % 64u) != 0u ||
        !RangeWithin(h->vertexOffset, vertexBytes, mappedBytes_) ||
        h->indexOffset < h->vertexOffset + vertexBytes ||
        (h->indexOffset % 16u) != 0u ||
        !RangeWithin(h->indexOffset, indexBytes, mappedBytes_)) {
        Close();
        outError = "MappedBsxAsset: section offsets exceed mapped file bounds";
        return false;
    }

    for(std::size_t axis=0;axis<3;++axis) {
        if(!std::isfinite(h->boundsMin[axis])||!std::isfinite(h->boundsMax[axis])||
           h->boundsMin[axis]>h->boundsMax[axis]) {
            Close();outError="MappedBsxAsset: invalid geometry bounds";return false;
        }
    }
    // Do not prefetch or scan the potentially large base arrays until the
    // cheap header, extension directory and known section schemas pass.
    // Accepted assets still receive the same eager content validation.
    const auto validateBaseContent = [&]() {
        // Hint only the streams this generic validator actually scans.
        // Unread extension payloads (including virtual page geometry) stay
        // demand-paged; their owning consumers retain semantic validation.
        struct HintRange {std::uint64_t offset,bytes;};
        std::array<HintRange,7> hints{};
        std::size_t hintCount=0;
        const auto appendHint=[&](std::uint64_t offset,std::uint64_t bytes) {
            if(bytes!=0u&&hintCount<hints.size()&&RangeWithin(offset,bytes,mappedBytes_)) {
                hints[hintCount++]={offset,bytes};
                validationHintLogicalBytes_+=bytes;
            }
        };
        appendHint(h->vertexOffset,vertexBytes);
        appendHint(h->indexOffset,indexBytes);
        for(const auto type:{BsxSectionType::normals,BsxSectionType::tangents,
                            BsxSectionType::texcoords0,BsxSectionType::jointWeights,
                            BsxSectionType::jointWeights1}) {
            if(const auto* entry=FindSection(type))appendHint(entry->offset,entry->sizeBytes);
        }
#if defined(_WIN32)
        std::array<WIN32_MEMORY_RANGE_ENTRY,7> ranges{};
        for(std::size_t i=0;i<hintCount;++i)
            ranges[i]={static_cast<std::uint8_t*>(view)+hints[i].offset,
                       static_cast<SIZE_T>(hints[i].bytes)};
        (void)PrefetchVirtualMemory(GetCurrentProcess(),static_cast<ULONG_PTR>(hintCount),
                                   ranges.data(),0);
#else
        // POSIX advice requires a page-aligned starting address. The kernel
        // rounds the end as needed; the tracked count above stays logical.
        const auto pageSize=::sysconf(_SC_PAGESIZE);
        if(pageSize>0) {
            const auto page=static_cast<std::uint64_t>(pageSize);
            for(std::size_t i=0;i<hintCount;++i) {
                const auto start=(hints[i].offset/page)*page;
                const auto length=hints[i].offset-start+hints[i].bytes;
                (void)::madvise(static_cast<std::uint8_t*>(view)+start,
                               static_cast<std::size_t>(length),MADV_SEQUENTIAL);
            }
        }
#endif
        const MeshVertex* vertices = Vertices();
        for (std::uint32_t i = 0; i < h->vertexCount; ++i) {
            for (std::size_t axis=0;axis<3;++axis) {
                const float value=vertices[i].position[axis];
                if (!std::isfinite(value)||value<h->boundsMin[axis]||value>h->boundsMax[axis]) {
                    Close();
                    outError = "MappedBsxAsset: non-finite or out-of-bounds vertex position";
                    return false;
                }
            }
            for (float value : vertices[i].color)
                if (!std::isfinite(value)) {
                    Close();
                    outError = "MappedBsxAsset: non-finite vertex color";
                    return false;
                }
        }
        const std::uint32_t* indices = Indices();
        for (std::uint32_t i = 0; i < h->indexCount; ++i) {
            if (indices[i] >= h->vertexCount) {
                Close();
                outError = "MappedBsxAsset: out-of-range vertex index";
                return false;
            }
        }
        return true;
    };

    if ((h->flags & kBsxFlagExtensionDirectory) == 0u) {
        if(h->version==kBsxVersion3){Close();outError="MappedBsxAsset: v3 requires a secondary-stream directory";return false;}
        if(!validateBaseContent())return false;
        outError.clear();return true;
    }

    const std::uint64_t indexEnd =
        static_cast<std::uint64_t>(h->indexOffset) + indexBytes;
    if (h->extensionDirectoryOffset < indexEnd ||
        (h->extensionDirectoryOffset % 16u) != 0u ||
        !RangeWithin(h->extensionDirectoryOffset,
                     sizeof(BsxExtensionDirectoryHeader), mappedBytes_)) {
        Close();
        outError = "MappedBsxAsset: extension directory is out of bounds";
        return false;
    }

    const auto* directory = ExtensionDirectory();
    if (!directory || std::memcmp(directory->magic, "BSXEXT01", 8) != 0 ||
        directory->version != 1u ||
        directory->entryStride != sizeof(BsxSectionEntry) ||
        directory->reserved != 0u ||
        directory->entryCount == 0u || directory->entryCount > 1024u) {
        Close();
        outError = "MappedBsxAsset: invalid extension directory header";
        return false;
    }
    const std::uint64_t entryBytes =
        static_cast<std::uint64_t>(directory->entryCount) *
        sizeof(BsxSectionEntry);
    const std::uint64_t minimumEntriesOffset =
        static_cast<std::uint64_t>(h->extensionDirectoryOffset) +
        sizeof(BsxExtensionDirectoryHeader);
    if (directory->entriesOffset < minimumEntriesOffset ||
        (directory->entriesOffset % alignof(BsxSectionEntry)) != 0u ||
        !RangeWithin(directory->entriesOffset, entryBytes, mappedBytes_)) {
        Close();
        outError = "MappedBsxAsset: extension entry table is out of bounds";
        return false;
    }

    const auto* entries = SectionEntries();
    const std::uint64_t entryTableEnd = directory->entriesOffset + entryBytes;
    std::uint64_t previousEnd = entryTableEnd;
    for (std::uint32_t i = 0; i < directory->entryCount; ++i) {
        const auto& entry = entries[i];
        if (entry.type == 0u || entry.version == 0u ||
            !ExactSectionBytes(entry.elementCount, entry.elementStride,
                               entry.sizeBytes) ||
            entry.offset < previousEnd || (entry.offset % 16u) != 0u ||
            !RangeWithin(entry.offset, entry.sizeBytes, mappedBytes_)) {
            Close();
            outError = "MappedBsxAsset: invalid extension section range";
            return false;
        }
        for (std::uint32_t j = 0; j < i; ++j) {
            if (entries[j].type == entry.type) {
                Close();
                outError = "MappedBsxAsset: duplicate extension section type";
                return false;
            }
        }
        previousEnd = entry.offset + entry.sizeBytes;
    }

    const auto validateKnown = [&](BsxSectionType type,
                                   std::uint32_t expectedCount,
                                   std::uint32_t expectedStride) {
        const auto* section = FindSection(type);
        return !section ||
            (section->version == 1u &&
             section->elementCount == expectedCount &&
             section->elementStride == expectedStride);
    };
    if (!validateKnown(BsxSectionType::normals, h->vertexCount,
                       sizeof(MeshNormal)) ||
        !validateKnown(BsxSectionType::tangents, h->vertexCount,
                       sizeof(MeshTangent)) ||
        !validateKnown(BsxSectionType::texcoords0, h->vertexCount,
                       sizeof(MeshTexcoord)) ||
        !validateKnown(BsxSectionType::jointIndices, h->vertexCount,
                       sizeof(MeshJointIndices)) ||
        !validateKnown(BsxSectionType::jointWeights, h->vertexCount,
                       sizeof(MeshJointWeights)) ||
        !validateKnown(BsxSectionType::jointIndices1,h->vertexCount,sizeof(MeshJointIndices)) ||
        !validateKnown(BsxSectionType::jointWeights1,h->vertexCount,sizeof(MeshJointWeights)) ||
        !validateKnown(BsxSectionType::triangleMaterialIds,
                       h->indexCount / 3u, sizeof(std::uint32_t))) {
        Close();
        outError = "MappedBsxAsset: known extension section has invalid schema";
        return false;
    }

    const bool hasJointIndices = FindSection(BsxSectionType::jointIndices) != nullptr;
    const bool hasJointWeights = FindSection(BsxSectionType::jointWeights) != nullptr;
    const bool secondaryIndices=FindSection(BsxSectionType::jointIndices1)!=nullptr;
    const bool secondaryWeights=FindSection(BsxSectionType::jointWeights1)!=nullptr;
    if(secondaryIndices!=secondaryWeights||
       (secondaryIndices&&!hasJointIndices)||
       ((h->version==kBsxVersion3)!=secondaryIndices)) {
        Close();outError="MappedBsxAsset: invalid secondary joint sections or BSX version";return false;
    }
    if(h->version==kBsxVersion3) {
        bool hasHierarchy=false,hasPages=false,unknownPages=false;
        for(std::uint32_t i=0;i<directory->entryCount;++i) {
            hasHierarchy|=entries[i].type>=0x1000u&&entries[i].type<0x1100u;
            hasPages|=entries[i].type>=0x1020u&&entries[i].type<0x1100u;
            unknownPages|=entries[i].type>0x1026u&&entries[i].type<0x1100u;
        }
        if(hasHierarchy) {
            const auto* entry=FindSection(BsxSectionType::blackMeshHeader);
            black::mesh::BsxBlackMeshHeader header{};
            if(unknownPages || !entry || entry->version!=1u ||
               !ExtendedBlackMeshHeader(SectionData(entry),entry->elementCount,entry->elementStride,header) ||
               !FindSection(BsxSectionType::blackMeshGeometryJointIndices1) ||
               !FindSection(BsxSectionType::blackMeshGeometryJointWeights1) ||
               !validateKnown(BsxSectionType::blackMeshGeometryJointIndices1,header.geometryVertexCount,sizeof(MeshJointIndices)) ||
               !validateKnown(BsxSectionType::blackMeshGeometryJointWeights1,header.geometryVertexCount,sizeof(MeshJointWeights))) {
                Close();outError="MappedBsxAsset: invalid extended CPU BlackMesh envelope";return false;
            }
            if(hasPages) {
                const auto* pageHeader=FindSection(BsxSectionType::blackMeshPageHeader);
                bool valid=pageHeader && pageHeader->version==1u &&
                    ExtendedBlackMeshPageHeader(SectionData(pageHeader),pageHeader->elementCount,
                                                pageHeader->elementStride,header.flags);
                for(std::uint32_t type=0x1021u;type<=0x1026u;++type)
                    valid=valid && FindSection(static_cast<BsxSectionType>(type));
                if(!valid) {
                    Close();outError="MappedBsxAsset: invalid extended CPU page envelope";return false;
                }
            }
        }
    }
    if (hasJointIndices != hasJointWeights) {
        Close();
        outError = "MappedBsxAsset: joint index/weight sections must be paired";
        return false;
    }

    if (!validateBaseContent()) return false;

    if (const auto* values = Normals()) {
        for (std::uint32_t i = 0; i < h->vertexCount; ++i)
            for (float value : values[i])
                if (!std::isfinite(value)) {
                    Close();
                    outError = "MappedBsxAsset: non-finite normal data";
                    return false;
                }
    }
    if (const auto* values = Tangents()) {
        for (std::uint32_t i = 0; i < h->vertexCount; ++i)
            for (float value : values[i])
                if (!std::isfinite(value)) {
                    Close();
                    outError = "MappedBsxAsset: non-finite tangent data";
                    return false;
                }
    }
    if (const auto* values = Texcoords0()) {
        for (std::uint32_t i = 0; i < h->vertexCount; ++i)
            for (float value : values[i])
                if (!std::isfinite(value)) {
                    Close();
                    outError = "MappedBsxAsset: non-finite texcoord data";
                    return false;
                }
    }
    if (const auto* values = JointWeights()) {
        const auto* secondary=JointWeights1();
        for(std::uint32_t i=0;i<h->vertexCount;++i) {
            double sum=0;
            auto add=[&](const MeshJointWeights& weights) {
                for(float value:weights) {
                    if(!std::isfinite(value)||value<0.f||value>1.f)return false;
                    sum+=value;
                }
                return true;
            };
            if(!add(values[i])||(secondary&&!add(secondary[i]))||
               !std::isfinite(sum)||std::abs(sum-1.)>1e-4) {
                Close();outError="MappedBsxAsset: invalid or non-normalized joint weights";return false;
            }
        }
    }
    outError.clear();return true;
#endif
}

bool MappedBsxAsset::WriteFile(const std::wstring& path,const MeshData& mesh,
                               std::string& outError) {
    return WriteFileWithSections(path,mesh,{},outError);
}
bool MappedBsxAsset::WriteFileWithSections(
    const std::wstring& path,const MeshData& mesh,
    std::span<const BsxWriteSection> extraSections,std::string& outError) {
#if defined(BLACK_PLATFORM_WASM)
    (void)path;(void)mesh;(void)extraSections;
    outError="MappedBsxAsset::WriteFileWithSections unavailable on WASM";return false;
#else
    const auto fail=[&](const char* reason){outError=reason;return false;};
    try {
        if(!ValidMeshForSerialization(mesh))return fail("BSX source mesh failed validation");
        if(extraSections.size()>1024u)return fail("BSX too many caller sections");
        const bool secondary=!mesh.jointIndices1.empty();
        std::vector<BsxWriteSection> sections;
        sections.reserve(8u+extraSections.size());
        const auto append=[&](BsxSectionType type,const auto& stream) {
            using Stream=std::remove_cvref_t<decltype(stream)>;
            if(!stream.empty())sections.push_back({type,1u,stream.data(),
                static_cast<std::uint32_t>(stream.size()),sizeof(typename Stream::value_type)});
        };
        // Preserve the v2 order, then append v3's new sections.
        append(BsxSectionType::normals,mesh.normals);
        append(BsxSectionType::tangents,mesh.tangents);
        append(BsxSectionType::texcoords0,mesh.texcoords0);
        append(BsxSectionType::jointIndices,mesh.jointIndices);
        append(BsxSectionType::jointWeights,mesh.jointWeights);
        append(BsxSectionType::triangleMaterialIds,mesh.triangleMaterialIds);
        append(BsxSectionType::jointIndices1,mesh.jointIndices1);
        append(BsxSectionType::jointWeights1,mesh.jointWeights1);
        bool extendedHierarchy=false,extendedPages=false;
        if(secondary) {
            const auto findExtra=[&](BsxSectionType type) {
                return std::find_if(extraSections.begin(),extraSections.end(),
                    [&](const auto& section){return section.type==type;});
            };
            const auto headerEntry=findExtra(BsxSectionType::blackMeshHeader);
            if(headerEntry!=extraSections.end()) {
                black::mesh::BsxBlackMeshHeader header{};
                const auto ids=findExtra(BsxSectionType::blackMeshGeometryJointIndices1);
                const auto weights=findExtra(BsxSectionType::blackMeshGeometryJointWeights1);
                extendedHierarchy=headerEntry->version==1u &&
                    ExtendedBlackMeshHeader(headerEntry->data,headerEntry->elementCount,
                                            headerEntry->elementStride,header) &&
                    ids!=extraSections.end() && weights!=extraSections.end() &&
                    ids->version==1u && weights->version==1u &&
                    ids->elementCount==header.geometryVertexCount &&
                    weights->elementCount==header.geometryVertexCount &&
                    ids->elementStride==sizeof(MeshJointIndices) &&
                    weights->elementStride==sizeof(MeshJointWeights) &&
                    ((header.flags&black::mesh::kBlackMeshInverseTransposeFlag)!=0u)==mesh.jointInverseTransposeNormals &&
                    ((header.flags&black::mesh::kBlackMeshDualQuaternionFlag)!=0u)==mesh.dualQuaternionSkinning;
                const auto pageHeader=findExtra(BsxSectionType::blackMeshPageHeader);
                extendedPages=extendedHierarchy && pageHeader!=extraSections.end() &&
                    pageHeader->version==1u &&
                    ExtendedBlackMeshPageHeader(pageHeader->data,pageHeader->elementCount,
                                                pageHeader->elementStride,header.flags);
                for(std::uint32_t type=0x1021u;type<=0x1026u;++type)
                    extendedPages=extendedPages && findExtra(static_cast<BsxSectionType>(type))!=extraSections.end();
            }
        }
        for(const auto& section:extraSections) {
            const auto type=static_cast<std::uint32_t>(section.type);
            if(type<=8u||!section.version||!section.data||!section.elementCount||!section.elementStride)
                return fail("BSX invalid or reserved caller section");
            if(secondary&&type>=0x1000u&&type<0x1100u &&
               (!extendedHierarchy || (type>=0x1020u && (!extendedPages || type>0x1026u))))
                return fail("BSX v3 requires valid extended CPU BlackMesh hierarchy and page envelopes");
            sections.push_back(section);
        }
        if(sections.size()>1024u)return fail("BSX too many sections");
        for(std::size_t i=0;i<sections.size();++i)
            for(std::size_t j=0;j<i;++j)
                if(sections[i].type==sections[j].type)return fail("BSX duplicate section type");

        BsxHeader header{};
        std::memcpy(header.magic,"BLACKBSX",8);
        header.version=secondary?kBsxVersion3:sections.empty()?kBsxVersion1:kBsxVersion2;
        header.flags=sections.empty()?0u:kBsxFlagExtensionDirectory;
        header.vertexOffset=sizeof(BsxHeader);
        header.vertexCount=static_cast<std::uint32_t>(mesh.vertices.size());
        header.vertexStride=sizeof(MeshVertex);
        header.indexCount=static_cast<std::uint32_t>(mesh.indices.size());
        const auto vertexBytes=static_cast<std::uint64_t>(header.vertexCount)*sizeof(MeshVertex);
        const auto indexBytes=static_cast<std::uint64_t>(header.indexCount)*sizeof(std::uint32_t);
        const auto indexOffset=AlignUp(header.vertexOffset+vertexBytes,16u);
        if(indexOffset>UINT32_MAX||indexBytes>UINT32_MAX-indexOffset)
            return fail("BSX base mesh exceeds 4 GiB file limit");
        header.indexOffset=static_cast<std::uint32_t>(indexOffset);
        for(int axis=0;axis<3;++axis) {
            header.boundsMin[axis]=(std::numeric_limits<float>::max)();
            header.boundsMax[axis]=std::numeric_limits<float>::lowest();
        }
        for(const auto& vertex:mesh.vertices)for(int axis=0;axis<3;++axis) {
            header.boundsMin[axis]=(std::min)(header.boundsMin[axis],vertex.position[axis]);
            header.boundsMax[axis]=(std::max)(header.boundsMax[axis],vertex.position[axis]);
        }
        BsxExtensionDirectoryHeader directory{};
        std::vector<BsxSectionEntry> entries(sections.size());
        std::uint64_t finalBytes=indexOffset+indexBytes;
        if(!sections.empty()) {
            const auto directoryOffset=AlignUp(finalBytes,16u);
            if(directoryOffset>UINT32_MAX)return fail("BSX extension directory exceeds 4 GiB");
            header.extensionDirectoryOffset=static_cast<std::uint32_t>(directoryOffset);
            std::memcpy(directory.magic,"BSXEXT01",8);
            directory.version=1u;
            directory.entryCount=static_cast<std::uint32_t>(entries.size());
            directory.entryStride=sizeof(BsxSectionEntry);
            directory.entriesOffset=directoryOffset+sizeof(directory);
            finalBytes=AlignUp(directory.entriesOffset+
                static_cast<std::uint64_t>(entries.size())*sizeof(BsxSectionEntry),16u);
            if(finalBytes>UINT32_MAX)return fail("BSX entry table exceeds 4 GiB");
            for(std::size_t i=0;i<entries.size();++i) {
                auto& e=entries[i];const auto& source=sections[i];
                e.type=static_cast<std::uint32_t>(source.type);e.version=source.version;
                e.offset=finalBytes;e.elementCount=source.elementCount;e.elementStride=source.elementStride;
                e.sizeBytes=static_cast<std::uint64_t>(source.elementCount)*source.elementStride;
                if(!e.sizeBytes||e.sizeBytes>UINT32_MAX-finalBytes)return fail("BSX section exceeds file budget");
                finalBytes=AlignUp(finalBytes+e.sizeBytes,16u);
                if(finalBytes>UINT32_MAX)return fail("BSX aligned section exceeds file budget");
            }
        }
        AtomicFile file(std::filesystem::absolute(AssetPath(path)));
        if(!file.Create())return fail("BSX temporary sibling create failed");
        std::uint64_t cursor=0;
        if(!file.Write(&header,sizeof(header),cursor)||!file.PadTo(header.vertexOffset,cursor)||
           !file.Write(mesh.vertices.data(),vertexBytes,cursor)||!file.PadTo(header.indexOffset,cursor)||
           !file.Write(mesh.indices.data(),indexBytes,cursor))return fail("BSX base mesh write failed");
        if(!entries.empty()) {
            if(!file.PadTo(header.extensionDirectoryOffset,cursor)||!file.Write(&directory,sizeof(directory),cursor)||
               !file.PadTo(directory.entriesOffset,cursor)||!file.Write(entries.data(),
                   static_cast<std::uint64_t>(entries.size())*sizeof(BsxSectionEntry),cursor))
                return fail("BSX directory write failed");
            for(std::size_t i=0;i<entries.size();++i)
                if(!file.PadTo(entries[i].offset,cursor)||!file.Write(sections[i].data,entries[i].sizeBytes,cursor))
                    return fail("BSX section write failed");
            if(!file.PadTo(finalBytes,cursor))return fail("BSX padding write failed");
        }
        if(cursor!=finalBytes||!file.Publish())return fail("BSX atomic publish failed");
        outError.clear();return true;
    } catch(const std::exception&) {return fail("BSX path or allocation failure");}
#endif
}
} // namespace black
