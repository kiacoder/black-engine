#pragma once
#include "scene_editor_gizmo.h"

// A rendered viewport has one immutable presentation stamp. Never paint a
// newer CPU transform/camera over an older submitted image, or pick against
// state the user has not yet seen. A failed frame invalidates its stamp.
namespace black::app::editor_presentation {
struct FrameStamp {
    std::uint64_t identity=0,revision=0;
    editor::viewport::GizmoFrame frame{};
    // Transient rendering/visibility changes do not mutate Scene revisions.
    std::uint64_t displayPolicyRevision=0;
};
inline bool SameViewport(const editor::viewport::GizmoFrame& a,const editor::viewport::GizmoFrame& b)noexcept{
    return a.viewport.x==b.viewport.x&&a.viewport.y==b.viewport.y&&
        a.viewport.width==b.viewport.width&&a.viewport.height==b.viewport.height;
}
inline bool SameFrame(const editor::viewport::GizmoFrame& a,const editor::viewport::GizmoFrame& b)noexcept{
    return SameViewport(a,b)&&a.view.values==b.view.values&&a.projection.values==b.projection.values;
}
inline FrameStamp Capture(const Scene& scene,const editor::viewport::GizmoFrame& frame,std::uint64_t displayPolicyRevision=0)noexcept{
    return {scene.IdentityV1(),scene.Revision(),frame,displayPolicyRevision};
}
inline bool SameStamp(const FrameStamp& a,const FrameStamp& b)noexcept{
    return a.identity==b.identity&&a.revision==b.revision&&a.displayPolicyRevision==b.displayPolicyRevision&&SameFrame(a.frame,b.frame);
}
// One bounded pointer gesture can wait for a matching presentation. Keep
// its down/latest/up coordinates, not an unbounded queue of mouse samples.
struct DeferredPress {
    FrameStamp target{};
    editor::viewport::Pixel down{}, latest{};
    bool additive=false, released=false,precision=false;
    std::uint64_t interactionRevision=0;
};
class DeferredPointer {
    std::optional<DeferredPress> pending_;
public:
    bool Begin(const FrameStamp& stamp,editor::viewport::Pixel p,bool additive,bool precision=false,std::uint64_t interactionRevision=0)noexcept{
        if(pending_||!stamp.identity)return false;
        pending_=DeferredPress{stamp,p,p,additive,false,precision,interactionRevision};return true;
    }
    bool Active()const noexcept{return pending_.has_value();}
    bool Held()const noexcept{return pending_&&!pending_->released;}
    void Motion(editor::viewport::Pixel p)noexcept{if(Held())pending_->latest=p;}
    void Release(editor::viewport::Pixel p)noexcept{
        if(Held()){pending_->latest=p;pending_->released=true;}
    }
    void Cancel()noexcept{pending_.reset();}
    std::optional<DeferredPress> Take(const FrameStamp& completed,std::uint64_t interactionRevision=0)noexcept{
        auto request=pending_;pending_.reset();
        if(request&&SameStamp(request->target,completed)&&request->interactionRevision==interactionRevision)return request;
        return {};
    }
};
// Cache the geometry of the displayed gizmo, not an earlier Scene or camera.
// Hover only changes hot-handle paint, so it need not rebuild the geometry.
struct GizmoOverlayKey {
    FrameStamp stamp{};
    EntityHandle primary{};
    std::uint64_t metadataRevision=0;
    editor::viewport::GizmoMode mode{};
    editor::viewport::GizmoSpace space{};
    bool centerPivot=false;
    double radius=0;
};
inline bool SameGizmoOverlayKey(const GizmoOverlayKey& a,const GizmoOverlayKey& b)noexcept{
    return SameStamp(a.stamp,b.stamp)&&a.primary==b.primary&&a.metadataRevision==b.metadataRevision&&
           a.mode==b.mode&&a.space==b.space&&a.centerPivot==b.centerPivot&&a.radius==b.radius;
}
class PresentedFrame {
    std::optional<FrameStamp> displayed_;
    std::uint64_t serial_=0;
public:
    bool Publish(const FrameStamp& stamp,std::uint64_t serial)noexcept{
        if(!stamp.identity||!serial||serial<=serial_)return false;
        displayed_=stamp;serial_=serial;return true;
    }
    void Invalidate()noexcept{displayed_.reset();}
    bool Matches(const Scene& scene,const editor::viewport::GizmoFrame& frame,std::uint64_t displayPolicyRevision=0)const noexcept{
        return displayed_&&SameStamp(*displayed_,Capture(scene,frame,displayPolicyRevision));
    }
    bool CanKeepOldOverlay(const Scene& scene,const editor::viewport::GizmoFrame& frame,std::uint64_t displayPolicyRevision=0)const noexcept{
        return displayed_&&displayed_->identity==scene.IdentityV1()&&displayed_->displayPolicyRevision==displayPolicyRevision&&SameViewport(displayed_->frame,frame);
    }
    const std::optional<FrameStamp>& Displayed()const noexcept{return displayed_;}
    std::uint64_t Serial()const noexcept{return serial_;}
};
} // namespace black::app::editor_presentation
