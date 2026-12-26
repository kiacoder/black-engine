#include "black_horizon_gi_reference.h"
#include "black_horizon_gi_diagnostics.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <limits>
#include <numeric>
#include <bit>
#include <utility>
namespace black::horizon {
namespace {
using V=GiVec3V1;
V add(V a,V b){return {a[0]+b[0],a[1]+b[1],a[2]+b[2]};}
V sub(V a,V b){return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};}
V mul(V a,double b){return {a[0]*b,a[1]*b,a[2]*b};}
V product(V a,V b){return {a[0]*b[0],a[1]*b[1],a[2]*b[2]};}
double dot(V a,V b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
V cross(V a,V b){return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}
bool finite(V a){return std::all_of(a.begin(),a.end(),[](double v){return std::isfinite(v)&&std::abs(v)<=1e8;});}
bool rgb(V a,double limit){return finite(a)&&std::all_of(a.begin(),a.end(),[&](double v){return v>=0&&v<=limit;});}
V unit(V a){const auto n=std::sqrt(dot(a,a));return n>1e-15?mul(a,1/n):V{};}
double radical(std::uint32_t x){
    x=(x<<16)|(x>>16);x=((x&0x55555555u)<<1)|((x&0xaaaaaaaau)>>1);
    x=((x&0x33333333u)<<2)|((x&0xccccccccu)>>2);
    x=((x&0x0f0f0f0fu)<<4)|((x&0xf0f0f0f0u)>>4);
    x=((x&0x00ff00ffu)<<8)|((x&0xff00ff00u)>>8);
    return double(x)/4294967296.0;
}
bool intersect(const GiTriangleV1& t,V o,V d,double minT,double maxT,double& distance){
    const V e1=sub(t.b,t.a),e2=sub(t.c,t.a),p=cross(d,e2);
    const double det=dot(e1,p);
    if(std::abs(det)<1e-14*std::sqrt(dot(e1,e1)*dot(e2,e2)))return false;
    if(det==0)return false;
    const auto s=sub(o,t.a);const double u=dot(s,p)/det;if(u<0||u>1)return false;
    const auto q=cross(s,e1);const double v=dot(d,q)/det;if(v<0||u+v>1)return false;
    const double a=dot(e2,q)/det;if(a<minT||a>=maxT)return false;
    distance=a;return true;
}
}
bool GiBvhV1::Build(std::span<const GiTriangleV1> input) noexcept{return BuildImpl(input,false);}
bool GiBvhV1::BuildPrecomputedV1(std::span<const GiTriangleV1> input) noexcept{return BuildImpl(input,true);}
bool GiBvhV1::BuildImpl(std::span<const GiTriangleV1> input,bool precompute) noexcept{
    if(input.size()>1048576)return false;
    try{
        GiBvhV1 next;
        for(const auto& t:input){
            if(!finite(t.a)||!finite(t.b)||!finite(t.c)||!rgb(t.albedo,1)||!rgb(t.emission,1e6))return false;
            const V n=unit(cross(sub(t.b,t.a),sub(t.c,t.a)));if(dot(n,n)<.5)return false;
        }
        next.triangles_.assign(input.begin(),input.end());
        next.order_.resize(input.size());std::iota(next.order_.begin(),next.order_.end(),0u);
        if(!input.empty()){
            next.nodes_.reserve(input.size());
            if(precompute){
                std::vector<BuildPrimitive> prim(input.size());
                for(std::size_t i=0;i<input.size();++i)for(unsigned a=0;a<3;++a){
                    const auto& t=input[i];
                    prim[i].lo[a]=std::min({t.a[a],t.b[a],t.c[a]});
                    prim[i].hi[a]=std::max({t.a[a],t.b[a],t.c[a]});
                    prim[i].center[a]=(t.a[a]+t.b[a]+t.c[a])/3;
                }
                next.BuildNodePrecomputed(0,std::uint32_t(input.size()),prim);
            }else next.BuildNode(0,std::uint32_t(input.size()));
        }
        next.buildCost_=SurfaceCost(next.nodes_);
        *this=std::move(next);return true;
    }catch(...){ReportGiCaughtExceptionV1("reference", __func__);return false;}
}
double GiBvhV1::SurfaceCost(std::span<const Node> nodes) noexcept{
    double sum=0;
    for(const auto& n:nodes){
        const auto d=sub(n.hi,n.lo);
        sum+=2*(d[0]*d[1]+d[1]*d[2]+d[2]*d[0])*(n.count?n.count:1u);
    }
    return sum;
}
bool GiBvhV1::Refit(std::span<const GiTriangleV1> input,double maxRatio) noexcept{
    if(input.size()!=triangles_.size()||!std::isfinite(maxRatio)||maxRatio<1)return false;
    if(input.empty())return true;
    try{
        for(const auto& t:input){
            if(!finite(t.a)||!finite(t.b)||!finite(t.c)||!rgb(t.albedo,1)||!rgb(t.emission,1e6))return false;
            const auto n=unit(cross(sub(t.b,t.a),sub(t.c,t.a)));
            if(dot(n,n)<.5)return false;
        }
        auto next=nodes_;
        // BuildNode emits preorder nodes: every child follows its parent.
        for(std::size_t i=next.size();i-- > 0;){
            auto& n=next[i];
            n.lo.fill(std::numeric_limits<double>::infinity());n.hi.fill(-std::numeric_limits<double>::infinity());
            for(unsigned a=0;a<3;++a){
                if(n.count){
                    for(unsigned j=n.first;j<n.first+n.count;++j){
                        const auto& t=input[order_[j]];
                        n.lo[a]=std::min({n.lo[a],t.a[a],t.b[a],t.c[a]});
                        n.hi[a]=std::max({n.hi[a],t.a[a],t.b[a],t.c[a]});
                    }
                }else{
                    n.lo[a]=std::min(next[n.left].lo[a],next[n.right].lo[a]);
                    n.hi[a]=std::max(next[n.left].hi[a],next[n.right].hi[a]);
                }
                const double pad=64*std::numeric_limits<double>::epsilon()*std::max({1.0,std::abs(n.lo[a]),std::abs(n.hi[a])});
                n.lo[a]-=pad;n.hi[a]+=pad;
            }
        }
        const double cost=SurfaceCost(next),ratio=cost/(std::max)(buildCost_,1e-30);
        if(!std::isfinite(ratio)||ratio>maxRatio)return false;
        std::vector<GiTriangleV1> replacement(input.begin(),input.end());
        nodes_=std::move(next);triangles_=std::move(replacement);refitCostRatio_=ratio;
        return true;
    }catch(...){ReportGiCaughtExceptionV1("reference", __func__);return false;}
}
std::uint32_t GiBvhV1::BuildNode(std::uint32_t first,std::uint32_t count){
    Node node{};node.first=first;node.count=count;
    node.lo.fill(std::numeric_limits<double>::infinity());node.hi.fill(-std::numeric_limits<double>::infinity());
    V cl=node.lo,ch=node.hi;
    auto center=[&](std::uint32_t i,unsigned a){const auto& t=triangles_[i];return (t.a[a]+t.b[a]+t.c[a])/3;};
    for(unsigned i=first;i<first+count;++i){
        const auto& t=triangles_[order_[i]];
        for(unsigned a=0;a<3;++a){
            node.lo[a]=std::min({node.lo[a],t.a[a],t.b[a],t.c[a]});
            node.hi[a]=std::max({node.hi[a],t.a[a],t.b[a],t.c[a]});
            const double c=center(order_[i],a);cl[a]=std::min(cl[a],c);ch[a]=std::max(ch[a],c);
        }
    }
    for(unsigned a=0;a<3;++a){
        const double pad=64*std::numeric_limits<double>::epsilon()*std::max({1.0,std::abs(node.lo[a]),std::abs(node.hi[a])});
        node.lo[a]-=pad;node.hi[a]+=pad;
    }
    const auto index=std::uint32_t(nodes_.size());nodes_.push_back(node);
    if(count<=4)return index;
    unsigned axis=0;for(unsigned a=1;a<3;++a)if(ch[a]-cl[a]>ch[axis]-cl[axis])axis=a;
    const auto middle=first+count/2;
    std::nth_element(order_.begin()+first,order_.begin()+middle,order_.begin()+first+count,
        [&](auto a,auto b){const double x=center(a,axis),y=center(b,axis);return x==y?a<b:x<y;});
    const auto left=BuildNode(first,count/2),right=BuildNode(middle,count-count/2);
    nodes_[index].count=0;nodes_[index].left=left;nodes_[index].right=right;return index;
}
std::uint32_t GiBvhV1::BuildNodePrecomputed(std::uint32_t first,std::uint32_t count,
    std::span<const BuildPrimitive> prim){
    Node node{};node.first=first;node.count=count;
    node.lo.fill(std::numeric_limits<double>::infinity());node.hi.fill(-std::numeric_limits<double>::infinity());
    V cl=node.lo,ch=node.hi;
    for(unsigned i=first;i<first+count;++i){
        const auto& t=prim[order_[i]];
        for(unsigned a=0;a<3;++a){
            node.lo[a]=std::min(node.lo[a],t.lo[a]);node.hi[a]=std::max(node.hi[a],t.hi[a]);
            cl[a]=std::min(cl[a],t.center[a]);ch[a]=std::max(ch[a],t.center[a]);
        }
    }
    for(unsigned a=0;a<3;++a){
        const double pad=64*std::numeric_limits<double>::epsilon()*std::max({1.0,std::abs(node.lo[a]),std::abs(node.hi[a])});
        node.lo[a]-=pad;node.hi[a]+=pad;
    }
    const auto index=std::uint32_t(nodes_.size());nodes_.push_back(node);
    if(count<=4)return index;
    unsigned axis=0;for(unsigned a=1;a<3;++a)if(ch[a]-cl[a]>ch[axis]-cl[axis])axis=a;
    const auto middle=first+count/2;
    std::nth_element(order_.begin()+first,order_.begin()+middle,order_.begin()+first+count,
        [&](auto a,auto b){const double x=prim[a].center[axis],y=prim[b].center[axis];return x==y?a<b:x<y;});
    const auto left=BuildNodePrecomputed(first,count/2,prim),right=BuildNodePrecomputed(middle,count-count/2,prim);
    nodes_[index].count=0;nodes_[index].left=left;nodes_[index].right=right;return index;
}
bool GiBvhV1::PackGpuTraceV1(std::vector<std::uint32_t>& out) const noexcept{
    try{
        constexpr std::uint32_t stride=12;
        const auto n=std::uint32_t(nodes_.size()),t=std::uint32_t(triangles_.size());
        const auto base=4+n*stride;
        std::vector<std::uint32_t> words(base+t*stride,0);
        words[0]=n;words[1]=t;words[2]=base;words[3]=1;
        auto bits=[](float x){return std::bit_cast<std::uint32_t>(x);};
        auto packNode=[&](auto&& self,std::uint32_t i,std::uint32_t escape)->void{
            const auto& v=nodes_[i];const auto p=4+i*stride;
            for(unsigned a=0;a<3;++a){
                const float lo=float(v.lo[a]),hi=float(v.hi[a]);
                const float pad=1e-5f+8*std::numeric_limits<float>::epsilon()*std::max({1.f,std::abs(lo),std::abs(hi)});
                words[p+a]=bits(std::nextafter(lo-pad,-std::numeric_limits<float>::infinity()));
                words[p+4+a]=bits(std::nextafter(hi+pad,std::numeric_limits<float>::infinity()));
            }
            words[p+3]=v.first;words[p+7]=v.count;words[p+8]=escape;
            if(!v.count){self(self,v.left,v.right);self(self,v.right,escape);}
        };
        if(n)packNode(packNode,0,n);
        for(unsigned i=0;i<t;++i){
            const auto id=order_[i];const auto& tri=triangles_[id];
            const auto p=base+i*stride;
            V quantized[3]{};const V verts[]={tri.a,tri.b,tri.c};
            for(unsigned j=0;j<3;++j)for(unsigned a=0;a<3;++a){
                if(std::abs(verts[j][a])>1e5)return false;
                const float x=float(verts[j][a]);quantized[j][a]=x;words[p+j*4+a]=bits(x);
            }
            const V normal=cross(sub(quantized[1],quantized[0]),sub(quantized[2],quantized[0]));
            if(dot(normal,normal)<1e-20)return false;
            words[p+3]=id;
        }
        out=std::move(words);return true;
    }catch(...){ReportGiCaughtExceptionV1("reference", __func__);return false;}
}
bool GiBvhV1::Trace(const GiRayV1& ray,std::uint64_t maxTriangles,std::uint64_t maxNodes,
    GiRayWorkV1& work,GiRayHitV1& out) const noexcept{
    if(!finite(ray.origin)||!finite(ray.direction)||!std::isfinite(ray.minT)||!std::isfinite(ray.maxT)||
        ray.minT<0||ray.maxT<=ray.minT||ray.maxT>1e9||dot(ray.direction,ray.direction)<1e-30||
        work.triangles>maxTriangles||work.nodes>maxNodes)return false;
    GiRayWorkV1 w=work;GiRayHitV1 result{UINT32_MAX,ray.maxT};
    struct Entry{std::uint32_t index;double nearT;};std::array<Entry,64> stack{};unsigned top=0;
    auto bounds=[&](std::uint32_t i,double& entry,bool& hit){
        if(w.nodes>=maxNodes)return false;
        ++w.nodes;const auto& n=nodes_[i];double lo=ray.minT,hi=result.distance;
        for(unsigned a=0;a<3;++a){
            const double o=ray.origin[a],d=ray.direction[a];
            // Extra origin-relative slack covers subtraction at large coordinates.
            const double pad=64*std::numeric_limits<double>::epsilon()*std::max(1.0,std::abs(o));
            const double a0=n.lo[a]-pad,a1=n.hi[a]+pad;
            if(d==0){if(o<a0||o>a1){hit=false;return true;}continue;}
            double t0=(a0-o)/d,t1=(a1-o)/d;if(t0>t1)std::swap(t0,t1);
            t0=std::nextafter(t0,-std::numeric_limits<double>::infinity());
            t1=std::nextafter(t1,std::numeric_limits<double>::infinity());
            lo=std::max(lo,t0);hi=std::min(hi,t1);if(lo>hi){hit=false;return true;}
        }
        hit=true;entry=lo;return true;
    };
    if(!nodes_.empty()){
        double t;bool hit;if(!bounds(0,t,hit))return false;if(hit)stack[top++]={0,t};
    }
    while(top){
        const auto e=stack[--top];if(e.nearT>result.distance)continue;
        const auto& node=nodes_[e.index];
        if(node.count){
            for(unsigned j=0;j<node.count;++j){
                const auto i=order_[node.first+j];if(i==ray.skip)continue;
                if(w.triangles>=maxTriangles)return false;
                ++w.triangles;double t;
                const double limit=result.triangle==UINT32_MAX?ray.maxT:std::nextafter(result.distance,std::numeric_limits<double>::infinity());
                if(intersect(triangles_[i],ray.origin,ray.direction,ray.minT,limit,t)&&
                    (t<result.distance||(t==result.distance&&i<result.triangle))){result={i,t};}
            }
        }else{
            double a=0,b=0;bool ah=false,bh=false;
            if(!bounds(node.left,a,ah)||!bounds(node.right,b,bh))return false;
            if(top+unsigned(ah)+unsigned(bh)>stack.size())return false;
            if(ah&&bh){if(a<=b){stack[top++]={node.right,b};stack[top++]={node.left,a};}
                else{stack[top++]={node.left,a};stack[top++]={node.right,b};}}
            else if(ah)stack[top++]={node.left,a};else if(bh)stack[top++]={node.right,b};
        }
    }
    work=w;out=result;return true;
}
static bool evaluateReference(const GiReferenceDescV1& d,std::span<const GiTriangleV1> triangles,
    std::span<const GiPointLightV1> lights,GiReferenceResultV1& out,const GiBvhV1* shared) noexcept{
    if(!finite(d.position)||!finite(d.normal)||!rgb(d.environmentRadiance,1e6)||
        !std::isfinite(d.rayBias)||d.rayBias<1e-9||d.rayBias>.1||
        !std::isfinite(d.maxDistance)||d.maxDistance<=d.rayBias||d.maxDistance>1e6||
        !d.diffuseBounces||d.diffuseBounces>4||
        !d.samples||d.samples>8192||triangles.size()>4096||lights.size()>64||
        !d.maxTriangleTests||d.maxTriangleTests>128ull*1024*1024)return false;
    const V n=unit(d.normal);if(dot(n,n)<.5)return false;
    for(const auto& t:triangles)if(!finite(t.a)||!finite(t.b)||!finite(t.c)||
        !rgb(t.albedo,1)||!rgb(t.emission,1e6)||dot(unit(cross(sub(t.b,t.a),sub(t.c,t.a))),unit(cross(sub(t.b,t.a),sub(t.c,t.a))))<.5)return false;
    for(const auto& l:lights)if(!finite(l.position)||!rgb(l.intensity,1e6)||!std::isfinite(l.radius)||l.radius<0||l.radius>1e5)return false;
    GiBvhV1 bvh;
    if((shared||d.useBvh)&&(!d.maxNodeTests||d.maxNodeTests>256ull*1024*1024))return false;
    if(!shared&&d.useBvh){if(!bvh.Build(triangles))return false;shared=&bvh;}
    GiReferenceResultV1 r{};
    const V tangent=unit(cross(std::abs(n[1])<.9?V{0,1,0}:V{1,0,0},n)),bitangent=cross(n,tangent);
    const V origin=add(d.position,mul(n,d.rayBias));
    auto trace=[&](V o,V dir,double maxT,std::size_t skip,std::size_t& hit,double& distance){
        hit=triangles.size();distance=maxT;
        if(shared){
            GiRayWorkV1 w{r.triangleTests,r.nodeTests};GiRayHitV1 h;
            if(!shared->Trace({o,dir,d.rayBias,maxT,skip<triangles.size()?std::uint32_t(skip):UINT32_MAX},
                d.maxTriangleTests,d.maxNodeTests,w,h))return false;
            r.triangleTests=w.triangles;r.nodeTests=w.nodes;
            if(h.triangle!=UINT32_MAX){hit=h.triangle;distance=h.distance;}
            return true;
        }
        for(std::size_t i=0;i<triangles.size();++i){
            if(i==skip)continue;
            if(r.triangleTests>=d.maxTriangleTests)return false;
            ++r.triangleTests;double t=0;
            if(intersect(triangles[i],o,dir,d.rayBias,distance,t)){hit=i;distance=t;}
        }
        return true;
    };
    constexpr double pi=std::numbers::pi_v<double>;
    for(unsigned i=0;i<d.samples;++i){
        const double u=(double(i)+.5)/d.samples,phi=2*pi*radical(i),radius=std::sqrt(u);
        const V dir=add(add(mul(tangent,radius*std::cos(phi)),mul(bitangent,radius*std::sin(phi))),mul(n,std::sqrt(1-u)));
        std::size_t hit;double t;
        if(!trace(origin,dir,d.maxDistance,triangles.size(),hit,t))return false;
        if(hit==triangles.size()){r.environmentIrradiance=add(r.environmentIrradiance,d.environmentRadiance);continue;}
        ++r.primaryHits;
        const auto& tri=triangles[hit];const V hn=unit(cross(sub(tri.b,tri.a),sub(tri.c,tri.a)));
        if(dot(hn,dir)>=0)continue; // opaque backface, no outgoing diffuse radiance
        r.emissiveIrradiance=add(r.emissiveIrradiance,tri.emission);
        const V point=add(origin,mul(dir,t)),shadowOrigin=add(point,mul(hn,d.rayBias));
        for(const auto& light:lights){
            const V delta=sub(light.position,point);const double r2=dot(delta,delta);
            if(r2<=d.rayBias*d.rayBias)continue;
            double attenuation=1/r2;
            if(light.radius>0){
                const double ratio=r2/(light.radius*light.radius);
                if(ratio>=1)continue;
                const double falloff=1-ratio*ratio;
                attenuation=falloff*falloff/std::max(r2,.0001);
            }
            const double cosine=dot(hn,mul(delta,1/std::sqrt(r2)));if(cosine<=0)continue;
            const V sd=sub(light.position,shadowOrigin);const double length=std::sqrt(dot(sd,sd));
            if(length<=2*d.rayBias)continue;
            std::size_t blocker;double shadowT;
            if(!trace(shadowOrigin,mul(sd,1/length),length-d.rayBias,hit,blocker,shadowT))return false;
            if(blocker!=triangles.size()){++r.blockedLightSamples;continue;}
            ++r.visibleLightSamples;
            r.reflectedIrradiance=add(r.reflectedIrradiance,mul(product(tri.albedo,light.intensity),cosine*attenuation/pi));
        }
        // Independent, deterministic cosine-weighted continuation per order.
        // Throughput contains each previous Lambert albedo (BRDF*cos/pdf).
        // The first-hit estimator above is unchanged for the legacy oracle.
        V throughput=tri.albedo,prevPoint=point,prevNormal=hn;
        std::size_t prevHit=hit;
        auto random=[](std::uint32_t x){
            x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;x^=x>>16;
            return (double(x)+.5)/4294967296.0;
        };
        for(unsigned bounce=1;bounce<d.diffuseBounces;++bounce){
            if(throughput==V{})break;
            const auto seed=std::uint32_t(i)*8u+bounce*2u;
            const double u2=random(seed^0xa511e9b3u),phi2=2*pi*random(seed^0x63d83595u);
            const V tangent2=unit(cross(std::abs(prevNormal[1])<.9?V{0,1,0}:V{1,0,0},prevNormal));
            const V bitangent2=cross(prevNormal,tangent2);
            const V dir2=add(add(mul(tangent2,std::sqrt(u2)*std::cos(phi2)),
                mul(bitangent2,std::sqrt(u2)*std::sin(phi2))),mul(prevNormal,std::sqrt(1-u2)));
            const V o2=add(prevPoint,mul(prevNormal,d.rayBias));
            std::size_t nextHit;double t2;
            if(!trace(o2,dir2,d.maxDistance,prevHit,nextHit,t2))return false;
            auto& accum=r.additionalIrradiance[bounce-1];
            if(nextHit==triangles.size()){
                accum=add(accum,product(throughput,d.environmentRadiance));break;
            }
            ++r.additionalHits[bounce-1];
            const auto& nextTri=triangles[nextHit];
            const V nextNormal=unit(cross(sub(nextTri.b,nextTri.a),sub(nextTri.c,nextTri.a)));
            if(dot(nextNormal,dir2)>=0)break;
            accum=add(accum,product(throughput,nextTri.emission));
            const V nextPoint=add(o2,mul(dir2,t2)),nextOrigin=add(nextPoint,mul(nextNormal,d.rayBias));
            for(const auto& light:lights){
                const V delta=sub(light.position,nextPoint);const double r2=dot(delta,delta);
                if(r2<=d.rayBias*d.rayBias)continue;
                double attenuation=1/r2;
                if(light.radius>0){
                    const double ratio=r2/(light.radius*light.radius);
                    if(ratio>=1)continue;
                    const double falloff=1-ratio*ratio;
                    attenuation=falloff*falloff/std::max(r2,.0001);
                }
                const double cosine=dot(nextNormal,mul(delta,1/std::sqrt(r2)));if(cosine<=0)continue;
                const V sd=sub(light.position,nextOrigin);const double length=std::sqrt(dot(sd,sd));
                if(length<=2*d.rayBias)continue;
                std::size_t blocker;double shadowT;
                if(!trace(nextOrigin,mul(sd,1/length),length-d.rayBias,nextHit,blocker,shadowT))return false;
                if(blocker!=triangles.size()){++r.blockedLightSamples;continue;}
                ++r.visibleLightSamples;
                accum=add(accum,mul(product(product(throughput,nextTri.albedo),light.intensity),cosine*attenuation/pi));
            }
            throughput=product(throughput,nextTri.albedo);
            prevHit=nextHit;prevPoint=nextPoint;prevNormal=nextNormal;
        }
    }
    const double scale=pi/d.samples;
    for(auto& order:r.additionalIrradiance){
        order=mul(order,scale);
        for(double x:order)if(!std::isfinite(x)||x<0)return false;
    }
    r.reflectedIrradiance=mul(r.reflectedIrradiance,scale);
    r.emissiveIrradiance=mul(r.emissiveIrradiance,scale);
    r.environmentIrradiance=mul(r.environmentIrradiance,scale);
    for(const auto& v:{r.reflectedIrradiance,r.emissiveIrradiance,r.environmentIrradiance})
        for(double x:v)if(!std::isfinite(x)||x<0)return false;
    out=r;return true;
}
bool EvaluateGiReferenceV1(const GiReferenceDescV1& d,std::span<const GiTriangleV1> triangles,
    std::span<const GiPointLightV1> lights,GiReferenceResultV1& out) noexcept{
    return evaluateReference(d,triangles,lights,out,nullptr);
}
bool PackGiGpuTransportV1(const GiBvhV1& bvh,std::span<const GiPointLightV1> lights,
    std::span<const GiReferenceDescV1> queries,const GiGpuTransportDescV1& d,
    std::vector<std::uint32_t>& out) noexcept{
    if(queries.empty()||queries.size()>3072||lights.size()>64||
        d.samples<16||d.samples>1024||!d.maxNodesPerSample||d.maxNodesPerSample>8192||
        !d.maxTrianglesPerSample||d.maxTrianglesPerSample>8192)return false;
    const auto tris=bvh.Triangles();
    auto bounded=[](V p){return finite(p)&&std::all_of(p.begin(),p.end(),[](double x){return std::abs(x)<=1e5;});};
    try{
        const auto lb=std::uint32_t(8+tris.size()*8),qb=std::uint32_t(lb+lights.size()*8);
        std::vector<std::uint32_t> words(qb+queries.size()*12,0);
        words[0]=std::uint32_t(queries.size());words[1]=d.maxNodesPerSample;words[2]=d.maxTrianglesPerSample;
        words[3]=d.samples;words[4]=std::uint32_t(lights.size());words[5]=std::uint32_t(tris.size());words[6]=lb;words[7]=qb;
        auto put=[&](unsigned i,V v){for(unsigned a=0;a<3;++a)words[i+a]=std::bit_cast<std::uint32_t>(float(v[a]));};
        for(unsigned i=0;i<tris.size();++i){put(8+i*8,tris[i].albedo);put(12+i*8,tris[i].emission);}
        for(unsigned i=0;i<lights.size();++i){
            const auto& l=lights[i];if(!bounded(l.position)||!rgb(l.intensity,1e6)||!std::isfinite(l.radius)||l.radius<0||l.radius>1e5)return false;
            put(lb+i*8,l.position);put(lb+i*8+4,l.intensity);words[lb+i*8+3]=std::bit_cast<std::uint32_t>(float(l.radius));
        }
        for(unsigned i=0;i<queries.size();++i){
            const auto& q=queries[i];const auto n=unit(q.normal);
            if(!bounded(q.position)||!finite(q.normal)||dot(n,n)<.5||!rgb(q.environmentRadiance,1e6)||
                q.diffuseBounces!=1||q.samples!=d.samples||!std::isfinite(q.rayBias)||q.rayBias<1e-5||q.rayBias>.1||
                !std::isfinite(q.maxDistance)||q.maxDistance<=q.rayBias||q.maxDistance>1e5)return false;
            const auto p=qb+i*12;put(p,q.position);put(p+4,n);put(p+8,q.environmentRadiance);
            words[p+3]=std::bit_cast<std::uint32_t>(float(q.rayBias));words[p+7]=std::bit_cast<std::uint32_t>(float(q.maxDistance));
        }
        out=std::move(words);return true;
    }catch(...){ReportGiCaughtExceptionV1("reference", __func__);return false;}
}
bool EvaluateGiReferenceWithBvhV1(const GiReferenceDescV1& d,const GiBvhV1& bvh,
    std::span<const GiPointLightV1> lights,GiReferenceResultV1& out) noexcept{
    return evaluateReference(d,bvh.Triangles(),lights,out,&bvh);
}
}
