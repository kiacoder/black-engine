#include "black_horizon_clustered_lighting.h"
#include "engine_limits.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>

namespace black::horizon {
namespace {
bool finite(const Float3& v){return std::all_of(v.begin(),v.end(),[](float x){return std::isfinite(x);});}
double dot(const Float3& a,const Float3& b){return double(a[0])*b[0]+double(a[1])*b[1]+double(a[2])*b[2];}
bool nonnegative(const Float3& v){return finite(v)&&v[0]>=0&&v[1]>=0&&v[2]>=0;}
struct Range {std::uint32_t first=0,last=0;}; // half-open
Range overlap(const std::vector<double>& e,double lo,double hi){
    if(hi<e.front()||lo>e.back())return {};
    const auto n=e.size()-1;
    // Include both cells touching an exact boundary.
    const auto a=std::lower_bound(e.begin(),e.end(),lo)-e.begin();
    const auto b=std::upper_bound(e.begin(),e.end(),hi)-e.begin();
    return {static_cast<std::uint32_t>(a?std::min<std::size_t>(a-1,n):0),
            static_cast<std::uint32_t>(std::min<std::size_t>(b,n))};
}
bool locate(const std::vector<double>& edges,double p,std::uint32_t& i){
    if(edges.size()<2||!std::isfinite(p)||p<edges.front()||p>edges.back())return false;
    i=static_cast<std::uint32_t>(std::min<std::size_t>(
        std::upper_bound(edges.begin(),edges.end(),p)-edges.begin()-1,edges.size()-2));
    return true;
}
struct Candidate {Range x,y,z;double cx,cy,cz,r;};
Candidate bounds(const LightClusterGridV1& g,const LocalLightV1& l){
    Candidate c{};c.cx=l.position[0];c.cy=l.position[1];c.cz=l.position[2];
    // Relative double precision padding; inputs are exact float values.
    c.r=double(l.radius)+1.e-12*(1+std::abs(c.cx)+std::abs(c.cy)+std::abs(c.cz)+l.radius);
    const double zn=std::max(g.zEdges.front(),c.cz-c.r),zf=std::min(g.zEdges.back(),c.cz+c.r);
    if(zn>zf)return c;
    c.z=overlap(g.zEdges,zn,zf);
    const auto axis=[&](double p,const std::vector<double>& e){
        const double a=p-c.r,b=p+c.r;
        return overlap(e,std::min({a/zn,a/zf,b/zn,b/zf}),std::max({a/zn,a/zf,b/zn,b/zf}));
    };
    c.x=axis(c.cx,g.xEdges);c.y=axis(c.cy,g.yEdges);
    return c;
}
// Each side-plane pair depends on only its own tile axis; near/far
// depend only on the depth slice. Compute the accepted ranges once.
// The independent tests are necessary (not sufficient) sphere/frustum
// intersection conditions. Keep the same conservative reference predicate.
void refine(const LightClusterGridV1& g,Candidate& c){
    const auto trim=[&](Range& r,const std::vector<double>& edges,double p){
        const auto pass=[&](unsigned i){
            const double a=edges[i],b=edges[i+1];
            return p-a*c.cz>=-c.r*std::sqrt(1+a*a)&&
                b*c.cz-p>=-c.r*std::sqrt(1+b*b);
        };
        // Positive depth intersection guarantees a contiguous angular
        // interval. Retain every interior cell even in roundoff edge cases.
        while(r.first<r.last&&!pass(r.first))++r.first;
        while(r.last>r.first&&!pass(r.last-1))--r.last;
    };
    trim(c.x,g.xEdges,c.cx);trim(c.y,g.yEdges,c.cy);
    while(c.z.first<c.z.last&&c.cz-c.r>g.zEdges[c.z.first+1])++c.z.first;
    while(c.z.last>c.z.first&&c.cz+c.r<g.zEdges[c.z.last-1])--c.z.last;
}
bool intersects(const LightClusterGridV1& g,const Candidate& c,unsigned x,unsigned y,unsigned z){
    // Six plane support tests against the bounding sphere. These can
    // over-include at edges/corners but cannot exclude a contributing point.
    const double a=g.xEdges[x],b=g.xEdges[x+1],d=g.yEdges[y],e=g.yEdges[y+1];
    const auto inside=[&](double dist,double slope){return dist>=-c.r*std::sqrt(1+slope*slope);};
    return inside(c.cx-a*c.cz,a)&&inside(b*c.cz-c.cx,b)&&
        inside(c.cy-d*c.cz,d)&&inside(e*c.cz-c.cy,e)&&
        c.cz+c.r>=g.zEdges[z]&&c.cz-c.r<=g.zEdges[z+1];
}
}
bool Validate(const LocalLightV1& l) noexcept{
    if(!finite(l.position)||!nonnegative(l.color)||!std::isfinite(l.radius)||l.radius<=0||
        !std::isfinite(l.intensityCandela)||l.intensityCandela<0)return false;
    return !l.spot||(finite(l.direction)&&dot(l.direction,l.direction)>1.e-7&&
        std::isfinite(l.innerCos)&&std::isfinite(l.outerCos)&&l.innerCos>l.outerCos&&
        l.innerCos<=1&&l.outerCos>=-1);
}
Float3 EvaluateLocalLightV1(const LocalLightV1& l,const Surface& s,const Float3& p,
    const Float3& n,const Float3& v) noexcept{
    // Zero-energy authored lights are exact no-ops, including malformed
    // unused fields; all other inputs still follow the strict validator.
    if(l.intensityCandela==0||l.color==Float3{})return {};
    if(!Validate(l)||!finite(p))return {};
    const double x=double(l.position[0])-p[0],y=double(l.position[1])-p[1],z=double(l.position[2])-p[2];
    const double d2=x*x+y*y+z*z,r2=double(l.radius)*l.radius;
    // Singular position has no defined lighting direction.
    if(d2==0||d2>=r2)return {};
    const double inv=1/std::sqrt(d2),q=d2/r2;
    double attenuation=(1-q*q)*(1-q*q)/std::max(d2,.0001);
    if(l.spot){
        const double cosine=-(x*l.direction[0]+y*l.direction[1]+z*l.direction[2])*inv/std::sqrt(dot(l.direction,l.direction));
        const double t=std::clamp((cosine-l.outerCos)/(l.innerCos-l.outerCos),0.,1.);
        attenuation*=t*t*(3-2*t);
    }
    const double lux=attenuation*l.intensityCandela;
    if(lux<=0||lux>std::numeric_limits<float>::max())return {};
    return EvaluateDirect(DirectionalLight{{float(x*inv),float(y*inv),float(z*inv)},l.color,float(lux)},s,n,v);
}
bool BuildLightClusterGridV1(const LightClusterDescV1& d,std::span<const LocalLightV1> lights,LightClusterGridV1& out){
    const std::uint64_t cells=std::uint64_t(d.tilesX)*d.tilesY;
    if(!d.tilesX||!d.tilesY||!d.slices||cells>262144||cells*d.slices>262144||
        !std::isfinite(d.nearZ)||!std::isfinite(d.farZ)||d.nearZ<=0||d.farZ<=d.nearZ||
        !std::isfinite(d.tanHalfX)||!std::isfinite(d.tanHalfY)||d.tanHalfX<=0||d.tanHalfY<=0||
        !d.maxReferences||d.maxReferences>32u*1024u*1024u||!limits::Within(limits::Kind::LocalLights,lights.size()))return false;
    for(const auto& l:lights)if(!Validate(l))return false;
    LightClusterGridV1 g;g.desc=d;
    g.xEdges.resize(d.tilesX+1);g.yEdges.resize(d.tilesY+1);g.zEdges.resize(d.slices+1);
    for(unsigned i=0;i<=d.tilesX;++i)g.xEdges[i]=double(d.tanHalfX)*(2.*i/d.tilesX-1.);
    for(unsigned i=0;i<=d.tilesY;++i)g.yEdges[i]=double(d.tanHalfY)*(2.*i/d.tilesY-1.);
    for(unsigned i=0;i<=d.slices;++i)g.zEdges[i]=double(d.nearZ)*std::pow(double(d.farZ)/d.nearZ,double(i)/d.slices);
    g.zEdges.front()=d.nearZ;g.zEdges.back()=d.farZ;
    const auto n=static_cast<std::size_t>(cells*d.slices);
    g.offsets.assign(n+1,0);
    std::vector<Candidate> candidates; candidates.reserve(lights.size());
    std::uint64_t total=0;
    // Count then fill; deterministic original order, no per-cluster heap.
    const auto visit=[&](const Candidate& c,auto&& fn){
        for(auto z=c.z.first;z<c.z.last;++z)for(auto y=c.y.first;y<c.y.last;++y)
            for(auto x=c.x.first;x<c.x.last;++x)if(d.separableAssignment||intersects(g,c,x,y,z))
                if(!fn((z*d.tilesY+y)*d.tilesX+x))return false;
        return true;
    };
    for(const auto& l:lights){
        auto c=bounds(g,l);
        if(l.intensityCandela==0||l.color==Float3{})c={};
        g.candidateReferences+=std::uint64_t(c.x.last-c.x.first)*(c.y.last-c.y.first)*(c.z.last-c.z.first);
        if(d.separableAssignment)refine(g,c);
        candidates.push_back(c);
        if(!visit(c,[&](unsigned i){if(++total>d.maxReferences)return false;++g.offsets[i+1];return true;}))return false;
    }
    for(std::size_t i=1;i<g.offsets.size();++i)g.offsets[i]+=g.offsets[i-1];
    g.indices.resize(total);auto cursor=g.offsets;
    for(unsigned i=0;i<candidates.size();++i)
        visit(candidates[i],[&](unsigned c){g.indices[cursor[c]++]=i;return true;});
    out=std::move(g);return true;
}
bool BuildLightAxisLayoutV1(const LightClusterDescV1& d,std::uint32_t lights,
    std::uint32_t samples,std::vector<std::uint32_t>& header,std::uint32_t& totalWords){
    std::vector<std::uint32_t> scratch;
    return BuildLightAxisLayoutV1(d,lights,samples,header,totalWords,scratch);
}
bool BuildLightAxisLayoutV1(const LightClusterDescV1& d,std::uint32_t lights,
    std::uint32_t samples,std::vector<std::uint32_t>& header,std::uint32_t& totalWords,
    std::vector<std::uint32_t>& next){
    if (&header==&next) return false;
    const std::uint64_t xy=std::uint64_t(d.tilesX)*d.tilesY;
    if(!d.tilesX||!d.tilesY||!d.slices||xy>262144||xy*d.slices>262144||
        !lights||!limits::Within(limits::Kind::LocalLights,lights)||!samples||samples>65535u*64u||
        !std::isfinite(d.nearZ)||!std::isfinite(d.farZ)||d.nearZ<=0||d.farZ<=d.nearZ||
        !std::isfinite(d.tanHalfX)||!std::isfinite(d.tanHalfY)||d.tanHalfX<=0||d.tanHalfY<=0)return false;
    const std::uint64_t axes=std::uint64_t(d.tilesX)+d.tilesY+d.slices;
    const std::uint64_t words=(lights+31u)/32u,base=11+axes;
    // Dispatch is one thread per axis word; avoid an oversized dispatch or
    // buffer. This is a storage budget, never a per-cell light truncation.
    if(axes*words>65535u*64u)return false;
    next.clear();next.reserve(static_cast<std::size_t>(base));
    next.insert(next.end(),{samples,lights,d.tilesX,d.tilesY,d.slices,
        static_cast<std::uint32_t>(words),0,static_cast<std::uint32_t>(base)});
    const auto edges=[&](unsigned n,auto&& f){
        float prev=0;
        for(unsigned i=0;i<=n;++i){
            const float v=float(f(i));
            if(!std::isfinite(v)||(i&&v<=prev))return false;
            next.push_back(std::bit_cast<std::uint32_t>(v));prev=v;
        }
        return true;
    };
    if(!edges(d.tilesX,[&](unsigned i){return double(d.tanHalfX)*(2.*i/d.tilesX-1.);})||
       !edges(d.tilesY,[&](unsigned i){return double(d.tanHalfY)*(2.*i/d.tilesY-1.);})||
       !edges(d.slices,[&](unsigned i){return i==0?double(d.nearZ):i==d.slices?double(d.farZ):
            double(d.nearZ)*std::pow(double(d.farZ)/d.nearZ,double(i)/d.slices);}))return false;
    totalWords=static_cast<std::uint32_t>(base+axes*words);
    header.swap(next);return true;
}
bool FindLightClusterV1(const LightClusterGridV1& g,const Float3& p,std::uint32_t& cluster) noexcept{
    if(!finite(p)||p[2]<=0)return false;
    unsigned x,y,z;
    if(!locate(g.xEdges,double(p[0])/p[2],x)||!locate(g.yEdges,double(p[1])/p[2],y)||!locate(g.zEdges,p[2],z))return false;
    cluster=(z*g.desc.tilesY+y)*g.desc.tilesX+x;return true;
}
std::span<const std::uint32_t> ClusterLightsV1(const LightClusterGridV1& g,std::uint32_t c) noexcept{
    if(std::uint64_t(c)+1>=g.offsets.size())return {};
    const auto a=g.offsets[c],b=g.offsets[c+1];
    if(a>b||b>g.indices.size())return {};
    return std::span<const std::uint32_t>(g.indices).subspan(a,b-a);
}
}
