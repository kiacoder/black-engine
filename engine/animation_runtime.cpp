#include "animation_runtime.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <set>
#include <utility>

namespace black {
namespace {
constexpr double MaxValue=1e8, Eps=1e-10;
using V=std::array<double,3>;
using Q=std::array<double,4>;
struct Trs { V t{}, s{}; Q q{}; };
bool Fail(std::string& error,const char* text) {error=text;return false;}
double Dot(V a,V b) {return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
V Cross(V a,V b) {return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}
bool ValidNumber(double n) {return std::isfinite(n)&&std::abs(n)<=MaxValue;}
bool Affine(const math::Mat4& m) {
    for(float v:m.values) if(!ValidNumber(v)) return false;
    return std::abs(m.at(0,3))<1e-5&&std::abs(m.at(1,3))<1e-5&&
        std::abs(m.at(2,3))<1e-5&&std::abs(m.at(3,3)-1)<1e-5;
}
math::Mat4 Identity() {math::Mat4 m{};for(int i=0;i<4;++i)m.at(i,i)=1;return m;}
bool Multiply(const math::Mat4& a,const math::Mat4& b,math::Mat4& out) {
    math::Mat4 m{};
    for(int r=0;r<4;++r)for(int c=0;c<4;++c) {
        double n=0;for(int k=0;k<4;++k)n+=double(a.at(r,k))*b.at(k,c);
        if(!ValidNumber(n))return false;
        m.at(r,c)=static_cast<float>(n);
    }
    out=m;return true;
}
bool Inverse(const math::Mat4& a,math::Mat4& out) {
    if(!Affine(a)) return false;
    double m[3][6]{};
    for(int r=0;r<3;++r){for(int c=0;c<3;++c)m[r][c]=a.at(r,c);m[r][r+3]=1;}
    for(int c=0;c<3;++c) {
        int p=c;for(int r=c+1;r<3;++r)if(std::abs(m[r][c])>std::abs(m[p][c]))p=r;
        if(std::abs(m[p][c])<Eps)return false;
        for(int k=0;k<6;++k)std::swap(m[c][k],m[p][k]);
        const double div=m[c][c];for(double& n:m[c])n/=div;
        for(int r=0;r<3;++r)if(r!=c){const double f=m[r][c];for(int k=0;k<6;++k)m[r][k]-=f*m[c][k];}
    }
    math::Mat4 v=Identity();
    for(int r=0;r<3;++r)for(int c=0;c<3;++c){if(!ValidNumber(m[r][c+3]))return false;v.at(r,c)=static_cast<float>(m[r][c+3]);}
    for(int c=0;c<3;++c){double n=0;for(int k=0;k<3;++k)n-=double(a.at(3,k))*v.at(k,c);if(!ValidNumber(n))return false;v.at(3,c)=static_cast<float>(n);}
    out=v;return true;
}
bool Near(const math::Mat4&a,const math::Mat4&b) {
    for(std::size_t i=0;i<a.values.size();++i)
        if(std::abs(double(a.values[i])-b.values[i])>2e-4*(1+std::max(std::abs(a.values[i]),std::abs(b.values[i]))))return false;
    return true;
}
bool Normalize(Q& q) {
    double n=0;for(double v:q)n+=v*v;
    if(!std::isfinite(n)||n<Eps)return false;
    n=std::sqrt(n);for(double& v:q)v/=n;return true;
}
bool Decompose(const math::Mat4& m,Trs& v) {
    if(!Affine(m))return false;
    V rows[3]{};
    for(int r=0;r<3;++r) {
        v.t[r]=m.at(3,r);for(int c=0;c<3;++c)rows[r][c]=m.at(r,c);
        v.s[r]=std::sqrt(Dot(rows[r],rows[r]));if(v.s[r]<Eps)return false;
        for(double& n:rows[r])n/=v.s[r];
    }
    if(std::abs(Dot(rows[0],rows[1]))>2e-4||std::abs(Dot(rows[0],rows[2]))>2e-4||
       std::abs(Dot(rows[1],rows[2]))>2e-4)return false;
    // Canonical reflection always on the first axis to make signs consistent.
    double determinant=Dot(rows[0],Cross(rows[1],rows[2]));
    if(std::abs(std::abs(determinant)-1)>2e-4)return false;
    if(determinant<0){v.s[0]=-v.s[0];for(double& n:rows[0])n=-n;}
    // Work in transposed (column-vector) rotation for conventional quaternion.
    const auto at=[&](int r,int c){return rows[c][r];};
    const double trace=at(0,0)+at(1,1)+at(2,2);
    Q q{};
    if(trace>0){const double s=2*std::sqrt(trace+1);q={(at(2,1)-at(1,2))/s,(at(0,2)-at(2,0))/s,(at(1,0)-at(0,1))/s,.25*s};}
    else if(at(0,0)>at(1,1)&&at(0,0)>at(2,2)){const double s=2*std::sqrt(1+at(0,0)-at(1,1)-at(2,2));q={.25*s,(at(0,1)+at(1,0))/s,(at(0,2)+at(2,0))/s,(at(2,1)-at(1,2))/s};}
    else if(at(1,1)>at(2,2)){const double s=2*std::sqrt(1+at(1,1)-at(0,0)-at(2,2));q={(at(0,1)+at(1,0))/s,.25*s,(at(1,2)+at(2,1))/s,(at(0,2)-at(2,0))/s};}
    else {const double s=2*std::sqrt(1+at(2,2)-at(0,0)-at(1,1));q={(at(0,2)+at(2,0))/s,(at(1,2)+at(2,1))/s,.25*s,(at(1,0)-at(0,1))/s};}
    if(!Normalize(q))return false;
    v.q=q;return true;
}
bool Slerp(Q a,Q b,double w,Q& out) {
    double dot=0;for(int i=0;i<4;++i)dot+=a[i]*b[i];
    if(dot<0){for(double& v:b)v=-v;dot=-dot;}
    dot=std::clamp(dot,0.0,1.0);
    double x=1-w,y=w;
    if(dot<.9995){const double angle=std::acos(dot),s=std::sin(angle);x=std::sin((1-w)*angle)/s;y=std::sin(w*angle)/s;}
    for(int i=0;i<4;++i)out[i]=x*a[i]+y*b[i];
    return Normalize(out);
}
bool Compose(const Trs& v,math::Mat4& m) {
    const auto [x,y,z,w]=v.q;
    const double r[3][3]={{1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)},
        {2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w)},
        {2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)}};
    m=Identity();
    for(int i=0;i<3;++i){
        if(!ValidNumber(v.t[i])||!ValidNumber(v.s[i])||std::abs(v.s[i])<Eps)return false;
        m.at(3,i)=static_cast<float>(v.t[i]);
        for(int j=0;j<3;++j)m.at(i,j)=static_cast<float>(v.s[i]*r[j][i]);
    }
    return Affine(m);
}
bool SameNode(const ImportedMotionNodeV1& a,const ImportedMotionNodeV1& b) {
    return a.sourceId==b.sourceId&&a.parentIndex==b.parentIndex&&a.name==b.name&&
        a.mesh==b.mesh&&a.bone==b.bone&&a.camera==b.camera&&a.light==b.light;
}
bool Match(std::span<const ImportedMotionNodeV1> a,std::span<const ImportedMotionNodeV1> b,std::string& e){
    if(a.size()!=b.size())return Fail(e,"Animation skeleton size changed");
    for(std::size_t i=0;i<a.size();++i)if(!SameNode(a[i],b[i]))return Fail(e,"Animation skeleton identity changed");
    return true;
}
// A parent-before-child traversal independent of import ordering, nonrecursive
// so hostile deeply nested skeletons cannot exhaust the stack.
bool Order(std::span<const ImportedMotionNodeV1> p,std::vector<std::size_t>& order,std::string& e) {
    if(p.empty()||p.size()>65536)return Fail(e,"Animation skeleton size outside supported bounds");
    std::vector<unsigned char> mark(p.size());
    std::vector<std::size_t> path;
    for(std::size_t i=0;i<p.size();++i){
        std::size_t j=i;
        path.clear();
        while(j!=UINT32_MAX){
            if(j>=p.size())return Fail(e,"Animation skeleton parent out of bounds");
            if(mark[j]==2)break;
            if(mark[j]==1)return Fail(e,"Animation skeleton cycle");
            mark[j]=1;path.push_back(j);j=p[j].parentIndex;
        }
        for(auto it=path.rbegin();it!=path.rend();++it){mark[*it]=2;order.push_back(*it);}
    }
    return true;
}
bool Offsets(std::span<const ImportedMotionNodeV1> p,const std::vector<std::size_t>& order,
    std::vector<math::Mat4>& offsets,std::string& e) {
    offsets.resize(p.size());
    for(auto i:order){
        const auto& n=p[i];math::Mat4 world{},inv{};
        if(!Affine(n.local)||!Affine(n.world)||!Affine(n.geometryWorld))
            return Fail(e,"Invalid affine pose transform");
        if(n.parentIndex==UINT32_MAX)world=n.local;
        else if(!Multiply(n.local,p[n.parentIndex].world,world))return Fail(e,"Animation world transform overflow");
        if(!Near(world,n.world))return Fail(e,"Animation source hierarchy is inconsistent");
        if(n.geometryWorld.values==n.world.values)offsets[i]=Identity();
        else if(!Inverse(n.world,inv)||!Multiply(n.geometryWorld,inv,offsets[i]))
            return Fail(e,"Animation geometry offset is singular");
    }
    return true;
}
bool Rebuild(std::vector<ImportedMotionNodeV1>& p,const std::vector<std::size_t>& order,
    const std::vector<math::Mat4>& offsets,std::string& e){
    for(auto i:order){
        auto& n=p[i];if(n.parentIndex==UINT32_MAX)n.world=n.local;
        else if(!Multiply(n.local,p[n.parentIndex].world,n.world))return Fail(e,"Animation hierarchy overflow");
        if(!Multiply(offsets[i],n.world,n.geometryWorld))return Fail(e,"Animation geometry overflow");
    }
    return true;
}
bool ValidatePose(std::span<const ImportedMotionNodeV1> p,std::string& e){
    std::vector<std::size_t> order;std::vector<math::Mat4> offsets;
    return Order(p,order,e)&&Offsets(p,order,offsets,e);
}
bool StripRoot(std::vector<ImportedMotionNodeV1>& p,std::span<const ImportedMotionNodeV1> rest,
    AnimationRootMotionV1 root,std::string& e){
    if(root.nodeIndex==UINT32_MAX)return true;
    std::vector<std::size_t> order;std::vector<math::Mat4> offsets;
    if(!Order(p,order,e)||!Offsets(p,order,offsets,e))return false;
    const bool axis[3]={root.x,root.y,root.z};
    auto& local=p[root.nodeIndex].local;
    for(int i=0;i<3;++i)if(axis[i])local.at(3,i)=rest[root.nodeIndex].local.at(3,i);
    return Rebuild(p,order,offsets,e);
}
bool Sample(const AnimationPoseSamplerV1& sampler,std::size_t clip,double t,
    std::span<const ImportedMotionNodeV1> rest,std::vector<ImportedMotionNodeV1>& output,std::string& e){
    std::vector<ImportedMotionNodeV1> pose;
    if(!sampler(clip,t,pose,e)){if(e.empty())e="Animation sampler rejected pose";return false;}
    if(!Match(rest,pose,e)||!ValidatePose(pose,e))return false;
    output=std::move(pose);return true;
}
V Root(std::span<const ImportedMotionNodeV1> pose,AnimationRootMotionV1 root) {
    if(root.nodeIndex==UINT32_MAX)return {};
    const auto& m=pose[root.nodeIndex].local;
    return {root.x?double(m.at(3,0)):0,root.y?double(m.at(3,1)):0,root.z?double(m.at(3,2)):0};
}
bool Advance(const AnimationStateV1& state,double duration,double elapsed,
    double& seconds,AnimationRootMotionV1 root,
    std::span<const ImportedMotionNodeV1> rest,const AnimationPoseSamplerV1& sampler,
    std::vector<ImportedMotionNodeV1>& pose,V& delta,std::string& e){
    const double old=seconds,next=old+elapsed*state.rate;
    double wraps=0;
    if(duration==0)seconds=0;
    else if(state.loop&&next>=duration){wraps=std::floor(next/duration);seconds=std::fmod(next,duration);}
    else seconds=std::min(next,duration);
    if(!std::isfinite(wraps)||wraps>1e8)return Fail(e,"Animation loop count exceeds work bound");
    if(!Sample(sampler,state.clip,seconds,rest,pose,e))return false;
    delta={};
    if(root.nodeIndex==UINT32_MAX||elapsed==0||duration==0)return true;
    std::vector<ImportedMotionNodeV1> before;
    if(!Sample(sampler,state.clip,old,rest,before,e))return false;
    const auto a=Root(before,root),b=Root(pose,root);
    for(int i=0;i<3;++i)delta[i]=b[i]-a[i];
    if(wraps>0){
        std::vector<ImportedMotionNodeV1> start,end;
        if(!Sample(sampler,state.clip,0,rest,start,e)||!Sample(sampler,state.clip,duration,rest,end,e))return false;
        const auto first=Root(start,root),last=Root(end,root);
        for(int i=0;i<3;++i)delta[i]+=wraps*(last[i]-first[i]);
    }
    for(double d:delta)if(!ValidNumber(d))return Fail(e,"Animation root motion overflow");
    return true;
}
} // namespace

bool BlendImportedPosesV1(std::span<const ImportedMotionNodeV1> from,
    std::span<const ImportedMotionNodeV1> to,double alpha,
    std::vector<ImportedMotionNodeV1>& output,std::string& error){
    try{
        if(!std::isfinite(alpha)||alpha<0||alpha>1)return Fail(error,"Animation blend weight outside [0,1]");
        if(!Match(from,to,error))return false;
        std::vector<std::size_t> order;std::vector<math::Mat4> aOffset,bOffset;
        if(!Order(from,order,error)||!Offsets(from,order,aOffset,error)||!Offsets(to,order,bOffset,error))return false;
        for(std::size_t i=0;i<from.size();++i)
            if(!Near(aOffset[i],bOffset[i]))return Fail(error,"Animation geometry offset changed");
        if(alpha==0||alpha==1){
            const auto endpoint=alpha==0?from:to;
            std::vector<ImportedMotionNodeV1> next(endpoint.begin(),endpoint.end());
            output=std::move(next);error.clear();return true;
        }
        std::vector<ImportedMotionNodeV1> next(from.begin(),from.end());
        for(std::size_t i=0;i<next.size();++i){
            Trs a{},b{},v{};
            if(!Decompose(from[i].local,a)||!Decompose(to[i].local,b))return Fail(error,"Animation local matrix is singular or sheared");
            // Opposite determinant signs necessarily cross singularity in a TRS blend.
            if(std::signbit(a.s[0])!=std::signbit(b.s[0]))return Fail(error,"Animation scale reflection cannot be blended continuously");
            for(int j=0;j<3;++j){v.t[j]=std::lerp(a.t[j],b.t[j],alpha);v.s[j]=std::lerp(a.s[j],b.s[j],alpha);}
            if(!Slerp(a.q,b.q,alpha,v.q)||!Compose(v,next[i].local))return Fail(error,"Animation TRS blend failed");
        }
        if(!Rebuild(next,order,aOffset,error))return false;
        output=std::move(next);error.clear();return true;
    }catch(...){return Fail(error,"Animation blend allocation failed");}
}
bool AnimationRuntimeV1::Configure(std::span<const ImportedMotionNodeV1> rest,
    std::span<const ImportedMotionClipV1> clips,std::span<const AnimationStateV1> states,
    std::span<const AnimationTransitionV1> transitions,AnimationRootMotionV1 root,
    std::size_t initial,std::string& error){
    try{
        if(!ValidatePose(rest,error))return false;
        if(clips.empty()||clips.size()>4096||states.empty()||states.size()>4096||
           transitions.size()>65536||initial>=states.size())return Fail(error,"Invalid animation graph bounds");
        for(const auto& clip:clips)if(!std::isfinite(clip.startSeconds)||!std::isfinite(clip.durationSeconds)||
            clip.durationSeconds<0||clip.durationSeconds>3600)return Fail(error,"Invalid animation clip duration");
        std::set<std::string> names;
        for(const auto& state:states)if(state.name.empty()||!names.insert(state.name).second||
            state.clip>=clips.size()||!std::isfinite(state.rate)||state.rate<.125||state.rate>8)
            return Fail(error,"Invalid animation state");
        std::set<std::pair<std::size_t,std::size_t>> edges;
        for(const auto& t:transitions)if(t.from>=states.size()||t.to>=states.size()||t.from==t.to||
            !std::isfinite(t.fadeSeconds)||t.fadeSeconds<0||t.fadeSeconds>60||
            !edges.emplace(t.from,t.to).second)return Fail(error,"Invalid animation transition");
        if(root.nodeIndex!=UINT32_MAX&&(root.nodeIndex>=rest.size()||!(root.x||root.y||root.z)))
            return Fail(error,"Invalid root motion node or axes");
        AnimationRuntimeV1 next;
        next.rest_.assign(rest.begin(),rest.end());next.clips_.assign(clips.begin(),clips.end());
        next.states_.assign(states.begin(),states.end());next.transitions_.assign(transitions.begin(),transitions.end());
        next.root_=root;next.current_=next.target_=initial;
        *this=std::move(next);error.clear();return true;
    }catch(...){return Fail(error,"Animation graph creation failed");}
}
bool AnimationRuntimeV1::RequestState(std::size_t state,std::string& error){
    if(!Valid()||state>=states_.size())return Fail(error,"Unknown animation state");
    if(fading_){if(state==target_){error.clear();return true;}return Fail(error,"Animation fade already active");}
    if(state==current_){error.clear();return true;}
    const auto it=std::find_if(transitions_.begin(),transitions_.end(),[&](const auto& t){return t.from==current_&&t.to==state;});
    if(it==transitions_.end())return Fail(error,"Animation transition not permitted");
    target_=state;targetSeconds_=0;fadeElapsed_=0;fadeSeconds_=it->fadeSeconds;
    if(fadeSeconds_==0){current_=target_;seconds_=0;fading_=false;}
    else fading_=true;
    error.clear();return true;
}
bool AnimationRuntimeV1::Tick(double elapsed,const AnimationPoseSamplerV1& sampler,
    AnimationFrameV1& output,std::string& error){
    try{
        if(!Valid()||!sampler||!std::isfinite(elapsed)||elapsed<0||elapsed>3600)
            return Fail(error,"Invalid animation tick");
        // Stage mutable transport locally; graph and skeleton are immutable.
        auto current=current_,target=target_;
        double seconds=seconds_,targetSeconds=targetSeconds_,fadeElapsed=fadeElapsed_;
        bool fading=fading_;
        AnimationFrameV1 frame;V delta{};
        const auto advance=[&](std::size_t s,double dt,double& time,std::vector<ImportedMotionNodeV1>& p,V& d){
            return Advance(states_[s],clips_[states_[s].clip].durationSeconds,dt,time,root_,rest_,sampler,p,d,error);
        };
        if(fading){
            const double fadeDt=std::min(elapsed,fadeSeconds_-fadeElapsed);
            const double w0=fadeElapsed/fadeSeconds_;
            fadeElapsed=std::min(fadeSeconds_,fadeElapsed+fadeDt);
            const double w1=fadeElapsed/fadeSeconds_,mean=.5*(w0+w1);
            std::vector<ImportedMotionNodeV1> from,to;V da{},db{};
            if(!advance(current,fadeDt,seconds,from,da)||!advance(target,fadeDt,targetSeconds,to,db))return false;
            for(int i=0;i<3;++i)delta[i]=std::lerp(da[i],db[i],mean);
            if(fadeElapsed>=fadeSeconds_){
                current=target;seconds=targetSeconds;fading=false;fadeElapsed=0;
                frame.pose=std::move(to);
                const double remainder=elapsed-fadeDt;
                if(remainder>0){V extra{};if(!advance(current,remainder,seconds,frame.pose,extra))return false;for(int i=0;i<3;++i)delta[i]+=extra[i];}
            }else if(!BlendImportedPosesV1(from,to,w1,frame.pose,error))return false;
        }else if(!advance(current,elapsed,seconds,frame.pose,delta))return false;
        if(!StripRoot(frame.pose,rest_,root_,error))return false;
        for(double d:delta)if(!ValidNumber(d))return Fail(error,"Animation frame root delta overflow");
        frame.rootDelta={static_cast<float>(delta[0]),static_cast<float>(delta[1]),static_cast<float>(delta[2])};
        frame.state=current;frame.targetState=fading?target:current;frame.seconds=seconds;
        frame.targetSeconds=fading?targetSeconds:seconds;frame.transitioning=fading;
        frame.blend=fading?fadeElapsed/fadeSeconds_:0;
        frame.ended=!fading&&!states_[current].loop&&seconds>=clips_[states_[current].clip].durationSeconds;
        output=std::move(frame);
        current_=current;target_=target;seconds_=seconds;targetSeconds_=targetSeconds;fadeElapsed_=fadeElapsed;fading_=fading;
        error.clear();return true;
    }catch(...){return Fail(error,"Animation tick failed");}
}
} // namespace black
