#include "scene.h"
#include "black_horizon_weather_composition.h"
#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <memory>
#include <string>

using namespace black;
using namespace black::horizon;
namespace {
struct CustomDensity final:CloudDensityProviderV1 {
    std::string_view Id()const noexcept override{return "cloud.density.constant";}
    std::uint32_t Version()const noexcept override{return 2;}
    bool Validate(std::span<const float> p)const noexcept override {
        return p.size()==1 && std::isfinite(p[0]) && p[0]>=0 && p[0]<=1;
    }
    bool Sample(const CloudQueryV1& q,std::span<const float> p,float& out)const noexcept override {
        if(!Validate(p)||!std::isfinite(q.timeSeconds))return false;
        for(float v:q.worldPositionMeters)if(!std::isfinite(v))return false;
        out=p[0];return true;
    }
};
}
int main(){
    int failures=0;
    auto check=[&](bool yes,const char* what){
        if(!yes){std::cerr<<"FAIL: "<<what<<'\n';++failures;}
    };
    // BC019-B: reproject the current shell midpoint into the previous
    // camera grid. Geometric matching alone does not authorize reuse.
    {
        using D3=std::array<double,3>;
        constexpr unsigned w=64,h=36;
        const auto normalize=[](D3 d){const double n=std::hypot(d[0],d[1],d[2]);for(auto& v:d)v/=n;return d;};
        for(double coverage:{.25,.45,.65,1.}){
            PlanetaryCloudSettingsV1 weather{};weather.coverage=coverage;weather.extinctionPerMeter=.0005;
            const D3 oldEye{0,weather.planetRadiusMeters+7000,7000},oldWind{360,0,120};
            std::vector<PlanetaryEmptyViewHistoryV1> history(w*h);
            unsigned certified=0;
            for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){
                const auto ray=normalize({(double(x)+.5-w/2.)*.025,-1,(double(y)+.5-h/2.)*.025});
                auto& cell=history[y*w+x];
                check(BuildPlanetaryEmptyViewHistoryV1(weather,oldEye,ray,oldWind,1.e6,true,cell),"BC019B history build");
                certified+=cell.certified;
            }
            unsigned queries=0,hits=0,naiveFalse=0,topologyRejects=0;
            double validationMs=0,referenceMs=0;std::uint64_t skippedSamples=0;
            for(unsigned frame=0;frame<5;++frame){
                const double motion=std::array<double,5>{0,2,10,50,250}[frame];
                const D3 eye{motion,oldEye[1]+motion*.2,oldEye[2]-motion*.5};
                const D3 wind{oldWind[0]+motion*.2,0,oldWind[2]+motion*.1};
                for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){
                    const auto ray=normalize({(double(x)+.5-w/2.)*.025+motion*.00002,-1,(double(y)+.5-h/2.)*.025});
                    PlanetaryCloudIntervalsV1 intervals;
                    check(IntersectPlanetaryCloudV1(weather,eye,ray,1.e6,intervals),"BC019B current shell");
                    if(!intervals.count)continue;
                    const auto seg=intervals.segments[0];const double mid=(seg.beginMeters+seg.endMeters)*.5;
                    D3 anchor{};for(unsigned k=0;k<3;++k)anchor[k]=eye[k]+ray[k]*mid-oldEye[k];
                    const double axial=-anchor[1];
                    if(axial<=0)continue;
                    const int px=int(std::floor(anchor[0]/axial/.025+w/2.)),py=int(std::floor(anchor[2]/axial/.025+h/2.));
                    if(px<0||py<0||px>=int(w)||py>=int(h))continue;
                    const auto& prev=history[unsigned(py)*w+unsigned(px)];
                    const auto start=std::chrono::steady_clock::now();
                    const bool hit=TryPlanetaryEmptyViewHistoryV1(prev,weather,eye,ray,wind,1.e6,true);
                    validationMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
                    ++queries;hits+=hit;
                    const auto refStart=std::chrono::steady_clock::now();
                    double tau=0;
                    for(unsigned k=0;k<intervals.count;++k){
                        const auto a=intervals.segments[k];const double ds=(a.endMeters-a.beginMeters)/64;
                        for(unsigned j=0;j<64;++j){
                            const double t=a.beginMeters+(j+.5)*ds;D3 p{};
                            for(unsigned i=0;i<3;++i)p[i]=eye[i]+ray[i]*t;
                            double density=0;
                            check(SamplePlanetaryCloudV1(weather,p,wind,density),"BC019B independent midpoint density");
                            tau+=density*ds*weather.extinctionPerMeter;
                        }
                    }
                    referenceMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-refStart).count();
                    if(hit){check(tau==0,"BC019B accepted history exact zero optical depth");skippedSamples+=intervals.count*64;}
                    if(prev.certified&&tau>0)++naiveFalse;
                    if(prev.certified&&frame==0){
                        check(!TryPlanetaryEmptyViewHistoryV1(prev,weather,eye,ray,wind,1.e6,false),"BC019B opaque disocclusion reject");
                        check(!TryPlanetaryEmptyViewHistoryV1(prev,weather,eye,ray,wind,0,true),"BC019B shell topology reject");
                        auto changed=weather;changed.coverage=std::min(1.,coverage+.01);
                        check(!TryPlanetaryEmptyViewHistoryV1(prev,changed,eye,ray,wind,1.e6,true),"BC019B weather key reject");
                        ++topologyRejects;
                    }
                }
            }
            if(coverage==.25)check(certified>0&&hits>0&&hits<queries,"BC019B sparse history usefulness");
            if(coverage==1.)check(hits==0&&certified==0,"BC019B full coverage rejects empty history");
            std::cout<<"BC019B coverage="<<coverage<<" certified="<<certified<<" queries="<<queries<<" hits="<<hits
                <<" naive_false="<<naiveFalse<<" rejection_triplets="<<topologyRejects<<" avoided_samples="<<skippedSamples
                <<" validation_ms="<<validationMs<<" reference_ms="<<referenceMs<<"\n";
        }
    }
    auto registry=MakeBuiltinWeatherRegistryV1();
    check(registry.FindFog("fog.none") && registry.FindFog("fog.height.exp"),
          "built-in fog providers registered");
    check(registry.FindDensity("cloud.density.none") &&
          registry.FindLighting("cloud.lighting.none"),"cloud no-op providers registered");
    check(!registry.FindFog("fog.missing"),"unknown models fail closed");
    check(registry.Register(std::make_shared<CustomDensity>()),
          "custom density registration succeeds");
    check(!registry.Register(std::make_shared<CustomDensity>()),
          "duplicate density registration rejected");
    // BC001: prove bounds over continuous cells, then exercise adversarial
    // cell boundaries and signed coordinates against the existing noise oracle.
    unsigned emptySparse=0,emptyNormal=0,childCount=0,parentEmpty=0;
    for(int n=0;n<24;++n){
        const std::array<int,3> cell{17+n*13-140,547-n*7,-23+n*3};
        PlanetaryWeatherCellBoundsV1 bounds{},replay{};
        check(BuildPlanetaryWeatherCellBoundsV1(cell,bounds)&&
              BuildPlanetaryWeatherCellBoundsV1(cell,replay)&&bounds.childUpper==replay.childUpper&&
              bounds.parentUpper==replay.parentUpper,"Black-Cloud deterministic bound generation");
        check(bounds.parentUpper==*std::max_element(bounds.childUpper.begin(),bounds.childUpper.end()),
              "Black-Cloud parent bounds all children");
        if(bounds.parentUpper/65535.0<.75)++parentEmpty;
        for(int z=0;z<3;++z)for(int y=0;y<3;++y)for(int x=0;x<3;++x){
            const double upper=bounds.childUpper[x+3*(y+3*z)]/65535.0;
            ++childCount;if(upper<.75)++emptySparse;if(upper<.35)++emptyNormal;
            for(int k=0;k<=4;++k)for(int j=0;j<=4;++j)for(int i=0;i<=4;++i){
                const std::array<double,3> q{cell[0]-17+(x+i*.25)/3,
                    cell[1]-17+(y+j*.25)/3,cell[2]-17+(z+k*.25)/3};
                double pattern=-1;
                check(EvaluatePlanetaryWeatherPatternV1(q,pattern)&&pattern<=upper+1.e-12,
                      "Black-Cloud conservative child bound vs procedural oracle");
            }
        }
    }
    {
        PlanetaryWeatherCellBoundsV1 invalidCellBounds{};invalidCellBounds.parentUpper=123;
        check(!BuildPlanetaryWeatherCellBoundsV1({std::numeric_limits<int>::max(),0,0},invalidCellBounds)&&
              invalidCellBounds.parentUpper==123,"Black-Cloud invalid coordinate transactional");
    }
    check(emptySparse>0&&emptySparse<childCount,"Black-Cloud nontrivial sparse coverage occupancy");
    std::cout<<"BC001 child_cells="<<childCount<<" empty_sparse="<<emptySparse
             <<" empty_normal="<<emptyNormal<<" parent_empty_sparse="<<parentEmpty<<"\n";
    // BC002: every refined leaf is bounded by its BC001 parent.
    // Include cells near the actual north-pole showcase as well as
    // the same distributed signed-coordinate cells used by BC001.
    unsigned refinedSparse=0,refinedNormal=0,refinedCount=0,localNormal=0,localCount=0;
    unsigned refinedParentSparse=0;
    const auto refinedStart=std::chrono::steady_clock::now();
    for(int n=0;n<33;++n){
        const std::array<int,3> cell=n<24?std::array<int,3>{17+n*13-140,547-n*7,-23+n*3}:
            std::array<int,3>{16+(n-24)%3,547,16+(n-24)/3};
        PlanetaryWeatherCellBoundsV1 coarse{};
        PlanetaryWeatherRefinedBoundsV1 refined{};
        check(BuildPlanetaryWeatherCellBoundsV1(cell,coarse)&&
              BuildPlanetaryWeatherRefinedBoundsV1(cell,refined),"BC002 build");
        check(refined.parentUpper<=coarse.parentUpper&&
              refined.parentUpper==*std::max_element(refined.leafUpper.begin(),refined.leafUpper.end()),
              "BC002 parent containment");
        if(n<24&&refined.parentUpper/65535.0<.75)++refinedParentSparse;
        for(int z=0;z<6;++z)for(int y=0;y<6;++y)for(int x=0;x<6;++x){
            const auto code=refined.leafUpper[x+6*(y+6*z)];
            const auto childIndex=x/2+3*(y/2+3*(z/2));
            check(code<=refined.childUpper[childIndex]&&refined.childUpper[childIndex]<=coarse.childUpper[childIndex],
                  "BC002 tighter or equal than BC001");
            const double upper=code/65535.0;
            if(n<24){++refinedCount;if(upper<.75)++refinedSparse;if(upper<.35)++refinedNormal;}
            else{++localCount;if(upper<.35)++localNormal;}
            for(int k=0;k<=2;++k)for(int j=0;j<=2;++j)for(int i=0;i<=2;++i){
                const std::array<double,3> q{cell[0]-17+(x+i*.5)/6,
                    cell[1]-17+(y+j*.5)/6,cell[2]-17+(z+k*.5)/6};
                double pattern=-1;
                check(EvaluatePlanetaryWeatherPatternV1(q,pattern)&&pattern<=upper+1.e-12,
                      "BC002 leaf bound vs procedural oracle");
            }
        }
    }
    PlanetaryWeatherRefinedBoundsV1 rejected{};rejected.parentUpper=42;
    check(!BuildPlanetaryWeatherRefinedBoundsV1({0,std::numeric_limits<int>::min(),0},rejected)&&
          rejected.parentUpper==42,"BC002 invalid coordinate transactional");
    check(refinedSparse>=8*emptySparse&&refinedNormal>=8*emptyNormal,"BC002 occupancy never regresses");
    std::cout<<"BC002 distributed_leaves="<<refinedCount<<" empty_sparse="<<refinedSparse
             <<" empty_normal="<<refinedNormal<<" parent_empty_sparse="<<refinedParentSparse
             <<" local_leaves="<<localCount<<" local_empty_normal="<<localNormal
             <<" build_and_probe_ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-refinedStart).count()<<"\n";
    // BC003: all packed IDs are checked against direct independent hashes.
    PlanetaryGradientOriginsV1 gradientOrigins{{{-12,547,-20},{41,1608,-32},{-4,4260,31}}};
    std::vector<std::uint8_t> gradientBytes;
    check(BuildPlanetaryGradientAtlasV1(gradientOrigins,gradientBytes)&&
          gradientBytes.size()==256u*384u*4u,"BC003 exact gradient atlas size");
    if(gradientBytes.size()==256u*384u*4u){
        bool exact=true;
        for(unsigned o=0;o<3;++o)for(unsigned z=0;z<32;++z)for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x){
            const auto index=((o*128+(z/8)*32+y)*256+(z%8)*32+x)*4;
            for(unsigned c=0;c<8;++c){
                const auto& origin=gradientOrigins[o];
                std::uint32_t hash=std::uint32_t(origin[0]+int(x)+int(c&1))*73856093u^
                    std::uint32_t(origin[1]+int(y)+int((c>>1)&1))*19349663u^
                    std::uint32_t(origin[2]+int(z)+int((c>>2)&1))*83492791u;
                hash^=hash>>16;hash*=0x7feb352du;hash^=hash>>15;
                if(((gradientBytes[index+c/2]>>((c&1)*4))&15u)!=(hash&15u))exact=false;
            }
        }
        check(exact,"BC003 all 786432 corner IDs match");
        auto invalidOrigins=gradientOrigins;invalidOrigins[0][0]=std::numeric_limits<int>::max();
        const auto saved=gradientBytes;
        check(!BuildPlanetaryGradientAtlasV1(invalidOrigins,gradientBytes)&&gradientBytes==saved,
            "BC003 invalid request transactional");
        std::cout<<"BC003 exact_gradient_ids=786432 atlas_bytes="<<gradientBytes.size()<<"\n";
    }
    // BC005: compare independent nearby solar traces with the certificate.
    // Several sun elevations, coverage and extinction values, cell radii.
    unsigned certCount=0,certProbes=0,certAccepted=0,certRejected=0;
    unsigned normalAccepted=0,normalCertified=0;
    unsigned localAccepted=0,localNormalAccepted=0,localProbes=0;
    std::array<unsigned,4> localRadiusAccepted{},globalRadiusAccepted{};
    double localBuildMs=0;
    for(double coverage:{.25,.65,1.0})for(double extinction:{.0005,.002})
    for(double mu:{.02,.2,.67,1.0})for(double radius:{1.,10.,50.,100.}){
        PlanetaryCloudSettingsV1 settings{};settings.coverage=coverage;settings.extinctionPerMeter=extinction;
        const double r=settings.planetRadiusMeters;
        const std::array<double,3> sun{std::sqrt(1-mu*mu),mu,0},offset{360.,0,120.};
        for(int n=0;n<4;++n){
            const std::array<double,3> center{n*3000.,r+2200+n*350.,n*1700.};
            PlanetarySolarCertificateV1 cert{};
            check(BuildPlanetarySolarCertificateV1(settings,center,sun,offset,radius,cert),"BC005 certificate build");
            if(!cert.certified){++certRejected;continue;}
            ++certCount;
            if(coverage==.65)++normalCertified;
            double reused=-1;
            const bool accept=TryPlanetarySolarCertificateV1(cert,settings,sun,offset,center,.001,reused);
            const unsigned radiusIndex=radius==1?0:radius==10?1:radius==50?2:3;
            if(accept){++certAccepted;++globalRadiusAccepted[radiusIndex];if(coverage==.65)++normalAccepted;}
            PlanetarySolarCertificateV1 localCert{};
            const auto localStart=std::chrono::steady_clock::now();
            check(BuildPlanetarySolarLocalCertificateV1(settings,center,sun,offset,radius,localCert),
                "BC006 local certificate build");
            localBuildMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-localStart).count();
            check(localCert.certified&&localCert.centerTransmittance==cert.centerTransmittance&&
                localCert.lowerTransmittance>=cert.lowerTransmittance&&localCert.upperTransmittance<=cert.upperTransmittance,
                "BC006 subset of BC005");
            double localValue=-1;
            const bool localAccept=TryPlanetarySolarCertificateV1(localCert,settings,sun,offset,center,.001,localValue);
            check(!accept||localAccept,"BC006 reuse never regresses");
            if(localAccept){++localAccepted;++localRadiusAccepted[radiusIndex];if(coverage==.65)++localNormalAccepted;}
            for(int z=-1;z<=1;++z)for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
                const double step=radius/std::sqrt(3.);
                const std::array<double,3> p{center[0]+step*x,center[1]+step*y,center[2]+step*z};
                double reference=-1;
                check(SamplePlanetarySolarReferenceV1(settings,p,sun,offset,reference),"BC005 solar reference");
                check(reference>=cert.lowerTransmittance-1.e-12&&reference<=cert.upperTransmittance+1.e-12,
                    "BC005 reference within certificate");
                ++certProbes;
                check(reference>=localCert.lowerTransmittance-1.e-12&&reference<=localCert.upperTransmittance+1.e-12,
                    "BC006 reference within local certificate");
                ++localProbes;
                double localCached=-1;
                if(TryPlanetarySolarCertificateV1(localCert,settings,sun,offset,p,.001,localCached))
                    check(std::abs(localCached-reference)<=.001+1.e-12,"BC006 accepted reuse error");
                double cached=-1;
                if(TryPlanetarySolarCertificateV1(cert,settings,sun,offset,p,.001,cached))
                    check(std::abs(cached-reference)<=.001+1.e-12,"BC005 accepted reuse error");
            }
            reused=-1;
            check(!TryPlanetarySolarCertificateV1(cert,settings,sun,offset,{center[0]+radius+1,center[1],center[2]},1.,reused)&&reused==-1,
                "BC005 outside ball fails closed");
            auto modified=settings;modified.coverage=coverage==1?.99:coverage+.01;
            auto changedOffset=offset;changedOffset[0]+=1;
            auto changedSun=sun;changedSun[0]=-changedSun[0];changedSun[1]-=.01;
            check(!TryPlanetarySolarCertificateV1(cert,modified,sun,offset,center,1.,reused)&&
                  !TryPlanetarySolarCertificateV1(cert,settings,sun,changedOffset,center,1.,reused)&&
                  !TryPlanetarySolarCertificateV1(cert,settings,changedSun,offset,center,1.,reused)&&reused==-1,
                  "BC005 changed dependency rejects reuse");
        }
    }
    PlanetarySolarCertificateV1 boundaryCert{};
    PlanetaryCloudSettingsV1 certSettings{};
    check(BuildPlanetarySolarCertificateV1(certSettings,{0,certSettings.planetRadiusMeters+1500,0},
        {0,1,0},{},10,boundaryCert)&&!boundaryCert.certified,"BC005 shell boundary fails closed");
    check(BuildPlanetarySolarCertificateV1(certSettings,{0,certSettings.planetRadiusMeters+3000,0},
        {0,-1,0},{},10,boundaryCert)&&!boundaryCert.certified,"BC005 inward sun fails closed");
    check(certCount>0&&certProbes>0,"BC005 nonempty verification");
    std::cout<<"BC005 certificates="<<certCount<<" topology_rejected="<<certRejected
        <<" probes="<<certProbes<<" accepted_0.001="<<certAccepted
        <<" normal_certified="<<normalCertified<<" normal_accepted="<<normalAccepted<<"\n";
    std::cout<<"BC006 local_probes="<<localProbes<<" accepted_0.001="<<localAccepted
        <<" normal_accepted="<<localNormalAccepted<<" build_ms="<<localBuildMs<<"\n";
    for(unsigned i=0;i<4;++i)std::cout<<"BC006 radius="<<std::array<int,4>{1,10,50,100}[i]
        <<" global_accepted="<<globalRadiusAccepted[i]<<" local_accepted="<<localRadiusAccepted[i]<<" of 96\n";
    // BC007: actual shell quadrature query distribution from a small
    // perspective flight workload, NOT a GPU framebuffer benchmark.
    // Compare each cache response with the independent reference.
    for(double cellSize:{20.,100.,200.}){
        PlanetarySolarCacheV1 cache;
        check(cache.Configure(cellSize,4096),"BC007 cache configure");
        PlanetaryCloudSettingsV1 settings{};settings.extinctionPerMeter=.0005;
        const std::array<double,3> sun{std::sqrt(1-.67*.67),.67,0};
        double referenceMs=0,queryMs=0,maxError=0;
        unsigned total=0;
        for(int frame=0;frame<5;++frame){
            const std::array<double,3> offset{frame==4?18.:0.,0.,frame==4?6.:0.};
            check(cache.BeginFrame(settings,sun,offset,64),"BC007 begin frame");
            const auto before=cache.Stats();
            const std::array<double,3> eye{frame*20.,settings.planetRadiusMeters+7000.,frame*15.};
            for(int y=0;y<8;++y)for(int x=0;x<12;++x){
                std::array<double,3> ray{(x-5.5)*.09,-.6+(y-3.5)*.07,1.};
                const double norm=std::hypot(ray[0],ray[1],ray[2]);
                for(auto& v:ray)v/=norm;
                PlanetaryCloudIntervalsV1 intervals{};
                if(!IntersectPlanetaryCloudV1(settings,eye,ray,1.e6,intervals)){check(false,"BC007 ray");continue;}
                for(unsigned k=0;k<intervals.count;++k){
                    const auto segment=intervals.segments[k];
                    const double ds=(segment.endMeters-segment.beginMeters)/64;
                    for(int j=0;j<64;++j){
                        const double t=segment.beginMeters+(j+.5)*ds;
                        const std::array<double,3> p{eye[0]+ray[0]*t,eye[1]+ray[1]*t,eye[2]+ray[2]*t};
                        double density=0;
                        if(!SamplePlanetaryCloudV1(settings,p,offset,density)){check(false,"BC007 density");continue;}
                        if(density<=0)continue;
                        double exact=-1,cached=-1;
                        auto start=std::chrono::steady_clock::now();
                        const bool refOk=SamplePlanetarySolarReferenceV1(settings,p,sun,offset,exact);
                        referenceMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
                        start=std::chrono::steady_clock::now();
                        const bool cacheOk=cache.Query(p,.001,cached);
                        queryMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
                        check(refOk&&cacheOk&&std::abs(exact-cached)<=.001+1.e-12,"BC007 bounded query");
                        maxError=std::max(maxError,std::abs(exact-cached));++total;
                    }
                }
            }
            const auto after=cache.Stats();
            check(after.builds-before.builds<=64,"BC007 frame build budget");
            check(after.queries-before.queries==after.hits-before.hits+after.fallbacks-before.fallbacks,"BC007 query accounting");
            std::cout<<"BC007 cell="<<cellSize<<" frame="<<frame<<" queries="<<after.queries-before.queries
                <<" hits="<<after.hits-before.hits<<" builds="<<after.builds-before.builds
                <<" invalidations="<<after.invalidations<<" budget_misses="<<after.budgetMisses-before.budgetMisses<<"\n";
        }
        const auto stats=cache.Stats();
        check(stats.queries==total&&stats.invalidations==1,"BC007 exact wind invalidation");
        double invalid=-1;
        check(!cache.Query({0,0,0},-1,invalid)&&invalid==-1,"BC007 invalid query transactional");
        check(!cache.Configure(0,4096)&&cache.Stats().queries==total,"BC007 invalid config transactional");
        std::cout<<"BC007 SUMMARY cell="<<cellSize<<" queries="<<total<<" hits="<<stats.hits
            <<" builds="<<stats.builds<<" rejected="<<stats.rejected<<" collisions="<<stats.collisions
            <<" build_ms="<<double(stats.buildNs)/1.e6<<" reference_ms="<<referenceMs
            <<" cache_query_ms="<<queryMs<<" max_error="<<maxError<<"\n";
    }
    // BC009: one reverse prefix optical-depth integration per sunlight
    // column. Measure against both the existing 12-sample reference and
    // a finer 256-midpoint independent integral on a deterministic subset.
    for(double mu:{.67,.02}){
        for(unsigned side:{33u,65u,129u})for(unsigned compact:{0u,1u,2u}){
            if(side==129&&compact!=2)continue;
            PlanetaryCloudSettingsV1 settings{};settings.extinctionPerMeter=.0005;
            const double r=settings.planetRadiusMeters;
            const std::array<double,3> sun{std::sqrt(1-mu*mu),mu,0},offset{360.,0,120.};
            PlanetarySolarVolumeDescV1 desc{};
            desc.center={0,r+3000,7000};
            desc.halfWidthMeters=12000;desc.halfHeightMeters=12000;
            desc.backMeters=8000;desc.forwardMeters=mu>.1?24000:220000;
            desc.width=side;desc.height=side;desc.depth=side==33?129:257;
            desc.compactColumns=compact!=0;desc.minimumOutwardCosine=compact==2?.15:0;
            desc.skipEmptyWeather=side==129;
            PlanetarySolarVolumeV1 volume{};
            const auto start=std::chrono::steady_clock::now();
            const bool built=BuildPlanetarySolarVolumeV1(settings,sun,offset,desc,volume);
            const double buildMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            check(built,"BC009 volume build");
            if(!built)continue;
            const auto plane=std::size_t(desc.width)*desc.height;
            const auto nodes=volume.opticalDepth.size();
            check((compact?nodes<=plane*desc.depth:nodes==plane*desc.depth)&&volume.validColumns.size()==plane,
                "BC009/010 volume allocation");
            if(compact)check(volume.columnOffsets.size()==plane+1&&volume.columnRanges.size()==plane&&
                volume.columnOffsets.back()==nodes,"BC010 compact metadata");
            bool monotone=true;
            for(std::size_t col=0;col<plane;++col)if(volume.validColumns[col]){
                const auto first=compact?volume.columnOffsets[col]:col;
                const auto count=compact?volume.columnOffsets[col+1]-first:desc.depth;
                const auto stride=compact?1:plane;
                if(count<2||volume.opticalDepth[first+(count-1)*stride]!=0)monotone=false;
                for(unsigned z=1;z<count;++z)
                    if(volume.opticalDepth[first+(z-1)*stride]<volume.opticalDepth[first+z*stride])monotone=false;
            }
            check(monotone,"BC009 optical depth prefix monotonic");
            if(desc.skipEmptyWeather){
                auto baseline=desc;baseline.skipEmptyWeather=false;
                PlanetarySolarVolumeV1 comparison{};
                const auto baselineStart=std::chrono::steady_clock::now();
                const bool baselineBuilt=BuildPlanetarySolarVolumeV1(settings,sun,offset,baseline,comparison);
                const double baselineMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-baselineStart).count();
                check(baselineBuilt&&
                    comparison.opticalDepth==volume.opticalDepth&&comparison.columnOffsets==volume.columnOffsets&&
                    comparison.columnRanges==volume.columnRanges&&comparison.validColumns==volume.validColumns&&
                    comparison.densityEvaluations==volume.densityEvaluations+volume.skippedDensityEvaluations,
                    "BC011 zero-run exact optical depth");
                std::cout<<"BC011 exact_skip mu="<<mu<<" evaluations="<<volume.densityEvaluations
                    <<" skipped="<<volume.skippedDensityEvaluations<<" probes="<<volume.weatherProbes
                    <<" unskipped_build_ms="<<baselineMs<<"\n";
            }
            unsigned queries=0,hits=0,highProbes=0;
            double error=0,maxError=0,highError=0,refHighError=0,queryMs=0,referenceMs=0;
            std::vector<double> errors;
            double radianceError=0,maxRadianceError=0;unsigned radianceRays=0;
            for(int frame=0;frame<3;++frame){
                const std::array<double,3> eye{frame*20.,r+7000.,frame*15.};
                for(int y=0;y<8;++y)for(int x=0;x<12;++x){
                    std::array<double,3> ray{(x-5.5)*.09,-.6+(y-3.5)*.07,1.};
                    const double norm=std::hypot(ray[0],ray[1],ray[2]);
                    for(auto& c:ray)c/=norm;
                    PlanetaryCloudIntervalsV1 intervals{};
                    if(!IntersectPlanetaryCloudV1(settings,eye,ray,1.e6,intervals)){check(false,"BC009 view ray");continue;}
                    double viewT=1,referenceRadiance=0,cacheRadiance=0;
                    for(unsigned k=0;k<intervals.count;++k){
                        const auto segment=intervals.segments[k];
                        const double ds=(segment.endMeters-segment.beginMeters)/64;
                        for(int j=0;j<64;++j){
                            const double t=segment.beginMeters+(j+.5)*ds;
                            const std::array<double,3> p{eye[0]+ray[0]*t,eye[1]+ray[1]*t,eye[2]+ray[2]*t};
                            double density=0;
                            if(!SamplePlanetaryCloudV1(settings,p,offset,density)){check(false,"BC009 density");continue;}
                            if(density<=0)continue;
                            ++queries;
                            double exact=-1,cached=-1;
                            auto a=std::chrono::steady_clock::now();
                            const bool refOk=SamplePlanetarySolarReferenceV1(settings,p,sun,offset,exact);
                            referenceMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-a).count();
                            a=std::chrono::steady_clock::now();
                            const bool hit=TrySamplePlanetarySolarVolumeV1(volume,settings,sun,offset,p,cached);
                            queryMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-a).count();
                            check(refOk,"BC009 original solar reference");
                            const double aView=-std::expm1(-density*ds*settings.extinctionPerMeter);
                            referenceRadiance+=viewT*aView*exact;
                            cacheRadiance+=viewT*aView*(hit?cached:exact);
                            viewT*=1-aView;
                            if(!hit){check(cached==-1,"BC009 miss leaves output untouched");
                                if(compact==2)check(SamplePlanetarySolarReferenceV1(settings,p,sun,offset,cached)&&cached==exact,
                                    "BC010 exact fallback");
                                continue;
                            }
                            ++hits;check(cached>=0&&cached<=1,"BC009 physical transmittance");
                            const double e=std::abs(exact-cached);
                            error+=e;maxError=std::max(maxError,e);errors.push_back(e);
                            if(hits%127==0){
                                PlanetaryCloudIntervalsV1 solar{};
                                check(IntersectPlanetaryCloudV1(settings,p,sun,1.e9,solar),"BC009 fine solar interval");
                                double tau=0;
                                for(unsigned s=0;s<solar.count;++s){
                                    const auto path=solar.segments[s];
                                    const double step=(path.endMeters-path.beginMeters)/256;
                                    for(int m=0;m<256;++m){
                                        const double u=path.beginMeters+(m+.5)*step;
                                        double rho=0;
                                        check(SamplePlanetaryCloudV1(settings,{p[0]+sun[0]*u,p[1]+sun[1]*u,p[2]+sun[2]*u},offset,rho),
                                            "BC009 fine solar density");
                                        tau+=rho*step*settings.extinctionPerMeter;
                                    }
                                }
                                const double fine=std::exp(-std::min(tau,100.));
                                highError+=std::abs(cached-fine);refHighError+=std::abs(exact-fine);++highProbes;
                            }
                        }
                    }
                    const double re=std::abs(referenceRadiance-cacheRadiance);
                    radianceError+=re;maxRadianceError=std::max(maxRadianceError,re);++radianceRays;
                }
            }
            std::sort(errors.begin(),errors.end());
            const double p95=errors.empty()?0:errors[std::size_t(std::ceil(.95*errors.size()))-1];
            double untouched=-1;auto moved=offset;moved[0]+=1;
            check(!TrySamplePlanetarySolarVolumeV1(volume,settings,sun,moved,desc.center,untouched)&&untouched==-1,
                "BC009 stale wind rejected");
            check(!TrySamplePlanetarySolarVolumeV1(volume,settings,sun,offset,{0,r+3000,1.e6},untouched)&&untouched==-1,
                "BC009 outside volume rejected");
            auto invalid=desc;invalid.width=0;
            check(!BuildPlanetarySolarVolumeV1(settings,sun,offset,invalid,volume)&&volume.opticalDepth.size()==nodes,
                "BC009 invalid build transactional");
            if(mu>.1)check(hits>0&&highProbes>0,"BC009 populated daytime volume");
            if(compact==2&&mu<.1)check(hits==0&&volume.rejectedGrazingColumns>0,"BC010 grazing fallback");
            std::cout<<"BC010 compact="<<compact<<" mu="<<mu<<" side="<<side<<" depth="<<desc.depth<<" nodes="<<volume.opticalDepth.size()
                <<" payload_bytes="<<volume.opticalDepth.size()*sizeof(float)+volume.columnOffsets.size()*sizeof(std::uint32_t)+volume.columnRanges.size()*sizeof(std::array<double,2>)+volume.validColumns.size()
                <<" grazing_columns="<<volume.rejectedGrazingColumns<<" fallbacks="<<queries-hits
                <<" valid_columns="<<std::count(volume.validColumns.begin(),volume.validColumns.end(),std::uint8_t{1})
                <<" evaluations="<<volume.densityEvaluations<<" queries="<<queries<<" hits="<<hits
                <<" build_ms="<<buildMs<<" reference_ms="<<referenceMs<<" lookup_ms="<<queryMs
                <<" mae="<<(hits?error/hits:0)<<" p95="<<p95<<" max="<<maxError
                <<" fine_probes="<<highProbes<<" volume_vs_fine_mae="<<(highProbes?highError/highProbes:0)
                <<" reference_vs_fine_mae="<<(highProbes?refHighError/highProbes:0)
                <<" radiance_rays="<<radianceRays<<" radiance_mae="<<radianceError/radianceRays
                <<" radiance_max="<<maxRadianceError<<"\n";
        }
    }
    // BC011: test actual multi-midpoint empty runs at varied coverage,
    // wind and sunlight. All optical-depth nodes must exactly match.
    for(double coverage:{0.,.25,.45,.65,1.})for(double mu:{.3,.8}){
        PlanetaryCloudSettingsV1 settings{};settings.coverage=coverage;
        PlanetarySolarVolumeDescV1 desc{};desc.center={3000,settings.planetRadiusMeters+3000,7000};
        desc.halfWidthMeters=3000;desc.halfHeightMeters=3000;
        desc.backMeters=4000;desc.forwardMeters=24000;desc.width=33;desc.height=33;desc.depth=257;
        desc.compactColumns=true;desc.minimumOutwardCosine=.15;
        const std::array<double,3> sun{std::sqrt(1-mu*mu),mu,0},offset{1200,-80,530};
        PlanetarySolarVolumeV1 reference,skipped;
        const bool ok=BuildPlanetarySolarVolumeV1(settings,sun,offset,desc,reference);
        desc.skipEmptyWeather=true;
        const bool skipOk=BuildPlanetarySolarVolumeV1(settings,sun,offset,desc,skipped);
        check(ok&&skipOk&&reference.opticalDepth==skipped.opticalDepth&&
            reference.columnOffsets==skipped.columnOffsets&&reference.validColumns==skipped.validColumns&&
            reference.densityEvaluations==skipped.densityEvaluations+skipped.skippedDensityEvaluations,
            "BC011 exact sparse weather sweep");
        if(coverage==0)check(skipped.densityEvaluations==0&&skipped.skippedDensityEvaluations>0,"BC011 empty coverage");
        if(coverage==.25)check(skipped.weatherProbes<reference.densityEvaluations&&skipped.skippedDensityEvaluations>0,
            "BC011 multi-midpoint weather skips");
        std::cout<<"BC011 sweep coverage="<<coverage<<" mu="<<mu<<" full="<<reference.densityEvaluations
            <<" skipped="<<skipped.skippedDensityEvaluations<<" probes="<<skipped.weatherProbes<<"\n";
    }
    // BC012: progressive CSR construction, exact dependency invalidation,
    // fallback during warmup and steady reuse. Three repeated camera tracks.
    {
        using Clock=std::chrono::steady_clock;
        PlanetaryCloudSettingsV1 settings{};settings.extinctionPerMeter=.0005;
        const double r=settings.planetRadiusMeters,mu=.67;
        const std::array<double,3> sun{std::sqrt(1-mu*mu),mu,0},offset{360.,0,120.};
        PlanetarySolarVolumeDescV1 d{};d.center={0,r+3000,7000};
        d.halfWidthMeters=12000;d.halfHeightMeters=12000;d.backMeters=8000;d.forwardMeters=24000;
        d.width=d.height=129;d.depth=257;d.compactColumns=true;d.minimumOutwardCosine=.15;
        PlanetarySolarVolumeV1 full;
        const auto start=Clock::now();
        check(BuildPlanetarySolarVolumeV1(settings,sun,offset,d,full),"BC012 full reference");
        const double fullBuildMs=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
        struct Probe{std::array<double,3> p;double reference,cache;};
        std::array<std::vector<Probe>,3> probes;
        std::array<double,3> referenceMs{};
        for(unsigned f=0;f<3;++f){
            const std::array<double,3> eye{f*20.,r+7000.,f*15.};
            for(int y=0;y<8;++y)for(int x=0;x<12;++x){
                std::array<double,3> ray{(x-5.5)*.09,-.6+(y-3.5)*.07,1.};
                const double norm=std::hypot(ray[0],ray[1],ray[2]);for(auto& c:ray)c/=norm;
                PlanetaryCloudIntervalsV1 intervals{};
                check(IntersectPlanetaryCloudV1(settings,eye,ray,1.e6,intervals),"BC012 ray");
                for(unsigned k=0;k<intervals.count;++k){
                    const auto seg=intervals.segments[k];const double ds=(seg.endMeters-seg.beginMeters)/64;
                    for(int j=0;j<64;++j){
                        const double t=seg.beginMeters+(j+.5)*ds;
                        Probe probe{{eye[0]+ray[0]*t,eye[1]+ray[1]*t,eye[2]+ray[2]*t},0,0};
                        double density=0;
                        check(SamplePlanetaryCloudV1(settings,probe.p,offset,density),"BC012 density");
                        if(density<=0)continue;
                        auto before=Clock::now();
                        const bool ok=SamplePlanetarySolarReferenceV1(settings,probe.p,sun,offset,probe.reference);
                        referenceMs[f]+=std::chrono::duration<double,std::milli>(Clock::now()-before).count();
                        check(ok&&TrySamplePlanetarySolarVolumeV1(full,settings,sun,offset,probe.p,probe.cache),"BC012 oracle");
                        probes[f].push_back(probe);
                    }
                }
            }
        }
        PlanetarySolarVolumeBuilderV1 builder;
        double result=-1;bool hit=true;
        check(!builder.Query(d.center,result,hit)&&result==-1&&hit&&!builder.Advance(1),"BC012 uninitialized transactional");
        check(builder.Begin(settings,sun,offset,d)&&builder.Generation()==1&&builder.Advance(0)&&
            builder.CompletedColumns()==0,"BC012 begin zero budget");
        constexpr unsigned budget=512,frames=48;
        std::uint64_t hits=0,misses=0,checked=0;unsigned completeFrame=0;
        double totalMs=0,totalRefMs=0,totalBuildMs=0,maxBuildMs=0,steadyMs=0,steadyRefMs=0;
        for(unsigned frame=0;frame<frames;++frame){
            const unsigned prior=builder.CompletedColumns();const auto oldEvals=builder.Volume().densityEvaluations;
            const auto before=Clock::now();
            check(builder.Begin(settings,sun,offset,d)&&builder.Generation()==1&&builder.Advance(budget),"BC012 bounded advance");
            const double buildMs=std::chrono::duration<double,std::milli>(Clock::now()-before).count();
            totalBuildMs+=buildMs;maxBuildMs=std::max(maxBuildMs,buildMs);
            check(builder.CompletedColumns()-prior<=budget&&builder.Volume().densityEvaluations-oldEvals<=std::uint64_t(budget)*(d.depth-1),
                "BC012 column and midpoint budget");
            if(builder.Complete()&&!completeFrame)completeFrame=frame+1;
            std::uint64_t frameHits=0;double queryMs=0;
            for(const auto& probe:probes[frame%3]){
                const auto qstart=Clock::now();
                const bool ok=builder.Query(probe.p,result,hit);
                queryMs+=std::chrono::duration<double,std::milli>(Clock::now()-qstart).count();
                check(ok&&result==(hit?probe.cache:probe.reference),"BC012 exact completed or fallback");
                if(hit){++hits;++frameHits;}else ++misses;
                ++checked;
            }
            if(builder.Complete())check(frameHits==probes[frame%3].size(),"BC012 complete coverage");
            totalMs+=buildMs+queryMs;totalRefMs+=referenceMs[frame%3];
            if(prior==d.width*d.height){steadyMs+=buildMs+queryMs;steadyRefMs+=referenceMs[frame%3];}
            if(frame%4==0||frame+1==completeFrame||frame==frames-1)
                std::cout<<"BC012 frame="<<frame+1<<" completed="<<builder.CompletedColumns()
                    <<" hits="<<frameHits<<" queries="<<probes[frame%3].size()<<" build_ms="<<buildMs<<" query_ms="<<queryMs<<"\n";
        }
        const auto& v=builder.Volume();
        check(builder.Complete()&&completeFrame==33&&v.opticalDepth==full.opticalDepth&&v.columnOffsets==full.columnOffsets&&
            v.columnRanges==full.columnRanges&&v.validColumns==full.validColumns&&v.densityEvaluations==full.densityEvaluations,
            "BC012 final exact CSR parity");
        check(hits>0&&misses>0&&hits+misses==checked,"BC012 mixed coverage");
        std::cout<<"BC012 SUMMARY frames="<<frames<<" budget="<<budget<<" completed_frame="<<completeFrame
            <<" hits="<<hits<<" misses="<<misses<<" checks="<<checked<<" full_build_ms="<<fullBuildMs
            <<" total_build_ms="<<totalBuildMs<<" max_build_ms="<<maxBuildMs<<" total_ms="<<totalMs
            <<" reference_ms="<<totalRefMs<<" steady_ms="<<steadyMs<<" steady_reference_ms="<<steadyRefMs<<"\n";
        // BC013: same 48-frame workload, no speculative columns.
        PlanetarySolarDemandBuilderV1 demand;
        std::array<std::vector<std::array<double,3>>,3> positions;
        for(unsigned f=0;f<3;++f)for(const auto& probe:probes[f])positions[f].push_back(probe.p);
        check(!demand.Advance(positions[0],budget)&&demand.Begin(settings,sun,offset,d)&&
            demand.Advance(positions[0],0)&&demand.CompletedColumns()==0&&demand.LastDemandedColumns()>0,
            "BC013 zero budget");
        const auto demandGeneration=demand.Generation();
        double demandMs=0,demandBuildMs=0,demandMaxBuildMs=0,demandSteadyMs=0,demandSteadyRef=0;
        std::uint64_t demandHits=0,demandMisses=0;unsigned firstFull=0,firstNoWork=0;
        for(unsigned frame=0;frame<frames;++frame){
            const auto prior=demand.CompletedColumns();
            const auto priorEvals=demand.Volume().densityEvaluations;
            const auto t=Clock::now();
            check(demand.Begin(settings,sun,offset,d)&&demand.Generation()==demandGeneration&&
                demand.Advance(positions[frame%3],budget),"BC013 demand advance");
            const double buildMs=std::chrono::duration<double,std::milli>(Clock::now()-t).count();
            demandBuildMs+=buildMs;demandMaxBuildMs=std::max(demandMaxBuildMs,buildMs);
            check(demand.CompletedColumns()-prior<=budget&&demand.Volume().densityEvaluations-priorEvals<=std::uint64_t(budget)*(d.depth-1),
                "BC013 budget");
            unsigned frameHits=0;double queryMs=0;
            for(const auto& probe:probes[frame%3]){
                const auto qstart=Clock::now();
                const bool ok=demand.Query(probe.p,result,hit);
                queryMs+=std::chrono::duration<double,std::milli>(Clock::now()-qstart).count();
                check(ok&&result==(hit?probe.cache:probe.reference),"BC013 exact demand query");
                if(hit){++frameHits;++demandHits;}else ++demandMisses;
            }
            if(frameHits==probes[frame%3].size()&&!firstFull)firstFull=frame+1;
            if(demand.CompletedColumns()==prior&&!firstNoWork)firstNoWork=frame+1;
            demandMs+=buildMs+queryMs;
            if(frame>=33){demandSteadyMs+=buildMs+queryMs;demandSteadyRef+=referenceMs[frame%3];}
            if(frame<12||frame==47)
                std::cout<<"BC013 frame="<<frame+1<<" completed="<<demand.CompletedColumns()
                    <<" requested="<<demand.LastDemandedColumns()<<" hits="<<frameHits
                    <<" queries="<<probes[frame%3].size()<<" build_ms="<<buildMs<<" query_ms="<<queryMs<<"\n";
        }
        const auto& dv=demand.Volume();
        unsigned exactColumns=0;
        for(std::size_t col=0;col<dv.validColumns.size();++col)if(dv.validColumns[col]){
            const auto a=dv.columnOffsets[col],b=dv.columnEnds[col],fa=full.columnOffsets[col],fb=full.columnOffsets[col+1];
            check(full.validColumns[col]&&b-a==fb-fa&&dv.columnRanges[col]==full.columnRanges[col]&&
                std::equal(dv.opticalDepth.begin()+a,dv.opticalDepth.begin()+b,full.opticalDepth.begin()+fa),
                "BC013 exact column payload");
            ++exactColumns;
        }
        check(firstFull>0&&firstFull<21&&firstNoWork>0&&demandHits>hits&&demandHits+demandMisses==checked&&
            demand.CompletedColumns()<d.width*d.height&&exactColumns>0,"BC013 demand improvement");
        std::cout<<"BC013 SUMMARY frames="<<frames<<" first_full="<<firstFull<<" first_no_work="<<firstNoWork
            <<" columns="<<demand.CompletedColumns()<<" exact_columns="<<exactColumns<<" nodes="<<dv.opticalDepth.size()
            <<" evaluations="<<dv.densityEvaluations<<" hits="<<demandHits<<" misses="<<demandMisses
            <<" total_ms="<<demandMs<<" build_ms="<<demandBuildMs<<" max_build_ms="<<demandMaxBuildMs
            <<" steady_ms="<<demandSteadyMs<<" steady_reference_ms="<<demandSteadyRef<<"\n";
        // BC014: actual grid recentering along a light-space lattice axis.
        // Exact overlap compares against independent full builds for each window.
        PlanetarySolarDemandBuilderV1 cold,persistent;
        const std::array<int,6> shifts{0,8,16,8,0,-8};
        double coldMs=0,persistentMs=0;std::uint64_t coldBuilds=0,persistentBuilds=0,reused=0,coldHits=0,persistentHits=0,comparisons=0;
        for(unsigned window=0;window<shifts.size();++window){
            auto windowDesc=d;
            const double dz=shifts[window]*187.5;
            windowDesc.center[2]+=dz;
            PlanetarySolarVolumeV1 oracle;
            check(BuildPlanetarySolarVolumeV1(settings,sun,offset,windowDesc,oracle),"BC014 shifted oracle");
            std::vector<Probe> shifted;
            std::vector<std::array<double,3>> requests;
            for(auto probe:probes[0]){
                probe.p[2]+=dz;
                if(!SamplePlanetarySolarReferenceV1(settings,probe.p,sun,offset,probe.reference)||
                    !TrySamplePlanetarySolarVolumeV1(oracle,settings,sun,offset,probe.p,probe.cache)){
                    check(false,"BC014 shifted probe");continue;
                }
                shifted.push_back(probe);requests.push_back(probe.p);
            }
            for(unsigned frame=0;frame<6;++frame){
                unsigned frameReused=0;
                for(unsigned path=0;path<2;++path){
                    auto& b=path?persistent:cold;
                    const auto t=Clock::now();
                    const bool begun=path?b.BeginPersistent(settings,sun,offset,windowDesc):b.Begin(settings,sun,offset,windowDesc);
                    check(begun,"BC014 begin");
                    const auto before=b.CompletedColumns();
                    if(path){frameReused=b.LastReusedColumns();reused+=frameReused;}
                    check(b.Advance(requests,budget)&&b.CompletedColumns()-before<=budget,"BC014 advance");
                    if(path)persistentBuilds+=b.CompletedColumns()-before;else coldBuilds+=b.CompletedColumns()-before;
                    for(const auto& probe:shifted){
                        check(b.Query(probe.p,result,hit)&&result==(hit?probe.cache:probe.reference),"BC014 exact shifted query");
                        if(hit){if(path)++persistentHits;else ++coldHits;}
                        ++comparisons;
                    }
                    const double ms=std::chrono::duration<double,std::milli>(Clock::now()-t).count();
                    if(path)persistentMs+=ms;else coldMs+=ms;
                    if(frame==5){
                        const auto& vol=b.Volume();
                        for(std::size_t col=0;col<vol.validColumns.size();++col)if(vol.validColumns[col]){
                            const auto first=vol.columnOffsets[col],last=vol.columnEnds[col],of=oracle.columnOffsets[col],ol=oracle.columnOffsets[col+1];
                            check(oracle.validColumns[col]&&last-first==ol-of&&vol.columnRanges[col]==oracle.columnRanges[col]&&
                                std::equal(vol.opticalDepth.begin()+first,vol.opticalDepth.begin()+last,oracle.opticalDepth.begin()+of),
                                "BC014 exact shifted columns");
                        }
                    }
                }
                if(!frame)std::cout<<"BC014 window="<<window<<" shift="<<shifts[window]<<" reused="<<frameReused<<"\n";
            }
        }
        check(reused>0&&persistentBuilds<coldBuilds&&persistentHits>coldHits,"BC014 overlap reuse improvement");
        auto shiftedDesc=d;shiftedDesc.center[2]+=.25;
        check(persistent.BeginPersistent(settings,sun,offset,shiftedDesc)&&persistent.LastReusedColumns()==0,
            "BC014 fractional translation rejects reuse");
        check(persistent.Advance(positions[0],budget),"BC014 fractional build");
        auto newOffset=offset;newOffset[0]+=1;
        check(persistent.BeginPersistent(settings,sun,newOffset,shiftedDesc)&&persistent.LastReusedColumns()==0&&
            persistent.CompletedColumns()==0,"BC014 wind reset");
        std::cout<<"BC014 SUMMARY windows="<<shifts.size()<<" comparisons="<<comparisons<<" reused="<<reused
            <<" cold_builds="<<coldBuilds<<" persistent_builds="<<persistentBuilds
            <<" cold_hits="<<coldHits<<" persistent_hits="<<persistentHits
            <<" cold_ms="<<coldMs<<" persistent_ms="<<persistentMs<<"\n";
        // BC015: changing wind every frame. Only certified zero midpoint
        // columns may survive; compare each resident payload to fresh oracle.
        for(double coverage:{.25,.45,.65,1.}){
            auto weather=settings;weather.coverage=coverage;
            auto wd=d;wd.width=wd.height=65;wd.certifyEmptyWind=true;
            auto oracleDesc=wd;oracleDesc.certifyEmptyWind=false;
            PlanetarySolarDemandBuilderV1 coldWind,certWind;
            std::uint64_t coldBuild=0,certBuild=0,windReuse=0,windChecks=0,certHits=0,coldHitsWind=0;
            double coldTime=0,certTime=0;
            for(unsigned frame=0;frame<8;++frame){
                auto wind=offset;wind[0]+=frame*5.;wind[2]+=frame*2.;
                if(frame==7)wind[0]+=50000.;
                PlanetarySolarVolumeV1 oracle;
                check(BuildPlanetarySolarVolumeV1(weather,sun,wind,oracleDesc,oracle),"BC015 fresh wind oracle");
                const auto& req=positions[frame%3];
                std::vector<std::array<double,2>> values;
                for(const auto& p:req){
                    std::array<double,2> v{};
                    check(SamplePlanetarySolarReferenceV1(weather,p,sun,wind,v[0])&&
                        TrySamplePlanetarySolarVolumeV1(oracle,weather,sun,wind,p,v[1]),"BC015 wind query oracle");
                    values.push_back(v);
                }
                for(unsigned path=0;path<2;++path){
                    auto& b=path?certWind:coldWind;
                    const auto t=Clock::now();
                    check(path?b.BeginWindAware(weather,sun,wind,wd):b.Begin(weather,sun,wind,oracleDesc),"BC015 begin");
                    const auto reusedColumns=b.LastReusedColumns(),before=b.CompletedColumns();
                    if(path)windReuse+=reusedColumns;
                    if(frame==7&&path)check(reusedColumns==0,"BC015 large wind displacement invalidates");
                    check(b.Advance(req,512)&&b.CompletedColumns()-before<=512,"BC015 bounded new build");
                    if(path)certBuild+=b.CompletedColumns()-before;else coldBuild+=b.CompletedColumns()-before;
                    for(std::size_t i=0;i<req.size();++i){
                        check(b.Query(req[i],result,hit)&&result==values[i][hit?1:0],"BC015 exact wind query");
                        if(hit){if(path)++certHits;else ++coldHitsWind;}
                        ++windChecks;
                    }
                    const double elapsed=std::chrono::duration<double,std::milli>(Clock::now()-t).count();
                    if(path)certTime+=elapsed;else coldTime+=elapsed;
                    const auto& v=b.Volume();
                    for(std::size_t col=0;col<v.validColumns.size();++col)if(v.validColumns[col]){
                        const auto first=v.columnOffsets[col],last=v.columnEnds[col],of=oracle.columnOffsets[col],ol=oracle.columnOffsets[col+1];
                        check(oracle.validColumns[col]&&last-first==ol-of&&v.columnRanges[col]==oracle.columnRanges[col]&&
                            std::equal(v.opticalDepth.begin()+first,v.opticalDepth.begin()+last,oracle.opticalDepth.begin()+of),
                            "BC015 exact wind column payload");
                        if(path&&v.columnWindRadius[col]>0)check(std::all_of(v.opticalDepth.begin()+first,v.opticalDepth.begin()+last,
                            [](float t){return t==0;}),"BC015 zero certificate payload");
                    }
                }
            }
            if(coverage==.25)check(windReuse>0&&certHits>coldHitsWind&&certBuild<=coldBuild,"BC015 sparse wind reuse");
            if(coverage==1.)check(windReuse==0,"BC015 no nonzero reuse");
            std::cout<<"BC015 coverage="<<coverage<<" checks="<<windChecks<<" reused="<<windReuse
                <<" cold_builds="<<coldBuild<<" cert_builds="<<certBuild<<" cold_hits="<<coldHitsWind
                <<" cert_hits="<<certHits<<" cold_ms="<<coldTime<<" cert_ms="<<certTime<<"\n";
        }
        auto badDemand=d;badDemand.height=0;
        check(!demand.Begin(settings,sun,offset,badDemand)&&demand.Generation()==demandGeneration,"BC013 invalid begin");
        auto demandWind=offset;demandWind[0]+=1;
        check(demand.Begin(settings,sun,demandWind,d)&&demand.Generation()==demandGeneration+1&&
            demand.CompletedColumns()==0&&demand.Volume().opticalDepth.empty(),"BC013 wind clears demand");
        double demandRef=-1;
        check(SamplePlanetarySolarReferenceV1(settings,probes[0][0].p,sun,demandWind,demandRef)&&
            demand.Query(probes[0][0].p,result,hit)&&!hit&&result==demandRef,"BC013 new key fallback");
        const std::array<std::array<double,3>,2> invalidRequests{{{0,0,0},{0,r+3000,1.e6}}};
        check(demand.Advance(invalidRequests,budget)&&demand.LastDemandedColumns()==0&&
            demand.CompletedColumns()==0,"BC013 invalid requests ignored");
        auto invalid=d;invalid.width=0;
        check(!builder.Begin(settings,sun,offset,invalid)&&builder.Complete()&&builder.Generation()==1,"BC012 failed begin preserves state");
        check(!builder.Query({std::numeric_limits<double>::quiet_NaN(),0,0},result,hit),"BC012 invalid query");
        auto moved=offset;moved[0]+=1;
        check(builder.Begin(settings,sun,moved,d)&&builder.Generation()==2&&builder.CompletedColumns()==0&&
            builder.Volume().opticalDepth.empty(),"BC012 wind invalidation");
        double ref=-1;
        check(SamplePlanetarySolarReferenceV1(settings,probes[0][0].p,sun,moved,ref)&&builder.Query(probes[0][0].p,result,hit)&&
            !hit&&result==ref,"BC012 new wind fallback");
        check(builder.Advance(budget)&&builder.CompletedColumns()==budget,"BC012 resume new generation");
        auto changed=settings;changed.coverage=.4;
        check(builder.Begin(changed,sun,moved,d)&&builder.Generation()==3&&builder.CompletedColumns()==0,"BC012 settings invalidation");
        const std::array<double,3> sun2{.6,.8,0};
        check(builder.Begin(changed,sun2,moved,d)&&builder.Generation()==4&&builder.CompletedColumns()==0,"BC012 sun invalidation");
        d.center[0]+=1;
        check(builder.Begin(changed,sun2,moved,d)&&builder.Generation()==5&&builder.CompletedColumns()==0,"BC012 grid invalidation");
    }
    // VQ015: independent shell geometry and continuous world weather.
    PlanetaryCloudSettingsV1 planet{};
    const double R=planet.planetRadiusMeters;
    PlanetaryCloudIntervalsV1 intervals{};
    const auto near=[](double a,double b){return std::abs(a-b)<1.e-5;};
    check(IntersectPlanetaryCloudV1(planet,{0,R,0},{0,1,0},1.e6,intervals)&&
          intervals.count==1&&near(intervals.segments[0].beginMeters,1500)&&
          near(intervals.segments[0].endMeters,4500),"planetary ground upward shell");
    check(IntersectPlanetaryCloudV1(planet,{0,R+3000,0},{0,1,0},1.e6,intervals)&&
          intervals.count==1&&near(intervals.segments[0].beginMeters,0)&&
          near(intervals.segments[0].endMeters,1500),"planetary inside upward");
    check(IntersectPlanetaryCloudV1(planet,{0,R+10000,0},{0,-1,0},2*R,intervals)&&
          intervals.count==1&&near(intervals.segments[0].beginMeters,5500)&&
          near(intervals.segments[0].endMeters,8500),"planetary orbit down, ground occludes far side");
    check(IntersectPlanetaryCloudV1(planet,{0,R,0},{0,-1,0},1.e6,intervals)&&
          intervals.count==0,"planetary ground down blocked");
    check(IntersectPlanetaryCloudV1(planet,{0,R,0},{1,0,0},1.e6,intervals)&&intervals.count==1&&
          near(intervals.segments[0].beginMeters,std::sqrt(1500*(2*R+1500)))&&
          near(intervals.segments[0].endMeters,std::sqrt(4500*(2*R+4500))),"curved horizon analytic roots");
    check(IntersectPlanetaryCloudV1(planet,{0,R+1000,-300000},{0,0,1},600000,intervals)&&
          intervals.count==2&&intervals.segments[0].endMeters<intervals.segments[1].beginMeters,
          "limb ray two separate shell intervals above ground");
    check(IntersectPlanetaryCloudV1(planet,{0,R,0},{0,1,0},2000,intervals)&&
          intervals.count==1&&near(intervals.segments[0].endMeters,2000),"opaque scene distance clips shell");
    check(!IntersectPlanetaryCloudV1(planet,{0,R,0},{0,2,0},2000,intervals)&&
          intervals.count==1&&near(intervals.segments[0].endMeters,2000),"invalid ray preserves result");
    planet.coverage=1;
    double a=0,b=0,c=0;
    check(SamplePlanetaryCloudV1(planet,{0,R+3000,0},{},a)&&a>0&&a<=planet.peakDensity&&
          SamplePlanetaryCloudV1(planet,{0,R+3000,0},{},b)&&a==b,
          "planetary density positive bounded deterministic");
    check(SamplePlanetaryCloudV1(planet,{0,R+3000,0},{1000,0,0},b)&&a!=b&&
          SamplePlanetaryCloudV1(planet,{0,R+3000,0},{1000,0,0},c)&&b==c,
          "weather advection deterministic and independent of shell geometry");
    check(SamplePlanetaryCloudV1(planet,{0,R+1500,0},{},b)&&b==0&&
          SamplePlanetaryCloudV1(planet,{0,R+4500,0},{},b)&&b==0,
          "planetary shell exact density boundaries");
    planet.coverage=0;
    check(SamplePlanetaryCloudV1(planet,{0,R+3000,0},{},b)&&b==0,"zero coverage clear");
    CloudLayerV1 shell{};
    shell.id="planetary_test";shell.enabled=true;shell.densityId=std::string(kCloudPlanetaryV1);
    shell.densityParameters={float(R),1500,4500,1,12000,.85f,.002f};
    shell.placement.originMeters={0,-float(R),0};
    shell.placement.windMetersPerSecond={100,0,0};
    WeatherEnvironmentV1 planetWeather{};planetWeather.cloudLayers={shell};
    std::string planetText;WeatherEnvironmentV1 decodedPlanet;
    check(SerializeWeatherV1(planetWeather,registry,planetText)&&
          DeserializeWeatherV1(planetText,registry,decodedPlanet)&&decodedPlanet==planetWeather,
          "planetary provider serialization");
    float p0=0,p1=0;
    check(SampleCloudLayerV1(shell,registry,{{0,3000,0},0},p0)&&p0>0&&
          SampleCloudLayerV1(shell,registry,{{0,3000,0},10},p1)&&p0!=p1&&
          SampleCloudLayerV1(shell,registry,{{0,1500,0},10},p1)&&p1==0,
          "scene shell fixed while wind advects pattern");
    planetWeather.cloudLayers[0].placement.bounded=true;
    check(!ValidateWeatherV1(planetWeather,registry),"planetary layer rejects local AABB");
    std::cout<<"VQ015 planetary shell geometry and weather checks complete\n";
    float t=-1.0f;
    auto* none=registry.FindFog("fog.none");
    check(none->Transmittance({10,0,100},{},t) && t==1.0f,
          "no-op fog has unit transmittance");
    check(!none->Transmittance({10,2,100},{},t) && t==1.0f,
          "invalid no-op fog input leaves output untouched");
    const float fogParams[]={0.00022f,0.00065f,0,0,18000};
    auto* fog=registry.FindFog("fog.height.exp");
    check(fog->Transmittance({120,0,4000},fogParams,t) && t>0 && t<1,
          "analytic fog provider returns physical transmittance");
    const float invalidFogParams[]={-1,0,0,0,100};
    check(!fog->Transmittance({120,0,4000},invalidFogParams,t),
          "invalid fog parameters rejected");
    float density=-1;
    auto* noCloud=registry.FindDensity("cloud.density.none");
    check(noCloud->Sample({{0,0,0},10},{},density)&&density==0,
          "no-op density produces zero");
    Float3 radiance={1,1,1};
    auto* noLight=registry.FindLighting("cloud.lighting.none");
    check(noLight->Evaluate({}, {},radiance)&&radiance==Float3{0,0,0},
          "no-op cloud lighting produces black");

    // H3.6B-012: finite 3D density, placement, wind and exact ray integral.
    CloudLayerV1 ellipsoid{};
    ellipsoid.id="ellipsoid";
    ellipsoid.enabled=true;
    ellipsoid.densityId=std::string(kCloudEllipsoidV1);
    ellipsoid.densityParameters={10,5,20,.8f,.1f};
    ellipsoid.lightingId=std::string(kCloudConstantLightV1);
    ellipsoid.lightingParameters={.6f,.7f,.8f};
    ellipsoid.placement.originMeters={1,10,-30};
    ellipsoid.placement.windMetersPerSecond={2,0,0};
    ellipsoid.placement.timeOffsetSeconds=3;
    auto* ellipsoidModel=registry.FindDensity(kCloudEllipsoidV1);
    check(ellipsoidModel && ellipsoidModel->Version()==1,"ellipsoid provider registered");
    check(SampleCloudLayerV1(ellipsoid,registry,{{11,10,-30},2},density)&&
          std::abs(density-.8f)<1.e-6f,"advected center peak");
    check(SampleCloudLayerV1(ellipsoid,registry,{{11,12.5f,-30},2},density)&&
          std::abs(density-.45f)<1.e-6f,"vertical density variation");
    check(SampleCloudLayerV1(ellipsoid,registry,{{11,10,-10},2},density)&&
          density==0,"finite support in depth");
    ellipsoid.placement.bounded=true;
    ellipsoid.placement.localMinMeters={-10,-5,-20};
    ellipsoid.placement.localMaxMeters={10,5,0};
    check(SampleCloudLayerV1(ellipsoid,registry,{{11,10,-29},2},density)&&
          density==0,"authored local bounds clip advected cloud");
    WeatherEnvironmentV1 cloudWeather{};
    cloudWeather.cloudLayers={ellipsoid};
    std::string cloudText;
    WeatherEnvironmentV1 cloudRoundtrip;
    check(SerializeWeatherV1(cloudWeather,registry,cloudText)&&
          DeserializeWeatherV1(cloudText,registry,cloudRoundtrip)&&
          cloudRoundtrip==cloudWeather,"ellipsoid config exact roundtrip");
    auto invalid=ellipsoid;invalid.densityParameters[0]=0;
    const float oldDensity=density;
    check(!SampleCloudLayerV1(invalid,registry,{{11,10,-30},2},density)&&
          density==oldDensity,"invalid cloud leaves output unchanged");
    ellipsoid.placement.bounded=false;
    WeatherHdrInputV1 cloudRay{};
    cloudRay.ray.cameraWorldMeters={11,10,0};
    cloudRay.depth.backgroundDistanceMeters=100;
    cloudRay.preWeatherHdr={.1f,.2f,.3f};
    WeatherOpticalResultV1 cloudResult{};
    check(EvaluateCloudHdrReferenceV1(ellipsoid,registry,cloudRay,2,cloudResult)&&
          std::abs(cloudResult.transmittance-std::exp(-.8*.1*40*8/15))<1.e-6,
          "exact center chord cloud integral");
    cloudRay.depth.backgroundDistanceMeters=5;
    check(EvaluateCloudHdrReferenceV1(ellipsoid,registry,cloudRay,2,cloudResult)&&
          cloudResult.transmittance==1&&cloudResult.compositedHdr==cloudRay.preWeatherHdr,
          "ray stops before cloud");
    // H3.6B-014: independent lobed provider and deterministic advection.
    auto lobed=ellipsoid;
    lobed.densityId=std::string(kCloudLobedV1);
    lobed.densityParameters.push_back(1.f);
    float shape=0,replay=0,translated=0,base=0;
    check(SampleCloudLayerV1(lobed,registry,{{11,10,-30},2},shape)&&
          SampleCloudLayerV1(lobed,registry,{{11,10,-30},2},replay)&&shape==replay,
          "lobed deterministic sample");
    check(SampleCloudLayerV1(lobed,registry,{{13,10,-30},3},translated)&&
          translated==shape,"lobed wind translation");
    check(SampleCloudLayerV1(lobed,registry,{{11,10,-9},2},translated)&&
          translated==0,"lobed finite depth support");
    check(SampleCloudLayerV1(ellipsoid,registry,{{11,10,-30},2},base)&&
          std::abs(shape-base)>.001f,"lobed differs from smooth field");
    lobed.densityParameters[5]=0;
    check(SampleCloudLayerV1(lobed,registry,{{11,10,-30},2},shape)&&
          shape==base,"zero lobe blend matches original");
    lobed.densityParameters[5]=1;
    cloudWeather.cloudLayers={lobed};
    check(SerializeWeatherV1(cloudWeather,registry,cloudText)&&
          DeserializeWeatherV1(cloudText,registry,cloudRoundtrip)&&
          cloudRoundtrip==cloudWeather,"lobed serialization roundtrip");
    lobed.densityParameters[5]=1.1f;
    check(!SampleCloudLayerV1(lobed,registry,{{11,10,-30},2},shape),
          "invalid lobe blend rejected");
    auto cellular=ellipsoid;
    cellular.densityId=std::string(kCloudCellularV1);
    cellular.densityParameters={10,5,20,.8f,.1f,1.f,1.f,1.f};
    cellular.lightingId=std::string(kCloudBroadLightV1);
    cellular.lightingParameters={.9f,.4f,.4f};
    check(SampleCloudLayerV1(cellular,registry,{{11,10,-30},2},shape)&&
          SampleCloudLayerV1(cellular,registry,{{13,10,-30},3},translated)&&shape==translated,
          "cellular density repeatable under wind translation");
    check(SampleCloudLayerV1(cellular,registry,{{11,10,-9},2},translated)&&translated==0,
          "cellular finite support");
    cloudWeather.cloudLayers={cellular};
    check(SerializeWeatherV1(cloudWeather,registry,cloudText)&&
          DeserializeWeatherV1(cloudText,registry,cloudRoundtrip)&&cloudRoundtrip==cloudWeather,
          "cellular and broad lighting configuration roundtrip");
    auto invalidCell=cellular;invalidCell.densityParameters[7]=1.1f;
    check(!SampleCloudLayerV1(invalidCell,registry,{{11,10,-30},2},shape),
          "invalid cellular strength rejected");
    const auto* broadLight=registry.FindLighting(kCloudBroadLightV1);
    CloudLightingQueryV1 lightQuery{};
    lightQuery.sunDirectionToLight={0,0,1};
    lightQuery.viewRayDirection={0,0,-1};
    lightQuery.sunRadiance={1,1,1};
    lightQuery.sunTransmittance=.05f;
    Float3 broadRgb{},singleRgb{};
    const auto* singleLight=registry.FindLighting(kCloudSunLightV1);
    const float lp0[]={.9f,.4f,0.f},lp1[]={.9f,.4f,.4f};
    check(broadLight&&singleLight&&
          broadLight->Evaluate(lightQuery,lp0,broadRgb)&&
          singleLight->Evaluate(lightQuery,std::span<const float>(lp0,2),singleRgb)&&
          broadRgb==singleRgb,"zero broad weight matches single scattering");
    check(broadLight&&broadLight->Evaluate(lightQuery,lp1,broadRgb)&&
          broadRgb[0]>singleRgb[0],"broad scattering lifts shadowed backlight");
    auto cumulus=cellular;
    cumulus.densityId=std::string(kCloudCumulusV1);
    check(SampleCloudLayerV1(cumulus,registry,{{11,6,-30},2},shape)&&shape==0,
          "cumulus condensation base clips lower support");
    check(SampleCloudLayerV1(cumulus,registry,{{11,12.5f,-30},2},shape)&&shape>0,
          "cumulus rising turret contains density");
    check(SampleCloudLayerV1(cumulus,registry,{{13,12.5f,-30},3},translated)&&translated==shape,
          "cumulus wind translation");
    cumulus.densityParameters[5]=0;
    cellular.densityParameters[5]=0;
    check(SampleCloudLayerV1(cumulus,registry,{{11,10,-30},2},shape)&&
          SampleCloudLayerV1(cellular,registry,{{11,10,-30},2},base)&&shape==base,
          "zero cumulus shape blend preserves cellular ellipsoid");
    cumulus.densityParameters[5]=1;
    cloudWeather.cloudLayers={cumulus};
    check(SerializeWeatherV1(cloudWeather,registry,cloudText)&&
          DeserializeWeatherV1(cloudText,registry,cloudRoundtrip)&&cloudRoundtrip==cloudWeather,
          "cumulus serialization");
    std::vector<std::uint8_t> atlas;
    check(BuildCumulusDensityAtlasV1(1,.7f,1,atlas)&&
          atlas.size()==kCloudCacheWidthV1*kCloudCacheHeightV1*4u,
          "density atlas dimensions");
    if(atlas.size()==kCloudCacheWidthV1*kCloudCacheHeightV1*4u){
        bool nodes=true;
        constexpr unsigned n=kCloudCacheSideV1;
        for(unsigned z:{0u,17u,n/2,79u,n-1})
            for(unsigned y:{0u,31u,n/2,75u,n-1})
                for(unsigned x:{0u,15u,n/2,80u,n-1}){
                    const std::array<double,3> q{2.*x/(n-1)-1,2.*y/(n-1)-1,2.*z/(n-1)-1};
                    const auto index=((z/kCloudCacheTilesXV1*n+y)*kCloudCacheWidthV1+z%kCloudCacheTilesXV1*n+x)*4u;
                    const auto exact=EvaluateCumulusCloudEnvelopeV1(q,1,.7f,1);
                    const auto code=unsigned(atlas[index])*256u+atlas[index+1];
                    nodes &= std::abs(code/65535.-exact)<=.5/65535.+1.e-6;
                }
        check(nodes,"density atlas node quantization and tile addressing");
        // Independently inspect every macrocell marked empty, including halo.
        constexpr unsigned block=kCloudCacheBlockSideV1;
        const auto idx=[](unsigned x,unsigned y,unsigned z){
            return ((z/kCloudCacheTilesXV1*n+y)*kCloudCacheWidthV1+z%kCloudCacheTilesXV1*n+x)*4u;
        };
        bool safe=true;unsigned empty=0,occupied=0;
        for(unsigned z=0;z<n;z+=block)for(unsigned y=0;y<n;y+=block)for(unsigned x=0;x<n;x+=block){
            const auto marker=atlas[idx(x,y,z)+2];
            if(marker==255){++occupied;continue;}
            ++empty;safe &= marker==0;
            for(unsigned zz=z?z-1:0;zz<=std::min(n-1,z+block+1);++zz)
                for(unsigned yy=y?y-1:0;yy<=std::min(n-1,y+block+1);++yy)
                    for(unsigned xx=x?x-1:0;xx<=std::min(n-1,x+block+1);++xx){
                        const auto k=idx(xx,yy,zz);safe &= atlas[k]==0&&atlas[k+1]==0;
                    }
        }
        check(safe&&empty>0&&occupied>0,"conservative atlas occupancy and nontrivial empty space");
        std::cout<<"VQ014 empty_blocks="<<empty<<" occupied_blocks="<<occupied<<"\n";
        using Clock=std::chrono::steady_clock;
        std::vector<std::uint8_t> serial,parallel;
        const auto start=Clock::now();
        const bool serialOk=BuildCumulusDensityAtlasV1(1,.7f,1,serial,1);
        const auto middle=Clock::now();
        const bool parallelOk=BuildCumulusDensityAtlasV1(1,.7f,1,parallel,4);
        const auto end=Clock::now();
        check(serialOk&&parallelOk&&atlas==serial&&serial==parallel,
              "serial, auto and four-worker atlas exact byte parity");
        std::cout<<"VQ011 serial_ms="<<std::chrono::duration<double,std::milli>(middle-start).count()
                 <<" parallel4_ms="<<std::chrono::duration<double,std::milli>(end-middle).count()<<"\n";
        check(!BuildCumulusDensityAtlasV1(1,.7f,1,parallel,kCloudCacheMaxWorkersV1+1)
              &&parallel==serial,"invalid worker count preserves output");
        const auto size=atlas.size();
        check(!BuildCumulusDensityAtlasV1(2,.7f,1,atlas)&&atlas.size()==size,
              "invalid atlas build preserves prior result");
    }
    WeatherEnvironmentV1 weather;
    check(ValidateWeatherV1(weather,registry),"empty config valid");
    FogLayerV1 fogLayer;
    fogLayer.id="morning_mist";
    fogLayer.modelId="fog.height.exp";
    fogLayer.parameters.assign(std::begin(fogParams),std::end(fogParams));
    fogLayer.enabled=true;
    fogLayer.placement.bounded=true;
    fogLayer.placement.localMinMeters={-100,0,-100};
    fogLayer.placement.localMaxMeters={100,80,100};
    fogLayer.placement.windMetersPerSecond={0.5f,0,0};
    weather.fogLayers.push_back(fogLayer);
    CloudLayerV1 cloud;
    cloud.id="upper_cloud";
    cloud.enabled=true;
    cloud.densityId="cloud.density.constant";
    cloud.densityVersion=2;
    cloud.densityParameters={0.4f};
    cloud.placement.originMeters={0,2500,0};
    weather.cloudLayers.push_back(cloud);
    check(ValidateWeatherV1(weather,registry),"mixed fog and custom cloud validate");
    std::string bytes;
    check(SerializeWeatherV1(weather,registry,bytes) && bytes.starts_with("BLACK_WEATHER 1"),
          "deterministic versioned serialization");
    WeatherEnvironmentV1 recovered;
    check(DeserializeWeatherV1(bytes,registry,recovered) && recovered==weather,
          "complete configuration round-trip");
    std::string identical;
    check(SerializeWeatherV1(recovered,registry,identical) && bytes==identical,
          "serialization deterministic after round-trip");
    const auto unchanged=recovered;
    check(!DeserializeWeatherV1("BLACK_WEATHER 999\n",registry,recovered)&&recovered==unchanged,
          "unsupported schema rejected transactionally");
    check(!DeserializeWeatherV1(bytes+"garbage",registry,recovered)&&recovered==unchanged,
          "trailing tokens rejected transactionally");
    check(!DeserializeWeatherV1(std::string(32769,'x'),registry,recovered)&&recovered==unchanged,
          "oversized input rejected transactionally");
    auto duplicate=weather;
    duplicate.cloudLayers[0].id="morning_mist";
    check(!ValidateWeatherV1(duplicate,registry),"duplicate cross-kind layer IDs rejected");
    auto missing=weather;
    missing.fogLayers[0].modelId="fog.unknown";
    check(!ValidateWeatherV1(missing,registry),"missing provider rejected even when disabled");
    auto wrongVersion=weather;
    wrongVersion.cloudLayers[0].densityVersion=1;
    check(!ValidateWeatherV1(wrongVersion,registry),"provider version checked");
    {
        auto invalidBounds=weather;
        invalidBounds.fogLayers[0].placement.localMaxMeters[0]=-101;
        check(!ValidateWeatherV1(invalidBounds,registry),"inverted bounds rejected");
    }
    auto nonfinite=weather;
    nonfinite.cloudLayers[0].densityParameters[0]=std::numeric_limits<float>::quiet_NaN();
    check(!ValidateWeatherV1(nonfinite,registry),"NaN parameters rejected");
    Scene scene;
    check(scene.Revision()==0 && scene.WeatherRevision()==0 &&
          scene.WeatherV1()==WeatherEnvironmentV1{},"weather defaults empty and clean");
    check(scene.SetWeatherV1(weather,registry) && scene.Revision()==1 &&
          scene.WeatherRevision()==1 && scene.LightingRevision()==0 &&
          scene.AtmosphereRevision()==0,"weather revision is isolated");
    check(scene.SetWeatherV1(weather,registry) && scene.Revision()==1,
          "idempotent scene weather does not dirty revisions");
    check(!scene.SetWeatherV1(nonfinite,registry) && scene.Revision()==1 &&
          scene.WeatherV1()==weather,"invalid scene weather update transactional");
    check(scene.SetWeatherV1({},registry) && scene.Revision()==2 &&
          scene.WeatherRevision()==2,"scene weather can be cleared");
    std::cout<<(failures?"FAIL":"PASS")<<" weather foundation checks\n";
    return failures?EXIT_FAILURE:EXIT_SUCCESS;
}
