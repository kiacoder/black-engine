#include "character_cook.h"
#include <charconv>
#include <algorithm>
#include <filesystem>
#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <string_view>

namespace {
int inspect(const std::filesystem::path& path) {
    black::CookedCharacterSourceV1 asset;
    std::string error;
    if(!asset.Load(path.wstring(),error)){
        std::cerr<<"Cooked character rejected: "<<error<<'\n';return 1;
    }
    std::size_t vertices=0,triangles=0,materialBytes=0,morphTargets=0,maxInfluences=0;
    for(const auto& part:asset.Parts()) {
        const auto& mesh=part.bindMesh;
        vertices+=mesh.vertices.size();triangles+=mesh.indices.size()/3u;
        morphTargets+=part.morphTargets.size();
        if(mesh.material){
            const auto& mat=*mesh.material;
            for(const auto* im:{&mat.baseColor,&mat.metallicRoughness,&mat.normalMap,&mat.emissive})
                materialBytes+=im->rgba.size();
        }
        for(std::size_t i=0;i<mesh.jointWeights.size();++i){
            std::size_t positive=0;
            for(float w:mesh.jointWeights[i])positive+=w>0;
            if(!mesh.jointWeights1.empty())for(float w:mesh.jointWeights1[i])positive+=w>0;
            maxInfluences=(std::max)(maxInfluences,positive);
        }
    }
    std::cout<<"Cooked character ("<<(asset.IsStaticAsset()?"static":"animated")<<")\nNodes: "<<asset.RestPose().size()<<"\nSkins: "<<asset.Skins().size()
        <<"\nParts: "<<asset.Parts().size()<<"\nVertices: "<<vertices<<"\nTriangles: "<<triangles
        <<"\nMax influences: "<<maxInfluences<<"\nMorph targets: "<<morphTargets
        <<"\nEmbedded material bytes: "<<materialBytes<<"\nBake Hz: "<<asset.SamplesPerSecond()
        <<"\nCurve profile: "<<(asset.HasExactGltfCurves()?"exact glTF source tracks":asset.HasAuthoredFbxSchedule()?"FBX authored event / sampled":"static or legacy sampled")
        <<"\nClips: "<<asset.Clips().size()<<'\n';
    for(std::size_t i=0;i<asset.Clips().size();++i){
        const auto& clip=asset.Clips()[i];
        std::vector<black::DeformedSkinPartV1> frame;
        if(!asset.SampleDeformed(i,clip.durationSeconds*.5,frame,error)){
            std::cerr<<"Cooked playback rejected: "<<error<<'\n';return 1;
        }
        std::cout<<"Clip "<<i<<": "<<clip.name<<", "<<clip.durationSeconds<<" seconds, sampled "<<frame.size()<<" parts\n";
    }
    return 0;
}
// Read-only cooked-world geometry oracle, separate from ordinary summary.
int inspectWorld(const std::filesystem::path& path) {
    black::CookedCharacterSourceV1 asset;
    std::string error;
    std::vector<black::DeformedSkinPartV1> parts;
    if(!asset.Load(path.wstring(),error)||!asset.DeformRest(parts,error)||parts.empty()){
        std::cerr<<"Cooked world inspection rejected: "<<error<<'\n';return 1;
    }
    std::cout<<std::setprecision(9);
    std::size_t triangles=0;
    for(std::size_t i=0;i<parts.size();++i){
        const auto& mesh=parts[i].worldMesh;
        if(mesh.vertices.empty()||mesh.indices.empty()||mesh.indices.size()%3u!=0u)return 1;
        std::array<float,3> lo,hi;
        lo.fill(std::numeric_limits<float>::max());
        hi.fill(std::numeric_limits<float>::lowest());
        for(const auto& vertex:mesh.vertices)
            for(std::size_t k=0;k<3;++k){
                const auto x=vertex.position[k];
                if(!std::isfinite(x))return 1;
                lo[k]=(std::min)(lo[k],x);hi[k]=(std::max)(hi[k],x);
            }
        const auto n=mesh.indices.size()/3u;triangles+=n;
        std::cout<<"World part "<<i<<" triangles="<<n<<" low="
            <<lo[0]<<','<<lo[1]<<','<<lo[2]<<" high="
            <<hi[0]<<','<<hi[1]<<','<<hi[2]<<'\n';
    }
    std::cout<<"World totals: "<<parts.size()<<" parts "<<triangles<<" triangles\n";
    return 0;
}
// Numeric deformation oracle: outputs indexed triangle corners, not a render.
int inspectPose(const std::filesystem::path& path,double seconds) {
    black::CookedCharacterSourceV1 asset;
    std::string error;
    std::vector<black::DeformedSkinPartV1> parts;
    if(!std::isfinite(seconds)||seconds<0||!asset.Load(path.wstring(),error)||
       asset.Clips().empty()||seconds>asset.Clips()[0].durationSeconds+1e-6||
       !asset.SampleDeformed(0,(std::min)(seconds,asset.Clips()[0].durationSeconds),parts,error)||parts.empty()){
        std::cerr<<"Cooked pose inspection rejected: "<<error<<'\n';return 1;
    }
    std::cout<<std::setprecision(9);
    for(std::size_t i=0;i<parts.size();++i){
        const auto& mesh=parts[i].worldMesh;
        for(auto index:mesh.indices){
            if(index>=mesh.vertices.size()||index>=mesh.normals.size())return 1;
            const auto& v=mesh.vertices[index];
            std::cout<<"Corner "<<i;
            for(float x:v.position)std::cout<<' '<<x;
            for(float x:mesh.normals[index])std::cout<<' '<<x;
            std::cout<<'\n';
        }
    }
    return 0;
}
template<class Char>
int run(int argc,Char** argv) {
    using View=std::basic_string_view<Char>;
    const auto ascii=[](View raw,const char* expected){
        std::size_t i=0;
        for(;expected[i];++i)if(i>=raw.size()||raw[i]!=static_cast<Char>(expected[i]))return false;
        return i==raw.size();
    };
    if(argc==3&&ascii(View(argv[1]),"inspect"))return inspect(std::filesystem::path(argv[2]));
    if(argc==3&&ascii(View(argv[1]),"inspect-world"))return inspectWorld(std::filesystem::path(argv[2]));
    if(argc==4&&ascii(View(argv[1]),"inspect-pose")){
        std::string n;
        for(Char c:View(argv[3])){if(static_cast<unsigned long>(c)>127ul)return 2;n.push_back(static_cast<char>(c));}
        double t=0;
        const auto result=std::from_chars(n.data(),n.data()+n.size(),t);
        if(result.ec!=std::errc{}||result.ptr!=n.data()+n.size())return 2;
        return inspectPose(std::filesystem::path(argv[2]),t);
    }

    if(argc==4&&ascii(View(argv[1]),"cook-static")){
        const auto source=std::filesystem::path(argv[2]);const auto destination=std::filesystem::path(argv[3]);
        if(destination.extension()!=L".bchar"){std::cerr<<"Cook destination must use .bchar\n";return 2;}
        std::string error;
        if(!black::CookStaticCharacterAssetV1(source.wstring(),destination.wstring(),error)){
            std::cerr<<"Static cook failed: "<<error<<'\n';return 1;
        }
        return inspect(destination);
    }
    if((argc==4||argc==6)&&ascii(View(argv[1]),"cook")){
        std::uint32_t hz=60;
        if(argc==6){
            if(!ascii(View(argv[4]),"--hz"))return 2;
            std::string n;
            for(Char c:View(argv[5])){if(c<static_cast<Char>('0')||c>static_cast<Char>('9'))return 2;n.push_back(static_cast<char>(c));}
            const auto parsed=std::from_chars(n.data(),n.data()+n.size(),hz);
            if(parsed.ec!=std::errc{}||parsed.ptr!=n.data()+n.size()||hz<1||hz>120)return 2;
        }
        const auto source=std::filesystem::path(argv[2]);
        const auto destination=std::filesystem::path(argv[3]);
        if(destination.extension()!=L".bchar"){
            std::cerr<<"Cook destination must use .bchar\n";return 2;
        }
        std::string error;
        if(!black::CookCharacterAssetV1(source.wstring(),destination.wstring(),hz,error)){
            std::cerr<<"Character cook failed: "<<error<<'\n';return 1;
        }
        return inspect(destination);
    }
    std::cerr<<"Usage: black_character_cook cook <gltf/glb/fbx> <output.bchar> [--hz 1..120]\n"
             <<"       black_character_cook cook-static <obj/glb/gltf/fbx> <output.bchar>\n"
             <<"       black_character_cook inspect <output.bchar>\n"
             <<"       black_character_cook inspect-world <output.bchar>\n"
             <<"       black_character_cook inspect-pose <output.bchar> <seconds>\n";
    return 2;
}
}
#ifdef _WIN32
int wmain(int argc,wchar_t** argv){
#else
int main(int argc,char** argv){
#endif
    try{return run(argc,argv);}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
