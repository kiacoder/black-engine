#include "black_horizon_shadow_pages.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <tuple>

namespace black::horizon {
namespace {
using D3=std::array<double,3>;
double dot(const D3& a,const D3& b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
D3 cross(const D3& a,const D3& b){return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}
bool unit(D3& v){double n=std::sqrt(dot(v,v));if(!(n>0)||!std::isfinite(n))return false;for(auto& x:v)x/=n;return true;}
bool valid(const ShadowBoundsV1& b){
    for(int i=0;i<3;++i)if(!std::isfinite(b.min[i])||!std::isfinite(b.max[i])||b.min[i]>b.max[i]||
        std::abs(b.min[i])>1.e10f||std::abs(b.max[i])>1.e10f)return false;
    return true;
}
using Box=ShadowProjectedBoundsV1;
Box project(const ShadowBoundsV1& b,const DirectionalShadowPlanV1& p){
    Box out;
    const D3 basis[]={p.right,p.up,p.forward};
    for(int j=0;j<3;++j){
        double lo=0,hi=0,scale=0;
        for(int k=0;k<3;++k){
            const double a=b.min[k]*basis[j][k],c=b.max[k]*basis[j][k];
            lo+=std::min(a,c);hi+=std::max(a,c);scale+=std::max(std::abs(a),std::abs(c));
        }
        const double pad=32*std::numeric_limits<double>::epsilon()*(1+scale);
        out.lo[j]=lo-pad;out.hi[j]=hi+pad;
    }
    return out;
}
bool overlap(const Box& b,const DirectionalShadowPageV1& p){
    return b.hi[0]>=p.minX-p.guardWorld&&b.lo[0]<=p.maxX+p.guardWorld&&
           b.hi[1]>=p.minY-p.guardWorld&&b.lo[1]<=p.maxY+p.guardWorld;
}
using Key=std::tuple<std::uint32_t,std::int64_t,std::int64_t>;
Key key(const ShadowPageKeyV1& k){return {k.level,k.x,k.y};}
void buildWindows(const DirectionalShadowDescV1& d,DirectionalShadowPlanV1& p){
    const D3 camera{d.cameraPosition[0],d.cameraPosition[1],d.cameraPosition[2]};
    const double cx=dot(camera,p.right),cy=dot(camera,p.up);
    const unsigned n=d.pagesPerAxis;
    p.pages.reserve(std::size_t(n)*n*d.levels);
    for(unsigned level=0;level<d.levels;++level){
        const double texel=std::ldexp(d.finestTexelWorld,int(level*d.levelExponentStep)),size=texel*d.pageTexels;
        const auto x0=static_cast<std::int64_t>(std::floor(cx/size))-n/2;
        const auto y0=static_cast<std::int64_t>(std::floor(cy/size))-n/2;
        for(unsigned y=0;y<n;++y)for(unsigned x=0;x<n;++x){
            const auto wx=x0+x,wy=y0+y;
            p.pages.push_back({{level,wx,wy},wx*size,wy*size,(wx+1)*size,(wy+1)*size,texel*d.guardTexels,texel});
        }
    }
}
bool assignPages(const DirectionalShadowDescV1& d,DirectionalShadowPlanV1& p,
    const DirectionalShadowPlanV1* previous,std::span<const std::uint32_t> oldPages){
    const auto& bounds=p.projectedCasters;
    std::vector<std::vector<std::uint32_t>> lists(p.pages.size());
    std::uint64_t refs=0;
    if(previous){
        for(unsigned j=0;j<p.pages.size();++j)if(oldPages[j]!=UINT32_MAX){
            const auto old=ShadowPageCastersV1(*previous,oldPages[j]);
            refs+=old.size();if(refs>d.maxReferences)return false;
            lists[j].assign(old.begin(),old.end());++p.reusedAssignments;
        }
    }
    const auto add=[&](unsigned page,unsigned caster){
        if(++refs>d.maxReferences)return false;
        lists[page].push_back(caster);return true;
    };
    std::vector<std::uint8_t> incomingLevels(d.levels,0);
    for(unsigned j=0;j<p.pages.size();++j)
        if(!previous||oldPages[j]==UINT32_MAX)incomingLevels[p.pages[j].key.level]=1;
    const unsigned n=d.pagesPerAxis;
    for(unsigned i=0;i<bounds.size();++i){
        const auto& b=bounds[i];
        if(!d.fastAssignment){
            for(unsigned j=0;j<p.pages.size();++j){
                if(previous&&oldPages[j]!=UINT32_MAX)continue;
                ++p.overlapTests;
                if(overlap(b,p.pages[j])&&!add(j,i))return false;
            }
        }else for(unsigned l=0;l<d.levels;++l){
            if(!incomingLevels[l])continue;
            const unsigned base=l*n*n;
            const auto& first=p.pages[base];
            const double size=first.texelWorld*d.pageTexels,g=first.guardWorld;
            // Expand integer bounds by one page for closed intervals and
            // roundoff, then use the exact same overlap predicate as brute.
            const auto range=[&](double lo,double hi,double origin){
                auto a=std::floor((lo-g-origin)/size)-1,b=std::floor((hi+g-origin)/size)+1;
                return std::pair{int(std::clamp(a,0.,double(n))),int(std::clamp(b,-1.,double(n-1)))};
            };
            const auto [x0,x1]=range(b.lo[0],b.hi[0],first.minX);
            const auto [y0,y1]=range(b.lo[1],b.hi[1],first.minY);
            for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){
                const unsigned j=base+unsigned(y)*n+unsigned(x);
                if(previous&&oldPages[j]!=UINT32_MAX)continue;
                ++p.overlapTests;
                if(overlap(b,p.pages[j])&&!add(j,i))return false;
            }
        }
    }
    p.offsets.reserve(p.pages.size()+1);p.indices.reserve(static_cast<std::size_t>(refs));p.offsets.push_back(0);
    for(auto& list:lists){p.indices.insert(p.indices.end(),list.begin(),list.end());p.offsets.push_back(static_cast<std::uint32_t>(p.indices.size()));}
    return true;
}
}
bool BuildDirectionalShadowPlanV1(const DirectionalShadowDescV1& d,
    std::span<const ShadowCasterV1> casters,DirectionalShadowPlanV1& output){
    if(!valid(d.receiverBounds)||!std::isfinite(d.finestTexelWorld)||d.finestTexelWorld<1.e-5||
        d.finestTexelWorld>1.e5||!d.levels||d.levels>16||d.levelExponentStep<1||d.levelExponentStep>2||d.pagesPerAxis<2||d.pagesPerAxis>64||
        (d.pagesPerAxis%2&&d.pagesPerAxis!=3)||d.pageTexels<16||d.pageTexels>1024||
        d.guardTexels>d.pageTexels/4||casters.size()>1000000||!d.maxReferences)return false;
    for(float f:d.cameraPosition)if(!std::isfinite(f)||std::abs(f)>1.e10f)return false;
    DirectionalShadowPlanV1 p;
    p.forward={-double(d.directionToLight[0]),-double(d.directionToLight[1]),-double(d.directionToLight[2])};
    if(!unit(p.forward))return false;
    // Select the least aligned coordinate axis; independent of camera.
    int axis=0;for(int i=1;i<3;++i)if(std::abs(p.forward[i])<std::abs(p.forward[axis]))axis=i;
    D3 helper{};helper[axis]=1;
    p.right=cross(helper,p.forward);if(!unit(p.right))return false;
    p.up=cross(p.forward,p.right);if(!unit(p.up))return false;
    p.pageTexels=d.pageTexels;p.guardTexels=d.guardTexels;
    const auto receivers=project(d.receiverBounds,p);
    p.minDepth=receivers.lo[2];p.maxDepth=receivers.hi[2];
    std::set<std::uint64_t> ids;
    std::vector<Box> bounds;bounds.reserve(casters.size());
    for(const auto& c:casters){
        if(!c.id||!ids.insert(c.id).second||!valid(c.bounds))return false;
        bounds.push_back(project(c.bounds,p));
        p.minDepth=std::min(p.minDepth,bounds.back().lo[2]);
        p.maxDepth=std::max(p.maxDepth,bounds.back().hi[2]);
    }
    // Fixed scene-wide depth domain is conservative and stable as the
    // camera pans. Changes to the domain invalidate reuse, never clip casters.
    p.minDepth-=.001;p.maxDepth+=.001;
    p.casters.assign(casters.begin(),casters.end());
    p.receiverBounds=d.receiverBounds;p.directionToLight=d.directionToLight;
    p.projectedCasters=std::move(bounds);
    buildWindows(d,p);
    if(!assignPages(d,p,nullptr,{}))return false;
    output=std::move(p);return true;
}
bool PanDirectionalShadowPlanV1(const DirectionalShadowDescV1& d,const DirectionalShadowPlanV1& old,
    DirectionalShadowPlanV1& output,std::vector<std::uint32_t>& oldPages){
    if(!valid(d.receiverBounds)||d.receiverBounds!=old.receiverBounds||d.directionToLight!=old.directionToLight||
        !std::isfinite(d.finestTexelWorld)||d.finestTexelWorld<1.e-5||d.finestTexelWorld>1.e5||
        !d.levels||d.levels>16||d.levelExponentStep<1||d.levelExponentStep>2||d.pagesPerAxis<2||d.pagesPerAxis>64||(d.pagesPerAxis%2&&d.pagesPerAxis!=3)||
        d.pageTexels!=old.pageTexels||d.guardTexels!=old.guardTexels||!d.maxReferences||
        old.pages.size()!=std::size_t(d.pagesPerAxis)*d.pagesPerAxis*d.levels||
        old.projectedCasters.size()!=old.casters.size()||old.offsets.size()!=old.pages.size()+1||
        old.offsets.front()!=0||old.offsets.back()!=old.indices.size())return false;
    for(float f:d.cameraPosition)if(!std::isfinite(f)||std::abs(f)>1.e10f)return false;
    // Trusted internally produced snapshot; validate CSR ranges before copying.
    for(unsigned i=0;i<old.pages.size();++i)if(old.offsets[i]>old.offsets[i+1])return false;
    for(auto i:old.indices)if(i>=old.casters.size())return false;
    DirectionalShadowPlanV1 p;
    p.right=old.right;p.up=old.up;p.forward=old.forward;p.minDepth=old.minDepth;p.maxDepth=old.maxDepth;
    p.pageTexels=old.pageTexels;p.guardTexels=old.guardTexels;p.receiverBounds=old.receiverBounds;
    p.directionToLight=old.directionToLight;p.casters=old.casters;p.projectedCasters=old.projectedCasters;
    buildWindows(d,p);
    std::map<Key,unsigned> index;
    for(unsigned i=0;i<old.pages.size();++i)if(!index.emplace(key(old.pages[i].key),i).second)return false;
    std::vector<std::uint32_t> mapping(p.pages.size(),UINT32_MAX);
    for(unsigned i=0;i<p.pages.size();++i){
        const auto& a=p.pages[i];auto it=index.find(key(a.key));
        if(it==index.end())continue;
        const auto& b=old.pages[it->second];
        if(a.texelWorld==b.texelWorld&&a.guardWorld==b.guardWorld&&a.minX==b.minX&&a.maxX==b.maxX&&
            a.minY==b.minY&&a.maxY==b.maxY)mapping[i]=it->second;
    }
    if(!assignPages(d,p,&old,mapping))return false;
    output=std::move(p);oldPages=std::move(mapping);return true;
}
bool DirectionalShadowPageMatrixV1(const DirectionalShadowPlanV1& p,std::uint32_t page,
    std::array<double,16>& output) noexcept{
    if(page>=p.pages.size())return false;
    const auto& a=p.pages[page];
    const double x0=a.minX-a.guardWorld,x1=a.maxX+a.guardWorld,
                 y0=a.minY-a.guardWorld,y1=a.maxY+a.guardWorld;
    const double dx=x1-x0,dy=y1-y0,dz=p.maxDepth-p.minDepth;
    if(!(dx>0&&dy>0&&dz>0)||!std::isfinite(dx)||!std::isfinite(dy)||!std::isfinite(dz))return false;
    std::array<double,16> m{};
    for(unsigned i=0;i<3;++i){
        m[i*4]=2*p.right[i]/dx;m[i*4+1]=2*p.up[i]/dy;m[i*4+2]=p.forward[i]/dz;
    }
    m[12]=-(x1+x0)/dx;m[13]=-(y1+y0)/dy;m[14]=-p.minDepth/dz;m[15]=1;
    for(double f:m)if(!std::isfinite(f))return false;
    output=m;return true;
}
bool PackShadowClipmapTableV1(const DirectionalShadowPlanV1& p,std::span<const std::uint32_t> slots,
    std::uint32_t columns,std::uint32_t rows,std::uint32_t mode,float bias,ShadowClipmapTableV1& output,
    std::uint32_t sharedEmptySlot){
    if(p.pages.empty()||p.pages.size()!=slots.size()||!columns||!rows||columns>64||rows>64||
        mode>2||!std::isfinite(bias)||bias<0||bias>1||!p.pageTexels||p.pageTexels>1024||
        p.guardTexels>p.pageTexels/4||p.guardTexels<1)return false;
    if(sharedEmptySlot!=UINT32_MAX&&(sharedEmptySlot>=columns*rows||
        p.offsets.size()!=p.pages.size()+1||p.offsets.front()!=0||p.offsets.back()!=p.indices.size()))return false;
    const auto levels=p.pages.back().key.level+1;
    if(!levels||levels>4||p.pages.size()%levels)return false;
    const auto per=p.pages.size()/levels;
    unsigned side=0;for(unsigned i=1;i<=4;++i)if(i*i==per)side=i;
    if(!side)return false;
    const double dz=p.maxDepth-p.minDepth;
    if(!(dz>0)||!std::isfinite(dz))return false;
    ShadowClipmapTableV1 t{};
    t.params={float(mode),bias,float(p.pageTexels),float(p.guardTexels)};
    t.layout={levels,side,columns,columns*rows};
    for(unsigned k=0;k<3;++k){t.right[k]=float(p.right[k]);t.up[k]=float(p.up[k]);t.depth[k]=float(p.forward[k]/dz);}
    t.depth[3]=float(-p.minDepth/dz);
    for(auto v:{t.right,t.up,t.depth})for(float f:v)if(!std::isfinite(f))return false;
    std::set<std::uint32_t> occupied;
    for(auto& v:t.slots)v.fill(UINT32_MAX);
    for(unsigned l=0;l<levels;++l){
        const auto& base=p.pages[l*per];
        if(std::abs(double(base.key.x))>1048576||std::abs(double(base.key.y))>1048576||
            !std::isfinite(base.texelWorld)||base.texelWorld<=0)return false;
        const float texel=float(base.texelWorld);
        if(!std::isfinite(texel)||texel<=0)return false;
        t.levels[l]={float(base.key.x),float(base.key.y),texel,0};
        for(unsigned j=0;j<per;++j){
            const auto i=l*per+j;const auto& a=p.pages[i];const auto slot=slots[i];
            if(a.key.level!=l||a.key.x!=base.key.x+j%side||a.key.y!=base.key.y+j/side||
                a.texelWorld!=base.texelWorld)return false;
            if(slot!=UINT32_MAX){
                if(slot>=columns*rows)return false;
                if(slot==sharedEmptySlot){
                    // Only proven empty CSR pages can alias the cleared tile.
                    if(p.offsets[i]!=p.offsets[i+1]||p.offsets[i]>p.indices.size())return false;
                }else if(!occupied.insert(slot).second)return false;
            }
            const unsigned index=l*16+j;t.slots[index/4][index%4]=slot;
        }
    }
    output=t;return true;
}
bool SelectDirectionalShadowHierarchyDemandV1(const DirectionalShadowPlanV1& p,
    std::vector<std::uint8_t>& demanded){
    // Match the native float ABI and require exact, power-of-two page sizes.
    if(p.pages.empty()||p.pages.size()>64||!p.pageTexels)return false;
    const auto levels=p.pages.back().key.level+1;
    if(!levels||levels>4||p.pages.size()%levels)return false;
    const unsigned per=unsigned(p.pages.size()/levels);
    unsigned n=0;for(unsigned i=1;i<=4;++i)if(i*i==per)n=i;
    if(!n)return false;
    struct Window{double x0,y0,x1,y1;};
    std::array<Window,4> windows{};
    std::vector<std::uint8_t> next(p.pages.size(),1);
    for(unsigned l=0;l<levels;++l){
        const auto& first=p.pages[l*per];
        const float t=float(first.texelWorld),size=t*float(p.pageTexels);
        int exponent=0;
        if(!std::isnormal(size)||size<=0||std::frexp(size,&exponent)!=.5f||
            double(t)!=first.texelWorld||std::abs(double(first.key.x))>1048576||
            std::abs(double(first.key.y))>1048576)return false;
        for(unsigned j=0;j<per;++j){
            const auto& a=p.pages[l*per+j];
            if(a.key.level!=l||a.key.x!=first.key.x+j%n||a.key.y!=first.key.y+j/n||
                a.texelWorld!=first.texelWorld||
                a.minX!=double(a.key.x)*size||a.maxX!=double(a.key.x+1)*size||
                a.minY!=double(a.key.y)*size||a.maxY!=double(a.key.y+1)*size)return false;
        }
        windows[l]={first.minX,first.minY,p.pages[(l+1)*per-1].maxX,p.pages[(l+1)*per-1].maxY};
        if(l&&first.texelWorld!=2*p.pages[(l-1)*per].texelWorld&&first.texelWorld!=4*p.pages[(l-1)*per].texelWorld)return false;
        for(unsigned j=0;j<per;++j){
            const auto& a=p.pages[l*per+j];
            for(unsigned f=0;f<l;++f){
                const auto& w=windows[f];
                // Exact half-open intervals: shader uses floor(x / size).
                // An omitted finer page is itself covered by an earlier level.
                // A tiny negative quotient may round/flush to signed zero
                // at the coarse level but not at the fine level. Keep a
                // coarse zero-edge page unless the finer window spans zero.
                if((a.minX==0&&w.x0==0)||(a.minY==0&&w.y0==0))continue;
                if(a.minX>=w.x0&&a.maxX<=w.x1&&a.minY>=w.y0&&a.maxY<=w.y1){
                    next[l*per+j]=0;break;
                }
            }
        }
    }
    demanded=std::move(next);return true;
}
std::span<const std::uint32_t> ShadowPageCastersV1(const DirectionalShadowPlanV1& p,std::uint32_t page) noexcept{
    if(page>=p.pages.size()||p.offsets.size()!=p.pages.size()+1)return {};
    const auto a=p.offsets[page],b=p.offsets[page+1];
    if(a>b||b>p.indices.size())return {};
    return std::span<const std::uint32_t>(p.indices).subspan(a,b-a);
}
bool MatchDirectionalShadowPagesV1(const DirectionalShadowPlanV1& old,const DirectionalShadowPlanV1& next,
    std::vector<std::uint8_t>& reusable){
    const auto validPlan=[](const DirectionalShadowPlanV1& p){
        if(p.offsets.size()!=p.pages.size()+1||p.offsets.front()!=0||p.offsets.back()!=p.indices.size())return false;
        for(unsigned i=0;i<p.pages.size();++i)if(p.offsets[i]>p.offsets[i+1])return false;
        for(auto i:p.indices)if(i>=p.casters.size())return false;
        return true;
    };
    if(!validPlan(old)||!validPlan(next))return false;
    std::vector<std::uint8_t> flags(next.pages.size(),0);
    if(old.right==next.right&&old.up==next.up&&old.forward==next.forward&&old.minDepth==next.minDepth&&
        old.maxDepth==next.maxDepth&&old.pageTexels==next.pageTexels&&old.guardTexels==next.guardTexels){
        std::map<Key,unsigned> index;
        for(unsigned i=0;i<old.pages.size();++i)if(!index.emplace(key(old.pages[i].key),i).second)return false;
        for(unsigned i=0;i<next.pages.size();++i){
            const auto& page=next.pages[i];const auto found=index.find(key(page.key));
            if(found==index.end())continue;
            const auto& a=old.pages[found->second];
            if(a.texelWorld!=page.texelWorld||a.minX!=page.minX||a.minY!=page.minY||
                a.maxX!=page.maxX||a.maxY!=page.maxY||a.guardWorld!=page.guardWorld)continue;
            const auto x=ShadowPageCastersV1(old,found->second),y=ShadowPageCastersV1(next,i);
            if(x.size()!=y.size())continue;
            bool same=true;
            for(unsigned j=0;j<x.size();++j)if(old.casters[x[j]]!=next.casters[y[j]]){same=false;break;}
            flags[i]=same?1:0;
        }
    }
    reusable=std::move(flags);return true;
}
}
