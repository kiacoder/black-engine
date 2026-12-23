#include "character_cook.h"
#include "frame_benchmark.h"
#include <bit>
#include <charconv>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <set>
#include <string_view>

namespace {
std::uint64_t hashFrame(const std::vector<black::DeformedSkinPartV1>& frame,bool& valid,std::size_t& count) {
    std::uint64_t h=14695981039346656037ull;
    valid=!frame.empty();count=0;
    const auto mix=[&](float f){
        valid=valid&&std::isfinite(f);
        const auto bits=std::bit_cast<std::uint32_t>(f);
        for(unsigned i=0;i<4;++i){h^=(bits>>(i*8u))&255u;h*=1099511628211ull;}
    };
    for(const auto& part:frame){
        const auto& m=part.worldMesh;count+=m.vertices.size();
        valid=valid&&black::ValidateMeshAttributeStreams(m)&&m.jointIndices.empty()&&m.jointWeights.empty()&&
            m.jointIndices1.empty()&&m.jointWeights1.empty()&&!m.vertices.empty()&&!m.indices.empty();
        for(const auto& v:m.vertices)for(float p:v.position)mix(p);
        for(const auto& n:m.normals)for(float p:n)mix(p);
        for(const auto& t:m.tangents)for(float p:t)mix(p);
    }
    return h;
}
template<class Char>
int run(int argc,Char** argv){
    using View=std::basic_string_view<Char>;
    const auto eq=[](View raw,const char* expected){
        std::size_t i=0;for(;expected[i];++i)if(i>=raw.size()||raw[i]!=static_cast<Char>(expected[i]))return false;
        return i==raw.size();
    };
    if(argc!=2&&argc!=4){std::cerr<<"usage: black_character_player <asset.bchar> [--frames N | --profile-frames 100..2000]\n";return 2;}
    const auto file=std::filesystem::path(argv[1]);
    if(file.extension()!=L".bchar"){std::cerr<<"Only cooked .bchar allowed\n";return 2;}
    unsigned ticks=30,profile=0;
    if(argc==4){
        if(eq(View(argv[2]),"--profile-frames")){if(!frame_benchmark::ParseCount(View(argv[3]),profile))return 2;}
        else {
        if(!eq(View(argv[2]),"--frames"))return 2;
        std::string n;for(Char c:View(argv[3])){if(c<static_cast<Char>('0')||c>static_cast<Char>('9'))return 2;n.push_back(static_cast<char>(c));}
        const auto parsed=std::from_chars(n.data(),n.data()+n.size(),ticks);
        if(parsed.ec!=std::errc{}||parsed.ptr!=n.data()+n.size()||ticks<2||ticks>1000)return 2;
        }
    }
    black::CookedCharacterSourceV1 asset;std::string error;
    if(!asset.Load(file.wstring(),error)){std::cerr<<error<<'\n';return 1;}
    std::vector<black::DeformedSkinPartV1> frame;
    if(!asset.DeformRest(frame,error)){std::cerr<<error<<'\n';return 1;}
    bool valid=false;std::size_t count=0;const auto initial=hashFrame(frame,valid,count);
    if(!valid)return 1;
    std::cout<<"Cooked CPU rest pose: "<<count<<" vertices hash="<<initial<<"\n";
    if(profile){
        using namespace frame_benchmark;
        if(asset.Clips().empty()){std::cerr<<"Profile requires at least one clip\n";return 2;}
        const auto& clip=asset.Clips().front();
        std::vector<double> times;times.reserve(profile);
        for(unsigned i=0;i<30+profile;++i){
            const auto t=clip.durationSeconds*double(i%profile)/double(profile-1);
            const auto a=Clock::now();
            if(!asset.SampleDeformed(0,t,frame,error)){std::cerr<<error<<'\n';return 1;}
            const auto b=Clock::now();
            std::size_t vertices=0;hashFrame(frame,valid,vertices);if(!valid||vertices!=count)return 1;
            if(i>=30)times.push_back(Ms(a,b));
        }
        Report("cpu_deform",times);
        std::cout<<"CHARACTER_PROFILE PASS frames="<<profile<<" warmup=30 vertices="<<count<<" clip=0\n";
        return 0;
    }
    for(std::size_t i=0;i<asset.Clips().size();++i){
        std::set<std::uint64_t> hashes;
        const auto& clip=asset.Clips()[i];const auto start=std::chrono::steady_clock::now();
        for(unsigned j=0;j<=ticks;++j){
            if(!asset.SampleDeformed(i,clip.durationSeconds*double(j)/ticks,frame,error)){std::cerr<<error<<'\n';return 1;}
            std::size_t vertices=0;hashes.insert(hashFrame(frame,valid,vertices));if(!valid||vertices!=count)return 1;
        }
        const auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        std::cout<<"Clip "<<i<<" "<<clip.name<<" frames="<<(ticks+1)<<" distinct="<<hashes.size()<<" cpu_ms="<<elapsed<<"\n";
    }
    std::cout<<"SELF_CONTAINED_CPU_PLAYBACK PASS (headless, no graphics claim)\n";return 0;
}
}
#ifdef _WIN32
int wmain(int argc,wchar_t** argv){
#else
int main(int argc,char** argv){
#endif
    try{return run(argc,argv);}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
