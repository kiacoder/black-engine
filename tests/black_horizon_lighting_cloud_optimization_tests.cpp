#include "black_horizon_clustered_lighting.h"
#include "black_horizon_weather_environment.h"
#include "black_horizon_weather.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <memory>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace black::horizon;

// Independent, deliberately unoptimized reference for the original gradient
// noise arithmetic. Keeping this beside the optimized implementation makes
// the work-reduction test sensitive to even one changed corner or weight.
double ReferenceNoise(const std::array<double,3>& q,double scale) noexcept {
    int cell[3];double f[3],u[3];
    for(int i=0;i<3;++i){
        const double x=q[i]*scale+17.0;
        cell[i]=static_cast<int>(std::floor(x));
        f[i]=x-cell[i];u[i]=f[i]*f[i]*f[i]*(f[i]*(f[i]*6-15)+10);
    }
    double sum=0;
    for(int z=0;z<2;++z)for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        std::uint32_t h=std::uint32_t(cell[0]+x)*73856093u^
            std::uint32_t(cell[1]+y)*19349663u^
            std::uint32_t(cell[2]+z)*83492791u;
        h^=h>>16;h*=0x7feb352du;h^=h>>15;
        const double dx=f[0]-x,dy=f[1]-y,dz=f[2]-z;
        const unsigned g=h&15u;
        const double a=g<8?dx:dy,b=g<4?dy:(g==12||g==14?dx:dz);
        const double v=(g&1?-a:a)+(g&2?-b:b);
        sum+=v*(x?u[0]:1-u[0])*(y?u[1]:1-u[1])*(z?u[2]:1-u[2]);
    }
    return std::clamp(.5+.5*sum,0.,1.);
}

double ReferenceDensity(const PlanetaryCloudSettingsV1& s,
    const std::array<double,3>& p,const std::array<double,3>& offset) noexcept {
    const double r=std::hypot(p[0],p[1],p[2]);
    const double h=(r-s.planetRadiusMeters-s.baseAltitudeMeters)/
        (s.topAltitudeMeters-s.baseAltitudeMeters);
    if(h<=0||h>=1||s.coverage==0||s.peakDensity==0)return 0;
    const auto smooth=[](double x){x=std::clamp(x,0.,1.);return x*x*(3-2*x);};
    std::array<double,3> weather{},detail{};
    for(int i=0;i<3;++i){
        weather[i]=(p[i]*(s.planetRadiusMeters/r)-offset[i])/s.weatherScaleMeters;
        detail[i]=(p[i]-offset[i])/s.weatherScaleMeters;
    }
    const double pattern=.7*ReferenceNoise(weather,1)+.3*ReferenceNoise(weather,3);
    const double mask=s.coverage==1?1:smooth((pattern-(1-s.coverage))/
        std::max(.05,s.coverage*.3));
    const double vertical=smooth(h/.18)*smooth((1-h)/.30);
    const double erosion=.65+.35*ReferenceNoise(detail,8);
    return s.peakDensity*vertical*mask*erosion;
}

long double ReferenceFogTransmittance(const ExponentialHeightFogV1& s,
    float cameraAltitude,float rayY,float endDistance,unsigned samples=16384) noexcept {
    const long double begin=s.startDistanceMeters;
    const long double end=std::min((long double)endDistance,
        (long double)s.maxDistanceMeters);
    if(end<=begin||s.densityPerMeter==0)return 1;
    const long double step=(end-begin)/samples;
    long double tau=0;
    for(unsigned i=0;i<samples;++i){
        const long double t=begin+((long double)i+.5L)*step;
        const long double height=std::max(0.0L,
            (long double)cameraAltitude+(long double)rayY*t-
            (long double)s.referenceHeightMeters);
        tau+=(long double)s.densityPerMeter*
            std::exp(-(long double)s.heightFalloffPerMeter*height)*step;
    }
    return std::exp(-std::min(100.0L,tau));
}

struct TestDensity final:CloudDensityProviderV1 {
    std::string_view Id()const noexcept override{return "cloud.density.test";}
    std::uint32_t Version()const noexcept override{return 1;}
    bool Validate(std::span<const float> p)const noexcept override{
        return p.size()==1&&std::isfinite(p[0])&&p[0]>=0&&p[0]<=1;
    }
    bool Sample(const CloudQueryV1&,std::span<const float> p,float& out)const noexcept override{
        if(!Validate(p))return false;
        out=p[0];return true;
    }
};
}

int main(){
    int failures=0;
    const auto check=[&](bool condition,const char* message){
        if(!condition){
            if(failures<20)std::cerr<<"FAIL: "<<message<<'\n';
            ++failures;
        }
    };

    // Registry lookup must preserve IDs, duplicates, unknown providers, and
    // allocation-free string_view queries.
    auto registry=MakeBuiltinWeatherRegistryV1();
    check(registry.FindFog("fog.height.exp")&&registry.FindDensity("cloud.density.planetary")&&
          registry.FindLighting("cloud.lighting.sun.broad"),"built-in registry lookups");
    check(!registry.FindDensity("cloud.density.missing"),"unknown registry lookup");
    const std::string almost="cloud.density.test-extra";
    const std::string prefix="cloud.density.test";
    check(!registry.FindDensity(std::string_view(almost.data(),prefix.size()+1)),
          "string_view lookup does not accept a prefix");
    check(registry.Register(std::make_shared<TestDensity>()),"custom registration sanity");
    check(registry.FindDensity("cloud.density.test"),"custom provider lookup");
    check(!registry.Register(std::make_shared<TestDensity>()),"duplicate provider rejected");

    // Exact cloud-pattern and density parity over signed cells, shell fades,
    // sparse masks, full coverage, and advected coordinates.
    std::mt19937_64 random(0xB1AC0DULL);
    const auto uniform=[&](double a,double b){return std::uniform_real_distribution<double>(a,b)(random);};
    double maxPatternDelta=0.;
    std::uint64_t densityChecks=0,patternChecks=0;
    for(double coverage:{0.,.25,.65,1.}){
        PlanetaryCloudSettingsV1 settings{};
        settings.coverage=coverage;
        const double R=settings.planetRadiusMeters;
        const double thickness=settings.topAltitudeMeters-settings.baseAltitudeMeters;
        const std::array<double,3> offsets[]{{0,0,0},{360,-80,120},{-1200,45,530}};
        for(const auto& offset:offsets){
            for(int i=0;i<1200;++i){
                const double z=uniform(-1,1),phi=uniform(0,6.283185307179586);
                const double radial=std::sqrt(std::max(0.,1-z*z));
                const std::array<double,3> direction{radial*std::cos(phi),z,radial*std::sin(phi)};
                const double radius=R+settings.baseAltitudeMeters+
                    thickness*uniform(-.25,1.25);
                std::array<double,3> p{};
                for(int k=0;k<3;++k)p[k]=direction[k]*radius;
                double actual=-1,expected=ReferenceDensity(settings,p,offset);
                check(SamplePlanetaryCloudV1(settings,p,offset,actual)&&actual==expected,
                      "optimized planetary density exactly matches reference");
                ++densityChecks;
            }
            for(double h:{0.,.0001,.18,.5,.70,.999999,1.}){
                const std::array<double,3> p{0,R+settings.baseAltitudeMeters+thickness*h,0};
                double actual=-1,expected=ReferenceDensity(settings,p,offset);
                check(SamplePlanetaryCloudV1(settings,p,offset,actual)&&actual==expected,
                      "shell boundary density exactly matches reference");
                ++densityChecks;
            }
        }
    }
    for(int i=0;i<4096;++i){
        const std::array<double,3> q{uniform(-100000,100000),uniform(-100000,100000),
            uniform(-100000,100000)};
        double actual=-1,expected=.7*ReferenceNoise(q,1)+.3*ReferenceNoise(q,3);
        const bool sampled=EvaluatePlanetaryWeatherPatternV1(q,actual);
        if(sampled)maxPatternDelta=std::max(maxPatternDelta,std::abs(actual-expected));
        check(sampled&&actual==expected,"optimized gradient pattern exactly matches reference");
        ++patternChecks;
    }
    double untouched=.375;
    check(!EvaluatePlanetaryWeatherPatternV1(
              {std::numeric_limits<double>::quiet_NaN(),0,0},untouched)&&untouched==.375,
          "invalid pattern remains transactional");

    // Independent long-double quadrature checks the stable analytic fog form,
    // including near-horizontal rays and rays crossing the ground datum.
    const ExponentialHeightFogV1 fog{0.00022f,0.00065f,0.0f,0.0f,18000.0f};
    std::uint64_t fogChecks=0;
    for(float altitude:{-20.0f,1.36f,1000.0f})for(float rayY:{-0.999999f,-.2f,-1.e-10f,0.f,1.e-10f,.35f})
        for(float length:{1000.0f,18000.0f}){
            float actual=0;
            const float expected=static_cast<float>(ReferenceFogTransmittance(fog,altitude,rayY,length));
            check(EvaluateExponentialHeightFogAnalyticV1(fog,altitude,rayY,length,actual)&&
                  std::abs(actual-expected)<=2.e-5f*(1.f+expected),
                  "stable analytic fog matches independent quadrature");
            ++fogChecks;
        }
    // A descending, near-horizontal ray exercises the small-negative-x
    // series. The odd terms must use |x|, not the signed optical-height
    // change; this case previously exposed a sign error in that expansion.
    const ExponentialHeightFogV1 descendingFog{
        0.0006516426719587631f,1.2941200683234597e-07f,
        3549.066122002134f,38.997680902444365f,18000.0f};
    float descendingActual=0;
    const float descendingExpected=static_cast<float>(ReferenceFogTransmittance(
        descendingFog,4790.759901796728f,-0.5142067816117808f,1475.8120345001944f));
    check(EvaluateExponentialHeightFogAnalyticV1(descendingFog,
              4790.759901796728f,-0.5142067816117808f,1475.8120345001944f,descendingActual)&&
          std::abs(descendingActual-descendingExpected)<=2.e-6f*(1.f+descendingExpected),
          "descending small-angle fog series matches quadrature");
    ++fogChecks;
    // Exercise nonzero start distances and both ground-crossing directions.
    // The smaller sample count is still an independent midpoint quadrature;
    // the moderate parameter ranges keep its discretization error well below
    // the assertion tolerance.
    std::mt19937_64 fogRandom(0xF06ULL);
    const auto fogUniform=[&](double a,double b){
        return std::uniform_real_distribution<double>(a,b)(fogRandom);
    };
    for(int i=0;i<64;++i) {
        ExponentialHeightFogV1 randomFog;
        randomFog.densityPerMeter=static_cast<float>(fogUniform(1.e-7,.005));
        randomFog.heightFalloffPerMeter=static_cast<float>(fogUniform(1.e-7,.01));
        randomFog.referenceHeightMeters=static_cast<float>(fogUniform(-1000,5000));
        randomFog.startDistanceMeters=static_cast<float>(fogUniform(0,10000));
        randomFog.maxDistanceMeters=static_cast<float>(
            fogUniform(randomFog.startDistanceMeters+1,30000));
        const float camera=static_cast<float>(fogUniform(-1000,10000));
        float ray=static_cast<float>(fogUniform(-1,1));
        if(i%17==0)ray=(i&1)?1.e-10f:-1.e-10f;
        const float length=static_cast<float>(
            fogUniform(0,randomFog.maxDistanceMeters+1000));
        float actual=0;
        const float expected=static_cast<float>(ReferenceFogTransmittance(
            randomFog,camera,ray,length,4096));
        check(EvaluateExponentialHeightFogAnalyticV1(
                  randomFog,camera,ray,length,actual)&&
              std::abs(actual-expected)<=2.e-5f*(1.f+expected),
              "randomized segment fog matches independent quadrature");
        ++fogChecks;
    }
    float invalidFog=.875f;
    check(!EvaluateExponentialHeightFogAnalyticV1(fog,0,
              std::numeric_limits<float>::quiet_NaN(),100,invalidFog)&&invalidFog==.875f,
          "invalid fog remains transactional");

    // Zero-energy lights are exact no-ops and do not require BRDF validation
    // work; ordinary local lighting still evaluates normally.
    DirectionalLight light{};
    Surface surface{};
    auto zero=light;zero.illuminanceLux=0;zero.directionToLight={};
    check(EvaluateDirect(zero,surface,{}, {})==Float3{},"zero directional light is a no-op");
    zero=light;zero.color={};
    check(EvaluateDirect(zero,surface,{}, {})==Float3{},"black directional light is a no-op");
    LocalLightV1 local{};
    local.intensityCandela=0;local.position={std::numeric_limits<float>::quiet_NaN(),0,0};
    check(EvaluateLocalLightV1(local,surface,{}, {}, {})==Float3{},
          "zero local light is a no-op");
    local=LocalLightV1{};local.color={};
    check(EvaluateLocalLightV1(local,surface,{}, {}, {})==Float3{},
          "black local light is a no-op");
    local=LocalLightV1{};local.position={0,0,2};local.radius=4;
    const auto lit=EvaluateLocalLightV1(local,surface,{0,0,1},{0,0,1},{0,0,1});
    check(lit[0]>0&&std::isfinite(lit[0]),"ordinary local lighting remains active");

    std::cout<<(failures?"FAIL":"PASS")<<" lighting/cloud optimization: density="<<densityChecks
             <<" pattern="<<patternChecks<<" fog="<<fogChecks
             <<" maxPatternDelta="<<std::scientific<<maxPatternDelta<<"\n";
    return failures?1:0;
}
