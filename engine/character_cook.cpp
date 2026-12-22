#include "character_cook.h"
#include "animation_runtime.h"
#include "asset_import.h"
#include "fbx_skin_import.h"
#include "skin_deform.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <set>
#include <type_traits>
#include <utility>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace black {
namespace {
constexpr std::size_t MaxBytes=256u*1024u*1024u, Header=24, MaxNodes=8192,
    MaxParts=4096,MaxSkins=32768,MaxVertices=2'000'000,MaxIndices=6'000'000,
    MaxMorphs=64,MaxClips=256,MaxFrames=432001,MaxNodeSamples=1'000'000;
constexpr std::array<std::uint8_t,8> Magic{'B','L','A','C','K','C','H','R'};
bool Fail(std::string& error,const char* text) {error=text;return false;}
struct FrameNode {math::Mat4 local,world,geometry;};
struct Frame {std::vector<FrameNode> nodes;std::vector<float> weights;};
struct Data {
    std::uint32_t rate=0,format=0; // rig: 1 glTF, 2 FBX; static: 3 glTF, 4 FBX, 5 OBJ
    std::vector<ImportedMotionNodeV1> rest;
    std::vector<ImportedMotionClipV1> clips;
    std::vector<CookedCharacterSkinV1> skins;
    std::vector<ImportedSkinnedPartV1> parts;
    MorphWeightsV1 restMorph;
    std::vector<std::vector<Frame>> frames;
};

std::uint32_t Crc(std::span<const std::uint8_t> bytes) noexcept {
    // ISO-HDLC CRC-32: corruption check, not an authenticity signature.
    static constexpr auto table=[] {
        std::array<std::uint32_t,256> result{};
        for(std::uint32_t i=0;i<256;++i) {
            auto c=i;
            for(int j=0;j<8;++j)c=(c>>1)^((0u-(c&1u))&0xedb88320u);
            result[i]=c;
        }
        return result;
    }();
    std::uint32_t crc=0xffffffffu;
    for(auto byte:bytes)crc=(crc>>8)^table[(crc^byte)&255u];
    return ~crc;
}

class Archive {
public:
    Archive(std::vector<std::uint8_t>& bytes,bool reading):bytes_(bytes),reading_(reading){}
    bool Reading() const noexcept {return reading_;}
    bool Ok() const noexcept {return ok_;}
    bool Complete() const noexcept {return ok_&&(!reading_||pos_==bytes_.size());}
    std::size_t Remaining() const noexcept {return reading_?bytes_.size()-pos_:MaxBytes-bytes_.size();}
    void Bad() noexcept {ok_=false;}
    bool Raw(std::uint8_t* v,std::size_t count) {
        if(!ok_||count>Remaining()){Bad();return false;}
        if(!count)return true;
        if(reading_){std::copy_n(bytes_.data()+pos_,count,v);pos_+=count;}
        else bytes_.insert(bytes_.end(),v,v+count);
        return true;
    }
    template<class T> void UInt(T& v) {
        static_assert(std::is_unsigned_v<T>);
        std::array<std::uint8_t,sizeof(T)> raw{};
        if(!reading_)for(std::size_t i=0;i<raw.size();++i)raw[i]=static_cast<std::uint8_t>(v>>(8*i));
        if(!Raw(raw.data(),raw.size()))return;
        if(reading_){
            std::uint64_t x=0;
            for(std::size_t i=0;i<raw.size();++i)x|=std::uint64_t(raw[i])<<(8*i);
            v=static_cast<T>(x);
        }
    }
    template<class F,class U> void Floating(F& v) {
        U bits{};
        if(!reading_)bits=std::bit_cast<U>(v);
        UInt(bits);
        if(reading_&&ok_)v=std::bit_cast<F>(bits);
        if(!std::isfinite(v))Bad();
    }
    void Float(float& v){Floating<float,std::uint32_t>(v);}
    void Double(double& v){Floating<double,std::uint64_t>(v);}
    void Bool(bool& v) {
        std::uint8_t x=v?1:0;UInt(x);
        if(x>1)Bad();
        if(reading_)v=x!=0;
    }
    template<class E> void Enum(E& v) {
        std::uint8_t x=static_cast<std::uint8_t>(v);UInt(x);
        if(reading_)v=static_cast<E>(x);
    }
    void String(std::string& v) {
        std::uint32_t n=reading_?0:static_cast<std::uint32_t>(v.size());
        if(!reading_&&v.size()>4096){Bad();return;}
        UInt(n);
        if(!ok_||n>4096||n>Remaining()){Bad();return;}
        if(reading_)v.resize(n);
        Raw(reinterpret_cast<std::uint8_t*>(v.data()),n);
    }
    template<class T,class Fn> void Vec(std::vector<T>& v,std::size_t max,
                                      std::size_t minBytes,Fn fn) {
        if(!ok_||(!reading_&&v.size()>max)){Bad();return;}
        std::uint32_t n=reading_?0:static_cast<std::uint32_t>(v.size());UInt(n);
        if(!ok_||n>max||(minBytes&&n>Remaining()/minBytes)){Bad();return;}
        if(reading_)v.resize(n);
        for(auto& x:v){fn(x);if(!ok_)break;}
    }
    void Bytes(std::vector<std::uint8_t>& v,std::size_t max){
        if(!ok_||(!reading_&&v.size()>max)){Bad();return;}
        std::uint32_t n=reading_?0:static_cast<std::uint32_t>(v.size());UInt(n);
        if(!ok_||n>max||n>Remaining()){Bad();return;}
        if(reading_)v.resize(n);
        Raw(v.data(),v.size());
    }
    template<class T> void Floats(T& array){for(auto& x:array)Float(x);}
    void Matrix(math::Mat4& m){Floats(m.values);}
private:
    std::vector<std::uint8_t>& bytes_;
    bool reading_=false,ok_=true;
    std::size_t pos_=0;
};

void Material(Archive& ar,std::shared_ptr<const horizon::MaterialAssetV1>& ptr) {
    bool present=bool(ptr);ar.Bool(present);
    if(!ar.Ok()||!present)return;
    horizon::MaterialAssetV1 m;
    if(!ar.Reading())m=*ptr;
    auto image=[&](horizon::MaterialImageRgba8V1& x){
        ar.UInt(x.width);ar.UInt(x.height);ar.Enum(x.encoding);
        const std::uint64_t expected=std::uint64_t(x.width)*x.height*4u;
        if(x.width>8192||x.height>8192||expected>64u*1024u*1024u){ar.Bad();return;}
        ar.Bytes(x.rgba,static_cast<std::size_t>(expected));
        if(!horizon::ValidateMaterialImageRgba8V1(x))ar.Bad();
    };
    ar.Floats(m.baseColorFactor);ar.Float(m.metallicFactor);ar.Float(m.roughnessFactor);
    ar.Enum(m.wrapU);ar.Enum(m.wrapV);image(m.baseColor);
    ar.Enum(m.metallicRoughnessWrapU);ar.Enum(m.metallicRoughnessWrapV);image(m.metallicRoughness);
    ar.Enum(m.normalWrapU);ar.Enum(m.normalWrapV);ar.Float(m.normalScale);image(m.normalMap);
    ar.Floats(m.emissiveFactor);ar.Enum(m.emissiveWrapU);ar.Enum(m.emissiveWrapV);image(m.emissive);
    ar.Enum(m.alphaMode);ar.Float(m.alphaCutoff);ar.Bool(m.doubleSided);
    ar.Bool(m.bakedVertexOcclusionV1);ar.Bool(m.nativeThinGlassV1);
    ar.Bool(m.nativePackedTerrainDetailV1);ar.Bool(m.nativePackedTerrainNormalV1);
    ar.Bool(m.nativePackedTerrainPortableFilterV1);ar.Bool(m.nativePackedTerrainAdaptiveFilterV1);
    if(!horizon::ValidateMaterialAssetV1(m)){ar.Bad();return;}
    if(ar.Reading()&&ar.Ok())ptr=std::make_shared<const horizon::MaterialAssetV1>(std::move(m));
}
void Mesh(Archive& ar,MeshData& m) {
    ar.Vec(m.vertices,MaxVertices,24,[&](auto& v){ar.Floats(v.position);ar.Floats(v.color);});
    ar.Vec(m.indices,MaxIndices,4,[&](auto& i){ar.UInt(i);});
    const auto n=m.vertices.size();
    ar.Vec(m.normals,n,12,[&](auto& v){ar.Floats(v);});
    ar.Vec(m.tangents,n,16,[&](auto& v){ar.Floats(v);});
    ar.Vec(m.texcoords0,n,8,[&](auto& v){ar.Floats(v);});
    ar.Vec(m.jointIndices,n,8,[&](auto& v){for(auto& i:v)ar.UInt(i);});
    ar.Vec(m.jointWeights,n,16,[&](auto& v){ar.Floats(v);});
    ar.Vec(m.jointIndices1,n,8,[&](auto& v){for(auto& i:v)ar.UInt(i);});
    ar.Vec(m.jointWeights1,n,16,[&](auto& v){ar.Floats(v);});
    ar.Vec(m.triangleMaterialIds,m.indices.size()/3,4,[&](auto& i){ar.UInt(i);});
    ar.Float(m.pbrMetallic);ar.Float(m.pbrRoughness);Material(ar,m.material);
}
std::size_t FrameCount(const ImportedMotionClipV1& clip,std::uint32_t rate) noexcept {
    if(!std::isfinite(clip.startSeconds)||!std::isfinite(clip.durationSeconds)||
       clip.durationSeconds<0||clip.durationSeconds>3600||!rate||rate>120)return 0;
    return static_cast<std::size_t>(std::ceil(clip.durationSeconds*rate))+1u;
}
std::size_t WeightCount(const MorphWeightsV1& weights) {
    std::size_t count=0;
    for(const auto& row:weights)count+=row.size();
    return count;
}
void Transfer(Archive& ar,Data& d) {
    ar.UInt(d.rate);ar.UInt(d.format);
    if(!d.rate||d.rate>120||d.format<1||d.format>5){ar.Bad();return;}
    ar.Vec(d.rest,MaxNodes,208,[&](auto& n){
        ar.UInt(n.sourceId);ar.UInt(n.parentIndex);ar.String(n.name);
        ar.Bool(n.mesh);ar.Bool(n.bone);ar.Bool(n.camera);ar.Bool(n.light);
        ar.Matrix(n.local);ar.Matrix(n.world);ar.Matrix(n.geometryWorld);
    });
    if(!ar.Ok()||d.rest.empty()){ar.Bad();return;}
    ar.Vec(d.clips,MaxClips,20,[&](auto& c){
        ar.String(c.name);ar.Double(c.startSeconds);ar.Double(c.durationSeconds);
        if(!FrameCount(c,d.rate))ar.Bad();
    });
    ar.Vec(d.skins,MaxSkins,24,[&](auto& s){
        ar.String(s.name);ar.UInt(s.skeletonNode);ar.UInt(s.sourceId);
        ar.Vec(s.joints,MaxNodes,4,[&](auto& j){ar.UInt(j);});
        ar.Vec(s.jointSourceIds,MaxNodes,4,[&](auto& j){ar.UInt(j);});
        ar.Vec(s.clusters,MaxNodes,4,[&](auto& j){ar.UInt(j);});
        ar.Vec(s.inverseBind,MaxNodes,64,[&](auto& m){ar.Matrix(m);});
    });
    ar.Vec(d.parts,MaxParts,60,[&](auto& p){
        ar.UInt(p.nodeIndex);ar.UInt(p.meshIndex);ar.UInt(p.primitiveIndex);ar.UInt(p.skinIndex);
        Mesh(ar,p.bindMesh);
        ar.Vec(p.morphTargets,MaxMorphs,16,[&](auto& m){
            ar.String(m.name);
            auto stream=[&](auto& v){ar.Vec(v,p.bindMesh.vertices.size(),12,[&](auto& x){ar.Floats(x);});};
            stream(m.position);stream(m.normal);stream(m.tangent);
        });
    });
    ar.Vec(d.restMorph,d.rest.size(),4,[&](auto& row){
        ar.Vec(row,MaxMorphs,4,[&](auto& w){ar.Float(w);});
    });
    if(!ar.Ok()||d.restMorph.size()!=d.rest.size()){ar.Bad();return;}
    const auto wc=WeightCount(d.restMorph);
    const auto stride=d.rest.size()*192u+wc*4u;
    if(ar.Reading())d.frames.resize(d.clips.size());
    if(d.frames.size()!=d.clips.size()){ar.Bad();return;}
    std::size_t nodeSamples=0;
    for(std::size_t c=0;c<d.clips.size();++c) {
        auto& frames=d.frames[c];
        const auto count=FrameCount(d.clips[c],d.rate);
        if(!count||count>MaxFrames||count>(MaxNodeSamples-nodeSamples)/d.rest.size()||
           count>ar.Remaining()/stride){ar.Bad();return;}
        nodeSamples+=count*d.rest.size();
        if(ar.Reading())frames.resize(count);
        if(frames.size()!=count){ar.Bad();return;}
        for(auto& frame:frames) {
            if(ar.Reading()){
                frame.nodes.resize(d.rest.size());frame.weights.resize(wc);
            }
            if(frame.nodes.size()!=d.rest.size()||frame.weights.size()!=wc){ar.Bad();return;}
            for(auto& n:frame.nodes){ar.Matrix(n.local);ar.Matrix(n.world);ar.Matrix(n.geometry);}
            for(auto& w:frame.weights)ar.Float(w);
            if(!ar.Ok())return;
        }
    }
}

bool Affine(const math::Mat4& m) noexcept {
    return std::all_of(m.values.begin(),m.values.end(),[](float v){return std::isfinite(v);})&&
           m.at(0,3)==0&&m.at(1,3)==0&&m.at(2,3)==0&&m.at(3,3)==1;
}
bool PoseIdentity(const std::vector<ImportedMotionNodeV1>& rest,
                  std::span<const ImportedMotionNodeV1> pose) {
    if(pose.size()!=rest.size())return false;
    for(std::size_t n=0;n<rest.size();++n) {
        const auto& a=rest[n];const auto& b=pose[n];
        if(a.sourceId!=b.sourceId||a.parentIndex!=b.parentIndex||a.name!=b.name||
           a.mesh!=b.mesh||a.bone!=b.bone||a.camera!=b.camera||a.light!=b.light||
           !Affine(b.local)||!Affine(b.world)||!Affine(b.geometryWorld))return false;
    }
    return true;
}
bool WeightShape(const MorphWeightsV1& rest,const MorphWeightsV1& weights) {
    if(rest.size()!=weights.size())return false;
    for(std::size_t i=0;i<rest.size();++i)
        if(rest[i].size()!=weights[i].size()||
           !std::all_of(weights[i].begin(),weights[i].end(),[](float x){return std::isfinite(x);}))return false;
    return true;
}
std::vector<ImportedMotionNodeV1> Pose(const Data& d,const Frame& frame) {
    auto output=d.rest;
    for(std::size_t i=0;i<output.size();++i) {
        output[i].local=frame.nodes[i].local;output[i].world=frame.nodes[i].world;
        output[i].geometryWorld=frame.nodes[i].geometry;
    }
    return output;
}
MorphWeightsV1 Weights(const Data& d,const Frame& frame) {
    auto output=d.restMorph;std::size_t index=0;
    for(auto& row:output)for(auto& x:row)x=frame.weights[index++];
    return output;
}
bool Deform(const Data& d,std::span<const ImportedMotionNodeV1> pose,const MorphWeightsV1& weights,
            std::vector<DeformedSkinPartV1>& output,std::string& error) {
    if(!PoseIdentity(d.rest,pose)||!WeightShape(d.restMorph,weights))
        return Fail(error,"Cooked character pose/weight shape mismatch");
    std::vector<std::vector<math::Mat4>> palettes(d.skins.size());
    for(std::size_t i=0;i<d.skins.size();++i)
        if(!BuildSkinPaletteWorldV1(pose,d.skins[i].joints,d.skins[i].inverseBind,palettes[i],error))return false;
    std::vector<DeformedSkinPartV1> result;result.reserve(d.parts.size());
    for(const auto& part:d.parts) {
        DeformedSkinPartV1 dst{part.nodeIndex,part.meshIndex,part.primitiveIndex,part.skinIndex,{}};
        MeshData morphed;
        const MeshData* mesh=&part.bindMesh;
        if(!part.morphTargets.empty()) {
            if(!MorphBindMeshV1(part,weights[part.nodeIndex],morphed,error))return false;
            mesh=&morphed;
        }
        if(part.skinIndex==UINT32_MAX) {
            // Standalone morph geometry follows format-specific geometryWorld
            // (glTF stores it equal to world; FBX may have geometric offsets).
            const auto& world=pose[part.nodeIndex].geometryWorld;
            if(mesh!=&morphed) {
                if(d.format<3)return Fail(error,"Missing cooked morph-only geometry");
                constexpr std::array<float,16> identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
                // Static import adapters have already baked authored transforms.
                // Preserve data byte-exact at rest; an explicitly supplied pose
                // can move a part via the same validated affine deformation path.
                if(world.values==identity) {
                    dst.worldMesh=part.bindMesh;result.push_back(std::move(dst));continue;
                }
                morphed=part.bindMesh;
            }
            const double a=world.at(0,0),b=world.at(0,1),c=world.at(0,2),
                         x=world.at(1,0),y=world.at(1,1),z=world.at(1,2),
                         u=world.at(2,0),v=world.at(2,1),w=world.at(2,2);
            const double det=a*(y*w-z*v)-b*(x*w-z*u)+c*(x*v-y*u);
            if(!std::isfinite(det)||det==0)return Fail(error,"Invalid cooked morph-only transform");
            morphed.jointIndices.assign(morphed.vertices.size(),MeshJointIndices{0,0,0,0});
            morphed.jointWeights.assign(morphed.vertices.size(),MeshJointWeights{1,0,0,0});
            const std::array<math::Mat4,1> palette{world};
            if(!DeformSkinMeshWorldV1(morphed,palette,dst.worldMesh,error))return false;
            if(det<0)for(std::size_t i=0;i<dst.worldMesh.indices.size();i+=3)
                std::swap(dst.worldMesh.indices[i+1],dst.worldMesh.indices[i+2]);
        } else if(!DeformSkinMeshWorldV1(*mesh,palettes[part.skinIndex],dst.worldMesh,error))return false;
        result.push_back(std::move(dst));
    }
    output=std::move(result);error.clear();return true;
}
bool ValidateData(const Data& d,std::string& error) {
    if(!d.rate||d.rate>120||d.format<1||d.format>5||d.rest.empty()||d.rest.size()>MaxNodes||
       d.parts.empty()||d.parts.size()>MaxParts||d.skins.size()>MaxSkins||
       d.restMorph.size()!=d.rest.size()||d.clips.size()>MaxClips||d.clips.size()!=d.frames.size())
        return Fail(error,"Invalid cooked character table sizes");
    const bool staticAsset=d.format>=3;
    if(staticAsset&&(d.rate!=1||!d.skins.empty()||d.rest.size()!=d.parts.size()||
       d.clips.size()!=1||d.clips[0].name!="Static"||d.clips[0].startSeconds!=0||
       d.clips[0].durationSeconds!=1))
        return Fail(error,"Invalid cooked static asset contract");
    constexpr std::array<float,16> identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    std::set<std::uint32_t> ids;
    for(std::size_t n=0;n<d.rest.size();++n) {
        const auto& node=d.rest[n];
        if(!ids.insert(node.sourceId).second||node.name.size()>4096||
           (node.parentIndex!=UINT32_MAX&&node.parentIndex>=d.rest.size())||
           d.restMorph[n].size()>MaxMorphs||!Affine(node.local)||!Affine(node.world)||!Affine(node.geometryWorld))
            return Fail(error,"Invalid cooked rest pose metadata");
        if(staticAsset&&(node.sourceId!=n||node.parentIndex!=UINT32_MAX||!node.mesh||node.bone||
           node.camera||node.light||node.local.values!=identity||node.world.values!=identity||
           node.geometryWorld.values!=identity||!d.restMorph[n].empty()))
            return Fail(error,"Cooked static node metadata is not identity");
        for(float w:d.restMorph[n])if(!std::isfinite(w))return Fail(error,"Nonfinite cooked rest weight");
    }
    // Existing animation validator checks hierarchy, local/world consistency,
    // nonsingular geometry offsets, and transactional pose compatibility.
    std::vector<ImportedMotionNodeV1> blended;
    if(!BlendImportedPosesV1(d.rest,d.rest,0,blended,error))return false;
    std::size_t jointBudget=32768;
    for(const auto& skin:d.skins) {
        const auto n=skin.joints.size();
        if(!n||n>jointBudget||n!=skin.inverseBind.size()||n!=skin.jointSourceIds.size()||
           (!skin.clusters.empty()&&n!=skin.clusters.size())||
           (skin.skeletonNode!=UINT32_MAX&&skin.skeletonNode>=d.rest.size()))
            return Fail(error,"Invalid cooked skin metadata");
        jointBudget-=n;
        std::set<std::uint32_t> unique;
        for(std::size_t i=0;i<n;++i)
            if(skin.joints[i]>=d.rest.size()||!unique.insert(skin.joints[i]).second||
               skin.jointSourceIds[i]!=d.rest[skin.joints[i]].sourceId||!Affine(skin.inverseBind[i]))
                return Fail(error,"Invalid cooked joint identity or inverse bind");
    }
    std::size_t leftV=MaxVertices,leftI=MaxIndices,leftMorph=8'000'000,leftTextures=128u*1024u*1024u;
    std::set<std::array<std::uint32_t,4>> identities;
    for(const auto& part:d.parts) {
        if(part.nodeIndex>=d.rest.size()||
           !identities.insert({part.nodeIndex,part.meshIndex,part.primitiveIndex,part.skinIndex}).second||
           (part.skinIndex!=UINT32_MAX&&part.skinIndex>=d.skins.size())||
           part.morphTargets.size()!=d.restMorph[part.nodeIndex].size())
            return Fail(error,"Invalid cooked part identities");
        const auto& m=part.bindMesh;const auto n=m.vertices.size();
        if(!n||n>leftV||m.indices.empty()||m.indices.size()>leftI||m.indices.size()%3||
           !ValidateMeshAttributeStreams(m)||
           (!staticAsset&&!m.tangents.empty()&&m.normals.empty())||
           (part.skinIndex==UINT32_MAX?(!m.jointIndices.empty()||(!staticAsset&&part.morphTargets.empty())):m.jointIndices.size()!=n))
            return Fail(error,"Invalid cooked bind mesh");
        if(staticAsset&&(part.skinIndex!=UINT32_MAX||part.meshIndex!=part.nodeIndex||
           part.primitiveIndex!=0||!part.morphTargets.empty()))
            return Fail(error,"Static cooked part contains unexpected deformers");
        leftV-=n;leftI-=m.indices.size();
        for(const auto& v:m.vertices) {
            for(float x:v.position)if(!std::isfinite(x))return Fail(error,"Invalid cooked vertex");
            for(float x:v.color)if(!std::isfinite(x))return Fail(error,"Invalid cooked vertex color");
        }
        for(const auto i:m.indices)if(i>=n)return Fail(error,"Cooked mesh index outside vertex stream");
        if(part.skinIndex!=UINT32_MAX) {
            const auto count=d.skins[part.skinIndex].joints.size();
            for(const auto* stream:{&m.jointIndices,&m.jointIndices1})
                for(const auto& row:*stream)for(auto j:row)
                    if(j>=count)return Fail(error,"Cooked skin index outside palette");
        }
        if(m.material)for(const auto* image:{&m.material->baseColor,&m.material->metallicRoughness,
                                              &m.material->normalMap,&m.material->emissive}) {
            if(image->rgba.size()>leftTextures)return Fail(error,"Cooked aggregate texture budget exceeded");
            leftTextures-=image->rgba.size();
        }
        for(const auto& morph:part.morphTargets) {
            if((morph.position.empty()&&morph.normal.empty()&&morph.tangent.empty())||
               (!morph.normal.empty()&&m.normals.empty())||(!morph.tangent.empty()&&m.tangents.empty()))
                return Fail(error,"Invalid cooked morph semantics");
            for(const auto* stream:{&morph.position,&morph.normal,&morph.tangent}) {
                if(stream->empty())continue;
                if(stream->size()!=n||n>leftMorph)return Fail(error,"Cooked morph stream budget");
                leftMorph-=n;
                for(const auto& row:*stream)for(float w:row)
                    if(!std::isfinite(w))return Fail(error,"Invalid cooked morph delta");
            }
        }
    }
    std::vector<DeformedSkinPartV1> restGeometry;
    if(!Deform(d,d.rest,d.restMorph,restGeometry,error))return false;
    const auto wc=WeightCount(d.restMorph);
    std::size_t samples=0;
    for(std::size_t i=0;i<d.clips.size();++i) {
        const auto count=FrameCount(d.clips[i],d.rate);
        if(!count||count!=d.frames[i].size()||count>(MaxNodeSamples-samples)/d.rest.size())
            return Fail(error,"Cooked clip frame count exceeds budget");
        samples+=count*d.rest.size();
        std::vector<ImportedMotionNodeV1> previous;
        for(const auto& frame:d.frames[i]) {
            if(frame.nodes.size()!=d.rest.size()||frame.weights.size()!=wc||
               !std::all_of(frame.weights.begin(),frame.weights.end(),[](float w){return std::isfinite(w);}))
                return Fail(error,"Invalid cooked frame shape");
            auto next=Pose(d,frame);
            if(!PoseIdentity(d.rest,next))return Fail(error,"Invalid cooked frame pose");
            if(staticAsset)for(const auto& node:next)
                if(node.local.values!=identity||node.world.values!=identity||node.geometryWorld.values!=identity)
                    return Fail(error,"Static cooked clip contains unexpected animation");
            // Refuse to cook between samples that cannot be represented by
            // local TRS (e.g. sheared bases or changing geometry offsets).
            if(previous.empty()) {
                if(!BlendImportedPosesV1(next,next,0,blended,error))return false;
            } else if(!BlendImportedPosesV1(previous,next,.5,blended,error))return false;
            previous=std::move(next);
        }
    }
    error.clear();return true;
}
template<class Source> bool BakeSource(const Source& source,std::uint32_t rate,
                                       std::uint32_t format,Data& d,std::string& error) {
    d.rate=rate;d.format=format;d.rest=source.RestPose();d.clips=source.Clips();
    d.parts=source.Parts();d.restMorph=source.RestMorphWeights();
    for(std::size_t i=0;i<source.Skins().size();++i) {
        const auto& s=source.Skins()[i];
        CookedCharacterSkinV1 skin;
        skin.name=s.name;skin.joints=s.joints;skin.inverseBind=s.inverseBind;
        if constexpr(requires{s.skeletonNode;}) {
            skin.skeletonNode=s.skeletonNode;skin.sourceId=static_cast<std::uint32_t>(i);
            for(auto j:s.joints) {
                if(j>=d.rest.size())return Fail(error,"Invalid source skin joint");
                skin.jointSourceIds.push_back(d.rest[j].sourceId);
            }
        } else {
            skin.sourceId=s.sourceId;skin.jointSourceIds=s.jointSourceIds;skin.clusters=s.clusters;
        }
        d.skins.push_back(std::move(skin));
    }
    if(d.rest.empty()||d.rest.size()>MaxNodes||d.restMorph.size()!=d.rest.size()||
       d.clips.size()>MaxClips)return Fail(error,"Source tables exceed cook bounds");
    const auto wc=WeightCount(d.restMorph),stride=d.rest.size()*192u+wc*4u;
    std::size_t samples=0,bytesLeft=MaxBytes-Header;
    d.frames.resize(d.clips.size());
    for(std::size_t c=0;c<d.clips.size();++c) {
        const auto count=FrameCount(d.clips[c],rate);
        if(!count||count>MaxFrames||count>(MaxNodeSamples-samples)/d.rest.size()||
           count>bytesLeft/stride)return Fail(error,"Character animation exceeds baked sample budget");
        samples+=count*d.rest.size();bytesLeft-=count*stride;
        auto& frames=d.frames[c];frames.reserve(count);
        for(std::size_t f=0;f<count;++f) {
            const double seconds=count==1?0:f==count-1?d.clips[c].durationSeconds:
                d.clips[c].durationSeconds*double(f)/double(count-1);
            std::vector<ImportedMotionNodeV1> pose;
            MorphWeightsV1 weights;
            if(!source.SamplePose(c,seconds,pose,error)||!source.SampleMorphWeights(c,seconds,weights,error))
                return false;
            if(!PoseIdentity(d.rest,pose)||!WeightShape(d.restMorph,weights))
                return Fail(error,"Source sample pose identity or shape changed");
            Frame frame;frame.nodes.reserve(pose.size());frame.weights.reserve(wc);
            for(const auto& node:pose)frame.nodes.push_back({node.local,node.world,node.geometryWorld});
            for(const auto& row:weights)frame.weights.insert(frame.weights.end(),row.begin(),row.end());
            frames.push_back(std::move(frame));
        }
    }
    return ValidateData(d,error);
}
std::wstring LowerExtension(const std::filesystem::path& path) {
    auto ext=path.extension().wstring();
    for(auto& c:ext)if(c>=L'A'&&c<=L'Z')c=static_cast<wchar_t>(c-L'A'+L'a');
    return ext;
}
template<class U> void Put(std::vector<std::uint8_t>& b,std::size_t pos,U value) {
    for(std::size_t i=0;i<sizeof(U);++i)b[pos+i]=static_cast<std::uint8_t>(value>>(i*8u));
}
template<class U> U Get(std::span<const std::uint8_t> b,std::size_t pos) {
    U value=0;
    for(std::size_t i=0;i<sizeof(U);++i)value|=U(b[pos+i])<<(i*8u);
    return value;
}

bool SaveAtomic(const std::filesystem::path& output,std::span<const std::uint8_t> bytes,std::string& error) {
    // Use exclusive temporary creation in the destination directory, then
    // replace only after a complete durable file flush. Existing output
    // remains untouched on any failure before rename.
    static std::atomic<std::uint64_t> sequence{0};
    std::filesystem::path temp;
    const auto token=std::chrono::steady_clock::now().time_since_epoch().count();
    bool created=false,ok=false;
#ifdef _WIN32
    HANDLE file=INVALID_HANDLE_VALUE;
    for(int attempt=0;attempt<8;++attempt) {
        temp=output;temp+=L".tmp-"+std::to_wstring(token)+L"-"+
            std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(sequence.fetch_add(1));
        file=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file!=INVALID_HANDLE_VALUE){created=true;break;}
        if(GetLastError()!=ERROR_FILE_EXISTS&&GetLastError()!=ERROR_ALREADY_EXISTS)break;
    }
    if(!created)return Fail(error,"Cannot create exclusive cooked character temporary file");
    ok=true;
    for(std::size_t offset=0;offset<bytes.size();) {
        const auto count=static_cast<DWORD>((std::min)(bytes.size()-offset,std::size_t(1u<<20)));
        DWORD written=0;
        if(!WriteFile(file,bytes.data()+offset,count,&written,nullptr)||written!=count){ok=false;break;}
        offset+=written;
    }
    if(ok)ok=FlushFileBuffers(file)!=0;
    if(!CloseHandle(file))ok=false;
    if(ok)ok=MoveFileExW(temp.c_str(),output.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
    int fd=-1;
    for(int attempt=0;attempt<8;++attempt) {
        temp=output;temp+=".tmp-"+std::to_string(token)+"-"+std::to_string(getpid())+"-"+
            std::to_string(sequence.fetch_add(1));
        fd=open(temp.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0600);
        if(fd>=0){created=true;break;}
        if(errno!=EEXIST)break;
    }
    if(!created)return Fail(error,"Cannot create exclusive cooked character temporary file");
    ok=true;
    for(std::size_t offset=0;offset<bytes.size();) {
        const auto request=(std::min)(bytes.size()-offset,std::size_t(1u<<20));
        const auto written=write(fd,bytes.data()+offset,request);
        if(written<0&&errno==EINTR)continue;
        if(written<=0){ok=false;break;}
        offset+=static_cast<std::size_t>(written);
    }
    if(ok)ok=fsync(fd)==0;
    if(close(fd)!=0)ok=false;
    if(ok) {
        std::error_code ec;
        std::filesystem::rename(temp,output,ec);
        ok=!ec;
    }
#endif
    if(!ok) {
        std::error_code ec;std::filesystem::remove(temp,ec);
        return Fail(error,"Cooked character atomic file replace failed");
    }
    error.clear();return true;
}
bool WriteCooked(const std::filesystem::path& output,Data& data,std::string& error) {
    std::vector<std::uint8_t> bytes;Archive ar(bytes,false);Transfer(ar,data);
    if(!ar.Ok()||bytes.size()>MaxBytes-Header)return Fail(error,"Cooked character byte budget exceeded");
    const auto length=bytes.size();const auto crc=Crc(bytes);
    bytes.insert(bytes.begin(),Header,0);
    std::copy(Magic.begin(),Magic.end(),bytes.begin());
    Put<std::uint32_t>(bytes,8,1u);Put<std::uint64_t>(bytes,12,length);Put<std::uint32_t>(bytes,20,crc);
    return SaveAtomic(output,bytes,error);
}
bool ReadCooked(const std::filesystem::path& path,Data& data,std::string& error) {
    const auto size=std::filesystem::file_size(path);
    if(size<Header||size>MaxBytes)return Fail(error,"Cooked character file size outside bounds");
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    std::ifstream stream(path,std::ios::binary);
    if(!stream.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()))||
       stream.peek()!=std::char_traits<char>::eof())return Fail(error,"Cooked character read failed");
    if(!std::equal(Magic.begin(),Magic.end(),bytes.begin())||Get<std::uint32_t>(bytes,8)!=1u)
        return Fail(error,"Cooked character magic/version mismatch");
    if(Get<std::uint64_t>(bytes,12)!=bytes.size()-Header||
       Get<std::uint32_t>(bytes,20)!=Crc(std::span<const std::uint8_t>(bytes).subspan(Header)))
        return Fail(error,"Cooked character payload size or checksum mismatch");
    bytes.erase(bytes.begin(),bytes.begin()+Header);
    Archive ar(bytes,true);Transfer(ar,data);
    if(!ar.Complete())return Fail(error,"Invalid or trailing cooked character payload");
    return ValidateData(data,error);
}
struct Bracket {std::size_t lo=0,hi=0;double alpha=0;};
bool GetBracket(const Data& d,std::size_t clip,double seconds,Bracket& b,std::string& error) {
    if(clip>=d.clips.size()||!std::isfinite(seconds)||seconds<0||
       seconds>d.clips[clip].durationSeconds)return Fail(error,"Cooked sample outside clip");
    const auto count=d.frames[clip].size();
    if(count==1||seconds==0){b={0,0,0};return true;}
    if(seconds==d.clips[clip].durationSeconds){b={count-1,count-1,0};return true;}
    const double sample=seconds/d.clips[clip].durationSeconds*double(count-1);
    const auto nearest=std::round(sample);
    if(std::abs(nearest-sample)<1e-10) {
        b={static_cast<std::size_t>(nearest),static_cast<std::size_t>(nearest),0};return true;
    }
    b.lo=static_cast<std::size_t>(sample);
    b.hi=(std::min)(b.lo+1u,count-1);
    b.alpha=sample-b.lo;
    return true;
}
} // namespace
struct CookedCharacterSourceV1::Impl : Data {};

bool CookCharacterAssetV1(const std::wstring& sourcePath,const std::wstring& outputPath,
                         std::uint32_t samplesPerSecond,std::string& error) {
    try {
        if(!samplesPerSecond||samplesPerSecond>120)
            return Fail(error,"Character cook sampling rate must be 1..120 Hz");
        const std::filesystem::path source(sourcePath),output(outputPath);
        if(LowerExtension(output)!=L".bchar")
            return Fail(error,"Character cook output requires .bchar extension");
        if(std::filesystem::exists(output)&&std::filesystem::equivalent(source,output))
            return Fail(error,"Character cook cannot overwrite source asset");
        Data data;
        const auto ext=LowerExtension(source);
        if(ext==L".fbx") {
            FbxSkinSourceV1 imported;
            if(!imported.Load(sourcePath,error)||!BakeSource(imported,samplesPerSecond,2,data,error))return false;
        } else if(ext==L".gltf"||ext==L".glb") {
            GltfSkinSourceV1 imported;
            if(!imported.Load(sourcePath,error)||!BakeSource(imported,samplesPerSecond,1,data,error))return false;
        } else return Fail(error,"Character cook requires .fbx, .gltf or .glb source");
        return WriteCooked(output,data,error);
    } catch(const std::exception&) {return Fail(error,"Character cook filesystem or allocation failure");}
}
bool CookStaticCharacterAssetV1(const std::wstring& sourcePath,
                                const std::wstring& outputPath,std::string& error) {
    try {
        const std::filesystem::path source(sourcePath),output(outputPath);
        if(LowerExtension(output)!=L".bchar")
            return Fail(error,"Static character cook output requires .bchar extension");
        if(std::filesystem::exists(output)&&std::filesystem::equivalent(source,output))
            return Fail(error,"Static character cook cannot overwrite source asset");
        Data data;data.rate=1;
        switch(StaticAssetFormatFromPath(sourcePath)) {
        case StaticAssetFormat::gltf:case StaticAssetFormat::glb:data.format=3;break;
        case StaticAssetFormat::fbx:data.format=4;break;
        case StaticAssetFormat::obj:data.format=5;break;
        default:return Fail(error,"Static character cook requires OBJ, GLB/glTF or FBX geometry");
        }
        std::vector<ImportedStaticPart> imported;
        if(!ImportStaticAssetParts(sourcePath,imported,error))return false;
        if(imported.empty()||imported.size()>MaxParts)return Fail(error,"Static character part table outside bounds");
        math::Mat4 identity;identity.values={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
        Frame frame;frame.nodes.reserve(imported.size());
        for(std::size_t i=0;i<imported.size();++i) {
            const auto id=static_cast<std::uint32_t>(i);
            auto& in=imported[i];
            ImportedMotionNodeV1 node;
            node.sourceId=id;node.name=std::move(in.name);node.mesh=true;
            node.local=node.world=node.geometryWorld=identity;
            data.rest.push_back(std::move(node));
            ImportedSkinnedPartV1 part;
            part.nodeIndex=id;part.meshIndex=id;part.skinIndex=UINT32_MAX;
            part.bindMesh=std::move(in.mesh);data.parts.push_back(std::move(part));
            frame.nodes.push_back({identity,identity,identity});
        }
        data.restMorph.resize(data.rest.size());
        data.clips.push_back({"Static",0,1});
        data.frames.push_back({frame,std::move(frame)});
        if(!ValidateData(data,error))return false;
        return WriteCooked(output,data,error);
    } catch(const std::exception&) {return Fail(error,"Static character cook filesystem or allocation failure");}
}
bool CookedCharacterSourceV1::Load(const std::wstring& path,std::string& error) {
    try {
        if(LowerExtension(std::filesystem::path(path))!=L".bchar")
            return Fail(error,"Cooked character load requires .bchar");
        auto data=std::make_shared<Impl>();
        if(!ReadCooked(std::filesystem::path(path),*data,error))return false;
        impl_=std::move(data);error.clear();return true;
    } catch(const std::exception&) {return Fail(error,"Cooked character load filesystem or allocation failure");}
}
const std::vector<ImportedMotionNodeV1>& CookedCharacterSourceV1::RestPose() const noexcept {
    static const std::vector<ImportedMotionNodeV1> empty;
    return impl_?impl_->rest:empty;
}
const std::vector<ImportedMotionClipV1>& CookedCharacterSourceV1::Clips() const noexcept {
    static const std::vector<ImportedMotionClipV1> empty;
    return impl_?impl_->clips:empty;
}
const std::vector<CookedCharacterSkinV1>& CookedCharacterSourceV1::Skins() const noexcept {
    static const std::vector<CookedCharacterSkinV1> empty;
    return impl_?impl_->skins:empty;
}
const std::vector<ImportedSkinnedPartV1>& CookedCharacterSourceV1::Parts() const noexcept {
    static const std::vector<ImportedSkinnedPartV1> empty;
    return impl_?impl_->parts:empty;
}
const MorphWeightsV1& CookedCharacterSourceV1::RestMorphWeights() const noexcept {
    static const MorphWeightsV1 empty;return impl_?impl_->restMorph:empty;
}
std::uint32_t CookedCharacterSourceV1::SamplesPerSecond() const noexcept {return impl_?impl_->rate:0;}
bool CookedCharacterSourceV1::IsStaticAsset() const noexcept {return impl_&&impl_->format>=3;}
bool CookedCharacterSourceV1::SamplePose(std::size_t clip,double seconds,
    std::vector<ImportedMotionNodeV1>& output,std::string& error) const {
    try {
        if(!impl_)return Fail(error,"No cooked character loaded");
        Bracket b;if(!GetBracket(*impl_,clip,seconds,b,error))return false;
        auto a=Pose(*impl_,impl_->frames[clip][b.lo]);
        if(b.lo==b.hi){output=std::move(a);error.clear();return true;}
        auto z=Pose(*impl_,impl_->frames[clip][b.hi]);
        return BlendImportedPosesV1(a,z,b.alpha,output,error);
    } catch(const std::exception&) {return Fail(error,"Cooked pose allocation failed");}
}
bool CookedCharacterSourceV1::SampleMorphWeights(std::size_t clip,double seconds,
    MorphWeightsV1& output,std::string& error) const {
    try {
        if(!impl_)return Fail(error,"No cooked character loaded");
        Bracket b;if(!GetBracket(*impl_,clip,seconds,b,error))return false;
        auto a=Weights(*impl_,impl_->frames[clip][b.lo]);
        if(b.lo==b.hi){output=std::move(a);error.clear();return true;}
        auto z=Weights(*impl_,impl_->frames[clip][b.hi]);
        return BlendMorphWeightsV1(a,z,static_cast<float>(b.alpha),output,error);
    } catch(const std::exception&) {return Fail(error,"Cooked weight allocation failed");}
}
bool CookedCharacterSourceV1::DeformPose(std::span<const ImportedMotionNodeV1> pose,const MorphWeightsV1& weights,
    std::vector<DeformedSkinPartV1>& output,std::string& error) const {
    try {
        if(!impl_)return Fail(error,"No cooked character loaded");
        return Deform(*impl_,pose,weights,output,error);
    } catch(const std::exception&) {return Fail(error,"Cooked deformation allocation failed");}
}
bool CookedCharacterSourceV1::DeformRest(std::vector<DeformedSkinPartV1>& output,std::string& error) const {
    return DeformPose(RestPose(),RestMorphWeights(),output,error);
}
bool CookedCharacterSourceV1::SampleDeformed(std::size_t clip,double seconds,
    std::vector<DeformedSkinPartV1>& output,std::string& error) const {
    std::vector<ImportedMotionNodeV1> pose;MorphWeightsV1 weights;
    return SamplePose(clip,seconds,pose,error)&&SampleMorphWeights(clip,seconds,weights,error)&&
           DeformPose(pose,weights,output,error);
}
} // namespace black
