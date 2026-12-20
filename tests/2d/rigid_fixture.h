
#pragma once
#include "rigid_world2d.h"
#include <memory>

namespace black::two_d::rigid::sample {
class Scene {
    std::unique_ptr<World> world_;
    std::vector<Id> actors_;
    Id floor_{};
public:
    explicit Scene(Config cfg={}) { reset(cfg); }
    void reset(Config cfg={}) {
        world_=std::make_unique<World>(cfg);
        actors_.clear();
        floor_=world_->create({{0,.4},{10,.4},{},0},{.9,0}).value();
        // One isolated corner landing, and three offset crates to exercise
        // actual body/body manifolds. No scripted support or pose snapping.
        actors_.push_back(world_->create({{-4.2,-2.8},{.83,.43},{1.6,0},1,.48,0}).value());
        actors_.push_back(world_->create({{1.7,-.49},{.95,.49},{},2}).value());
        actors_.push_back(world_->create({{1.43,-1.63},{.8,.46},{-.04,0},1,-.12}).value());
        actors_.push_back(world_->create({{1.96,-2.84},{.73,.38},{-.16,0},1,.21}).value());
    }
    const World& world() const noexcept { return *world_; }
    const auto& actors() const noexcept { return actors_; }
    Id floor() const noexcept { return floor_; }
    [[nodiscard]] Step tick() { return world_->tick(); }
    [[nodiscard]] bool kick() {
        const auto id=actors_.back();
        const auto body=world_->read(id).value();
        return world_->impulse(id,angular::world_point(body,{-.55,-.18}),{3.6,-1.8});
    }
    [[nodiscard]] bool remove_floor() { return world_->destroy(floor_); }
};
} // namespace black::two_d::rigid::sample
