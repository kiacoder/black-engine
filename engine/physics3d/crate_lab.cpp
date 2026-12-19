#include "physics3d/crate_lab.h"
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <stdexcept>

namespace black::crate_lab {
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
void init() { static Registry registry; }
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
}

struct Lab::Impl {
    struct Entry { JPH::BodyID id; Vec half; bool fixed; };
    Layers layers;
    Pair pair;
    ObjectVsBroad broad;
    JPH::TempAllocatorImpl temp{4 * 1024 * 1024};
    JPH::JobSystemSingleThreaded jobs{1024};
    JPH::PhysicsSystem world;
    std::vector<Entry> bodies;
    JPH::BodyID target;
    Impl() {
        world.Init(64, 0, 256, 256, layers, broad, pair);
        world.SetGravity(JPH::Vec3(0, -9.81f, 0));
    }
    JPH::BodyID box(Vec p, Vec half, bool is_fixed,
                    JPH::Quat q = JPH::Quat::sIdentity(), float friction = .65f) {
        JPH::BodyCreationSettings settings(new JPH::BoxShape(JPH::Vec3(half.x,half.y,half.z)),
            JPH::RVec3(p.x,p.y,p.z), q, is_fixed ? JPH::EMotionType::Static : JPH::EMotionType::Dynamic,
            is_fixed ? fixed : moving);
        settings.mFriction = friction;
        settings.mRestitution = .08f;
        const auto id = world.GetBodyInterface().CreateAndAddBody(settings,
            is_fixed ? JPH::EActivation::DontActivate : JPH::EActivation::Activate);
        if (id.IsInvalid()) throw std::runtime_error("Crate Lab exceeded body capacity");
        bodies.push_back({id, half, is_fixed});
        return id;
    }
};

Lab::Lab() { init(); reset(Scene::impact); }
Lab::~Lab() = default;
void Lab::reset(Scene scene) {
    auto m = std::make_unique<Impl>();
    m->box({0,-.3f,0}, {8,.3f,5}, true);
    constexpr Vec cube{.5f,.5f,.5f};
    if (scene == Scene::impact) {
        m->target = m->box({-2,.5f,0}, cube, false);
    } else if (scene == Scene::ramp) {
        m->box({0,1.58f,0}, {2.65f,.16f,1.20f}, true,
            JPH::Quat::sRotation(JPH::Vec3::sAxisZ(), -.55f), .22f);
        m->target = m->box({-1.6f,3.8f,0}, cube, false, JPH::Quat::sIdentity(), .28f);
    } else {
        for (int i=0; i<5; ++i)
            m->target = m->box({0,.5f+static_cast<float>(i)*1.015f,0}, cube, false);
    }
    m->world.OptimizeBroadPhase();
    impl_ = std::move(m);
}
bool Lab::tick() {
    return impl_->world.Update(step_seconds, 2, &impl_->temp, &impl_->jobs)
        == JPH::EPhysicsUpdateError::None;
}
void Lab::shove(bool corner) {
    auto& m = *impl_;
    auto& bi = m.world.GetBodyInterface();
    // Use the same linear impulse in both trials; only the lever arm differs.
    const JPH::Vec3 impulse(4000, 0, 0);
    if (!corner) bi.AddImpulse(m.target, impulse);
    else bi.AddImpulse(m.target, impulse,
        bi.GetCenterOfMassPosition(m.target) + JPH::Vec3(0, .40f, .43f));
}
std::vector<Pose> Lab::poses() const {
    const auto& m = *impl_;
    auto& bi = m.world.GetBodyInterface();
    std::vector<Pose> out;
    out.reserve(m.bodies.size());
    for (const auto& b : m.bodies) {
        const auto p = bi.GetPosition(b.id);
        const auto q = bi.GetRotation(b.id);
        out.push_back({{static_cast<float>(p.GetX()),static_cast<float>(p.GetY()),static_cast<float>(p.GetZ())},
            b.half, from(bi.GetLinearVelocity(b.id)), from(bi.GetAngularVelocity(b.id)),
            {q.GetX(),q.GetY(),q.GetZ(),q.GetW()}, b.fixed, bi.IsActive(b.id)});
    }
    return out;
}
}
