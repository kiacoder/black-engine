#include "physics3d/crate_solver.h"
#include "physics3d/walk_lab.h"
#include <algorithm>
#include <cmath>
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <stdexcept>

namespace black::crate_lab::detail {
namespace {
struct Registry {
    Registry() {
        JPH::RegisterDefaultAllocator();
        JPH::Factory::sInstance = &factory;
        JPH::RegisterTypes();
    }
    ~Registry() {
        JPH::UnregisterTypes();
        JPH::Factory::sInstance = nullptr;
    }
    JPH::Factory factory;
};
constexpr JPH::ObjectLayer fixed = 0, moving = 1;
struct Layers final : JPH::BroadPhaseLayerInterface {
    JPH::uint GetNumBroadPhaseLayers() const override { return 2; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override {
        return JPH::BroadPhaseLayer(static_cast<JPH::uint8>(layer));
    }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer layer) const override {
        return layer.GetValue() == fixed ? "Static" : "Moving";
    }
#endif
};
struct Pair final : JPH::ObjectLayerPairFilter {
    bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override {
        return a == moving || b == moving;
    }
};
struct ObjectVsBroad final : JPH::ObjectVsBroadPhaseLayerFilter {
    bool ShouldCollide(JPH::ObjectLayer layer, JPH::BroadPhaseLayer broad) const override {
        return layer == moving || broad.GetValue() == moving;
    }
};
Vec from(JPH::Vec3Arg v) { return {v.GetX(), v.GetY(), v.GetZ()}; }
JPH::Vec3 to(Vec p) { return {p.x,p.y,p.z}; }

struct Jolt final : Solver {
    struct Entry { JPH::BodyID id; Vec half; bool fixed, present; };
    Layers layers;
    Pair pair;
    ObjectVsBroad broad;
    JPH::TempAllocatorImpl temp{4 * 1024 * 1024};
    JPH::JobSystemSingleThreaded jobs{1024};
    JPH::PhysicsSystem world;
    std::vector<Entry> bodies;
    Jolt() {
        world.Init(64, 0, 256, 256, layers, broad, pair);
        world.SetGravity(JPH::Vec3(0, -9.81f, 0));
    }
    std::size_t add(const Box& box) override {
        const auto q=box.orientation;
        JPH::BodyCreationSettings settings(new JPH::BoxShape(to(box.half),.04f),
            JPH::RVec3(box.center.x,box.center.y,box.center.z),JPH::Quat(q.x,q.y,q.z,q.w),
            box.fixed?JPH::EMotionType::Static:JPH::EMotionType::Dynamic,box.fixed?fixed:moving);
        settings.mFriction=box.friction;settings.mRestitution=0;
        settings.mLinearDamping=.05f;settings.mAngularDamping=.05f;
        const auto id=world.GetBodyInterface().CreateAndAddBody(settings,
           box.fixed?JPH::EActivation::DontActivate:JPH::EActivation::Activate);
        if(id.IsInvalid()) throw std::runtime_error("Crate Lab exceeded Jolt capacity");
        bodies.push_back({id,box.half,box.fixed,true});
        return bodies.size()-1;
    }
    void ready() override { world.OptimizeBroadPhase(); }
    void remove(std::size_t i) override {
        auto& bi=world.GetBodyInterface();
        auto& e=bodies.at(i);
        bi.RemoveBody(e.id);bi.DestroyBody(e.id);e.present=false;
        for(const auto& b:bodies)
            if(b.present&&!b.fixed) bi.ActivateBody(b.id);
    }
    bool tick() override {
        return world.Update(Lab::step_seconds,2,&temp,&jobs)==JPH::EPhysicsUpdateError::None;
    }
    void impulse(std::size_t i,Vec f,Vec offset) override {
        auto& bi=world.GetBodyInterface();
        const auto id=bodies.at(i).id;
        bi.AddImpulse(id,to(f),bi.GetCenterOfMassPosition(id)+to(offset));
    }
    std::vector<Pose> poses() const override {
        auto& bi=world.GetBodyInterface();
        std::vector<Pose> out;
        out.reserve(bodies.size());
        for(const auto& b:bodies) {
            if(!b.present) continue;
            const auto p=bi.GetPosition(b.id);
            const auto q=bi.GetRotation(b.id);
            out.push_back({{static_cast<float>(p.GetX()),static_cast<float>(p.GetY()),static_cast<float>(p.GetZ())},
                b.half,from(bi.GetLinearVelocity(b.id)),from(bi.GetAngularVelocity(b.id)),
                {q.GetX(),q.GetY(),q.GetZ(),q.GetW()},b.fixed,bi.IsActive(b.id)});
        }
        return out;
    }
};
}
void init_jolt() { static Registry registry; }
std::unique_ptr<Solver> make_jolt() {
    init_jolt();
    return std::make_unique<Jolt>();
}
}

namespace black::crate_lab {
namespace {
constexpr float walk_dt=Lab::step_seconds;
constexpr float start_pitch=-.33f;
JPH::Vec3 forward(float yaw,float pitch) {
    return {std::sin(yaw)*std::cos(pitch),std::sin(pitch),std::cos(yaw)*std::cos(pitch)};
}
float bounded(float v,float limit) {return std::isfinite(v)?std::clamp(v,-limit,limit):0.f;}
}

struct WalkLab::Impl {
    detail::Jolt sim;
    std::unique_ptr<JPH::CharacterVirtual> character;
    float yaw=0,pitch=start_pitch;
    bool shoved=false,crouched=false,sprinting=false;
    bool hotel;
    float view_height=WalkLab::eye_height;
    JPH::Vec3 move{JPH::Vec3::sZero()};
    JPH::RefConst<JPH::Shape> stand,duck;
    explicit Impl(bool use_hotel): hotel(use_hotel) {
        if(hotel) pitch=-.07f;
        sim.add({{0,-.3f,0},{8,.3f,7},{},true});
        sim.add({{-8,1.3f,0},{.18f,1.3f,7},{},true});
        sim.add({{8,1.3f,0},{.18f,1.3f,7},{},true});
        sim.add({{0,1.3f,-7},{8,1.3f,.18f},{},true});
        sim.add({{0,1.3f,7},{8,1.3f,.18f},{},true});
        if(hotel) {
            sim.add({{0,.052f,-3.85f},{2.5f,.052f,3.0f},{},true});
            sim.add({{0,1.51f,.5f},{1.15f,.12f,1.20f},{},true});
            sim.add({{-2.15f,.55f,1.6f},{.65f,.55f,1.33f},{},true});
            sim.add({{2.8f,.55f,3.6f},{.5f,.55f,2.1f},{},true});
            sim.add({{-5.5f,1.25f,-2.5f},{.12f,1.25f,3.0f},{},true});
            sim.add({{-5.5f,1.25f,4.7f},{.12f,1.25f,1.5f},{},true});
            sim.add({{5.7f,1.25f,2.9f},{.12f,1.25f,3.6f},{},true});
            sim.add({{5.6f,.37f,-.5f},{.65f,.37f,.54f},{},true});
            sim.add({{-3.7f,.44f,5.f},{.72f,.44f,.56f},{},true});
        } else {
        sim.add({{4,.74f,1.25f},{1.15f,.12f,2.50f},
            {std::sin(-.145f),0,0,std::cos(-.145f)},true});
        sim.add({{4,1.47f,4.55f},{1.15f,.10f,.92f},{},true});
        sim.add({{0,.50f,-2.62f},{.5f,.5f,.5f}});
        sim.add({{-2.6f,.50f,2.1f},{.5f,.5f,.5f}});
        sim.add({{-2.6f,1.515f,2.1f},{.5f,.5f,.5f}});
        sim.add({{-2.6f,2.53f,2.1f},{.5f,.5f,.5f}});
        sim.add({{1.7f,.45f,3.8f},{.45f,.45f,.45f}});
        }
        sim.ready();
        JPH::CharacterVirtualSettings settings;
        settings.mShape=new JPH::CapsuleShape(.51f,.31f);
        settings.mShapeOffset=JPH::Vec3(0,.82f,0);
        if(hotel) {
            const auto shape=[](float half) {
                JPH::RefConst<JPH::Shape> capsule=new JPH::CapsuleShape(half,.31f);
                return new JPH::RotatedTranslatedShape(JPH::Vec3(0,half+.31f,0),JPH::Quat::sIdentity(),capsule);
            };
            stand=shape(.51f);duck=shape(.25f);
            settings.mShape=stand;settings.mShapeOffset=JPH::Vec3::sZero();
        }
        settings.mSupportingVolume=JPH::Plane(JPH::Vec3::sAxisY(),-.36f);
        settings.mMaxSlopeAngle=.785398f;
        settings.mMaxStrength=450.f;
        character=std::make_unique<JPH::CharacterVirtual>(&settings,JPH::RVec3(0,.02f,-5.f),
            JPH::Quat::sIdentity(),&sim.world);
    }
    bool grounded() const {return character->GetGroundState()==JPH::CharacterBase::EGroundState::OnGround;}
    JPH::RRayCast ray() const {
        return {character->GetPosition()+JPH::Vec3(0,WalkLab::eye_height,0),
            forward(yaw,pitch)*WalkLab::shove_range};
    }
    bool aim(const JPH::RRayCast& r,JPH::RayCastResult& hit) const {
        if(!sim.world.GetNarrowPhaseQuery().CastRay(r,hit)) return false;
        for(const auto& e:sim.bodies) if(e.id==hit.mBodyID) return !e.fixed;
        return false;
    }
    bool tick(WalkInput input) {
        yaw=std::remainder(yaw+bounded(input.yaw_delta,.35f),6.2831853f);
        pitch=std::clamp(pitch+bounded(input.pitch_delta,.25f),-1.28f,1.28f);
        shoved=false;
        if(hotel && input.crouch!=crouched && character->SetShape(input.crouch?duck.GetPtr():stand.GetPtr(),.025f,
            sim.world.GetDefaultBroadPhaseLayerFilter(detail::moving),sim.world.GetDefaultLayerFilter(detail::moving),{},{},sim.temp))
            crouched=input.crouch;
        view_height+=( (crouched?1.03f:WalkLab::eye_height)-view_height)*.24f;
        if(input.shove) {
            const auto r=ray();
            JPH::RayCastResult hit;
            if(aim(r,hit)) {
                sim.world.GetBodyInterface().AddImpulse(hit.mBodyID,
                    forward(yaw,0.f)*3000.f,r.GetPointOnRay(hit.mFraction));
                shoved=true;
            }
        }
        auto horizontal=forward(yaw,0)*bounded(input.forward,1.f)
                        +JPH::Vec3(std::cos(yaw),0,-std::sin(yaw))*bounded(input.strafe,1.f);
        if(horizontal.LengthSq()>1) horizontal=horizontal.Normalized();
        character->UpdateGroundVelocity();
        const auto gravity=sim.world.GetGravity();
        const auto old=character->GetLinearVelocity();
        const bool on_ground=grounded() && old.GetY()<=character->GetGroundVelocity().GetY()+.1f;
        sprinting=hotel && !crouched && input.sprint && input.forward>.05f && on_ground;
        auto requested=horizontal*(crouched?1.36f:sprinting?5.0f:3.1f);
        if(hotel) {
            auto change=requested-move;
            const float max_change=(on_ground?(horizontal.LengthSq()>.001f?14.f:20.f):5.f)*walk_dt;
            if(change.LengthSq()>max_change*max_change) change=change.Normalized()*max_change;
            move+=change;
            requested=move;
        }
        auto velocity=requested + (on_ground?character->GetGroundVelocity():JPH::Vec3(0,old.GetY(),0));
        if(on_ground && input.jump && !crouched) velocity+=JPH::Vec3(0,4.5f,0);
        velocity+=gravity*walk_dt;
        character->SetLinearVelocity(velocity);
        JPH::CharacterVirtual::ExtendedUpdateSettings update;
        update.mWalkStairsStepUp=JPH::Vec3(0,.23f,0);
        character->ExtendedUpdate(walk_dt,gravity,update,sim.world.GetDefaultBroadPhaseLayerFilter(detail::moving),
            sim.world.GetDefaultLayerFilter(detail::moving),{},{},sim.temp);
        return sim.tick();
    }
};

WalkLab::WalkLab(bool hotel):hotel_(hotel) {
    detail::init_jolt();
    reset();
}
WalkLab::~WalkLab()=default;
void WalkLab::reset() {impl_=std::make_unique<Impl>(hotel_);}
bool WalkLab::tick(WalkInput input) {return impl_->tick(input);}
WalkSnapshot WalkLab::snapshot() const {
    const auto& m=*impl_;
    const auto p=m.character->GetPosition();
    JPH::RayCastResult hit;
    return {{{static_cast<float>(p.GetX()),static_cast<float>(p.GetY()),static_cast<float>(p.GetZ())},
        m.yaw,m.pitch,m.grounded(),m.crouched,m.sprinting,m.view_height},m.sim.poses(),m.aim(m.ray(),hit),m.shoved};
}
}
