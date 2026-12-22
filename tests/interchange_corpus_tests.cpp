#include "asset_import.h"
#include "gltf_import.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#ifndef BLACK_ENGINE_SOURCE_DIR
#error BLACK_ENGINE_SOURCE_DIR is required
#endif
namespace {
namespace fs=std::filesystem;
bool close(double a,double b) { return std::abs(a-b)<2e-6; }
float sourceFloat(const std::vector<std::uint8_t>& bytes,std::size_t offset) {
    std::uint32_t raw=0;for(unsigned i=0;i<4u;++i)
        raw|=std::uint32_t(bytes[offset+i])<<(i*8u);
    return std::bit_cast<float>(raw);
}
bool validPart(const black::ImportedStaticPart& p) {
    return p.mesh.material&&black::ValidateMeshAttributeStreams(p.mesh)&&
        !p.mesh.vertices.empty()&&p.mesh.indices.size()%3u==0;
}
}
int main() {
    const auto assets=fs::path(BLACK_ENGINE_SOURCE_DIR)/"tests/assets";
    const auto corpus=assets/"interchange_corpus/khronos";
    int failures=0;
    const auto check=[&](bool ok,const std::string& msg){
        if(!ok){std::cerr<<"FAIL "<<msg<<'\n';++failures;}
    };
    std::string error;
    std::vector<black::ImportedStaticPart> boxBinary,boxText;
    const auto box=[&](const char* path,std::vector<black::ImportedStaticPart>& parts){
        if(!black::ImportStaticAssetParts((corpus/"Box"/path).wstring(),parts,error)){
            std::cerr<<path<<": "<<error<<'\n';return false;
        }
        if(parts.size()!=1u||!validPart(parts.front()))return false;
        const auto& mesh=parts.front().mesh;
        return mesh.vertices.size()==24u&&mesh.indices.size()==36u&&
               mesh.material->baseColorFactor[0]>.79f&&mesh.material->metallicFactor==0.f;
    };
    const bool boxB=box("Box.glb",boxBinary),boxT=box("Box.gltf",boxText);
    check(boxB&&boxT,"independent Khronos/Cesium Box GLB and external glTF");
    if(boxB&&boxT){
        const auto& a=boxBinary.front().mesh;const auto& b=boxText.front().mesh;
        bool identical=a.indices==b.indices&&a.normals==b.normals;
        for(std::size_t i=0;i<a.vertices.size();++i)
            for(unsigned k=0;k<3u;++k) identical&=close(a.vertices[i].position[k],b.vertices[i].position[k]);
        check(identical,"external and binary Box geometry, normals, topology agree");
    }

    // Independent Microsoft/Khronos test: source UV stream offsets and
    // transform parameters are the upstream JSON values pinned in MANIFEST.
    const auto transformRoot=corpus/"TextureTransformTest";
    std::ifstream raw(transformRoot/"TextureTransformTest.bin",std::ios::binary);
    const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(raw)),{});
    std::vector<black::ImportedStaticPart> transformParts;
    const auto transformed=black::ImportStaticAssetParts(
        (transformRoot/"TextureTransformTest.gltf").wstring(),transformParts,error);
    if(!transformed)std::cerr<<"TextureTransformTest: "<<error<<'\n';
    check(transformed&&transformParts.size()==12u&&bytes.size()==136u,
          "independent TextureTransformTest hierarchy imports twelve native parts");
    if(transformed&&bytes.size()==136u){
        struct Expected { const char* name;std::size_t source;double u,v,rotation,sx,sy; };
        const std::array<Expected,6> expected{{
            {"Offset U",80u,.5,0.,0.,1.,1.},
            {"Offset V",80u,0.,.5,0.,1.,1.},
            {"Offset UV",80u,.5,.5,0.,1.,1.},
            {"Rotation",48u,0.,0.,0.3926990816987241548,1.,1.},
            {"Scale",48u,0.,0.,0.,1.5,1.5},
            {"All",48u,-.2,-.1,.3,1.5,1.5}
        }};
        std::size_t samples=0;double worst=0.;
        for(const auto& e:expected){
            const auto suffix=std::string(":")+e.name+"/prim_0";
            const auto part=std::find_if(transformParts.begin(),transformParts.end(),
                [&](const auto& p){return p.name.ends_with(suffix);});
            bool correct=part!=transformParts.end()&&validPart(*part)&&
                part->mesh.vertices.size()==4u&&part->mesh.indices.size()==6u&&
                part->mesh.texcoords0.size()==4u&&part->mesh.material->baseColor.width>0u;
            if(correct){
                const auto cosine=std::cos(e.rotation),sine=std::sin(e.rotation);
                for(std::size_t i=0;i<4u;++i){
                    const double x=sourceFloat(bytes,e.source+i*8u)*e.sx;
                    const double y=sourceFloat(bytes,e.source+i*8u+4u)*e.sy;
                    const double u=e.u+cosine*x-sine*y,v=e.v+sine*x+cosine*y;
                    const auto du=std::abs(part->mesh.texcoords0[i][0]-u);
                    const auto dv=std::abs(part->mesh.texcoords0[i][1]-v);
                    worst=std::max({worst,du,dv});samples+=2u;
                    correct&=du<2e-6&&dv<2e-6;
                }
            }
            check(correct,std::string("upstream UV affine oracle: ")+e.name);
        }
        std::cout<<"Upstream texture-transform oracle: "<<samples<<" UV components, max abs "<<worst<<'\n';
        check(samples==48u,"all independent texture-transform samples checked");
    }

    // Original independent Blender exporter fixtures, produced from the
    // same authored geometry by Blender's real GLB/glTF/FBX/OBJ/MTL writers.
    const auto panels=assets/"interchange_parts";
    for(const char* name:{"panels.glb","panels.gltf","panels.fbx","panels.obj"}){
        std::vector<black::ImportedStaticPart> parts;
        const bool imported=black::ImportStaticAssetParts((panels/name).wstring(),parts,error);
        std::size_t triangles=0;
        for(const auto& p:parts)triangles+=p.mesh.indices.size()/3u;
        if(!imported)std::cerr<<name<<": "<<error<<'\n';
        check(imported&&parts.size()==3u&&triangles==4u&&std::all_of(parts.begin(),parts.end(),validPart),
              std::string("independent Blender export: ")+name);
    }
    std::vector<black::ObjMaterialSlotV1> materials;
    const bool materialImported=black::ImportMtlLibrary((panels/"panels.mtl").wstring(),materials,error);
    check(materialImported&&materials.size()==3u&&materials[0].name=="Indigo"&&
          materials[1].name=="Slate"&&materials[2].name=="Steel"&&
          std::all_of(materials.begin(),materials.end(),[](const auto& s){return bool(s.asset);}),
          "independent Blender MTL exporter, three original named materials");
    if(!failures)std::cout<<"Licensed interoperable corpus PASS (official Khronos GLB/glTF, authored Blender GLB/glTF/FBX/OBJ/MTL)\n";
    return failures?1:0;
}
