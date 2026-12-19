#include "physics3d/crate_solver.h"
#include <btBulletDynamicsCommon.h>
#include <cmath>

namespace black::crate_lab::detail {
namespace {
btVector3 to(Vec v) { return {v.x,v.y,v.z}; }
Vec from(const btVector3& v) { return {v.x(),v.y(),v.z()}; }
struct Bullet final : Solver {
    struct Entry {
        std::unique_ptr<btBoxShape> shape;
        std::unique_ptr<btRigidBody> body;
        Vec half;
        bool fixed,present;
    };
    btDefaultCollisionConfiguration configuration;
    btCollisionDispatcher dispatcher{&configuration};
    btDbvtBroadphase broad;
    btSequentialImpulseConstraintSolver solver;
    btDiscreteDynamicsWorld world{&dispatcher,&broad,&solver,&configuration};
    std::vector<Entry> entries;
    Bullet() { world.setGravity({0,-9.81f,0}); }
    ~Bullet() override {
        for(auto& e:entries) if(e.present) world.removeRigidBody(e.body.get());
    }
    std::size_t add(const Box& box) override {
        const float mass=box.fixed?0.f:8000.f*box.half.x*box.half.y*box.half.z;
        auto shape=std::make_unique<btBoxShape>(to(box.half));
        shape->setMargin(.04f);
        btVector3 inertia(0,0,0);
        if(mass) shape->calculateLocalInertia(mass,inertia);
        btRigidBody::btRigidBodyConstructionInfo info(mass,nullptr,shape.get(),inertia);
        const auto q=box.orientation;
        info.m_startWorldTransform=btTransform(btQuaternion(q.x,q.y,q.z,q.w),to(box.center));
        // Bullet multiplies per-body friction; Jolt uses the geometric mean.
        info.m_friction=std::sqrt(box.friction);info.m_restitution=0;
        info.m_linearDamping=.05f;info.m_angularDamping=.05f;
        auto body=std::make_unique<btRigidBody>(info);
        entries.push_back({std::move(shape),std::move(body),box.half,box.fixed,true});
        world.addRigidBody(entries.back().body.get());
        return entries.size()-1;
    }
    void remove(std::size_t i) override {
        auto& e=entries.at(i);
        world.removeRigidBody(e.body.get());e.present=false;
        for(auto& b:entries) if(b.present&&!b.fixed) b.body->activate(true);
    }
    bool tick() override {
        constexpr float half=Lab::step_seconds*.5f;
        world.stepSimulation(half,0);world.stepSimulation(half,0);
        return true;
    }
    void impulse(std::size_t i,Vec force,Vec offset) override {
        auto& b=*entries.at(i).body;
        b.activate(true);b.applyImpulse(to(force),to(offset));
    }
    std::vector<Pose> poses() const override {
        std::vector<Pose> out;
        out.reserve(entries.size());
        for(const auto& e:entries) {
            if(!e.present) continue;
            const auto& b=*e.body;
            const auto q=b.getWorldTransform().getRotation();
            out.push_back({from(b.getWorldTransform().getOrigin()),e.half,from(b.getLinearVelocity()),
                from(b.getAngularVelocity()),{q.x(),q.y(),q.z(),q.w()},e.fixed,b.isActive()&&!e.fixed});
        }
        return out;
    }
};
}
std::unique_ptr<Solver> make_bullet() { return std::make_unique<Bullet>(); }
}
