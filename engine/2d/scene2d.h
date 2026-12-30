#pragma once
#include "math2d.h"
#include <algorithm>
#include <atomic>
#include <functional>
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
    // Min-heap of reusable indices preserves the historical lowest-slot order.
    std::vector<std::uint32_t> free_slots_;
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
        if (!free_slots_.empty()) {
            const auto i=free_slots_.front();
            std::pop_heap(free_slots_.begin(),free_slots_.end(),std::greater<>{});
            free_slots_.pop_back();
            auto& s=slots_[i];
            s.local=local; s.parent.reset(); s.alive=true; ++count_;
            return {i,s.generation,identity_};
        }
        constexpr auto limit=static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max());
        if (slots_.size()>=limit)
            throw std::length_error("2D entity capacity exhausted");
        // Reserve one heap entry per possible live slot as the scene grows.
        // This keeps destroy allocation-free, as before, while preserving
        // amortized constant-time append and leaving state intact on failure.
        const auto needed=slots_.size()+1;
        if (free_slots_.capacity()<needed) {
            const auto capacity=free_slots_.capacity();
            free_slots_.reserve(capacity>limit/2?limit:std::max(needed,capacity*2));
        }
        slots_.push_back({1,true,local,{}});
        ++count_;
        return {static_cast<std::uint32_t>(slots_.size()-1),1,identity_};
    }
    // Children become roots, keeping their local (not world) transforms.
    void destroy(Entity2D e) {
        auto& s=checked(e);
        // Capacity was reserved during append; this cannot allocate.
        // Retired slots never enter the heap.
        if (s.generation!=std::numeric_limits<std::uint32_t>::max()) {
            free_slots_.push_back(e.index);
            std::push_heap(free_slots_.begin(),free_slots_.end(),std::greater<>{});
        }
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
