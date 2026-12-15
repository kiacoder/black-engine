#include "black_horizon_shadow_pages.h"
#include "black_mesh_shadow_source_ranges.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>
#include <random>
#include <vector>
using namespace black::horizon;
using Clock=std::chrono::steady_clock;
static int failures=0;
void check(bool pass,const char* name){if(!pass){++failures;std::cerr<<"FAIL "<<name<<"\n";}}
bool same(const DirectionalShadowPlanV1& a,const DirectionalShadowPlanV1& b){
    if(a.right!=b.right||a.up!=b.up||a.forward!=b.forward||a.minDepth!=b.minDepth||
        a.maxDepth!=b.maxDepth||a.offsets!=b.offsets||a.indices!=b.indices||
        a.casters!=b.casters||a.pages.size()!=b.pages.size())return false;
    for(unsigned i=0;i<a.pages.size();++i){
        const auto& x=a.pages[i];const auto& y=b.pages[i];
        if(x.key!=y.key||x.minX!=y.minX||x.maxX!=y.maxX||x.minY!=y.minY||x.maxY!=y.maxY||
            x.guardWorld!=y.guardWorld||x.texelWorld!=y.texelWorld)return false;
    }
    return true;
}
unsigned count(const std::vector<std::uint8_t>& flags){return unsigned(std::count(flags.begin(),flags.end(),1));}
double dot(const Float3& x,const std::array<double,3>& y){return double(x[0])*y[0]+double(x[1])*y[1]+double(x[2])*y[2];}
static void endpointOracle(){
    using namespace black;
    std::mt19937 rng(2519);
    std::uniform_real_distribution<float> jitter(-.4f,.4f),coeff(-2,2);
    std::uint64_t flat=0,adaptive=0,endpoint=0,prepared=0;
    unsigned cases=0;
    for(unsigned layout=0;layout<12;++layout){
        mesh::ShadowSourceRangesV1 source;
        const unsigned n=layout==0?1:layout==1?9:layout==2?257:1024;
        for(unsigned i=0;i<n;++i){
            mesh::ShadowSourceRangeV1 a{};a.firstIndex=i*192;a.indexCount=i+1==n?9:192;
            for(unsigned j=0;j<3;++j){
                const float v=layout%2?coeff(rng)*10:float(i%128)*.2f-12.f+jitter(rng);
                a.lo[j]=v-.2f;a.hi[j]=v+.2f;
            }
            source.ranges.push_back(a);
        }
        check(mesh::BuildShadowSourceHierarchyV1(source.ranges,source.nodes),"endpoint build");
        for(unsigned k=0;k<300;++k){
            math::Mat4 m{};for(unsigned j=0;j<4;++j)m.at(j,j)=1;
            if(k%7==0)m.at(3,0)=100;
            else if(k%7==1)m.at(0,0)=m.at(1,1)=.01f;
            else for(unsigned j=0;j<4;++j)for(unsigned a=0;a<2;++a)m.at(j,a)=coeff(rng);
            if(k%11==0)m.at(0,3)=.001f;
            unsigned first=0,last=0;bool seen=false;
            for(const auto& a:source.ranges){
                ++flat;
                if(mesh::ShadowSourceRangeOutsideV1(a,m))continue;
                if(!seen){first=a.firstIndex;seen=true;}last=a.firstIndex+a.indexCount;
            }
            mesh::ShadowSourceTraversalV1 old{},fast{};
            unsigned af=0,al=0;bool as=false;
            check(mesh::VisitShadowSourceAdaptiveV1(source,m,old,[&](const auto& a,unsigned,bool outside){
                if(!outside){if(!as){af=a.firstIndex;as=true;}al=a.firstIndex+a.indexCount;}return true;
            }),"adaptive envelope");
            unsigned f=0,c=0;
            check(mesh::FindShadowSourceEnvelopeV1(source,m,f,c,fast),"endpoint search");
            check(f==first&&c==last-first&&af==first&&al==last,"endpoint exact flat/adaptive");
            mesh::ShadowSourceTraversalV1 prep{};unsigned pf=0,pc=0;
            check(mesh::FindShadowSourcePreparedEnvelopeV1(source,m,pf,pc,prep)&&pf==f&&pc==c,"prepared endpoint exact");
            const mesh::ShadowEnvelopeProjectionV1 projection(m);
            if(projection.valid)for(const auto& a:source.ranges)
                check(projection.Classify(a)==mesh::ClassifyShadowSourceRangeV1(a,m),"prepared classification exact");
            adaptive+=old.boundsTests;endpoint+=fast.boundsTests;prepared+=prep.boundsTests;++cases;
        }
    }
    check(endpoint<adaptive,"endpoint fewer bound tests aggregate");
    std::cout<<"ENDPOINT cases="<<cases<<" flat="<<flat<<" adaptive="<<adaptive<<" endpoint="<<endpoint<<" prepared="<<prepared<<"\n";
}
static void preparedTimingOracle(){
    using namespace black;
    using namespace black::mesh;
    std::mt19937 rng(2626);
    std::uniform_real_distribution<float> f(-1,1);
    std::vector<math::Mat4> matrices;
    for(unsigned i=0;i<512;++i){
        math::Mat4 m{};for(unsigned j=0;j<4;++j)m.at(j,j)=1;
        for(unsigned j=0;j<3;++j)for(unsigned a=0;a<2;++a)m.at(j,a)=f(rng)*.15f;
        m.at(3,0)=f(rng)*3;m.at(3,1)=f(rng)*3;
        if(i%8==0)m.at(3,0)=100;
        if(i%8==1){m.at(0,0)=.001f;m.at(1,1)=.001f;m.at(2,0)=m.at(2,1)=m.at(0,1)=m.at(1,0)=0;m.at(3,0)=m.at(3,1)=0;}
        matrices.push_back(m);
    }
    for(unsigned shuffled=0;shuffled<2;++shuffled){
        ShadowSourceRangesV1 source;
        for(unsigned i=0;i<4096;++i){
            ShadowSourceRangeV1 r{};r.firstIndex=i*192;r.indexCount=i==4095?9:192;
            const std::array<float,3> v={shuffled?f(rng)*40:float(i/64)-32,
                f(rng)*3,shuffled?f(rng)*40:float(i%64)-32};
            for(unsigned j=0;j<3;++j){r.lo[j]=v[j]-.2f;r.hi[j]=v[j]+.2f;}
            source.ranges.push_back(r);
        }
        check(BuildShadowSourceHierarchyV1(source.ranges,source.nodes),"prepared timing build");
        // Nonfinite, large and near-guard inputs exercise the fail-open policy.
        auto edge=matrices.front();edge.at(0,0)=std::numeric_limits<float>::infinity();
        auto huge=matrices.front();huge.at(0,0)=(std::numeric_limits<float>::max)();
        auto nan=matrices.front();nan.at(3,1)=std::numeric_limits<float>::quiet_NaN();
        for(const auto& m:{edge,huge,nan}){
            unsigned a=0,b=0,c=0,d=0;ShadowSourceTraversalV1 x{},y{};
            check(FindShadowSourceEnvelopeV1(source,m,a,b,x)&&FindShadowSourcePreparedEnvelopeV1(source,m,c,d,y)&&a==c&&b==d,"prepared extreme fallback");
        }
        std::vector<double> timings[2];std::uint64_t referenceHash=0;
        for(unsigned run=0;run<8;++run){
            const bool prepared=(run%4==1||run%4==2);
            std::uint64_t hash=1469598103934665603ull,checks=0;
            const auto start=Clock::now();
            for(unsigned repeat=0;repeat<3;++repeat)for(const auto& m:matrices){
                unsigned first=0,count=0;ShadowSourceTraversalV1 stats{};
                const bool ok=prepared?FindShadowSourcePreparedEnvelopeV1(source,m,first,count,stats):
                    FindShadowSourceEnvelopeV1(source,m,first,count,stats);
                if(!ok){check(false,"prepared timed query");return;}
                hash=(hash^first)*1099511628211ull;hash=(hash^count)*1099511628211ull;
                checks+=stats.boundsTests;
            }
            const auto ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
            timings[prepared].push_back(ms);
            if(run==0)referenceHash=hash;
            check(hash==referenceHash,"prepared timing hash exact");
            std::cout<<"PREPARED_TIMING layout="<<shuffled<<" run="<<run<<" prepared="<<prepared
                <<" queries="<<matrices.size()*3<<" checks="<<checks<<" ms="<<ms<<" hash="<<hash<<"\n";
        }
        for(auto& times:timings)std::sort(times.begin(),times.end());
        std::cout<<"PREPARED_MEDIAN layout="<<shuffled<<" original_ms="<<(timings[0][1]+timings[0][2])/2
            <<" prepared_ms="<<(timings[1][1]+timings[1][2])/2<<"\n";
    }
}
static void continuousTentOracle(){
    // Constant binary shadow mask, no depth changes or page boundary:
    // fractional weighting must preserve uniform visibility and remain
    // continuous when a tap enters/leaves the five-sample support.
    auto eval=[](double u,double v,int mask){
        double sum=0,weight=0;const int ix=int(std::floor(u)),iy=int(std::floor(v));
        for(int y=-2;y<=2;++y)for(int x=-2;x<=2;++x){
            const auto w=(std::max)(0.,2.5-std::abs(ix+x+.5-u))*(std::max)(0.,2.5-std::abs(iy+y+.5-v));
            const bool lit=mask==1||(mask==2&&ix+x+iy+y>=0);
            weight+=w;sum+=lit?w:0.;
        }
        return sum/weight;
    };
    for(int j=-20;j<=20;++j)for(int i=-20;i<=20;++i){
        const double u=i*.1,v=j*.1;
        check(eval(u,v,0)==0&&eval(u,v,1)==1,"continuous tent constant visibility");
        const double a=eval(u,v,2);check(a>=0&&a<=1,"continuous tent bounded");
    }
    for(int k=-4;k<=4;++k){
        check(std::abs(eval(k-1.e-7,.37,2)-eval(k+1.e-7,.37,2))<1.e-6,"continuous tent horizontal boundary");
        check(std::abs(eval(.37,k-1.e-7,2)-eval(.37,k+1.e-7,2))<1.e-6,"continuous tent vertical boundary");
    }
    std::cout<<"CONTINUOUS_TENT oracle passed\n";
}
int main(){
    continuousTentOracle();
    endpointOracle();
    preparedTimingOracle();
    std::cout<<std::unitbuf;
    DirectionalShadowDescV1 d;d.directionToLight={0,0,1};d.finestTexelWorld=.03125;d.levels=3;d.pagesPerAxis=8;
    d.receiverBounds={{-100,-100,-100},{100,100,100}};
    // right=+Y, up=+X, forward=-Z. Edge at 4 world metres
    // with a two-texel guard. Tall offscreen casters must not disappear.
    std::vector<ShadowCasterV1> c={
        {1,1,{{-1,-1,50},{1,1,60}}},
        {2,1,{{4,4,2},{4,4,2}}},
        {3,1,{{-1,4.0625f,1},{1,4.0625f,3}}},
        {4,1,{{500,500,-1},{501,501,1}}},
        {5,1,{{-2,-2,150},{2,2,160}}}};
    DirectionalShadowPlanV1 p,ref;
    check(BuildDirectionalShadowPlanV1(d,c,p),"initial fast");
    auto slow=d;slow.fastAssignment=false;
    check(BuildDirectionalShadowPlanV1(slow,c,ref)&&same(p,ref),"boundary reference exact");
    // Project Horizon's 3x3 windows preserve the one-page minimum reach of
    // the old 4x4 layout while allowing larger 1024-texel pages at four levels.
    auto compact=d;compact.pagesPerAxis=3;compact.levels=4;compact.pageTexels=1024;
    compact.finestTexelWorld=2.0/1024.0;
    DirectionalShadowPlanV1 compactPlan,compactReference;
    check(BuildDirectionalShadowPlanV1(compact,c,compactPlan)&&compactPlan.pages.size()==36,
        "3x3 1024-texel four-level plan");
    auto compactSlow=compact;compactSlow.fastAssignment=false;
    check(BuildDirectionalShadowPlanV1(compactSlow,c,compactReference)&&same(compactPlan,compactReference),
        "3x3 exact page assignment");
    std::array<std::uint32_t,36> compactSlots{};
    for(unsigned i=0;i<compactSlots.size();++i)compactSlots[i]=i;
    ShadowClipmapTableV1 compactTable{};
    check(PackShadowClipmapTableV1(compactPlan,compactSlots,6,6,1,1.e-5f,compactTable)&&
        compactTable.layout==std::array<std::uint32_t,4>{4,3,6,36},
        "3x3 receiver table packing");
    for(unsigned l=0;l<4;++l)for(unsigned j=0;j<9;++j){
        const unsigned slotIndex=l*16+j;
        check(compactTable.slots[slotIndex/4][slotIndex%4]==compactSlots[l*9+j],
            "3x3 reserved 16-slot level stride");
    }
    std::vector<std::uint8_t> compactDemand;
    check(SelectDirectionalShadowHierarchyDemandV1(compactPlan,compactDemand)&&compactDemand.size()==36,
        "3x3 hierarchy demand");
    auto compactMoved=compact;compactMoved.cameraPosition={.125f,.125f,0};
    DirectionalShadowPlanV1 compactPan;std::vector<std::uint32_t> compactOldPages;
    check(PanDirectionalShadowPlanV1(compactMoved,compactPlan,compactPan,compactOldPages)&&
        compactPan.pages.size()==36&&compactOldPages.size()==36,
        "3x3 incremental pan");
    auto invalidCompact=compact;invalidCompact.pagesPerAxis=5;
    check(!BuildDirectionalShadowPlanV1(invalidCompact,c,compactReference),
        "unsupported odd clipmap side rejected");
    unsigned border=0,upstream=0,far=0,guard=0;
    for(unsigned i=0;i<p.pages.size();++i)if(p.pages[i].key.level==0){
        for(auto index:ShadowPageCastersV1(p,i)){
            border+=index==1;upstream+=index==4;far+=index==3;
            if(index==2&&p.pages[i].key.x==0)++guard;
        }
    }
    check(border==4&&upstream==4&&!far&&guard>0,"closed edges, guard and upstream caster inclusion");
    check(p.minDepth<-160&&p.maxDepth>100,"global caster depth range");
    std::array<double,16> matrix{};
    for(unsigned i=0;i<p.pages.size();++i){
        check(DirectionalShadowPageMatrixV1(p,i,matrix),"page orthographic transform");
        const auto& page=p.pages[i];
        for(unsigned corner=0;corner<8;++corner){
            const double x=corner&1?page.maxX+page.guardWorld:page.minX-page.guardWorld,
                y=corner&2?page.maxY+page.guardWorld:page.minY-page.guardWorld,
                z=corner&4?p.maxDepth:p.minDepth;
            std::array<double,4> world{0,0,0,1},clip{};
            for(unsigned k=0;k<3;++k)world[k]=x*p.right[k]+y*p.up[k]+z*p.forward[k];
            for(unsigned j=0;j<4;++j)for(unsigned k=0;k<4;++k)clip[j]+=world[k]*matrix[k*4+j];
            check(std::abs(clip[0]-(corner&1?1.:-1.))<1.e-10&&
                std::abs(clip[1]-(corner&2?1.:-1.))<1.e-10&&
                std::abs(clip[2]-(corner&4?1.:0.))<1.e-10&&clip[3]==1,
                "guarded page clip corners and forward depth");
        }
    }
    auto savedMatrix=matrix;
    check(!DirectionalShadowPageMatrixV1(p,unsigned(p.pages.size()),matrix)&&matrix==savedMatrix,"invalid page transactional");
    std::vector<std::uint8_t> reusable;
    check(MatchDirectionalShadowPagesV1(p,p,reusable)&&count(reusable)==p.pages.size(),"static reuse");
    auto moved=d;moved.cameraPosition={.125f,.125f,0};
    DirectionalShadowPlanV1 small,shift;
    check(BuildDirectionalShadowPlanV1(moved,c,small)&&same(p,small),"sub-page movement stable");
    moved.cameraPosition={0,4.125f,0};
    check(BuildDirectionalShadowPlanV1(moved,c,shift)&&MatchDirectionalShadowPagesV1(p,shift,reusable)&&
        count(reusable)==p.pages.size()-d.pagesPerAxis,"one finest-level page column invalidated");
    std::cout<<"BEP022 one-page shift reused="<<count(reusable)<<"/"<<p.pages.size()<<"\n";
    auto changed=c;++changed[0].contentRevision;
    DirectionalShadowPlanV1 edit;
    check(BuildDirectionalShadowPlanV1(d,changed,edit)&&MatchDirectionalShadowPagesV1(p,edit,reusable),"revision match");
    unsigned dirty=0;
    for(unsigned i=0;i<p.pages.size();++i){
        auto list=ShadowPageCastersV1(p,i);bool contains=std::find(list.begin(),list.end(),0)!=list.end();
        check(bool(reusable[i])!=contains,"revision invalidates exactly affected pages");dirty+=!reusable[i];
    }
    std::cout<<"BEP022 caster edit dirty="<<dirty<<"/"<<p.pages.size()<<"\n";
    changed=c;changed[0].bounds.min[0]+=12.f;changed[0].bounds.max[0]+=12.f;
    check(BuildDirectionalShadowPlanV1(d,changed,edit)&&MatchDirectionalShadowPagesV1(p,edit,reusable),"moving caster reuse");
    for(unsigned i=0;i<p.pages.size();++i){
        auto before=ShadowPageCastersV1(p,i),after=ShadowPageCastersV1(edit,i);
        bool affected=std::find(before.begin(),before.end(),0)!=before.end()||std::find(after.begin(),after.end(),0)!=after.end();
        check(bool(reusable[i])!=affected,"moving caster invalidates old and new footprints");
    }
    changed=c;changed[0].bounds.min[0]+=0.1f;changed[0].bounds.max[0]+=0.1f;
    check(BuildDirectionalShadowPlanV1(d,changed,edit)&&MatchDirectionalShadowPagesV1(p,edit,reusable)&&
        count(reusable)<p.pages.size(),"bounds change invalidates even if revision unchanged");
    changed=c;changed.erase(changed.begin());
    check(BuildDirectionalShadowPlanV1(d,changed,edit)&&MatchDirectionalShadowPagesV1(p,edit,reusable)&&
        count(reusable)==p.pages.size()-dirty,"removed caster invalidates exact affected pages");
    changed=c;changed[4].bounds.max[2]=170;
    check(BuildDirectionalShadowPlanV1(d,changed,edit)&&MatchDirectionalShadowPagesV1(p,edit,reusable)&&
        count(reusable)==0,"depth range change invalidates all");
    auto rotated=d;rotated.directionToLight={.3f,.8f,.5f};
    check(BuildDirectionalShadowPlanV1(rotated,c,edit)&&MatchDirectionalShadowPagesV1(p,edit,reusable)&&
        count(reusable)==0,"light direction invalidates all");
    // Capacity failure, malformed input, duplicate identity, invalid light.
    auto invalid=d;invalid.maxReferences=1;
    check(!BuildDirectionalShadowPlanV1(invalid,c,ref)&&same(p,ref),"capacity failure transactional");
    invalid=d;invalid.directionToLight={0,0,0};
    check(!BuildDirectionalShadowPlanV1(invalid,c,ref)&&same(p,ref),"zero light rejected");
    invalid=d;invalid.cameraPosition[0]=std::numeric_limits<float>::infinity();
    check(!BuildDirectionalShadowPlanV1(invalid,c,ref)&&same(p,ref),"invalid camera rejected");
    changed=c;changed[1].id=changed[0].id;
    check(!BuildDirectionalShadowPlanV1(d,changed,ref)&&same(p,ref),"duplicate caster rejected");
    changed=c;changed[1].bounds.min[0]=5;
    check(!BuildDirectionalShadowPlanV1(d,changed,ref)&&same(p,ref),"invalid bounds rejected");
    auto bad=p;bad.indices[0]=99999999;auto saved=reusable;
    check(!MatchDirectionalShadowPagesV1(bad,p,reusable)&&reusable==saved,"malformed CSR transactional");
    // Random camera and sun directions, independent corner membership check.
    std::mt19937 rng(822);
    auto rnd=[&](float a,float b){return std::uniform_real_distribution<float>(a,b)(rng);};
    std::vector<ShadowCasterV1> scene(10000);
    for(unsigned i=0;i<scene.size();++i){
        auto& e=scene[i];e.id=i+1;e.contentRevision=1;
        for(int j=0;j<3;++j){e.bounds.min[j]=rnd(-180,180);e.bounds.max[j]=e.bounds.min[j]+rnd(0,5);}
    }
    d={};d.receiverBounds={{-250,-250,-250},{250,250,250}};
    d.directionToLight={.3f,.8f,.5f};d.cameraPosition={-12,5,4};
    double fastMs=0,slowMs=0;
    for(unsigned frame=0;frame<4;++frame){
        if(frame){d.cameraPosition={rnd(-80,80),rnd(-80,80),rnd(-80,80)};
            d.directionToLight={rnd(-1,1),rnd(-1,1),rnd(-1,1)};}
        auto t=Clock::now();check(BuildDirectionalShadowPlanV1(d,scene,p),"stress fast");
        fastMs+=std::chrono::duration<double,std::milli>(Clock::now()-t).count();
        slow=d;slow.fastAssignment=false;t=Clock::now();
        check(BuildDirectionalShadowPlanV1(slow,scene,ref)&&same(p,ref),"stress exact CSR");
        slowMs+=std::chrono::duration<double,std::milli>(Clock::now()-t).count();
        for(unsigned page=0;page<p.pages.size();page+=61){
            check(DirectionalShadowPageMatrixV1(p,page,matrix),"rotated page matrix");
            const auto& a=p.pages[page];
            const double x=(a.minX+a.maxX)*.5,y=(a.minY+a.maxY)*.5,z=(p.minDepth+p.maxDepth)*.5;
            std::array<double,4> world{0,0,0,1},clip{};
            for(unsigned k=0;k<3;++k)world[k]=x*p.right[k]+y*p.up[k]+z*p.forward[k];
            for(unsigned j=0;j<4;++j)for(unsigned k=0;k<4;++k)clip[j]+=world[k]*matrix[k*4+j];
            check(std::abs(clip[0])<1.e-10&&std::abs(clip[1])<1.e-10&&
                std::abs(clip[2]-.5)<1.e-10&&clip[3]==1,"rotated projection center");
        }
        // A corner of any caster whose projection lands in a guarded page
        // must be in that page's list, independently of projected AABB.
        for(unsigned i=0;i<scene.size();i+=97){
            const auto& b=scene[i].bounds;
            for(unsigned mask=0;mask<8;++mask){
                Float3 corner{};for(unsigned j=0;j<3;++j)corner[j]=(mask&(1u<<j))?b.max[j]:b.min[j];
                double x=dot(corner,p.right),y=dot(corner,p.up),z=dot(corner,p.forward);
                check(z>=p.minDepth&&z<=p.maxDepth,"corner depth");
                for(unsigned page=0;page<p.pages.size();++page){
                    const auto& a=p.pages[page];
                    if(x<a.minX-a.guardWorld||x>a.maxX+a.guardWorld||y<a.minY-a.guardWorld||y>a.maxY+a.guardWorld)continue;
                    auto list=ShadowPageCastersV1(p,page);
                    check(std::binary_search(list.begin(),list.end(),i),"independent corner membership");
                }
            }
        }
        std::cout<<"BEP022 stress frame="<<frame<<" casters="<<scene.size()<<" pages="<<p.pages.size()
            <<" refs="<<p.indices.size()<<" brute_tests="<<ref.overlapTests<<" fast_tests="<<p.overlapTests<<"\n";
    }
    std::cout<<"BEP022 mean brute_ms="<<slowMs/4<<" fast_ms="<<fastMs/4<<" failures="<<failures<<"\n";

    // Repeated pans in a fixed light basis. Check exact CSR, matrices,
    // projected bounds, incoming assignments and transactional failure.
    d={};d.receiverBounds={{-250,-250,-250},{250,250,250}};
    d.directionToLight={.3f,.8f,.5f};d.cameraPosition={-12,5,4};
    check(BuildDirectionalShadowPlanV1(d,scene,p),"pan seed");
    double panMs=0,fullMs=0;std::uint64_t panTests=0,fullTests=0,incomingRefs=0,reused=0;
    for(unsigned frame=0;frame<12;++frame){
        if(frame==8){d.cameraPosition={-200,-220,230};}
        else if(frame==9){d.finestTexelWorld*=2;}
        else if(frame==10){d.finestTexelWorld*=.5;}
        else{d.cameraPosition[0]+=3.25f;d.cameraPosition[1]-=1.75f;d.cameraPosition[2]+=.5f;}
        DirectionalShadowPlanV1 pan;
        std::vector<std::uint32_t> mapping;
        auto t=Clock::now();bool ok=PanDirectionalShadowPlanV1(d,p,pan,mapping);
        panMs+=std::chrono::duration<double,std::milli>(Clock::now()-t).count();
        t=Clock::now();check(BuildDirectionalShadowPlanV1(d,scene,ref),"pan full rebuild");
        fullMs+=std::chrono::duration<double,std::milli>(Clock::now()-t).count();
        if(!ok||!same(pan,ref)){check(false,"pan exact CSR");break;}
        check(mapping.size()==pan.pages.size(),"pan mapping count");
        std::vector<std::uint8_t> reuse;
        check(MatchDirectionalShadowPagesV1(p,ref,reuse),"pan independent reuse");
        for(unsigned i=0;i<mapping.size();++i){
            check(bool(mapping[i]!=UINT32_MAX)==bool(reuse[i]),"pan exact reuse eligibility");
            if(mapping[i]!=UINT32_MAX)check(p.pages[mapping[i]].key==pan.pages[i].key,"pan old page key");
            else incomingRefs+=ShadowPageCastersV1(pan,i).size();
        }
        check(pan.reusedAssignments==count(reuse),"pan reuse count");
        panTests+=pan.overlapTests;fullTests+=ref.overlapTests;reused+=pan.reusedAssignments;
        std::cout<<"BEP034 frame="<<frame<<" retained="<<pan.reusedAssignments<<"/"<<pan.pages.size()
            <<" overlap_tests="<<pan.overlapTests<<" full="<<ref.overlapTests<<"\n";
        auto bad=d;bad.maxReferences=1;auto savedMapping=mapping;
        if(pan.indices.size()>1)check(!PanDirectionalShadowPlanV1(bad,p,pan,mapping)&&same(pan,ref)&&mapping==savedMapping,"pan capacity transactional");
        bad=d;bad.directionToLight={0,0,1};
        check(!PanDirectionalShadowPlanV1(bad,p,pan,mapping)&&same(pan,ref)&&mapping==savedMapping,"pan light change rejected");
        bad=d;bad.receiverBounds.max[0]+=1;
        check(!PanDirectionalShadowPlanV1(bad,p,pan,mapping)&&same(pan,ref)&&mapping==savedMapping,"pan domain change rejected");
        auto malformed=p;malformed.indices.push_back(UINT32_MAX);
        check(!PanDirectionalShadowPlanV1(d,malformed,pan,mapping)&&same(pan,ref)&&mapping==savedMapping,"pan malformed CSR");
        p=std::move(pan);
    }
    check(reused&&incomingRefs&&panTests<fullTests,"pan meaningful reuse and populated incoming pages");
    std::cout<<"BEP034 total_reused="<<reused<<" incoming_refs="<<incomingRefs<<" full_tests="<<fullTests
        <<" pan_tests="<<panTests<<" full_mean_ms="<<fullMs/12<<" pan_mean_ms="<<panMs/12<<"\n";
    // BEP037: explicit clear-tile alias only, never alias occupied pages.
    DirectionalShadowDescV1 aliasDesc;
    aliasDesc.directionToLight={0,0,1};aliasDesc.pagesPerAxis=4;aliasDesc.levels=4;
    aliasDesc.finestTexelWorld=.03125;
    aliasDesc.receiverBounds={{-100,-100,-100},{100,100,100}};
    const ShadowCasterV1 aliasCaster{1,1,{{.5f,.5f,1},{1,1,2}}};
    DirectionalShadowPlanV1 aliasPlan;
    check(BuildDirectionalShadowPlanV1(aliasDesc,std::span(&aliasCaster,1),aliasPlan),"alias sparse plan");
    std::array<std::uint32_t,64> slots;
    unsigned next=0,empty=0,occupied=UINT32_MAX;
    for(unsigned i=0;i<64;++i){
        if(ShadowPageCastersV1(aliasPlan,i).empty()){slots[i]=63;++empty;}
        else{slots[i]=next++;occupied=i;}
    }
    check(empty>1&&occupied!=UINT32_MAX,"alias test populated and empty pages");
    ShadowClipmapTableV1 table;
    check(PackShadowClipmapTableV1(aliasPlan,slots,8,8,2,.0001f,table,63),"alias pack");
    const auto savedTable=table.slots;
    check(!PackShadowClipmapTableV1(aliasPlan,slots,8,8,2,.0001f,table)&&table.slots==savedTable,"alias opt-in transactional");
    auto badSlots=slots;badSlots[occupied]=63;
    check(!PackShadowClipmapTableV1(aliasPlan,badSlots,8,8,2,.0001f,table,63)&&table.slots==savedTable,"occupied alias rejected");
    check(!PackShadowClipmapTableV1(aliasPlan,slots,8,8,2,.0001f,table,64)&&table.slots==savedTable,"out of range alias rejected");
    auto badPlan=aliasPlan;badPlan.offsets.pop_back();
    check(!PackShadowClipmapTableV1(badPlan,slots,8,8,2,.0001f,table,63)&&table.slots==savedTable,"alias malformed CSR rejected");
    std::cout<<"BEP037 empty="<<empty<<" occupied="<<next<<" physical="<<next+1<<"\n";
    // BEP037-B: receiver choice is exactly the first covering page,
    // even when the coarse window is not centred on the fine window.
    unsigned omitted=0,points=0;
    for(unsigned step:{1u,2u})for(float x:{-9.25f,-4.f,-.01f,0.f,3.99f,4.f,9.25f})for(float y:{-8.f,-.01f,0.f,4.f,8.f}){
        aliasDesc.levelExponentStep=step;
        aliasDesc.cameraPosition={x,y,0};
        check(BuildDirectionalShadowPlanV1(aliasDesc,std::span(&aliasCaster,1),aliasPlan),"demand plan");
        std::vector<std::uint8_t> demand;
        if(!SelectDirectionalShadowHierarchyDemandV1(aliasPlan,demand)){check(false,"demand classification");continue;}
        omitted+=unsigned(std::count(demand.begin(),demand.end(),0));
        const auto lookup=[&](float a,float b,bool reduced){
            for(unsigned i=0;i<aliasPlan.pages.size();++i){
                const auto& q=aliasPlan.pages[i];
                if(reduced&&!demand[i])continue;
                const float size=float(q.texelWorld)*aliasDesc.pageTexels;
                if(std::floor(a/size)==float(q.key.x)&&std::floor(b/size)==float(q.key.y))return i;
            }
            return UINT32_MAX;
        };
        for(const auto& q:aliasPlan.pages){
            for(float a:{float(q.minX),std::nextafter(float(q.minX),-INFINITY),std::nextafter(float(q.maxX),-INFINITY),float(q.maxX),float((q.minX+q.maxX)*.5)})
            for(float b:{float(q.minY),std::nextafter(float(q.minY),-INFINITY),std::nextafter(float(q.maxY),-INFINITY),float(q.maxY),float((q.minY+q.maxY)*.5)}){
                check(lookup(a,b,false)==lookup(a,b,true),"demand exact receiver page");++points;
            }
        }
        // Near signed zero, differently scaled divisions can round
        // differently (or flush subnormals). Exercise all small magnitudes.
        for(int a=-64;a<=64;++a)for(int b=-64;b<=64;++b){
            const float u=a*std::numeric_limits<float>::denorm_min(),
                        v=b*std::numeric_limits<float>::denorm_min();
            check(lookup(u,v,false)==lookup(u,v,true),"demand subnormal receiver");++points;
        }
        auto bad=aliasPlan;bad.pages[0].maxX+=.25;
        auto saved=demand;
        check(!SelectDirectionalShadowHierarchyDemandV1(bad,demand)&&saved==demand,"demand malformed grid transactional");
    }
    check(omitted>0,"demand omitted coarse pages");
    aliasDesc.levelExponentStep=2;
    aliasDesc.cameraPosition={-5,2,0};
    DirectionalShadowPlanV1 wide,wideBrute,widePan;
    check(BuildDirectionalShadowPlanV1(aliasDesc,std::span(&aliasCaster,1),wide),"wide build");
    check(wide.pages.size()==64&&wide.pages.back().texelWorld==64*aliasDesc.finestTexelWorld,"wide extent");
    aliasDesc.fastAssignment=false;
    check(BuildDirectionalShadowPlanV1(aliasDesc,std::span(&aliasCaster,1),wideBrute)&&same(wide,wideBrute),"wide assignment equality");
    aliasDesc.fastAssignment=true;aliasDesc.cameraPosition={5,-2,0};
    std::vector<std::uint32_t> wideMapping;
    check(PanDirectionalShadowPlanV1(aliasDesc,wide,widePan,wideMapping),"wide pan");
    check(BuildDirectionalShadowPlanV1(aliasDesc,std::span(&aliasCaster,1),wideBrute)&&same(widePan,wideBrute),"wide pan equality");
    // Equal world-space coverage with independently selectable atlas resolution.
    auto resolutionDesc=aliasDesc;
    resolutionDesc.cameraPosition={-5,2,0};
    DirectionalShadowPlanV1 baseline;
    check(BuildDirectionalShadowPlanV1(resolutionDesc,std::span(&aliasCaster,1),baseline),"resolution baseline");
    for(unsigned texels:{256u,512u}){
        auto fineDesc=resolutionDesc;fineDesc.pageTexels=texels;
        fineDesc.finestTexelWorld=resolutionDesc.finestTexelWorld*128.0/texels;
        DirectionalShadowPlanV1 fine,brute;
        check(BuildDirectionalShadowPlanV1(fineDesc,std::span(&aliasCaster,1),fine),"resolution build");
        fineDesc.fastAssignment=false;
        check(BuildDirectionalShadowPlanV1(fineDesc,std::span(&aliasCaster,1),brute)&&same(fine,brute),"resolution assignment");
        std::vector<std::uint8_t> demand;
        check(SelectDirectionalShadowHierarchyDemandV1(fine,demand),"resolution demand");
        for(unsigned i=0;i<fine.pages.size();++i){
            const auto& a=fine.pages[i];const auto& b=baseline.pages[i];
            check(a.key==b.key&&a.minX==b.minX&&a.maxX==b.maxX&&a.minY==b.minY&&a.maxY==b.maxY&&a.texelWorld*texels==b.texelWorld*128,"resolution coverage");
        }
        std::vector<std::uint32_t> physical(fine.pages.size());
        for(unsigned i=0;i<physical.size();++i)physical[i]=i;
        ShadowClipmapTableV1 packed{};
        check(PackShadowClipmapTableV1(fine,physical,8,8,2,.0001f,packed)&&packed.params[2]==float(texels),"resolution table");
        fineDesc.fastAssignment=true;fineDesc.cameraPosition={5,-2,0};
        std::vector<std::uint32_t> reuse;
        DirectionalShadowPlanV1 pan;
        check(PanDirectionalShadowPlanV1(fineDesc,fine,pan,reuse),"resolution pan");
        check(BuildDirectionalShadowPlanV1(fineDesc,std::span(&aliasCaster,1),brute)&&same(pan,brute),"resolution pan exact");
    }
    aliasDesc.levelExponentStep=0;
    check(!BuildDirectionalShadowPlanV1(aliasDesc,std::span(&aliasCaster,1),wideBrute)&&same(widePan,wideBrute),"invalid step transactional");
    check(!PanDirectionalShadowPlanV1(aliasDesc,wide,wideBrute,wideMapping)&&same(widePan,wideBrute),"invalid pan step transactional");
    std::cout<<"BEP037B omitted="<<omitted<<" receiver_checks="<<points<<"\n";
    return failures?1:0;
}
