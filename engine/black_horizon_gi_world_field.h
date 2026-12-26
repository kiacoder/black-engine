#pragma once
#include "black_horizon_gi_diagnostics.h"
#include "black_horizon_gi_region_layout.h"
#include <bit>
#include <cmath>
namespace black::horizon {
// Static, chart-free field ABI. 16-word header, packed BVH, RGB irradiance
// (six float4 lobes/probe), two-bit clear/blocked/unknown subcell masks. Bounds are world metres.
// It is a trusted offline transport asset, not a dynamic geometry cache.
constexpr unsigned kGiWorldMagicV1=0x47495734u;
constexpr unsigned kGiWorldMagicV2=0x47495735u;
constexpr unsigned kGiWorldMagicV3=0x47495736u;
// Static reflection variant: triangle lanes 7/11 carry RGB8 diffuse/emission.
constexpr unsigned kGiWorldMagicV4=0x47495737u;
constexpr unsigned kGiWorldMagicV5=0x47495738u; // static conservative leaf lists
constexpr unsigned kGiWorldMagicV6=0x47495739u; // static leaf lists + reflection colors
constexpr unsigned kGiWorldSubdivV1=8;
inline bool ValidateGiWorldFieldV1(std::span<const unsigned> t) noexcept{
    const bool compact=t.size()>=1&&(t[0]==kGiWorldMagicV2||t[0]==kGiWorldMagicV3||t[0]==kGiWorldMagicV4||t[0]==kGiWorldMagicV5||t[0]==kGiWorldMagicV6);
    if(t.size()<20||t.size()>21000000||(!compact&&t[0]!=kGiWorldMagicV1)||t[1]!=t.size()||
       t[2]!=16||t[3]<4||t[3]>20000000||t[4]!=16ull+t[3]||
       t[5]<8||t[5]>512||!t[6]||t[6]>8192||!t[7]||t[7]>8192)return false;
    const auto f=[](unsigned w){return std::bit_cast<float>(w);};
    const float bias=f(t[11]);if(!std::isfinite(bias)||bias<1e-5f||bias>.1f)return false;
    unsigned dims[3]={t[15]&255u,(t[15]>>8)&255u,(t[15]>>16)&255u};
    if(t[15]>>24)return false;
    unsigned probes=1,cells=1;
    for(unsigned a=0;a<3;++a){
        float o=f(t[8+a]),s=f(t[12+a]);
        if(dims[a]<2||dims[a]>16||!std::isfinite(o)||std::abs(o)>1e5f||
           !std::isfinite(s)||s<8*bias||s>1e5f||std::abs(double(o)+double(s)*(dims[a]-1))>1e5)return false;
        probes*=dims[a];cells*=kGiWorldSubdivV1*(dims[a]-1);
    }
    const bool cached=t[0]==kGiWorldMagicV5||t[0]==kGiWorldMagicV6;
    const bool reflected=t[0]==kGiWorldMagicV4||t[0]==kGiWorldMagicV6;
    const std::uint64_t maskEnd=t[4]+96ull*probes+cells;
    const std::uint64_t listStart=maskEnd+16ull*cells;
    if(probes!=t[5]||(!cached&&t.size()!=maskEnd)||(cached&&(t.size()<listStart||t[6]!=8192||t[7]!=8192)))return false;
    auto b=t.subspan(t[2],t[3]);
    if(b[3]!=1||b[2]!=4ull+12ull*b[0]||b.size()!=b[2]+12ull*b[1]||(!b[0])!=(!b[1]))return false;
    for(unsigned i=0;i<b[0];++i){
        unsigned p=4+i*12,c=b[p+7],escape=b[p+8];
        if(escape<=i||escape>b[0]||c>4||(!c&&i+1>=escape)||b[p+3]+std::uint64_t(c)>b[1])return false;
        if(reflected&&!c){
            const unsigned right=b[4u+(i+1u)*12u+8u];
            if(right<=i+1u||right>=escape||b[4u+right*12u+8u]!=escape)return false;
        }
        for(unsigned a=0;a<3;++a)if(!std::isfinite(f(b[p+a]))||!std::isfinite(f(b[p+4+a]))||f(b[p+a])>f(b[p+4+a]))return false;
    }
    for(unsigned i=0;i<b[1];++i){
        unsigned p=b[2]+i*12;if(b[p+3]>=b[1])return false;
        if(reflected&&((b[p+7]|b[p+11])&0xff000000u))return false;
        for(unsigned j=0;j<3;++j)for(unsigned a=0;a<3;++a)
            if(!std::isfinite(f(b[p+j*4+a]))||std::abs(f(b[p+j*4+a]))>1e5f)return false;
    }
    for(unsigned i=0;i<6*probes;++i){
        const unsigned p=t[4]+i*16;
        if(t[p+3])return false;
        for(unsigned c=0;c<3;++c){
            const float a=f(t[p+c]),e=f(t[p+4+c]),v=f(t[p+8+c]);
            if(!std::isfinite(a)||!std::isfinite(e)||!std::isfinite(v)||
               a<0||e<0||v<0||a>1e6f||e>1e6f||v>1e6f||a+e>1e6f||
               (compact&&e!=0.0f))return false;
        }
    }
    for(unsigned i=t[4]+96*probes;i<maskEnd;++i){
        if(t[i]>65535)return false;
        for(unsigned k=0;k<8;++k)if(((t[i]>>(2*k))&3u)==3u)return false;
    }
    if(cached){
        std::uint64_t cursor=0;
        for(std::uint64_t i=maskEnd;i<listStart;i+=2){
            const auto offset=t[i],count=t[i+1];
            if(offset!=cursor)return false;
            if(count==0xffffffffu)continue;
            if(count>256||listStart+cursor+count>t.size())return false;
            unsigned previous=0;
            for(unsigned k=0;k<count;++k){
                const auto leaf=t[listStart+cursor+k];
                if(leaf>=b[0]||!b[4ull+leaf*12ull+7]||(k&&leaf<=previous))return false;
                previous=leaf;
            }
            cursor+=count;
        }
        if(listStart+cursor!=t.size())return false;
    }
    return true;
}
inline bool GiWorldMatchesSnapshotV1(std::span<const unsigned> field,std::span<const unsigned> snapshot) noexcept{
    if(!ValidateGiWorldFieldV1(field)||(field[0]==kGiWorldMagicV4||field[0]==kGiWorldMagicV5||field[0]==kGiWorldMagicV6)||snapshot.size()<4||snapshot[0]!=0x47495331u||
       snapshot[1]<4||snapshot[2]<8||snapshot[3]<16||
       snapshot.size()!=4ull+snapshot[1]+snapshot[2]+snapshot[3])return false;
    const auto scene=snapshot.subspan(4,snapshot[1]);
    const auto q=snapshot.last(snapshot[3]);
    if(scene.size()!=field[3]||!std::equal(scene.begin(),scene.end(),field.begin()+field[2])||
       q[3]!=field[5]||field[6]!=(std::min)(q[1],8192u)||field[7]!=(std::min)(q[2],8192u))return false;
    unsigned packed=q[12]|(q[13]<<8u)|(q[14]<<16u);
    if(packed!=field[15]||q[7]!=field[11])return false;
    for(unsigned a=0;a<3;++a)if(q[4+a]!=field[8+a]||q[8+a]!=field[12+a])return false;
    return true;
}
struct GiWorldFieldStatsV1 {std::uint64_t certified=0,blocked=0,total=0,nodeTests=0;};
// Conservative swept-box proof for every subcell -> probe corner segment.
// Broad phase only: overlapping leaves remain uncertain, never "visible".
// Uses packed float BVH, generous tolerance for receiver reconstruction,
// and expanded boxes to include the normal bias for all unit normals.
// Clear proofs use a conservative piecewise-capsule cover of the swept cone.
inline bool PackGiWorldFieldV1(std::span<const unsigned> snapshot,std::span<const unsigned> lobes,
    std::vector<unsigned>& out,GiWorldFieldStatsV1& stats,bool certify=true) noexcept{
    if(snapshot.size()<4||snapshot[0]!=0x47495331u||snapshot[1]<4||snapshot[1]>20000000||
       snapshot[2]<8||snapshot[3]<16||snapshot.size()!=4ull+snapshot[1]+snapshot[2]+snapshot[3])return false;
    auto b=snapshot.subspan(4,snapshot[1]),p=snapshot.subspan(4+snapshot[1],snapshot[2]),q=snapshot.last(snapshot[3]);
    if(!q[3]||q[3]>512||p[0]!=q[3]*6||lobes.size()!=16ull*p[0]||!q[1]||q[1]>65536||!q[2]||q[2]>65536)return false;
    try{
        std::vector<unsigned> t(16);
        t[0]=kGiWorldMagicV1;t[2]=16;t[3]=unsigned(b.size());t[4]=16+t[3];t[5]=q[3];t[6]=(std::min)(q[1],8192u);t[7]=(std::min)(q[2],8192u);
        for(unsigned a=0;a<3;++a){if(q[12+a]<2||q[12+a]>16)return false;t[8+a]=q[4+a];t[12+a]=q[8+a];t[15]|=q[12+a]<<(8*a);}
        t[11]=q[7];
        t.insert(t.end(),b.begin(),b.end());
        const auto f=[](unsigned w){return std::bit_cast<float>(w);};
        // Preserve the transport ABI (six float4 lobes per probe). The
        // renderer can copy the live GPU lobe buffer directly into this span.
        t.insert(t.end(),lobes.begin(),lobes.end());
        unsigned dim[3]={kGiWorldSubdivV1*(q[12]-1),kGiWorldSubdivV1*(q[13]-1),kGiWorldSubdivV1*(q[14]-1)};
        const auto maskStart=t.size();t.resize(maskStart+std::uint64_t(dim[0])*dim[1]*dim[2]);t[1]=unsigned(t.size());
        if(!ValidateGiWorldFieldV1(t))return false;
        GiWorldFieldStatsV1 next{};
        // A clear certificate proves the complete swept volume misses every
        // BVH node. A blocked certificate proves one triangle covers every
        // segment from the expanded receiver box to the probe corner.
        auto blocksAll=[&](const std::array<std::array<double,3>,3>& tri,const std::array<double,3>& rlo,
                           const std::array<double,3>& rhi,const std::array<double,3>& qpos){
            double v0[3],e1[3],e2[3],normal[3]{};
            for(unsigned a=0;a<3;++a){
                v0[a]=tri[0][a];e1[a]=tri[1][a]-v0[a];e2[a]=tri[2][a]-v0[a];
            }
            normal[0]=e1[1]*e2[2]-e1[2]*e2[1];
            normal[1]=e1[2]*e2[0]-e1[0]*e2[2];
            normal[2]=e1[0]*e2[1]-e1[1]*e2[0];
            const double n2=normal[0]*normal[0]+normal[1]*normal[1]+normal[2]*normal[2];
            if(!std::isfinite(n2)||n2<1e-18)return false;
            const double plane=normal[0]*v0[0]+normal[1]*v0[1]+normal[2]*v0[2];
            const double dq=normal[0]*qpos[0]+normal[1]*qpos[1]+normal[2]*qpos[2]-plane;
            const double eps=1e-8*std::sqrt(n2)+1e-10;
            if(std::abs(dq)<=eps)return false;
            const double d00=e1[0]*e1[0]+e1[1]*e1[1]+e1[2]*e1[2];
            const double d01=e1[0]*e2[0]+e1[1]*e2[1]+e1[2]*e2[2];
            const double d11=e2[0]*e2[0]+e2[1]*e2[1]+e2[2]*e2[2];
            const double denom=d00*d11-d01*d01;
            if(!std::isfinite(denom)||denom<1e-18)return false;
            for(unsigned corner=0;corner<8;++corner){
                double r[3],dr= -plane;
                for(unsigned a=0;a<3;++a)r[a]=(corner&(1u<<a))?rhi[a]:rlo[a];
                dr+=normal[0]*r[0]+normal[1]*r[1]+normal[2]*r[2];
                if((dq>0&&dr>=-eps)||(dq<0&&dr<=eps))return false;
                const double t=dr/(dr-dq);
                if(!(t>0&&t<1))return false;
                double x[3],v2[3];
                for(unsigned a=0;a<3;++a){x[a]=r[a]+t*(qpos[a]-r[a]);v2[a]=x[a]-v0[a];}
                const double d20=v2[0]*e1[0]+v2[1]*e1[1]+v2[2]*e1[2];
                const double d21=v2[0]*e2[0]+v2[1]*e2[1]+v2[2]*e2[2];
                const double v=(d11*d20-d01*d21)/denom;
                const double w=(d00*d21-d01*d20)/denom;
                const double u=1-v-w;
                constexpr double tol=1e-5;
                if(u< -tol||v< -tol||w< -tol)return false;
            }
            return true;
        };
        auto dot3=[](const std::array<double,3>& a,const std::array<double,3>& c){
            return a[0]*c[0]+a[1]*c[1]+a[2]*c[2];
        };
        auto sub3=[](const std::array<double,3>& a,const std::array<double,3>& c){
            return std::array<double,3>{a[0]-c[0],a[1]-c[1],a[2]-c[2]};
        };
        auto cross3=[](const std::array<double,3>& a,const std::array<double,3>& c){
            return std::array<double,3>{a[1]*c[2]-a[2]*c[1],a[2]*c[0]-a[0]*c[2],a[0]*c[1]-a[1]*c[0]};
        };
        auto pointSegmentDistanceSq=[&](const std::array<double,3>& p0,const std::array<double,3>& a,
                                         const std::array<double,3>& c){
            const auto d=sub3(c,a);const double d2=dot3(d,d);
            const double t=d2>1e-30?(std::clamp)(dot3(sub3(p0,a),d)/d2,0.,1.):0.;
            const std::array<double,3> q{a[0]+d[0]*t,a[1]+d[1]*t,a[2]+d[2]*t};
            const auto v=sub3(p0,q);return dot3(v,v);
        };
        auto pointTriangleDistanceSq=[&](const std::array<double,3>& p0,const std::array<double,3>& a,
                                         const std::array<double,3>& c,const std::array<double,3>& d){
            const auto ab=sub3(c,a),ac=sub3(d,a),ap=sub3(p0,a);
            const auto area=cross3(ab,ac);
            if(dot3(area,area)<1e-24)
                return (std::min)({pointSegmentDistanceSq(p0,a,c),pointSegmentDistanceSq(p0,c,d),pointSegmentDistanceSq(p0,d,a)});
            const double d1=dot3(ab,ap),d2=dot3(ac,ap);
            if(d1<=0&&d2<=0)return dot3(ap,ap);
            const auto bp=sub3(p0,c);const double d3=dot3(ab,bp),d4=dot3(ac,bp);
            if(d3>=0&&d4<=d3)return dot3(bp,bp);
            const double vc=d1*d4-d3*d2;
            if(vc<=0&&d1>=0&&d3<=0){
                const double v=d1/(d1-d3);const std::array<double,3> q{a[0]+v*ab[0],a[1]+v*ab[1],a[2]+v*ab[2]};
                const auto e=sub3(p0,q);return dot3(e,e);
            }
            const auto cp=sub3(p0,d);const double d5=dot3(ab,cp),d6=dot3(ac,cp);
            if(d6>=0&&d5<=d6)return dot3(cp,cp);
            const double vb=d5*d2-d1*d6;
            if(vb<=0&&d2>=0&&d6<=0){
                const double w=d2/(d2-d6);const std::array<double,3> q{a[0]+w*ac[0],a[1]+w*ac[1],a[2]+w*ac[2]};
                const auto e=sub3(p0,q);return dot3(e,e);
            }
            const double va=d3*d6-d5*d4;
            if(va<=0&&(d4-d3)>=0&&(d5-d6)>=0){
                const double w=(d4-d3)/((d4-d3)+(d5-d6));const std::array<double,3> q{c[0]+w*(d[0]-c[0]),c[1]+w*(d[1]-c[1]),c[2]+w*(d[2]-c[2])};
                const auto e=sub3(p0,q);return dot3(e,e);
            }
            const double denom=1.0/(va+vb+vc),v=vb*denom,w=vc*denom;
            const std::array<double,3> q{a[0]+ab[0]*v+ac[0]*w,a[1]+ab[1]*v+ac[1]*w,a[2]+ab[2]*v+ac[2]*w};
            const auto e=sub3(p0,q);return dot3(e,e);
        };
        auto segmentSegmentDistanceSq=[&](const std::array<double,3>& p1,const std::array<double,3>& q1,
                                           const std::array<double,3>& p2,const std::array<double,3>& q2){
            const auto d1=sub3(q1,p1),d2=sub3(q2,p2),r=sub3(p1,p2);
            const double aa=dot3(d1,d1),ee=dot3(d2,d2),ff=dot3(d2,r);
            double ss=0,tt=0;
            if(aa<=1e-30&&ee<=1e-30)return dot3(r,r);
            if(aa<=1e-30)tt=(std::clamp)(ff/ee,0.,1.);
            else{
                const double cc=dot3(d1,r);
                if(ee<=1e-30)ss=(std::clamp)(-cc/aa,0.,1.);
                else{
                    const double bb=dot3(d1,d2),denom=aa*ee-bb*bb;
                    ss=std::abs(denom)>1e-30?(std::clamp)((bb*ff-cc*ee)/denom,0.,1.):0.;
                    tt=(bb*ss+ff)/ee;
                    if(tt<0){tt=0;ss=(std::clamp)(-cc/aa,0.,1.);}
                    else if(tt>1){tt=1;ss=(std::clamp)((bb-cc)/aa,0.,1.);}
                }
            }
            const std::array<double,3> c1{p1[0]+d1[0]*ss,p1[1]+d1[1]*ss,p1[2]+d1[2]*ss};
            const std::array<double,3> c2{p2[0]+d2[0]*tt,p2[1]+d2[1]*tt,p2[2]+d2[2]*tt};
            const auto v=sub3(c1,c2);return dot3(v,v);
        };
        auto segmentTriangleDistanceSq=[&](const std::array<double,3>& s0,const std::array<double,3>& s1,
                                            const std::array<std::array<double,3>,3>& tri){
            const auto& a=tri[0];const auto& c=tri[1];const auto& d=tri[2];
            const auto dir=sub3(s1,s0),e1=sub3(c,a),e2=sub3(d,a);
            const auto h=cross3(dir,e2);const double det=dot3(e1,h);
            const double scale=std::sqrt((std::max)(1e-60,dot3(e1,e1)*dot3(e2,e2)*dot3(dir,dir)));
            if(std::abs(det)>1e-14*scale){
                const double inv=1.0/det;const auto tv=sub3(s0,a);
                const double u=dot3(tv,h)*inv;const auto qv=cross3(tv,e1);
                const double v=dot3(dir,qv)*inv,t=dot3(e2,qv)*inv;
                constexpr double eps=1e-10;
                if(u>=-eps&&v>=-eps&&u+v<=1.0+eps&&t>=-eps&&t<=1.0+eps)return 0.0;
            }
            return (std::min)({pointTriangleDistanceSq(s0,a,c,d),pointTriangleDistanceSq(s1,a,c,d),
                segmentSegmentDistanceSq(s0,s1,a,c),segmentSegmentDistanceSq(s0,s1,c,d),
                segmentSegmentDistanceSq(s0,s1,d,a)});
        };
        auto classify=[&](const std::array<double,3>& rlo,const std::array<double,3>& rhi,
                          const std::array<double,3>& qpos)->unsigned{
            std::array<double,3> center{},lo{},hi{};double radius2=0;
            for(unsigned a=0;a<3;++a){
                center[a]=(rlo[a]+rhi[a])*.5;
                const double half=(rhi[a]-rlo[a])*.5;radius2+=half*half;
            }
            const double radius=std::sqrt(radius2)+.001+1e-5*(std::max)({1.,std::abs(center[0]),std::abs(center[1]),std::abs(center[2]),std::abs(qpos[0]),std::abs(qpos[1]),std::abs(qpos[2])});
            // The swept receiver volume is a cone: a sphere enclosing the
            // receiver subcell shrinks linearly to the probe corner. A single
            // capsule is safe but needlessly wide near the probe. Four
            // overlapping capsules, each using the maximum radius at its
            // near endpoint, conservatively cover that cone with much less
            // false uncertainty.
            constexpr unsigned sweptSegments=4;
            std::array<std::array<double,3>,sweptSegments+1> axis{};
            std::array<double,sweptSegments> sweptRadius2{};
            for(unsigned i=0;i<=sweptSegments;++i){
                const double t=double(i)/double(sweptSegments);
                for(unsigned a=0;a<3;++a)axis[i][a]=center[a]+(qpos[a]-center[a])*t;
                if(i<sweptSegments){
                    const double r=radius*(1.0-t);
                    sweptRadius2[i]=r*r;
                }
            }
            for(unsigned a=0;a<3;++a){
                // The exact swept-volume AABB is a tighter broad phase than
                // the enclosing capsule AABB; capsule distance only refines
                // triangles inside this guaranteed superset of the hull.
                lo[a]=(std::min)(rlo[a],qpos[a]);
                hi[a]=(std::max)(rhi[a],qpos[a]);
            }
            unsigned n=0,work=0;bool uncertain=false;
            while(n<b[0]){
                if(++work>8192)return 0;
                ++next.nodeTests;unsigned a=4+n*12;bool hit=true;
                for(unsigned j=0;j<3;++j){
                    const double mn=f(b[a+j]),mx=f(b[a+4+j]);
                    const double pad=.005+1e-4*(std::max)({1.,std::abs(mn),std::abs(mx),mx-mn});
                    if(hi[j]<mn-pad||lo[j]>mx+pad){hit=false;break;}
                }
                if(!hit){n=b[a+8];continue;}
                const unsigned count=b[a+7];
                if(!count){++n;continue;}
                for(unsigned j=0;j<count;++j){
                    const unsigned triIndex=b[a+3]+j;
                    std::array<std::array<double,3>,3> tri{};
                    const unsigned triBase=b[2]+triIndex*12;
                    for(unsigned vertex=0;vertex<3;++vertex){
                        tri[0][vertex]=f(b[triBase+vertex]);
                        tri[1][vertex]=f(b[triBase+4+vertex]);
                        tri[2][vertex]=f(b[triBase+8+vertex]);
                    }
                    if(blocksAll(tri,rlo,rhi,qpos))return 2;
                    for(unsigned segment=0;segment<sweptSegments;++segment){
                        if(segmentTriangleDistanceSq(axis[segment],axis[segment+1],tri)<=sweptRadius2[segment]){
                            uncertain=true;break;
                        }
                    }
                }
                n=b[a+8];
            }
            return uncertain?0u:1u;
        };
        for(unsigned z=0;z<dim[2];++z)for(unsigned y=0;y<dim[1];++y)for(unsigned x=0;x<dim[0];++x){
            unsigned idx[3]={x,y,z},mask=0;
            for(unsigned k=0;k<8;++k){
                ++next.total;if(!certify)continue;
                std::array<double,3> rlo{},rhi{},qpos{};
                for(unsigned a=0;a<3;++a){
                    const double o=f(q[4+a]),spacing=f(q[8+a]);
                    const double low=o+spacing*idx[a]/double(kGiWorldSubdivV1);
                    const double high=o+spacing*(idx[a]+1)/double(kGiWorldSubdivV1);
                    qpos[a]=o+spacing*(idx[a]/kGiWorldSubdivV1+((k>>a)&1u));
                    const double pad=f(q[7])+.005+1e-5*(std::max)({1.,std::abs(low),std::abs(high),std::abs(qpos[a])});
                    rlo[a]=low-pad;rhi[a]=high+pad;
                }
                const unsigned state=classify(rlo,rhi,qpos);
                if(state){mask|=state<<(2*k);++next.certified;if(state==2)++next.blocked;}
            }
            t[maskStart+(z*dim[1]+y)*dim[0]+x]=mask;
        }
        out=std::move(t);stats=next;return true;
    }catch(...){ReportGiCaughtExceptionV1("world_field", __func__);return false;}
}
// GIW5 uses the world-only transport kernel, which writes reflected+emissive
// into the first float4 of each lobe and leaves the second float4 zero. The
// shader can therefore fetch one vector instead of two for every probe axis.
inline bool PackGiWorldFieldV2(std::span<const unsigned> snapshot,std::span<const unsigned> lobes,
    std::vector<unsigned>& out,GiWorldFieldStatsV1& stats,bool certify=true) noexcept{
    if(!PackGiWorldFieldV1(snapshot,lobes,out,stats,certify))return false;
    out[0]=kGiWorldMagicV2;
    if(!ValidateGiWorldFieldV1(out)){out.clear();return false;}
    return true;
}
}
