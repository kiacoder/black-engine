#include "asset_import.h"
#include "fbx_motion_import.h"
#include "gltf_motion_import.h"
#include "gltf_skin_import.h"
#include "fbx_skin_import.h"
#include <algorithm>
#include <cmath>
#include <charconv>
#include <iomanip>
#include <limits>
#include <locale>
#include <filesystem>
#include <iostream>
#include <string_view>

namespace {
void printImportWarnings(const std::vector<black::AssetImportWarningV1>& warnings) {
    for(const auto& warning:warnings) {
        if(warning.code!=black::AssetImportWarningCodeV1::IgnoredOptionalGltfExtension) continue;
        std::cerr << "Warning: optional glTF extension ignored; supported fallback imported: ";
        // Extension declarations are source data. Keep diagnostics one line.
        for(unsigned char c:warning.extension) {
            if(c>=32u && c<=126u) std::cerr << static_cast<char>(c);
            else { constexpr char hex[]="0123456789ABCDEF"; std::cerr << "\\x" << hex[c>>4u] << hex[c&15u]; }
        }
        std::cerr << '\n';
    }
}
int inspectRoute(const std::wstring& path) {
    const auto route=black::DiscoverAssetRouteV1(path);
    std::cout<<"Family: "<<route.family<<"\nEntry point: "<<route.entryPoint<<"\n"
        <<"Route discovery is not a support or dependency-availability test.\n";
    return route.route==black::AssetInterchangeRouteV1::Unsupported?1:0;
}
int inspect(const std::wstring& path) {
    black::MeshData mesh;
    std::string diagnostic;
    const auto result = black::ImportStaticAsset(path, mesh, diagnostic);
    if (!result) {
        std::cerr << "Import failed: " << diagnostic << '\n';
        return 1;
    }
    printImportWarnings(result.warnings);
    std::cout << "Format: " << black::StaticAssetFormatName(result.format)
              << "\nVertices: " << mesh.vertices.size()
              << "\nTriangles: " << mesh.indices.size()/3
              << "\nNormals: " << mesh.normals.size()
              << "\nUVs: " << mesh.texcoords0.size()
              << "\nMaterial IDs: " << mesh.triangleMaterialIds.size()
              << "\nOBJ material slots: " << result.objMaterialSlots.size()
              << "\nOBJ object names: " << result.objObjectNames.size()
              << "\nOBJ group sets: " << result.objGroupSets.size()
              << "\nOBJ object/group spans: " << result.objFaceSpans.size()
              << "\nSingle mesh material: " << (mesh.material ? "yes" : "no") << '\n';
    return 0;
}

int inspectParts(const std::wstring& path) {
    std::vector<black::ImportedStaticPart> parts;
    std::string diagnostic;
    std::vector<black::AssetImportWarningV1> warnings;
    if (!black::ImportStaticAssetParts(path,parts,diagnostic,&warnings)) {
        std::cerr << "Import failed: " << diagnostic << '\n';
        return 1;
    }
    printImportWarnings(warnings);
    std::cout << "Parts: " << parts.size() << '\n';
    std::size_t vertices=0,triangles=0,materials=0;
    for (std::size_t i=0;i<parts.size();++i) {
        const auto& part=parts[i];
        vertices+=part.mesh.vertices.size();
        triangles+=part.mesh.indices.size()/3;
        materials+=part.mesh.material?1u:0u;
        std::cout << "Part " << i << ": " << part.name << ", "
                  << part.mesh.vertices.size() << " vertices, "
                  << part.mesh.indices.size()/3 << " triangles, material="
                  << (part.mesh.material?"yes":"no") << '\n';
    }
    std::cout << "Total vertices: " << vertices << "\nTotal triangles: " << triangles
              << "\nMaterial-bearing parts: " << materials << '\n';
    return 0;
}

int inspectMaterials(const std::wstring& path) {
    std::vector<black::ObjMaterialSlotV1> materials;
    std::string diagnostic;
    auto extension=std::filesystem::path(path).extension().wstring();
    for(auto& c:extension) if(c>=L'A'&&c<=L'Z') c+=L'a'-L'A';
    if(extension!=L".mtl") {
        std::cerr << "Material-library mode requires an MTL file\n"; return 1;
    }
    if(!black::ImportMtlLibrary(path,materials,diagnostic)) {
        std::cerr << "Material import failed: " << diagnostic << '\n'; return 1;
    }
    std::cout << "Materials: " << materials.size() << '\n';
    for(std::size_t i=0;i<materials.size();++i) {
        const auto& item=materials[i];
        std::cout << "Material " << i << ": " << item.name;
        if(item.asset) std::cout << ", base texture=" << item.asset->baseColor.width << 'x'
            << item.asset->baseColor.height << ", emissive texture=" << item.asset->emissive.width
            << 'x' << item.asset->emissive.height << ", metallic/roughness texture="
            << item.asset->metallicRoughness.width << 'x' << item.asset->metallicRoughness.height;
        std::cout << '\n';
    }
    return 0;
}

template<typename MotionSource>
int inspectMotionSource(const std::wstring& path) {
    MotionSource motion;
    std::string diagnostic;
    if(!motion.Load(path,diagnostic)) {
        std::cerr << "Motion load failed: " << diagnostic << '\n'; return 1;
    }
    if constexpr(requires { motion.Warnings(); }) printImportWarnings(motion.Warnings());
    std::cout << "Nodes: " << motion.RestPose().size() << "\nClips: "
              << motion.Clips().size() << '\n';
    for(std::size_t i=0;i<motion.Clips().size();++i) {
        const auto& clip=motion.Clips()[i];
        std::cout << "Clip " << i << ": " << clip.name << ", "
                  << clip.durationSeconds << " seconds\n";
        // Evaluate both endpoints to prove that authored motion can be sampled.
        std::vector<black::ImportedMotionNodeV1> first,last;
        if(!motion.Sample(i,0,first,diagnostic)||
           !motion.Sample(i,clip.durationSeconds,last,diagnostic)) {
            std::cerr << diagnostic << '\n'; return 1;
        }
        for(std::size_t j=0;j<last.size();++j) {
            if(first[j].world.values==last[j].world.values) continue;
            const auto& a=first[j].world;
            const auto& b=last[j].world;
            std::cout << "  " << last[j].name << ": (" << a.at(3,0) << ',' << a.at(3,1)
                      << ',' << a.at(3,2) << ") -> (" << b.at(3,0) << ',' << b.at(3,1)
                      << ',' << b.at(3,2) << ")\n";
        }
    }
    return 0;
}
template<typename Char>
bool parseAsciiNumber(std::basic_string_view<Char> value,auto& out) {
    std::string ascii;
    if(value.empty()||value.size()>64) return false;
    for(auto c:value) {
        if(static_cast<unsigned long>(c)>127) return false;
        ascii.push_back(static_cast<char>(c));
    }
    const auto parsed=std::from_chars(ascii.data(),ascii.data()+ascii.size(),out);
    return parsed.ec==std::errc{}&&parsed.ptr==ascii.data()+ascii.size();
}
template<typename Source,typename Char>
int inspectSkinFrameSource(const std::wstring& path,std::basic_string_view<Char> clipArgument,
                     std::basic_string_view<Char> timeArgument) {
    std::size_t clip=0;double seconds=0;
    if(!parseAsciiNumber(clipArgument,clip)||!parseAsciiNumber(timeArgument,seconds)) {
        std::cerr<<"Invalid clip index or time\n";return 2;
    }
    Source skin;
    std::string diagnostic;
    std::vector<black::DeformedSkinPartV1> frame;
    if(!skin.Load(path,diagnostic)||!skin.SampleDeformed(clip,seconds,frame,diagnostic)) {
        std::cerr<<diagnostic<<'\n';return 1;
    }
    if constexpr(requires { skin.Warnings(); }) printImportWarnings(skin.Warnings());
    // Diagnostic OBJ snapshot only, no material library or animation export.
    std::cout.imbue(std::locale::classic());
    std::cout<<std::setprecision(std::numeric_limits<float>::max_digits10);
    std::cout<<"# Black Engine native CPU skin pose, world space\n";
    std::size_t posOffset=1,uvOffset=1,normOffset=1;
    for(const auto& part:frame) {
        const auto& mesh=part.worldMesh;
        std::cout<<"o node_"<<part.nodeIndex<<"_primitive_"<<part.primitiveIndex<<'\n';
        for(const auto& v:mesh.vertices)
            std::cout<<"v "<<v.position[0]<<' '<<v.position[1]<<' '<<v.position[2]<<'\n';
        for(const auto& v:mesh.texcoords0) std::cout<<"vt "<<v[0]<<' '<<v[1]<<'\n';
        for(const auto& v:mesh.normals) std::cout<<"vn "<<v[0]<<' '<<v[1]<<' '<<v[2]<<'\n';
        for(std::size_t i=0;i<mesh.indices.size();i+=3) {
            std::cout<<"f";
            for(std::size_t k=0;k<3;++k) {
                const auto index=mesh.indices[i+k];
                std::cout<<' '<<posOffset+index;
                if(!mesh.texcoords0.empty()||!mesh.normals.empty()) {
                    std::cout<<'/';
                    if(!mesh.texcoords0.empty()) std::cout<<uvOffset+index;
                    if(!mesh.normals.empty()) std::cout<<'/'<<normOffset+index;
                }
            }
            std::cout<<'\n';
        }
        posOffset+=mesh.vertices.size();uvOffset+=mesh.texcoords0.size();normOffset+=mesh.normals.size();
    }
    return std::cout?0:1;
}
template<typename Source>
int inspectSkinSource(const std::wstring& path) {
    Source skin;
    std::string diagnostic;
    if(!skin.Load(path,diagnostic)) {std::cerr<<"Skin import failed: "<<diagnostic<<'\n';return 1;}
    if constexpr(requires { skin.Warnings(); }) printImportWarnings(skin.Warnings());
    std::cout<<"Skins: "<<skin.Skins().size()<<"\nSkinned parts: "<<skin.Parts().size()<<"\nClips: "<<skin.Clips().size()<<'\n';
    for(std::size_t i=0;i<skin.Skins().size();++i)
        std::cout<<"Skin "<<i<<": "<<skin.Skins()[i].name<<", joints="<<skin.Skins()[i].joints.size()<<'\n';
    for(std::size_t i=0;i<skin.Parts().size();++i) {
        const auto& part=skin.Parts()[i];const auto& mesh=part.bindMesh;
        std::size_t maxInfluences=0;
        for(std::size_t j=0;j<mesh.jointWeights.size();++j) {
            std::size_t active=0;
            for(float w:mesh.jointWeights[j])if(w>0)++active;
            if(!mesh.jointWeights1.empty())for(float w:mesh.jointWeights1[j])if(w>0)++active;
            maxInfluences=(std::max)(maxInfluences,active);
        }
        std::size_t morphs=0;
        if constexpr(requires {part.morphTargets;})morphs=part.morphTargets.size();
        std::cout<<"Part "<<i<<": vertices="<<mesh.vertices.size()
            <<" max_influences="<<maxInfluences<<" morph_targets="<<morphs
            <<" textured="<<(mesh.material&&mesh.material->baseColor.width?1:0)<<'\n';
        if constexpr(requires {part.morphTargets;})for(const auto& target:part.morphTargets)
            std::cout<<"  Morph "<<target.name<<'\n';
    }
    std::vector<black::DeformedSkinPartV1> rest,frame;
    if(!skin.DeformRest(rest,diagnostic)) {std::cerr<<diagnostic<<'\n';return 1;}
    for(std::size_t i=0;i<skin.Clips().size();++i) {
        const auto& clip=skin.Clips()[i];
        std::cout<<"Clip "<<i<<": "<<clip.name<<", "<<clip.durationSeconds<<" seconds\n";
        for(double time:{0.0,clip.durationSeconds*.5,clip.durationSeconds}) {
            if(!skin.SampleDeformed(i,time,frame,diagnostic)) {std::cerr<<diagnostic<<'\n';return 1;}
            if(frame.size()!=rest.size()){std::cerr<<"Skin part count changed\n";return 1;}
            std::size_t moved=0;double maxDistance=0;
            for(std::size_t j=0;j<frame.size();++j) {
                if(frame[j].worldMesh.vertices.size()!=rest[j].worldMesh.vertices.size()){
                    std::cerr<<"Skin vertex count changed\n";return 1;
                }
                for(std::size_t k=0;k<frame[j].worldMesh.vertices.size();++k) {
                    const auto& a=rest[j].worldMesh.vertices[k].position;
                    const auto& b=frame[j].worldMesh.vertices[k].position;
                    const double d=std::hypot(double(a[0])-b[0],double(a[1])-b[1],double(a[2])-b[2]);
                    if(d>1e-5) ++moved;
                    if(d>maxDistance) maxDistance=d;
                }
            }
            std::cout<<"  t="<<time<<" moved vertices="<<moved<<", max displacement="<<maxDistance<<" m\n";
        }
    }
    return 0;
}
std::wstring extension(const std::wstring& path) {
    auto ext=std::filesystem::path(path).extension().wstring();
    for(auto& c:ext) if(c>=L'A'&&c<=L'Z') c=static_cast<wchar_t>(c-L'A'+L'a');
    return ext;
}
template<typename Char>
int inspectSkinFrame(const std::wstring& path,std::basic_string_view<Char> clip,std::basic_string_view<Char> time) {
    if(extension(path)==L".fbx") return inspectSkinFrameSource<black::FbxSkinSourceV1>(path,clip,time);
    return inspectSkinFrameSource<black::GltfSkinSourceV1>(path,clip,time);
}
int inspectSkin(const std::wstring& path) {
    if(extension(path)==L".fbx") return inspectSkinSource<black::FbxSkinSourceV1>(path);
    return inspectSkinSource<black::GltfSkinSourceV1>(path);
}
int inspectMotion(const std::wstring& path) {
    auto ext=std::filesystem::path(path).extension().wstring();
    for(auto& c:ext) if(c>=L'A'&&c<=L'Z') c=static_cast<wchar_t>(c-L'A'+L'a');
    if(ext==L".gltf"||ext==L".glb") return inspectMotionSource<black::GltfMotionSourceV1>(path);
    if(ext==L".fbx") return inspectMotionSource<black::FbxMotionSourceV1>(path);
    std::cerr << "Motion requires .fbx, .glb or .gltf\n"; return 1;
}
}
#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
    if(argc==5&&std::wstring_view(argv[1])==L"--skin-frame")
        return inspectSkinFrame(std::wstring(argv[2]),std::wstring_view(argv[3]),std::wstring_view(argv[4]));
    if (argc==3 && std::wstring_view(argv[1])==L"--route") return inspectRoute(argv[2]);
    if (argc==3 && std::wstring_view(argv[1])==L"--parts") return inspectParts(argv[2]);
    if (argc==3 && std::wstring_view(argv[1])==L"--materials") return inspectMaterials(argv[2]);
    if (argc==3 && std::wstring_view(argv[1])==L"--skin") return inspectSkin(argv[2]);
    if (argc==3 && std::wstring_view(argv[1])==L"--motion") return inspectMotion(argv[2]);
    if (argc != 2) { std::cerr << "Usage: black_asset_inspect [--route|--parts|--materials|--motion|--skin] <asset-file>\n       black_asset_inspect --skin-frame <asset-file> <clip-index> <seconds>\n"; return 2; }
    return inspect(argv[1]);
}
#else
int main(int argc, char** argv) {
    if(argc==5&&std::string_view(argv[1])=="--skin-frame") {
        try {return inspectSkinFrame(std::filesystem::path(argv[2]).wstring(),std::string_view(argv[3]),std::string_view(argv[4]));}
        catch(const std::exception&) {std::cerr<<"Unsupported path encoding\n";return 1;}
    }
    if (argc != 2 && !(argc==3 && (std::string_view(argv[1])=="--route"||std::string_view(argv[1])=="--parts"||std::string_view(argv[1])=="--materials"||std::string_view(argv[1])=="--motion"||std::string_view(argv[1])=="--skin"))) {
        std::cerr << "Usage: black_asset_inspect [--route|--parts|--materials|--motion|--skin] <asset-file>\n       black_asset_inspect --skin-frame <asset-file> <clip-index> <seconds>\n"; return 2;
    }
    try {
        if(argc==3 && std::string_view(argv[1])=="--route") return inspectRoute(std::filesystem::path(argv[2]).wstring());
        if(argc==3 && std::string_view(argv[1])=="--materials")
            return inspectMaterials(std::filesystem::path(argv[2]).wstring());
        if(argc==3 && std::string_view(argv[1])=="--skin")
            return inspectSkin(std::filesystem::path(argv[2]).wstring());
        if(argc==3 && std::string_view(argv[1])=="--motion")
            return inspectMotion(std::filesystem::path(argv[2]).wstring());
        return argc==3?inspectParts(std::filesystem::path(argv[2]).wstring()):
                       inspect(std::filesystem::path(argv[1]).wstring());
    }
    catch (const std::exception&) { std::cerr << "Unsupported path encoding\n"; return 1; }
}
#endif
