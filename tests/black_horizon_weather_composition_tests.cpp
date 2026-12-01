#include "black_horizon_weather_composition.h"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <memory>

using namespace black::horizon;
namespace {
bool Close(float a,float b,float tolerance=3.0e-5f){
    return std::isfinite(a)&&std::isfinite(b)&&
           std::abs(a-b)<=tolerance*(1.0f+(std::max)(std::abs(a),std::abs(b)));
}
struct TestCloud final: CloudDensityProviderV1 {
    std::string_view Id()const noexcept override{return "cloud.density.test";}
    std::uint32_t Version()const noexcept override{return 1;}
    bool Validate(std::span<const float> p)const noexcept override{return p.empty();}
    bool Sample(const CloudQueryV1&,std::span<const float> p,float& out)const noexcept override{
        if(!Validate(p))return false;
        out=0.5f;return true;
    }
};
}
int main(){
    int failures=0;
    auto check=[&](bool yes,const char* msg){
        if(!yes){std::cerr<<"FAIL: "<<msg<<'\n';++failures;}
    };
    auto providers=MakeBuiltinWeatherRegistryV1();
    check(providers.Register(std::make_shared<TestCloud>()),"test cloud registered");
    WeatherEnvironmentV1 env;
    FogLayerV1 fog;
    fog.id="fog_a";fog.enabled=true;fog.modelId="fog.height.exp";
    // Homogeneous density: tau=0.01 per 10 meters; sea-level clamp unused.
    fog.parameters={0.001f,0.0f,0.0f,0.0f,1000.0f};
    env.fogLayers.push_back(fog);
    WeatherHdrInputV1 in;
    in.ray.cameraWorldMeters={0,0,0};
    in.ray.unitDirection={0,0,-1};
    in.ray.cameraForward={0,0,-1};
    in.depth.hasOpaqueSurface=true;
    in.depth.nearMeters=1;
    in.depth.farMeters=101;
    // Axial view depth 10: z=f*(view-n)/(view*(f-n)).
    in.depth.forwardZ=101.0f*9.0f/(10.0f*100.0f);
    in.preWeatherHdr={10,4,1};
    in.fogSourceRadiance={0.5f,1,2};
    WeatherOpticalResultV1 out;
    check(EvaluateWeatherHdrReferenceV1(env,providers,in,out),"opaque pixel evaluation succeeds");
    const float t10=std::exp(-0.01f);
    check(out.hasOpaqueSurface&&Close(out.pathLengthMeters,10)&&
          Close(out.transmittance,t10),"true forward-Z pixel depth resolves to 10m");
    check(Close(out.compositedHdr[0],t10*10+(1-t10)*0.5f)&&
          Close(out.inScatteredRadiance[1],1-t10),
          "single layer HDR extinction + in-scattering is correct");

    // Off-axis depth must divide axial distance by cos(view ray, forward).
    in.ray.unitDirection={0.6f,0,-0.8f};
    check(EvaluateWeatherHdrReferenceV1(env,providers,in,out)&&
          Close(out.pathLengthMeters,12.5f)&&
          Close(out.transmittance,std::exp(-0.0125f)),
          "off-axis perspective depth is not mistaken for Euclidean ray distance");
    in.ray.unitDirection={0,0,-1};
    in.depth.hasOpaqueSurface=false;in.depth.forwardZ=1;
    in.depth.backgroundDistanceMeters=40;
    check(EvaluateWeatherHdrReferenceV1(env,providers,in,out)&&
          !out.hasOpaqueSurface&&Close(out.pathLengthMeters,40)&&
          Close(out.transmittance,std::exp(-0.04f)),
          "sky uses explicit background range, not virtual opaque geometry");
    in.depth.hasOpaqueSurface=true;
    in.depth.forwardZ=0;
    check(EvaluateWeatherHdrReferenceV1(env,providers,in,out)&&
          Close(out.pathLengthMeters,1),"near-plane depth maps to near distance");
    in.depth.forwardZ=1;
    check(EvaluateWeatherHdrReferenceV1(env,providers,in,out)&&
          Close(out.pathLengthMeters,101,1e-4f),"explicit far-plane opaque surface supported");

    // Bounded fog volume: segment [10,20] of the world ray.
    in.depth.hasOpaqueSurface=false;
    in.depth.backgroundDistanceMeters=40;
    auto bounded=env;
    bounded.fogLayers[0].placement.bounded=true;
    bounded.fogLayers[0].placement.localMinMeters={-1,-1,-20};
    bounded.fogLayers[0].placement.localMaxMeters={1,1,-10};
    check(EvaluateWeatherHdrReferenceV1(bounded,providers,in,out)&&
          Close(out.transmittance,t10),"AABB bounds clip fog to 10m segment");
    // Fog starts at global camera distance 15: only 5m of the box is visible.
    bounded.fogLayers[0].parameters[3]=15.0f;
    check(EvaluateWeatherHdrReferenceV1(bounded,providers,in,out)&&
          Close(out.transmittance,std::exp(-0.005f)),
          "camera-anchored start distance clips bounded volume correctly");
    bounded.fogLayers[0].parameters[3]=0;
    bounded.fogLayers[0].placement.localMinMeters[2]=-80;
    bounded.fogLayers[0].placement.localMaxMeters[2]=-60;
    check(EvaluateWeatherHdrReferenceV1(bounded,providers,in,out)&&
          out.transmittance==1.0f&&out.compositedHdr==in.preWeatherHdr,
          "fog behind sky integration horizon cannot fog the pixel");

    // A second physical fog layer contributes additive optical depth.
    auto stacked=env;
    auto second=fog;second.id="fog_b";second.priority=100;
    stacked.fogLayers.push_back(second);
    check(EvaluateWeatherHdrReferenceV1(stacked,providers,in,out)&&
          Close(out.transmittance,std::exp(-0.08f)),
          "identical overlapping fog doubles extinction optical depth");
    auto reverse=stacked;
    std::swap(reverse.fogLayers[0],reverse.fogLayers[1]);
    WeatherOpticalResultV1 reverseOut;
    check(EvaluateWeatherHdrReferenceV1(reverse,providers,in,reverseOut)&&
          Close(out.transmittance,reverseOut.transmittance)&&
          out.compositedHdr==reverseOut.compositedHdr,
          "physical fog is order-independent, not double-applied alpha blending");
    auto off=stacked;
    off.fogLayers[1].enabled=false;
    check(EvaluateWeatherHdrReferenceV1(off,providers,in,out)&&
          Close(out.transmittance,std::exp(-0.04f)),
          "disabled fog layer contributes no optical depth");
    off.fogLayers[0].modelId="fog.none";
    off.fogLayers[0].parameters.clear();
    check(EvaluateWeatherHdrReferenceV1(off,providers,in,out)&&
          out.transmittance==1.0f&&out.inScatteredRadiance==Float3{0,0,0},
          "no-op fog is an exact identity");

    auto noopCloud=env;
    CloudLayerV1 cloud;
    cloud.id="cloud_empty";cloud.enabled=true;
    noopCloud.cloudLayers.push_back(cloud);
    WeatherOpticalResultV1 base,withCloud;
    check(EvaluateWeatherHdrReferenceV1(env,providers,in,base)&&
          EvaluateWeatherHdrReferenceV1(noopCloud,providers,in,withCloud)&&
          base.compositedHdr==withCloud.compositedHdr,
          "enabled no-op cloud has no visual effect");
    // Unsupported modes fail closed. A future real cloud can't be ignored.
    auto unsupportedCloud=noopCloud;
    unsupportedCloud.cloudLayers[0].densityId="cloud.density.test";
    const auto unchanged=withCloud;
    check(!EvaluateWeatherHdrReferenceV1(unsupportedCloud,providers,in,withCloud)&&
          withCloud.compositedHdr==unchanged.compositedHdr,
          "enabled non-noop cloud rejected transactionally until cloud integrator exists");
    auto replace=env;
    replace.fogLayers[0].blend=WeatherBlendV1::Replace;
    check(!EvaluateWeatherHdrReferenceV1(replace,providers,in,withCloud)&&
          withCloud.compositedHdr==unchanged.compositedHdr,
          "unsupported Replace blend rejected transactionally");
    in.stage=WeatherInputStageV1::AlreadyWeatheredHDR;
    check(!EvaluateWeatherHdrReferenceV1(env,providers,in,withCloud)&&
          withCloud.compositedHdr==unchanged.compositedHdr,
          "cannot apply weather twice to already-fogged HDR");
    in.stage=WeatherInputStageV1::PreWeatherHDR;
    in.ray.unitDirection={1,0,-1}; // Not normalized.
    check(!EvaluateWeatherHdrReferenceV1(env,providers,in,withCloud),
          "nonunit ray direction fails closed");
    in.ray.unitDirection={0,0,-1};
    in.depth.forwardZ=std::numeric_limits<float>::quiet_NaN();
    check(!EvaluateWeatherHdrReferenceV1(env,providers,in,withCloud),
          "NaN device depth fails closed");
    in.depth.forwardZ=1.0f;
    in.preWeatherHdr[0]=-1.0f;
    check(!EvaluateWeatherHdrReferenceV1(env,providers,in,withCloud),
          "negative HDR radiance rejected");
    check(withCloud.compositedHdr==unchanged.compositedHdr,
          "all failures preserve output");
    // Independent numerical quadrature checks the analytic fog segment
    // integration across above-ground, below-ground, and crossing rays.
    auto* heightProvider=providers.FindFog("fog.height.exp");
    const float heightParams[]={0.00035f,0.00045f,0.0f,0.0f,10000.0f};
    for(float altitude:{-60.0f,0.0f,150.0f,2500.0f}) {
        for(float rayY:{-0.85f,-0.2f,0.0f,0.2f,0.85f}) {
            FogRayV1 segment{altitude,rayY,3200.0f,400.0f};
            float analytic=0.0f;
            check(heightProvider->Transmittance(segment,heightParams,analytic),
                  "height fog segment CPU oracle accepts valid segment");
            double tau=0.0;
            constexpr int count=8192;
            for(int i=0;i<count;++i) {
                const double position=400.0+(double(i)+0.5)*2800.0/count;
                const double height=(std::max)(0.0,double(altitude)+double(rayY)*position);
                tau+=0.00035*std::exp(-0.00045*height)*(2800.0/count);
            }
            const float numerical=static_cast<float>(std::exp(-tau));
            if(!Close(analytic,numerical,0.00015f))
                std::cerr<<"CASE altitude="<<altitude<<" rayY="<<rayY
                         <<" analytic="<<analytic<<" numeric="<<numerical<<'\n';
            check(Close(analytic,numerical,0.00015f),
                  "analytic bounded fog segment matches independent midpoint oracle");
        }
    }
    float untouched=0.875f;
    check(!heightProvider->Transmittance({0,0,10,20},heightParams,untouched)&&
          untouched==0.875f,
          "reversed fog segment rejects transactionally");
    check(heightProvider->Transmittance({0,0,100,100},heightParams,untouched)&&
          untouched==1.0f,
          "empty fog segment yields unit transmittance");
    std::cout<<(failures?"FAIL":"PASS")<<" weather HDR reference checks\n";
    return failures?EXIT_FAILURE:EXIT_SUCCESS;
}
