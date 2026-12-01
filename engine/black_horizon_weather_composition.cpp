#include "black_horizon_weather_composition.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace black::horizon {
namespace {
bool Finite3(const Float3& v) noexcept {
    return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
}
bool Nonnegative3(const Float3& v) noexcept {
    return Finite3(v) && v[0]>=0.0f && v[1]>=0.0f && v[2]>=0.0f;
}
double Dot(const Float3& a,const Float3& b) noexcept {
    return double(a[0])*b[0]+double(a[1])*b[1]+double(a[2])*b[2];
}
bool Unit(const Float3& v) noexcept {
    return Finite3(v) && std::abs(Dot(v,v)-1.0)<1.0e-3;
}
bool RayEndMeters(const WeatherHdrInputV1& in,double& out) noexcept {
    const auto& d=in.depth;
    if(!Finite3(in.ray.cameraWorldMeters)||
       !Unit(in.ray.unitDirection)||!Unit(in.ray.cameraForward)||
       !std::isfinite(d.forwardZ)||d.forwardZ<0.0f||d.forwardZ>1.0f||
       !std::isfinite(d.nearMeters)||d.nearMeters<=0.0f||
       !std::isfinite(d.farMeters)||d.farMeters<=d.nearMeters||
       !std::isfinite(d.backgroundDistanceMeters)||
       d.backgroundDistanceMeters<0.0f) return false;
    const double forwardCosine=Dot(in.ray.unitDirection,in.ray.cameraForward);
    if(forwardCosine<=1.0e-5) return false;
    if(!d.hasOpaqueSurface) {
        out=double(d.backgroundDistanceMeters);
        return true;
    }
    // D3D12/Vulkan NDC depth is [0,1]; near=0, far=1 (forward Z).
    // A device depth sample encodes axial view distance, NOT ray length.
    const double n=d.nearMeters, f=d.farMeters, z=d.forwardZ;
    const double denominator=f-z*(f-n);
    if(denominator<=0.0 || !std::isfinite(denominator))return false;
    out=(n*f/denominator)/forwardCosine;
    return std::isfinite(out) && out>=0.0 &&
           out<=double(std::numeric_limits<float>::max());
}

// Intersect an OBB-free, axis-aligned local fog volume with the view ray.
// Returns world-ray distances, clipped to [0, surface/background distance].
bool ClipLayer(const WeatherPlacementV1& place,const WeatherViewRayV1& ray,
               double maxDistance,double& start,double& end) noexcept {
    start=0.0;
    end=maxDistance;
    if(!place.bounded)return true;
    for(int axis=0;axis<3;++axis) {
        const double origin=double(ray.cameraWorldMeters[axis])-
                            double(place.originMeters[axis]);
        const double direction=ray.unitDirection[axis];
        const double lo=place.localMinMeters[axis];
        const double hi=place.localMaxMeters[axis];
        if(std::abs(direction)<1.0e-12) {
            if(origin<lo || origin>hi)return false;
            continue;
        }
        double a=(lo-origin)/direction;
        double b=(hi-origin)/direction;
        if(a>b)std::swap(a,b);
        start=(std::max)(start,a);
        end=(std::min)(end,b);
        if(end<=start)return false;
    }
    return end>start;
}
}

bool EvaluateWeatherHdrReferenceV1(
    const WeatherEnvironmentV1& environment,
    const WeatherProviderRegistryV1& providers,
    const WeatherHdrInputV1& input,
    WeatherOpticalResultV1& output) {
    // No output is ever changed until all data and provider calls succeed.
    if(!ValidateWeatherV1(environment,providers)||
       input.stage!=WeatherInputStageV1::PreWeatherHDR ||
       !Nonnegative3(input.preWeatherHdr)||
       !Nonnegative3(input.fogSourceRadiance))return false;

    double rayEnd=0;
    if(!RayEndMeters(input,rayEnd))return false;
    double totalT=1.0;
    for(const auto& cloud:environment.cloudLayers) {
        if(!cloud.enabled)continue;
        // Future cloud density/lighting require an actual 3D integrator.
        // No-op clouds may remain enabled without changing output.
        if(cloud.blend!=WeatherBlendV1::Physical ||
           cloud.densityId!="cloud.density.none" ||
           cloud.lightingId!="cloud.lighting.none")return false;
    }
    for(const auto& fog:environment.fogLayers) {
        if(!fog.enabled)continue;
        if(fog.blend!=WeatherBlendV1::Physical)return false;
        const auto* model=providers.FindFog(fog.modelId);
        if(!model)return false; // validated above, explicit defensive check
        double start=0,end=0;
        if(!ClipLayer(fog.placement,input.ray,rayEnd,start,end))continue;
        // The provider accepts float segment endpoints, preserving the
        // fixed camera origin so height and start-distance remain anchored.
        if(end>double(std::numeric_limits<float>::max()))return false;
        FogRayV1 ray{
            input.ray.cameraWorldMeters[1]-fog.placement.originMeters[1],
            input.ray.unitDirection[1],
            static_cast<float>(end),
            static_cast<float>(start)};
        if(!std::isfinite(ray.cameraAltitudeMeters)||
           ray.startDistanceMeters>ray.distanceMeters)return false;
        float layerT=-1.0f;
        if(!model->Transmittance(ray,fog.parameters,layerT)||
           !std::isfinite(layerT)||layerT<0.0f||layerT>1.0f)return false;
        // Physical extinction is additive in optical depth. Multiplying
        // transmittances is order-independent, even where volumes overlap.
        totalT*=double(layerT);
    }
    if(!std::isfinite(totalT)||totalT<0.0||totalT>1.0)return false;
    WeatherOpticalResultV1 result;
    result.pathLengthMeters=static_cast<float>(rayEnd);
    result.hasOpaqueSurface=input.depth.hasOpaqueSurface;
    result.transmittance=static_cast<float>(totalT);
    for(int i=0;i<3;++i) {
        // Grey extinction and shared constant in-scattering source:
        // Lout=T*Lscene + (1-T)*Lsource, once, before exposure/tone mapping.
        // This is NOT a full spatially varying single/multiple scatter model.
        const double source=input.fogSourceRadiance[i];
        const double scatter=(1.0-totalT)*source;
        const double composite=totalT*input.preWeatherHdr[i]+scatter;
        if(!std::isfinite(scatter)||!std::isfinite(composite)||
           scatter>double(std::numeric_limits<float>::max())||
           composite>double(std::numeric_limits<float>::max()))return false;
        result.inScatteredRadiance[i]=static_cast<float>(scatter);
        result.compositedHdr[i]=static_cast<float>(composite);
    }
    output=result;
    return true;
}
bool EvaluateCloudHdrReferenceV1(const CloudLayerV1& layer,
    const WeatherProviderRegistryV1& providers,const WeatherHdrInputV1& input,
    float timeSeconds,WeatherOpticalResultV1& output) {
    WeatherEnvironmentV1 environment{};
    environment.cloudLayers.push_back(layer);
    if(!ValidateWeatherV1(environment,providers)||
       layer.blend!=WeatherBlendV1::Physical ||
       layer.densityId!=kCloudEllipsoidV1 ||
       (layer.lightingId!=kCloudConstantLightV1&&layer.lightingId!="cloud.lighting.none")||
       input.stage!=WeatherInputStageV1::PreWeatherHDR ||
       !Nonnegative3(input.preWeatherHdr))return false;
    double rayEnd=0;
    Float3 origin{};
    if(!RayEndMeters(input,rayEnd)||!ResolveCloudOriginV1(layer.placement,timeSeconds,origin))
        return false;
    const auto& p=layer.densityParameters;
    auto placement=layer.placement;
    placement.originMeters=origin;
    double start=0,end=0,tau=0;
    if(layer.enabled && ClipLayer(placement,input.ray,rayEnd,start,end)) {
        // Solve the ellipsoid intersection in normalized space using a
        // closest-approach parameter, then integrate the quartic exactly.
        double q[3]{},d[3]{},dd=0,qd=0;
        for(int i=0;i<3;++i) {
            q[i]=(double(input.ray.cameraWorldMeters[i])-origin[i])/p[i];
            d[i]=double(input.ray.unitDirection[i])/p[i];
            dd+=d[i]*d[i];qd+=q[i]*d[i];
        }
        const double center=-qd/dd;
        double r2=0;
        for(int i=0;i<3;++i){
            const double v=q[i]+center*d[i];
            r2+=v*v;
        }
        if(r2<1.0) {
            const double half=std::sqrt((1-r2)/dd);
            start=(std::max)(start,center-half);
            end=(std::min)(end,center+half);
            if(end>start) {
                const double mid=(start+end)*.5, h=(end-start)*.5;
                double a=1,b=0,c=0;
                for(int i=0;i<3;++i) {
                    const double v=q[i]+mid*d[i],w=h*d[i];
                    a-=v*v;b-=2*v*w;c-=w*w;
                }
                const double mean=a*a+(b*b+2*a*c)/3+c*c/5;
                tau=double(p[3])*p[4]*(end-start)*(std::max)(0.0,mean);
            }
        }
    }
    if(!std::isfinite(tau)||tau<0)return false;
    Float3 source{};
    const auto* light=providers.FindLighting(layer.lightingId);
    if(!light||!light->Evaluate({},layer.lightingParameters,source)||
       !Nonnegative3(source))return false;
    const double t=std::exp(-tau);
    WeatherOpticalResultV1 result{};
    result.pathLengthMeters=static_cast<float>(rayEnd);
    result.hasOpaqueSurface=input.depth.hasOpaqueSurface;
    result.transmittance=static_cast<float>(t);
    for(int i=0;i<3;++i) {
        const double scatter=(1-t)*source[i];
        const double hdr=t*input.preWeatherHdr[i]+scatter;
        if(!std::isfinite(hdr)||hdr>std::numeric_limits<float>::max())return false;
        result.inScatteredRadiance[i]=static_cast<float>(scatter);
        result.compositedHdr[i]=static_cast<float>(hdr);
    }
    output=result;return true;
}
bool EvaluateSunCloudHdrReferenceV1(const CloudLayerV1& layer,
    const WeatherProviderRegistryV1& providers,const WeatherHdrInputV1& input,
    float timeSeconds,const SceneLightingV1& lighting,WeatherOpticalResultV1& output) {
    WeatherEnvironmentV1 environment{};
    environment.cloudLayers.push_back(layer);
    if(!ValidateWeatherV1(environment,providers)||!Validate(lighting)||
       layer.blend!=WeatherBlendV1::Physical ||
       (layer.densityId!=kCloudEllipsoidV1&&layer.densityId!=kCloudLobedV1&&layer.densityId!=kCloudDetailedV1&&layer.densityId!=kCloudCellularV1&&layer.densityId!=kCloudCumulusV1) ||
       (layer.lightingId!=kCloudSunLightV1&&layer.lightingId!=kCloudBroadLightV1) ||
       input.stage!=WeatherInputStageV1::PreWeatherHDR ||
       !Nonnegative3(input.preWeatherHdr))return false;
    double rayEnd=0;
    Float3 origin{};
    if(!RayEndMeters(input,rayEnd)||!ResolveCloudOriginV1(layer.placement,timeSeconds,origin))
        return false;
    const auto& p=layer.densityParameters;
    // Independent double-precision numerical integration of the full
    // clipped support box, including zero density outside the ellipsoid.
    double lo[3],hi[3],camera[3],sun[3];
    const auto& direct=lighting.sun.directional;
    const double sunLength=std::sqrt(Dot(direct.directionToLight,direct.directionToLight));
    if(sunLength<=0||!std::isfinite(sunLength))return false;
    bool empty=false;
    CloudLightingQueryV1 query{};
    query.viewRayDirection=input.ray.unitDirection;
    query.skyRadiance=lighting.environment.ambientRadiance;
    for(int i=0;i<3;++i){
        lo[i]=-p[i];hi[i]=p[i];
        if(layer.placement.bounded){
            lo[i]=(std::max)(lo[i],double(layer.placement.localMinMeters[i]));
            hi[i]=(std::min)(hi[i],double(layer.placement.localMaxMeters[i]));
        }
        if(hi[i]<=lo[i])empty=true;
        camera[i]=double(input.ray.cameraWorldMeters[i])-origin[i];
        sun[i]=direct.directionToLight[i]/sunLength;
        query.sunDirectionToLight[i]=static_cast<float>(sun[i]);
        const double irradiance=lighting.sun.enabled?double(direct.color[i])*direct.illuminanceLux:0;
        if(!std::isfinite(irradiance)||irradiance>std::numeric_limits<float>::max())return false;
        query.sunRadiance[i]=static_cast<float>(irradiance);
    }
    const auto density=[&](const double* x) {
        std::array<double,3> q{};
        for(int i=0;i<3;++i){
            if(x[i]<lo[i]||x[i]>hi[i])return 0.0;
            q[i]=x[i]/p[i];
        }
        return double(p[3])*(layer.densityId==kCloudCumulusV1?
            EvaluateCumulusCloudEnvelopeV1(q,p[5],p[6],p[7]):layer.densityId==kCloudCellularV1?
            EvaluateCellularCloudEnvelopeV1(q,p[5],p[6],p[7]):layer.densityId==kCloudDetailedV1?
            EvaluateDetailedCloudEnvelopeV1(q,p[5],p[6]):
            EvaluateLobedCloudEnvelopeV1(q,layer.densityId==kCloudLobedV1?p[5]:0.0));
    };
    double start=0,end=rayEnd;
    bool hit=layer.enabled&&!empty;
    for(int i=0;i<3&&hit;++i){
        const double d=input.ray.unitDirection[i];
        if(std::abs(d)<1.e-12){if(camera[i]<lo[i]||camera[i]>hi[i])hit=false;}
        else{
            double a=(lo[i]-camera[i])/d,b=(hi[i]-camera[i])/d;
            if(a>b)std::swap(a,b);
            start=(std::max)(start,a);end=(std::min)(end,b);
            if(end<=start)hit=false;
        }
    }
    double T=1,scatter[3]{};
    const auto* light=providers.FindLighting(layer.lightingId);
    if(!light)return false;
    if(hit&&p[3]>0&&p[4]>0){
        const double ds=(end-start)/512.;
        for(int step=0;step<512;++step){
            double x[3];
            for(int i=0;i<3;++i)x[i]=camera[i]+(start+(step+.5)*ds)*input.ray.unitDirection[i];
            const double rho=density(x);
            if(rho<=0)continue;
            double lightEnd=std::numeric_limits<double>::max();
            for(int i=0;i<3;++i){
                if(sun[i]>1.e-12)lightEnd=(std::min)(lightEnd,(hi[i]-x[i])/sun[i]);
                else if(sun[i]<-1.e-12)lightEnd=(std::min)(lightEnd,(lo[i]-x[i])/sun[i]);
            }
            const double lds=(std::max)(0.,lightEnd)/256.;
            double lightTau=0;
            for(int j=0;j<256;++j){
                double y[3];
                for(int i=0;i<3;++i)y[i]=x[i]+(j+.5)*lds*sun[i];
                lightTau+=density(y)*p[4]*lds;
            }
            query.density=static_cast<float>(rho);
            query.sunTransmittance=static_cast<float>(std::exp(-lightTau));
            Float3 source{};
            if(!light->Evaluate(query,layer.lightingParameters,source)||!Nonnegative3(source))return false;
            const double stepT=std::exp(-rho*p[4]*ds);
            const double weight=T*(-std::expm1(-rho*p[4]*ds));
            for(int ch=0;ch<3;++ch)scatter[ch]+=weight*source[ch];
            T*=stepT;
        }
    }
    WeatherOpticalResultV1 result{};
    result.pathLengthMeters=static_cast<float>(rayEnd);
    result.hasOpaqueSurface=input.depth.hasOpaqueSurface;
    result.transmittance=static_cast<float>(T);
    for(int ch=0;ch<3;++ch){
        const double hdr=T*input.preWeatherHdr[ch]+scatter[ch];
        if(!std::isfinite(hdr)||hdr>std::numeric_limits<float>::max())return false;
        result.inScatteredRadiance[ch]=static_cast<float>(scatter[ch]);
        result.compositedHdr[ch]=static_cast<float>(hdr);
    }
    output=result;return true;
}
} // namespace black::horizon
