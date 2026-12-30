#include "geometry_cache.h"
#include "asset_import.h"
#include "geometry_cache_frame_codec.h"
#include "gltf_render_fixture.h"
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
// Fixture-only GLB JSON rewriting: preserve the independent known corpus BIN
// bytes unchanged. The production importer still parses and validates GLB.
std::uint32_t ReadU32(std::span<const std::uint8_t> bytes,std::size_t offset){
    require(offset<=bytes.size()&&bytes.size()-offset>=4u,"fixture GLB word bounds");
    return std::uint32_t(bytes[offset])|(std::uint32_t(bytes[offset+1])<<8u)|
        (std::uint32_t(bytes[offset+2])<<16u)|(std::uint32_t(bytes[offset+3])<<24u);
}
template<class Edit> std::vector<std::uint8_t> EditFixtureJson(std::vector<std::uint8_t> glb,Edit edit){
    require(ReadU32(glb,0)==0x46546c67u&&ReadU32(glb,4)==2&&ReadU32(glb,16)==0x4e4f534au,"known GLB header");
    const auto jsonSize=ReadU32(glb,12);const std::size_t binStart=20u+jsonSize;
    require(glb.size()>=binStart+8u&&ReadU32(glb,binStart+4)==0x004e4942u,"known GLB BIN");
    std::string json(glb.begin()+20,glb.begin()+static_cast<std::ptrdiff_t>(binStart));
    edit(json);while(json.size()%4u)json.push_back(' ');
    std::vector<std::uint8_t> result;
    gltf_render_fixture::AppendU32(result,0x46546c67u);
    gltf_render_fixture::AppendU32(result,2u);
    gltf_render_fixture::AppendU32(result,static_cast<std::uint32_t>(20u+json.size()+glb.size()-binStart));
    gltf_render_fixture::AppendU32(result,static_cast<std::uint32_t>(json.size()));
    gltf_render_fixture::AppendU32(result,0x4e4f534au);
    result.insert(result.end(),json.begin(),json.end());
    result.insert(result.end(),glb.begin()+static_cast<std::ptrdiff_t>(binStart),glb.end());
    return result;
}
void WriteTextureFixtures(const fs::path& directory){
    require(fs::is_directory(directory),"texture fixture destination must exist");
    auto combined=EditFixtureJson(gltf_render_fixture::BuildNormalMappedGlb(),[](std::string& json){
        const std::string marker=R"("normalTexture":{"index":2,"texCoord":0,"scale":0.5})";
        const auto at=json.find(marker);require(at!=std::string::npos,"expected normalTexture fixture marker");
        json.insert(at+marker.size(),R"(,"emissiveFactor":[0.25,0.5,1.0],"emissiveTexture":{"index":2,"texCoord":0})");
    });
    auto transformed=EditFixtureJson(gltf_render_fixture::BuildGlb(),[](std::string& json){
        const std::string marker=R"("texCoord":0)";
        const std::string extension=R"(,"extensions":{"KHR_texture_transform":{"offset":[0.125,0.25],"scale":[2,-4],"rotation":1.5707963267948966}})";
        std::size_t at=0,count=0;
        while((at=json.find(marker,at))!=std::string::npos){
            at+=marker.size();json.insert(at,extension);at+=extension.size();++count;
        }
        require(count==2,"shared texture transform fixture marker");
        json.insert(1,R"("extensionsUsed":["KHR_texture_transform"],)");
    });
    Write(directory/"maps.glb",combined);
    Write(directory/"transform.glb",transformed);
}
void CheckTexture(const horizon::MaterialImageRgba8V1& image,horizon::ColorEncodingV1 encoding,
    const std::string& label){
    require(image.width==2&&image.height==2&&image.encoding==encoding&&
        image.rgba==std::vector<std::uint8_t>(gltf_render_fixture::kBaseColorPixels.begin(),gltf_render_fixture::kBaseColorPixels.end()),label);
}
void TestMaterialRoundTrip(){
    Scratch temp;std::string err;WriteTextureFixtures(temp.path);
    for(const bool transformed:{false,true}){
        const auto path=temp.path/(transformed?"transform.glb":"maps.glb"),cache=temp.path/(transformed?"transform.bgcache":"maps.bgcache");
        std::vector<ImportedStaticPart> imported,decoded;
        require(ImportStaticAssetParts(path.wstring(),imported,err)&&imported.size()==1,err);
        GeometryCacheBuilderV1 builder;require(builder.Append(0.,imported,err)&&builder.Save(cache,err),err);
        fs::remove(path);imported.clear(); // Only native cooked bytes remain.
        GeometryCacheSourceV1 src;
        require(src.Load(cache,err)&&src.SampleFrame(0,decoded,err)&&decoded.size()==1,err);
        const auto& mesh=decoded[0].mesh;
        require(mesh.material&&mesh.texcoords0.size()==3&&mesh.normals.size()==3,"decoded material and vertex streams missing");
        const auto& m=*mesh.material;
        using E=horizon::ColorEncodingV1;using A=horizon::TextureAddressV1;
        CheckTexture(m.baseColor,E::SRGB,"sRGB base map bytes");
        CheckTexture(m.metallicRoughness,E::Linear,"linear G=roughness B=metallic map bytes");
        require(m.baseColorFactor==std::array<float,4>{.5f,.25f,1.f,1.f}&&
            m.metallicFactor==.7f&&m.roughnessFactor==.8f&&m.wrapU==A::Clamp&&m.wrapV==A::Repeat&&
            m.metallicRoughnessWrapU==A::Repeat&&m.metallicRoughnessWrapV==A::Clamp,"factors and separate map wraps retained");
        if(transformed){
            for(const auto& uv:mesh.texcoords0)require(std::abs(uv[0]-1.125f)<1e-6&&std::abs(uv[1]-.75f)<1e-6,
                "shared affine transform must bake to UV0");
            require(m.normalMap.rgba.empty()&&m.emissive.rgba.empty(),"unreferenced maps not introduced");
        }else{
            CheckTexture(m.normalMap,E::Linear,"linear tangent space map bytes");
            CheckTexture(m.emissive,E::SRGB,"sRGB emissive map bytes");
            require(m.normalScale==.5f&&m.emissiveFactor==std::array<float,3>{.25f,.5f,1.f}&&
                m.normalWrapU==A::Repeat&&m.normalWrapV==A::Repeat&&m.emissiveWrapU==A::Repeat&&m.emissiveWrapV==A::Repeat,
                "normal and emissive factors/samplers retained");
            require(mesh.tangents.size()==3&&mesh.tangents[0]==MeshTangent{1,0,0,1},"authored tangent retained");
            for(const auto& uv:mesh.texcoords0)require(uv==MeshTexcoord{.75f,.75f},"authored UV retained");
        }
        // Independent expected base-color sample at the bottom-right texel,
        // with the sRGB transfer applied before factor multiplication.
        std::array<float,4> sample{};
        const auto uv=mesh.texcoords0[0];
        require(horizon::SampleMaterialImageLinearV1(m,uv[0],uv[1],sample),"CPU texture sampling");
        const auto srgb=[](double byte){const double q=byte/255.;return q<=.04045?q/12.92:std::pow((q+.055)/1.055,2.4);};
        require(std::abs(sample[0]-.5)<1e-6&&std::abs(sample[1])<1e-6&&
            std::abs(double(sample[2])-srgb(192.))<1e-6&&std::abs(sample[3]-1.f)<1e-6,
            "CPU base-color transform/sRGB sample disagrees with analytic texel");
        // Distinct linear channel semantics at the untransformed bottom-right
        // texel; retained bytes must not have been gamma corrected.
        if(!transformed)require(m.metallicRoughness.rgba[13]==0&&m.metallicRoughness.rgba[14]==192,
            "MR channel ordering disagrees with analytic texel");
    }
    std::cout<<"CACHE MATERIAL PASS four-map shared PNG, byte-exact RGBA, semantic sRGB/linear, independent map wraps, factors, tangent/UV, baked KHR_texture_transform, source-free reload and analytic CPU sample\n";
}
// Compare serialized native frame bytes, not just bounding boxes.
std::vector<std::uint8_t> FrameBytes(std::span<const ImportedStaticPart> parts){
    std::string err;std::vector<std::uint8_t> bytes;
    require(detail::EncodeCacheFramePartsV1(parts,bytes,err),err);
    return bytes;
}
void TestStreaming(){
    Scratch temp;std::string err;const auto file=temp.path/"stream.bgcache";
    auto p0=Make(-.5f),p1=Make(2.f),p2=Make(4.f,true);
    GeometryCacheBuilderV1 builder;
    require(builder.Append(-1.,std::span(&p0,1),err)&&builder.Append(.25,std::span(&p1,1),err)&&
        builder.Append(2.,std::span(&p2,1),err)&&builder.Save(file,err),err);
    const auto raw=Read(file);
    GeometryCacheSourceV1 eager,stream;
    require(eager.Load(file,err)&&stream.LoadStreaming(file,err)&&stream.IsStreaming()&&stream.WireVersion()==1u,err);
    auto stats=stream.StreamingStats();
    require(stats.fileBytes==raw.size()&&stats.validationBytesRead==raw.size()&&stats.retainedFrameBufferBytes==0&&
        stats.rangeReads==0&&stats.peakFrameBufferBytes<stats.fileBytes&&stats.peakFrameBufferBytes<=stats.maxFrameBytes,
        "stream initial retention or validation accounting");
    require(!eager.IsStreaming()&&eager.StreamingStats().fileBytes==0,"legacy eager mode changed");
    std::vector<ImportedStaticPart> a,b;
    for(const auto i:{2u,0u,2u,1u,1u,0u}){
        require(eager.SampleFrame(i,a,err)&&stream.SampleFrame(i,b,err)&&FrameBytes(a)==FrameBytes(b),"stream seek frame mismatch");
    }
    stats=stream.StreamingStats();
    require(stats.rangeReads==5&&stats.encodedFrameCacheHits==1&&stats.retainedFrameBufferBytes<=stats.maxFrameBytes,
        "one-entry frame cache accounting");
    for(double t:{-1.,-.5,.25,1.9,2.}){
        require(eager.Sample(t,a,err)&&stream.Sample(t,b,err)&&FrameBytes(a)==FrameBytes(b),"stream hold mismatch");
        auto ma=GeometryCacheInterpolationV1::ExactAuthored,mb=ma;
        require(eager.SampleInterpolated(t,a,ma,err)&&stream.SampleInterpolated(t,b,mb,err)&&ma==mb&&
            FrameBytes(a)==FrameBytes(b),"stream interpolated or fallback mismatch");
    }
    require(!stream.LoadStreaming(file,err,{32u})&&stream.Valid()&&stream.IsStreaming()&&stream.Samples().size()==3,
        "over-budget failed load must preserve prior source");
    require(!stream.LoadStreaming(file,err,{kGeometryCacheStreamFrameHardLimitV1+1u}),"unbounded frame option accepted");
    require(!stream.Sample(3.,b,err)&&b[0].mesh.vertices.size()==4,"invalid seek transaction");
    auto malformed=temp.path/"bad.bgcache";auto corrupt=raw;corrupt.back()^=0x40;Write(malformed,corrupt);
    require(!stream.LoadStreaming(malformed,err)&&stream.Samples().size()==3,"corrupt payload accepted, or previous source lost");
    corrupt=raw;corrupt.resize(corrupt.size()-1u);Write(malformed,corrupt);
    require(!stream.LoadStreaming(malformed,err),"truncated archive accepted");
    corrupt=raw;corrupt.push_back(0);Write(malformed,corrupt);
    require(!stream.LoadStreaming(malformed,err),"appended archive bytes accepted");
    corrupt=raw;for(unsigned i=28;i<32;++i)corrupt[i]=0xff;
    auto crc=detail::CacheCrc32V1(std::span<const std::uint8_t>(corrupt).subspan(24));
    for(unsigned i=0;i<4;++i)corrupt[20+i]=static_cast<std::uint8_t>(crc>>(8*i));
    Write(malformed,corrupt);require(!stream.LoadStreaming(malformed,err),"forged frame count with valid CRC accepted");
    // Mutate an uncached frame after validation. If OS denies a writer, its
    // file-sharing policy is an extra defense; Linux exercises the CRC path.
    require(stream.SampleFrame(0,b,err),err);const auto original=FrameBytes(b);
    std::fstream mutate(file,std::ios::binary|std::ios::in|std::ios::out);
    if(mutate){
        mutate.seekp(-1,std::ios::end);const char byte=static_cast<char>(raw.back()^0x40);
        mutate.write(&byte,1);mutate.flush();
        if(mutate){
            mutate.close();
            require(!stream.SampleFrame(2,b,err)&&FrameBytes(b)==original,"post-validation mutation accepted or poisoned output");
            require(stream.SampleFrame(0,b,err)&&FrameBytes(b)==original,"unmodified sample after mutation failed");
            std::cout<<"CACHE STREAM MUTATION CRC PASS\n";
        }else std::cout<<"CACHE STREAM MUTATION WRITER REFUSED BY OS\n";
    }else std::cout<<"CACHE STREAM MUTATION WRITER REFUSED BY OS\n";
    std::cout<<"CACHE STREAM PASS one-frame bounded validated scan, range seeks, cache hit, eager equivalence, corruption/limits/transaction\n";
}
void TestVisibilityV2(){
    Scratch temp;std::string err;const auto file=temp.path/"visibility.bgcache";
    const auto p0=Make(-.5f),p1=Make(2.f);
    GeometryCacheBuilderV1 legacy;
    require(!legacy.Append(0.,{},err)&&legacy.Count()==0,"legacy v1 empty accepted");
    GeometryCacheBuilderV1 all(GeometryCacheOriginV1::ExplicitSamples,GeometryCacheEmptyPolicyV1::AllowVisibilityV2);
    require(all.Append(0.,{},err)&&!all.Save(file,err),"all-empty clip accepted");
    GeometryCacheBuilderV1 b(GeometryCacheOriginV1::ExplicitSamples,GeometryCacheEmptyPolicyV1::AllowVisibilityV2);
    require(b.Append(0.,std::span(&p0,1),err)&&b.Append(1.,{},err)&&b.Append(2.,{},err)&&
        b.Append(3.,std::span(&p1,1),err)&&b.Save(file,err),err);
    const auto raw=Read(file);require(raw.at(8)==2,"empty frame clip did not select wire v2");
    for(bool streaming:{false,true}){
        GeometryCacheSourceV1 src;
        require((streaming?src.LoadStreaming(file,err):src.Load(file,err))&&src.WireVersion()==2u,err);
        const auto& empty=src.Samples()[1];
        require(empty.partCount==0&&empty.vertexCount==0&&empty.triangleCount==0&&
            empty.low==std::array<float,3>{}&&empty.high==std::array<float,3>{},"empty visibility bounds/metadata");
        std::vector<ImportedStaticPart> out;
        require(src.Sample(.9,out,err)&&out.size()==1,"visible before authored hide");
        require(src.Sample(1.,out,err)&&out.empty(),"hide exact");
        require(src.Sample(2.9,out,err)&&out.empty(),"hide held");
        require(src.Sample(3.,out,err)&&out.size()==1&&out[0].mesh.vertices[0].position[0]==2.f,"visible again exact");
        auto mode=GeometryCacheInterpolationV1::ExactAuthored;
        require(src.SampleInterpolated(.5,out,mode,err)&&out.size()==1&&mode==GeometryCacheInterpolationV1::IncompatibleHold,
            "visible to hidden authored hold");
        require(src.SampleInterpolated(1.,out,mode,err)&&out.empty()&&mode==GeometryCacheInterpolationV1::ExactAuthored,
            "exact empty interpolation");
        require(src.SampleInterpolated(1.5,out,mode,err)&&out.empty()&&mode==GeometryCacheInterpolationV1::IncompatibleHold,
            "empty to empty hold");
        require(src.SampleInterpolated(2.5,out,mode,err)&&out.empty()&&mode==GeometryCacheInterpolationV1::IncompatibleHold,
            "hidden to visible authored hold");
    }
    auto forged=raw;forged[8]=1u;Write(file,forged);GeometryCacheSourceV1 refused;
    require(!refused.Load(file,err)&&!refused.LoadStreaming(file,err),"v1 zero-part frame accepted");
    GeometryCacheBuilderV1 noEmpty(GeometryCacheOriginV1::ExplicitSamples,GeometryCacheEmptyPolicyV1::AllowVisibilityV2);
    require(noEmpty.Append(0.,std::span(&p0,1),err)&&noEmpty.Save(file,err),"visible-only opt-in save");
    forged=Read(file);require(forged[8]==1u,"visible-only opt-in must remain v1");
    forged[8]=2u;Write(file,forged);
    require(!refused.Load(file,err)&&!refused.LoadStreaming(file,err),"noncanonical all-visible v2 accepted");
    std::cout<<"CACHE VISIBILITY V2 PASS exact visible/empty/visible, finite empty bounds, v1 rejection, hold and streaming parity\n";
}
void WriteStreamingFixtures(const fs::path& directory){
    require(fs::create_directories(directory),"stream fixture folder must be new");
    std::string err;GeometryCacheBuilderV1 visibility(GeometryCacheOriginV1::ExplicitSamples,GeometryCacheEmptyPolicyV1::AllowVisibilityV2);
    auto p0=Make(-.5f,true),p1=Make(2.f,true);
    require(visibility.Append(0.,std::span(&p0,1),err)&&visibility.Append(1.,{},err)&&
        visibility.Append(2.,std::span(&p1,1),err)&&visibility.Save(directory/"visibility-v2.bgcache",err),err);
    GeometryCacheBuilderV1 stress;
    auto mat=std::make_shared<horizon::MaterialAssetV1>(*p0.mesh.material);
    mat->baseColor.width=512;mat->baseColor.height=512;mat->baseColor.rgba.resize(512u*512u*4u);
    for(std::size_t i=0;i<mat->baseColor.rgba.size();++i)mat->baseColor.rgba[i]=static_cast<std::uint8_t>(i%251u);
    p0.mesh.material=mat;
    for(unsigned i=0;i<64u;++i){
        require(stress.Append(double(i)/24.,std::span(&p0,1),err),err);
        for(auto& v:p0.mesh.vertices)v.position[0]+=.125f;
    }
    require(stress.Save(directory/"streaming-stress.bgcache",err),err);
    std::cout<<"STREAM FIXTURES GENERATED (64 samples x 1 MiB embedded texture)\n";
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
void TestSourceLifecycle(){
    Scratch temp;std::string err;
    const auto part=Make(7.f);
    const auto sentinel=Make(99.f);
    std::vector<ImportedStaticPart> out{sentinel};
    auto mode=GeometryCacheInterpolationV1::IncompatibleHold;
    const auto missing=temp.path/"missing.bgcache";
    GeometryCacheSourceV1 src;
    auto unchanged=[&]{
        return out.size()==1&&out[0].mesh.vertices[0].position[0]==99.f&&
            mode==GeometryCacheInterpolationV1::IncompatibleHold;
    };
    auto checkUnloaded=[&]{
        require(!src.Valid()&&src.Samples().empty(),"unloaded source must have no samples");
        require(!src.Sample(0.,out,err)&&unchanged(),"unloaded hold changes output");
        require(!src.SampleInterpolated(0.,out,mode,err)&&unchanged(),"unloaded interpolation changes output");
    };
    checkUnloaded();
    require(!src.Load(missing,err)&&!src.LoadStreaming(missing,err),"missing source accepted");
    checkUnloaded();
    GeometryCacheBuilderV1 builder;
    const auto valid=temp.path/"valid.bgcache";
    require(builder.Append(2.,std::span(&part,1),err)&&builder.Save(valid,err),err);
    for(const bool streaming:{false,true}){
        require((streaming?src.LoadStreaming(valid,err):src.Load(valid,err))&&src.Samples().size()==1,err);
        require(!src.Load(missing,err)&&!src.LoadStreaming(missing,err)&&
            src.Valid()&&src.IsStreaming()==streaming&&src.Samples().size()==1,"failed replacement lost valid source");
        require(src.Sample(2.,out,err)&&out[0].mesh.vertices[0].position[0]==7.f,err);
        require(src.SampleInterpolated(2.,out,mode,err)&&mode==GeometryCacheInterpolationV1::ExactAuthored&&
            out[0].mesh.vertices[0].position[0]==7.f,err);
    }
    GeometryCacheSourceV1 moved=std::move(src);
    require(moved.Valid()&&moved.Samples().size()==1&&moved.Sample(2.,out,err),err);
    out={sentinel};mode=GeometryCacheInterpolationV1::IncompatibleHold;
    checkUnloaded();
    std::cout<<"CACHE LIFECYCLE PASS default, failed replacement, eager and streaming single samples, moved-from source\n";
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
int main(int argc,char** argv){
    try{
        if(argc==3&&std::string_view(argv[1])=="--write-texture-fixtures"){
            const fs::path dir(argv[2]);require(fs::create_directories(dir),"texture fixture folder must be new");
            WriteTextureFixtures(dir);return 0;
        }
        if(argc==3&&std::string_view(argv[1])=="--write-stream-fixtures"){
            WriteStreamingFixtures(fs::path(argv[2]));return 0;
        }
        if(argc!=1)return 2;
        TestSourceLifecycle();Test();TestInterpolation();TestMaterialRoundTrip();TestStreaming();TestVisibilityV2();return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
