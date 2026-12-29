#pragma once
#include "scene_editor_gizmo.h"
#include "camera.h"

namespace black::editor::viewport::navigation {
enum class Mode { Orbit, Pan, Dolly };
struct Gesture {
    Mode mode{};Camera original{};Point3 anchor{};Pixel start{};
    double height=0,unitsPerPixel=0,distance=0;
};
inline Point3 Eye(const Camera& c)noexcept{return {c.position.x,c.position.y,c.position.z};}
inline Point3 Forward(const Camera& c)noexcept{auto f=c.Forward();return {f.x,f.y,f.z};}
inline bool Valid(const Camera& c)noexcept{
    using namespace detail;
    return Finite(Eye(c))&&std::abs(c.position.x)<=1e6&&std::abs(c.position.y)<=1e6&&std::abs(c.position.z)<=1e6&&
        Finite(c.yaw)&&Finite(c.pitch)&&std::abs(c.pitch)<1.571;
}
inline std::optional<Camera> WithEye(Camera c,Point3 eye)noexcept{
    if(!detail::Finite(eye)||std::abs(eye.x)>1e6||std::abs(eye.y)>1e6||std::abs(eye.z)>1e6)return {};
    c.position={float(eye.x),float(eye.y),float(eye.z)};
    return Valid(c)?std::optional{c}:std::nullopt;
}
inline std::optional<Point3> Anchor(const Camera& camera,std::optional<Point3> selected,double fallbackDistance=8)noexcept{
    using namespace detail;
    if(!Valid(camera)||!Finite(fallbackDistance))return {};
    const auto eye=Eye(camera),forward=Forward(camera);
    if(selected&&Finite(*selected)){
        const auto offset=Sub(*selected,eye);
        const double depth=Dot(offset,forward),distance=Length(offset);
        if(depth>=.2&&distance<=10000)return selected;
    }
    return Add(eye,Mul(forward,(std::clamp)(fallbackDistance,.2,10000.)));
}
inline std::optional<Gesture> Begin(Mode mode,const Camera& camera,std::optional<Point3> selection,
                                    const GizmoFrame& frame,Pixel start,double fallback=8)noexcept {
    using namespace detail;
    if(!Contains(frame.viewport,start)||!Valid(camera)||!Finite(frame.projection.at(1,1))||
       frame.projection.at(1,1)<=0)return {};
    auto anchor=Anchor(camera,selection,fallback);if(!anchor)return {};
    const auto offset=Sub(*anchor,Eye(camera));
    const double depth=Dot(offset,Forward(camera)),distance=Length(offset);
    const double units=2*depth/(double(frame.projection.at(1,1))*frame.viewport.height);
    if(!Finite(units)||units<=0||!Finite(distance)||distance<.1)return {};
    return Gesture{mode,camera,*anchor,start,frame.viewport.height,units,distance};
}
inline std::optional<Camera> Dolly(const Camera& original,Point3 anchor,double exponent)noexcept {
    using namespace detail;
    if(!Valid(original)||!Finite(anchor)||!Finite(exponent))return {};
    const auto offset=Sub(Eye(original),anchor);const double distance=Length(offset);
    if(!Finite(distance)||distance<1e-8)return {};
    const double next=(std::clamp)(distance*std::exp((std::clamp)(exponent,-8.,8.)),.2,10000.);
    if(next==distance)return original;
    return WithEye(original,Add(anchor,Mul(offset,next/distance)));
}
inline std::optional<Camera> Preview(const Gesture& g,Pixel cursor)noexcept {
    using namespace detail;
    if(!Valid(g.original)||!Finite(cursor)||!Finite(g.start)||!Finite(g.height)||g.height<=0||
       !Finite(g.anchor)||!Finite(g.unitsPerPixel)||g.unitsPerPixel<=0)return {};
    const double dx=(std::clamp)(cursor.x-g.start.x,-g.height*4,g.height*4);
    const double dy=(std::clamp)(cursor.y-g.start.y,-g.height*4,g.height*4);
    if(dx==0&&dy==0)return g.original;
    if(g.mode==Mode::Dolly)return Dolly(g.original,g.anchor,-3*(dx-dy)/g.height);
    const auto eye=Eye(g.original);
    const Point3 right{std::cos(g.original.yaw),0,std::sin(g.original.yaw)};
    if(g.mode==Mode::Pan){
        const auto up=Unit(Cross(right,Forward(g.original)));if(!up)return {};
        return WithEye(g.original,Add(eye,Add(Mul(right,-dx*g.unitsPerPixel),Mul(*up,dy*g.unitsPerPixel))));
    }
    if(g.mode!=Mode::Orbit)return {};
    Camera result=g.original;
    // Rotate both the eye offset and viewing direction about the anchor.
    // The chosen point stays at the same screen location instead of snapping
    // the camera to a new look-at direction when an orbit begins.
    result.Look(float(4*dx/g.height),float(-4*dy/g.height));
    const double yaw=std::remainder(double(result.yaw)-g.original.yaw,2*std::numbers::pi);
    const double pitch=double(result.pitch)-g.original.pitch;
    const auto offset=gizmo_detail::Rotate(Sub(eye,g.anchor),{0,1,0},-yaw);
    const Point3 newRight{std::cos(result.yaw),0,std::sin(result.yaw)};
    return WithEye(result,Add(g.anchor,gizmo_detail::Rotate(offset,newRight,pitch)));
}
inline std::optional<Camera> Wheel(const Camera& camera,std::optional<Point3> selected,double notches,double fallback=8)noexcept{
    if(!std::isfinite(notches))return {};
    if(notches==0)return Valid(camera)?std::optional{camera}:std::nullopt;
    auto anchor=Anchor(camera,selected,fallback);if(!anchor)return {};
    return Dolly(camera,*anchor,-.16*(std::clamp)(notches,-20.,20.));
}
inline std::optional<Camera> Focus(const Camera& camera,const detail::Bounds& bounds,const math::Mat4& projection)noexcept{
    using namespace detail;
    if(!Valid(camera)||!Finite(bounds.lo)||!Finite(bounds.hi)||
       bounds.lo.x>bounds.hi.x||bounds.lo.y>bounds.hi.y||bounds.lo.z>bounds.hi.z||
       !Finite(projection.at(0,0))||!Finite(projection.at(1,1))||projection.at(0,0)<=0||projection.at(1,1)<=0)return {};
    const auto center=Mul(Add(bounds.lo,bounds.hi),.5);
    const double radius=Length(Sub(bounds.hi,bounds.lo))*.5;
    const double halfAngle=std::atan(1./(std::max)(double(projection.at(0,0)),double(projection.at(1,1))));
    const double distance=(std::clamp)(1.15*radius/std::sin(halfAngle),.4,4000.);
    if(!Finite(distance))return {};
    return WithEye(camera,Sub(center,Mul(Forward(camera),distance)));
}

// A framing request may fit its target yet put the eye behind an unrelated
// wall or another object. Keep the original orientation when clear; try a
// small, deterministic set of elevated/side angles only on a proven block.
// Incomplete visibility must never be described as clear.
enum class FocusVisibility { Clear, Blocked, Unknown };
struct FocusResult { Camera camera{}; FocusVisibility visibility=FocusVisibility::Unknown; bool adjusted=false; };
template<class CheckVisibility>
inline std::optional<FocusResult> FocusVisible(const Camera& camera,const detail::Bounds& bounds,
                                               const math::Mat4& projection,CheckVisibility&& check) {
    const auto preferred=Focus(camera,bounds,projection);if(!preferred)return {};
    const auto center=detail::Mul(detail::Add(bounds.lo,bounds.hi),.5);
    const auto visibility=check(*preferred,center);
    if(visibility!=FocusVisibility::Blocked)return FocusResult{*preferred,visibility,false};
    // Downward look puts the eye above the target rather than below a roof.
    constexpr std::array<std::array<float,2>,6> alternatives{{
        {0,-.35f},{0,-.7f},{.5f,-.35f},{-.5f,-.35f},{1.f,-.5f},{-1.f,-.5f}
    }};
    for(const auto& angles:alternatives){
        Camera direction=camera;direction.Look(angles[0],angles[1]);
        const auto candidate=Focus(direction,bounds,projection);if(!candidate)continue;
        if(candidate->View().values==preferred->View().values)continue;
        const auto trial=check(*candidate,center);
        if(trial==FocusVisibility::Clear)return FocusResult{*candidate,trial,true};
        // An incomplete ray budget is not evidence of a usable alternate.
        if(trial==FocusVisibility::Unknown)break;
    }
    return FocusResult{*preferred,FocusVisibility::Blocked,false};
}
}
