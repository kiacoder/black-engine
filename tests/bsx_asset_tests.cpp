#include "bsx_asset.h"
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <span>
#include <string>
#include <vector>

namespace {
namespace fs=std::filesystem;
using namespace black;

struct TempFolder {
    fs::path path;
    TempFolder() {
        const auto seed=std::chrono::steady_clock::now().time_since_epoch().count();
        for(unsigned i=0;i<32;++i) {
            auto candidate=fs::temp_directory_path()/("black-bsx-tests-"+std::to_string(seed)+"-"+std::to_string(i));
            if(fs::create_directory(candidate)){path=std::move(candidate);return;}
        }
        throw std::runtime_error("BSX test temporary directory creation failed");
    }
    ~TempFolder(){std::error_code ec;fs::remove_all(path,ec);}
};
bool overwrite(const fs::path& path,std::uint64_t offset,const void* bytes,std::size_t count) {
    std::fstream f(path,std::ios::binary|std::ios::in|std::ios::out);
    f.seekp(static_cast<std::streamoff>(offset));
    f.write(static_cast<const char*>(bytes),static_cast<std::streamsize>(count));
    return static_cast<bool>(f);
}
template<class T> bool overwrite(const fs::path& path,std::uint64_t offset,const T& value) {
    return overwrite(path,offset,&value,sizeof(value));
}
std::vector<char> read(const fs::path& path) {
    std::ifstream f(path,std::ios::binary);
    return {std::istreambuf_iterator<char>(f),{}};
}
bool writeBytes(const fs::path& path,const std::vector<char>& bytes) {
    std::ofstream f(path,std::ios::binary|std::ios::trunc);
    f.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));
    return static_cast<bool>(f);
}

MeshData MakeBaseMesh() {
    MeshData mesh;
    mesh.vertices={
        {{-1.f,-1.f,0.f},{1.f,0.f,0.f}},
        {{ 1.f,-1.f,0.f},{0.f,1.f,0.f}},
        {{ 0.f, 1.f,0.f},{0.f,0.f,1.f}},
    };
    mesh.indices={0,1,2};
    return mesh;
}
MeshData MakeRichMesh() {
    auto mesh=MakeBaseMesh();
    mesh.normals={{0,0,1},{0,0,1},{0,0,1}};
    mesh.tangents={{1,0,0,1},{1,0,0,1},{1,0,0,-1}};
    mesh.texcoords0={{0,0},{1,0},{.5f,1}};
    mesh.jointIndices={{0,1,0,0},{0,1,0,0},{1,2,0,0}};
    mesh.jointWeights={{.75f,.25f,0,0},{.5f,.5f,0,0},{.25f,.75f,0,0}};
    mesh.triangleMaterialIds={17};
    return mesh;
}
// Independent golden layouts for the three-vertex legacy assets. These
// hard-coded offsets come from the historical v1/v2 layout, not the writer.
std::vector<char> LegacyBytes(const MeshData& mesh,bool rich) {
    std::vector<char> bytes(rich?608u:156u,0);
    auto put=[&](std::size_t offset,const void* source,std::size_t count) {
        if(offset>bytes.size()||count>bytes.size()-offset)throw std::runtime_error("legacy fixture range");
        std::memcpy(bytes.data()+offset,source,count);
    };
    BsxHeader header{};
    std::memcpy(header.magic,"BLACKBSX",8);
    header.version=rich?2u:1u;header.flags=rich?1u:0u;
    header.vertexOffset=64;header.vertexCount=3;header.vertexStride=24;
    header.indexOffset=144;header.indexCount=3;header.extensionDirectoryOffset=rich?160u:0u;
    header.boundsMin[0]=-1;header.boundsMin[1]=-1;
    header.boundsMax[0]=1;header.boundsMax[1]=1;
    put(0,&header,sizeof(header));put(64,mesh.vertices.data(),72);put(144,mesh.indices.data(),12);
    if(rich) {
        BsxExtensionDirectoryHeader dir{};
        std::memcpy(dir.magic,"BSXEXT01",8);dir.version=1;dir.entryCount=6;dir.entryStride=32;dir.entriesOffset=192;
        const BsxSectionEntry entries[]{
            {1,1,384,36,3,12},{2,1,432,48,3,16},{3,1,480,24,3,8},
            {4,1,512,24,3,8},{5,1,544,48,3,16},{6,1,592,4,1,4}};
        put(160,&dir,32);put(192,entries,192);
        put(384,mesh.normals.data(),36);put(432,mesh.tangents.data(),48);put(480,mesh.texcoords0.data(),24);
        put(512,mesh.jointIndices.data(),24);put(544,mesh.jointWeights.data(),48);
        put(592,mesh.triangleMaterialIds.data(),4);
    }
    return bytes;
}
MeshData MakeExtendedMesh() {
    auto mesh=MakeRichMesh();
    // Exercise true eight-way blending, zero primary aggregate and zero
    // secondary aggregate; none of these streams may be silently dropped.
    mesh.jointIndices={{0,1,2,3},{4,5,6,7},{8,9,10,11}};
    mesh.jointWeights={{.0625f,.0625f,.0625f,.0625f},{0,0,0,0},{.25f,.25f,.25f,.25f}};
    mesh.jointIndices1={{12,13,14,15},{16,17,18,19},{20,21,22,23}};
    mesh.jointWeights1={{.125f,.125f,.25f,.25f},{.125f,.125f,.25f,.5f},{0,0,0,0}};
    return mesh;
}
template<class T> bool same(const T* values,const std::vector<T>& expected) {
    return values&&std::equal(expected.begin(),expected.end(),values);
}
bool allStreams(const MappedBsxAsset& asset,const MeshData& mesh) {
    return asset.IsOpen()&&asset.VertexCount()==mesh.vertices.size()&&asset.IndexCount()==mesh.indices.size()&&
        same(asset.Normals(),mesh.normals)&&same(asset.Tangents(),mesh.tangents)&&
        same(asset.Texcoords0(),mesh.texcoords0)&&same(asset.JointIndices(),mesh.jointIndices)&&
        same(asset.JointWeights(),mesh.jointWeights)&&same(asset.JointIndices1(),mesh.jointIndices1)&&
        same(asset.JointWeights1(),mesh.jointWeights1)&&same(asset.TriangleMaterialIds(),mesh.triangleMaterialIds);
}
}

int main() {
    int failures=0;
    auto check=[&](bool value,const char* message) {
        if(!value){std::cerr<<"FAIL: "<<message<<'\n';++failures;}
    };
    TempFolder temp;
    const auto plainPath=temp.path/"plain.bsx";
    const auto richPath=temp.path/"rich.bsx";
    const auto extendedPath=temp.path/"extended.bsx";
    const auto extraPath=temp.path/"extra.bsx";
    const auto repeatPath=temp.path/"repeat.bsx";
    const auto invalidPath=temp.path/"invalid.bsx";
    std::string error;
    MappedBsxAsset mapped;

    const auto plain=MakeBaseMesh();
    check(MappedBsxAsset::WriteFile(plainPath.wstring(),plain,error),"plain BSX writes");
    if(!mapped.Open(plainPath.wstring(),error)){std::cerr<<error<<'\n';return EXIT_FAILURE;}
    check(mapped.Header()->version==kBsxVersion1&&mapped.Header()->flags==0&&
          mapped.Header()->extensionDirectoryOffset==0&&mapped.Header()->vertexOffset==64,
          "v1 header stays layout-compatible");
    check(mapped.Header()->boundsMin[0]==-1&&mapped.Header()->boundsMax[1]==1&&
          mapped.Vertices()[2].position[1]==1&&mapped.Indices()[2]==2,
          "v1 mapped base positions/indices and bounds");
    check(!mapped.ExtensionDirectory()&&!mapped.Normals()&&!mapped.JointIndices1()&&!mapped.JointWeights1(),
          "v1 exposes no sidecars");
    check(mapped.ValidationHintLogicalBytesV1()==84u,"v1 hints only validated vertex and index bytes");
    mapped.Close();
    check(mapped.ValidationHintLogicalBytesV1()==0u,"closed mapping resets validation hint accounting");
    check(MappedBsxAsset::WriteFile(repeatPath.wstring(),plain,error)&&read(plainPath)==read(repeatPath)&&read(plainPath)==LegacyBytes(plain,false),
          "v1 deterministic bytes");

    const auto rich=MakeRichMesh();
    check(MappedBsxAsset::WriteFile(richPath.wstring(),rich,error),"rich v2 writes");
    if(!mapped.Open(richPath.wstring(),error)){std::cerr<<error<<'\n';return EXIT_FAILURE;}
    check(mapped.Header()->version==kBsxVersion2&&
          mapped.Header()->flags==kBsxFlagExtensionDirectory&&mapped.ExtensionDirectory()->entryCount==6,
          "v2 six legacy typed sections read");
    check(same(mapped.JointIndices(),rich.jointIndices)&&same(mapped.JointWeights(),rich.jointWeights)&&
          same(mapped.Normals(),rich.normals)&&same(mapped.Tangents(),rich.tangents)&&
          same(mapped.Texcoords0(),rich.texcoords0)&&!mapped.JointIndices1()&&!mapped.JointWeights1(),
          "legacy v2 primary four stream and geometric sidecars exact");
    check(mapped.ValidationHintLogicalBytesV1()==240u,"v2 hints only scanned base and attribute bytes");
    const auto v2EntryOffset=mapped.ExtensionDirectory()->entriesOffset;
    auto corruptV2=mapped.SectionEntries()[0];
    mapped.Close();
    check(MappedBsxAsset::WriteFile(repeatPath.wstring(),rich,error)&&read(richPath)==read(repeatPath)&&read(richPath)==LegacyBytes(rich,true),
          "v2 deterministic bytes");
    // Two independent valid mappings have identical directory descriptors,
    // but an entry borrowed from one must not address the other asset.
    {
        MappedBsxAsset left,right;
        if(!left.Open(richPath.wstring(),error)||!right.Open(repeatPath.wstring(),error))return EXIT_FAILURE;
        const auto* leftEntry=left.FindSection(BsxSectionType::normals);
        const auto* rightEntry=right.FindSection(BsxSectionType::normals);
        if(!leftEntry||!rightEntry)return EXIT_FAILURE;
        check(left.SectionData(leftEntry)==left.Normals()&&right.SectionData(rightEntry)==right.Normals(),
              "each mapping exposes its own exact section");
        check(!left.SectionData(rightEntry)&&!right.SectionData(leftEntry),
              "valid foreign mapping entry rejected");
        const auto copied=*leftEntry;
        check(!left.SectionData(&copied),"copied descriptor is not a borrowed entry");
        MappedBsxAsset moved(std::move(left));
        check(!left.SectionData(leftEntry)&&moved.SectionData(leftEntry)==moved.Normals(),
              "section ownership follows mapping move");
        moved.Close();
        check(!moved.SectionData(nullptr),"closed mapping rejects empty entry");
    }
    corruptV2.offset=(std::numeric_limits<std::uint64_t>::max)()-15u;
    check(writeBytes(invalidPath,read(richPath))&&overwrite(invalidPath,v2EntryOffset,corruptV2)&&
          !mapped.Open(invalidPath.wstring(),error)&&!mapped.IsOpen(),
          "legacy out-of-bounds section still rejected");

    const auto extended=MakeExtendedMesh();
    check(ValidateMeshAttributeStreams(extended)&&
          MappedBsxAsset::WriteFile(extendedPath.wstring(),extended,error),
          "extended mesh jointly normalized across eight slots writes BSX v3");
    if(!mapped.Open(extendedPath.wstring(),error)){std::cerr<<error<<'\n';return EXIT_FAILURE;}
    check(mapped.Header()->version==kBsxVersion3&&
          mapped.Header()->flags==kBsxFlagExtensionDirectory&&mapped.ExtensionDirectory()->entryCount==8,
          "v3 explicit header and eight built-in sections");
    check(allStreams(mapped,extended),"v3 exact zero-copy secondary and primary streams");
    const auto vertexOffset=mapped.Header()->vertexOffset;
    const auto indexOffset=mapped.Header()->indexOffset;
    const auto directoryOffset=mapped.Header()->extensionDirectoryOffset;
    const auto entriesOffset=mapped.ExtensionDirectory()->entriesOffset;
    const auto* entries=mapped.SectionEntries();
    const auto offsetFor=[&](BsxSectionType type){
        const auto* e=mapped.FindSection(type);
        return entriesOffset+static_cast<std::uint64_t>(e-entries)*sizeof(BsxSectionEntry);
    };
    const auto secondaryIndexEntryOffset=offsetFor(BsxSectionType::jointIndices1);
    const auto secondaryWeightEntryOffset=offsetFor(BsxSectionType::jointWeights1);
    const auto primaryIndexEntryOffset=offsetFor(BsxSectionType::jointIndices);
    const auto secondaryIndexEntry=*mapped.FindSection(BsxSectionType::jointIndices1);
    const auto secondaryWeightEntry=*mapped.FindSection(BsxSectionType::jointWeights1);
    const auto primaryIndexEntry=*mapped.FindSection(BsxSectionType::jointIndices);
    check(secondaryIndexEntry.elementCount==3&&secondaryIndexEntry.elementStride==sizeof(MeshJointIndices)&&
          secondaryWeightEntry.elementCount==3&&secondaryWeightEntry.elementStride==sizeof(MeshJointWeights),
          "secondary section count, stride, byte schema");
    // Move semantics preserve all section pointers and mapping ownership.
    MappedBsxAsset moved(std::move(mapped));
    check(!mapped.IsOpen()&&allStreams(moved,extended),"v3 move construction preserves mapping");
    mapped=std::move(moved);
    check(!moved.IsOpen()&&allStreams(mapped,extended),"v3 move assignment restores mapping");
    mapped.Close();

    const auto bytes=read(extendedPath);
    check(!bytes.empty()&&MappedBsxAsset::WriteFile(repeatPath.wstring(),extended,error)&&bytes==read(repeatPath),
          "v3 deterministic byte-identical writes");
    // Open separately constructed legacy assets, not only paired writer output.
    check(writeBytes(invalidPath,LegacyBytes(plain,false))&&mapped.Open(invalidPath.wstring(),error)&&
          mapped.Header()->version==kBsxVersion1,"independent v1 golden reader");
    mapped.Close();
    check(writeBytes(invalidPath,LegacyBytes(rich,true))&&mapped.Open(invalidPath.wstring(),error)&&
          mapped.Header()->version==kBsxVersion2&&same(mapped.JointWeights(),rich.jointWeights),
          "independent v2 golden reader");
    mapped.Close();
    const std::uint32_t payload[]{7,13,19};
    const BsxWriteSection custom{static_cast<BsxSectionType>(0x9001),2,payload,3,sizeof(std::uint32_t)};
    check(MappedBsxAsset::WriteFileWithSections(extraPath.wstring(),extended,std::span(&custom,1),error)&&
          MappedBsxAsset::WriteFileWithSections(repeatPath.wstring(),extended,std::span(&custom,1),error)&&
          read(extraPath)==read(repeatPath),"v3 deterministic extra-section writer");
    if(mapped.Open(extraPath.wstring(),error)) {
        const auto* entry=mapped.FindSection(custom.type);
        const auto* data=static_cast<const std::uint32_t*>(mapped.SectionData(entry));
        check(allStreams(mapped,extended)&&mapped.ExtensionDirectory()->entryCount==9&&entry&&entry->version==2&&
              data&&data[0]==7&&data[2]==19,"v3 custom section and sidecars coexist");
    }else check(false,"v3 extra sections readable");
    mapped.Close();

    auto invalid=extended;invalid.jointWeights1.pop_back();
    auto invalidOnly=extended;invalidOnly.jointWeights.clear();invalidOnly.jointIndices.clear();
    auto invalidSum=extended;invalidSum.jointWeights1[0][0]=.5f;
    const BsxWriteSection reserved{BsxSectionType::jointWeights1,1,payload,3,sizeof(std::uint32_t)};
    const BsxWriteSection hierarchy{BsxSectionType::blackMeshHeader,1,payload,3,sizeof(std::uint32_t)};
    const BsxWriteSection oversized{static_cast<BsxSectionType>(0x9002),1,payload,UINT32_MAX,UINT32_MAX};
    check(!MappedBsxAsset::WriteFile(extendedPath.wstring(),invalid,error)&&
          !MappedBsxAsset::WriteFile(extendedPath.wstring(),invalidOnly,error)&&
          !MappedBsxAsset::WriteFile(extendedPath.wstring(),invalidSum,error)&&
          !MappedBsxAsset::WriteFileWithSections(extendedPath.wstring(),plain,std::span(&reserved,1),error)&&
          !MappedBsxAsset::WriteFileWithSections(extendedPath.wstring(),extended,std::span(&hierarchy,1),error)&&
          !MappedBsxAsset::WriteFileWithSections(extendedPath.wstring(),extended,std::span(&oversized,1),error)&&
          read(extendedPath)==bytes,"failed validation, reserved/legacy sections and overflow preserve existing bytes");

    auto bad=[&](std::uint64_t offset,const auto& value,const char* label) {
        if(!writeBytes(invalidPath,bytes)||!overwrite(invalidPath,offset,value)) {check(false,label);return;}
        check(!mapped.Open(invalidPath.wstring(),error)&&!mapped.IsOpen()&&
              !mapped.JointIndices1()&&!mapped.JointWeights1(),label);
    };
    const auto badType=[&](BsxSectionEntry e,std::uint32_t type){e.type=type;return e;};
    bad(offsetof(BsxHeader,version),kBsxVersion2,"v2 header cannot masquerade v3 secondary sections");
    bad(offsetof(BsxHeader,version),99u,"unknown version rejected");
    bad(offsetof(BsxHeader,boundsMin),std::numeric_limits<float>::quiet_NaN(),"nonfinite bounds rejected");
    bad(offsetof(BsxHeader,boundsMax),-.5f,"undersized bounds rejected");
    bad(offsetof(BsxHeader,flags),0u,"v3 must have extension flag");
    bad(offsetof(BsxHeader,extensionDirectoryOffset),0u,"v3 must have extension directory");
    bad(secondaryIndexEntryOffset,badType(secondaryIndexEntry,0x9900u),"secondary weight without paired indices");
    bad(secondaryWeightEntryOffset,badType(secondaryWeightEntry,0x9901u),"secondary indices without weights");
    bad(primaryIndexEntryOffset,badType(primaryIndexEntry,0x9902u),"secondary pair without primary pair");
    auto malformed=secondaryWeightEntry;malformed.version=2;
    bad(secondaryWeightEntryOffset,malformed,"secondary schema version mismatch");
    malformed=secondaryWeightEntry;malformed.elementCount=2;malformed.sizeBytes=2u*malformed.elementStride;
    bad(secondaryWeightEntryOffset,malformed,"secondary element count mismatch");
    malformed=secondaryWeightEntry;malformed.elementStride=4;malformed.sizeBytes=12;
    bad(secondaryWeightEntryOffset,malformed,"secondary element stride mismatch");
    malformed=secondaryWeightEntry;malformed.offset=secondaryIndexEntry.offset;
    bad(secondaryWeightEntryOffset,malformed,"overlapping secondary section rejected");
    bad(secondaryWeightEntryOffset,badType(secondaryWeightEntry,static_cast<std::uint32_t>(BsxSectionType::jointIndices1)),
        "duplicate secondary section rejected");
    bad(secondaryWeightEntry.offset,-.125f,"negative secondary weight rejected");
    bad(secondaryWeightEntry.offset,std::numeric_limits<float>::quiet_NaN(),"NaN secondary weight rejected");
    bad(secondaryWeightEntry.offset,1.125f,"secondary weight above one rejected");
    bad(secondaryWeightEntry.offset,.01f,"joint sum across both pairs enforced");
    bad(directoryOffset+offsetof(BsxExtensionDirectoryHeader,entryCount),1025u,"extension directory budget enforced");
    bad(vertexOffset,std::numeric_limits<float>::quiet_NaN(),"valid metadata still rejects nonfinite vertex");
    bad(indexOffset,3u,"valid metadata still rejects out-of-range index");
    // When both metadata and content are invalid, reject the cheap structural
    // failure before touching potentially large vertex/index streams.
    check(writeBytes(invalidPath,bytes)&&
          overwrite(invalidPath,vertexOffset,std::numeric_limits<float>::quiet_NaN())&&
          overwrite(invalidPath,directoryOffset+offsetof(BsxExtensionDirectoryHeader,entryCount),1025u)&&
          !mapped.Open(invalidPath.wstring(),error)&&!mapped.IsOpen()&&
          error=="MappedBsxAsset: invalid extension directory header",
          "invalid extension directory rejected before vertex scan");
    auto misaligned=secondaryWeightEntry;misaligned.offset+=1;
    check(writeBytes(invalidPath,bytes)&&overwrite(invalidPath,indexOffset,3u)&&
          overwrite(invalidPath,secondaryWeightEntryOffset,misaligned)&&
          !mapped.Open(invalidPath.wstring(),error)&&!mapped.IsOpen()&&
          error=="MappedBsxAsset: invalid extension section range",
          "invalid extension range rejected before index scan");
    // Truncate within a real payload, not merely trailing alignment padding.
    auto truncated=bytes;truncated.resize(static_cast<std::size_t>(secondaryWeightEntry.offset+secondaryWeightEntry.sizeBytes-1u));
    check(writeBytes(invalidPath,truncated)&&!mapped.Open(invalidPath.wstring(),error)&&!mapped.IsOpen(),
          "truncated secondary payload rejected");

    // Existing read mapping cannot be corrupted by replacing its path.
    if(!mapped.Open(extendedPath.wstring(),error)){std::cerr<<error<<'\n';return EXIT_FAILURE;}
    const bool replaced=MappedBsxAsset::WriteFile(extendedPath.wstring(),plain,error);
#if defined(_WIN32)
    check(!replaced&&allStreams(mapped,extended)&&read(extendedPath)==bytes,
          "Win32 mapped target blocks replace and leaves original intact");
#else
    check(replaced&&allStreams(mapped,extended),
          "POSIX atomic replacement retains old mapped inode until close");
    MappedBsxAsset newMapping;
    check(newMapping.Open(extendedPath.wstring(),error)&&newMapping.Header()->version==kBsxVersion1,
          "POSIX new reader sees committed replacement");
#endif
    mapped.Close();
    check(MappedBsxAsset::WriteFile(extendedPath.wstring(),extended,error)&&read(extendedPath)==bytes,
          "after old mapping closes v3 atomic write deterministic");

    // Ordinary large caller-owned extension remains available via a zero-copy
    // borrow but is not needed by generic base/attribute validation.
    {
        const auto hintPath=temp.path/"large-extension.bsx";
        const std::vector<std::uint8_t> payload(1024u*1024u,0x5au);
        const BsxWriteSection extra{static_cast<BsxSectionType>(0x9003u),1u,
                                    payload.data(),static_cast<std::uint32_t>(payload.size()),1u};
        check(MappedBsxAsset::WriteFileWithSections(hintPath.wstring(),extended,
                  std::span(&extra,1),error),"large valid extension asset writes");
        if(!mapped.Open(hintPath.wstring(),error))return EXIT_FAILURE;
        const auto bytesOnDisk=fs::file_size(hintPath);
        const auto* entry=mapped.FindSection(extra.type);
        const auto* custom=static_cast<const std::uint8_t*>(mapped.SectionData(entry));
        check(allStreams(mapped,extended)&&entry&&entry->sizeBytes==payload.size()&&
              custom&&custom[0]==0x5au&&custom[payload.size()-1u]==0x5au,
              "valid extension still available through borrowed mapping");
        const auto logical=mapped.ValidationHintLogicalBytesV1();
        check(logical==288u&&bytesOnDisk>payload.size(),
              "v3 validation hints exclude large unscanned extension");
        MappedBsxAsset moved(std::move(mapped));
        check(mapped.ValidationHintLogicalBytesV1()==0u&&
              moved.ValidationHintLogicalBytesV1()==logical,
              "validation hint accounting follows mapping move");
        mapped=std::move(moved);
        check(moved.ValidationHintLogicalBytesV1()==0u&&
              mapped.ValidationHintLogicalBytesV1()==logical,
              "validation hint accounting follows move assignment");
        mapped.Close();
        std::cout<<"BSX logical validation hints "<<logical<<"/"<<bytesOnDisk
                 <<" file bytes (not physical I/O)\n";
    }

    // A Unicode filepath is explicitly supported by the wide-path API, even
    // if Linux's process locale is set to the C locale.
    const std::wstring unicodePath=temp.path.wstring()+L"/bsx-\u062a\u0633\u062a.bsx";
    check(MappedBsxAsset::WriteFile(unicodePath,extended,error)&&mapped.Open(unicodePath,error)&&
          allStreams(mapped,extended),"Unicode pathname round trip");
    mapped.Close();
    for(const auto& item:fs::directory_iterator(temp.path))
        check(item.path().filename().u8string().find(u8".bsx-tmp-")==std::u8string::npos,"no stale temp sibling");

    std::cout<<(failures?"BSX asset tests FAILED\n":
        "BSX v1/v2 compatibility, v3 eight influence exact/atomic round trips, malformed inputs and portable mapping PASS\n");
    return failures?EXIT_FAILURE:EXIT_SUCCESS;
}
