#include "black_horizon_local_shadow.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
namespace black::horizon {
namespace {
bool finite(const Float3& p){return std::all_of(p.begin(),p.end(),[](float x){return std::isfinite(x);});}
bool valid(const PointShadowDescV1& d){
    return d.lightId && finite(d.position) && std::isfinite(d.radius) && std::isfinite(d.nearPlane)
        && d.nearPlane>0 && d.radius>d.nearPlane && d.faceTexels>=16 && d.faceTexels<=4096
        && d.guardTexels<=d.faceTexels/4 && d.maxReferences>0 && d.maxReferences<=8u*1024u*1024u;
}
bool validCaster(const ShadowCasterV1& c){
    if(!c.id||!finite(c.bounds.min)||!finite(c.bounds.max))return false;
    for(unsigned j=0;j<3;++j)if(c.bounds.min[j]>c.bounds.max[j])return false;
    return true;
}
unsigned faceMask(const PointShadowDescV1& d,const ShadowBoundsV1& b){
    double lo[3],hi[3],nearest2=0;
    for(unsigned j=0;j<3;++j){
        lo[j]=double(b.min[j])-d.position[j];hi[j]=double(b.max[j])-d.position[j];
        const double q=std::max({lo[j],-hi[j],0.0});nearest2+=q*q;
    }
    const double radius2=double(d.radius)*d.radius;
    if(nearest2>radius2+1.e-12*std::max(radius2,1.0))return 0;
    // Guard increases cube-face slope; retain touching or near-plane-straddling boxes.
    const double slope=1.0+2.0*d.guardTexels/d.faceTexels;
    unsigned mask=0;
    for(unsigned f=0;f<6;++f){
        const unsigned k=f/2;
        const double far=(f%2)?-lo[k]:hi[k];
        const double eps=1.e-12*std::max({1.0,std::abs(far),double(d.radius)});
        if(far < -eps)continue;
        bool hit=true;
        for(unsigned j=0;j<3;++j)if(j!=k)
            if(slope*far<std::max(lo[j],-hi[j])-eps)hit=false;
        if(hit)mask|=1u<<f;
    }
    return mask;
}
}
bool BuildPointShadowPlanV1(const PointShadowDescV1& d,std::span<const ShadowCasterV1> input,PointShadowPlanV1& output){
    if(!valid(d)||input.size()>1000000)return false;
    PointShadowPlanV1 p;p.desc=d;p.casters.assign(input.begin(),input.end());
    for(const auto& c:p.casters)if(!validCaster(c))return false;
    std::sort(p.casters.begin(),p.casters.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    std::vector<unsigned> masks;masks.reserve(p.casters.size());
    std::array<std::uint32_t,6> counts{};
    std::uint64_t total=0;
    for(std::size_t i=0;i<p.casters.size();++i){
        if(i&&p.casters[i-1].id==p.casters[i].id)return false;
        const unsigned m=faceMask(d,p.casters[i].bounds);masks.push_back(m);
        for(unsigned f=0;f<6;++f)if(m&(1u<<f)){++counts[f];++total;}
        if(total>d.maxReferences)return false;
    }
    for(unsigned f=0;f<6;++f)p.offsets[f+1]=p.offsets[f]+counts[f];
    p.indices.resize(static_cast<std::size_t>(total));auto cursor=p.offsets;
    for(std::uint32_t i=0;i<masks.size();++i)for(unsigned f=0;f<6;++f)
        if(masks[i]&(1u<<f))p.indices[cursor[f]++]=i;
    output=std::move(p);return true;
}
std::span<const std::uint32_t> PointShadowFaceCastersV1(const PointShadowPlanV1& p,unsigned f) noexcept{
    if(f>=6||p.offsets[f]>p.offsets[f+1]||p.offsets[f+1]>p.indices.size())return {};
    return std::span<const std::uint32_t>(p.indices).subspan(p.offsets[f],p.offsets[f+1]-p.offsets[f]);
}
namespace {
using D3=std::array<double,3>;
struct FaceBasis {D3 right,up,forward;};
// right cross up = forward; V is down in the normalized sampling contract.
constexpr FaceBasis bases[6]{
    {{0,0,-1},{0,1,0},{1,0,0}}, {{0,0,1},{0,1,0},{-1,0,0}},
    {{1,0,0},{0,0,-1},{0,1,0}}, {{1,0,0},{0,0,1},{0,-1,0}},
    {{1,0,0},{0,1,0},{0,0,1}}, {{-1,0,0},{0,1,0},{0,0,-1}}
};
double dot3(const D3& a,const D3& b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
D3 relative(const PointShadowDescV1& d,const Float3& p){
    return {double(p[0])-d.position[0],double(p[1])-d.position[1],double(p[2])-d.position[2]};
}
double guardSlope(const PointShadowDescV1& d){return 1.0+2.0*d.guardTexels/d.faceTexels;}
}
bool PointShadowFaceMatrixV1(const PointShadowDescV1& d,unsigned f,std::array<double,16>& out) noexcept{
    if(!valid(d)||f>=6)return false;
    const auto& b=bases[f];const double n=d.nearPlane,F=d.radius,g=guardSlope(d);
    const double A=F/(F-n),B=-n*A;
    std::array<double,16> m{};
    const D3 eye{d.position[0],d.position[1],d.position[2]};
    for(unsigned j=0;j<3;++j){m[j*4]=b.right[j]/g;m[j*4+1]=b.up[j]/g;m[j*4+2]=A*b.forward[j];m[j*4+3]=b.forward[j];}
    m[12]=-dot3(eye,b.right)/g;m[13]=-dot3(eye,b.up)/g;
    m[14]=B-A*dot3(eye,b.forward);m[15]=-dot3(eye,b.forward);
    out=m;return true;
}
bool ProjectPointShadowFaceV1(const PointShadowDescV1& d,unsigned f,const Float3& p,PointShadowProjectionV1& out) noexcept{
    if(!valid(d)||f>=6||!finite(p))return false;
    const auto q=relative(d,p);const auto& b=bases[f];const double n=d.nearPlane,F=d.radius;
    const double z=dot3(q,b.forward),r2=dot3(q,q);
    if(z<n||z>F||r2>F*F)return false;
    const double w=z*guardSlope(d),x=dot3(q,b.right),y=dot3(q,b.up);
    if(std::abs(x)>w||std::abs(y)>w)return false;
    const double depth=std::clamp((F/(F-n))*(1.0-n/z),0.0,1.0);
    out={f,.5*(1+x/w),.5*(1-y/w),depth,z};return true;
}
bool ProjectPointShadowReceiverV1(const PointShadowDescV1& d,const Float3& p,PointShadowProjectionV1& out) noexcept{
    if(!valid(d)||!finite(p))return false;
    const auto q=relative(d,p);
    unsigned k=0;if(std::abs(q[1])>std::abs(q[k]))k=1;if(std::abs(q[2])>std::abs(q[k]))k=2;
    return ProjectPointShadowFaceV1(d,2*k+(q[k]<0?1u:0u),p,out);
}
bool DecodePointShadowDepthV1(const PointShadowDescV1& d,double depth,double& out) noexcept{
    if(!valid(d)||!std::isfinite(depth)||depth<0||depth>1)return false;
    const double n=d.nearPlane,F=d.radius;
    // Algebraically equivalent to n*F/(F-depth*(F-n)), but stable at depth=1.
    out=n*F/((1.0-depth)*F+depth*n);return true;
}
bool MatchPointShadowFacesV1(const PointShadowPlanV1& a,const PointShadowPlanV1& b,std::array<bool,6>& reusable) noexcept{
    std::array<bool,6> next{};
    if(!valid(a.desc)||!valid(b.desc))return false;
    const auto wellFormed=[](const PointShadowPlanV1& p){
        if(p.offsets[0]!=0||p.offsets[6]!=p.indices.size())return false;
        for(unsigned f=0;f<6;++f)if(p.offsets[f]>p.offsets[f+1])return false;
        for(auto i:p.indices)if(i>=p.casters.size())return false;
        return true;
    };
    if(!wellFormed(a)||!wellFormed(b))return false;
    const auto& x=a.desc;const auto& y=b.desc;
    if(x.lightId==y.lightId&&x.position==y.position&&x.radius==y.radius&&x.nearPlane==y.nearPlane
        &&x.faceTexels==y.faceTexels&&x.guardTexels==y.guardTexels&&x.rasterRevision==y.rasterRevision){
        for(unsigned f=0;f<6;++f){
            const auto u=PointShadowFaceCastersV1(a,f),v=PointShadowFaceCastersV1(b,f);
            next[f]=u.size()==v.size();
            for(std::size_t i=0;next[f]&&i<u.size();++i)next[f]=a.casters[u[i]]==b.casters[v[i]];
        }
    }
    reusable=next;return true;
}
namespace {
bool layoutValid(const PointShadowAtlasLayoutV1& l){
    return l.tileExtent>=16&&l.width&&l.height&&l.width<=16384&&l.height<=16384
        &&l.width%l.tileExtent==0&&l.height%l.tileExtent==0
        &&l.capacity>0&&l.capacity<=4096
        &&std::uint64_t(l.width/l.tileExtent)*(l.height/l.tileExtent)==l.capacity
        &&l.payloadBytes==std::uint64_t(l.width)*l.height*4;
}
bool requestValid(const PointShadowFaceRequestV1& r){return r.lightId&&r.depthRevision&&r.face<6;}
bool sameKey(const PointShadowFaceRequestV1& a,const PointShadowFaceRequestV1& b){return a.lightId==b.lightId&&a.face==b.face;}
}
bool BuildPointShadowAtlasLayoutV1(const PointShadowAtlasDescV1& d,PointShadowAtlasLayoutV1& out) noexcept{
    if(d.faceTexels<16||d.faceTexels>4096||d.guardTexels>d.faceTexels/4
        ||!d.columns||!d.rows||!d.maxExtent||d.maxExtent>16384)return false;
    const std::uint64_t tile=std::uint64_t(d.faceTexels)+2*d.guardTexels;
    const std::uint64_t w=tile*d.columns,h=tile*d.rows,cap=std::uint64_t(d.columns)*d.rows;
    if(w>d.maxExtent||h>d.maxExtent||cap>4096)return false;
    const auto bytes=w*h*4;
    if(bytes>d.maxPayloadBytes)return false;
    out={std::uint32_t(tile),std::uint32_t(w),std::uint32_t(h),std::uint32_t(cap),bytes};return true;
}
bool PointShadowAtlasTileV1(const PointShadowAtlasLayoutV1& l,std::uint32_t slot,PointShadowTileV1& out) noexcept{
    if(!layoutValid(l)||slot>=l.capacity)return false;
    const auto cols=l.width/l.tileExtent;
    out={(slot%cols)*l.tileExtent,(slot/cols)*l.tileExtent,l.tileExtent};return true;
}
bool InitPointShadowAtlasV1(const PointShadowAtlasDescV1& d,std::uint64_t epoch,PointShadowAtlasStateV1& out){
    PointShadowAtlasStateV1 s;
    if(!epoch||!BuildPointShadowAtlasLayoutV1(d,s.layout))return false;
    s.atlasEpoch=epoch;s.slots.resize(s.layout.capacity);out=std::move(s);return true;
}
bool IsPointShadowSlotCurrentV1(const PointShadowAtlasStateV1& s,const PointShadowSlotHandleV1& h) noexcept{
    return h.atlasEpoch&&h.atlasEpoch==s.atlasEpoch&&h.generation&&h.slot<s.slots.size()
        &&s.slots[h.slot].generation==h.generation&&requestValid(s.slots[h.slot].content);
}
bool PlanPointShadowAtlasSubmissionV1(const PointShadowAtlasStateV1& current,
    std::span<const PointShadowFaceRequestV1> requests,std::uint64_t completed,
    std::uint64_t submit,PointShadowAtlasStateV1& candidate,
    std::vector<PointShadowAtlasAssignmentV1>& assignments){
    if(!current.atlasEpoch||!layoutValid(current.layout)||current.slots.size()!=current.layout.capacity
        ||completed<current.completedFence||submit<=completed||submit<=current.lastSubmitFence
        ||requests.size()>current.slots.size())return false;
    for(const auto& s:current.slots){
        if(s.lastUseFence>current.lastSubmitFence)return false;
        if(s.generation?(!requestValid(s.content)||!s.lastUseFence):(s.content.lightId||s.lastUseFence))return false;
    }
    for(std::size_t i=0;i<requests.size();++i){
        if(!requestValid(requests[i]))return false;
        for(std::size_t j=0;j<i;++j)if(sameKey(requests[i],requests[j]))return false;
    }
    auto next=current;
    std::vector<PointShadowAtlasAssignmentV1> result(requests.size());
    std::vector<bool> pinned(current.slots.size(),false);
    // Reserve all clean hits before choosing victims, independent of input ordering.
    for(std::size_t i=0;i<requests.size();++i){
        const auto& r=requests[i];
        for(std::uint32_t k=0;k<next.slots.size();++k){
            const auto& s=next.slots[k];
            if(s.generation&&sameKey(s.content,r)&&s.content.depthRevision==r.depthRevision){
                pinned[k]=true;result[i]={{next.atlasEpoch,s.generation,k},false};break;
            }
        }
    }
    for(std::size_t i=0;i<requests.size();++i){
        if(result[i].handle.generation)continue;
        std::uint32_t best=UINT32_MAX;
        for(std::uint32_t k=0;k<next.slots.size();++k){
            const auto& s=next.slots[k];
            if(pinned[k]||s.lastUseFence>completed||s.generation==UINT64_MAX)continue;
            if(best==UINT32_MAX||s.lastUseFence<next.slots[best].lastUseFence)best=k;
        }
        if(best==UINT32_MAX)return false;
        auto& s=next.slots[best];++s.generation;s.content=requests[i];pinned[best]=true;
        result[i]={{next.atlasEpoch,s.generation,best},true};
    }
    for(const auto& a:result)next.slots[a.handle.slot].lastUseFence=submit;
    next.completedFence=completed;next.lastSubmitFence=submit;
    candidate=std::move(next);assignments=std::move(result);return true;
}
bool PackPointShadowReceiverTableV1(const PointShadowDescV1& d,const PointShadowAtlasStateV1& s,
    std::span<const PointShadowFaceRequestV1> req,std::span<const PointShadowAtlasAssignmentV1> as,
    float bias,PointShadowReceiverTableV1& out) noexcept{
    if(!valid(d)||!layoutValid(s.layout)||s.slots.size()!=s.layout.capacity||req.size()!=as.size()
        ||s.layout.tileExtent!=d.faceTexels+2*d.guardTexels||!std::isfinite(bias)||bias<0||bias>.01f)return false;
    PointShadowReceiverTableV1 t{};
    t.lightRadius={d.position[0],d.position[1],d.position[2],d.radius};
    t.projection={d.nearPlane,float(guardSlope(d)),bias,0};
    t.layout={s.layout.tileExtent,s.layout.width/s.layout.tileExtent,s.layout.capacity,0};
    t.slots.fill(UINT32_MAX);
    for(std::size_t i=0;i<req.size();++i){
        const auto& r=req[i];if(r.lightId!=d.lightId)continue;
        const auto& h=as[i].handle;
        if(!requestValid(r)||t.slots[r.face]!=UINT32_MAX||!IsPointShadowSlotCurrentV1(s,h))return false;
        const auto& c=s.slots[h.slot].content;
        if(!sameKey(c,r)||c.depthRevision!=r.depthRevision)return false;
        t.slots[r.face]=h.slot;
    }
    out=t;return true;
}
}
