#include "black_horizon_local_shadow.h"
#include "black_mesh_shadow_source_ranges.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <random>
using namespace black::horizon;
static int failures=0;
static void check(bool pass,const char* name){if(!pass){++failures;std::cerr<<"FAIL "<<name<<"\n";}}
static bool has(const PointShadowPlanV1& p,unsigned f,std::uint64_t id){
    for(auto i:PointShadowFaceCastersV1(p,f))if(p.casters[i].id==id)return true;
    return false;
}
static void projectionOracle(){
    PointShadowDescV1 d;d.lightId=17;d.position={2,-3,4};d.radius=16;d.nearPlane=.125f;
    std::mt19937 rng(630);std::uniform_real_distribution<float> unit(-1,1),dist(.2f,8.f);
    double maxMatrix=0,maxDecode=0;unsigned accepted=0;
    // Independent signed face coordinate table, tested against projected UV.
    for(unsigned guard:{0u,2u,16u}){d.guardTexels=guard;
        const double slope=1.0+2.0*guard/d.faceTexels;
        for(unsigned f=0;f<6;++f){
            std::array<double,16> m{};check(PointShadowFaceMatrixV1(d,f,m),"matrix");
            for(unsigned i=0;i<1000;++i){
                const float z=dist(rng),x=unit(rng)*z,y=unit(rng)*z;
                Float3 q{};
                switch(f){
                case 0:q={z,y,-x};break;case 1:q={-z,y,x};break;
                case 2:q={x,z,-y};break;case 3:q={x,-z,y};break;
                case 4:q={x,y,z};break;default:q={-x,y,-z};break;
                }
                Float3 p{};for(unsigned j=0;j<3;++j)p[j]=q[j]+d.position[j];
                PointShadowProjectionV1 a{};
                if(!ProjectPointShadowFaceV1(d,f,p,a)){check(false,"valid oracle point");continue;}
                ++accepted;
                check(std::abs(a.u-(.5+.5*x/(z*slope)))<3e-6&&std::abs(a.v-(.5-.5*y/(z*slope)))<3e-6,"independent UV");
                PointShadowProjectionV1 b{};
                check(ProjectPointShadowReceiverV1(d,p,b)&&b.face==f,"dominant face");
                double clip[4]{};for(unsigned j=0;j<4;++j)clip[j]=p[0]*m[j]+p[1]*m[4+j]+p[2]*m[8+j]+m[12+j];
                const double e=std::max({std::abs(.5*(1+clip[0]/clip[3])-a.u),std::abs(.5*(1-clip[1]/clip[3])-a.v),std::abs(clip[2]/clip[3]-a.depth)});
                maxMatrix=std::max(maxMatrix,e);check(e<1e-11,"matrix receiver agreement");
                double decoded=0;check(DecodePointShadowDepthV1(d,a.depth,decoded),"decode");
                const double de=std::abs(decoded-a.forwardDistance);maxDecode=std::max(maxDecode,de);check(de<1e-10,"depth roundtrip");
            }
        }
    }
    d.position={0,0,0};d.guardTexels=2;
    PointShadowProjectionV1 a{},b{};
    for(int x:{-1,1})for(int y:{-1,1})for(int z:{-1,1}){
        const Float3 p{float(x),float(y),float(z)};
        check(ProjectPointShadowReceiverV1(d,p,a)&&a.face==unsigned(x<0),"corner tie selects X");
        for(unsigned f:{unsigned(x<0),2u+unsigned(y<0),4u+unsigned(z<0)}){
            check(ProjectPointShadowFaceV1(d,f,p,b),"corner all adjacent faces");
            check(std::abs(a.depth-b.depth)<1e-14,"seam depth equality");
            check(b.u>0&&b.u<1&&b.v>0&&b.v<1,"guard protects corners");
        }
    }
    check(ProjectPointShadowReceiverV1(d,{0,2,2},a)&&a.face==2,"Y Z tie");
    check(ProjectPointShadowReceiverV1(d,{d.nearPlane,0,0},a)&&a.depth==0,"near endpoint");
    check(ProjectPointShadowReceiverV1(d,{d.radius,0,0},a)&&std::abs(a.depth-1)<1e-14,"far endpoint");
    const auto old=a;
    check(!ProjectPointShadowReceiverV1(d,{0,0,0},a)&&a.depth==old.depth&&a.face==old.face,"near rejection transactional");
    check(!ProjectPointShadowReceiverV1(d,{16,1,0},a),"sphere not cube");
    check(!ProjectPointShadowFaceV1(d,1,{2,0,0},a),"behind face");
    check(!ProjectPointShadowFaceV1(d,6,{2,0,0},a),"invalid face");
    double decoded=123;
    check(!DecodePointShadowDepthV1(d,-1,decoded)&&decoded==123,"bad depth transactional");
    double prev=-1;
    for(unsigned i=0;i<=1024;++i){double z=0;check(DecodePointShadowDepthV1(d,double(i)/1024,z)&&z>prev,"monotonic depth");prev=z;}
    std::cout<<"Point projection: "<<accepted<<" matrix/UV/depth cases, max matrix error="<<maxMatrix<<", max decode error="<<maxDecode<<"\n";
}
static void atlasOracle(){
    PointShadowAtlasDescV1 d;PointShadowAtlasStateV1 s,next;
    check(InitPointShadowAtlasV1(d,1,s),"default atlas");
    check(s.layout.tileExtent==260&&s.layout.width==2080&&s.layout.height==1560&&s.layout.capacity==48&&s.layout.payloadBytes==12979200,"D32 budget exact");
    std::vector<unsigned char> seen(s.layout.capacity);
    for(unsigned i=0;i<s.layout.capacity;++i){
        PointShadowTileV1 t{};check(PointShadowAtlasTileV1(s.layout,i,t),"tile");
        check(t.x+t.extent<=s.layout.width&&t.y+t.extent<=s.layout.height,"tile in bounds");
        const unsigned index=(t.y/t.extent)*8+t.x/t.extent;check(index<seen.size()&&!seen[index],"unique tile");seen[index]=1;
    }
    const auto layout=s.layout;auto invalid=d;invalid.maxPayloadBytes=layout.payloadBytes-1;
    check(!InitPointShadowAtlasV1(invalid,2,s)&&s.layout==layout&&s.atlasEpoch==1,"budget fail transactional");
    invalid=d;invalid.columns=UINT32_MAX;check(!InitPointShadowAtlasV1(invalid,2,s),"extent overflow reject");
    d.columns=2;d.rows=1;check(InitPointShadowAtlasV1(d,2,s),"two slot atlas");
    std::vector<PointShadowAtlasAssignmentV1> a;
    std::vector<PointShadowFaceRequestV1> req{{1,1,0},{1,1,1}};
    check(PlanPointShadowAtlasSubmissionV1(s,req,0,1,next,a),"cold fill");
    check(a.size()==2&&a[0].redraw&&a[1].redraw&&a[0].handle.slot!=a[1].handle.slot,"cold distinct redraw");
    check(s.lastSubmitFence==0&&!IsPointShadowSlotCurrentV1(s,a[0].handle),"unpublished state unchanged");
    s=next;const auto old=a[0].handle;
    check(PlanPointShadowAtlasSubmissionV1(s,req,0,2,next,a)&&!a[0].redraw&&!a[1].redraw,"in-flight clean reuse");s=next;
    req[0].depthRevision=2;const auto prior=a[0].handle;
    check(!PlanPointShadowAtlasSubmissionV1(s,req,1,3,next,a)&&next.lastSubmitFence==2&&a[0].handle.generation==prior.generation,"busy capacity transactional");
    check(PlanPointShadowAtlasSubmissionV1(s,req,2,3,next,a)&&a[0].redraw&&!a[1].redraw,"completed slot rewrite");
    s=next;check(!IsPointShadowSlotCurrentV1(s,old)&&IsPointShadowSlotCurrentV1(s,a[0].handle),"stale generation rejected");
    req={{1,2,0},{1,3,0}};
    check(!PlanPointShadowAtlasSubmissionV1(s,req,3,4,next,a),"duplicate key rejected");
    req={{1,2,0}};check(!PlanPointShadowAtlasSubmissionV1(s,req,1,4,next,a),"completed regression rejected");
    check(!PlanPointShadowAtlasSubmissionV1(s,req,3,3,next,a),"submit regression rejected");
    const auto handle=a[0].handle;check(InitPointShadowAtlasV1(d,3,next)&&!IsPointShadowSlotCurrentV1(next,handle),"recreated atlas stale epoch");
    // Spare capacity enables copy-on-write while the old depth is still read.
    d.columns=3;check(InitPointShadowAtlasV1(d,4,s),"three slot atlas");
    req={{1,1,0},{1,1,1}};
    check(PlanPointShadowAtlasSubmissionV1(s,req,0,1,next,a),"seed copy on write");s=next;
    const auto busy=a[0].handle;req[0].depthRevision=2;
    check(PlanPointShadowAtlasSubmissionV1(s,req,0,2,next,a)&&a[0].redraw&&a[0].handle.slot!=busy.slot&&IsPointShadowSlotCurrentV1(next,busy),"copy on write");
    // Randomized independent safety oracle against the previous state.
    d.columns=4;d.rows=3;check(InitPointShadowAtlasV1(d,5,s),"random atlas");
    std::mt19937 rng(64);unsigned success=0,blocked=0,redraw=0,reuse=0;
    for(std::uint64_t f=1;f<=2000;++f){
        const std::uint64_t completed=f>4?f-4:0;
        req.clear();const unsigned count=rng()%13;
        std::array<bool,24> keys{};
        for(unsigned i=0;i<count;++i){unsigned k;do{k=rng()%24;}while(keys[k]);keys[k]=true;req.push_back({1+k/6,1+rng()%4,k%6});}
        auto before=s;const auto previous=next.lastSubmitFence;const auto previousSize=a.size();
        if(!PlanPointShadowAtlasSubmissionV1(s,req,completed,f,next,a)){
            ++blocked;check(next.lastSubmitFence==previous&&a.size()==previousSize,"random failed outputs unchanged");continue;
        }
        ++success;std::vector<bool> used(s.slots.size());
        for(unsigned i=0;i<a.size();++i){
            const auto h=a[i].handle;check(h.slot<used.size()&&!used[h.slot],"unique slot per submission");used[h.slot]=true;
            check(IsPointShadowSlotCurrentV1(next,h),"current handle");
            const auto& n=next.slots[h.slot];const auto& p=before.slots[h.slot];
            check(n.content.lightId==req[i].lightId&&n.content.face==req[i].face&&n.content.depthRevision==req[i].depthRevision&&n.lastUseFence==f,"content and fence");
            if(a[i].redraw){++redraw;check(p.lastUseFence<=completed&&n.generation==p.generation+1,"no in-flight overwrite");}
            else {++reuse;check(p.generation==n.generation&&p.content.lightId==n.content.lightId&&p.content.face==n.content.face&&p.content.depthRevision==n.content.depthRevision,"reuse exact content");}
        }
        for(unsigned k=0;k<used.size();++k)if(!used[k])check(next.slots[k].generation==before.slots[k].generation&&next.slots[k].lastUseFence==before.slots[k].lastUseFence,"unused slot unchanged");
        s=next;
    }
    std::cout<<"Point atlas: "<<success<<" successful / "<<blocked<<" blocked submissions, "<<redraw<<" redraws / "<<reuse<<" clean reuses\n";
}
static void rangeOracle(){
    using namespace black::mesh;
    using black::math::Mat4;
    PointShadowDescV1 d;d.lightId=1;d.radius=20;d.nearPlane=.125f;
    std::mt19937 rng(68);std::uniform_real_distribution<float> coord(-35,35),ext(.01f,8.f);
    std::uint64_t checked=0,rejected=0;
    for(unsigned f=0;f<6;++f){
        std::array<double,16> raw{};check(PointShadowFaceMatrixV1(d,f,raw),"range matrix");
        Mat4 m{};for(unsigned j=0;j<16;++j)m.values[j]=float(raw[j]);
        for(unsigned i=0;i<12000;++i){
            ShadowSourceRangeV1 r{};r.indexCount=192;
            for(unsigned j=0;j<3;++j){r.lo[j]=coord(rng);r.hi[j]=r.lo[j]+ext(rng);}
            // Independent explicit eight-corner common-plane rejection.
            unsigned common=63;
            for(unsigned k=0;k<8;++k){
                double c[4]{};
                for(unsigned j=0;j<4;++j){
                    c[j]=m.at(3,j);
                    for(unsigned a=0;a<3;++a)c[j]+=double(k&(1u<<a)?r.hi[a]:r.lo[a])*m.at(a,j);
                }
                const double p[]={c[3]+c[0],c[3]-c[0],c[3]+c[1],c[3]-c[1],c[2],c[3]-c[2]};
                unsigned mask=0;for(unsigned a=0;a<6;++a)if(p[a]<0)mask|=1u<<a;
                common&=mask;
            }
            ++checked;
            if(PointShadowSourceOutsideV1(r,m)){++rejected;check(common!=0,"range rejection corner oracle");}
        }
        ShadowSourceRangesV1 source;
        // 100 contiguous ranges; 40 outside before, 20 retained, 40 outside after.
        for(unsigned i=0;i<100;++i){
            ShadowSourceRangeV1 r{};r.firstIndex=i*192;r.indexCount=192;
            const unsigned axis=f/2;const float sign=(f%2)?-1.f:1.f;
            r.lo={-.1f,-.1f,-.1f};r.hi={.1f,.1f,.1f};
            const float z=(i>=40&&i<60)?4.f:-4.f;
            r.lo[axis]=sign*z-.1f;r.hi[axis]=sign*z+.1f;
            source.ranges.push_back(r);
        }
        std::uint32_t first=0,count=0;std::uint64_t tests=0;
        check(FindPointShadowSourceEnvelopeV1(source,m,first,count,tests)&&first==40*192&&count==20*192&&tests==82,"source envelope exact");
        source.ranges[0].lo[0]=std::numeric_limits<float>::quiet_NaN();
        check(!PointShadowSourceOutsideV1(source.ranges[0],m),"invalid bounds retained");
    }
    std::cout<<"Point source range: "<<checked<<" corner oracle cases, "<<rejected<<" conservative rejections; 80% synthetic envelope reduction\\n";
}
static void multiLightOracle(){
    for(unsigned count=1;count<=4;++count){
        PointShadowAtlasDescV1 ad;ad.columns=3*count;ad.rows=2;
        PointShadowAtlasStateV1 current,next;
        check(InitPointShadowAtlasV1(ad,73,current),"multi atlas");
        std::vector<PointShadowFaceRequestV1> req;
        std::vector<PointShadowAtlasAssignmentV1> assignments;
        for(unsigned l=0;l<count;++l)for(unsigned f=0;f<6;++f)req.push_back({std::uint64_t(7+l)+1,1,f});
        check(PlanPointShadowAtlasSubmissionV1(current,req,0,1,next,assignments),"multi cold plan");
        current=next;
        std::vector<PointShadowReceiverTableV1> tables(count);
        auto pack=[&](){
            for(unsigned l=0;l<count;++l){
                PointShadowDescV1 desc;desc.lightId=8+l;desc.position={float(l),1,2};
                if(!PackPointShadowReceiverTableV1(desc,next,req,assignments,.0002f,tables[l]))return false;
                tables[l].layout[3]=7+l;
            }
            return true;
        };
        check(pack(),"multi receiver records");
        PointShadowLiveTableV1 packed{};
        check(PackPointShadowLiveTableV1(tables,packed),"multi direct map");
        for(unsigned i=0;i<64;++i)check(packed[80+i]==(i>=7&&i<7+count?(i-7)*20:UINT32_MAX),"direct lookup mapping");
        for(unsigned l=0;l<count;++l)for(unsigned f=0;f<6;++f)
            check(packed[l*20+12+f]==assignments[l*6+f].handle.slot,"packed face slot");
        const auto old=packed;
        auto bad=tables;bad[0].layout[3]=64;
        check(!PackPointShadowLiveTableV1(bad,packed)&&packed==old,"invalid light index transactional");
        bad=tables;bad[0].slots[1]=bad[0].slots[0];
        check(!PackPointShadowLiveTableV1(bad,packed)&&packed==old,"duplicate slot rejected");
        if(count>1){bad=tables;bad[1].layout[3]=bad[0].layout[3];
            check(!PackPointShadowLiveTableV1(bad,packed)&&packed==old,"duplicate light rejected");}
        for(unsigned f=0;f<6;++f)req[f].depthRevision=2;
        check(PlanPointShadowAtlasSubmissionV1(current,req,1,2,next,assignments),"one light invalidated");
        for(unsigned i=0;i<assignments.size();++i)check(assignments[i].redraw==(i<6),"independent light cache");
        check(pack()&&PackPointShadowLiveTableV1(tables,packed),"updated table");
        for(unsigned l=1;l<count;++l)for(unsigned f=0;f<6;++f)
            check(packed[l*20+12+f]==old[l*20+12+f],"unaffected light slot retained");
    }
    std::cout<<"Multi-light table and atlas: 1-4 lights, independent face invalidation and direct index mapping passed\n";
}
int main(){
    multiLightOracle();
    projectionOracle();
    rangeOracle();
    atlasOracle();
    PointShadowDescV1 d;d.lightId=1;d.radius=10;
    std::vector<ShadowCasterV1> c{{1,1,{{2,-.1f,-.1f},{3,.1f,.1f}}},{2,1,{{-3,-.1f,-.1f},{-2,.1f,.1f}}},{3,1,{{-.1f,-.1f,-.1f},{.1f,.1f,.1f}}},{4,1,{{20,20,20},{21,21,21}}},{5,1,{{2,2,0},{3,3,.1f}}}};
    PointShadowPlanV1 p,q;
    check(BuildPointShadowPlanV1(d,c,p),"build");
    for(unsigned f=0;f<6;++f){check(has(p,f,1)==(f==0),"positive x");check(has(p,f,2)==(f==1),"negative x");check(has(p,f,3),"contains light");check(!has(p,f,4),"outside sphere");}
    check(has(p,0,5)&&has(p,2,5),"face seam retained");
    std::array<bool,6> reuse{};
    auto all=[&](bool b){return std::all_of(reuse.begin(),reuse.end(),[&](bool x){return x==b;});};
    std::reverse(c.begin(),c.end());check(BuildPointShadowPlanV1(d,c,q)&&MatchPointShadowFacesV1(p,q,reuse)&&all(true),"input order independent");
    for(auto& x:c)if(x.id==1)++x.contentRevision;
    check(BuildPointShadowPlanV1(d,c,q)&&MatchPointShadowFacesV1(p,q,reuse),"revision match");
    for(unsigned f=0;f<6;++f)check(reuse[f]==(f!=0),"only changed face invalidated");
    for(auto& x:c)if(x.id==1)x.bounds={{-.1f,2,-.1f},{.1f,3,.1f}};
    check(BuildPointShadowPlanV1(d,c,q)&&MatchPointShadowFacesV1(p,q,reuse),"moved caster");
    for(unsigned f=0;f<6;++f)check(reuse[f]==(f!=0&&f!=2),"old and new faces dirty");
    auto moved=d;moved.position[0]=.1f;
    check(BuildPointShadowPlanV1(moved,c,q)&&MatchPointShadowFacesV1(p,q,reuse)&&all(false),"moved light invalidates all");
    moved=d;++moved.rasterRevision;
    check(BuildPointShadowPlanV1(moved,c,q)&&MatchPointShadowFacesV1(p,q,reuse)&&all(false),"raster revision invalidates all");
    auto bad=d;bad.maxReferences=1;
    const auto old=q.indices;check(!BuildPointShadowPlanV1(bad,c,q)&&q.indices==old,"budget transactional");
    bad=d;bad.radius=std::numeric_limits<float>::quiet_NaN();check(!BuildPointShadowPlanV1(bad,c,q)&&q.indices==old,"NaN transactional");
    c.push_back(c.back());check(!BuildPointShadowPlanV1(d,c,q)&&q.indices==old,"duplicate transactional");c.pop_back();
    // Independent point-membership oracle: any sampled point inside the
    // spherical light and guarded face must retain its enclosing caster.
    std::mt19937 rng(62);std::uniform_real_distribution<float> pos(-14,14),size(0,4),u(0,1);
    std::uint64_t checked=0,refs=0,naive=0;
    for(unsigned trial=0;trial<20;++trial){
        d.position={pos(rng),pos(rng),pos(rng)};d.radius=10;d.guardTexels=trial%5;
        c.clear();
        for(unsigned i=0;i<300;++i){
            ShadowCasterV1 x;x.id=i+1;x.contentRevision=1;
            for(unsigned j=0;j<3;++j){x.bounds.min[j]=d.position[j]+pos(rng);x.bounds.max[j]=x.bounds.min[j]+size(rng);}
            c.push_back(x);
        }
        check(BuildPointShadowPlanV1(d,c,p),"random plan");
        refs+=p.indices.size();naive+=6*c.size();
        const double g=1.0+2.0*d.guardTexels/d.faceTexels;
        for(const auto& x:c)for(unsigned s=0;s<40;++s){
            double v[3],r2=0;
            for(unsigned j=0;j<3;++j){v[j]=double(x.bounds.min[j])+u(rng)*(double(x.bounds.max[j])-x.bounds.min[j])-d.position[j];r2+=v[j]*v[j];}
            if(r2>double(d.radius)*d.radius)continue;
            for(unsigned f=0;f<6;++f){
                unsigned k=f/2;double z=(f%2?-1:1)*v[k];
                if(z<0)continue;
                bool inside=true;for(unsigned j=0;j<3;++j)if(j!=k&&std::abs(v[j])>g*z)inside=false;
                if(inside){++checked;check(has(p,f,x.id),"point oracle conservative");}
            }
        }
    }
    std::cout<<"Point shadow planner: "<<checked<<" sampled face memberships, "<<refs<<"/"<<naive<<" caster-face references, failures="<<failures<<"\n";
    return failures?1:0;
}
