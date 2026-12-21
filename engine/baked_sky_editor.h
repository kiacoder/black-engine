#pragma once
#include "scene.h"
#include <array>
#include <cstddef>

namespace black::editor {

// Inspector values only. Asset replacement belongs to scene loading, not slider history.
struct BakedSkyControlsV1 {
    bool enabled=false;
    float cloudYawRadians=0.f;
    float windRadiansPerSecond=.0016f;
    float cloudContrast=1.f;
    float shapeStrength=1.f;
    friend bool operator==(const BakedSkyControlsV1&,const BakedSkyControlsV1&) = default;
};

inline BakedSkyControlsV1 ReadBakedSkyControlsV1(const Scene& scene) noexcept {
    const auto& sky=scene.BakedSkyLayerV1();
    return {sky.enabled,sky.cloudYawRadians,sky.windRadiansPerSecond,sky.cloudContrast,sky.shapeStrength};
}

enum class SkyEditResult { applied, unchanged, invalid, empty, external_change };

// One instance per inspector/scene, used on the scene's editing thread. Call
// Apply once per committed edit (not per slider-paint event). This is in-memory
// undo/redo only; it never writes a scene profile or copies atlas pixels.
class BakedSkyEditHistoryV1 {
public:
    static constexpr std::size_t capacity=16;
    explicit BakedSkyEditHistoryV1(Scene& scene) noexcept : scene_(scene) { Reset(); }
    BakedSkyEditHistoryV1(const BakedSkyEditHistoryV1&)=delete;
    BakedSkyEditHistoryV1& operator=(const BakedSkyEditHistoryV1&)=delete;

    void Reset() noexcept {
        edits_={};
        used_=cursor_=0;
        observed_=ReadBakedSkyControlsV1(scene_);
        atlas_=scene_.BakedSkyLayerV1().atlas;
    }

    SkyEditResult Apply(const BakedSkyControlsV1& next) noexcept {
        if(auto changed=refresh();changed)return SkyEditResult::external_change;
        if(next==observed_)return SkyEditResult::unchanged;
        const auto previous=observed_;
        if(!set(next))return SkyEditResult::invalid;
        used_=cursor_;  // New branch, discard redo.
        if(used_==capacity){
            for(std::size_t i=1;i<used_;++i)edits_[i-1]=edits_[i];
            --used_;
        }
        edits_[used_++]={previous,next};
        cursor_=used_;
        return SkyEditResult::applied;
    }

    SkyEditResult Undo() noexcept {
        if(refresh())return SkyEditResult::external_change;
        if(!cursor_)return SkyEditResult::empty;
        if(!set(edits_[cursor_-1].before))return SkyEditResult::invalid;
        --cursor_;
        return SkyEditResult::applied;
    }

    SkyEditResult Redo() noexcept {
        if(refresh())return SkyEditResult::external_change;
        if(cursor_==used_)return SkyEditResult::empty;
        if(!set(edits_[cursor_].after))return SkyEditResult::invalid;
        ++cursor_;
        return SkyEditResult::applied;
    }

private:
    struct Edit { BakedSkyControlsV1 before,after; };
    Scene& scene_;
    std::array<Edit,capacity> edits_{};
    std::size_t used_=0,cursor_=0;
    BakedSkyControlsV1 observed_{};
    std::weak_ptr<const horizon::MaterialImageRgba8V1> atlas_;

    bool refresh() noexcept {
        const auto& current=scene_.BakedSkyLayerV1().atlas;
        if(ReadBakedSkyControlsV1(scene_)==observed_&&
            atlas_.lock()==current&&!atlas_.owner_before(current)&&!current.owner_before(atlas_))return false;
        Reset();
        return true;
    }

    bool set(const BakedSkyControlsV1& controls) noexcept {
        auto layer=scene_.BakedSkyLayerV1();
        layer.enabled=controls.enabled;
        layer.cloudYawRadians=controls.cloudYawRadians;
        layer.windRadiansPerSecond=controls.windRadiansPerSecond;
        layer.cloudContrast=controls.cloudContrast;
        layer.shapeStrength=controls.shapeStrength;
        if(!scene_.SetBakedSkyLayerV1(std::move(layer)))return false;
        observed_=controls;
        return true;
    }
};
}
