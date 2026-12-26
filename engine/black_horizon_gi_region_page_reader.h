#pragma once
#include "black_horizon_gi_diagnostics.h"
#include "black_horizon_gi_region_paging.h"
#include <filesystem>
#include <fstream>
#include <future>
#include <chrono>
namespace black::horizon {
// Trusted offline page files, little-endian uint32 packed ABI. File worker
// performs no RHI or Scene access; only fully validated owned assets cross
// the thread boundary. The application supplies authoritative visible cells.
struct GiRegionPageFileV1 {
    GiRegionPageMetaV1 meta;
    std::filesystem::path snapshotPath,tablePath;
    std::uint64_t snapshotBytes=0,tableBytes=0;
    std::vector<unsigned> groupMap;
};
struct GiRegionPageReadV1 {
    std::vector<unsigned> ids;
    std::vector<GiRegionAssetV1> assets;
    std::uint64_t bytes=0;
    double readMs=0;
    bool ok=false;
};
class GiRegionPageReaderV1 {
    std::future<GiRegionPageReadV1> pending_;
    static bool ReadWords(const std::filesystem::path& path,std::uint64_t bytes,std::vector<unsigned>& out){
        static_assert(std::endian::native==std::endian::little&&sizeof(unsigned)==4);
        if(!bytes||bytes%4||bytes>128ull*1024*1024)return false;
        std::ifstream f(path,std::ios::binary|std::ios::ate);
        if(!f||f.tellg()!=static_cast<std::streamoff>(bytes))return false;
        std::vector<unsigned> next(std::size_t(bytes/4));f.seekg(0);
        if(!f.read(reinterpret_cast<char*>(next.data()),static_cast<std::streamsize>(bytes))||f.peek()!=EOF)return false;
        out=std::move(next);return true;
    }
public:
    bool Busy()const noexcept{return pending_.valid();}
    bool Start(std::span<const GiRegionPageFileV1> catalog,std::span<const unsigned> requested,
        unsigned groups,std::uint64_t byteBudget) noexcept{
        if(Busy()||requested.empty()||requested.size()>8||!byteBudget||byteBudget>256ull*1024*1024||
           groups<1||groups>7)return false;
        try{
            std::vector<GiRegionPageFileV1> files;std::uint64_t bytes=0;
            for(unsigned id:requested){
                if(!id||std::any_of(files.begin(),files.end(),[&](auto& f){return f.meta.id==id;}))return false;
                const auto f=std::find_if(catalog.begin(),catalog.end(),[&](auto& x){return x.meta.id==id;});
                if(f==catalog.end()||std::count_if(catalog.begin(),catalog.end(),[&](auto& x){return x.meta.id==id;})!=1||
                   !f->snapshotBytes||!f->tableBytes||f->snapshotBytes%4||f->tableBytes%4||
                   f->snapshotBytes>byteBudget-bytes||f->tableBytes>byteBudget-bytes-f->snapshotBytes||
                   f->meta.assetBytes!=f->snapshotBytes+f->tableBytes)return false;
                bytes+=f->snapshotBytes+f->tableBytes;files.push_back(*f);
            }
            pending_=std::async(std::launch::async,[files=std::move(files),groups,bytes](){
                GiRegionPageReadV1 result;const auto start=std::chrono::steady_clock::now();
                try{
                    for(const auto& f:files){
                        GiRegionAssetV1 a;a.groupMap=f.groupMap;
                        if(!ReadWords(f.snapshotPath,f.snapshotBytes,a.snapshot)||!ReadWords(f.tablePath,f.tableBytes,a.table))return result;
                        GiRegionLayoutV1 l;
                        if(!InspectGiRegionV1(a.snapshot,a.table,l)||l.charts!=f.meta.charts||l.receivers!=f.meta.receivers)return result;
                        result.ids.push_back(f.meta.id);result.assets.push_back(std::move(a));
                    }
                    GiRegionAtlasLayoutV1 atlas;
                    if(!BuildGiRegionAtlasV1(result.assets,groups,atlas,true))return result;
                    result.bytes=bytes;result.readMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();result.ok=true;
                }catch(...){ReportGiCaughtExceptionV1("region_page_reader", "read worker");}
                return result;
            });
            return true;
        }catch(...){ReportGiCaughtExceptionV1("region_page_reader", __func__);return false;}
    }
    // -1 rejected, 0 not ready, 1 complete; failure leaves output unchanged.
    int Poll(GiRegionPageReadV1& out) noexcept{
        if(!Busy()||pending_.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return 0;
        try{auto next=pending_.get();if(!next.ok)return -1;out=std::move(next);return 1;}catch(...){ReportGiCaughtExceptionV1("region_page_reader", __func__);return -1;}
    }
};
}
