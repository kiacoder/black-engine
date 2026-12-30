#pragma once
#include "scene_editor_gizmo.h"
#include <cstdint>

namespace black::editor::viewport {
namespace selection_outline {
using Clip=std::array<double,4>;
struct Source {
    std::shared_ptr<const MeshData> mesh;
    math::Mat4 world{};
    std::optional<detail::Bounds> bounds;
};
struct Budget {
    std::uint64_t vertices=200000,triangles=150000,rasterSamples=10000000;
    unsigned maxDimension=1200;
};
// The selected source triangles are still CPU projected, but visibility
// can be tested against the actual opaque depth of the matching GPU frame.
struct DepthImage {
    std::span<const float> pixels{};
    unsigned width=0,height=0,rowFloats=0;
    bool Valid(const Viewport& vp)const noexcept{
        return width&&height&&width<=5000&&height<=4000&&rowFloats>=width&&
            vp.width==width&&vp.height==height&&vp.x==0&&vp.y==0&&
            std::uint64_t(rowFloats)*height<=pixels.size();
    }
};
enum class Kind { None, Silhouette, Bounds, Grid };
enum class Reason { None, Empty, Invalid, Budget, Deformed };
struct Mask {
    unsigned width=0,height=0;
    Kind kind=Kind::None;Reason reason=Reason::None;
    std::vector<std::uint8_t> coverage,edge;
    unsigned left=0,top=0,right=0,bottom=0; // inclusive edge extent
    std::uint64_t triangles=0,pixelTests=0,filledPixels=0,edgePixels=0,occludedSamples=0;
    bool depthTested=false;
};
inline bool FiniteClip(const Clip& p) noexcept {
    for(double v:p)if(!std::isfinite(v)||std::abs(v)>1e15)return false;
    return true;
}
inline double Plane(const Clip& p,unsigned plane) noexcept {
    switch(plane){
    case 0:return p[3]+p[0];case 1:return p[3]-p[0];
    case 2:return p[3]+p[1];case 3:return p[3]-p[1];
    case 4:return p[2];case 5:return p[3]-p[2];
    default:return p[3]-1e-10;
    }
}
inline Clip Lerp(const Clip& a,const Clip& b,double t) noexcept {
    Clip c{};for(unsigned i=0;i<4;++i)c[i]=a[i]+(b[i]-a[i])*t;return c;
}
inline bool ClipLine(Clip& a,Clip& b) noexcept {
    if(!FiniteClip(a)||!FiniteClip(b))return false;
    double lo=0,hi=1;
    for(unsigned plane=0;plane<7;++plane){
        const double x=Plane(a,plane),y=Plane(b,plane);
        if(x<0&&y<0)return false;
        if((x<0)!=(y<0)){
            const double t=x/(x-y);
            if(x<0)lo=(std::max)(lo,t);else hi=(std::min)(hi,t);
        }
        if(lo>hi)return false;
    }
    const auto start=a,end=b;a=Lerp(start,end,lo);b=Lerp(start,end,hi);
    return a[3]>0&&b[3]>0;
}
inline Pixel Screen(const Clip& p,const Mask& mask) noexcept {
    return {(std::clamp)((p[0]/p[3]+1)*mask.width*.5,0.,double(mask.width)),
            (std::clamp)((1-p[1]/p[3])*mask.height*.5,0.,double(mask.height))};
}
inline double Edge(Pixel a,Pixel b,Pixel p) noexcept {
    return (b.x-a.x)*(p.y-a.y)-(b.y-a.y)*(p.x-a.x);
}
inline bool RasterTriangle(Mask& out,Pixel a,Pixel b,Pixel c,const Budget& budget,
                           const DepthImage* depth=nullptr,double za=0,double zb=0,double zc=0,
                           std::span<std::uint8_t> geometry={}) noexcept {
    const double area=Edge(a,b,c);
    if(std::abs(area)<1e-8)return true;
    const int left=(std::max)(0,int(std::floor((std::min)({a.x,b.x,c.x}))));
    const int right=(std::min)(int(out.width)-1,int(std::ceil((std::max)({a.x,b.x,c.x}))));
    const int top=(std::max)(0,int(std::floor((std::min)({a.y,b.y,c.y}))));
    const int bottom=(std::min)(int(out.height)-1,int(std::ceil((std::max)({a.y,b.y,c.y}))));
    if(left>right||top>bottom)return true;
    const auto work=std::uint64_t(right-left+1)*std::uint64_t(bottom-top+1);
    if(out.pixelTests>budget.rasterSamples||work>budget.rasterSamples-out.pixelTests)return false;
    out.pixelTests+=work;
    const double sign=area>0?1:-1;
    for(int y=top;y<=bottom;++y)for(int x=left;x<=right;++x){
        Pixel p{double(x)+.5,double(y)+.5};
        unsigned sx=0,sy=0;
        if(depth){
            sx=(std::min)(depth->width-1,unsigned(p.x*depth->width/out.width));
            sy=(std::min)(depth->height-1,unsigned(p.y*depth->height/out.height));
            // Evaluate the source triangle at the same physical pixel center
            // as the depth attachment (not a different downsampled center).
            p={(double(sx)+.5)*out.width/depth->width,
               (double(sy)+.5)*out.height/depth->height};
        }
        const double e0=Edge(b,c,p),e1=Edge(c,a,p),e2=Edge(a,b,p);
        if(sign*e0<-1e-8||sign*e1<-1e-8||sign*e2<-1e-8)continue;
        // Preserve the projected union before testing depth. Depth can hide
        // a source sample, but it does not change the mesh silhouette.
        const auto index=std::size_t(y)*out.width+x;
        if(!geometry.empty())geometry[index]=1;
        if(depth){
            const auto actual=depth->pixels[std::size_t(sy)*depth->rowFloats+sx];
            const double projected=(e0*za+e1*zb+e2*zc)/area;
            // Small tolerance for float GPU matrices/raster interpolation.
            // Unknown samples are deliberately not asserted to be occluded.
            if(std::isfinite(actual)&&actual>=0&&actual<=1&&projected>double(actual)+2e-6){
                ++out.occludedSamples;continue;
            }
        }
        out.coverage[index]=1;
    }
    return true;
}
// Clip the actual triangle in canonical homogeneous clip space, including
// near/far and viewport edges. This prevents screen-spanning artifacts when
// a selected mesh crosses the eye or near plane.
inline bool RasterClipped(Mask& out,const Clip& a,const Clip& b,const Clip& c,const Budget& budget,
                          const DepthImage* depth=nullptr,std::span<std::uint8_t> geometry={}) noexcept {
    std::array<Clip,12> buffer{},scratch{};
    buffer[0]=a;buffer[1]=b;buffer[2]=c;unsigned count=3;
    for(unsigned plane=0;plane<7&&count;++plane){
        unsigned n=0;
        for(unsigned i=0;i<count;++i){
            const auto& from=buffer[(i+count-1)%count];const auto& to=buffer[i];
            const double f=Plane(from,plane),t=Plane(to,plane);
            if((f<0)!=(t<0)){
                if(n>=scratch.size())return false;
                scratch[n++]=Lerp(from,to,f/(f-t));
            }
            if(t>=0){if(n>=scratch.size())return false;scratch[n++]=to;}
        }
        buffer=scratch;count=n;
    }
    if(count<3)return true;
    for(unsigned i=1;i+1<count;++i){
        if(buffer[0][3]<=0||buffer[i][3]<=0||buffer[i+1][3]<=0)continue;
        if(!RasterTriangle(out,Screen(buffer[0],out),Screen(buffer[i],out),Screen(buffer[i+1],out),budget,
            depth,buffer[0][2]/buffer[0][3],buffer[i][2]/buffer[i][3],buffer[i+1][2]/buffer[i+1][3],geometry))return false;
    }
    return true;
}
inline bool ValidBounds(const detail::Bounds& b) noexcept {
    using detail::Finite;
    return Finite(b.lo)&&Finite(b.hi)&&b.lo.x<=b.hi.x&&b.lo.y<=b.hi.y&&b.lo.z<=b.hi.z;
}
inline void DrawBounds(Mask& out,std::span<const Source> sources,const detail::MatrixD& vp) noexcept {
    for(const auto& source:sources){
        if(!source.bounds||!ValidBounds(*source.bounds)||!detail::ValidAffine(source.world))continue;
        const auto& b=*source.bounds;
        std::array<Clip,8> corners{};
        for(unsigned i=0;i<8;++i)corners[i]=detail::Homogeneous(detail::Transform(
            {i&1?b.hi.x:b.lo.x,i&2?b.hi.y:b.lo.y,i&4?b.hi.z:b.lo.z},source.world),vp);
        for(unsigned i=0;i<8;++i)for(unsigned bit:{1u,2u,4u})if(!(i&bit)){
            auto a=corners[i],c=corners[i|bit];if(!ClipLine(a,c))continue;
            const auto x=Screen(a,out),y=Screen(c,out);
            const int count=(std::max)(1,int(std::ceil(std::hypot(y.x-x.x,y.y-x.y))));
            for(int j=0;j<=count;++j){
                if((j/5)%2)continue; // dashed fallbacks visibly differ from a mesh contour
                const double t=double(j)/count;
                const int px=int(std::floor(x.x+(y.x-x.x)*t)),py=int(std::floor(x.y+(y.y-x.y)*t));
                if(px>=0&&py>=0&&px<int(out.width)&&py<int(out.height))out.edge[std::size_t(py)*out.width+px]=1;
            }
        }
    }
}
inline void FindExtent(Mask& out) noexcept {
    out.left=out.width;out.top=out.height;out.right=out.bottom=0;out.edgePixels=0;
    for(unsigned y=0;y<out.height;++y)for(unsigned x=0;x<out.width;++x)if(out.edge[std::size_t(y)*out.width+x]){
        out.left=(std::min)(out.left,x);out.top=(std::min)(out.top,y);
        out.right=(std::max)(out.right,x);out.bottom=(std::max)(out.bottom,y);++out.edgePixels;
    }
    if(!out.edgePixels){out.kind=Kind::None;if(out.reason==Reason::None)out.reason=Reason::Empty;}
}
inline Mask Build(std::span<const Source> sources,const GizmoFrame& frame,const Budget& budget={},
                  const DepthImage& depth={}) {
    Mask out;
    if(sources.empty()||sources.size()>128||!detail::ValidViewport(frame.viewport)||budget.maxDimension<16||budget.maxDimension>1600){
        out.reason=Reason::Invalid;return out;
    }
    const double scale=(std::min)({1.,double(budget.maxDimension)/frame.viewport.width,double(budget.maxDimension)/frame.viewport.height});
    out.width=(std::max)(1u,unsigned(std::ceil(frame.viewport.width*scale)));
    out.height=(std::max)(1u,unsigned(std::ceil(frame.viewport.height*scale)));
    if(out.width>budget.maxDimension||out.height>budget.maxDimension){out.reason=Reason::Invalid;return out;}
    const auto n=std::size_t(out.width)*out.height;
    out.coverage.assign(n,0);out.edge.assign(n,0);
    const auto* testedDepth=depth.Valid(frame.viewport)?&depth:nullptr;
    out.depthTested=testedDepth!=nullptr;
    // At most maxDimension^2 extra bytes, allocated only in depth-tested
    // mode. Keep X-ray, thumbnails and invalid-depth fallback unchanged.
    std::vector<std::uint8_t> geometry;
    if(testedDepth)geometry.assign(n,0);
    const auto vp=detail::MultiplyDouble(frame.view,frame.projection);
    for(const auto& row:vp)for(double v:row)if(!std::isfinite(v)){out.reason=Reason::Invalid;return out;}
    std::uint64_t vertices=0;
    out.kind=Kind::Silhouette;
    for(const auto& source:sources){
        const auto& mesh=source.mesh;
        if(!mesh||!detail::ValidAffine(source.world)||mesh->indices.size()%3){out.reason=Reason::Invalid;break;}
        if(!mesh->jointIndices.empty()||!mesh->jointWeights.empty()||!mesh->jointIndices1.empty()||!mesh->jointWeights1.empty()){out.reason=Reason::Deformed;break;}
        if(vertices>budget.vertices||mesh->vertices.size()>budget.vertices-vertices||
           out.triangles>budget.triangles||mesh->indices.size()/3>budget.triangles-out.triangles){out.reason=Reason::Budget;break;}
        vertices+=mesh->vertices.size();
        std::vector<Clip> projected;projected.reserve(mesh->vertices.size());
        for(const auto& vertex:mesh->vertices){
            const auto clip=detail::Homogeneous(detail::Transform(detail::Vertex(vertex),source.world),vp);
            if(!FiniteClip(clip)){out.reason=Reason::Invalid;break;}
            projected.push_back(clip);
        }
        if(out.reason!=Reason::None)break;
        for(std::size_t i=0;i<mesh->indices.size();i+=3){
            const auto a=mesh->indices[i],b=mesh->indices[i+1],c=mesh->indices[i+2];
            if(a>=projected.size()||b>=projected.size()||c>=projected.size()){out.reason=Reason::Invalid;break;}
            ++out.triangles;
            if(!RasterClipped(out,projected[a],projected[b],projected[c],budget,testedDepth,geometry)){out.reason=Reason::Budget;break;}
        }
        if(out.reason!=Reason::None)break;
    }
    if(out.reason!=Reason::None){
        // No partial contour may masquerade as a complete silhouette.
        std::fill(out.coverage.begin(),out.coverage.end(),std::uint8_t{0});
        out.depthTested=false;out.kind=Kind::Bounds;DrawBounds(out,sources,vp);
    }else{
        // A visible seed can ink only the outer projected geometry boundary.
        // Depth-rejected interior pixels (LOD/raster mismatch, self-depth or
        // foreground occlusion) may remove visible seeds, never add contours
        // inside the selected shape. This deliberately does not trace the
        // silhouette of an occluding object across the selected surface.
        // Real source holes and separate selected components are preserved.
        const auto& silhouette=geometry.empty()?out.coverage:geometry;
        for(unsigned y=0;y<out.height;++y)for(unsigned x=0;x<out.width;++x){
            const auto i=std::size_t(y)*out.width+x;
            if(!out.coverage[i])continue;
            ++out.filledPixels;
            for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx){
                const int px=int(x)+dx,py=int(y)+dy;
                if(px>=0&&py>=0&&px<int(out.width)&&py<int(out.height)){
                    const auto neighbor=std::size_t(py)*out.width+px;
                    if(!silhouette[neighbor])out.edge[neighbor]=1;
                }
            }
        }
    }
    FindExtent(out);return out;
}
// Optional world XZ construction plane. The anchor chooses the level, but
// the line coordinates remain aligned to world origin and translation snap.
inline double GridStep(const GizmoFrame& frame,Point3 anchor,double snap)noexcept{
    if(std::isfinite(snap)&&snap>0)return (std::clamp)(snap,.01,1000.);
    const auto view=detail::Homogeneous(anchor,detail::MultiplyDouble(frame.view,math::Identity()));
    const double depth=(std::max)(.15,std::abs(view[2]));
    if(!std::isfinite(depth))return 1;
    return (std::clamp)(std::pow(10.,std::floor(std::log10(depth/15))),.01,1000.);
}
inline Mask BuildGrid(const GizmoFrame& frame,Point3 anchor,double snap=0){
    Mask out;out.kind=Kind::Grid;
    if(!detail::ValidViewport(frame.viewport)||!detail::Finite(anchor)||std::abs(anchor.x)>1e6||
       std::abs(anchor.y)>1e6||std::abs(anchor.z)>1e6){out.kind=Kind::None;out.reason=Reason::Invalid;return out;}
    const double scale=(std::min)({1.,1200./frame.viewport.width,1200./frame.viewport.height});
    out.width=(std::max)(1u,(std::min)(1200u,unsigned(std::ceil(frame.viewport.width*scale))));
    out.height=(std::max)(1u,(std::min)(1200u,unsigned(std::ceil(frame.viewport.height*scale))));
    out.edge.assign(std::size_t(out.width)*out.height,0);
    const double step=GridStep(frame,anchor,snap);
    const auto cx=std::llround(anchor.x/step),cz=std::llround(anchor.z/step);
    const auto vp=detail::MultiplyDouble(frame.view,frame.projection);
    auto line=[&](Point3 a,Point3 b,std::uint8_t ink){
        auto x=detail::Homogeneous(a,vp),y=detail::Homogeneous(b,vp);
        if(!ClipLine(x,y))return;
        const auto p=Screen(x,out),q=Screen(y,out);
        const int steps=(std::max)(1,int(std::ceil(std::hypot(q.x-p.x,q.y-p.y))));
        for(int i=0;i<=steps;++i){
            const double t=double(i)/steps;
            const int ix=int(std::floor(p.x+(q.x-p.x)*t)),iy=int(std::floor(p.y+(q.y-p.y)*t));
            if(ix>=0&&iy>=0&&ix<int(out.width)&&iy<int(out.height)){
                auto& pixel=out.edge[std::size_t(iy)*out.width+ix];pixel=(std::max)(pixel,ink);
            }
        }
    };
    constexpr int half=12;
    for(int i=-half;i<=half;++i){
        const auto ix=cx+i,iz=cz+i;
        const double x=double(ix)*step,z=double(iz)*step;
        line({x,anchor.y,double(cz-half)*step},{x,anchor.y,double(cz+half)*step},
            ix==0?4:ix%5==0?2:1);
        line({double(cx-half)*step,anchor.y,z},{double(cx+half)*step,anchor.y,z},
            iz==0?3:iz%5==0?2:1);
    }
    FindExtent(out);return out;
}
} // namespace selection_outline

// A small non-interactive world orientation guide uses the actual view matrix,
// never the selected mesh's local transform. Visible on every editor view.
inline std::optional<GizmoLayout> BuildOrientationGuide(const GizmoFrame& frame,double radius=38) {
    if(!detail::ValidViewport(frame.viewport)||!detail::ValidAffine(frame.view)||!std::isfinite(radius)||radius<16||
       frame.viewport.width<radius*3||frame.viewport.height<radius*3)return {};
    const Pixel center{frame.viewport.x+radius*1.35,frame.viewport.y+frame.viewport.height-radius*1.35};
    GizmoLayout layout{center,radius,{},{},{}};
    for(unsigned axis=0;axis<3;++axis){
        const double x=frame.view.at(axis,0),y=-frame.view.at(axis,1);
        const double length=std::hypot(x,y);
        if(!std::isfinite(length)||length<.14)continue;
        const double ux=x/length,uy=y/length;
        const Pixel end{center.x+x*radius*.8,center.y+y*radius*.8};
        const auto h=static_cast<GizmoHandle>(axis);
        layout.shapes.push_back({h,{center,end},false,false});
        layout.shapes.push_back({h,{end,{end.x-radius*(ux*.16+uy*.07),end.y-radius*(uy*.16-ux*.07)},
            {end.x-radius*(ux*.16-uy*.07),end.y-radius*(uy*.16+ux*.07)}},true,true});
        layout.labels.push_back({h,{end.x+ux*radius*.25,end.y+uy*radius*.25}});
    }
    return layout.shapes.empty()?std::nullopt:std::optional{std::move(layout)};
}
} // namespace black::editor::viewport
