#include "physics3d/crate_solver.h"
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/PhysicsSystem.h>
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
std::unique_ptr<Solver> make_jolt() {
    static Registry registry;
    return std::make_unique<Jolt>();
}
}
