#pragma once
#include "math2d.h"
#include <atomic>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <vector>

namespace black::two_d {
struct Entity2D {
    std::uint32_t index=0;
    std::uint32_t generation=0;
    std::uint64_t scene=0;
    constexpr bool operator==(const Entity2D&) const noexcept = default;
};
class Scene2D {
    struct Slot {
        std::uint32_t generation=1;
        bool alive=false;
        Affine2 local{};
        std::optional<Entity2D> parent{};
    };
    static std::uint64_t allocate_identity() {
        static std::atomic<std::uint64_t> next{1};
        auto id=next.load(std::memory_order_relaxed);
        for(;;) {
            if(id==std::numeric_limits<std::uint64_t>::max())
                throw std::length_error("scene identity exhausted");
            if(next.compare_exchange_weak(id,id+1,std::memory_order_relaxed)) return id;
        }
    }
    const std::uint64_t identity_=allocate_identity();
    std::vector<Slot> slots_;
    std::size_t count_=0;
    const Slot& checked(Entity2D e) const {
        if (!alive(e)) throw std::invalid_argument("stale 2D entity");
        return slots_[e.index];
    }
    Slot& checked(Entity2D e) {
        if (!alive(e)) throw std::invalid_argument("stale 2D entity");
        return slots_[e.index];
    }
public:
    Scene2D()=default;
    Scene2D(const Scene2D&)=delete;
    Scene2D& operator=(const Scene2D&)=delete;
    Scene2D(Scene2D&&)=delete;
    Scene2D& operator=(Scene2D&&)=delete;
    bool alive(Entity2D e) const noexcept {
        return e.scene==identity_ && e.index<slots_.size() && slots_[e.index].alive &&
               slots_[e.index].generation==e.generation;
    }
    std::size_t size() const noexcept { return count_; }
    Entity2D create(Affine2 local={}) {
        if (!local.valid()) throw std::invalid_argument("nonfinite local transform");
        for (std::size_t i=0;i<slots_.size();++i) {
            auto& s=slots_[i];
            if (!s.alive && s.generation!=0) {
                s.local=local; s.parent.reset(); s.alive=true; ++count_;
                return {static_cast<std::uint32_t>(i),s.generation,identity_};
            }
        }
        if (slots_.size()>=std::numeric_limits<std::uint32_t>::max())
            throw std::length_error("2D entity capacity exhausted");
        slots_.push_back({1,true,local,{}});
        ++count_;
        return {static_cast<std::uint32_t>(slots_.size()-1),1,identity_};
    }
    // Children become roots, keeping their local (not world) transforms.
    void destroy(Entity2D e) {
        auto& s=checked(e);
        for (auto& child:slots_)
            if (child.alive && child.parent==e) child.parent.reset();
        s.alive=false;
        s.parent.reset();
        // Retire the slot instead of allowing an old generation to recur.
        if (s.generation==std::numeric_limits<std::uint32_t>::max()) s.generation=0;
        else ++s.generation;
        --count_;
    }
    Affine2 local(Entity2D e) const { return checked(e).local; }
    void set_local(Entity2D e,Affine2 local) {
        if (!local.valid()) throw std::invalid_argument("nonfinite local transform");
        checked(e).local=local;
    }
    std::optional<Entity2D> parent(Entity2D e) const { return checked(e).parent; }
    void set_parent(Entity2D child,std::optional<Entity2D> parent) {
        auto& s=checked(child);
        for (auto p=parent;p;p=checked(*p).parent)
            if (*p==child) throw std::invalid_argument("2D hierarchy cycle");
        s.parent=parent;
    }
    // Charge actual ancestor visits, including the entity itself. The caller's
    // budget is only committed if the transform was successfully computed.
    Affine2 world_bounded(Entity2D e,std::size_t& remaining) const {
        const auto& s=checked(e);
        auto available=remaining;
        if(!available) throw std::length_error("scene transform budget exceeded");
        --available;
        Affine2 result=s.local;
        for(auto p=s.parent;p;) {
            if(!available) throw std::length_error("scene transform budget exceeded");
            --available;
            const auto& ancestor=checked(*p);
            result=ancestor.local*result;
            p=ancestor.parent;
        }
        if(!result.valid()) throw std::overflow_error("unrepresentable world transform");
        remaining=available;
        return result;
    }
    Affine2 world(Entity2D e) const {
        auto remaining=std::numeric_limits<std::size_t>::max();
        return world_bounded(e,remaining);
    }
};
} // namespace black::two_d
