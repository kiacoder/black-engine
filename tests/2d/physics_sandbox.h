
#pragma once
#include "physics2d.h"
#include <memory>
#include <vector>

namespace black::two_d::physics::sample {
inline constexpr int width=640,height=360;
enum class Room { material, impact, thin_wall, stacks };
class Sandbox {
    std::unique_ptr<World> world_;
    std::vector<BodyId> fixtures_,actors_;
    Room room_=Room::material;
    std::size_t hits_=0,held_=0;
    Status last_=Status::advanced;
    void put(Body b) {
        const auto id=world_->create(b);
        if (!id) throw std::logic_error("invalid sandbox layout");
        (b.mass==0?fixtures_:actors_).push_back(*id);
    }
public:
    Sandbox() { reset(Room::material); }
    void reset(Room room) {
        room_=room; hits_=0; held_=0; last_=Status::advanced;
        fixtures_.clear(); actors_.clear();
        Config c; c.gravity=(room==Room::material||room==Room::stacks)?Vector{0,460}:Vector{};
        c.bounce_threshold=18; c.grounded_stacks=room==Room::stacks;
        world_=std::make_unique<World>(c);
        put({{320,324},{302,6},{},0,0,.8});
        put({{320,28},{302,6},{},0,0,.8});
        put({{18,176},{5,152},{},0,0,.8});
        put({{622,176},{5,152},{},0,0,.8});
        if(room==Room::material) {
            put({{170,80},{13,13},{16,0},1,.16,.85});
            put({{310,80},{13,13},{16,0},1,.55,.5});
            put({{450,80},{13,13},{16,0},1,.85,.08});
        } else if (room==Room::impact) {
            put({{180,165},{16,16},{260,0},1,1,0});
            put({{440,165},{27,27},{},3,1,0});
        } else if (room==Room::thin_wall) {
            put({{400,175},{1,124},{},0,1,0});
            put({{270,175},{8,8},{9000,0},1,1,0});
        } else {
            for(int i=0;i<8;++i) put({{320,304.0-28*i},{24,14},{},1,0,.5});
            put({{320,64},{24,14},{},2,0,.5});
        }
    }
    void tick() {
        if(last_!=Status::advanced) return;
        const auto r=world_->tick();
        last_=r.status;
        hits_+=r.contacts; held_=r.resting_bodies;
    }
    bool kick() {
        if(room_==Room::stacks) return world_->impulse(actors_.back(),{250,-280});
        return world_->impulse(actors_.front(),{220,-210});
    }
    Room room() const noexcept { return room_; }
    const World& world() const noexcept { return *world_; }
    std::span<const BodyId> fixtures() const noexcept { return fixtures_; }
    std::span<const BodyId> actors() const noexcept { return actors_; }
    std::size_t hits() const noexcept { return hits_; }
    std::size_t held() const noexcept { return held_; }
    Status last() const noexcept { return last_; }
};
} // namespace black::two_d::physics::sample
