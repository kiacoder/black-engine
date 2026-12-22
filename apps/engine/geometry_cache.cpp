#include "geometry_cache.h"
#include "asset_import.h"
#ifdef BLACK_ENGINE_HAS_ALEMBIC
#include "alembic_import.h"
#endif
#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <set>
#include <string_view>
namespace {
using namespace black;
namespace fs=std::filesystem;
bool ParseTime(std::string_view text,double& result){
    const auto parsed=std::from_chars(text.data(),text.data()+text.size(),result,std::chars_format::general);
    return parsed.ec==std::errc{}&&parsed.ptr==text.data()+text.size()&&std::isfinite(result);
}
bool Basename(std::string_view raw){
    if(raw.size()<5||raw.size()>100||!raw.ends_with(".glb"))return false;
    for(char c:raw)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'))return false;
    return raw[0]!='.'&&raw.find("..")==std::string_view::npos;
}
int PackManifest(const fs::path& list,const fs::path& output){
    if(fs::exists(output)){std::cerr<<"Refusing to overwrite cache output\n";return 1;}
    if(fs::file_size(list)>1024u*1024u){std::cerr<<"Sample manifest too large\n";return 1;}
    const auto parent=fs::canonical(fs::absolute(list).parent_path());
    std::ifstream in(list,std::ios::binary);
    std::string line,error;
    auto read=[&](){if(!std::getline(in,line))return false;if(!line.empty()&&line.back()=='\r')line.pop_back();return true;};
    if(!read()||line!="BLACK_GEOMETRY_CACHE_V1"||!read()){std::cerr<<"Invalid cache sample manifest\n";return 1;}
    GeometryCacheOriginV1 origin;
    if(line=="explicit")origin=GeometryCacheOriginV1::ExplicitSamples;
    else if(line=="usd-bridge")origin=GeometryCacheOriginV1::OpenUsdSdkBridge;
    else if(line=="alembic-bridge")origin=GeometryCacheOriginV1::AlembicBridge;
    else {std::cerr<<"Invalid bridge origin\n";return 1;}
    GeometryCacheBuilderV1 builder(origin);
    std::set<std::string> seen;
    while(read()){
        const auto sep=line.find('\t');double seconds=0;
        if(sep==std::string::npos||!ParseTime(std::string_view(line).substr(0,sep),seconds)||
           !Basename(std::string_view(line).substr(sep+1))){
            std::cerr<<"Malformed cache sample manifest line\n";return 1;
        }
        auto name=line.substr(sep+1);for(auto& ch:name)if(ch>='A'&&ch<='Z')ch=static_cast<char>(ch+'a'-'A');
        if(!seen.insert(name).second){std::cerr<<"Duplicate sample path\n";return 1;}
        const auto entry=parent/fs::path(line.substr(sep+1));
        if(fs::is_symlink(fs::symlink_status(entry))||!fs::is_regular_file(entry)||
           fs::canonical(entry).parent_path()!=parent){std::cerr<<"Unsafe or missing sample path\n";return 1;}
        std::vector<ImportedStaticPart> parts;
        if(!ImportStaticAssetParts(entry.wstring(),parts,error)||!builder.Append(seconds,parts,error)){
            std::cerr<<"Cache sample refused: "<<error<<'\n';return 1;
        }
    }
    if(!in.eof()||!builder.Count()||fs::exists(output)||!builder.Save(output,error)){
        std::cerr<<"Cache output failed: "<<error<<'\n';return 1;
    }
    std::cout<<"Cooked "<<builder.Count()<<" samples into self-contained .bgcache\n";return 0;
}
int Inspect(const fs::path& path,bool play) {
    GeometryCacheSourceV1 src;std::string error;
    if(!src.Load(path,error)){std::cerr<<error<<'\n';return 1;}
    const auto& samples=src.Samples();
    std::cout<<std::setprecision(17)<<"Geometry cache V1 | "<<GeometryCacheOriginNameV1(src.Origin())<<'\n'
        <<"Sampling: exact authored sample / previous sample hold\nSamples: "<<samples.size()
        <<"\nStart seconds: "<<samples.front().seconds<<"\nEnd seconds: "<<samples.back().seconds<<'\n';
    for(std::size_t i=0;i<samples.size();++i){
        const auto& s=samples[i];
        if(!play&&i!=0&&i!=samples.size()-1&&i!=samples.size()/2)continue;
        std::cout<<"Sample "<<i<<" t="<<s.seconds<<" parts="<<s.partCount<<" vertices="<<s.vertexCount<<" triangles="<<s.triangleCount<<'\n';
        if(play){
            std::vector<ImportedStaticPart> parts;
            if(!src.SampleFrame(i,parts,error)){std::cerr<<error<<'\n';return 1;}
            std::uint64_t hash=14695981039346656037ull;
            for(const auto& p:parts)for(const auto& v:p.mesh.vertices)for(float q:v.position){
                const auto bits=std::bit_cast<std::uint32_t>(q);
                for(unsigned j=0;j<4;++j){hash^=(bits>>(j*8u))&255u;hash*=1099511628211ull;}
            }
            std::cout<<"Geometry position hash: "<<hash<<'\n';
        }
    }
    if(play)std::cout<<"SELF_CONTAINED_GEOMETRY_CACHE_PLAYBACK PASS (CPU, no graphics claim)\n";
    return 0;
}
int SampleAt(const fs::path& path,double seconds,bool interpolate) {
    GeometryCacheSourceV1 src;std::string error;
    if(!src.Load(path,error)){std::cerr<<error<<'\n';return 1;}
    std::vector<ImportedStaticPart> parts;
    auto mode=GeometryCacheInterpolationV1::ExactAuthored;
    const bool ok=interpolate?src.SampleInterpolated(seconds,parts,mode,error):src.Sample(seconds,parts,error);
    if(!ok){std::cerr<<error<<'\n';return 1;}
    std::cout<<std::setprecision(17)<<"Sample seconds: "<<seconds<<'\n'<<
        "Result: "<<(interpolate?GeometryCacheInterpolationNameV1(mode):"authored-previous-hold")<<'\n';
    for(const auto& part:parts){
        std::array<float,3> lo= {part.mesh.vertices[0].position[0],part.mesh.vertices[0].position[1],
                                  part.mesh.vertices[0].position[2]},hi=lo;
        for(const auto& v:part.mesh.vertices)for(unsigned j=0;j<3;++j) {
            lo[j]=(std::min)(lo[j],v.position[j]);hi[j]=(std::max)(hi[j],v.position[j]);
        }
        std::cout<<"Part "<<part.name<<" vertices="<<part.mesh.vertices.size()<<" triangles="<<part.mesh.indices.size()/3u
            <<" low="<<lo[0]<<','<<lo[1]<<','<<lo[2]<<" high="<<hi[0]<<','<<hi[1]<<','<<hi[2]<<'\n';
    }
    return 0;
}
#ifdef BLACK_ENGINE_HAS_ALEMBIC
int CookAlembic(const fs::path& input,const fs::path& output,const AlembicImportOptions& options) {
    if(fs::exists(output)){std::cerr<<"Refusing to overwrite cache output\n";return 1;}
    std::string error;AlembicClipReadStats stats;
    GeometryCacheBuilderV1 builder(GeometryCacheOriginV1::AlembicNative);
    if(!ForEachAlembicSample(input.wstring(),[&](double t,std::span<const ImportedStaticPart> parts,std::string& why){
        return builder.Append(t,parts,why);
    },stats,error,options)){
        std::cerr<<error<<'\n';return 1;
    }
    if(fs::exists(output)||!builder.Save(output,error)){std::cerr<<error<<'\n';return 1;}
    std::cout<<"Cooked native Alembic "<<builder.Count()<<" authored samples\n"
        <<"Native archive opens: "<<stats.archiveOpens<<"; schedule scans: "<<stats.scheduleScans
        <<"; delivered samples: "<<stats.deliveredSamples<<"; peak decoded vertices: "<<stats.peakSampleVertices
        <<"; peak decoded indices: "<<stats.peakSampleIndices<<'\n';return 0;

}
int InspectAlembic(const fs::path& input) {
    AlembicClipInfo info;std::string error;
    if(!InspectAlembicArchive(input.wstring(),info,error)){std::cerr<<error<<'\n';return 1;}
    std::cout<<std::setprecision(17)<<"Native Alembic Ogawa sample count: "<<info.sampleTimesSeconds.size()
        <<"\nStart seconds: "<<info.startSeconds<<"\nEnd seconds: "<<info.endSeconds<<'\n';
    for(auto time:info.sampleTimesSeconds)std::cout<<"sample t="<<time<<'\n';
    return 0;
}
#endif
template<class C> bool Eq(const C* value,const char* expected){
    std::basic_string_view<C> v(value);std::size_t i=0;
    for(;expected[i];++i)if(i>=v.size()||v[i]!=static_cast<C>(expected[i]))return false;
    return i==v.size();
}
template<class C> int Run(int argc,C** argv){
    try{
        if(argc==4&&Eq(argv[1],"pack"))return PackManifest(fs::path(argv[2]),fs::path(argv[3]));
#ifdef BLACK_ENGINE_HAS_ALEMBIC
        if(argc==3&&Eq(argv[1],"alembic-inspect"))return InspectAlembic(fs::path(argv[2]));
        if(argc>=4&&Eq(argv[1],"alembic-cook")){
            AlembicImportOptions options;
            for(int i=4;i<argc;++i){
                if(Eq(argv[i],"--up")&&i+1<argc){
                    ++i;if(Eq(argv[i],"y"))options.sourceUp=AlembicSourceUp::y;
                    else if(Eq(argv[i],"z"))options.sourceUp=AlembicSourceUp::z;else return 2;
                }else if(Eq(argv[i],"--face-order")&&i+1<argc){
                    ++i;if(Eq(argv[i],"cw"))options.clockwiseFaces=true;
                    else if(Eq(argv[i],"ccw"))options.clockwiseFaces=false;else return 2;
                }else if(Eq(argv[i],"--meters-per-unit")&&i+1<argc){
                    ++i;std::string number;
                    for(const auto ch:std::basic_string_view<C>(argv[i])){
                        if(ch<static_cast<C>(0)||ch>static_cast<C>(127))return 2;
                        number.push_back(static_cast<char>(ch));
                    }
                    if(!ParseTime(number,options.metersPerUnit)||options.metersPerUnit<=0)return 2;
                }else return 2;
            }
            return CookAlembic(fs::path(argv[2]),fs::path(argv[3]),options);
        }
#else
        if((argc>=4&&Eq(argv[1],"alembic-cook"))||(argc==3&&Eq(argv[1],"alembic-inspect"))){std::cerr<<"Native Alembic SDK not enabled in this build\n";return 2;}
#endif
        if((argc==4||argc==5)&&Eq(argv[1],"sample")){
            if(argc==5&&!Eq(argv[4],"--interpolate"))return 2;
            std::string number;
            for(const auto ch:std::basic_string_view<C>(argv[3])){
                if(ch<static_cast<C>(0)||ch>static_cast<C>(127))return 2;
                number.push_back(static_cast<char>(ch));
            }
            double seconds=0;
            if(!ParseTime(number,seconds))return 2;
            return SampleAt(fs::path(argv[2]),seconds,argc==5);
        }
        if(argc==3&&Eq(argv[1],"inspect"))return Inspect(fs::path(argv[2]),false);
        if(argc==3&&Eq(argv[1],"play"))return Inspect(fs::path(argv[2]),true);
        std::cerr<<"Usage: black_geometry_cache pack sequence.tsv output.bgcache | alembic-cook input.abc output.bgcache [--meters-per-unit N --up y|z --face-order cw|ccw] | alembic-inspect input.abc | inspect input.bgcache | play input.bgcache | sample input.bgcache seconds [--interpolate]\n";
        return 2;
    } catch(const std::exception& e){std::cerr<<"Cache command failed: "<<e.what()<<'\n';return 1;}
}
}
#ifdef _WIN32
int wmain(int argc,wchar_t** argv){return Run(argc,argv);}
#else
int main(int argc,char** argv){return Run(argc,argv);}
#endif
