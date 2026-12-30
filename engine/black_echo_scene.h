#pragma once

// Game-thread Scene adapter for explicit bounded acoustic proxies. This is
// independent of GPU geometry and never runs on the sample-rate audio thread.
#include "black_echo_spatial.h"
#include "scene.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace black::echo {

inline constexpr std::size_t kMaxSceneAcousticBindingsV1=256;
inline constexpr std::size_t kMaxSceneAcousticMeshVerticesV1=1'048'576;
struct SceneAudioEntityV1 {
    std::uint64_t sceneIdentity=0;
    EntityHandle entity{};
};
struct SceneAcousticMaterialV1 {
    float broadLossDbPerMetre=0,extraHighLossDbPerMetre=0;
    float reflectivity=.5f,highFrequencyGain=1.f;
    // Bit 2*axis selects the local minimum face; bit 2*axis+1 the maximum.
    std::uint8_t reflectiveFaces=0;
};
struct SceneAcousticBindingV1 {
    SceneAudioEntityV1 owner{};
    math::Vec3 localMinimum{},localMaximum{};
    SceneAcousticMaterialV1 material{};
    bool fromMesh=false;
    std::uint64_t sourceMeshRevision=0;
};
namespace scene_audio_detail {
inline bool Finite(math::Vec3 v) noexcept {
    return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);
}
inline std::array<float,3> Components(math::Vec3 v) noexcept {return {v.x,v.y,v.z};}
inline math::Vec3 Vec(const std::array<float,3>& v) noexcept {return {v[0],v[1],v[2]};}
inline bool ValidBounds(math::Vec3 a,math::Vec3 b) noexcept {
    return Finite(a)&&Finite(b)&&a.x<b.x&&a.y<b.y&&a.z<b.z;
}
inline bool ValidMaterial(SceneAcousticMaterialV1 p) noexcept {
    return std::isfinite(p.broadLossDbPerMetre)&&p.broadLossDbPerMetre>=0&&p.broadLossDbPerMetre<=120&&
        std::isfinite(p.extraHighLossDbPerMetre)&&p.extraHighLossDbPerMetre>=0&&p.extraHighLossDbPerMetre<=120&&
        std::isfinite(p.reflectivity)&&p.reflectivity>=0&&p.reflectivity<=1&&
        std::isfinite(p.highFrequencyGain)&&p.highFrequencyGain>=0&&p.highFrequencyGain<=1&&
        (p.reflectiveFaces&0xc0u)==0;
}
inline bool World(const Scene& scene,SceneAudioEntityV1 owner,math::Mat4& world) noexcept {
    if(owner.sceneIdentity!=scene.IdentityV1()||!scene.GetTransform(owner.entity,world)) return false;
    for(float x:world.values) if(!std::isfinite(x)) return false;
    return world.at(0,3)==0&&world.at(1,3)==0&&world.at(2,3)==0&&world.at(3,3)==1;
}
inline bool Direction(math::Vec3 local,const math::Mat4& world,math::Vec3& output) noexcept {
    if(!Finite(local)) return false;
    const auto v=Components(local);
    std::array<float,3> result{};
    for(int col=0;col<3;++col) {
        double x=0;
        for(int row=0;row<3;++row) x+=double(v[std::size_t(row)])*world.at(row,col);
        if(!std::isfinite(x)||std::abs(x)>std::numeric_limits<float>::max())return false;
        result[std::size_t(col)]=static_cast<float>(x);
    }
    output=Vec(result);return true;
}
inline bool Box(math::Vec3 lo,math::Vec3 hi,const math::Mat4& world,
                math::Vec3& outLo,math::Vec3& outHi) noexcept {
    if(!ValidBounds(lo,hi))return false;
    auto a=Components(lo),b=Components(hi);
    std::array<float,3> low{},high{};
    low.fill(std::numeric_limits<float>::infinity());high.fill(-std::numeric_limits<float>::infinity());
    for(unsigned corner=0;corner<8;++corner) {
        math::Vec3 p{(corner&1u)?b[0]:a[0],(corner&2u)?b[1]:a[1],(corner&4u)?b[2]:a[2]},q{};
        if(!math::TryTransformPoint(p,world,q))return false;
        const auto v=Components(q);
        for(std::size_t i=0;i<3;++i) {low[i]=std::min(low[i],v[i]);high[i]=std::max(high[i],v[i]);}
    }
    if(!ValidBounds(Vec(low),Vec(high)))return false;
    outLo=Vec(low);outHi=Vec(high);return true;
}
// Reflectors only support exact axis permutations/signed scales. An arbitrary
// rotation remains a conservative occluder AABB, not an imaginary planar echo.
inline bool AxisMap(const math::Mat4& world,std::array<unsigned,3>& axis,
                    std::array<bool,3>& reversed) noexcept {
    unsigned used=0;
    for(int row=0;row<3;++row) {
        unsigned count=0,target=0;
        for(int col=0;col<3;++col) if(world.at(row,col)!=0) {++count;target=unsigned(col);}
        if(count!=1||(used&(1u<<target))) return false;
        used|=1u<<target;axis[std::size_t(row)]=target;
        reversed[std::size_t(row)]=world.at(row,int(target))<0;
    }
    return true;
}
} // namespace scene_audio_detail

[[nodiscard]] inline bool BindSceneAudioEntityV1(const Scene& scene,EntityHandle entity,
    SceneAudioEntityV1& output) noexcept {
    if(!scene.IsAlive(entity))return false;
    output={scene.IdentityV1(),entity};return true;
}
[[nodiscard]] inline bool BindSceneAcousticBoxV1(const Scene& scene,EntityHandle entity,
    math::Vec3 localMinimum,math::Vec3 localMaximum,SceneAcousticMaterialV1 material,
    SceneAcousticBindingV1& output) noexcept {
    SceneAudioEntityV1 owner;
    if(!BindSceneAudioEntityV1(scene,entity,owner)||
       !scene_audio_detail::ValidBounds(localMinimum,localMaximum)||
       !scene_audio_detail::ValidMaterial(material))return false;
    output={owner,localMinimum,localMaximum,material,false,0};return true;
}
// Optional mesh-local bounds preparation, performed once on the game thread.
// Reflections are authored approximate AABB faces, never actual triangle rays.
// Skinned geometry and degenerate bounds require an explicitly authored proxy.
[[nodiscard]] inline bool BindSceneMeshAcousticBoxV1(const Scene& scene,EntityHandle entity,
    SceneAcousticMaterialV1 material,SceneAcousticBindingV1& output) noexcept {
    if(!scene.IsAlive(entity)||!scene_audio_detail::ValidMaterial(material))return false;
    const auto mesh=scene.GetMesh(entity);
    if(!mesh||!mesh->jointIndices.empty()||mesh->vertices.empty()||
       mesh->vertices.size()>kMaxSceneAcousticMeshVerticesV1)return false;
    std::array<float,3> low{},high{};
    low.fill(std::numeric_limits<float>::infinity());high.fill(-std::numeric_limits<float>::infinity());
    for(const auto& vertex:mesh->vertices) for(std::size_t i=0;i<3;++i) {
        const float x=vertex.position[i];if(!std::isfinite(x))return false;
        low[i]=std::min(low[i],x);high[i]=std::max(high[i],x);
    }
    SceneAcousticBindingV1 candidate;
    if(!BindSceneAcousticBoxV1(scene,entity,scene_audio_detail::Vec(low),
                             scene_audio_detail::Vec(high),material,candidate))return false;
    candidate.fromMesh=true;candidate.sourceMeshRevision=scene.MeshRevision();
    output=candidate;return true;
}

class SceneAcousticSnapshotV1 {
public:
    [[nodiscard]] std::span<const AcousticOccluderV1> Occluders() const noexcept {
        return std::span<const AcousticOccluderV1>(occluders_).first(occluderCount_);
    }
    [[nodiscard]] std::span<const AcousticReflectorV1> Reflectors() const noexcept {
        return std::span<const AcousticReflectorV1>(reflectors_).first(reflectorCount_);
    }
    [[nodiscard]] bool IsCurrent(const Scene& scene) const noexcept {
        return valid_&&sceneIdentity_==scene.IdentityV1()&&structure_==scene.StructureRevision()&&
               transform_==scene.TransformRevision()&&mesh_==scene.MeshRevision();
    }
private:
    std::array<AcousticOccluderV1,kMaxSceneAcousticBindingsV1> occluders_{};
    std::array<AcousticReflectorV1,kMaxReflectionSurfacesV1> reflectors_{};
    std::size_t occluderCount_=0,reflectorCount_=0;
    std::uint64_t sceneIdentity_=0,structure_=0,transform_=0,mesh_=0;
    bool valid_=false;
    friend bool BuildSceneAcousticSnapshotV1(const Scene&,std::span<const SceneAcousticBindingV1>,
                                              SceneAcousticSnapshotV1&) noexcept;
};

// Transactional bounded snapshot; no truncation, no stale/foreign handles.
// Caller must serialize Scene access and hand the immutable snapshot to the
// game-side acoustic query; the callback receives only voice controls.
[[nodiscard]] inline bool BuildSceneAcousticSnapshotV1(const Scene& scene,
    std::span<const SceneAcousticBindingV1> bindings,SceneAcousticSnapshotV1& output) noexcept {
    using namespace scene_audio_detail;
    if(bindings.size()>kMaxSceneAcousticBindingsV1)return false;
    SceneAcousticSnapshotV1 candidate;
    for(const auto& b:bindings) {
        math::Mat4 world{};math::Vec3 lo{},hi{};
        if(!World(scene,b.owner,world)||!ValidMaterial(b.material)||
           (b.fromMesh&&b.sourceMeshRevision!=scene.MeshRevision())||
           !Box(b.localMinimum,b.localMaximum,world,lo,hi))return false;
        candidate.occluders_[candidate.occluderCount_++]={lo,hi,b.material.broadLossDbPerMetre,
                                                             b.material.extraHighLossDbPerMetre};
        if(!b.material.reflectiveFaces)continue;
        std::array<unsigned,3> axis{};std::array<bool,3> reversed{};
        if(!AxisMap(world,axis,reversed))return false;
        for(unsigned face=0;face<6;++face) if(b.material.reflectiveFaces&(1u<<face)) {
            if(candidate.reflectorCount_==candidate.reflectors_.size())return false;
            auto min=Components(lo),max=Components(hi);
            const auto mapped=axis[face/2];const bool upper=((face&1u)!=0)!=reversed[face/2];
            if(upper)min[mapped]=max[mapped];else max[mapped]=min[mapped];
            candidate.reflectors_[candidate.reflectorCount_++]={Vec(min),Vec(max),
                b.material.reflectivity,b.material.highFrequencyGain};
        }
    }
    candidate.sceneIdentity_=scene.IdentityV1();candidate.structure_=scene.StructureRevision();
    candidate.transform_=scene.TransformRevision();candidate.mesh_=scene.MeshRevision();candidate.valid_=true;
    output=candidate;return true;
}

[[nodiscard]] inline bool PrepareSceneAudioListenerV1(const Scene& scene,SceneAudioEntityV1 owner,
    SpatialListenerV1 local,PreparedSpatialListenerV1& output) noexcept {
    using namespace scene_audio_detail;
    math::Mat4 world{};
    if(!World(scene,owner,world)||!math::TryTransformPoint(local.position,world,local.position)||
       !Direction(local.forward,world,local.forward)||!Direction(local.up,world,local.up))return false;
    // Velocity is supplied by the caller in world metres/s, not inferred from
    // transform journal changes or scaled with the entity.
    return PrepareSpatialListenerV1(local,output);
}
struct SceneAudioEvaluationV1 {
    AcousticEvaluationV1 direct{};
    ReflectionEvaluationV1 reflections{};
    VoiceParamsV1 voice{};
};
[[nodiscard]] inline bool EvaluateSceneAudioEmitterV1(const Scene& scene,SceneAudioEntityV1 owner,
    SpatialEmitterV1 local,const PreparedSpatialListenerV1& listener,
    const SceneAcousticSnapshotV1& snapshot,float roomSend,SceneAudioEvaluationV1& output) noexcept {
    math::Mat4 world{};
    if(!snapshot.IsCurrent(scene)||!scene_audio_detail::World(scene,owner,world)||
       !math::TryTransformPoint(local.position,world,local.position)||
       !std::isfinite(roomSend)||roomSend<0||roomSend>1)return false;
    SceneAudioEvaluationV1 candidate;
    if(!EvaluateAcousticEmitterV1(listener,local,snapshot.Occluders(),candidate.direct)||
       !EvaluateFirstReflectionsV1(listener,local,snapshot.Reflectors(),snapshot.Occluders(),candidate.reflections))
        return false;
    candidate.voice=candidate.direct.spatial.voice;
    candidate.voice.reverbSend=roomSend;
    candidate.voice.reflectionCount=static_cast<std::uint32_t>(candidate.reflections.count);
    for(std::size_t i=0;i<candidate.reflections.count;++i)
        candidate.voice.reflections[i]=candidate.reflections.paths[i].tap;
    if(!IsValidVoiceParamsV1(candidate.voice))return false;
    output=candidate;return true;
}

// Convenience game-thread path: prepare both sides from the same current
// Scene snapshot, so callers cannot accidentally reuse a moved listener.
[[nodiscard]] inline bool EvaluateBoundSceneAudioV1(const Scene& scene,SceneAudioEntityV1 listenerOwner,
    SpatialListenerV1 localListener,SceneAudioEntityV1 emitterOwner,SpatialEmitterV1 localEmitter,
    const SceneAcousticSnapshotV1& snapshot,float roomSend,SceneAudioEvaluationV1& output) noexcept {
    PreparedSpatialListenerV1 listener;
    return snapshot.IsCurrent(scene)&&PrepareSceneAudioListenerV1(scene,listenerOwner,localListener,listener)&&
           EvaluateSceneAudioEmitterV1(scene,emitterOwner,localEmitter,listener,snapshot,roomSend,output);
}

// Authored axis-aligned room volumes select a global late-reverb preset.
// Stable ordering: higher priority wins, then smaller world volume, then
// input order. Outdoor is an explicit preset. Portals and room-to-room
// transmission are not modeled by this selector.
inline constexpr std::size_t kMaxSceneAudioRoomsV1=64;
struct SceneAudioRoomV1 {
    SceneAudioEntityV1 owner{};
    math::Vec3 localMinimum{},localMaximum{};
    RoomReverbParamsV1 reverb{};
    std::int32_t priority=0;
};
struct SceneAudioRoomSelectionV1 {
    SceneAudioEntityV1 room{};
    RoomReverbParamsV1 reverb{};
    bool indoors=false;
};
[[nodiscard]] inline bool SelectSceneAudioRoomV1(const Scene& scene,SceneAudioEntityV1 listenerOwner,
    math::Vec3 localPosition,std::span<const SceneAudioRoomV1> rooms,RoomReverbParamsV1 outdoor,
    SceneAudioRoomSelectionV1& output) noexcept {
    using namespace scene_audio_detail;
    math::Mat4 listenerWorld{};math::Vec3 position{};
    if(rooms.size()>kMaxSceneAudioRoomsV1||!IsValidRoomReverbParamsV1(outdoor)||
       !World(scene,listenerOwner,listenerWorld)||
       !math::TryTransformPoint(localPosition,listenerWorld,position))return false;
    SceneAudioRoomSelectionV1 candidate;candidate.reverb=outdoor;
    std::int32_t priority=std::numeric_limits<std::int32_t>::min();
    double smallest=std::numeric_limits<double>::infinity();
    for(const auto& room:rooms) {
        math::Mat4 world{};math::Vec3 lo{},hi{};
        std::array<unsigned,3> axis{};std::array<bool,3> reversed{};
        if(!IsValidRoomReverbParamsV1(room.reverb)||!World(scene,room.owner,world)||
           !AxisMap(world,axis,reversed)||!Box(room.localMinimum,room.localMaximum,world,lo,hi))return false;
        if(position.x<lo.x||position.x>hi.x||position.y<lo.y||position.y>hi.y||
           position.z<lo.z||position.z>hi.z)continue;
        const double volume=(double(hi.x)-lo.x)*(double(hi.y)-lo.y)*(double(hi.z)-lo.z);
        if(!candidate.indoors||room.priority>priority||(room.priority==priority&&volume<smallest)) {
            candidate={room.owner,room.reverb,true};priority=room.priority;smallest=volume;
        }
    }
    output=candidate;return true;
}

} // namespace black::echo
