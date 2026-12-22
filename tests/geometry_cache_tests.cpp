#include "geometry_cache.h"
#include "asset_import.h"
#include "geometry_cache_frame_codec.h"
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace black;
namespace fs=std::filesystem;
namespace {
void require(bool ok,const std::string& msg){if(!ok)throw std::runtime_error(msg);}
struct Scratch {
    fs::path path;
    Scratch(){path=fs::temp_directory_path()/("black-cache-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        require(fs::create_directory(path),"Cannot create scratch");}
    ~Scratch(){std::error_code ec;fs::remove_all(path,ec);}
};
ImportedStaticPart Make(float x,bool quad=false){
    ImportedStaticPart p;p.name="/World/Animated";
    p.mesh.vertices={{{x,0,0},{.4f,.5f,.6f}},{{x+1,0,0},{.4f,.5f,.6f}},{{x,1,0},{.4f,.5f,.6f}}};
    p.mesh.indices={0,1,2};
    p.mesh.normals.assign(3,MeshNormal{0,0,1});
    p.mesh.tangents.assign(3,MeshTangent{1,0,0,1});
    p.mesh.texcoords0={{0,0},{1,0},{0,1}};
    p.mesh.triangleMaterialIds={0};
    if(quad){
        p.mesh.vertices.push_back({{x+1,1,0},{.4f,.5f,.6f}});
        p.mesh.indices.insert(p.mesh.indices.end(),{1,3,2});
        p.mesh.normals.push_back({0,0,1});p.mesh.tangents.push_back({1,0,0,1});p.mesh.texcoords0.push_back({1,1});
        p.mesh.triangleMaterialIds.push_back(0);
    }
    auto mat=std::make_shared<horizon::MaterialAssetV1>();
    mat->baseColor={1,1,horizon::ColorEncodingV1::SRGB,{42,73,125,255}};
    mat->metallicFactor=.3f;mat->roughnessFactor=.6f;p.mesh.material=mat;
    p.mesh.pbrMetallic=.3f;p.mesh.pbrRoughness=.6f;
    return p;
}
std::vector<std::uint8_t> Read(const fs::path& path){
    std::ifstream in(path,std::ios::binary);
    return {std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
}
void Write(const fs::path& path,std::span<const std::uint8_t> bytes) {
    std::ofstream out(path,std::ios::binary);out.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
    require(bool(out),"write fixture");
}
void TestInterpolation(){
    Scratch temp;std::string err;
    const auto file=temp.path/"interpolate.bgcache";
    auto left=Make(0.f),right=Make(4.f);
    right.mesh.normals.assign(3,MeshNormal{0,1,0});
    right.mesh.tangents.assign(3,MeshTangent{1,1,0,1});
    auto extraLeft=Make(20.f),extraRight=Make(40.f);
    extraLeft.name=extraRight.name="/World/Other";
    const std::array<ImportedStaticPart,2> first{left,extraLeft},second{right,extraRight};
    auto create=[&](std::span<const ImportedStaticPart> a,std::span<const ImportedStaticPart> b){
        GeometryCacheBuilderV1 builder;
        require(builder.Append(-2.,a,err)&&builder.Append(6.,b,err)&&builder.Save(file,err),err);
    };
    create(first,second);
    GeometryCacheSourceV1 src;require(src.Load(file,err),err);
    fs::remove(file); // interpolation is source-independent too
    std::vector<ImportedStaticPart> out;
    auto mode=GeometryCacheInterpolationV1::IncompatibleHold;
    require(src.Sample(0.,out,err)&&out[0].mesh.vertices[0].position[0]==0.f,"default hold changed");
    require(src.SampleInterpolated(0.,out,mode,err)&&mode==GeometryCacheInterpolationV1::Linear&&
        out[0].mesh.vertices[0].position[0]==1.f&&out[1].mesh.vertices[0].position[0]==25.f,"quarter-time vector blend");
    require(src.SampleInterpolated(2.,out,mode,err)&&mode==GeometryCacheInterpolationV1::Linear&&
        out[0].mesh.vertices[0].position[0]==2.f&&out[1].mesh.vertices[0].position[0]==30.f,"midpoint sample");
    const auto& n=out[0].mesh.normals[0];const auto& t=out[0].mesh.tangents[0];
    const auto normN=std::hypot(n[0],n[1],n[2]),normT=std::hypot(t[0],t[1],t[2]);
    require(std::abs(normN-1.f)<1e-6&&std::abs(normT-1.f)<1e-6&&
        std::abs(n[0]*t[0]+n[1]*t[1]+n[2]*t[2])<1e-6&&t[3]==1.f&&
        std::abs(n[1]-std::sqrt(.5f))<1e-6,"orthonormal blend basis");
    require(out[0].mesh.texcoords0==left.mesh.texcoords0&&
        out[0].mesh.material->baseColor.rgba==left.mesh.material->baseColor.rgba,"unchanged UV/material retained");
    require(src.SampleInterpolated(6.,out,mode,err)&&mode==GeometryCacheInterpolationV1::ExactAuthored&&
        out[0].mesh.tangents==right.mesh.tangents,"authored endpoint unchanged");
    require(!src.SampleInterpolated(7.,out,mode,err)&&mode==GeometryCacheInterpolationV1::ExactAuthored&&
        out[0].mesh.vertices[0].position[0]==4.f,"invalid time not transactional");
    require(!src.SampleInterpolated(std::numeric_limits<double>::quiet_NaN(),out,mode,err),"NaN accepted");
    auto fallback=[&](std::span<const ImportedStaticPart> b,const std::string& msg){
        create(first,b);require(src.Load(file,err),err);
        require(src.SampleInterpolated(2.,out,mode,err)&&mode==GeometryCacheInterpolationV1::IncompatibleHold&&
            out.size()==2&&out[0].mesh.vertices[0].position[0]==0.f&&out[1].mesh.vertices[0].position[0]==20.f&&
            out[0].mesh.normals==left.mesh.normals&&out[0].mesh.tangents==left.mesh.tangents,msg);
    };
    auto changed=second;changed[1]=Make(40.f,true);changed[1].name=extraRight.name;fallback(changed,"topology fallback");
    changed=second;changed[1].mesh.indices={0,2,1};fallback(changed,"same count changed indices fallback");
    changed=second;changed[1].name+="/renamed";fallback(changed,"part identity fallback");
    changed=second;std::swap(changed[0],changed[1]);fallback(changed,"part order fallback");
    fallback(std::span(second).first(1),"part count fallback");
    changed=second;changed[1].mesh.texcoords0[0][0]=.25f;fallback(changed,"UV fallback");
    changed=second;changed[1].mesh.vertices[0].color[1]=.9f;fallback(changed,"color fallback");
    changed=second;changed[1].mesh.triangleMaterialIds[0]=1;fallback(changed,"material slot fallback");
    changed=second;auto mat=std::make_shared<horizon::MaterialAssetV1>(*changed[1].mesh.material);
    mat->baseColor.rgba[0]^=1;changed[1].mesh.material=mat;fallback(changed,"material texture bytes fallback");
    changed=second;mat=std::make_shared<horizon::MaterialAssetV1>(*changed[1].mesh.material);
    mat->wrapU=horizon::TextureAddressV1::Clamp;changed[1].mesh.material=mat;fallback(changed,"material sampler fallback");
    changed=second;changed[1].mesh.tangents[0][3]=-1;fallback(changed,"handedness fallback");
    changed=second;changed[1].mesh.normals[0]={0,0,-1};fallback(changed,"opposite normals fallback");
    changed=second;changed[1].mesh.tangents[0]={-1,0,0,1};fallback(changed,"opposite tangents fallback");
    changed=second;changed[1].mesh.normals[0]={0,0,0};fallback(changed,"zero normal fallback");
    changed=second;changed[1].mesh.tangents.clear();fallback(changed,"stream presence fallback");
    changed=second;changed[1].mesh.normals[0]={1,0,0};changed[1].mesh.tangents[0]={0,0,1,1};
    fallback(changed,"parallel interpolated tangent fallback");
    require(src.SampleInterpolated(6.,out,mode,err)&&mode==GeometryCacheInterpolationV1::ExactAuthored,
        "fallback interval did not restore exact endpoint");
    // A single sample is exact, with no attempt to find a right neighbor.
    GeometryCacheBuilderV1 single;require(single.Append(1.,std::span(&left,1),err)&&single.Save(file,err)&&src.Load(file,err),err);
    require(src.SampleInterpolated(1.,out,mode,err)&&mode==GeometryCacheInterpolationV1::ExactAuthored,
        "one frame exact sample failed");
    std::cout<<"CACHE INTERPOLATION PASS default hold, opt-in nonuniform time, orthonormal directions, exact boundaries, whole-frame compatibility fallbacks and transactionality\n";
}
void Test(){
    Scratch temp;std::string err;
    GeometryCacheBuilderV1 builder(GeometryCacheOriginV1::AlembicNative);
    const auto p0=Make(-.5f),p1=Make(2.f),p2=Make(4.f,true);
    require(builder.Append(-1.,std::span(&p0,1),err),err);
    require(builder.Append(.25,std::span(&p1,1),err),err);
    require(!builder.Append(.25,std::span(&p1,1),err)&&builder.Count()==2,"duplicate time not transactional");
    require(!builder.Append(std::numeric_limits<double>::quiet_NaN(),std::span(&p1,1),err),"nonfinite time accepted");
    auto bad=p1;bad.mesh.indices[1]=100;
    require(!builder.Append(.5,std::span(&bad,1),err)&&builder.Count()==2,"bad index accepted");
    bad=p1;bad.mesh.jointIndices.assign(3,MeshJointIndices{0,0,0,0});bad.mesh.jointWeights.assign(3,MeshJointWeights{1,0,0,0});
    require(!builder.Append(.5,std::span(&bad,1),err),"authored skin accepted in baked cache");
    const std::array<ImportedStaticPart,2> dup{p1,p1};
    require(!builder.Append(.5,dup,err),"duplicate part identity accepted");
    require(builder.Append(2.,std::span(&p2,1),err),err);
    const auto file=temp.path/"mesh.bgcache",other=temp.path/"same.bgcache";
    require(builder.Save(file,err)&&builder.Save(other,err),err);
    const auto raw=Read(file);
    require(!raw.empty()&&Read(other)==raw,"cache not deterministic");
    GeometryCacheSourceV1 src;
    require(src.Load(file,err)&&src.Samples().size()==3,err);
    require(src.Origin()==GeometryCacheOriginV1::AlembicNative,"cache provenance");
    require(src.Samples()[2].vertexCount==4&&src.Samples()[2].triangleCount==2,"varying topology metadata");
    // All bytes are loaded: source file deletion after Load cannot affect sampling.
    fs::remove(file);
    std::vector<ImportedStaticPart> out;
    require(src.Sample(-1.,out,err)&&out[0].mesh.vertices[0].position[0]==-.5f,err);
    require(src.Sample(.249999,out,err)&&out[0].mesh.vertices[0].position[0]==-.5f,"hold before authored boundary");
    require(src.Sample(.25,out,err)&&out[0].mesh.vertices[0].position[0]==2.f,"exact authored boundary");
    require(src.Sample(1.9,out,err)&&out[0].mesh.vertices.size()==3,"hold before topology switch");
    require(src.Sample(2.,out,err)&&out[0].mesh.vertices.size()==4&&out[0].mesh.indices==p2.mesh.indices,"exact topology switch");
    require(out[0].mesh.texcoords0==p2.mesh.texcoords0&&out[0].mesh.normals==p2.mesh.normals&&out[0].mesh.tangents==p2.mesh.tangents&&
            out[0].mesh.material->baseColor.rgba==p2.mesh.material->baseColor.rgba,"attributes and image roundtrip");
    require(!src.Sample(2.01,out,err)&&out[0].mesh.vertices.size()==4,"range transaction");
    auto corrupt=raw;corrupt.at(corrupt.size()-1)^=0x40;Write(file,corrupt);
    require(!src.Load(file,err)&&src.Samples().size()==3,"CRC failure changed current source");
    corrupt=raw;corrupt[8]=2;Write(file,corrupt);
    require(!src.Load(file,err),"unsupported version accepted");
    corrupt=raw;corrupt.resize(corrupt.size()-1);Write(file,corrupt);
    require(!src.Load(file,err),"truncated payload accepted");
    corrupt=raw;for(unsigned i=28;i<32;++i)corrupt[i]=0xff;
    auto crc=detail::CacheCrc32V1(std::span<const std::uint8_t>(corrupt).subspan(24));
    for(unsigned i=0;i<4;++i)corrupt[20+i]=static_cast<std::uint8_t>(crc>>(8*i));
    Write(file,corrupt);require(!src.Load(file,err),"forged frame count with valid CRC accepted");
    require(src.SampleFrame(2,out,err)&&out[0].mesh.vertices.size()==4,"current source was poisoned by bad load");
    require(DiscoverAssetRouteV1(L"sample.USDC").route==AssetInterchangeRouteV1::OpenUsdSdkBridge,"USD route");
    require(DiscoverAssetRouteV1(L"sample.blend").route==AssetInterchangeRouteV1::BlenderTrustedLocalBridge,"Blender route");
    require(DiscoverAssetRouteV1(L"sample.abc").route==AssetInterchangeRouteV1::AlembicOptionalSDK,"Alembic route");
    require(DiscoverAssetRouteV1(L"sample.unknown").route==AssetInterchangeRouteV1::Unsupported,"unknown route");
    std::cout<<"CACHE PASS deterministic baked samples, exact changing topology, stable identity, attributes, source removal, corruption and transactional failures\n";
}
}
int main(){try{Test();TestInterpolation();return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
