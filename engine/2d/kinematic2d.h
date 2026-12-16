#pragma once
#include "collision2d.h"
#include <vector>
#include <cstddef>
namespace black::two_d {
struct StaticCollider2D {
    Bounds2D bounds;
    CollisionFilter2D filter{};
};
struct WorldHit2D {
    SweepHit2D hit;
    std::size_t collider;
};
class CollisionWorld2D {
    std::vector<StaticCollider2D> colliders_;
public:
    void add(StaticCollider2D collider) {
        if (!collider.bounds.valid() || !collider.bounds.has_area())
            throw std::invalid_argument("invalid static collider");
        colliders_.push_back(collider);
    }
    std::size_t size() const noexcept { return colliders_.size(); }
    void clear() noexcept { colliders_.clear(); }
    std::optional<WorldHit2D> first_hit(Bounds2D body,Vec2 delta,
                                     CollisionFilter2D filter={}) const {
        if (!body.valid() || !body.has_area() || !finite(delta))
            throw std::invalid_argument("invalid moving body");
        std::optional<WorldHit2D> result;
        for (std::size_t i=0;i<colliders_.size();++i) {
            const auto& c=colliders_[i];
            if (!can_collide_2d(filter,c.filter)) continue;
            const auto hit=sweep_aabb_2d(body,delta,c.bounds);
            if (hit && (!result || (hit->initial_overlap&&!result->hit.initial_overlap) ||
                (hit->initial_overlap==result->hit.initial_overlap &&
                 hit->fraction<result->hit.fraction)))
                result=WorldHit2D{*hit,i};
        }
        return result;
    }
};
struct SlideResult2D {
    Bounds2D bounds;
    Vec2 applied{};
    Vec2 remaining{};
    std::size_t contacts=0;
    bool initial_overlap=false;
};
inline Bounds2D translate_bounds_2d(Bounds2D b,Vec2 delta) {
    b.min=b.min+delta; b.max=b.max+delta;
    if (!b.valid()||!b.has_area()) throw std::overflow_error("unrepresentable body translation");
    return b;
}
// Bounded translation-only slide. Initial overlaps stop motion; no depenetration.
inline SlideResult2D move_and_slide_2d(const CollisionWorld2D& world,Bounds2D body,
                                     Vec2 delta,CollisionFilter2D filter={},std::size_t max_contacts=4) {
    if (!body.valid()||!body.has_area()||!finite(delta)||!max_contacts||max_contacts>16)
        throw std::invalid_argument("invalid slide");
    SlideResult2D result{body,{},delta,0,false};
    // Also detect initial overlap for zero-motion calls.
    while (true) {
        const auto contact=world.first_hit(result.bounds,result.remaining,filter);
        if (!contact) {
            result.bounds=translate_bounds_2d(result.bounds,result.remaining);
            result.applied=result.applied+result.remaining;
            result.remaining={};
            break;
        }
        if (contact->hit.initial_overlap) { result.initial_overlap=true; break; }
        if (result.contacts>=max_contacts) break;
        const auto& h=contact->hit;
        // Round the normal-axis displacement toward the safe side if the
        // float conversion would advance farther than the computed contact.
        const auto safe=[](float v,double f) {
            const double exact=double(v)*f;
            float rounded=float(exact);
            if (std::abs(double(rounded))>std::abs(exact))
                rounded=std::nextafter(rounded,0.f);
            return rounded;
        };
        Vec2 step{safe(result.remaining.x,h.fraction),safe(result.remaining.y,h.fraction)};
        auto next=translate_bounds_2d(result.bounds,step);
        // Float addition can round into a collider; do not commit an overlap.
        const auto overlap=world.first_hit(next,{},filter);
        if (overlap&&overlap->hit.initial_overlap) break;
        result.bounds=next;
        result.applied=result.applied+step;
        result.remaining=result.remaining-step;
        if (h.normal.x!=0) result.remaining.x=0;
        if (h.normal.y!=0) result.remaining.y=0;
        ++result.contacts;
        if (result.remaining.x==0&&result.remaining.y==0) break;
    }
    if (!finite(result.applied)) throw std::overflow_error("slide displacement overflow");
    return result;
}
} // namespace black::two_d
