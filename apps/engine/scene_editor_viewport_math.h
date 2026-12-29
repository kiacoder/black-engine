#pragma once

// CPU viewport-editor primitives. No renderer resources, duplicate Scene model,
// Win32 dependencies, or mutations. The caller owns selection and edit history.
#include "scene.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>

namespace black::editor::viewport {

// Doubles are only transient geometric calculations. Scene::Mat4 remains the
// authoritative transform and EntityHandle retains its generation identity.
struct Point3 { double x=0, y=0, z=0; };
struct Pixel { double x=0, y=0; };
struct Viewport { double x=0, y=0, width=0, height=0; };
struct Ray { Point3 origin{}, direction{}; double length=0; };
struct ProjectedPoint { Pixel pixel{}; double depth=0; };

namespace detail {
inline bool Finite(double x) noexcept {return std::isfinite(x);}
inline bool Finite(Point3 p) noexcept {return Finite(p.x)&&Finite(p.y)&&Finite(p.z);}
inline bool Finite(Pixel p) noexcept {return Finite(p.x)&&Finite(p.y);}
inline Point3 Add(Point3 a,Point3 b) noexcept {return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline Point3 Sub(Point3 a,Point3 b) noexcept {return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline Point3 Mul(Point3 a,double k) noexcept {return {a.x*k,a.y*k,a.z*k};}
inline double Dot(Point3 a,Point3 b) noexcept {return a.x*b.x+a.y*b.y+a.z*b.z;}
inline Point3 Cross(Point3 a,Point3 b) noexcept {return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline double Length(Point3 p) noexcept {return std::hypot(p.x,p.y,p.z);}
inline std::optional<Point3> Unit(Point3 p) noexcept {
    const double n=Length(p);if(!Finite(n)||n<=0)return {};
    return Mul(p,1/n);
}
inline bool ValidViewport(Viewport r) noexcept {
    return Finite(r.x)&&Finite(r.y)&&Finite(r.width)&&Finite(r.height)&&
        r.width>0&&r.height>0&&Finite(r.x+r.width)&&Finite(r.y+r.height);
}
inline bool Contains(Viewport r,Pixel p) noexcept {
    return ValidViewport(r)&&Finite(p)&&p.x>=r.x&&p.x<r.x+r.width&&p.y>=r.y&&p.y<r.y+r.height;
}
inline bool ValidRay(const Ray& r) noexcept {
    return Finite(r.origin)&&Finite(r.direction)&&Finite(r.length)&&r.length>0&&
        std::abs(Length(r.direction)-1.0)<=1e-8;
}
inline bool ValidAffine(const math::Mat4& m) noexcept {
    for(float v:m.values)if(!Finite(v))return false;
    return m.at(0,3)==0&&m.at(1,3)==0&&m.at(2,3)==0&&m.at(3,3)==1;
}
inline Point3 Transform(Point3 p,const math::Mat4& m) noexcept {
    return {p.x*m.at(0,0)+p.y*m.at(1,0)+p.z*m.at(2,0)+m.at(3,0),
            p.x*m.at(0,1)+p.y*m.at(1,1)+p.z*m.at(2,1)+m.at(3,1),
            p.x*m.at(0,2)+p.y*m.at(1,2)+p.z*m.at(2,2)+m.at(3,2)};
}
using MatrixD=std::array<std::array<double,4>,4>;
inline MatrixD MultiplyDouble(const math::Mat4& a,const math::Mat4& b) noexcept {
    MatrixD m{};for(int r=0;r<4;++r)for(int c=0;c<4;++c)
        for(int k=0;k<4;++k)m[r][c]+=double(a.at(r,k))*b.at(k,c);
    return m;
}
inline std::optional<MatrixD> Inverse(MatrixD m) noexcept {
    // Scaled partial pivoting: reject singular or numerically unstable input,
    // rather than fabricating a ray from a fallback identity.
    double a[4][8]{},scale[4]{};
    for(int r=0;r<4;++r){for(int c=0;c<4;++c){
        if(!Finite(m[r][c]))return {};
        a[r][c]=m[r][c];scale[r]=(std::max)(scale[r],std::abs(a[r][c]));
    }if(scale[r]==0)return {};a[r][r+4]=1;}
    for(int k=0;k<4;++k){
        int pivot=k;double best=0;
        for(int r=k;r<4;++r){const double ratio=std::abs(a[r][k])/scale[r];if(ratio>best){best=ratio;pivot=r;}}
        if(!Finite(best)||best<1e-14)return {};
        if(pivot!=k){for(int c=0;c<8;++c)std::swap(a[k][c],a[pivot][c]);std::swap(scale[k],scale[pivot]);}
        const double div=a[k][k];for(int c=0;c<8;++c)a[k][c]/=div;
        for(int r=0;r<4;++r)if(r!=k){const double f=a[r][k];for(int c=0;c<8;++c)a[r][c]-=f*a[k][c];}
    }
    MatrixD out{};for(int r=0;r<4;++r)for(int c=0;c<4;++c){
        out[r][c]=a[r][c+4];if(!Finite(out[r][c]))return {};
    }
    return out;
}
inline std::array<double,4> Homogeneous(Point3 p,const MatrixD& m) noexcept {
    std::array<double,4> out{};for(int c=0;c<4;++c)
        out[c]=p.x*m[0][c]+p.y*m[1][c]+p.z*m[2][c]+m[3][c];
    return out;
}
inline std::optional<Point3> Unproject(Point3 p,const MatrixD& inverse) noexcept {
    const auto h=Homogeneous(p,inverse);
    if(!Finite(h[3])||std::abs(h[3])<1e-14)return {};
    const Point3 q{h[0]/h[3],h[1]/h[3],h[2]/h[3]};if(!Finite(q))return {};return q;
}
} // namespace detail

// Supply the canonical engine view and projection (NOT the Vulkan-reflected
// scene matrix); both D3D and Vulkan show the same canonical top-left pixels.
// The ray is the finite near-to-far clip segment, not an unbounded line from
// the eye. Pixel coordinates may be fractional; pass integer+0.5 for centers.
inline std::optional<Ray> BuildViewportRay(const math::Mat4& view,const math::Mat4& projection,
                                           Viewport viewport,Pixel cursor) noexcept {
    using namespace detail;
    if(!Contains(viewport,cursor))return {};
    const auto inv=Inverse(MultiplyDouble(view,projection));if(!inv)return {};
    const double x=2*(cursor.x-viewport.x)/viewport.width-1;
    const double y=1-2*(cursor.y-viewport.y)/viewport.height;
    const auto nearPoint=Unproject({x,y,0},*inv),farPoint=Unproject({x,y,1},*inv);
    if(!nearPoint||!farPoint)return {};
    const Point3 delta=Sub(*farPoint,*nearPoint);const double length=Length(delta);
    const auto dir=Unit(delta);if(!dir||!Finite(length))return {};
    return Ray{*nearPoint,*dir,length};
}

// Project to top-left viewport coordinates; offscreen x/y are permitted for
// axis segments, but points behind the camera or outside clip depth are not.
inline std::optional<ProjectedPoint> ProjectWorld(const math::Mat4& view,const math::Mat4& projection,
                                                  Viewport viewport,Point3 point) noexcept {
    using namespace detail;
    if(!ValidViewport(viewport)||!Finite(point))return {};
    const auto h=Homogeneous(point,MultiplyDouble(view,projection));
    if(!Finite(h[3])||h[3]<=1e-14)return {};
    const double x=h[0]/h[3],y=h[1]/h[3],z=h[2]/h[3];
    if(!Finite(x)||!Finite(y)||!Finite(z)||z< -1e-7||z>1.0000001)return {};
    Pixel pixel{viewport.x+(x+1)*viewport.width*.5,viewport.y+(1-y)*viewport.height*.5};
    if(!Finite(pixel))return {};
    return ProjectedPoint{pixel,(std::clamp)(z,0.0,1.0)};
}

// Wrap only a captured gesture's visible viewport. A caller performs the
// platform cursor move, then rebases so the synthetic jump is never a delta.
inline std::optional<Pixel> CursorWrapTarget(Viewport bounds,Pixel p,double margin=8)noexcept{
    using namespace detail;
    if(!ValidViewport(bounds)||!Finite(p)||!Finite(margin)||margin<1||
       bounds.width<4*margin+2||bounds.height<4*margin+2)return {};
    const double l=bounds.x+margin,r=bounds.x+bounds.width-margin-1;
    const double t=bounds.y+margin,b=bounds.y+bounds.height-margin-1;
    Pixel target=p;
    if(p.x<=l)target.x=r-1;else if(p.x>=r)target.x=l+1;
    if(p.y<=t)target.y=b-1;else if(p.y>=b)target.y=t+1;
    if(target.x==p.x&&target.y==p.y)return {};
    return target;
}
class RelativeCursorSample{
    std::optional<Pixel> last_;
public:
    void Reset()noexcept{last_.reset();}
    void Rebase(Pixel p)noexcept{last_=detail::Finite(p)?std::optional{p}:std::nullopt;}
    Pixel Sample(Pixel p)noexcept{
        if(!detail::Finite(p))return {};
        const auto old=last_;last_=p;
        if(!old)return {};
        return {p.x-old->x,p.y-old->y};
    }
};
enum class PickStatus { Miss, Hit, Incomplete, InvalidInput };
struct PickBudget {
    std::uint64_t entities=10000,vertices=4000000,triangles=1000000;
    std::uint64_t buildTriangles=500000; // 0 selects reference brute-force triangles
};
struct PickStats {
    std::uint64_t entities=0,vertices=0,triangles=0,boundsRejected=0,cacheHits=0;
    std::uint64_t buildTriangles=0,treeNodes=0,treeHits=0,alphaRejected=0;
};
struct PickHit { EntityHandle entity{};std::uint64_t triangle=0;double distance=0;Point3 world{}; };
struct PickResult { PickStatus status=PickStatus::InvalidInput;std::optional<PickHit> hit;PickStats stats{}; };

namespace detail {
struct Bounds {Point3 lo{},hi{};};
inline Point3 Vertex(const MeshVertex& v) noexcept {return {v.position[0],v.position[1],v.position[2]};}
inline void Include(Bounds& b,Point3 p) noexcept {
    b.lo={(std::min)(b.lo.x,p.x),(std::min)(b.lo.y,p.y),(std::min)(b.lo.z,p.z)};
    b.hi={(std::max)(b.hi.x,p.x),(std::max)(b.hi.y,p.y),(std::max)(b.hi.z,p.z)};
}
inline std::optional<Bounds> WorldBounds(const Bounds& local,const math::Mat4& world) noexcept {
    Bounds b{};for(unsigned i=0;i<8;++i){
        Point3 p=Transform({i&1?local.hi.x:local.lo.x,i&2?local.hi.y:local.lo.y,i&4?local.hi.z:local.lo.z},world);
        if(!Finite(p))return {};
        if(i==0)b={p,p};else Include(b,p);
    }
    // A conservative relative margin prevents rejecting a triangle at a
    // box face because of float model transforms or double rounding.
    for(double* v:{&b.lo.x,&b.lo.y,&b.lo.z})*v-=1e-8*(std::max)(1.0,std::abs(*v));
    for(double* v:{&b.hi.x,&b.hi.y,&b.hi.z})*v+=1e-8*(std::max)(1.0,std::abs(*v));
    return b;
}
inline std::optional<double> BoundsEntry(const Ray& ray,const Bounds& b,double farDistance) noexcept {
    const double o[]{ray.origin.x,ray.origin.y,ray.origin.z};
    const double d[]{ray.direction.x,ray.direction.y,ray.direction.z};
    const double lo[]{b.lo.x,b.lo.y,b.lo.z},hi[]{b.hi.x,b.hi.y,b.hi.z};
    double nearDistance=0;
    for(int i=0;i<3;++i){
        if(d[i]==0){if(o[i]<lo[i]||o[i]>hi[i])return {};continue;}
        double a=(lo[i]-o[i])/d[i],z=(hi[i]-o[i])/d[i];if(a>z)std::swap(a,z);
        nearDistance=(std::max)(nearDistance,a);farDistance=(std::min)(farDistance,z);if(nearDistance>farDistance)return {};
    }
    return nearDistance;
}
struct TriangleIntersection {double distance=0,u=0,v=0;};
inline std::optional<TriangleIntersection> Triangle(const Ray& ray,Point3 a,Point3 b,Point3 c,double farDistance) noexcept {
    const Point3 e1=Sub(b,a),e2=Sub(c,a),p=Cross(ray.direction,e2);
    const double det=Dot(e1,p),scale=Length(e1)*Length(e2);
    if(!Finite(det)||!Finite(scale)||scale<=0||std::abs(det)<=scale*1e-14)return {};
    const double inv=1/det;const auto t=Sub(ray.origin,a);const double u=Dot(t,p)*inv;
    const auto q=Cross(t,e1);const double v=Dot(ray.direction,q)*inv;
    if(!Finite(u)||!Finite(v)||u< -1e-10||v< -1e-10||u+v>1+1e-10)return {};
    const double distance=Dot(e2,q)*inv;
    if(!Finite(distance)||distance<0||distance>farDistance)return {};
    return TriangleIntersection{distance,u,v};
}
// Same base-color alpha factor, bilinear texel sampling and strict cutoff
// as the authored material shader at mip zero. This does not pretend to
// reproduce filtered GPU mip/anisotropic coverage at every viewing distance.
inline std::optional<bool> AuthoredCutoutVisible(const MeshData& mesh,std::uint32_t a,std::uint32_t b,std::uint32_t c,
                                                 const TriangleIntersection& hit)noexcept{
    using namespace horizon;
    if(!mesh.material||mesh.material->alphaMode!=AlphaModeV1::Mask)return true;
    const auto& m=*mesh.material;const auto& im=m.baseColor;
    if(!std::isfinite(m.alphaCutoff)||!std::isfinite(m.baseColorFactor[3])||
       m.alphaCutoff<0||m.alphaCutoff>1||m.baseColorFactor[3]<0||m.baseColorFactor[3]>1||
       (m.wrapU!=TextureAddressV1::Clamp&&m.wrapU!=TextureAddressV1::Repeat)||
       (m.wrapV!=TextureAddressV1::Clamp&&m.wrapV!=TextureAddressV1::Repeat))return {};
    const double factor=m.baseColorFactor[3];
    if(factor<m.alphaCutoff)return false;
    if(!im.width&&!im.height&&im.rgba.empty())return true;
    if(!ValidateMaterialImageRgba8V1(im)||mesh.texcoords0.size()!=mesh.vertices.size())return {};
    const double wa=1-hit.u-hit.v;
    const double u=wa*mesh.texcoords0[a][0]+hit.u*mesh.texcoords0[b][0]+hit.v*mesh.texcoords0[c][0],
                 v=wa*mesh.texcoords0[a][1]+hit.u*mesh.texcoords0[b][1]+hit.v*mesh.texcoords0[c][1];
    if(!Finite(u)||!Finite(v))return {};
    auto coord=[](double t,std::uint32_t n,TextureAddressV1 mode){
        t=mode==TextureAddressV1::Repeat?t-std::floor(t):(std::clamp)(t,0.,1.);
        return t*n-.5;
    };
    const double x=coord(u,im.width,m.wrapU),y=coord(v,im.height,m.wrapV);
    const int ix=int(std::floor(x)),iy=int(std::floor(y));
    auto address=[](int i,int n,TextureAddressV1 mode){
        if(mode==TextureAddressV1::Repeat){i%=n;return i<0?i+n:i;}
        return (std::clamp)(i,0,n-1);
    };
    auto sample=[&](int i,int j){const auto px=address(i,int(im.width),m.wrapU),py=address(j,int(im.height),m.wrapV);
        return double(im.rgba[(std::size_t(py)*im.width+std::size_t(px))*4+3])/255.;};
    const double alpha=std::lerp(std::lerp(sample(ix,iy),sample(ix+1,iy),x-ix),
                                std::lerp(sample(ix,iy+1),sample(ix+1,iy+1),x-ix),y-iy);
    return alpha*factor>=m.alphaCutoff;
}
} // namespace detail

// Cache local bounds by immutable mesh owner only; never hold assets alive.
// The fixed entry cap also avoids unbounded cache growth on scene reload.
struct PickTree {
    struct Node {detail::Bounds bounds{};std::uint32_t first=0,count=0,left=0,right=0;};
    std::vector<Node> nodes;
    std::vector<std::uint32_t> order;
    std::size_t Bytes()const noexcept{return nodes.capacity()*sizeof(Node)+order.capacity()*sizeof(std::uint32_t);}
    static std::unique_ptr<PickTree> Build(const MeshData& mesh){
        using namespace detail;
        const std::size_t count=mesh.indices.size()/3;
        if(!count||count>500000||mesh.indices.size()%3)return {};
        struct Primitive{Bounds bounds;Point3 center;std::uint32_t triangle;};
        std::vector<Primitive> primitives;primitives.reserve(count);
        for(std::size_t i=0;i<count;++i){
            const auto a=mesh.indices[i*3],b=mesh.indices[i*3+1],c=mesh.indices[i*3+2];
            if(a>=mesh.vertices.size()||b>=mesh.vertices.size()||c>=mesh.vertices.size())return {};
            const auto x=Vertex(mesh.vertices[a]),y=Vertex(mesh.vertices[b]),z=Vertex(mesh.vertices[c]);
            if(!Finite(x)||!Finite(y)||!Finite(z))return {};
            Bounds box{x,x};Include(box,y);Include(box,z);
            primitives.push_back({box,Mul(Add(box.lo,box.hi),.5),static_cast<std::uint32_t>(i)});
        }
        auto tree=std::make_unique<PickTree>();tree->order.resize(count);tree->nodes.reserve(count/4+2);
        auto build=[&](auto&& self,std::size_t first,std::size_t last)->std::uint32_t{
            const auto index=static_cast<std::uint32_t>(tree->nodes.size());tree->nodes.emplace_back();
            auto box=primitives[first].bounds;Bounds centers{primitives[first].center,primitives[first].center};
            for(std::size_t i=first+1;i<last;++i){Include(box,primitives[i].bounds.lo);Include(box,primitives[i].bounds.hi);Include(centers,primitives[i].center);}
            tree->nodes[index].bounds=box;
            if(last-first<=12){
                tree->nodes[index].first=static_cast<std::uint32_t>(first);
                tree->nodes[index].count=static_cast<std::uint32_t>(last-first);
                for(std::size_t i=first;i<last;++i)tree->order[i]=primitives[i].triangle;
            }else{
                const auto extent=Sub(centers.hi,centers.lo);
                const int axis=extent.x>=extent.y&&extent.x>=extent.z?0:extent.y>=extent.z?1:2;
                const auto coord=[&](const Primitive& p){return axis==0?p.center.x:axis==1?p.center.y:p.center.z;};
                const auto mid=first+(last-first)/2;
                std::nth_element(primitives.begin()+static_cast<std::ptrdiff_t>(first),primitives.begin()+static_cast<std::ptrdiff_t>(mid),
                                 primitives.begin()+static_cast<std::ptrdiff_t>(last),[&](const auto& a,const auto& b){
                    return coord(a)!=coord(b)?coord(a)<coord(b):a.triangle<b.triangle;
                });
                const auto left=self(self,first,mid),right=self(self,mid,last);
                tree->nodes[index].left=left;tree->nodes[index].right=right;
            }
            return index;
        };
        build(build,0,count);return tree;
    }
};
class PickBoundsCache {
public:
    void Clear() {entries_.clear();}
    std::optional<detail::Bounds> Get(const std::shared_ptr<const MeshData>& mesh,
                                      const PickBudget& budget,PickStats& stats) {
        if(!mesh||mesh->vertices.empty())return {};
        const auto key=mesh.get();const auto found=entries_.find(key);
        if(found!=entries_.end()){
            const auto prior=found->second.owner.lock();
            if(prior.get()==key&&!prior.owner_before(mesh)&&!mesh.owner_before(prior)){
                ++stats.cacheHits;return found->second.bounds;
            }
        }
        if(stats.vertices>budget.vertices||mesh->vertices.size()>budget.vertices-stats.vertices)return {};
        stats.vertices+=mesh->vertices.size();
        detail::Bounds bounds{};bool first=true;
        for(const auto& v:mesh->vertices){
            const auto p=detail::Vertex(v);if(!detail::Finite(p))return {};
            if(first){bounds={p,p};first=false;}else detail::Include(bounds,p);
        }
        // Cache insertion is an optimization, not a prerequisite for picking.
        try{
            if(entries_.size()>=4096){
                for(auto it=entries_.begin();it!=entries_.end();)
                    if(it->second.owner.expired())it=entries_.erase(it);else ++it;
                if(entries_.size()>=4096)entries_.erase(entries_.begin());
            }
            entries_[key]={mesh,bounds,{}};
        }
        catch(const std::bad_alloc&){}
        return bounds;
    }
    const PickTree* Tree(const std::shared_ptr<const MeshData>& mesh,const PickBudget& budget,PickStats& stats){
        if(!budget.buildTriangles||!mesh||mesh->indices.size()/3<256)return nullptr;
        auto found=entries_.find(mesh.get());if(found==entries_.end())return nullptr;
        const auto owner=found->second.owner.lock();
        if(owner.get()!=mesh.get()||owner.owner_before(mesh)||mesh.owner_before(owner))return nullptr;
        if(found->second.tree){++stats.treeHits;return found->second.tree.get();}
        const auto count=mesh->indices.size()/3;
        if(count>500000||stats.buildTriangles>budget.buildTriangles||count>budget.buildTriangles-stats.buildTriangles)return nullptr;
        stats.buildTriangles+=count;
        try{
            auto tree=PickTree::Build(*mesh);if(!tree)return nullptr;
            constexpr std::size_t maxBytes=32u*1024u*1024u;
            std::size_t used=tree->Bytes();
            if(used>maxBytes)return nullptr;
            for(const auto& [key,entry]:entries_)if(entry.tree)used+=entry.tree->Bytes();
            if(used>maxBytes)for(auto& [key,entry]:entries_)if(entry.tree){
                used-=entry.tree->Bytes();entry.tree.reset();if(used<=maxBytes)break;
            }
            found->second.tree=std::move(tree);return found->second.tree.get();
        }catch(const std::bad_alloc&){return nullptr;}
    }
private:
    struct Entry {std::weak_ptr<const MeshData> owner;detail::Bounds bounds;std::unique_ptr<PickTree> tree;};
    std::unordered_map<const MeshData*,Entry> entries_;
};

// Geometry mode remains the exact static reference. AuthoredCutout adds
// mip-zero alpha coverage; deformed meshes remain explicitly incomplete.
enum class PickCoverage {Geometry,AuthoredCutout};
inline PickResult PickEntities(std::span<const SceneEntity> entities,const Ray& ray,
                               PickBoundsCache& cache,PickBudget budget={},PickCoverage coverage=PickCoverage::Geometry) {
    using namespace detail;
    PickResult result{};if(!ValidRay(ray)||!budget.entities||!budget.vertices||!budget.triangles)return result;
    result.status=PickStatus::Miss;
    const auto incomplete=[&](){result.status=PickStatus::Incomplete;result.hit.reset();return result;};
    double best=ray.length;
    try{
        struct Candidate{const SceneEntity* entity;double entryDistance;};
        std::vector<Candidate> candidates;candidates.reserve((std::min)(entities.size(),std::size_t(budget.entities)));
        // Complete bounds scan first, then test nearest potential objects first.
        for(const auto& entity:entities){
            if(result.stats.entities>=budget.entities)return incomplete();
            ++result.stats.entities;
            const auto& mesh=entity.instance.mesh;const auto& world=entity.instance.world;
            if(!entity.handle||!mesh||!ValidAffine(world)||mesh->indices.empty()||mesh->indices.size()%3||
               !mesh->jointIndices.empty())return incomplete();
            const auto local=cache.Get(mesh,budget,result.stats);if(!local)return incomplete();
            const auto box=WorldBounds(*local,world);if(!box)return incomplete();
            const auto entryDistance=BoundsEntry(ray,*box,best);
            if(!entryDistance){++result.stats.boundsRejected;continue;}
            candidates.push_back({&entity,*entryDistance});
        }
        std::sort(candidates.begin(),candidates.end(),[](const auto& a,const auto& b){
            if(a.entryDistance!=b.entryDistance)return a.entryDistance<b.entryDistance;
            if(a.entity->handle.index!=b.entity->handle.index)return a.entity->handle.index<b.entity->handle.index;
            return a.entity->handle.generation<b.entity->handle.generation;
        });
        for(const auto& candidate:candidates){
            if(candidate.entryDistance>best){++result.stats.boundsRejected;continue;}
            const auto& entity=*candidate.entity;const auto& mesh=entity.instance.mesh;const auto& world=entity.instance.world;
            auto testTriangle=[&](std::uint64_t triangle){
                if(result.stats.triangles>=budget.triangles)return false;
                ++result.stats.triangles;const auto i=std::size_t(triangle)*3;
                const auto a=mesh->indices[i],b=mesh->indices[i+1],c=mesh->indices[i+2];
                if(a>=mesh->vertices.size()||b>=mesh->vertices.size()||c>=mesh->vertices.size())return false;
                const auto pa=Transform(Vertex(mesh->vertices[a]),world),pb=Transform(Vertex(mesh->vertices[b]),world),pc=Transform(Vertex(mesh->vertices[c]),world);
                if(!Finite(pa)||!Finite(pb)||!Finite(pc))return false;
                const auto t=Triangle(ray,pa,pb,pc,best);if(!t)return true;
                if(coverage==PickCoverage::AuthoredCutout){
                    const auto visible=AuthoredCutoutVisible(*mesh,a,b,c,*t);
                    if(!visible)return false;
                    if(!*visible){++result.stats.alphaRejected;return true;}
                }
                const auto less=[&](){
                    if(!result.hit||t->distance<best)return true;
                    const auto& old=*result.hit;if(t->distance!=best)return false;
                    if(entity.handle.index!=old.entity.index)return entity.handle.index<old.entity.index;
                    if(entity.handle.generation!=old.entity.generation)return entity.handle.generation<old.entity.generation;
                    return triangle<old.triangle;
                };
                if(less()){best=t->distance;result.hit=PickHit{entity.handle,triangle,best,Add(ray.origin,Mul(ray.direction,best))};}
                return true;
            };
            if(const auto* tree=cache.Tree(mesh,budget,result.stats)){
                auto visit=[&](auto&& self,std::uint32_t index)->bool{
                    ++result.stats.treeNodes;const auto& node=tree->nodes[index];
                    const auto box=WorldBounds(node.bounds,world);if(!box)return false;
                    if(!BoundsEntry(ray,*box,best))return true;
                    if(node.count){
                        for(std::size_t i=node.first;i<std::size_t(node.first)+node.count;++i)
                            if(!testTriangle(tree->order[i]))return false;
                        return true;
                    }
                    const auto lbox=WorldBounds(tree->nodes[node.left].bounds,world),rbox=WorldBounds(tree->nodes[node.right].bounds,world);
                    if(!lbox||!rbox)return false;
                    const auto l=BoundsEntry(ray,*lbox,best),r=BoundsEntry(ray,*rbox,best);
                    if(l&&r)return *l<=*r?(self(self,node.left)&&self(self,node.right)):(self(self,node.right)&&self(self,node.left));
                    if(l)return self(self,node.left);
                    if(r)return self(self,node.right);
                    return true;
                };
                if(!visit(visit,0))return incomplete();
            }else for(std::size_t i=0;i<mesh->indices.size()/3;++i)if(!testTriangle(i))return incomplete();
        }
    }catch(const std::bad_alloc&){return incomplete();}
    if(result.hit)result.status=PickStatus::Hit;
    return result;
}
inline PickResult PickScene(const Scene& scene,const Ray& ray,PickBoundsCache& cache,PickBudget budget={},PickCoverage coverage=PickCoverage::Geometry) {
    if(scene.Size()>budget.entities){PickResult result{};result.status=PickStatus::Incomplete;return result;}
    try{const auto entities=scene.Enumerate();return PickEntities(entities,ray,cache,budget,coverage);}
    catch(const std::bad_alloc&){PickResult result{};result.status=PickStatus::Incomplete;return result;}
}

enum class Axis { X,Y,Z };
enum class AxisSpace { World,Local };
struct AxisHit {Axis axis=Axis::X;Point3 direction{};double distancePixels=0;};

inline std::optional<Point3> AxisDirection(Axis axis,AxisSpace space,const math::Mat4& world) noexcept {
    using namespace detail;
    const auto i=static_cast<int>(axis);if(i<0||i>2||!ValidAffine(world))return {};
    if(space==AxisSpace::World)return Point3{i==0?1.:0.,i==1?1.:0.,i==2?1.:0.};
    if(space!=AxisSpace::Local)return {};
    return Unit({world.at(i,0),world.at(i,1),world.at(i,2)});
}

// Test visible projected positive axis segments, not infinite lines. The UI
// passes the SAME worldLength used for its overlay so hit testing matches it.
// Ignore a small radius around the pivot and foreshortened axes.
inline std::optional<AxisHit> HitTestTranslationAxes(const math::Mat4& view,const math::Mat4& projection,
        Viewport viewport,Pixel cursor,const math::Mat4& world,AxisSpace space,double worldLength,
        double tolerancePixels=8,double pivotRadiusPixels=6) noexcept {
    using namespace detail;
    if(!Contains(viewport,cursor)||!ValidAffine(world)||!Finite(worldLength)||worldLength<=0||
       !Finite(tolerancePixels)||tolerancePixels<=0||!Finite(pivotRadiusPixels)||pivotRadiusPixels<0)return {};
    const Point3 pivot{world.at(3,0),world.at(3,1),world.at(3,2)};
    const auto from=ProjectWorld(view,projection,viewport,pivot);if(!from)return {};
    const double px=cursor.x-from->pixel.x,py=cursor.y-from->pixel.y;
    if(std::hypot(px,py)<pivotRadiusPixels)return {};
    std::optional<AxisHit> result;
    for(Axis axis:{Axis::X,Axis::Y,Axis::Z}){
        const auto dir=AxisDirection(axis,space,world);if(!dir)continue;
        const auto to=ProjectWorld(view,projection,viewport,Add(pivot,Mul(*dir,worldLength)));if(!to)continue;
        const double dx=to->pixel.x-from->pixel.x,dy=to->pixel.y-from->pixel.y,n=std::hypot(dx,dy);
        if(!Finite(n)||n<(std::max)(10.0,pivotRadiusPixels))continue;
        const double u=(std::clamp)((px*dx+py*dy)/(n*n),0.,1.);
        if(u*n<pivotRadiusPixels)continue;
        const double distance=std::hypot(px-u*dx,py-u*dy);
        if(distance<=tolerancePixels&&(!result||distance<result->distancePixels))result=AxisHit{axis,*dir,distance};
    }
    return result;
}

struct TranslationDrag {
    std::uint64_t sceneIdentity=0;EntityHandle entity{};math::Mat4 original{};
    Point3 pivot{},direction{};double startParameter=0;
    std::weak_ptr<const MeshData> originalMesh;bool checkMesh=false;
};
namespace detail {
inline std::optional<double> AxisParameter(Point3 pivot,Point3 axis,const Ray& ray) noexcept {
    if(!ValidRay(ray)||!Finite(axis)||!Finite(pivot)||std::abs(Length(axis)-1.0)>1e-8)return {};
    const Point3 delta=Sub(ray.origin,pivot);const double c=Dot(axis,ray.direction),den=1-c*c;
    // Near-parallel rays do not reliably determine displacement on the axis.
    if(!Finite(den)||den<1e-4)return {};
    const double a=Dot(axis,delta),b=Dot(ray.direction,delta),s=(a-c*b)/den,t=c*s-b;
    if(!Finite(s)||!Finite(t)||t<0||t>ray.length)return {};
    return s;
}
}
inline std::optional<TranslationDrag> BeginTranslationDrag(std::uint64_t identity,EntityHandle entity,
        const math::Mat4& world,Point3 axis,const Ray& first) noexcept {
    using namespace detail;if(!identity||!entity||!ValidAffine(world))return {};
    const auto d=Unit(axis);if(!d)return {};
    const Point3 pivot{world.at(3,0),world.at(3,1),world.at(3,2)};
    const auto start=AxisParameter(pivot,*d,first);if(!start)return {};
    return TranslationDrag{identity,entity,world,pivot,*d,*start,{},false};
}
inline std::optional<TranslationDrag> BeginTranslationDrag(const Scene& scene,EntityHandle entity,
        Point3 axis,const Ray& first) noexcept {
    math::Mat4 world{};if(!scene.GetTransform(entity,world))return {};
    const auto mesh=scene.GetMesh(entity);if(!mesh)return {};
    auto drag=BeginTranslationDrag(scene.IdentityV1(),entity,world,axis,first);
    if(drag){drag->originalMesh=mesh;drag->checkMesh=true;}return drag;
}

// Recompute from the frozen original every time (no accumulated drift).
// snapStep=0 disables relative snapping; otherwise quantize signed displacement
// symmetrically. This returns a candidate Mat4, not a Scene or history edit.
inline std::optional<math::Mat4> PreviewTranslation(const TranslationDrag& drag,const Ray& cursorRay,
        double snapStep=0,double maxDisplacement=1000000) noexcept {
    using namespace detail;
    if(!drag.entity||!drag.sceneIdentity||!ValidAffine(drag.original)||
       !Finite(snapStep)||snapStep<0||!Finite(maxDisplacement)||maxDisplacement<=0)return {};
    const auto s=AxisParameter(drag.pivot,drag.direction,cursorRay);if(!s)return {};
    double delta=*s-drag.startParameter;
    if(snapStep>0)delta=std::round(delta/snapStep)*snapStep;
    if(!Finite(delta)||std::abs(delta)>maxDisplacement)return {};
    const Point3 translated=Add(drag.pivot,Mul(drag.direction,delta));
    if(!Finite(translated)||std::abs(translated.x)>(std::numeric_limits<float>::max)()||
       std::abs(translated.y)>(std::numeric_limits<float>::max)()||std::abs(translated.z)>(std::numeric_limits<float>::max)())return {};
    math::Mat4 candidate=drag.original;
    candidate.at(3,0)=static_cast<float>(translated.x);candidate.at(3,1)=static_cast<float>(translated.y);
    candidate.at(3,2)=static_cast<float>(translated.z);return candidate;
}
inline bool OriginalStillCurrent(const TranslationDrag& drag,std::uint64_t identity,EntityHandle entity,
                                 const math::Mat4& current) noexcept {
    return identity==drag.sceneIdentity&&entity==drag.entity&&current.values==drag.original.values;
}
// For commit-only use: reject recycled entities, other scenes, mesh replacement
// or external transform edits before handing the candidate to the real history.
inline bool CanCommitTranslation(const Scene& scene,const TranslationDrag& drag) noexcept {
    math::Mat4 current{};if(!scene.GetTransform(drag.entity,current)||
       !OriginalStillCurrent(drag,scene.IdentityV1(),drag.entity,current))return false;
    if(!drag.checkMesh)return true;
    const auto original=drag.originalMesh.lock(),mesh=scene.GetMesh(drag.entity);
    return original&&mesh==original&&!original.owner_before(mesh)&&!mesh.owner_before(original);
}

} // namespace black::editor::viewport
