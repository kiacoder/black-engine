// GPU and validation tests for variable regional layouts and coherent atlas publication.
#include "black_horizon_gi_camera_demand.h"
#include "black_horizon_gi_world_field.h"
#include <thread>
#include "black_horizon_gi_probes.h"
#include "rhi_test_common.h"
#include <iostream>
using namespace black::horizon;
using namespace black::rhi;
using Words=std::vector<unsigned>;
static unsigned bits(float x){return std::bit_cast<unsigned>(x);}
static bool makeRegion(unsigned index,std::span<const LocalLightV1> lights,GiRegionAssetV1& out){
    const double x=double(index)*10;
    std::vector<GiTriangleV1> tris{
        {{x-2,2,-2},{x+2,2,-2},{x+2,2,2},{.5,.4,.3},{.1,.2,.3}},
        {{x-2,2,-2},{x+2,2,2},{x-2,2,2},{.5,.4,.3},{.1,.2,.3}}};
    GiBvhV1 bvh;Words scene,params,receivers;
    if(!bvh.Build(tris)||!bvh.PackGpuTraceV1(scene))return false;
    GiProbeGridDescV1 grid;grid.origin={x-1,0,-1};grid.spacing={1,1,1};
    grid.dimensions={index?3u:2u,2,2};grid.samplesPerLobe=index?128:64;
    GiGpuTransportDescV1 transport;transport.samples=grid.samplesPerLobe;
    std::vector<GiReferenceDescV1> lobes;
    for(unsigned z=0;z<grid.dimensions[2];++z)for(unsigned y=0;y<grid.dimensions[1];++y)for(unsigned a=0;a<grid.dimensions[0];++a)
        for(unsigned face=0;face<6;++face){
            GiReferenceDescV1 q;q.samples=transport.samples;q.rayBias=.0001;q.maxDistance=20;
            q.position={grid.origin[0]+a,double(y),-1.+z};q.normal={};q.normal[face/2]=face%2?-1:1;
            lobes.push_back(q);
        }
    std::vector<GiPointLightV1> points;
    for(const auto& l:lights.first(index?2:1)){
        GiPointLightV1 a;a.radius=l.radius;
        for(unsigned j=0;j<3;++j){a.position[j]=l.position[j];a.intensity[j]=l.color[j]*l.intensityCandela;}
        points.push_back(a);
    }
    if(!PackGiGpuTransportV1(bvh,points,lobes,transport,params))return false;
    const unsigned w=index?3:2,h=2;
    std::vector<GiGpuProbeReceiverV1> qs;
    for(unsigned y=0;y<h;++y)for(unsigned a=0;a<w;++a){
        GiGpuProbeReceiverV1 q;q.query.position={x-.9+.8*(a+.5)/w,.1,-.9+.8*(y+.5)/h};
        q.query.normal={0,1,0};qs.push_back(q);
    }
    if(!PackGiGpuProbeReceiversV1(grid,qs,8192,8192,receivers))return false;
    GiRegionAssetV1 r;r.groupMap={1};
    r.snapshot={0x47495331u,unsigned(scene.size()),unsigned(params.size()),unsigned(receivers.size())};
    for(auto* a:{&scene,&params,&receivers})r.snapshot.insert(r.snapshot.end(),a->begin(),a->end());
    r.table={1,1,2,w,h,bits(.1f),bits(float(x-.9)),bits(-.9f),bits(float(x-.1)),bits(-.1f),bits(.03f),13,0};
    r.table.resize(13+4*w*h);
    GiRegionLayoutV1 l;
    if(!InspectGiRegionV1(r.snapshot,r.table,l)||l.lobes!=(index?72:48)||l.lights!=(index?2:1)||l.receivers!=w*h)return false;
    out=std::move(r);return true;
}
static bool worldTests(){
    // A remote triangle leaves the probe-cell swept volumes clear; a wall
    // produces both clear and provably blocked segments.
    const std::vector<GiTriangleV1> wall{
        {{.5,-2,-2},{.5,2,-2},{.5,2,2},{},{}},
        {{.5,-2,-2},{.5,2,2},{.5,-2,2},{},{}}};
    const std::vector<GiTriangleV1> remote{{{100,100,100},{101,100,100},{100,101,100},{},{}}};
    for(bool blocked:{false,true}){
        GiBvhV1 bvh;Words scene;
        if(!bvh.Build(blocked?std::span<const GiTriangleV1>(wall):std::span<const GiTriangleV1>(remote))||
           !bvh.PackGpuTraceV1(scene)){std::cout<<"world bvh build failed"<<std::endl;return false;}
        Words params(8),q(16);params[0]=48;q[1]=8192;q[2]=8192;q[3]=8;
        q[7]=bits(.002f);for(unsigned a=0;a<3;++a){q[8+a]=bits(1.f);q[12+a]=2;}
        Words snapshot={0x47495331u,unsigned(scene.size()),unsigned(params.size()),unsigned(q.size())};
        for(auto* v:{&scene,&params,&q})snapshot.insert(snapshot.end(),v->begin(),v->end());
        Words lobes(48*16);for(unsigned i=0;i<48;++i)for(unsigned a=0;a<3;++a){
            lobes[i*16+a]=bits(float(a+1));lobes[i*16+4+a]=bits(.25f);}
        Words field,reference;GiWorldFieldStatsV1 stats,ref;
        if(!PackGiWorldFieldV1(snapshot,lobes,field,stats)||
           !GiWorldMatchesSnapshotV1(field,snapshot)||
           !PackGiWorldFieldV1(snapshot,lobes,reference,ref,false)||
           !ValidateGiWorldFieldV1(field)){std::cout<<"world field pack/validation failed"<<std::endl;return false;}
        if(stats.total!=4096||ref.certified||
           (!blocked&&(stats.certified!=4096||stats.blocked))||
           (blocked&&(!stats.certified||stats.certified==4096||!stats.blocked))){
            std::cout<<"world cert count failed wall="<<blocked<<" clear+blocked="<<stats.certified
                <<" blocked="<<stats.blocked<<" total="<<stats.total<<std::endl;return false;}
        unsigned checked=0;const auto start=field[4]+96*field[5];
        for(unsigned z=0;z<8;++z)for(unsigned y=0;y<8;++y)for(unsigned x=0;x<8;++x){
            const unsigned mask=field[start+(z*8+y)*8+x];
            for(unsigned k=0;k<8;++k){
                const unsigned state=(mask>>(2*k))&3u;if(!state)continue;
                for(unsigned j=0;j<9;++j){
                    const GiVec3V1 normal=j<6?GiVec3V1{j==0?1.:j==1?-1.:0.,j==2?1.:j==3?-1.:0.,j==4?1.:j==5?-1.:0.}:GiVec3V1{.6,.8,0};
                    GiVec3V1 origin{(x+(.1+.08*j))/8.,(y+(.2+.06*j))/8.,(z+(.3+.04*j))/8.},delta{};
                    double d2=0;
                    for(unsigned a=0;a<3;++a){origin[a]+=normal[a]*.002;delta[a]=double((k>>a)&1)-origin[a];d2+=delta[a]*delta[a];}
                    const double dist=std::sqrt(d2);for(auto& a:delta)a/=dist;
                    GiRayWorkV1 work;GiRayHitV1 hit;
                    if(!bvh.Trace({origin,delta,0,dist,UINT32_MAX},8192,8192,work,hit)||
                       (state==1&&hit.triangle!=UINT32_MAX)||(state==2&&hit.triangle==UINT32_MAX)){
                        std::cout<<"world certificate mismatch wall="<<blocked<<" state="<<state
                            <<" cell="<<x<<","<<y<<","<<z<<" corner="<<k<<" normal="<<j
                            <<" hit="<<hit.triangle<<std::endl;return false;}
                    ++checked;
                }
            }
        }
        auto before=field;auto changedSnapshot=snapshot;changedSnapshot[4]^=1u;
        if(GiWorldMatchesSnapshotV1(field,changedSnapshot))return false;
        lobes[3]=1;if(PackGiWorldFieldV1(snapshot,lobes,field,stats)||field!=before)return false;
        std::cout<<"GI world certificate wall="<<blocked<<" certified="<<stats.certified<<"/"<<stats.total
            <<" blocked="<<stats.blocked<<" checked_rays="<<checked<<std::endl;
    }
    return true;
}
static bool readerTests(const std::vector<GiRegionAssetV1>& assets){
    namespace fs=std::filesystem;
    const auto folder=fs::temp_directory_path()/("black_gi_page_test_"+std::to_string(GetCurrentProcessId()));
    if(!fs::create_directory(folder))return false;
    struct Cleanup{fs::path p;~Cleanup(){std::error_code e;fs::remove_all(p,e);}}cleanup{folder};
    std::vector<GiRegionPageFileV1> catalog;
    for(unsigned i=0;i<assets.size();++i){
        const auto& a=assets[i];GiRegionPageFileV1 f;
        f.meta.id=i+1;f.meta.charts=a.table[0];f.meta.receivers=i?6:4;
        f.snapshotPath=folder/(std::to_string(i)+".gip");f.tablePath=folder/(std::to_string(i)+".charts");
        f.snapshotBytes=a.snapshot.size()*4ull;f.tableBytes=a.table.size()*4ull;f.meta.assetBytes=f.snapshotBytes+f.tableBytes;f.groupMap=a.groupMap;
        auto write=[](const fs::path& p,const Words& w){std::ofstream f(p,std::ios::binary);return bool(f.write(reinterpret_cast<const char*>(w.data()),w.size()*4ull));};
        if(!write(f.snapshotPath,a.snapshot)||!write(f.tablePath,a.table))return false;
        catalog.push_back(std::move(f));
    }
    const unsigned ids[]={1,2};
    GiRegionPageReaderV1 reader;GiRegionPageReadV1 result;
    if(reader.Start(catalog,ids,1,16)||!reader.Start(catalog,ids,1,1024*1024)||reader.Start(catalog,ids,1,1024*1024))return false;
    auto poll=[&](){int code=0;auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        while(!(code=reader.Poll(result))&&std::chrono::steady_clock::now()<end)std::this_thread::yield();return code;};
    if(poll()!=1||result.assets.size()!=2||result.ids!=std::vector<unsigned>{1,2})return false;
    for(unsigned i=0;i<2;++i)if(result.assets[i].snapshot!=assets[i].snapshot||result.assets[i].table!=assets[i].table)return false;
    const auto bytes=result.bytes;
    // Exact advertised lengths: reject a truncated or changed file without
    // publishing a partial result or touching the previous owned page set.
    {std::ofstream f(catalog[1].snapshotPath,std::ios::binary|std::ios::trunc);f.put(0);}
    if(!reader.Start(catalog,ids,1,1024*1024)||poll()!=-1||result.bytes!=bytes||result.assets[1].snapshot!=assets[1].snapshot)return false;
    std::cout<<"GI page reader bytes="<<bytes<<" exact=1 truncated_rejected=1 budget_rejected=1"<<std::endl;
    return true;
}
static bool pageTests(IDevice& dev,std::vector<GiRegionAssetV1> assets,
    const std::vector<LocalLightV1>& lights,const Words& oracle){
    const GiRegionPageMetaV1 catalog[]={{1,1,4,100,{{-1,0,-1},{1,2,1}}},
        {2,1,6,150,{{9,0,-1},{11,2,1}}},{3,1,4,100,{{19,0,-1},{21,2,1}}}};
    GiRegionPageBudgetV1 budget;budget.regions=2;budget.assetBytes=250;
    GiRegionPagePlanV1 plan;GiPageBoundsV1 view{{0,0,0},{.5,1,.5}};
    if(!PlanGiRegionPagesV1(catalog,std::span(&view,1),{},10,budget,plan)||
        plan.required!=std::vector<unsigned>{1}||plan.resident!=std::vector<unsigned>{1,2})return false;
    view={{0,0,0},{20,1,0}};const auto saved=plan.resident;
    if(PlanGiRegionPagesV1(catalog,std::span(&view,1),{},0,budget,plan)||plan.resident!=saved)return false;
    view={{9,0,0},{10,1,0}};const unsigned existing[]={3};
    if(!PlanGiRegionPagesV1(catalog,std::span(&view,1),existing,10,budget,plan)||plan.resident!=std::vector<unsigned>{2,3})return false;
    // Identity clip space: x/y in [-1,1], z in [0,1].
    black::math::Mat4 vp{};for(unsigned i=0;i<4;++i)vp.at(i,i)=1;
    GiPageChartBoundsV1 pages[]={{1,{{{-.1,-.1,.2},{.1,.1,.3}}}},
        {2,{{{1.4,-.1,.2},{1.6,.1,.3}}}},{3,{{{3,-.1,.2},{4,.1,.3}}}}};
    GiCameraPageDemandV1 demand;GiCameraPagePolicyV1 policy;std::vector<unsigned> target;
    if(!ComputeGiCameraDemandV1(pages,vp,2.,demand)||demand.required!=std::vector<unsigned>{1}||
       demand.prefetch!=std::vector<unsigned>{1,2})return false;
    const unsigned all[]={1,2,3};
    if(!policy.Plan(demand,all,2,target)||target!=std::vector<unsigned>{1,2,3}||
       !policy.Plan(demand,all,2,target)||target!=std::vector<unsigned>{1,2})return false;
    demand.required={1,3};demand.prefetch={1,2,3};
    const auto previousTarget=target;
    if(!policy.Plan(demand,previousTarget,2,target)||target!=std::vector<unsigned>{1,2,3})return false;
    assets[1].groupMap={2};
    GiRegionAtlasLayoutV1 full,first,second;
    if(!BuildGiRegionAtlasV1(assets,2,full)||!BuildGiRegionAtlasV1(std::span(assets).first(1),2,first,true)||
       !BuildGiRegionAtlasV1(std::span(assets).last(1),2,second,true))return false;
    std::copy(oracle.begin()+144+25,oracle.end(),full.table.begin()+25);
    std::copy_n(oracle.begin()+144+25,16,first.table.begin()+13);
    std::copy_n(oracle.begin()+144+41,24,second.table.begin()+13);
    const auto capacity=full.table.size()*4ull;
    GiRegionPageSwitcherV1 pager;
    if(!pager.Init(dev,std::span(assets).first(1),2,lights,capacity,true))return false;
    Words seed(144+full.table.size(),0xdeadbeefu);
    BufferDesc b{};b.sizeBytes=seed.size()*4ull;
    b.usage=std::uint16_t(BufferUsage::StorageReadOnly)|std::uint16_t(BufferUsage::CopySource)|std::uint16_t(BufferUsage::CopyDestination);
    b.initialData=seed.data();auto combined=dev.CreateBuffer(b);
    b.usage=std::uint16_t(BufferUsage::CopyDestination);b.residency=MemoryResidency::Readback;b.initialData=nullptr;auto read=dev.CreateBuffer(b);
    if(!combined||!read)return false;
    auto frame=[&](Words& out,bool replace){
        if(!pager.Prepare(lights))return false;
        auto cmd=dev.BeginCommandList();if(!cmd)return false;
        bool ok=pager.Record(cmd,combined,replace)&&dev.TransitionBuffer(cmd,combined,BufferState::CopySource)&&
            dev.TransitionBuffer(cmd,read,BufferState::CopyDestination)&&dev.CopyBuffer(cmd,combined,0,read,0,b.sizeBytes)&&dev.TransitionBuffer(cmd,read,BufferState::HostRead);
        dev.EndCommandList(cmd);if(!ok)return false;
        auto f=dev.Submit(cmd);out.resize(seed.size());
        return f&&pager.Submitted(f)&&dev.WaitForValue(f)&&dev.ReadBuffer(read,0,out.data(),b.sizeBytes)&&std::equal(out.begin(),out.begin()+144,seed.begin());
    };
    auto match=[&](const Words& current,const Words& expected){return std::equal(expected.begin(),expected.end(),current.begin()+144);};
    Words current;unsigned frames=0;
    do{if(!frame(current,true)||++frames>40)return false;}while(pager.Building());
    if(!match(current,first.table)||pager.ActiveBytes()!=first.table.size()*4ull)return false;
    auto invalid=assets;invalid[1]=invalid[0];
    if(pager.Stage(invalid,2,lights,true)||pager.Pending())return false;
    if(!pager.Stage(assets,2,lights,true)||pager.Stage(assets,2,lights,true))return false;
    if(pager.ReusedRegions()!=1)return false;
    while(pager.Pending()){
        if(!frame(current,true)||++frames>80)return false;
        if(pager.Pending()&&!match(current,first.table))return false;
    }
    if(pager.Epoch()!=1||!match(current,full.table))return false;
    if(!pager.Stage(std::span(assets).last(1),2,lights,true))return false;
    if(pager.ReusedRegions()!=1)return false;
    while(pager.Pending()){
        if(!frame(current,true)||++frames>120)return false;
        if(pager.Pending()&&!match(current,full.table))return false;
    }
    if(pager.Epoch()!=2||!match(current,second.table)||pager.ActiveBytes()!=second.table.size()*4ull)return false;
    if(!pager.Stage(assets,2,lights,true)||!frame(current,true)||!pager.Pending()||!match(current,second.table))return false;
    if(!pager.CancelPending()||pager.Pending()||pager.Epoch()!=2)return false;
    if(!frame(current,true)||!match(current,second.table)||pager.Epoch()!=2)return false;
    if(!pager.Stage(assets,2,lights,true))return false;
    while(pager.Pending()){
        if(!frame(current,true)||++frames>150)return false;
        if(pager.Pending()&&!match(current,second.table))return false;
    }
    if(pager.Epoch()!=3||!match(current,full.table))return false;
    std::cout<<"GI camera demand guard/hysteresis and canceled candidate exact recovery"<<std::endl;

    pager.Collect();dev.Destroy(combined);dev.Destroy(read);
    std::cout<<"GI pages reused=1/1 resident 1->2->1->2 swaps=3 frames="<<frames<<" exact_history=1 exact_final=1 mandatory_budget_rejection=1"<<std::endl;
    return true;
}
static bool run(IDevice& dev){
    std::vector<LocalLightV1> lights(2);lights[0].position={0,1,0};lights[0].intensityCandela=10;lights[0].radius=20;
    lights[1].position={10,1,0};lights[1].intensityCandela=6;lights[1].radius=4;
    std::vector<GiRegionAssetV1> assets(2);
    if(!makeRegion(0,lights,assets[0])||!makeRegion(1,lights,assets[1]))return false;
    GiRegionAtlasLayoutV1 layout;if(!BuildGiRegionAtlasV1(assets,1,layout)||layout.payloadOffsets!=std::vector<unsigned>{25,41})return false;
    // A conflicting chart must be rejected transactionally.
    auto invalid=assets;invalid[1]=invalid[0];auto before=layout.table;
    if(BuildGiRegionAtlasV1(invalid,1,layout)||layout.table!=before)return false;
    auto bad=assets[0].snapshot;bad.back()=0; // legal reserved word; mutate actual size fields next
    bad[3]=UINT32_MAX;GiRegionLayoutV1 info;
    if(InspectGiRegionV1(bad,assets[0].table,info))return false;
    bad=assets[0].snapshot;bad[4+bad[1]+4]=65;
    if(InspectGiRegionV1(bad,assets[0].table,info))return false;
    bad=assets[0].snapshot;bad[4+bad[1]+bad[2]+12]=1;
    if(InspectGiRegionV1(bad,assets[0].table,info))return false;
    GiRegionAtlasV1 atlas;if(!atlas.Init(dev,assets,1,lights,true))return false;
    Words seed(144,0xdeadbeefu);seed.insert(seed.end(),layout.table.begin(),layout.table.end());
    const auto bytes=seed.size()*4ull;
    BufferDesc b{};b.sizeBytes=bytes;b.usage=std::uint16_t(BufferUsage::StorageReadOnly)|std::uint16_t(BufferUsage::CopySource)|std::uint16_t(BufferUsage::CopyDestination);b.initialData=seed.data();
    auto combined=dev.CreateBuffer(b);b.usage=std::uint16_t(BufferUsage::CopyDestination);b.initialData=nullptr;b.residency=MemoryResidency::Readback;
    auto read=dev.CreateBuffer(b);if(!combined||!read)return false;
    auto frame=[&](const std::vector<LocalLightV1>& target,Words& out,bool replaced){
        if(!atlas.Prepare(target))return false;
        auto cmd=dev.BeginCommandList();if(!cmd)return false;
        bool ok=atlas.Record(cmd,combined,replaced)&&dev.TransitionBuffer(cmd,combined,BufferState::CopySource)&&
            dev.TransitionBuffer(cmd,read,BufferState::CopyDestination)&&dev.CopyBuffer(cmd,combined,0,read,0,bytes)&&
            dev.TransitionBuffer(cmd,read,BufferState::HostRead);
        dev.EndCommandList(cmd);if(!ok)return false;
        auto fence=dev.Submit(cmd);if(!fence||!atlas.Submitted(fence)||!dev.WaitForValue(fence))return false;
        out.resize(seed.size());return dev.ReadBuffer(read,0,out.data(),bytes)&&std::equal(out.begin(),out.begin()+144+25,seed.begin());
    };
    Words initial,half,restore,previous=seed,current;unsigned frames=0,partial=0;
    for(unsigned step=0;step<3;++step){
        auto target=lights;if(step==1)target[0].intensityCandela*=.5f;
        const auto old=atlas.Published();
        do{
            if(!frame(target,current,frames%3==0)||++frames>100)return false;
            if(atlas.Published()==old){
                if(current!=previous)return false;
                if(atlas.CompletedRegions()==1)++partial;
            }
        }while(atlas.Building()||atlas.Published()==old);
        if(atlas.Published()!=old+1||atlas.CompletedRegions()!=2)return false;
        if(step==0)initial=current;else if(step==1)half=current;else restore=current;
        previous=current;
    }
    if(initial==seed||initial==half||initial!=restore||!partial)return false;
    // Hold a frozen half-intensity revision while the newest light state changes.
    auto target=lights;target[0].intensityCandela*=.5f;
    if(!frame(target,current,false)||!atlas.Building())return false;
    while(atlas.Published()==3){if(!frame(lights,current,false)||++frames>150)return false;}
    if(current!=half)return false;
    while(atlas.Published()==4){if(!frame(lights,current,false)||++frames>200)return false;}
    if(current!=initial)return false;
    dev.Destroy(combined);dev.Destroy(read);
    if(!worldTests()||!readerTests(assets)||!pageTests(dev,assets,lights,initial))return false;
    std::cout<<"GI atlas variable grids=8/12 lobes=48/72 lights=1/2 receivers=4/6 revisions="<<atlas.Published()
        <<" frames="<<frames<<" partial_frames="<<partial<<" old_atlas_exact=1 restore_exact=1 coalesced_exact=1"<<std::endl;
    return true;
}
int main(int argc,char** argv){
    bool vk=argc>1&&std::string(argv[1])=="vulkan";
    HWND hwnd=rhi_test::CreateHiddenWindow(L"Black GI regional atlas");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    DeviceDesc dd{};dd.nativeWindow=hwnd;dd.surfaceWidth=64;dd.surfaceHeight=64;dd.vsync=false;dd.gpuHint="nvidia";
    std::string err;auto dev=CreateDevice(vk?Api::Vulkan:Api::Direct3D,dd,err);
    if(!dev||!run(*dev)){std::cerr<<(dev?dev->LastError():err)<<std::endl;return 1;}return 0;
}
