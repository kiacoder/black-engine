#include "black_horizon_gi_probes.h"
#include "black_horizon_gi_diagnostics.h"
#include <algorithm>
#include <cmath>
#include <utility>
#include <bit>
namespace black::horizon {
namespace {
using V=GiVec3V1;
constexpr std::array<V,6> axes{{{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}}};
bool finite(V v){return std::all_of(v.begin(),v.end(),[](double x){return std::isfinite(x)&&std::abs(x)<=1e8;});}
V add(V a,V b){return {a[0]+b[0],a[1]+b[1],a[2]+b[2]};}
V sub(V a,V b){return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};}
V scale(V a,double w){return {a[0]*w,a[1]*w,a[2]*w};}
double len(V a){return std::sqrt(a[0]*a[0]+a[1]*a[1]+a[2]*a[2]);}
void accumulate(GiProbeLobeV1& a,const GiProbeLobeV1& b,double w){
    a.reflected=add(a.reflected,scale(b.reflected,w));
    a.emissive=add(a.emissive,scale(b.emissive,w));
    a.environment=add(a.environment,scale(b.environment,w));
}
V position(const GiProbeGridDescV1& d,unsigned x,unsigned y,unsigned z){
    return {d.origin[0]+d.spacing[0]*x,d.origin[1]+d.spacing[1]*y,d.origin[2]+d.spacing[2]*z};
}
}
bool PackGiGpuProbeReceiversV1(const GiProbeGridDescV1& d,
    std::span<const GiGpuProbeReceiverV1> queries,std::uint32_t maxNodes,
    std::uint32_t maxTriangles,std::vector<std::uint32_t>& out) noexcept{
    auto bounded=[](V v){return finite(v)&&std::all_of(v.begin(),v.end(),[](double x){return std::abs(x)<=1e5;});};
    if(!bounded(d.origin)||!bounded(d.spacing)||!std::isfinite(d.rayBias)||d.rayBias<1e-5||d.rayBias>.1||
        queries.empty()||queries.size()>65536||!maxNodes||maxNodes>65536||!maxTriangles||maxTriangles>65536)return false;
    unsigned count=1;
    for(unsigned a=0;a<3;++a){
        if(d.dimensions[a]<2||d.dimensions[a]>16||d.spacing[a]<8*d.rayBias||
            std::abs(d.origin[a]+d.spacing[a]*(d.dimensions[a]-1))>1e5)return false;
        count*=d.dimensions[a];
    }
    if(count>512)return false;
    try{
        std::vector<std::uint32_t> words(16+queries.size()*12,0);
        words[0]=std::uint32_t(queries.size());words[1]=maxNodes;words[2]=maxTriangles;words[3]=count;
        auto bits=[](double x){return std::bit_cast<std::uint32_t>(float(x));};
        auto put=[&](unsigned i,V v){for(unsigned a=0;a<3;++a)words[i+a]=bits(v[a]);};
        put(4,d.origin);words[7]=bits(d.rayBias);put(8,d.spacing);
        for(unsigned a=0;a<3;++a)words[12+a]=d.dimensions[a];
        for(unsigned i=0;i<queries.size();++i){
            const auto& r=queries[i];const auto& q=r.query;
            if(!bounded(q.position)||!finite(q.normal)||len(q.normal)<1e-12||
                !finite(r.baseColor)||!std::all_of(r.baseColor.begin(),r.baseColor.end(),[](double x){return x>=0&&x<=1;})||
                !std::isfinite(r.metallic)||r.metallic<0||r.metallic>1)return false;
            unsigned p=16+i*12;put(p,q.position);words[p+3]=q.visibility?1u:0u;
            put(p+4,scale(q.normal,1/len(q.normal)));words[p+7]=bits(r.metallic);put(p+8,r.baseColor);
        }
        out=std::move(words);return true;
    }catch(...){ReportGiCaughtExceptionV1("probes", __func__);return false;}
}
bool GiProbeFieldV1::Bake(const GiProbeGridDescV1& d,std::span<const GiTriangleV1> triangles,
    std::span<const GiPointLightV1> lights,GiProbeBakeStatsV1& out) noexcept{
    if(!finite(d.origin)||!finite(d.spacing)||!finite(d.environmentRadiance)||
        !std::isfinite(d.rayBias)||d.rayBias<1e-9||d.rayBias>.1||
        !std::isfinite(d.maxDistance)||d.maxDistance<=d.rayBias||d.maxDistance>1e6||
        d.samplesPerLobe<16||d.samplesPerLobe>1024||triangles.size()>4096||lights.size()>64||
        !d.maxTriangleTests||d.maxTriangleTests>128ull*1024*1024||
        !d.maxNodeTests||d.maxNodeTests>256ull*1024*1024)return false;
    unsigned count=1;
    for(unsigned a=0;a<3;++a){
        if(d.dimensions[a]<2||d.dimensions[a]>16||d.spacing[a]<8*d.rayBias||
            d.spacing[a]>1e5||std::abs(d.origin[a]+d.spacing[a]*(d.dimensions[a]-1))>1e8)return false;
        count*=d.dimensions[a];
    }
    if(count>512)return false;
    try{
        GiProbeFieldV1 next;next.desc_=d;
        if(!next.bvh_.Build(triangles))return false;
        next.probes_.resize(count);GiProbeBakeStatsV1 stats{};
        GiReferenceDescV1 ref;ref.rayBias=d.rayBias;ref.maxDistance=d.maxDistance;
        ref.environmentRadiance=d.environmentRadiance;ref.samples=d.samplesPerLobe;
        unsigned i=0;
        for(unsigned z=0;z<d.dimensions[2];++z)for(unsigned y=0;y<d.dimensions[1];++y)for(unsigned x=0;x<d.dimensions[0];++x,++i){
            ref.position=position(d,x,y,z);
            for(unsigned f=0;f<6;++f){
                ref.normal=axes[f];
                ref.maxTriangleTests=d.maxTriangleTests-stats.triangleTests;
                ref.maxNodeTests=d.maxNodeTests-stats.nodeTests;
                GiReferenceResultV1 result{};
                if(!EvaluateGiReferenceWithBvhV1(ref,next.bvh_,lights,result))return false;
                stats.triangleTests+=result.triangleTests;stats.nodeTests+=result.nodeTests;
                stats.primarySamples+=ref.samples;
                next.probes_[i].lobes[f]={result.reflectedIrradiance,result.emissiveIrradiance,result.environmentIrradiance};
            }
        }
        *this=std::move(next);out=stats;return true;
    }catch(...){ReportGiCaughtExceptionV1("probes", __func__);return false;}
}
bool GiProbeFieldV1::Sample(const GiProbeQueryV1& q,GiProbeSampleV1& out) const noexcept{
    if(probes_.empty()||!finite(q.position)||!finite(q.normal)||len(q.normal)<1e-12||
        q.maxTriangleTests>128ull*1024*1024||q.maxNodeTests>256ull*1024*1024)return false;
    const V n=scale(q.normal,1/len(q.normal));const auto& d=desc_;
    unsigned base[3]{};double f[3]{};
    for(unsigned a=0;a<3;++a){
        const double u=(q.position[a]-d.origin[a])/d.spacing[a];
        if(u<0||u>d.dimensions[a]-1)return false; // no extrapolation
        base[a]=std::min(unsigned(u),d.dimensions[a]-2);f[a]=u-base[a];
    }
    GiProbeSampleV1 result{};
    const V rayOrigin=add(q.position,scale(n,d.rayBias));
    for(unsigned k=0;k<8;++k){
        unsigned x=base[0]+(k&1),y=base[1]+((k>>1)&1),z=base[2]+((k>>2)&1);
        const double w=(k&1?f[0]:1-f[0])*(k&2?f[1]:1-f[1])*(k&4?f[2]:1-f[2]);
        if(w<=0)continue;
        if(q.visibility){
            const V delta=sub(position(d,x,y,z),rayOrigin);const double distance=len(delta);
            if(distance>d.rayBias){
                GiRayHitV1 hit{};
                if(!bvh_.Trace({rayOrigin,scale(delta,1/distance),0,distance,UINT32_MAX},
                    q.maxTriangleTests,q.maxNodeTests,result.work,hit))return false;
                if(hit.triangle!=UINT32_MAX){++result.blocked;continue;}
            }
        }
        const auto& probe=probes_[(z*d.dimensions[1]+y)*d.dimensions[0]+x];
        // Squared normal-component weights preserve constants, nonnegativity,
        // and exact axis samples; not an exact arbitrary-direction convolution.
        for(unsigned a=0;a<3;++a)accumulate(result.irradiance,probe.lobes[a*2+(n[a]<0)],w*n[a]*n[a]);
        result.coverage+=w;++result.accepted;
    }
    if(result.coverage>0){
        const double inv=1/result.coverage;
        result.irradiance.reflected=scale(result.irradiance.reflected,inv);
        result.irradiance.emissive=scale(result.irradiance.emissive,inv);
        result.irradiance.environment=scale(result.irradiance.environment,inv);
    }
    // No visible probe => zero confidence and zero energy, never unoccluded fallback.
    out=result;return true;
}
}
