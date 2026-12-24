#pragma once
#include "scene2d.h"
#include "visibility2d.h"
#include "render_queue2d.h"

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
    SpriteCollection2D collect(const Camera2D& camera,std::size_t max_batch=16384,SceneCollectBudget2D budget={}) const {
        const auto view=camera.world_to_screen();
        if(!max_batch||max_batch>16384) throw std::invalid_argument("invalid collection batch size");
        if(entries_.size()>budget.max_entries) throw std::length_error("scene entry budget exceeded");
        RenderQueue2D queue;
        SpriteCollection2D result;
        auto remaining=budget.max_transform_visits;
        for (const auto& entry:entries_) {
            if (!scene_.alive(entry.entity)) { ++result.stale; continue; }
            const auto& c=entry.component;
            if (!c.enabled) { ++result.disabled; continue; }
            auto sprite=c.sprite;
            sprite.transform=scene_.world_bounded(entry.entity,remaining)*sprite.transform;
            if (!detail::sprite_visible_projected(sprite_vertices(sprite),view,camera.viewport,c.clip)) {
                ++result.culled; continue;
            }
            if(queue.size()>=budget.max_draws) throw std::length_error("scene draw budget exceeded");
            sprite.transform=view*sprite.transform;
            queue.submit(sprite,c.material,c.layer,c.order,c.clip);
            ++result.visible;
        }
        result.transform_visits=budget.max_transform_visits-remaining;
        result.prepared=queue.prepare(max_batch);
        return result;
    }
};
} // namespace black::two_d
