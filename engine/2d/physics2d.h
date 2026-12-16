
#pragma once

#include "collision2d.h"
#include <algorithm>
#include <cmath>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <vector>

namespace black::two_d::physics {
struct Vector {
    double x{},y{};
    constexpr Vector operator+(Vector r) const noexcept { return {x+r.x,y+r.y}; }
    constexpr Vector operator-(Vector r) const noexcept { return {x-r.x,y-r.y}; }
    constexpr Vector operator*(double s) const noexcept { return {x*s,y*s}; }
};
inline double dot(Vector a,Vector b) noexcept { return a.x*b.x+a.y*b.y; }
struct BodyId {
    // IDs are local to the creating world and never reused in that world.
    std::uint64_t value{};
    auto operator<=>(const BodyId&) const = default;
};
struct Body {
    Vector center{},half{0.5,0.5},velocity{};
    double mass=0; // zero denotes an immovable static body
    double bounce=0,friction=0.4;
    CollisionFilter2D filter{};
};
struct Config {
    Vector gravity{0,9.81};
    double seconds_per_tick=1.0/60.0;
    double bounce_threshold=0.5;
    std::size_t body_capacity=96,contact_budget=128;
};
struct Contact {
    BodyId a,b;
    Vector normal; // from B toward A
    double tick_fraction{},normal_impulse{};
};
enum class Status { advanced, contact_budget, numeric_limit };
struct Step {
    Status status{};
    std::size_t pair_checks{},contacts{};
};

namespace detail {
inline constexpr double skin=1e-8, max_coordinate=1e6, max_speed=1e5;
inline bool bounded(Vector v,double m) noexcept {
    return std::abs(v.x)<=m && std::abs(v.y)<=m;
}
inline bool valid(const Body& b) noexcept {
    return bounded(b.center,max_coordinate)&&bounded(b.half,max_coordinate)&&
           b.half.x>=1e-4&&b.half.y>=1e-4&&bounded(b.velocity,max_speed)&&
           (b.mass==0|| (b.mass>=1e-4&&b.mass<=1e4))&&
           (b.mass!=0||(b.velocity.x==0&&b.velocity.y==0))&&
           b.bounce>=0&&b.bounce<=1&&b.friction>=0&&b.friction<=1;
}
inline bool overlap(const Body& a,const Body& b,double tolerance=0) noexcept {
    const auto d=a.center-b.center,h=a.half+b.half;
    return std::abs(d.x)<h.x-tolerance&&std::abs(d.y)<h.y-tolerance;
}
struct Hit { double seconds; Vector normal; };
inline std::optional<Hit> sweep(const Body& a,const Body& b,double time) noexcept {
    const auto d=a.center-b.center,h=a.half+b.half,v=a.velocity-b.velocity;
    double entry=-std::numeric_limits<double>::infinity(),exit=-entry;
    Vector n{};
    const auto slab=[&](double origin,double extent,double speed,Vector axis) {
        if (speed==0) return std::abs(origin)<extent;
        const double x=(-extent-origin)/speed,y=(extent-origin)/speed;
        const double start=std::min(x,y);
        if (start>entry) { entry=start; n=axis*(speed>0?-1.0:1.0); }
        exit=std::min(exit,std::max(x,y));
        return entry<exit;
    };
    if (!slab(d.x,h.x,v.x,{1,0})||!slab(d.y,h.y,v.y,{0,1})||
        entry<0||entry>time||entry>=exit) return std::nullopt;
    return Hit{entry,n};
}
} // namespace detail

// Fixed-tick, single-thread world. No allocation during tick, no pointers to
// simulation state exposed, and no partial step is published on failure.
class World {
    struct Entry { BodyId id; Body body; };
    Config config_;
    std::vector<Entry> bodies_,scratch_;
    std::vector<Contact> events_,pending_;
    std::uint64_t next_=1;
    bool placeable(const Body& b,BodyId self={}) const noexcept {
        for (const auto& e:bodies_)
            if (e.id!=self&&(b.mass!=0||e.body.mass!=0)&&
                can_collide_2d(b.filter,e.body.filter)&&detail::overlap(b,e.body))
                return false;
        return true;
    }
    auto find(BodyId id) noexcept {
        return std::lower_bound(bodies_.begin(),bodies_.end(),id,
                                [](const Entry& e,BodyId key){ return e.id<key; });
    }
    auto find(BodyId id) const noexcept {
        return std::lower_bound(bodies_.begin(),bodies_.end(),id,
                                [](const Entry& e,BodyId key){ return e.id<key; });
    }
    static double inv_mass(const Body& b) noexcept { return b.mass==0?0:1/b.mass; }
    double respond(Body& a,Body& b,Vector n) const noexcept {
        const double ia=inv_mass(a),ib=inv_mass(b);
        const auto relative=a.velocity-b.velocity;
        const double approach=-dot(relative,n);
        const double bounce=approach>=config_.bounce_threshold?std::max(a.bounce,b.bounce):0;
        const double j=(1+bounce)*approach/(ia+ib);
        const Vector tangent{-n.y,n.x};
        const double cap=std::min(a.friction,b.friction)*j;
        const double drag=std::clamp(-dot(relative,tangent)/(ia+ib),-cap,cap);
        const auto impulse=n*j+tangent*drag;
        a.velocity=a.velocity+impulse*ia;
        b.velocity=b.velocity-impulse*ib;
        return j;
    }
public:
    explicit World(Config c={}) : config_(c) {
        if (!detail::bounded(c.gravity,detail::max_speed)||!(c.seconds_per_tick>=1e-4&&
            c.seconds_per_tick<=0.1)||!(c.bounce_threshold>=0&&c.bounce_threshold<=detail::max_speed)||
            c.body_capacity==0||c.body_capacity>256||c.contact_budget==0||c.contact_budget>512)
            throw std::invalid_argument("invalid 2D physics configuration");
        bodies_.reserve(c.body_capacity); scratch_.reserve(c.body_capacity);
        events_.reserve(c.contact_budget); pending_.reserve(c.contact_budget);
    }
    World(const World&)=delete;
    World& operator=(const World&)=delete;
    double seconds_per_tick() const noexcept { return config_.seconds_per_tick; }
    std::size_t size() const noexcept { return bodies_.size(); }
    // View is valid until the next successful step or mutation.
    std::span<const Contact> contacts() const noexcept { return {events_.data(),events_.size()}; }
    [[nodiscard]] std::optional<BodyId> create(const Body& body) {
        if (bodies_.size()==config_.body_capacity||next_==std::numeric_limits<std::uint64_t>::max()||
            !detail::valid(body)||!placeable(body)) return {};
        const BodyId id{next_++};
        bodies_.push_back({id,body});
        events_.clear();
        return id;
    }
    [[nodiscard]] std::optional<Body> read(BodyId id) const noexcept {
        const auto it=find(id);
        if (it==bodies_.end()||it->id!=id) return {};
        return it->body;
    }
    [[nodiscard]] bool destroy(BodyId id) noexcept {
        const auto it=find(id);
        if (it==bodies_.end()||it->id!=id) return false;
        bodies_.erase(it); events_.clear();
        return true;
    }
    [[nodiscard]] bool teleport(BodyId id,Vector destination) noexcept {
        const auto it=find(id);
        if (it==bodies_.end()||it->id!=id) return false;
        auto candidate=it->body; candidate.center=destination;
        if (!detail::valid(candidate)||!placeable(candidate,id)) return false;
        it->body=candidate; events_.clear();
        return true;
    }
    [[nodiscard]] bool impulse(BodyId id,Vector impulse_) noexcept {
        const auto it=find(id);
        if (it==bodies_.end()||it->id!=id||it->body.mass==0) return false;
        const auto vel=it->body.velocity+impulse_*inv_mass(it->body);
        if (!detail::bounded(vel,detail::max_speed)) return false;
        it->body.velocity=vel; events_.clear();
        return true;
    }
    [[nodiscard]] Step tick() {
        scratch_.assign(bodies_.begin(),bodies_.end()); pending_.clear();
        const double dt=config_.seconds_per_tick;
        double left=dt;
        std::size_t checks=0;
        auto move=[&](double elapsed) {
            for (auto& e:scratch_) {
                auto& b=e.body;
                b.center=b.center+b.velocity*elapsed;
                if (!detail::valid(b)) return false;
            }
            return true;
        };
        for (auto& e:scratch_) {
            auto& b=e.body;
            if (b.mass!=0) b.velocity=b.velocity+config_.gravity*dt;
            if (!detail::valid(b)) return {Status::numeric_limit,checks,0};
        }
        while (left>0) {
            std::optional<detail::Hit> nearest;
            std::size_t first=0,second=0;
            for (std::size_t i=0;i<scratch_.size();++i)
                for (std::size_t j=i+1;j<scratch_.size();++j) {
                    const auto& a=scratch_[i].body;
                    const auto& b=scratch_[j].body;
                    if ((a.mass==0&&b.mass==0)||!can_collide_2d(a.filter,b.filter)) continue;
                    ++checks;
                    const auto hit=detail::sweep(a,b,left);
                    if (hit&&(!nearest||hit->seconds<nearest->seconds)) {
                        nearest=hit; first=i; second=j;
                    }
                }
            if (!nearest) {
                if (!move(left)) return {Status::numeric_limit,checks,0};
                break;
            }
            if (pending_.size()==config_.contact_budget) return {Status::contact_budget,checks,0};
            auto& a=scratch_[first]; auto& b=scratch_[second];
            // Stop a few representable units short to avoid a rounding-induced overlap.
            const double speed=-dot(a.body.velocity-b.body.velocity,nearest->normal);
            const double elapsed=std::max(0.0,nearest->seconds-detail::skin/speed);
            if (!move(elapsed)) return {Status::numeric_limit,checks,0};
            left=std::max(0.0,left-elapsed);
            const double j=respond(a.body,b.body,nearest->normal);
            if (!detail::valid(a.body)||!detail::valid(b.body))
                return {Status::numeric_limit,checks,0};
            pending_.push_back({a.id,b.id,nearest->normal,(dt-left)/dt,j});
        }
        // Fail closed on unexpected penetration, rather than publish corrupt state.
        for (std::size_t i=0;i<scratch_.size();++i)
            for (std::size_t j=i+1;j<scratch_.size();++j) {
                const auto& a=scratch_[i].body; const auto& b=scratch_[j].body;
                if ((a.mass!=0||b.mass!=0)&&can_collide_2d(a.filter,b.filter)&&
                    detail::overlap(a,b,detail::skin))
                    return {Status::numeric_limit,checks,0};
            }
        bodies_.swap(scratch_); events_.swap(pending_);
        return {Status::advanced,checks,events_.size()};
    }
};
} // namespace black::two_d::physics
