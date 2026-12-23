#include "geometry_cache.h"
#include "frame_benchmark.h"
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
#include <limits>
#include <optional>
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
void PrintStreamingStats(const GeometryCacheSourceV1& source){
    if(!source.IsStreaming())return;
    const auto s=source.StreamingStats();
    std::cout<<"STREAM_STATS file_bytes="<<s.fileBytes<<" max_frame_bytes="<<s.maxFrameBytes
        <<" largest_frame_bytes="<<s.largestFrameBytes<<" peak_encoded_frame_buffer_bytes="<<s.peakFrameBufferBytes
        <<" peak_codec_input_copy_bytes="<<s.peakCodecInputCopyBytes<<" retained_encoded_frame_bytes="<<s.retainedFrameBufferBytes
        <<" validation_bytes_read="<<s.validationBytesRead<<" range_reads="<<s.rangeReads
        <<" range_bytes_read="<<s.rangeBytesRead<<" encoded_frame_cache_hits="<<s.encodedFrameCacheHits<<'\n';
}
int Inspect(const fs::path& path,bool play,bool streaming=false,GeometryCacheStreamingOptionsV1 options={}) {
    GeometryCacheSourceV1 src;std::string error;
    if(!(streaming?src.LoadStreaming(path,error,options):src.Load(path,error))){std::cerr<<error<<'\n';return 1;}
    const auto& samples=src.Samples();
    std::cout<<std::setprecision(17)<<"Geometry cache V"<<src.WireVersion()<<" | "<<GeometryCacheOriginNameV1(src.Origin())<<'\n'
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
    PrintStreamingStats(src);return 0;
}
int PrintSampleAt(const GeometryCacheSourceV1& src,double seconds,bool interpolate) {
    std::string error;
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
int SampleAt(const fs::path& path,double seconds,bool interpolate,bool streaming=false){
    GeometryCacheSourceV1 source;std::string error;
    if(!(streaming?source.LoadStreaming(path,error):source.Load(path,error))){std::cerr<<error<<'\n';return 1;}
    const int result=PrintSampleAt(source,seconds,interpolate);
    if(!result)PrintStreamingStats(source);
    return result;
}
int StreamSeek(const fs::path& path,std::span<const double> times,bool interpolate){
    GeometryCacheSourceV1 source;std::string error;
    if(!source.LoadStreaming(path,error)){std::cerr<<error<<'\n';return 1;}
    for(const double time:times)if(PrintSampleAt(source,time,interpolate))return 1;
    PrintStreamingStats(source);return 0;
}
// Stable diagnostic receipt from decoded native cooked bytes, not bridge
// metadata. FNV-1a is a reproducibility checksum, not a security primitive.
constexpr std::uint64_t ReceiptHashStart=14695981039346656037ull;
void ReceiptHashByte(std::uint64_t& hash,std::uint8_t b){hash^=b;hash*=1099511628211ull;}
void ReceiptHashFloat(std::uint64_t& hash,float x){
    const auto bits=std::bit_cast<std::uint32_t>(x);
    for(unsigned j=0;j<4;++j)ReceiptHashByte(hash,static_cast<std::uint8_t>(bits>>(j*8u)));
}
void JsonHash(std::ostream& out,std::uint64_t hash){
    out<<'"'<<std::hex<<std::setw(16)<<std::setfill('0')<<hash<<std::dec<<std::setfill(' ')<<'"';
}
void JsonBytesName(std::ostream& out,std::string_view value){
    // Part identity is arbitrary bounded bytes. Escape non-ASCII bytes as
    // U+00XX, so a malformed/non-UTF-8 part name cannot break JSON framing.
    constexpr char hex[]="0123456789abcdef";
    out<<'"';
    for(const char c:value){
        const auto b=static_cast<unsigned char>(c);
        if(b=='"'||b=='\\')out<<'\\'<<c;
        else if(b<32u||b>=127u)out<<"\\u00"<<hex[b>>4u]<<hex[b&15u];
        else out<<c;
    }
    out<<'"';
}
template<class T> void JsonArray(std::ostream& out,const T& a){
    out<<'[';
    bool first=true;
    for(const auto& v:a){if(!first)out<<',';first=false;out<<v;}
    out<<']';
}
template<class T> void JsonVertexStream(std::ostream& out,const std::vector<T>& stream){
    std::uint64_t hash=ReceiptHashStart;
    for(const auto& row:stream)for(float x:row)ReceiptHashFloat(hash,x);
    out<<"{\"count\":"<<stream.size()<<",\"fnv1a64_le_f32\":";
    JsonHash(out,hash);out<<",\"values\":";
    if(stream.size()>16u)out<<"null";
    else {
        out<<'[';
        for(std::size_t i=0;i<stream.size();++i){if(i)out<<',';JsonArray(out,stream[i]);}
        out<<']';
    }
    out<<'}';
}
const char* AddressName(horizon::TextureAddressV1 mode) {
    return mode==horizon::TextureAddressV1::Repeat?"repeat":"clamp";
}
void JsonImage(std::ostream& out,const horizon::MaterialImageRgba8V1& image,
    horizon::TextureAddressV1 u,horizon::TextureAddressV1 v,const char* channelSemantics) {
    std::uint64_t hash=ReceiptHashStart;
    for(auto byte:image.rgba)ReceiptHashByte(hash,byte);
    out<<"{\"width\":"<<image.width<<",\"height\":"<<image.height
        <<",\"encoding\":\""<<(image.encoding==horizon::ColorEncodingV1::SRGB?"srgb":"linear")
        <<"\",\"wrap_u\":\""<<AddressName(u)<<"\",\"wrap_v\":\""<<AddressName(v)
        <<"\",\"channels\":\""<<channelSemantics<<"\",\"rgba_byte_count\":"<<image.rgba.size()
        <<",\"rgba_fnv1a64\":";
    JsonHash(out,hash);
    out<<",\"rgba8\":";
    if(image.rgba.size()>64u)out<<"null";
    else {
        out<<'[';
        for(std::size_t i=0;i<image.rgba.size();++i){if(i)out<<',';out<<unsigned(image.rgba[i]);}
        out<<']';
    }
    out<<'}';
}
const char* AlphaName(horizon::AlphaModeV1 a) {
    switch(a){case horizon::AlphaModeV1::Opaque:return "opaque";case horizon::AlphaModeV1::Mask:return "mask";
        case horizon::AlphaModeV1::Blend:return "blend";}
    return "invalid";
}
void JsonMaterial(std::ostream& out,const horizon::MaterialAssetV1& m){
    out<<"{\"base_color_factor\":";JsonArray(out,m.baseColorFactor);
    out<<",\"metallic_factor\":"<<m.metallicFactor<<",\"roughness_factor\":"<<m.roughnessFactor
       <<",\"normal_scale\":"<<m.normalScale<<",\"emissive_factor\":";
    JsonArray(out,m.emissiveFactor);
    out<<",\"alpha_mode\":\""<<AlphaName(m.alphaMode)<<"\",\"alpha_cutoff\":"<<m.alphaCutoff
       <<",\"double_sided\":"<<(m.doubleSided?"true":"false")
       <<",\"baked_vertex_occlusion\":"<<(m.bakedVertexOcclusionV1?"true":"false")
       <<",\"native_thin_glass\":"<<(m.nativeThinGlassV1?"true":"false")
       <<",\"native_packed_terrain_detail\":"<<(m.nativePackedTerrainDetailV1?"true":"false")
       <<",\"native_packed_terrain_normal\":"<<(m.nativePackedTerrainNormalV1?"true":"false")
       <<",\"native_packed_terrain_portable_filter\":"<<(m.nativePackedTerrainPortableFilterV1?"true":"false")
       <<",\"native_packed_terrain_adaptive_filter\":"<<(m.nativePackedTerrainAdaptiveFilterV1?"true":"false");
    out<<",\"base_color\":";JsonImage(out,m.baseColor,m.wrapU,m.wrapV,"rgb=base_color,a=coverage");
    out<<",\"metallic_roughness\":";JsonImage(out,m.metallicRoughness,m.metallicRoughnessWrapU,m.metallicRoughnessWrapV,"g=roughness,b=metallic");
    out<<",\"normal\":";JsonImage(out,m.normalMap,m.normalWrapU,m.normalWrapV,"rgb=tangent_normal");
    out<<",\"emissive\":";JsonImage(out,m.emissive,m.emissiveWrapU,m.emissiveWrapV,"rgb=emissive");
    out<<'}';
}
int Materials(const fs::path& path,std::size_t frame,std::optional<std::size_t> onlyPart) {
    GeometryCacheSourceV1 src;std::string error;std::vector<ImportedStaticPart> parts;
    if(!src.Load(path,error)||!src.SampleFrame(frame,parts,error)){std::cerr<<error<<'\n';return 1;}
    // Bound the text report separately from the checked binary cache budget.
    // Large scenes require selecting a part to avoid unbounded diagnostic output.
    constexpr std::size_t maxReportParts=64;
    if((onlyPart&&*onlyPart>=parts.size())||(!onlyPart&&parts.size()>maxReportParts)){
        std::cerr<<"Material receipt part out of bounds; select one part index for large scenes\n";return 1;
    }
    auto& out=std::cout;
    out<<std::setprecision(std::numeric_limits<float>::max_digits10)
       <<"{\"schema\":\"black.geometry-cache.material-receipt.v1\",\"frame_index\":"<<frame
       <<",\"part_count\":"<<parts.size()<<",\"name_encoding\":\"byte-escaped\",\"parts\":[";
    const std::size_t first=onlyPart?*onlyPart:0,end=onlyPart?first+1:parts.size();
    for(std::size_t i=first;i<end;++i){
        if(i!=first)out<<',';
        const auto& p=parts[i];const auto& m=p.mesh;
        out<<"{\"part_index\":"<<i<<",\"name\":";JsonBytesName(out,p.name);
        out<<",\"vertices\":"<<m.vertices.size()<<",\"triangles\":"<<m.indices.size()/3u
           <<",\"pbr_metallic\":"<<m.pbrMetallic<<",\"pbr_roughness\":"<<m.pbrRoughness
           <<",\"uv0\":";JsonVertexStream(out,m.texcoords0);
        out<<",\"normals\":";JsonVertexStream(out,m.normals);
        out<<",\"tangents\":";JsonVertexStream(out,m.tangents);
        out<<",\"material\":";
        if(m.material)JsonMaterial(out,*m.material);else out<<"null";
        out<<'}';
    }
    out<<"]}\n";return 0;
}
template<class C> bool ParseIndex(const C* value,std::size_t& out){
    std::string number;
    for(const auto ch:std::basic_string_view<C>(value)){
        if(ch<static_cast<C>('0')||ch>static_cast<C>('9')||number.size()>=20u)return false;
        number.push_back(static_cast<char>(ch));
    }
    const auto parsed=std::from_chars(number.data(),number.data()+number.size(),out);
    return parsed.ec==std::errc{}&&parsed.ptr==number.data()+number.size();
}
#ifdef BLACK_ENGINE_HAS_ALEMBIC
int CookAlembic(const fs::path& input,const fs::path& output,const AlembicImportOptions& options) {
    if(fs::exists(output)){std::cerr<<"Refusing to overwrite cache output\n";return 1;}
    std::string error;AlembicClipReadStats stats;
    GeometryCacheBuilderV1 builder(GeometryCacheOriginV1::AlembicNative,GeometryCacheEmptyPolicyV1::AllowVisibilityV2);
    if(!ForEachAlembicSample(input.wstring(),[&](double t,std::span<const ImportedStaticPart> parts,std::string& why){
        return builder.Append(t,parts,why);
    },stats,error,options)){
        std::cerr<<error<<'\n';return 1;
    }
    if(fs::exists(output)||!builder.Save(output,error)){std::cerr<<error<<'\n';return 1;}
    std::cout<<"Cooked native Alembic "<<builder.Count()<<" authored samples\n"
        <<"Native archive opens: "<<stats.archiveOpens<<"; schedule scans: "<<stats.scheduleScans
        <<"; delivered samples: "<<stats.deliveredSamples<<"; peak decoded vertices: "<<stats.peakSampleVertices
        <<"; peak decoded indices: "<<stats.peakSampleIndices<<"; source array elements: "<<stats.sourceArrayElements<<'\n';return 0;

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
int Benchmark(const fs::path& input,unsigned count,bool stream) {
    using namespace frame_benchmark;
    GeometryCacheSourceV1 src;std::string error;
    const auto start=Clock::now();
    if(!(stream?src.LoadStreaming(input,error):src.Load(input,error))){std::cerr<<error<<'\n';return 1;}
    const double load=Ms(start,Clock::now());
    const auto& frames=src.Samples();
    if(frames.empty())return 1;
    std::vector<double> times;times.reserve(count);
    std::uint64_t totalVertices=0;
    for(unsigned i=0;i<30+count;++i){
        std::vector<ImportedStaticPart> parts;
        const auto index=std::size_t(i)%frames.size();
        const auto a=Clock::now();
        if(!src.SampleFrame(index,parts,error)){std::cerr<<error<<'\n';return 1;}
        const auto b=Clock::now();
        if(parts.size()!=frames[index].partCount)return 1;
        if(i>=30){times.push_back(Ms(a,b));totalVertices+=frames[index].vertexCount;}
    }
    Report("cpu_sample",times);
    const auto stats=src.StreamingStats();
    std::cout<<"CACHE_BENCHMARK PASS frames="<<count<<" warmup=30 authored_frames="<<frames.size()
        <<" stream="<<stream<<" load_ms="<<load<<" vertices_sampled="<<totalVertices
        <<" peak_encoded_frame_bytes="<<stats.peakFrameBufferBytes<<'\n';
    return 0;
}
template<class C> int Run(int argc,C** argv){
    try{
        if((argc==4||argc==5)&&Eq(argv[1],"benchmark")){
            unsigned count=0;if(!frame_benchmark::ParseCount(std::basic_string_view<C>(argv[3]),count))return 2;
            if(argc==5&&!Eq(argv[4],"--stream"))return 2;
            return Benchmark(fs::path(argv[2]),count,argc==5);
        }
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
        if(argc>=4&&argc<=6&&Eq(argv[1],"sample")){
            bool interpolate=false,streaming=false;
            for(int i=4;i<argc;++i){
                if(Eq(argv[i],"--interpolate")&&!interpolate)interpolate=true;
                else if(Eq(argv[i],"--stream")&&!streaming)streaming=true;
                else return 2;
            }
            std::string number;
            for(const auto ch:std::basic_string_view<C>(argv[3])){
                if(ch<static_cast<C>(0)||ch>static_cast<C>(127))return 2;
                number.push_back(static_cast<char>(ch));
            }
            double seconds=0;
            if(!ParseTime(number,seconds))return 2;
            return SampleAt(fs::path(argv[2]),seconds,interpolate,streaming);
        }
        if(argc>=4&&Eq(argv[1],"stream-seek")){
            if(argc>4099)return 2;
            bool interpolate=false;std::vector<double> times;
            for(int i=3;i<argc;++i){
                if(Eq(argv[i],"--interpolate")&&!interpolate){interpolate=true;continue;}
                std::string number;
                for(const auto ch:std::basic_string_view<C>(argv[i])){
                    if(ch<static_cast<C>(0)||ch>static_cast<C>(127)||number.size()>=64u)return 2;
                    number.push_back(static_cast<char>(ch));
                }
                double t=0;if(!ParseTime(number,t))return 2;
                times.push_back(t);
            }
            if(times.empty()||times.size()>4096u)return 2;
            return StreamSeek(fs::path(argv[2]),times,interpolate);
        }
        if((argc==3||argc==5)&&(Eq(argv[1],"stream-inspect")||Eq(argv[1],"stream-play"))){
            GeometryCacheStreamingOptionsV1 options;
            if(argc==5){
                std::size_t mib=0;if(!Eq(argv[3],"--frame-mib")||!ParseIndex(argv[4],mib)||mib==0u||mib>64u)return 2;
                options.maxFrameBytes=mib*1024u*1024u;
            }
            return Inspect(fs::path(argv[2]),Eq(argv[1],"stream-play"),true,options);
        }
        if((argc==4||argc==5)&&Eq(argv[1],"materials")){
            std::size_t frame=0,part=0;
            if(!ParseIndex(argv[3],frame)||(argc==5&&!ParseIndex(argv[4],part)))return 2;
            return Materials(fs::path(argv[2]),frame,argc==5?std::optional<std::size_t>{part}:std::nullopt);
        }
        if(argc==3&&Eq(argv[1],"inspect"))return Inspect(fs::path(argv[2]),false);
        if(argc==3&&Eq(argv[1],"play"))return Inspect(fs::path(argv[2]),true);
        std::cerr<<"Usage: black_geometry_cache pack sequence.tsv output.bgcache | alembic-cook input.abc output.bgcache [--meters-per-unit N --up y|z --face-order cw|ccw] | alembic-inspect input.abc | inspect input.bgcache | play input.bgcache | sample input.bgcache seconds [--interpolate] [--stream] | stream-inspect|stream-play input.bgcache [--frame-mib N] | stream-seek input.bgcache seconds... [--interpolate] | benchmark input.bgcache 100..2000 [--stream] | materials input.bgcache frame-index [part-index]\n";
        return 2;
    } catch(const std::exception& e){std::cerr<<"Cache command failed: "<<e.what()<<'\n';return 1;}
}
}
#ifdef _WIN32
int wmain(int argc,wchar_t** argv){return Run(argc,argv);}
#else
int main(int argc,char** argv){return Run(argc,argv);}
#endif
