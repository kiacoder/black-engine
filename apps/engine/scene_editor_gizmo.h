#pragma once
#include "scene_editor_viewport_math.h"
#include "scene_editor_model.h"
#include <numbers>
#include <vector>

namespace black::editor::viewport {
enum class GizmoMode { Select, Translate, Rotate, Scale };
enum class GizmoHandle { X, Y, Z, XY, XZ, YZ, Free, ViewRing, Arcball };
enum class GizmoSpace { World, Local, Parent };
struct GizmoFrame { math::Mat4 view{}, projection{}; Viewport viewport{}; };
struct GizmoSnap { double translation=0, rotationDegrees=0, scale=0; };
struct Basis { std::array<Point3,3> axis{}; };

inline std::optional<Basis> GizmoBasis(GizmoSpace space,const math::Mat4& world,
                                      const math::Mat4* parent=nullptr) noexcept {
    using namespace detail;
    if(!ValidAffine(world))return {};
    if(space==GizmoSpace::World)return Basis{{Point3{1,0,0},Point3{0,1,0},Point3{0,0,1}}};
    if(space!=GizmoSpace::Local&&space!=GizmoSpace::Parent)return {};
    const auto& m=space==GizmoSpace::Local?world:(parent?*parent:world);
    if(space==GizmoSpace::Parent&&!parent)return {}; // no invented hierarchy
    if(!ValidAffine(m))return {};
    auto x=AxisDirection(Axis::X,AxisSpace::Local,m);
    auto y=AxisDirection(Axis::Y,AxisSpace::Local,m);
    auto z=AxisDirection(Axis::Z,AxisSpace::Local,m);
    if(!x||!y||!z)return {};
    // Orthonormalize even an affine/sheared transform; preserve handedness.
    y=Unit(Sub(*y,Mul(*x,Dot(*x,*y))));
    if(!y)return {};
    auto n=Unit(Cross(*x,*y));if(!n||std::abs(Dot(*n,*z))<1e-6)return {};
    if(Dot(*n,*z)<0)*n=Mul(*n,-1);
    return Basis{{*x,*y,*n}};
}
inline Point3 GizmoPivot(const math::Mat4& m) noexcept {
    return {m.at(3,0),m.at(3,1),m.at(3,2)};
}
namespace gizmo_detail {
using namespace detail;
inline std::optional<Point3> PlanePoint(const Ray& r,Point3 pivot,Point3 normal) noexcept {
    if(!ValidRay(r)||!Finite(pivot)||!Finite(normal)||std::abs(Length(normal)-1)>1e-8)return {};
    const double d=Dot(r.direction,normal);
    if(std::abs(d)<1e-5)return {};
    const double t=Dot(Sub(pivot,r.origin),normal)/d;
    if(!Finite(t)||t<0||t>r.length)return {};
    return Add(r.origin,Mul(r.direction,t));
}
inline std::array<int,2> Axes(GizmoHandle h) noexcept {
    switch(h){
    case GizmoHandle::X:return {0,-1};case GizmoHandle::Y:return {1,-1};
    case GizmoHandle::Z:return {2,-1};case GizmoHandle::XY:return {0,1};
    case GizmoHandle::XZ:return {0,2};case GizmoHandle::YZ:return {1,2};
    default:return {-1,-1};
    }
}
inline std::optional<Basis> CameraBasis(const math::Mat4& view) noexcept {
    if(!ValidAffine(view))return {};
    const auto r=Unit({view.at(0,0),view.at(1,0),view.at(2,0)});
    const auto u=Unit({view.at(0,1),view.at(1,1),view.at(2,1)});
    const auto f=Unit({view.at(0,2),view.at(1,2),view.at(2,2)});
    if(!r||!u||!f||std::abs(Dot(*r,*u))>1e-5||std::abs(Dot(*r,*f))>1e-5||std::abs(Dot(*u,*f))>1e-5)return {};
    return Basis{{*r,*u,*f}};
}
inline double Snap(double x,double step) noexcept {
    return step>0?std::round(x/step)*step:x;
}
inline bool ValidSnap(GizmoSnap s) noexcept {
    return Finite(s.translation)&&s.translation>=0&&Finite(s.rotationDegrees)&&s.rotationDegrees>=0&&Finite(s.scale)&&s.scale>=0;
}
inline bool ValidTransform(const math::Mat4& m) noexcept {
    return black::app::ValidEditorWorld(m);
}
inline std::optional<math::Mat4> Translate(const math::Mat4& m,Point3 delta) noexcept {
    if(!Finite(delta)||Length(delta)>1e6)return {};
    const Point3 p=Add(GizmoPivot(m),delta);
    if(!Finite(p)||std::abs(p.x)>1e6||std::abs(p.y)>1e6||std::abs(p.z)>1e6)return {};
    auto out=m;out.at(3,0)=float(p.x);out.at(3,1)=float(p.y);out.at(3,2)=float(p.z);
    return out;
}
inline Point3 Rotate(Point3 v,Point3 axis,double radians) noexcept {
    const double c=std::cos(radians),s=std::sin(radians);
    return Add(Add(Mul(v,c),Mul(Cross(axis,v),s)),Mul(axis,Dot(axis,v)*(1-c)));
}
inline std::optional<math::Mat4> RotateMatrix(const math::Mat4& m,Point3 axis,double radians,std::optional<Point3> pivot={}) noexcept {
    if(!Finite(radians)||std::abs(Length(axis)-1)>1e-8)return {};
    auto out=m;
    for(int i=0;i<3;++i){
        const auto v=Rotate({m.at(i,0),m.at(i,1),m.at(i,2)},axis,radians);
        if(!Finite(v))return {};
        out.at(i,0)=float(v.x);out.at(i,1)=float(v.y);out.at(i,2)=float(v.z);
    }
    if(pivot){
        const auto position=Add(*pivot,Rotate(Sub(GizmoPivot(m),*pivot),axis,radians));
        if(!Finite(position)||std::abs(position.x)>1e6||std::abs(position.y)>1e6||std::abs(position.z)>1e6)return {};
        out.at(3,0)=float(position.x);out.at(3,1)=float(position.y);out.at(3,2)=float(position.z);
    }
    return ValidTransform(out)?std::optional{out}:std::nullopt;
}
inline std::optional<math::Mat4> ScaleMatrix(const math::Mat4& m,const Basis& basis,const std::array<double,3>& factor,std::optional<Point3> pivot={}) noexcept {
    auto out=m;
    for(double f:factor)if(!Finite(f)||f<1e-4||f>1e4)return {};
    for(int i=0;i<3;++i){
        Point3 v{m.at(i,0),m.at(i,1),m.at(i,2)},result{};
        for(int j=0;j<3;++j)result=Add(result,Mul(basis.axis[j],Dot(v,basis.axis[j])*factor[j]));
        if(!Finite(result))return {};
        out.at(i,0)=float(result.x);out.at(i,1)=float(result.y);out.at(i,2)=float(result.z);
    }
    if(pivot){
        const auto offset=Sub(GizmoPivot(m),*pivot);
        Point3 position=*pivot;
        for(int j=0;j<3;++j)position=Add(position,Mul(basis.axis[j],Dot(offset,basis.axis[j])*factor[j]));
        if(!Finite(position)||std::abs(position.x)>1e6||std::abs(position.y)>1e6||std::abs(position.z)>1e6)return {};
        out.at(3,0)=float(position.x);out.at(3,1)=float(position.y);out.at(3,2)=float(position.z);
    }
    return ValidTransform(out)?std::optional{out}:std::nullopt;
}
inline std::optional<Point3> Sphere(Pixel p,Pixel center,double radius,const Basis& camera) noexcept {
    if(!Finite(p)||!Finite(center)||!Finite(radius)||radius<8)return {};
    double x=(p.x-center.x)/radius,y=(center.y-p.y)/radius;
    const double d=std::hypot(x,y);if(!Finite(d))return {};
    double z=0;
    if(d>1){x/=d;y/=d;}else z=std::sqrt((std::max)(0.,1-d*d));
    return Unit(Add(Add(Mul(camera.axis[0],x),Mul(camera.axis[1],y)),Mul(camera.axis[2],z)));
}
} // namespace gizmo_detail

// Frozen projected world radius used by both painted handles and scaling.
inline std::optional<double> GizmoWorldLength(const GizmoFrame& frame,Point3 pivot,Pixel center,
                                             const Basis& camera,double radius) noexcept {
    using namespace detail;using namespace gizmo_detail;
    const auto r2=BuildViewportRay(frame.view,frame.projection,frame.viewport,{center.x+radius,center.y});
    const auto r3=BuildViewportRay(frame.view,frame.projection,frame.viewport,{center.x-radius,center.y});
    if(!r2&&!r3)return {};
    auto point=PlanePoint(r2?*r2:*r3,pivot,camera.axis[2]);
    if(!point)return {};
    const double len=Length(Sub(*point,pivot));return Finite(len)&&len>=1e-8&&len<=1e6?std::optional{len}:std::nullopt;
}
struct GizmoDrag {
    GizmoMode mode{};GizmoHandle handle{};math::Mat4 original{};
    Basis basis{},camera{};GizmoFrame frame{};GizmoSnap snap{};
    Pixel start{},center{};Point3 pivot{},normal{},firstPoint{};
    double radius=80,startAxis=0;
    Pixel scaleScreenAxis{};
    double gain=1; // frozen for the entire transaction
};

inline std::optional<GizmoDrag> BeginGizmo(GizmoMode mode,GizmoHandle handle,GizmoSpace space,
        const math::Mat4& original,const GizmoFrame& frame,Pixel start,GizmoSnap snap={},
        const math::Mat4* parent=nullptr,double radius=80,std::optional<Point3> pivotOverride={},double gain=1) noexcept {
    using namespace detail;using namespace gizmo_detail;
    if(mode==GizmoMode::Select||!ValidTransform(original)||!ValidSnap(snap)||!Finite(radius)||radius<8||!Finite(gain)||gain<.000001||gain>10)return {};
    const auto basis=GizmoBasis(space,original,parent),camera=CameraBasis(frame.view);
    const auto ray=BuildViewportRay(frame.view,frame.projection,frame.viewport,start);
    const auto pivot=pivotOverride.value_or(GizmoPivot(original));
    const auto center=ProjectWorld(frame.view,frame.projection,frame.viewport,pivot);
    if(!basis||!camera||!ray||!center)return {};
    GizmoDrag d{mode,handle,original,*basis,*camera,frame,snap,start,center->pixel,pivot,{}, {},radius,0};
    d.gain=gain;
    const auto ix=Axes(handle);
    if(mode==GizmoMode::Translate){
        if(ix[0]>=0&&ix[1]<0){
            const auto v=AxisParameter(pivot,basis->axis[ix[0]],*ray);if(!v)return {};d.startAxis=*v;
        }else{
            if(handle==GizmoHandle::Free)d.normal=camera->axis[2];
            else if(ix[0]>=0&&ix[1]>=0){const auto n=Unit(Cross(basis->axis[ix[0]],basis->axis[ix[1]]));if(!n)return {};d.normal=*n;}
            else return {};
            const auto p=PlanePoint(*ray,pivot,d.normal);if(!p)return {};d.firstPoint=*p;
        }
    }else if(mode==GizmoMode::Rotate){
        if(handle==GizmoHandle::Arcball){auto p=Sphere(start,d.center,radius,*camera);if(!p)return {};d.firstPoint=*p;}
        else {
            if(handle==GizmoHandle::ViewRing)d.normal=camera->axis[2];
            else if(ix[0]>=0&&ix[1]<0)d.normal=basis->axis[ix[0]];
            else return {};
            auto p=PlanePoint(*ray,pivot,d.normal);if(!p)return {};
            auto u=Unit(Sub(*p,pivot));if(!u||Length(Sub(*p,pivot))<1e-6)return {};d.firstPoint=*u;
        }
    }else if(mode==GizmoMode::Scale){
        if(ix[0]<0&&handle!=GizmoHandle::Free)return {};
        if(ix[0]>=0&&ix[1]<0){
            auto len=GizmoWorldLength(frame,pivot,center->pixel,*camera,radius);if(!len)return {};
            auto end=ProjectWorld(frame.view,frame.projection,frame.viewport,Add(pivot,Mul(basis->axis[ix[0]],*len)));
            if(!end)return {};
            const double x=end->pixel.x-center->pixel.x,y=end->pixel.y-center->pixel.y,n=std::hypot(x,y);
            if(!Finite(n)||n<radius*.2)return {};
            d.scaleScreenAxis={x/n,y/n};
        }
    }else return {};
    return d;
}
// Relative rotation is independent of cursor position. The initial visible
// ring establishes a signed tangent; the accumulated motion can then cross
// any number of viewport edges without changing coordinate systems.
struct RelativeRotation {
    Pixel tangent{};
    double pixelsPerRadian=80,angle=0;
    std::array<double,4> quaternion{1,0,0,0}; // w,x,y,z; world-space arcball
};
inline std::optional<RelativeRotation> BeginRelativeRotation(const GizmoDrag& d)noexcept{
    using namespace detail;using namespace gizmo_detail;
    if(d.mode!=GizmoMode::Rotate||!ValidTransform(d.original)||!ValidSnap(d.snap)||!Finite(d.radius)||d.radius<8)return {};
    RelativeRotation state;state.pixelsPerRadian=d.radius;
    if(d.handle==GizmoHandle::Arcball)return state;
    const auto len=GizmoWorldLength(d.frame,d.pivot,d.center,d.camera,d.radius);
    if(!len)return {};
    const double r=*len*(d.handle==GizmoHandle::ViewRing?1.18:1.);
    const auto project=[&](double angle){
        return ProjectWorld(d.frame.view,d.frame.projection,d.frame.viewport,
                            Add(d.pivot,Mul(Rotate(d.firstPoint,d.normal,angle),r)));
    };
    constexpr double step=.01;
    const auto a=project(-step),b=project(step);
    if(!a||!b)return {};
    const double x=b->pixel.x-a->pixel.x,y=b->pixel.y-a->pixel.y,n=std::hypot(x,y);
    if(!Finite(n)||n<1e-6)return {};
    state.tangent={x/n,y/n};
    // Avoid excessive sensitivity for a nearly edge-on projected ring.
    state.pixelsPerRadian=(std::clamp)(n/(2*step),d.radius*.5,d.radius*2.);
    return state;
}
inline std::optional<math::Mat4> PreviewRelativeRotation(const GizmoDrag& d,RelativeRotation& state,Pixel delta)noexcept{
    using namespace detail;using namespace gizmo_detail;
    if(d.mode!=GizmoMode::Rotate||!Finite(delta)||std::abs(delta.x)>1e6||std::abs(delta.y)>1e6||
       !Finite(state.pixelsPerRadian)||state.pixelsPerRadian<4)return {};
    auto next=state;
    Point3 axis=d.normal;double radians=0;
    if(d.handle==GizmoHandle::Arcball){
        const double magnitude=std::hypot(delta.x,delta.y);
        if(magnitude>0){
            // Incremental camera-space trackball, accumulated as a normalized
            // quaternion rather than combining float matrices at every sample.
            auto unit=Unit(Add(Mul(d.camera.axis[1],delta.x),Mul(d.camera.axis[0],delta.y)));
            if(!unit)return {};
            const double half=std::remainder(magnitude*d.gain/state.pixelsPerRadian,2*std::numbers::pi)*.5;
            const double w=std::cos(half),k=std::sin(half);
            const Point3 v=Mul(*unit,k),q{next.quaternion[1],next.quaternion[2],next.quaternion[3]};
            const auto vq=Add(Add(Mul(q,w),Mul(v,next.quaternion[0])),Cross(v,q));
            const double wq=w*next.quaternion[0]-Dot(v,q);
            const double n=std::hypot(wq,Length(vq));
            if(!Finite(n)||n<1e-12)return {};
            next.quaternion={wq/n,vq.x/n,vq.y/n,vq.z/n};
        }
        const auto& q=next.quaternion;
        const double sign=q[0]<0?-1.:1.;
        const Point3 v{sign*q[1],sign*q[2],sign*q[3]};
        const double length=Length(v);
        if(length<1e-12){state=next;return d.original;}
        axis=Mul(v,1/length);
        radians=2*std::atan2(length,sign*q[0]);
    }else{
        next.angle+=(delta.x*next.tangent.x+delta.y*next.tangent.y)*d.gain/next.pixelsPerRadian;
        if(!Finite(next.angle)||std::abs(next.angle)>1e9)return {};
        radians=next.angle;
    }
    const double step=d.snap.rotationDegrees*std::numbers::pi/180.;
    const double snapped=std::remainder(Snap(radians,step),2*std::numbers::pi);
    auto result=std::abs(snapped)<1e-12?std::optional{d.original}:RotateMatrix(d.original,axis,snapped,d.pivot);
    if(result)state=next;
    return result;
}
inline std::optional<double> RingAngle(const GizmoDrag& d,Pixel cursor) noexcept {
    using namespace detail;using namespace gizmo_detail;
    if(d.mode!=GizmoMode::Rotate||d.handle==GizmoHandle::Arcball||!Contains(d.frame.viewport,cursor))return {};
    auto ray=BuildViewportRay(d.frame.view,d.frame.projection,d.frame.viewport,cursor);if(!ray)return {};
    auto point=PlanePoint(*ray,d.pivot,d.normal);if(!point)return {};
    auto u=Unit(Sub(*point,d.pivot));if(!u)return {};
    return std::atan2(Dot(d.normal,Cross(d.firstPoint,*u)),Dot(d.firstPoint,*u));
}
inline std::optional<math::Mat4> PreviewGizmo(const GizmoDrag& d,Pixel cursor,
                                              std::optional<double> continuousRing={}) noexcept {
    using namespace detail;using namespace gizmo_detail;
    if(!ValidTransform(d.original)||!ValidSnap(d.snap)||!Contains(d.frame.viewport,cursor))return {};
    const auto ix=Axes(d.handle);
    if(d.mode==GizmoMode::Translate){
        auto ray=BuildViewportRay(d.frame.view,d.frame.projection,d.frame.viewport,cursor);if(!ray)return {};
        if(ix[0]>=0&&ix[1]<0){
            auto p=AxisParameter(d.pivot,d.basis.axis[ix[0]],*ray);if(!p)return {};
            return Translate(d.original,Mul(d.basis.axis[ix[0]],Snap((*p-d.startAxis)*d.gain,d.snap.translation)));
        }
        auto p=PlanePoint(*ray,d.pivot,d.normal);if(!p)return {};
        const auto delta=Sub(*p,d.firstPoint);
        const auto a=d.handle==GizmoHandle::Free?d.camera.axis[0]:d.basis.axis[ix[0]];
        const auto b=d.handle==GizmoHandle::Free?d.camera.axis[1]:d.basis.axis[ix[1]];
        return Translate(d.original,Add(Mul(a,Snap(Dot(delta,a)*d.gain,d.snap.translation)),Mul(b,Snap(Dot(delta,b)*d.gain,d.snap.translation))));
    }
    if(d.mode==GizmoMode::Rotate){
        Point3 axis=d.normal;double radians=0;
        if(d.handle==GizmoHandle::Arcball){
            auto p=Sphere(cursor,d.center,d.radius,d.camera);if(!p)return {};
            auto cross=Cross(d.firstPoint,*p);const double dot=(std::clamp)(Dot(d.firstPoint,*p),-1.,1.);
            if(Length(cross)<1e-10){if(dot>0)return d.original;return {};}
            axis=*Unit(cross);radians=std::atan2(Length(cross),dot);
        }else{
            const auto angle=continuousRing?continuousRing:RingAngle(d,cursor);
            if(!angle||!Finite(*angle)||std::abs(*angle)>10000)return {};
            radians=*angle;
        }
        constexpr double rad=std::numbers::pi/180.;
        const double snapped=std::remainder(Snap(radians*d.gain,d.snap.rotationDegrees*rad),2*std::numbers::pi);
        if(std::abs(snapped)<1e-12)return d.original;
        return RotateMatrix(d.original,axis,snapped,d.pivot);
    }
    if(d.mode==GizmoMode::Scale){
        const double dx=(cursor.x-d.start.x)/d.radius,dy=(d.start.y-cursor.y)/d.radius;
        std::array<double,3> factors{1,1,1};
        auto f=[&](double delta){return 1+Snap(std::exp((std::clamp)(delta*d.gain,-9.,9.))-1,d.snap.scale);};
        if(d.handle==GizmoHandle::Free)factors.fill(f((dx+dy)*.5));
        else if(ix[0]>=0){
            if(ix[1]>=0){factors[ix[0]]=f(dx);factors[ix[1]]=f(dy);}
            else factors[ix[0]]=f(dx*d.scaleScreenAxis.x-dy*d.scaleScreenAxis.y);
        }
        else return {};
        if(factors==std::array<double,3>{1,1,1})return d.original;
        return ScaleMatrix(d.original,d.basis,factors,d.pivot);
    }
    return {};
}

// Screen geometry is shared by drawing and hit testing. It contains no Win32 or
// renderer state; the same overlay works for Vulkan and D3D swapchains.
struct GizmoShape { GizmoHandle handle{};std::vector<Pixel> points;bool closed=false;bool filled=false;bool paint=true; };
struct GizmoFacet {
    GizmoHandle handle{};
    std::array<Point3,3> world{};
    std::array<ProjectedPoint,3> projected{};
    std::array<float,3> light{};
};
struct GizmoSurfaceSample {float depth=std::numeric_limits<float>::infinity(),light=0;GizmoHandle handle{};};
inline bool SurfaceCovered(const GizmoSurfaceSample& s)noexcept{return std::isfinite(s.depth);}
inline bool SurfaceCloser(const GizmoSurfaceSample& candidate,const GizmoSurfaceSample& prior)noexcept{
    if(!SurfaceCovered(candidate))return false;
    if(!SurfaceCovered(prior))return true;
    // The central free-move handle is deliberately on top: it is the user's
    // central control even when a foreshortened shaft overlaps it.
    if(candidate.handle!=prior.handle&&(candidate.handle==GizmoHandle::Free||prior.handle==GizmoHandle::Free))
        return candidate.handle==GizmoHandle::Free;
    return candidate.depth<prior.depth;
}
inline GizmoSurfaceSample SampleFacet(const GizmoFacet& f,Pixel p)noexcept{
    const auto a=f.projected[0].pixel,b=f.projected[1].pixel,c=f.projected[2].pixel;
    const auto edge=[](Pixel x,Pixel y,Pixel z){return (y.x-x.x)*(z.y-x.y)-(y.y-x.y)*(z.x-x.x);};
    const double area=edge(a,b,c);if(!std::isfinite(area)||std::abs(area)<1e-9)return {};
    const double u=edge(b,c,p)/area,v=edge(c,a,p)/area,w=edge(a,b,p)/area;
    if(u< -1e-8||v< -1e-8||w< -1e-8)return {};
    const double depth=u*f.projected[0].depth+v*f.projected[1].depth+w*f.projected[2].depth;
    const double light=u*f.light[0]+v*f.light[1]+w*f.light[2];
    if(!std::isfinite(depth)||depth<0||depth>1||!std::isfinite(light))return {};
    return {float(depth),float(light),f.handle};
}
struct GizmoLabel {GizmoHandle handle{};Pixel position{};};
struct GizmoLayout { Pixel center{};double radius=80;std::vector<GizmoShape> shapes;std::vector<GizmoLabel> labels;std::vector<GizmoFacet> facets; };
// Actual volumetric meshes are built in the same world basis as the drag.
// These facets are projected with the canonical camera and depth-tested
// against each other, not screen-space triangle-shaped arrows.
namespace gizmo_detail {
inline float GizmoLight(Point3 normal,const Basis& camera)noexcept{
    const auto light=Unit(Add(Add(Mul(camera.axis[0],-.38),Mul(camera.axis[1],.62)),Mul(camera.axis[2],.70)));
    if(!light)return .8f;
    const double diffuse=(std::max)(0.,Dot(normal,*light));
    const double highlight=std::pow((std::max)(0.,Dot(normal,camera.axis[2])),12.);
    return float((std::clamp)(.40+.63*diffuse+.15*highlight,.40,1.15));
}
inline void AddFacet(GizmoLayout& layout,const GizmoFrame& frame,const Basis& camera,GizmoHandle handle,
                     std::array<Point3,3> points,std::array<Point3,3> normals){
    GizmoFacet f;f.handle=handle;f.world=points;
    for(unsigned i=0;i<3;++i){
        auto projected=ProjectWorld(frame.view,frame.projection,frame.viewport,points[i]);if(!projected)return;
        f.projected[i]=*projected;f.light[i]=GizmoLight(normals[i],camera);
    }
    const auto a=f.projected[0].pixel,b=f.projected[1].pixel,c=f.projected[2].pixel;
    if(std::abs((b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x))<1e-8)return;
    layout.facets.push_back(f);
}
inline void FacetQuad(GizmoLayout& l,const GizmoFrame& f,const Basis& camera,GizmoHandle h,
                      Point3 a,Point3 b,Point3 c,Point3 d,Point3 na,Point3 nb,Point3 nc,Point3 nd){
    AddFacet(l,f,camera,h,{a,b,c},{na,nb,nc});AddFacet(l,f,camera,h,{a,c,d},{na,nc,nd});
}
inline void SolidCube(GizmoLayout& l,const GizmoFrame& f,const Basis& camera,GizmoHandle h,
                      Point3 center,const Basis& basis,double half){
    for(unsigned i=0;i<3;++i)for(double sign:{-1.,1.}){
        const auto n=Mul(basis.axis[i],sign),u=Mul(basis.axis[(i+1)%3],half),v=Mul(basis.axis[(i+2)%3],half);
        const auto p=Add(center,Mul(n,half));
        FacetQuad(l,f,camera,h,Sub(Sub(p,u),v),Add(Sub(p,v),u),Add(Add(p,u),v),Add(Sub(p,u),v),n,n,n,n);
    }
}
inline void SolidAxis(GizmoLayout& l,const GizmoFrame& f,const Basis& camera,GizmoHandle h,
                      Point3 pivot,const Basis& basis,unsigned axis,double length,bool arrow){
    const auto dir=basis.axis[axis],u=basis.axis[(axis+1)%3],v=basis.axis[(axis+2)%3];
    constexpr unsigned segments=20;const double stemRadius=length*.032,tipRadius=length*.088;
    const auto start=Add(pivot,Mul(dir,length*.10)),end=Add(pivot,Mul(dir,length*(arrow?.76:.87)));
    const auto tip=Add(pivot,Mul(dir,length));
    auto radial=[&](unsigned j){const double a=double(j%segments)*2*std::numbers::pi/segments;
        return Add(Mul(u,std::cos(a)),Mul(v,std::sin(a)));};
    for(unsigned j=0;j<segments;++j){
        const auto a=radial(j),b=radial(j+1);
        FacetQuad(l,f,camera,h,Add(start,Mul(a,stemRadius)),Add(start,Mul(b,stemRadius)),
            Add(end,Mul(b,stemRadius)),Add(end,Mul(a,stemRadius)),a,b,b,a);
        const auto back=Mul(dir,-1);
        AddFacet(l,f,camera,h,{start,Add(start,Mul(b,stemRadius)),Add(start,Mul(a,stemRadius))},{back,back,back});
        if(arrow){
            const auto na=*Unit(Add(a,Mul(dir,tipRadius/(length*.24)))),nb=*Unit(Add(b,Mul(dir,tipRadius/(length*.24))));
            const auto mid=Unit(Add(na,nb)).value_or(dir);
            AddFacet(l,f,camera,h,{Add(end,Mul(a,tipRadius)),Add(end,Mul(b,tipRadius)),tip},{na,nb,mid});
            AddFacet(l,f,camera,h,{end,Add(end,Mul(b,tipRadius)),Add(end,Mul(a,tipRadius))},{back,back,back});
        }
    }
    if(!arrow)SolidCube(l,f,camera,h,Add(pivot,Mul(dir,length*.94)),basis,length*.075);
}
inline void SolidSphere(GizmoLayout& l,const GizmoFrame& f,const Basis& camera,GizmoHandle h,Point3 center,double radius){
    constexpr unsigned rings=8,sides=16;
    auto normal=[&](unsigned i,unsigned j){
        const double a=double(i)*std::numbers::pi/rings,b=double(j%sides)*2*std::numbers::pi/sides;
        return Point3{std::sin(a)*std::cos(b),std::cos(a),std::sin(a)*std::sin(b)};
    };
    for(unsigned i=0;i<rings;++i)for(unsigned j=0;j<sides;++j){
        const auto a=normal(i,j),b=normal(i,j+1),c=normal(i+1,j+1),d=normal(i+1,j);
        FacetQuad(l,f,camera,h,Add(center,Mul(a,radius)),Add(center,Mul(b,radius)),
            Add(center,Mul(c,radius)),Add(center,Mul(d,radius)),a,b,c,d);
    }
}
inline void SolidRing(GizmoLayout& l,const GizmoFrame& f,const Basis& camera,GizmoHandle h,
                      Point3 pivot,Point3 axis,Point3 u,Point3 v,double major,double minor){
    constexpr unsigned segments=64,sides=8;
    auto sample=[&](unsigned i,unsigned j){
        const double a=double(i%segments)*2*std::numbers::pi/segments,b=double(j%sides)*2*std::numbers::pi/sides;
        const auto r=Add(Mul(u,std::cos(a)),Mul(v,std::sin(a)));
        const auto n=Add(Mul(r,std::cos(b)),Mul(axis,std::sin(b)));
        return std::pair{Add(Add(pivot,Mul(r,major)),Mul(n,minor)),n};
    };
    for(unsigned i=0;i<segments;++i)for(unsigned j=0;j<sides;++j){
        const auto [a,na]=sample(i,j);const auto [b,nb]=sample(i+1,j);
        const auto [c,nc]=sample(i+1,j+1);const auto [d,nd]=sample(i,j+1);
        FacetQuad(l,f,camera,h,a,b,c,d,na,nb,nc,nd);
    }
}
} // namespace gizmo_detail
inline GizmoSurfaceSample HitGizmoSurface(const GizmoLayout& l,Pixel p)noexcept{
    GizmoSurfaceSample best;
    for(const auto& f:l.facets){const auto s=SampleFacet(f,p);if(SurfaceCloser(s,best))best=s;}
    return best;
}
// Shared bounded 2x2 multisample raster. The native layered overlay consumes
// exactly these depth-tested samples; portable tests exercise the same path.
inline bool RasterGizmoSurface(const GizmoLayout& l,int x,int y,unsigned width,unsigned height,
                               std::vector<GizmoSurfaceSample>& samples){
    if(!width||!height||width>512||height>512||l.facets.size()>8192)return false;
    samples.assign(std::size_t(width)*height*4,{});
    for(const auto& f:l.facets){
        const auto a=f.projected[0].pixel,b=f.projected[1].pixel,c=f.projected[2].pixel;
        if(!detail::Finite(a)||!detail::Finite(b)||!detail::Finite(c))return false;
        // Clamp before integer conversion, even for near-plane projections.
        const int left=int((std::clamp)(std::floor((std::min)({a.x,b.x,c.x}))-x,0.,double(width)));
        const int right=int((std::clamp)(std::ceil((std::max)({a.x,b.x,c.x}))-x,0.,double(width)));
        const int top=int((std::clamp)(std::floor((std::min)({a.y,b.y,c.y}))-y,0.,double(height)));
        const int bottom=int((std::clamp)(std::ceil((std::max)({a.y,b.y,c.y}))-y,0.,double(height)));
        for(int py=top;py<bottom;++py)for(int px=left;px<right;++px)
            for(unsigned k=0;k<4;++k){
                const Pixel p{double(x+px)+.25+.5*(k&1),double(y+py)+.25+.5*(k>>1)};
                const auto hit=SampleFacet(f,p);
                auto& prior=samples[(std::size_t(py)*width+px)*4+k];
                if(SurfaceCloser(hit,prior))prior=hit;
            }
    }
    return true;
}
inline std::optional<GizmoLayout> BuildGizmoLayout(GizmoMode mode,GizmoSpace space,const math::Mat4& world,
        const GizmoFrame& frame,double radius=80,const math::Mat4* parent=nullptr,std::optional<Point3> pivotOverride={}) {
    using namespace detail;using namespace gizmo_detail;
    if(mode==GizmoMode::Select||!Finite(radius)||radius<16||radius>256)return {};
    const auto basis=GizmoBasis(space,world,parent),camera=CameraBasis(frame.view);
    const auto pivot=pivotOverride.value_or(GizmoPivot(world));
    const auto center=ProjectWorld(frame.view,frame.projection,frame.viewport,pivot);
    if(!basis||!camera||!center||!Contains(frame.viewport,center->pixel))return {};
    // Scale world geometry to a stable screen size at the pivot's clip depth.
    const auto ray=BuildViewportRay(frame.view,frame.projection,frame.viewport,center->pixel);
    const auto worldLength=GizmoWorldLength(frame,pivot,center->pixel,*camera,radius);
    if(!ray||!worldLength)return {};
    const double len=*worldLength,unit=radius/80;
    GizmoLayout layout{center->pixel,radius,{}, {},{}};
    auto project=[&](Point3 p)->std::optional<Pixel>{auto q=ProjectWorld(frame.view,frame.projection,frame.viewport,p);return q?std::optional{q->pixel}:std::nullopt;};
    auto add=[&](GizmoHandle h,std::initializer_list<Point3> points,bool closed,bool filled){
        GizmoShape shape{h,{},closed,filled};
        for(auto p:points){auto q=project(p);if(!q)return;shape.points.push_back(*q);}
        layout.shapes.push_back(std::move(shape));
    };
    if(mode==GizmoMode::Translate||mode==GizmoMode::Scale){
        for(auto h:{GizmoHandle::XY,GizmoHandle::XZ,GizmoHandle::YZ}){
            const auto ix=Axes(h);
            auto at=[&](double a,double b){return Add(pivot,Add(Mul(basis->axis[ix[0]],a*len),Mul(basis->axis[ix[1]],b*len)));};
            const auto a=project(at(.18,.18)),b=project(at(.43,.18)),c=project(at(.43,.43)),d=project(at(.18,.43));
            if(!a||!b||!c||!d)continue;
            double area=0;std::array<Pixel,4> q{*a,*b,*c,*d};
            for(unsigned i=0;i<4;++i)area+=q[i].x*q[(i+1)%4].y-q[(i+1)%4].x*q[i].y;
            if(std::abs(area)>40*unit*unit)add(h,{at(.18,.18),at(.43,.18),at(.43,.43),at(.18,.43)},true,true);
        }
        for(unsigned i=0;i<3;++i){
            const auto h=static_cast<GizmoHandle>(i);
            const auto endpoint=Add(pivot,Mul(basis->axis[i],len));
            auto q=project(endpoint);if(!q||std::hypot(q->x-center->pixel.x,q->y-center->pixel.y)<radius*.2)continue;
            // Centerline remains a forgiving hit proxy, never the artwork.
            const auto old=layout.shapes.size();
            add(h,{Add(pivot,Mul(basis->axis[i],len*.10)),endpoint},false,false);
            if(layout.shapes.size()!=old)layout.shapes.back().paint=false;
            const double dx=q->x-center->pixel.x,dy=q->y-center->pixel.y,n=std::hypot(dx,dy);
            const double ux=dx/n,uy=dy/n;
            SolidAxis(layout,frame,*camera,h,pivot,*basis,i,len,mode==GizmoMode::Translate);
            layout.labels.push_back({h,{q->x+ux*14*unit,q->y+uy*14*unit}});
        }
        if(mode==GizmoMode::Translate)SolidSphere(layout,frame,*camera,GizmoHandle::Free,pivot,len*.075);
        else SolidCube(layout,frame,*camera,GizmoHandle::Free,pivot,*basis,len*.075);
        // Keep a small center hit proxy even in extreme clip/foreshortening.
        const auto c=center->pixel;const double a=5*unit;
        layout.shapes.push_back({GizmoHandle::Free,{{c.x-a,c.y-a},{c.x+a,c.y-a},{c.x+a,c.y+a},{c.x-a,c.y+a}},true,true,false});
    }else if(mode==GizmoMode::Rotate){
        for(unsigned i=0;i<4;++i){
            const auto h=i<3?static_cast<GizmoHandle>(i):GizmoHandle::ViewRing;
            const auto axis=i<3?basis->axis[i]:camera->axis[2];
            if(std::abs(Dot(axis,ray->direction))<.035)continue; // edge-on plane unreliable
            const auto a=i<3?basis->axis[(i+1)%3]:camera->axis[0];
            const auto b=i<3?basis->axis[(i+2)%3]:camera->axis[1];
            GizmoShape shape{h,{},true,false};
            for(unsigned j=0;j<96;++j){
                const double angle=double(j)*2*std::numbers::pi/96.;
                const auto p=Add(pivot,Mul(Add(Mul(a,std::cos(angle)),Mul(b,std::sin(angle))),len*(i==3?1.18:1.)));
                auto q=project(p);if(!q){shape.points.clear();break;}shape.points.push_back(*q);
            }
            if(shape.points.size()==96){
                shape.paint=false;layout.shapes.push_back(std::move(shape));
                SolidRing(layout,frame,*camera,h,pivot,axis,a,b,len*(i==3?1.18:1.),len*(i==3?.013:.022));
            }
        }
    }else return {};
    return layout;
}
inline std::optional<GizmoHandle> HitGizmoLayout(const GizmoLayout& layout,GizmoMode mode,Pixel cursor,double tolerance=7) noexcept {
    using namespace detail;
    if(!Finite(cursor)||!Finite(tolerance)||tolerance<=0)return {};
    auto inside=[&](const GizmoShape& s){
        bool hit=false;
        for(std::size_t i=0,j=s.points.size()-1;i<s.points.size();j=i++){
            const auto a=s.points[i],b=s.points[j];
            if((a.y>cursor.y)!=(b.y>cursor.y)&&cursor.x<(b.x-a.x)*(cursor.y-a.y)/(b.y-a.y)+a.x)hit=!hit;
        }
        return hit;
    };
    // Hit the same depth-tested volumetric surface that is painted.
    // The center and planar controls still have a forgiving proxy.
    const auto surface=HitGizmoSurface(layout,cursor);
    if(SurfaceCovered(surface))return surface.handle;
    for(auto it=layout.shapes.rbegin();it!=layout.shapes.rend();++it)
        if(it->filled&&it->points.size()>=3&&inside(*it))return it->handle;
    double best=tolerance*layout.radius/80;std::optional<GizmoHandle> result;
    for(const auto& s:layout.shapes){
        if(s.points.size()<2)continue;
        const auto count=s.closed?s.points.size():s.points.size()-1;
        for(std::size_t i=0;i<count;++i){
            auto a=s.points[i],b=s.points[(i+1)%s.points.size()];
            double x=b.x-a.x,y=b.y-a.y,n=x*x+y*y;if(n<=0)continue;
            const auto u=(std::clamp)(((cursor.x-a.x)*x+(cursor.y-a.y)*y)/n,0.,1.);
            const double d=std::hypot(cursor.x-a.x-u*x,cursor.y-a.y-u*y);
            if(d<best){best=d;result=s.handle;}
        }
    }
    if(!result&&mode==GizmoMode::Rotate&&std::hypot(cursor.x-layout.center.x,cursor.y-layout.center.y)<layout.radius*.86)
        return GizmoHandle::Arcball;
    return result;
}

// A group drag uses the primary entity's frozen coordinate frame. Other
// entities receive exactly the same world delta around that primary pivot.
// Scene remains the sole owner of all real transforms.
class LiveGizmoTransaction {
    using Snapshot=black::app::EntityEditSnapshot;
public:
    bool Active()const noexcept{return active_;}
    std::optional<GizmoHandle> ActiveHandle()const noexcept{return active_?std::optional{drag_.handle}:std::nullopt;}
    bool RotationActive()const noexcept{return active_&&drag_.mode==GizmoMode::Rotate;}
    bool RelativeActive()const noexcept{return RotationActive()&&relative_.has_value();}
    bool EnableRelativeRotation()noexcept{
        if(!RotationActive())return false;
        if(!relative_)relative_=BeginRelativeRotation(drag_);
        return relative_.has_value();
    }
    black::app::EditorResult PreviewRelative(Scene& scene,Pixel delta){
        using black::app::EditorResult;
        if(!Matches(scene)){RestoreOwned(scene);return EditorResult::Stale;}
        if(!RelativeActive())return EditorResult::Invalid;
        auto nextState=*relative_;
        auto next=PreviewRelativeRotation(drag_,nextState,delta);
        if(!next||!Candidates(*next))return EditorResult::Invalid;
        const auto result=black::app::ApplyTransformBatch(scene,identity_,expected_,scratch_);
        if(result==EditorResult::Applied)expected_.swap(scratch_);
        else if(result==EditorResult::Stale)RestoreOwned(scene);
        if(result==EditorResult::Applied||result==EditorResult::Unchanged)relative_=nextState;
        return result;
    }
    bool Begin(Scene& scene,EntityHandle entity,GizmoDrag drag) {
        return Begin(scene,std::span{&entity,1},entity,drag);
    }
    bool Begin(Scene& scene,std::span<const EntityHandle> entities,EntityHandle primary,GizmoDrag drag) {
        if(active_||entities.empty()||entities.size()>black::app::kEditorGroupLimit)return false;
        try {
            std::vector<Snapshot> before;before.reserve(entities.size());
            std::optional<std::size_t> primaryIndex;
            for(auto handle:entities){
                if(std::any_of(before.begin(),before.end(),[&](const auto& s){return s.handle==handle;}))return false;
                auto state=black::app::ReadEntity(scene,handle);
                if(!state||!gizmo_detail::ValidTransform(state->world))return false;
                if(handle==primary)primaryIndex=before.size();
                before.push_back(std::move(*state));
            }
            if(!primaryIndex||before[*primaryIndex].world.values!=drag.original.values)return false;
            auto expected=before,scratch=before;
            auto inverse=detail::Inverse(detail::MultiplyDouble(drag.original,math::Identity()));
            if(!inverse)return false;
            primary_=*primaryIndex;identity_=scene.IdentityV1();inverse_=*inverse;
            before_=std::move(before);expected_=std::move(expected);scratch_=std::move(scratch);
            drag_=drag;relative_.reset();lastRingAngle_=ringAngle_=0;active_=true;return true;
        }catch(const std::bad_alloc&){return false;}
    }
    black::app::EditorResult Preview(Scene& scene,Pixel cursor) {
        using black::app::EditorResult;
        if(!Matches(scene)){RestoreOwned(scene);return EditorResult::Stale;}
        std::optional<double> raw,continuous;
        if(drag_.mode==GizmoMode::Rotate&&drag_.handle!=GizmoHandle::Arcball){
            raw=RingAngle(drag_,cursor);if(!raw)return EditorResult::Invalid;
            continuous=ringAngle_+std::remainder(*raw-lastRingAngle_,2*std::numbers::pi);
        }
        auto next=PreviewGizmo(drag_,cursor,continuous);if(!next)return EditorResult::Invalid;
        if(!Candidates(*next))return EditorResult::Invalid;
        const auto result=black::app::ApplyTransformBatch(scene,identity_,expected_,scratch_);
        if(result==EditorResult::Applied)expected_.swap(scratch_);
        else if(result==EditorResult::Stale)RestoreOwned(scene);
        if(raw&&continuous&&(result==EditorResult::Applied||result==EditorResult::Unchanged)){lastRingAngle_=*raw;ringAngle_=*continuous;}
        return result;
    }
    black::app::EditorResult Cancel(Scene& scene) {
        using black::app::EditorResult;
        if(!Matches(scene)){RestoreOwned(scene);return EditorResult::Stale;}
        const auto result=black::app::ApplyTransformBatch(scene,identity_,expected_,before_);
        if(result==EditorResult::Applied||result==EditorResult::Unchanged)active_=false;
        else if(result==EditorResult::Stale)RestoreOwned(scene);
        return result;
    }
    black::app::EditorResult Commit(Scene& scene,black::app::EntityEditHistoryV1& history) {
        using black::app::EditorResult;
        if(!Matches(scene)){RestoreOwned(scene);return EditorResult::Stale;}
        bool changed=false;for(std::size_t i=0;i<before_.size();++i)changed|=before_[i].world.values!=expected_[i].world.values;
        if(!changed){active_=false;return EditorResult::Unchanged;}
        if(history.CommitGroup(identity_,before_,expected_)){active_=false;return EditorResult::Applied;}
        return Cancel(scene)==EditorResult::Applied?EditorResult::Budget:EditorResult::Invalid;
    }
private:
    bool Matches(const Scene& scene)const {
        if(!active_||scene.IdentityV1()!=identity_)return false;
        return std::all_of(expected_.begin(),expected_.end(),[&](const auto& state){return black::app::SnapshotMatches(scene,state);});
    }
    void RestoreOwned(Scene& scene) {
        if(active_&&scene.IdentityV1()==identity_){
            for(std::size_t i=0;i<before_.size();++i){
                // If a member was externally changed, leave it alone. Roll
                // back only matrices that still exactly match our preview.
                if(before_[i].world.values!=expected_[i].world.values&&black::app::SnapshotMatches(scene,expected_[i]))
                    black::app::ApplyTransformBatch(scene,identity_,std::span{&expected_[i],1},std::span{&before_[i],1});
            }
        }
        active_=false;
    }
    bool Candidates(const math::Mat4& primary) {
        if(!gizmo_detail::ValidTransform(primary))return false;
        if(primary.values==before_[primary_].world.values){scratch_=before_;return true;}
        detail::MatrixD delta{};
        for(int i=0;i<4;++i)for(int j=0;j<4;++j)
            for(int k=0;k<4;++k)delta[i][j]+=inverse_[i][k]*primary.at(k,j);
        for(std::size_t n=0;n<before_.size();++n){
            scratch_[n]=before_[n];
            if(n==primary_){scratch_[n].world=primary;continue;}
            math::Mat4 result{};
            for(int i=0;i<4;++i)for(int j=0;j<3;++j){
                double value=0;for(int k=0;k<4;++k)value+=double(before_[n].world.at(i,k))*delta[k][j];
                if(!detail::Finite(value)||std::abs(value)>(std::numeric_limits<float>::max)())return false;
                result.at(i,j)=float(value);
            }
            result.at(3,3)=1;
            if(!gizmo_detail::ValidTransform(result))return false;
            scratch_[n].world=result;
        }
        return true;
    }
    bool active_=false;std::uint64_t identity_=0;std::size_t primary_=0;
    detail::MatrixD inverse_{};
    std::vector<Snapshot> before_,expected_,scratch_;GizmoDrag drag_{};
    std::optional<RelativeRotation> relative_;
    double lastRingAngle_=0,ringAngle_=0;
};
} // namespace black::editor::viewport
