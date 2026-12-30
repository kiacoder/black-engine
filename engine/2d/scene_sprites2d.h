#pragma once
#include "scene2d.h"
#include "visibility2d.h"
#include "render_queue2d.h"
#include <new>
#include <type_traits>
#include <utility>

namespace black::two_d {
struct SpriteComponent2D {
    Sprite2D sprite{};
    Material2D material{};
    std::int32_t layer=0,order=0;
    OptionalClip2D clip{};
    bool enabled=true;
};
struct SceneCollectBudget2D {
    std::size_t max_entries=65536;
    std::size_t max_draws=65536;
    std::size_t max_transform_visits=1048576;
};
struct SpriteCollection2D {
    Prepared2D prepared;
    std::size_t visible=0,culled=0,disabled=0,stale=0;
    std::size_t transform_visits=0;
    std::size_t world_cache_hits=0; // logical visits are still charged on cache hits
};
enum class SceneCollectStatus2D {
    success, entry_budget, draw_budget, transform_budget,
    invalid_input, numeric_limit, resource_failure, unexpected_failure
};
// A store is bound to one Scene2D for its lifetime. Scene must outlive it.
class SceneSprites2D {
    struct Entry { Entity2D entity; SpriteComponent2D component; };
    const Scene2D& scene_;
    std::vector<Entry> entries_;
public:
    explicit SceneSprites2D(const Scene2D& scene):scene_(scene) {}
    SceneSprites2D(const Scene2D&&) = delete;
    void set(Entity2D entity,SpriteComponent2D component) {
        if (!scene_.alive(entity)) throw std::invalid_argument("stale sprite entity");
        if (!component.material.valid()) throw std::invalid_argument("invalid sprite material");
        if (component.clip && !component.clip->valid()) throw std::invalid_argument("invalid sprite clip");
        sprite_vertices(component.sprite);
        for (auto& entry:entries_) {
            if (entry.entity==entity) { entry.component=component; return; }
        }
        entries_.push_back({entity,component});
    }
    bool erase(Entity2D entity) {
        const auto old=entries_.size();
        std::erase_if(entries_,[&](const auto& entry){return entry.entity==entity;});
        return old!=entries_.size();
    }
    std::size_t prune_stale() {
        const auto old=entries_.size();
        std::erase_if(entries_,[&](const auto& entry){return !scene_.alive(entry.entity);});
        return old-entries_.size();
    }
private:
    SceneCollectStatus2D collect_impl(const Camera2D& camera,std::size_t max_batch,
                                     SceneCollectBudget2D budget,SpriteCollection2D& result,
                                     SceneWorldCache2D* cache=nullptr) const {
        const auto view=camera.world_to_screen();
        if(!max_batch||max_batch>16384) throw std::invalid_argument("invalid collection batch size");
        if(entries_.size()>budget.max_entries) return SceneCollectStatus2D::entry_budget;
        RenderQueue2D queue;
        auto remaining=budget.max_transform_visits;
        for (const auto& entry:entries_) {
            if (!scene_.alive(entry.entity)) { ++result.stale; continue; }
            const auto& c=entry.component;
            if (!c.enabled) { ++result.disabled; continue; }
            auto sprite=c.sprite;
            try {
                bool hit=false;
                const auto world=cache?scene_.world_bounded_cached(entry.entity,remaining,*cache,&hit):
                                       scene_.world_bounded(entry.entity,remaining);
                sprite.transform=world*sprite.transform;
                if(hit) ++result.world_cache_hits;
            } catch(const std::length_error&) {
                return SceneCollectStatus2D::transform_budget;
            }
            if (!detail::sprite_visible_projected(sprite_vertices(sprite),view,camera.viewport,c.clip)) {
                ++result.culled; continue;
            }
            if(queue.size()>=budget.max_draws) return SceneCollectStatus2D::draw_budget;
            sprite.transform=view*sprite.transform;
            queue.submit(sprite,c.material,c.layer,c.order,c.clip);
            ++result.visible;
        }
        result.transform_visits=budget.max_transform_visits-remaining;
        result.prepared=queue.prepare_consume(max_batch);
        return SceneCollectStatus2D::success;
    }
    SpriteCollection2D collect_throwing(const Camera2D& camera,std::size_t max_batch,
                                         SceneCollectBudget2D budget,SceneWorldCache2D* cache) const {
        SpriteCollection2D result;
        switch(collect_impl(camera,max_batch,budget,result,cache)) {
        case SceneCollectStatus2D::success: return result;
        case SceneCollectStatus2D::entry_budget: throw std::length_error("scene entry budget exceeded");
        case SceneCollectStatus2D::draw_budget: throw std::length_error("scene draw budget exceeded");
        case SceneCollectStatus2D::transform_budget: throw std::length_error("scene transform budget exceeded");
        default: throw std::logic_error("unexpected scene collection status");
        }
    }
    SceneCollectStatus2D collect_checked(const Camera2D& camera,SpriteCollection2D& output,
                                          std::size_t max_batch,SceneCollectBudget2D budget,
                                          SceneWorldCache2D* cache) const noexcept {
        static_assert(std::is_nothrow_move_assignable_v<SpriteCollection2D>);
        try {
            SpriteCollection2D candidate;
            const auto status=collect_impl(camera,max_batch,budget,candidate,cache);
            if(status==SceneCollectStatus2D::success) output=std::move(candidate);
            return status;
        } catch(const std::invalid_argument&) { return SceneCollectStatus2D::invalid_input; }
          catch(const std::overflow_error&) { return SceneCollectStatus2D::numeric_limit; }
          catch(const std::bad_alloc&) { return SceneCollectStatus2D::resource_failure; }
          catch(const std::length_error&) { return SceneCollectStatus2D::resource_failure; }
          catch(...) { return SceneCollectStatus2D::unexpected_failure; }
    }
public:
    // Compatibility entry point: retain the strict throwing budget contract.
    SpriteCollection2D collect(const Camera2D& camera,std::size_t max_batch=16384,
                               SceneCollectBudget2D budget={}) const {
        return collect_throwing(camera,max_batch,budget,nullptr);
    }
    SpriteCollection2D collect_cached(const Camera2D& camera,SceneWorldCache2D& cache,
                                      std::size_t max_batch=16384,SceneCollectBudget2D budget={}) const {
        return collect_throwing(camera,max_batch,budget,&cache);
    }
    // Checked entry point: failure preserves the last complete frame.
    [[nodiscard]] SceneCollectStatus2D try_collect(const Camera2D& camera,SpriteCollection2D& output,
                                                  std::size_t max_batch=16384,
                                                  SceneCollectBudget2D budget={}) const noexcept {
        return collect_checked(camera,output,max_batch,budget,nullptr);
    }
    [[nodiscard]] SceneCollectStatus2D try_collect_cached(const Camera2D& camera,SpriteCollection2D& output,
                                                         SceneWorldCache2D& cache,std::size_t max_batch=16384,
                                                         SceneCollectBudget2D budget={}) const noexcept {
        return collect_checked(camera,output,max_batch,budget,&cache);
    }
};
} // namespace black::two_d
