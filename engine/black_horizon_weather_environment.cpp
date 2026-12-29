#include "black_horizon_weather_environment.h"
#include "black_horizon_weather.h"
#include <algorithm>
#include <bit>
#include <bit>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <unordered_set>
#if !defined(__EMSCRIPTEN__)
#include <atomic>
#include <thread>
#endif

namespace black::horizon {
namespace {
bool Token(std::string_view s) noexcept {
    if (s.empty() || s.size()>64) return false;
    for (char c:s)
        if (!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||
              (c>='0'&&c<='9')||c=='.'||c=='_'||c=='-')) return false;
    return true;
}
bool Finite3(const Float3& x) noexcept {
    return std::isfinite(x[0])&&std::isfinite(x[1])&&std::isfinite(x[2]);
}
bool ValidPlacement(const WeatherPlacementV1& x) noexcept {
    if (!Finite3(x.originMeters)||!Finite3(x.localMinMeters)||
        !Finite3(x.localMaxMeters)||!Finite3(x.windMetersPerSecond)||
        !std::isfinite(x.timeOffsetSeconds)) return false;
    for(int i=0;i<3;++i)
        if (x.bounded && x.localMinMeters[i]>x.localMaxMeters[i]) return false;
    return true;
}
bool ValidBlend(WeatherBlendV1 b) noexcept {
    return b==WeatherBlendV1::Physical || b==WeatherBlendV1::Replace;
}
bool ValidParams(std::span<const float> params) noexcept {
    if(params.size()>kWeatherMaxParametersV1) return false;
    for(float x:params) if(!std::isfinite(x)) return false;
    return true;
}
bool ValidRay(const FogRayV1& ray) noexcept {
    return std::isfinite(ray.cameraAltitudeMeters)&&
        std::isfinite(ray.directionY)&&ray.directionY>=-1.0f&&
        ray.directionY<=1.0f&&std::isfinite(ray.distanceMeters)&&
        ray.distanceMeters>=0.0f &&
        std::isfinite(ray.startDistanceMeters) &&
        ray.startDistanceMeters>=0.0f &&
        ray.startDistanceMeters<=ray.distanceMeters;
}
bool ValidCloudQuery(const CloudQueryV1& q) noexcept {
    return Finite3(q.worldPositionMeters)&&std::isfinite(q.timeSeconds);
}
bool ValidLightingQuery(const CloudLightingQueryV1& q) noexcept {
    return Finite3(q.sunDirectionToLight)&&Finite3(q.sunRadiance)&&
           Finite3(q.skyRadiance)&&std::isfinite(q.density)&&
           q.density>=0.0f&&q.density<=1.0f;
}
class NoFog final:public FogModelV1 {
public:
    std::string_view Id() const noexcept override {return "fog.none";}
    std::uint32_t Version() const noexcept override {return 1;}
    bool Validate(std::span<const float> p) const noexcept override {return p.empty();}
    bool Transmittance(const FogRayV1& q,std::span<const float> p,float& out) const noexcept override {
        if(!Validate(p)||!ValidRay(q)) return false;
        out=1.0f;return true;
    }
};
class HeightFog final:public FogModelV1 {
public:
    std::string_view Id() const noexcept override {return "fog.height.exp";}
    std::uint32_t Version() const noexcept override {return 1;}
    // density, falloff, referenceHeight, startDistance, maxDistance
    bool Validate(std::span<const float> p) const noexcept override {
        if(p.size()!=5 || !ValidParams(p))return false;
        return horizon::Validate(ExponentialHeightFogV1{p[0],p[1],p[2],p[3],p[4]});
    }
    bool Transmittance(const FogRayV1& q,std::span<const float> p,float& out) const noexcept override {
        if(!Validate(p)||!ValidRay(q))return false;
        // Keep the fog's start/max distances anchored to the camera even
        // when evaluating only the portion inside a bounded local volume.
        if (q.startDistanceMeters >= p[4] || q.distanceMeters <= p[3]) {
            out=1.0f;
            return true;
        }
        const auto fromCamera = (std::max)(p[3],q.startDistanceMeters);
        return EvaluateExponentialHeightFogAnalyticV1(
            ExponentialHeightFogV1{p[0],p[1],p[2],fromCamera,p[4]},
            q.cameraAltitudeMeters,q.directionY,q.distanceMeters,out);
    }
};
class NoCloud final:public CloudDensityProviderV1 {
public:
    std::string_view Id() const noexcept override {return "cloud.density.none";}
    std::uint32_t Version() const noexcept override {return 1;}
    bool Validate(std::span<const float> p) const noexcept override {return p.empty();}
    bool Sample(const CloudQueryV1& q,std::span<const float> p,float& out) const noexcept override {
        if(!Validate(p)||!ValidCloudQuery(q))return false;
        out=0.0f;return true;
    }
};
class EllipsoidCloud final:public CloudDensityProviderV1 {
public:
    std::string_view Id() const noexcept override {return kCloudEllipsoidV1;}
    std::uint32_t Version() const noexcept override {return 1;}
    bool Validate(std::span<const float> p) const noexcept override {
        return p.size()==5 && ValidParams(p) &&
            p[0]>=1 && p[0]<=10000 && p[1]>=1 && p[1]<=10000 &&
            p[2]>=1 && p[2]<=10000 && p[3]>=0 && p[3]<=1 &&
            p[4]>=0 && p[4]<=1;
    }
    bool Sample(const CloudQueryV1& q,std::span<const float> p,float& out) const noexcept override {
        if(!Validate(p)||!ValidCloudQuery(q))return false;
        double r2=0;
        for(int i=0;i<3;++i) {
            const double x=double(q.worldPositionMeters[i])/p[i];
            r2+=x*x;
        }
        const double envelope=(std::max)(0.0,1.0-r2);
        out=static_cast<float>(p[3]*envelope*envelope);
        return true;
    }
};
class LobedCloud final:public CloudDensityProviderV1 {
public:
    std::string_view Id() const noexcept override {return kCloudLobedV1;}
    std::uint32_t Version() const noexcept override {return 1;}
    bool Validate(std::span<const float> p) const noexcept override {
        return p.size()==6 && EllipsoidCloud{}.Validate(p.first(5)) &&
            std::isfinite(p[5]) && p[5]>=0 && p[5]<=1;
    }
    bool Sample(const CloudQueryV1& q,std::span<const float> p,float& out) const noexcept override {
        if(!Validate(p)||!ValidCloudQuery(q))return false;
        std::array<double,3> local{};
        for(int i=0;i<3;++i)local[i]=double(q.worldPositionMeters[i])/p[i];
        out=static_cast<float>(p[3]*EvaluateLobedCloudEnvelopeV1(local,p[5]));
        return true;
    }
};
class DetailedCloud final:public CloudDensityProviderV1 {
public:
    std::string_view Id() const noexcept override {return kCloudDetailedV1;}
    std::uint32_t Version() const noexcept override {return 1;}
    bool Validate(std::span<const float> p) const noexcept override {
        return p.size()==7 && LobedCloud{}.Validate(p.first(6)) &&
            std::isfinite(p[6]) && p[6]>=0 && p[6]<=1;
    }
    bool Sample(const CloudQueryV1& q,std::span<const float> p,float& out) const noexcept override {
        if(!Validate(p)||!ValidCloudQuery(q))return false;
        std::array<double,3> local{};
        for(int i=0;i<3;++i)local[i]=double(q.worldPositionMeters[i])/p[i];
        out=static_cast<float>(p[3]*EvaluateDetailedCloudEnvelopeV1(local,p[5],p[6]));
        return true;
    }
};
class CellularCloud final:public CloudDensityProviderV1 {
public:
    std::string_view Id() const noexcept override {return kCloudCellularV1;}
    std::uint32_t Version() const noexcept override {return 1;}
    bool Validate(std::span<const float> p) const noexcept override {
        return p.size()==8 && DetailedCloud{}.Validate(p.first(7)) &&
            std::isfinite(p[7]) && p[7]>=0 && p[7]<=1;
    }
    bool Sample(const CloudQueryV1& q,std::span<const float> p,float& out) const noexcept override {
        if(!Validate(p)||!ValidCloudQuery(q))return false;
        std::array<double,3> local{};
        for(int i=0;i<3;++i)local[i]=double(q.worldPositionMeters[i])/p[i];
        out=static_cast<float>(p[3]*EvaluateCellularCloudEnvelopeV1(local,p[5],p[6],p[7]));
        return true;
    }
};
class CumulusCloud final:public CloudDensityProviderV1 {
public:
    std::string_view Id() const noexcept override {return kCloudCumulusV1;}
    std::uint32_t Version() const noexcept override {return 1;}
    bool Validate(std::span<const float> p) const noexcept override {
        return CellularCloud{}.Validate(p);
    }
    bool Sample(const CloudQueryV1& q,std::span<const float> p,float& out) const noexcept override {
        if(!Validate(p)||!ValidCloudQuery(q))return false;
        std::array<double,3> local{};
        for(int i=0;i<3;++i)local[i]=double(q.worldPositionMeters[i])/p[i];
        out=static_cast<float>(p[3]*EvaluateCumulusCloudEnvelopeV1(local,p[5],p[6],p[7]));
        return true;
    }
};
class PlanetaryCloud final:public CloudDensityProviderV1 {
public:
    std::string_view Id() const noexcept override {return kCloudPlanetaryV1;}
    std::uint32_t Version() const noexcept override {return 1;}
    bool Validate(std::span<const float> p) const noexcept override {
        return p.size()==7 && ValidParams(p) &&
            ValidatePlanetaryCloudV1({p[0],p[1],p[2],p[3],p[4],p[5],p[6]});
    }
    bool Sample(const CloudQueryV1& q,std::span<const float> p,float& out) const noexcept override {
        if(!Validate(p)||!ValidCloudQuery(q))return false;
        double density=0;
        if(!SamplePlanetaryCloudV1({p[0],p[1],p[2],p[3],p[4],p[5],p[6]},
             {q.worldPositionMeters[0],q.worldPositionMeters[1],q.worldPositionMeters[2]}, {},density))return false;
        out=static_cast<float>(density);return true;
    }
};
// Deliberately independent lighting provider for the first optical oracle.
// Constant source radiance is not a physical sunlight/self-shadow model.
class ConstantCloudLight final:public CloudLightingProviderV1 {
public:
    std::string_view Id() const noexcept override {return kCloudConstantLightV1;}
    std::uint32_t Version() const noexcept override {return 1;}
    bool Validate(std::span<const float> p) const noexcept override {
        return p.size()==3 && ValidParams(p) &&
            p[0]>=0 && p[0]<=32 && p[1]>=0 && p[1]<=32 &&
            p[2]>=0 && p[2]<=32;
    }
    bool Evaluate(const CloudLightingQueryV1& q,std::span<const float> p,Float3& out) const noexcept override {
        if(!Validate(p)||!ValidLightingQuery(q))return false;
        out={p[0],p[1],p[2]};return true;
    }
};
class SunCloudLight:public CloudLightingProviderV1 {
public:
    std::string_view Id() const noexcept override {return kCloudSunLightV1;}
    std::uint32_t Version() const noexcept override {return 1;}
    bool Validate(std::span<const float> p) const noexcept override {
        return p.size()==2 && ValidParams(p) && p[0]>=0 && p[0]<=1 &&
               p[1]>=-.8f && p[1]<=.8f;
    }
    bool Evaluate(const CloudLightingQueryV1& q,std::span<const float> p,Float3& out) const noexcept override {
        if(!Validate(p)||!ValidLightingQuery(q)||!Finite3(q.viewRayDirection)||
           !std::isfinite(q.sunTransmittance)||q.sunTransmittance<0||q.sunTransmittance>1)
            return false;
        double ray2=0,sun2=0,mu=0;
        for(int i=0;i<3;++i){
            ray2+=double(q.viewRayDirection[i])*q.viewRayDirection[i];
            sun2+=double(q.sunDirectionToLight[i])*q.sunDirectionToLight[i];
            mu+=double(q.viewRayDirection[i])*q.sunDirectionToLight[i];
        }
        if(std::abs(ray2-1)>.001||std::abs(sun2-1)>.001)return false;
        mu=std::clamp(mu,-1.,1.);
        const double g=p[1],denom=1+g*g-2*g*mu;
        const double phase=(1-g*g)/(12.56637061435917295385*denom*std::sqrt(denom));
        // Convex mixture of normalized phase functions, with a less
        // attenuated isotropic lobe as a heuristic for higher-order scatter.
        // Not a solution of the multiple-scattering transport equation.
        const double w=p.size()==3?p[2]:0.;
        const double transport=(1-w)*q.sunTransmittance*phase+
            w*std::pow(double(q.sunTransmittance),.35)/12.56637061435917295385;
        Float3 result{};
        for(int i=0;i<3;++i){
            const double v=p[0]*(q.skyRadiance[i]+q.sunRadiance[i]*transport);
            if(q.skyRadiance[i]<0||q.sunRadiance[i]<0||!std::isfinite(v)||
               v>std::numeric_limits<float>::max())return false;
            result[i]=static_cast<float>(v);
        }
        out=result;return true;
    }
};
class BroadCloudLight final:public SunCloudLight {
public:
    std::string_view Id() const noexcept override {return kCloudBroadLightV1;}
    bool Validate(std::span<const float> p) const noexcept override {
        return p.size()==3 && SunCloudLight::Validate(p.first(2)) &&
            std::isfinite(p[2]) && p[2]>=0 && p[2]<=.5f;
    }
};
class NoCloudLighting final:public CloudLightingProviderV1 {
public:
    std::string_view Id() const noexcept override {return "cloud.lighting.none";}
    std::uint32_t Version() const noexcept override {return 1;}
    bool Validate(std::span<const float> p) const noexcept override {return p.empty();}
    bool Evaluate(const CloudLightingQueryV1& q,std::span<const float> p,Float3& out) const noexcept override {
        if(!Validate(p)||!ValidLightingQuery(q))return false;
        out={0,0,0};return true;
    }
};
template<class T> bool Insert(std::unordered_map<std::string,std::shared_ptr<const T>>& m,
                              std::shared_ptr<const T> p) {
    if(!p || !Token(p->Id()) || p->Version()==0) return false;
    return m.emplace(std::string(p->Id()),std::move(p)).second;
}
template<class T> const T* Lookup(const std::unordered_map<std::string,std::shared_ptr<const T>>& m,
                                   std::string_view id) noexcept {
    // Allocation-free lookup preserves noexcept even for untrusted IDs.
    for (const auto& [key, provider] : m)
        if (key == id) return provider.get();
    return nullptr;
}
void PutFloat(std::ostream& os,float x) {
    os<<' '<<std::hex<<std::setw(8)<<std::setfill('0')<<std::bit_cast<std::uint32_t>(x)
      <<std::dec<<std::setfill(' ');
}
bool GetFloat(std::istream& is,float& out) {
    std::string hex;
    if(!(is>>hex)||hex.size()!=8)return false;
    std::uint32_t bits=0;
    for(char c:hex) {
        bits<<=4;
        if(c>='0'&&c<='9')bits|=c-'0';
        else if(c>='a'&&c<='f')bits|=c-'a'+10;
        else return false;
    }
    out=std::bit_cast<float>(bits);
    return std::isfinite(out);
}
void PutPlacement(std::ostream& os,const WeatherPlacementV1& x) {
    os<<' '<<unsigned(x.bounded);
    for(float v:x.originMeters)PutFloat(os,v);
    for(float v:x.localMinMeters)PutFloat(os,v);
    for(float v:x.localMaxMeters)PutFloat(os,v);
    for(float v:x.windMetersPerSecond)PutFloat(os,v);
    PutFloat(os,x.timeOffsetSeconds);
}
bool GetPlacement(std::istream& is,WeatherPlacementV1& x) {
    unsigned bounded=0;
    if(!(is>>bounded)||bounded>1)return false;
    x.bounded=bounded!=0;
    for(float& v:x.originMeters)if(!GetFloat(is,v))return false;
    for(float& v:x.localMinMeters)if(!GetFloat(is,v))return false;
    for(float& v:x.localMaxMeters)if(!GetFloat(is,v))return false;
    for(float& v:x.windMetersPerSecond)if(!GetFloat(is,v))return false;
    return GetFloat(is,x.timeOffsetSeconds);
}
void PutParams(std::ostream& os,const std::vector<float>& p) {
    os<<' '<<p.size(); for(float v:p)PutFloat(os,v);
}
bool GetParams(std::istream& is,std::vector<float>& p) {
    unsigned count=0;
    if(!(is>>count)||count>kWeatherMaxParametersV1)return false;
    p.resize(count);
    for(float& v:p)if(!GetFloat(is,v))return false;
    return true;
}
bool GetFlags(std::istream& is,bool& enabled,std::uint32_t& priority,WeatherBlendV1& blend) {
    unsigned e=0,b=0;
    if(!(is>>e>>priority>>b)||e>1||b>1)return false;
    enabled=e!=0;blend=static_cast<WeatherBlendV1>(b);
    return true;
}
}
bool WeatherProviderRegistryV1::Register(std::shared_ptr<const FogModelV1> p){return Insert(fog_,std::move(p));}
bool WeatherProviderRegistryV1::Register(std::shared_ptr<const CloudDensityProviderV1> p){return Insert(density_,std::move(p));}
bool WeatherProviderRegistryV1::Register(std::shared_ptr<const CloudLightingProviderV1> p){return Insert(lighting_,std::move(p));}
const FogModelV1* WeatherProviderRegistryV1::FindFog(std::string_view id)const noexcept{return Lookup(fog_,id);}
const CloudDensityProviderV1* WeatherProviderRegistryV1::FindDensity(std::string_view id)const noexcept{return Lookup(density_,id);}
const CloudLightingProviderV1* WeatherProviderRegistryV1::FindLighting(std::string_view id)const noexcept{return Lookup(lighting_,id);}
WeatherProviderRegistryV1 MakeBuiltinWeatherRegistryV1(){
    WeatherProviderRegistryV1 r;
    r.Register(std::make_shared<NoFog>());
    r.Register(std::make_shared<HeightFog>());
    r.Register(std::make_shared<NoCloud>());
    r.Register(std::make_shared<NoCloudLighting>());
    r.Register(std::make_shared<EllipsoidCloud>());
    r.Register(std::make_shared<LobedCloud>());
    r.Register(std::make_shared<DetailedCloud>());
    r.Register(std::make_shared<CellularCloud>());
    r.Register(std::make_shared<CumulusCloud>());
    r.Register(std::make_shared<PlanetaryCloud>());
    r.Register(std::make_shared<BroadCloudLight>());
    r.Register(std::make_shared<ConstantCloudLight>());
    r.Register(std::make_shared<SunCloudLight>());
    return r;
}
double EvaluateLobedCloudEnvelopeV1(const std::array<double,3>& q,double blend) noexcept {
    const auto kernel=[&](double x,double y,double z,double rx,double ry,double rz){
        const double a=(q[0]-x)/rx,b=(q[1]-y)/ry,c=(q[2]-z)/rz;
        const double e=(std::max)(0.,1-a*a-b*b-c*c);
        return e*e;
    };
    const double base=kernel(0,0,0,1,1,1);
    if(blend==0)return base;
    // Compact smooth union. All six lobes stay within the radii AABB.
    double empty=1-kernel(0,-.12,0,.69,.63,.72);
    empty*=1-kernel(-.46,.03,.10,.53,.49,.58);
    empty*=1-kernel(.45,-.08,-.12,.54,.55,.59);
    empty*=1-kernel(-.08,.43,-.16,.47,.56,.49);
    empty*=1-kernel(.14,-.25,.46,.48,.48,.53);
    empty*=1-kernel(.25,.28,-.42,.42,.46,.57);
    return base+(1-empty-base)*blend;
}
// Integer lattice hash, quintic gradient interpolation. All integer
// operations are modulo 2^32, matching HLSL and GLSL unsigned arithmetic.
static double CloudGradientNoise(const std::array<double,3>& q,double scale) noexcept {
    int cell[3];double f[3],u[3];
    std::uint32_t lattice[3][2]{};
    double displacement[3][2]{},weight[3][2]{};
    constexpr std::uint32_t multiplier[3]{73856093u,19349663u,83492791u};
    for(int i=0;i<3;++i){
        const double x=q[i]*scale+17.0;
        cell[i]=static_cast<int>(std::floor(x));
        f[i]=x-cell[i];u[i]=f[i]*f[i]*f[i]*(f[i]*(f[i]*6-15)+10);
        // These values are invariant across the eight corners. Compute the
        // same unsigned products once, rather than repeating 24 multiplies
        // and all displacement/weight expressions in the hot noise loop.
        for(int corner=0;corner<2;++corner){
            lattice[i][corner]=std::uint32_t(cell[i]+corner)*multiplier[i];
            displacement[i][corner]=f[i]-double(corner);
            weight[i][corner]=corner?u[i]:1.0-u[i];
        }
    }
    double sum=0;
    for(int z=0;z<2;++z)for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        std::uint32_t h=lattice[0][x]^lattice[1][y]^lattice[2][z];
        h^=h>>16;h*=0x7feb352du;h^=h>>15;
        const double dx=displacement[0][x],dy=displacement[1][y],dz=displacement[2][z];
        const unsigned g=h&15u;
        const double a=g<8?dx:dy,b=g<4?dy:(g==12||g==14?dx:dz);
        const double v=(g&1?-a:a)+(g&2?-b:b);
        // Keep the original left-to-right accumulation and corner order:
        // this is an exact work reduction, not a changed noise integral.
        sum+=v*weight[0][x]*weight[1][y]*weight[2][z];
    }
    return std::clamp(.5+.5*sum,0.,1.);
}
// Exact integer Bernstein coefficients: quintic fade has degree-five
// Bernstein controls [0,0,0,1,1,1]. Degree elevation and multiplication
// by (t-corner) yield degree-six controls with denominator 6. Tensor
// products of three axes therefore have denominator 216.
namespace {
using CloudControls=std::array<std::int64_t,343>;
constexpr int CloudControlIndex(int x,int y,int z){return x+7*(y+7*z);}
CloudControls CloudNoiseControls(const std::array<int,3>& cell) noexcept {
    CloudControls result{};
    int weight[2][7]{},displacement[2][7]{};
    for(int corner=0;corner<2;++corner)for(int i=0;i<7;++i){
        const auto fade=[corner](int k){return corner?(k>=3?1:0):(k<3?1:0);};
        const int left=i?i*fade(i-1):0,right=i<6?(6-i)*fade(i):0;
        weight[corner][i]=left+right;
        displacement[corner][i]=left-corner*(left+right);
    }
    for(int z=0;z<2;++z)for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        std::uint32_t h=std::uint32_t(cell[0]+x)*73856093u ^
            std::uint32_t(cell[1]+y)*19349663u ^ std::uint32_t(cell[2]+z)*83492791u;
        h^=h>>16;h*=0x7feb352du;h^=h>>15;
        const unsigned g=h&15u;
        int gradient[3]{};
        gradient[g<8?0:1]+=(g&1)?-1:1;
        gradient[g<4?1:(g==12||g==14?0:2)]+=(g&2)?-1:1;
        for(int k=0;k<7;++k)for(int j=0;j<7;++j)for(int i=0;i<7;++i){
            const int wx=weight[x][i],wy=weight[y][j],wz=weight[z][k];
            result[CloudControlIndex(i,j,k)]+=gradient[0]*displacement[x][i]*wy*wz+
                gradient[1]*wx*displacement[y][j]*wz+gradient[2]*wx*wy*displacement[z][k];
        }
    }
    return result;
}
// Restrict a degree-six tensor Bernstein polynomial to one third of an
// axis using its blossom. Six integer de Casteljau steps multiply the
// denominator by 3^6, without rounding or floating-point arithmetic.
CloudControls CloudRestrictThird(const CloudControls& input,int axis,int third) noexcept {
    CloudControls out{};
    for(int j=0;j<7;++j)for(int k=0;k<7;++k){
        std::int64_t line[7]{};
        const auto index=[&](int i){
            return axis==0?CloudControlIndex(i,j,k):axis==1?CloudControlIndex(j,i,k):CloudControlIndex(j,k,i);
        };
        for(int i=0;i<7;++i)line[i]=input[index(i)];
        for(int i=0;i<7;++i){
            std::int64_t work[7];
            std::copy_n(line,7,work);
            for(int level=0;level<6;++level){
                const int t=third+(level>=6-i?1:0);
                for(int n=0;n<6-level;++n)work[n]=(3-t)*work[n]+t*work[n+1];
            }
            out[index(i)]=work[0];
        }
    }
    return out;
}
}
bool BuildPlanetaryWeatherCellBoundsV1(const std::array<int,3>& cell,
    PlanetaryWeatherCellBoundsV1& output) noexcept {
    // Bounded signed coordinates ensure 3*cell-34+corner cannot overflow.
    for(int v:cell)if(v<-100000000||v>100000000)return false;
    constexpr std::int64_t scale=387420489; // 3^18
    constexpr std::int64_t denominator=432*scale;
    constexpr std::int64_t patternDen=10*denominator;
    const auto coarse=CloudNoiseControls(cell);
    PlanetaryWeatherCellBoundsV1 result{};result.parentUpper=0;
    for(int z=0;z<3;++z){
        const auto cz=CloudRestrictThird(coarse,2,z);
        for(int y=0;y<3;++y){
            const auto cy=CloudRestrictThird(cz,1,y);
            for(int x=0;x<3;++x){
                const auto cx=CloudRestrictThird(cy,0,x);
                const auto fine=CloudNoiseControls({3*cell[0]-34+x,3*cell[1]-34+y,3*cell[2]-34+z});
                // Bernstein convex-hull property bounds each octave over the
                // entire closed child cell, including shared boundaries.
                const auto maxCoarse=*std::max_element(cx.begin(),cx.end());
                const auto maxFine=*std::max_element(fine.begin(),fine.end());
                const auto upperC=std::clamp(216*scale+maxCoarse,std::int64_t{0},denominator);
                const auto upperF=std::clamp((216+maxFine)*scale,std::int64_t{0},denominator);
                const auto upper=7*upperC+3*upperF;
                // Integer ceil guarantees no downward quantization.
                const auto encoded=static_cast<std::uint16_t>((upper*65535+patternDen-1)/patternDen);
                result.childUpper[x+3*(y+3*z)]=encoded;
                result.parentUpper=std::max(result.parentUpper,encoded);
            }
        }
    }
    output=result;return true;
}
namespace {
// Restrict an upper-control polynomial to a half-axis. The input is
// nonnegative. Round every output numerator upward after six exact
// integer blossom steps (denominator 64), retaining the input scale.
CloudControls CloudRestrictHalfUpper(const CloudControls& input,int axis,int half) noexcept {
    CloudControls out{};
    for(int j=0;j<7;++j)for(int k=0;k<7;++k){
        const auto index=[&](int i){
            return axis==0?CloudControlIndex(i,j,k):axis==1?CloudControlIndex(j,i,k):CloudControlIndex(j,k,i);
        };
        std::int64_t line[7]{};
        for(int i=0;i<7;++i)line[i]=input[index(i)];
        for(int i=0;i<7;++i){
            std::int64_t work[7];std::copy_n(line,7,work);
            for(int level=0;level<6;++level){
                const int t=half+(level>=6-i?1:0);
                for(int n=0;n<6-level;++n)work[n]=(2-t)*work[n]+t*work[n+1];
            }
            out[index(i)]=(work[0]+63)/64;
        }
    }
    return out;
}
}
bool BuildPlanetaryWeatherRefinedBoundsV1(const std::array<int,3>& cell,
    PlanetaryWeatherRefinedBoundsV1& output) noexcept {
    for(int v:cell)if(v<-100000000||v>100000000)return false;
    constexpr std::int64_t scale=387420489;
    constexpr std::int64_t den=432*scale,patternDen=10*den;
    const auto encode=[patternDen](std::int64_t u){
        u=std::clamp(u,std::int64_t{0},patternDen);
        return static_cast<std::uint16_t>((u*65535+patternDen-1)/patternDen);
    };
    const auto coarse=CloudNoiseControls(cell);
    PlanetaryWeatherRefinedBoundsV1 result{};result.parentUpper=0;
    for(int z=0;z<3;++z){
        const auto cz=CloudRestrictThird(coarse,2,z);
        for(int y=0;y<3;++y){
            const auto cy=CloudRestrictThird(cz,1,y);
            for(int x=0;x<3;++x){
                const auto cx=CloudRestrictThird(cy,0,x);
                const auto fine=CloudNoiseControls({3*cell[0]-34+x,3*cell[1]-34+y,3*cell[2]-34+z});
                const auto upperC=std::clamp(216*scale+*std::max_element(cx.begin(),cx.end()),std::int64_t{0},den);
                const auto upperF=std::clamp((216+*std::max_element(fine.begin(),fine.end()))*scale,std::int64_t{0},den);
                const auto oldUpper=7*upperC+3*upperF;
                CloudControls combined{};
                for(std::size_t i=0;i<combined.size();++i){
                    // max(0, polynomial) <= Bernstein interpolation of
                    // max(0, controls), by convexity. Ignoring the upper
                    // clamp only enlarges the bound. Both octaves are
                    // now in the same coordinates and denominator.
                    combined[i]=7*std::max(std::int64_t{0},216*scale+cx[i])+
                        3*std::max(std::int64_t{0},(216+fine[i])*scale);
                }
                std::uint16_t child=0;
                for(int sz=0;sz<2;++sz){
                    const auto hz=CloudRestrictHalfUpper(combined,2,sz);
                    for(int sy=0;sy<2;++sy){
                        const auto hy=CloudRestrictHalfUpper(hz,1,sy);
                        for(int sx=0;sx<2;++sx){
                            const auto hx=CloudRestrictHalfUpper(hy,0,sx);
                            const auto upper=std::min(oldUpper,*std::max_element(hx.begin(),hx.end()));
                            const auto code=encode(upper);
                            result.leafUpper[2*x+sx+6*(2*y+sy+6*(2*z+sz))]=code;
                            child=std::max(child,code);
                        }
                    }
                }
                result.childUpper[x+3*(y+3*z)]=child;
                result.parentUpper=std::max(result.parentUpper,child);
            }
        }
    }
    output=result;return true;
}
bool BuildPlanetaryGradientAtlasV1(const PlanetaryGradientOriginsV1& origins,
    std::vector<std::uint8_t>& rgba) noexcept {
    for(const auto& origin:origins)for(int v:origin)
        if(v<-100000000||v>100000000)return false;
    try {
        std::vector<std::uint8_t> result(kPlanetaryGradientWidthV1*kPlanetaryGradientHeightV1*4);
        for(unsigned octave=0;octave<3;++octave){
            const auto& o=origins[octave];
            for(unsigned z=0;z<32;++z)for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x){
                const unsigned tx=(z%8)*32+x,ty=octave*128+(z/8)*32+y;
                auto* dst=&result[(ty*kPlanetaryGradientWidthV1+tx)*4];
                const std::uint32_t x0=(std::uint32_t(o[0])+x)*73856093u;
                const std::uint32_t y0=(std::uint32_t(o[1])+y)*19349663u;
                const std::uint32_t z0=(std::uint32_t(o[2])+z)*83492791u;
                for(unsigned corner=0;corner<8;++corner){
                    std::uint32_t hash=(x0+(corner&1u)*73856093u)^
                        (y0+((corner>>1)&1u)*19349663u)^(z0+((corner>>2)&1u)*83492791u);
                    hash^=hash>>16;hash*=0x7feb352du;hash^=hash>>15;
                    dst[corner/2]|=static_cast<std::uint8_t>((hash&15u)<<((corner&1u)*4));
                }
            }
        }
        rgba.swap(result);return true;
    }catch(...){return false;}
}
bool EvaluatePlanetaryWeatherPatternV1(const std::array<double,3>& weatherPos,double& pattern) noexcept {
    for(double v:weatherPos)if(!std::isfinite(v)||std::abs(v)>1.e8-100)return false;
    pattern=.7*CloudGradientNoise(weatherPos,1)+.3*CloudGradientNoise(weatherPos,3);
    return true;
}
bool ValidatePlanetaryCloudV1(const PlanetaryCloudSettingsV1& s) noexcept {
    for(double v:{s.planetRadiusMeters,s.baseAltitudeMeters,s.topAltitudeMeters,s.coverage,
                  s.weatherScaleMeters,s.peakDensity,s.extinctionPerMeter})
        if(!std::isfinite(v))return false;
    return s.planetRadiusMeters>=1000 && s.planetRadiusMeters<=1.e8 &&
           s.baseAltitudeMeters>=0 && s.topAltitudeMeters>s.baseAltitudeMeters &&
           s.topAltitudeMeters<=1.e6 && s.coverage>=0 && s.coverage<=1 &&
           s.weatherScaleMeters>=100 && s.weatherScaleMeters<=1.e6 &&
           s.peakDensity>=0 && s.peakDensity<=1 && s.extinctionPerMeter>=0 && s.extinctionPerMeter<=1;
}
bool IntersectPlanetaryCloudV1(const PlanetaryCloudSettingsV1& s,
    const std::array<double,3>& p,const std::array<double,3>& d,
    double maxDistance,PlanetaryCloudIntervalsV1& output) noexcept {
    if(!ValidatePlanetaryCloudV1(s)||!std::isfinite(maxDistance)||maxDistance<0||maxDistance>1.e9)return false;
    double b=0,norm2=0;
    for(int i=0;i<3;++i){
        if(!std::isfinite(p[i])||std::abs(p[i])>1.e9||!std::isfinite(d[i])||std::abs(d[i])>1)return false;
        b+=p[i]*d[i];norm2+=d[i]*d[i];
    }
    if(std::abs(norm2-1)>1.e-10)return false;
    const double r=std::hypot(p[0],p[1],p[2]);
    PlanetaryCloudIntervalsV1 result{};
    if(r<s.planetRadiusMeters||maxDistance==0){output=result;return true;}
    const auto roots=[&](double radius,double& lo,double& hi){
        const double c=(r-radius)*(r+radius);
        const double disc=std::fma(b,b,-c);
        if(disc<=0)return false; // tangency has zero interval
        const double q=-b-std::copysign(std::sqrt(disc),b);
        if(q==0)return false;
        lo=std::min(q,c/q);hi=std::max(q,c/q);return true;
    };
    double lo=0,hi=0;
    if(roots(s.planetRadiusMeters,lo,hi)&&hi>0)
        maxDistance=std::min(maxDistance,std::max(0.,lo));
    if(!roots(s.planetRadiusMeters+s.topAltitudeMeters,lo,hi)){output=result;return true;}
    lo=std::max(0.,lo);hi=std::min(maxDistance,hi);
    const auto append=[&](double a,double b){if(b>a)result.segments[result.count++]={a,b};};
    if(hi>lo){
        double innerLo=0,innerHi=0;
        if(roots(s.planetRadiusMeters+s.baseAltitudeMeters,innerLo,innerHi)){
            append(lo,std::min(hi,innerLo));append(std::max(lo,innerHi),hi);
        }else append(lo,hi);
    }
    output=result;return true;
}
static bool SamplePlanetaryCloudImpl(const PlanetaryCloudSettingsV1& s,
    const std::array<double,3>& p,const std::array<double,3>& offset,double& density,
    const double* knownPattern) noexcept {
    if(!ValidatePlanetaryCloudV1(s))return false;
    for(int i=0;i<3;++i)if(!std::isfinite(p[i])||std::abs(p[i])>1.e9||
        !std::isfinite(offset[i])||std::abs(offset[i])>1.e9)return false;
    const double r=std::hypot(p[0],p[1],p[2]);
    const double h=(r-s.planetRadiusMeters-s.baseAltitudeMeters)/
        (s.topAltitudeMeters-s.baseAltitudeMeters);
    if(h<=0||h>=1||s.coverage==0||s.peakDensity==0){density=0;return true;}
    const auto smooth=[](double x){x=std::clamp(x,0.,1.);return x*x*(3-2*x);};
    const double vertical=smooth(h/.18)*smooth((1-h)/.30);
    // The shell fade is independent of all procedural noise. Avoid three
    // full gradient-noise evaluations at and around the exact zero shell.
    if(vertical==0){density=0;return true;}
    std::array<double,3> weather{};
    for(int i=0;i<3;++i)
        weather[i]=(p[i]*(s.planetRadiusMeters/r)-offset[i])/s.weatherScaleMeters;
    const double pattern=knownPattern?*knownPattern:(.7*CloudGradientNoise(weather,1)+.3*CloudGradientNoise(weather,3));
    const double mask=s.coverage==1?1:smooth((pattern-(1-s.coverage))/std::max(.05,s.coverage*.3));
    // A zero coverage mask is also an exact empty sample. Defer the detail
    // coordinates and erosion noise until they can affect the result.
    if(mask==0){density=0;return true;}
    std::array<double,3> detail{};
    for(int i=0;i<3;++i)detail[i]=(p[i]-offset[i])/s.weatherScaleMeters;
    const double erosion=.65+.35*CloudGradientNoise(detail,8);
    density=s.peakDensity*vertical*mask*erosion;return true;
}
bool SamplePlanetaryCloudV1(const PlanetaryCloudSettingsV1& s,
    const std::array<double,3>& p,const std::array<double,3>& offset,double& density) noexcept {
    return SamplePlanetaryCloudImpl(s,p,offset,density,nullptr);
}
namespace {
double SolarDot(const std::array<double,3>& a,const std::array<double,3>& b) noexcept {
    return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
}
bool ValidSolarInput(const PlanetaryCloudSettingsV1& s,const std::array<double,3>& p,
    const std::array<double,3>& sun,const std::array<double,3>& offset) noexcept {
    if(!ValidatePlanetaryCloudV1(s))return false;
    for(int i=0;i<3;++i)if(!std::isfinite(p[i])||std::abs(p[i])>1.e9||
        !std::isfinite(offset[i])||std::abs(offset[i])>1.e9||
        !std::isfinite(sun[i])||std::abs(sun[i])>1)return false;
    return std::abs(SolarDot(sun,sun)-1)<=1.e-12;
}
bool SolarGroundBlocked(const PlanetaryCloudSettingsV1& s,const std::array<double,3>& p,
    const std::array<double,3>& sun) noexcept {
    const double r=std::hypot(p[0],p[1],p[2]),b=SolarDot(p,sun);
    return r<s.planetRadiusMeters||(b<0&&b*b>(r-s.planetRadiusMeters)*(r+s.planetRadiusMeters));
}
// A global Euclidean density Lipschitz bound on points at r>=R:
// gradient noise has each partial <= .5*(1+1.875*4), norm <8.
// Radial projection R*p/|p| is nonexpansive between such endpoints.
// Product factors are in [0,1]. Smoothstep maximum derivative is 1.5.
double SolarDensityLipschitz(const PlanetaryCloudSettingsV1& s) noexcept {
    const double thickness=s.topAltitudeMeters-s.baseAltitudeMeters;
    const double vertical=1.5/(.18*thickness)+1.5/(.30*thickness);
    const double mask=s.coverage==1?0:1.5*8*(.7+.3*3)/(s.weatherScaleMeters*std::max(.05,s.coverage*.3));
    const double erosion=.35*8*8/s.weatherScaleMeters;
    return s.peakDensity*(vertical+mask+erosion);
}
}
bool BuildPlanetaryEmptyViewHistoryV1(const PlanetaryCloudSettingsV1& s,
    const std::array<double,3>& origin,const std::array<double,3>& direction,
    const std::array<double,3>& offset,double path,bool sky,PlanetaryEmptyViewHistoryV1& output) noexcept {
    PlanetaryEmptyViewHistoryV1 next{};
    if(!ValidSolarInput(s,origin,direction,offset)||
        !IntersectPlanetaryCloudV1(s,origin,direction,path,next.intervals))return false;
    next.settings=s;next.origin=origin;next.direction=direction;next.offset=offset;
    if(!sky||!next.intervals.count){output=next;return true;}
    double radius=1.e9;
    if(s.coverage==0||s.peakDensity==0||s.extinctionPerMeter==0){
        next.certified=true;next.radiusMeters=radius;output=next;return true;
    }
    if(s.coverage>=1){output=next;return true;}
    for(unsigned k=0;k<next.intervals.count;++k){
        const auto seg=next.intervals.segments[k];
        for(unsigned j=0;j<64;++j){
            const double t=seg.beginMeters+(j+.5)*(seg.endMeters-seg.beginMeters)/64;
            std::array<double,3> p{},q{};
            for(unsigned i=0;i<3;++i)p[i]=origin[i]+direction[i]*t;
            const double r=std::hypot(p[0],p[1],p[2]);
            if(r<s.planetRadiusMeters){output=next;return true;}
            for(unsigned i=0;i<3;++i)q[i]=(p[i]*(s.planetRadiusMeters/r)-offset[i])/s.weatherScaleMeters;
            double pattern=0;
            if(!EvaluatePlanetaryWeatherPatternV1(q,pattern))return false;
            const double margin=1-s.coverage-pattern-1.e-8;
            if(margin<=0){output=next;return true;}
            radius=std::min(radius,margin*s.weatherScaleMeters/(8*(.7+.3*3)));
        }
    }
    next.radiusMeters=radius;next.certified=radius>0;output=next;return true;
}
bool TryPlanetaryEmptyViewHistoryV1(const PlanetaryEmptyViewHistoryV1& h,
    const PlanetaryCloudSettingsV1& s,const std::array<double,3>& origin,
    const std::array<double,3>& direction,const std::array<double,3>& offset,
    double path,bool sky) noexcept {
    if(!sky||!h.certified||!(s==h.settings)||!std::isfinite(h.radiusMeters)||h.radiusMeters<=0||
        !ValidSolarInput(s,origin,direction,offset)||!ValidSolarInput(s,h.origin,h.direction,h.offset))return false;
    PlanetaryCloudIntervalsV1 now{};
    if(!IntersectPlanetaryCloudV1(s,origin,direction,path,now)||!now.count||
        now.count!=h.intervals.count||now.count>2)return false;
    // Matched normalized midpoint positions are affine in the segment
    // fraction. Convexity of the norm bounds every displacement by
    // the maximum endpoint displacement. Radial projection is
    // nonexpansive on points outside the planet; add wind travel.
    double displacement=0;
    for(unsigned k=0;k<now.count;++k){
        const auto a=h.intervals.segments[k],b=now.segments[k];
        if(!std::isfinite(a.beginMeters)||!std::isfinite(a.endMeters)||a.beginMeters<0||a.endMeters<=a.beginMeters)return false;
        for(unsigned endpoint=0;endpoint<2;++endpoint){
            const double t0=endpoint?a.endMeters:a.beginMeters,t1=endpoint?b.endMeters:b.beginMeters;
            std::array<double,3> delta{};
            for(unsigned i=0;i<3;++i)delta[i]=(origin[i]-h.origin[i])+direction[i]*t1-h.direction[i]*t0;
            displacement=std::max(displacement,std::hypot(delta[0],delta[1],delta[2]));
        }
    }
    const double wind=std::hypot(offset[0]-h.offset[0],offset[1]-h.offset[1],offset[2]-h.offset[2]);
    return displacement+wind+1.e-6<h.radiusMeters;
}
bool SamplePlanetarySolarReferenceV1(const PlanetaryCloudSettingsV1& s,
    const std::array<double,3>& p,const std::array<double,3>& sun,
    const std::array<double,3>& offset,double& transmittance) noexcept {
    if(!ValidSolarInput(s,p,sun,offset))return false;
    if(SolarGroundBlocked(s,p,sun)){transmittance=0;return true;}
    PlanetaryCloudIntervalsV1 intervals{};
    if(!IntersectPlanetaryCloudV1(s,p,sun,1.e9,intervals))return false;
    double tau=0;
    for(unsigned i=0;i<intervals.count;++i){
        const auto& segment=intervals.segments[i];
        const double ds=(segment.endMeters-segment.beginMeters)/12;
        double sum=0;
        for(int j=0;j<12;++j){
            const double t=segment.beginMeters+(j+.5)*ds;
            double density=0;
            if(!SamplePlanetaryCloudV1(s,{p[0]+sun[0]*t,p[1]+sun[1]*t,p[2]+sun[2]*t},offset,density))return false;
            sum+=density;
        }
        tau+=sum*ds*s.extinctionPerMeter;
    }
    transmittance=std::exp(-std::min(tau,100.));return true;
}
namespace {
struct SolarRange {double lo=0,hi=1;};
using SolarControls=std::array<double,343>;
// Restrict a tensor Bernstein polynomial to a closed subinterval.
// Each coefficient is the blossom evaluated at repeated lo/hi arguments.
SolarControls SolarRestrictAxis(const SolarControls& input,int axis,double lo,double hi) noexcept {
    if(lo==0&&hi==1)return input;
    SolarControls out{};
    for(int j=0;j<7;++j)for(int k=0;k<7;++k){
        const auto index=[&](int i){
            return axis==0?CloudControlIndex(i,j,k):axis==1?CloudControlIndex(j,i,k):CloudControlIndex(j,k,i);
        };
        double line[7];
        for(int i=0;i<7;++i)line[i]=input[index(i)];
        for(int i=0;i<7;++i){
            double work[7];std::copy_n(line,7,work);
            for(int level=0;level<6;++level){
                const double t=level>=6-i?hi:lo;
                for(int n=0;n<6-level;++n)work[n]=(1-t)*work[n]+t*work[n+1];
            }
            out[index(i)]=work[0];
        }
    }
    return out;
}
SolarRange SolarNoiseRange(const std::array<double,3>& q,double frequency,double radius) noexcept {
    std::array<double,3> lo{},hi{};
    std::array<int,3> first{},last{};
    unsigned count=1;
    for(int i=0;i<3;++i){
        const double p=q[i]*frequency+17.;
        // Enlarge the local domain to cover ordinary double coordinate error.
        const double guard=1.e-8+std::abs(p)*1.e-14;
        lo[i]=p-radius*frequency-guard;hi[i]=p+radius*frequency+guard;
        if(!std::isfinite(lo[i])||!std::isfinite(hi[i])||
            lo[i]<-100000000||hi[i]>100000000)return {};
        first[i]=static_cast<int>(std::floor(lo[i]));
        last[i]=static_cast<int>(std::floor(hi[i]));
        const int n=last[i]-first[i]+1;
        if(n>3)return {};
        count*=static_cast<unsigned>(n);
    }
    if(count>8)return {}; // bounded work; global bound remains available
    SolarRange result{1.,0.};
    for(int z=first[2];z<=last[2];++z)for(int y=first[1];y<=last[1];++y)
    for(int x=first[0];x<=last[0];++x){
        const std::array<int,3> cell{x,y,z};
        const auto integer=CloudNoiseControls(cell);
        SolarControls controls{};
        for(std::size_t i=0;i<controls.size();++i)controls[i]=.5+double(integer[i])/432.;
        for(int axis=0;axis<3;++axis){
            const double a=std::clamp(lo[axis]-cell[axis],0.,1.);
            const double b=std::clamp(hi[axis]-cell[axis],0.,1.);
            controls=SolarRestrictAxis(controls,axis,a,b);
        }
        const auto mm=std::minmax_element(controls.begin(),controls.end());
        result.lo=std::min(result.lo,std::clamp(*mm.first-1.e-10,0.,1.));
        result.hi=std::max(result.hi,std::clamp(*mm.second+1.e-10,0.,1.));
    }
    return result;
}
SolarRange SolarLocalDensityRange(const PlanetaryCloudSettingsV1& s,
    const std::array<double,3>& p,const std::array<double,3>& offset,double radius) noexcept {
    if(s.coverage==0||s.peakDensity==0)return {0,0};
    const double r=std::hypot(p[0],p[1],p[2]);
    const double thickness=s.topAltitudeMeters-s.baseAltitudeMeters;
    const double h0=(r-radius-s.planetRadiusMeters-s.baseAltitudeMeters-1.e-5)/thickness;
    const double h1=(r+radius-s.planetRadiusMeters-s.baseAltitudeMeters+1.e-5)/thickness;
    if(h1<=0||h0>=1)return {0,0};
    const auto smooth=[](double x){x=std::clamp(x,0.,1.);return x*x*(3-2*x);};
    // The two ramps never overlap. Envelope is monotone on each ramp
    // and exactly one on [.18,.70].
    const auto envelope=[&](double h){return smooth(h/.18)*smooth((1-h)/.30);};
    const double v0=envelope(h0),v1=envelope(h1);
    const SolarRange vertical{std::min(v0,v1),h0<=.70&&h1>=.18?1.:std::max(v0,v1)};
    if(vertical.hi==0)return {0,0};
    if(r-radius<s.planetRadiusMeters||r<=0)return {0,s.peakDensity};
    const double scale=s.weatherScaleMeters;
    std::array<double,3> weather{},detail{};
    for(int i=0;i<3;++i){
        weather[i]=(p[i]*(s.planetRadiusMeters/r)-offset[i])/scale;
        detail[i]=(p[i]-offset[i])/scale;
    }
    const double qRadius=radius/scale;
    SolarRange mask{1,1};
    if(s.coverage<1){
        const auto broad=SolarNoiseRange(weather,1.,qRadius);
        const auto fine=SolarNoiseRange(weather,3.,qRadius);
        const double edge=1-s.coverage,width=std::max(.05,s.coverage*.3);
        mask={smooth((.7*broad.lo+.3*fine.lo-edge)/width),
              smooth((.7*broad.hi+.3*fine.hi-edge)/width)};
    }
    if(mask.hi==0)return {0,0};
    const auto noise=SolarNoiseRange(detail,8.,qRadius);
    return {std::max(0.,s.peakDensity*vertical.lo*mask.lo*(.65+.35*noise.lo)-1.e-9),
            std::min(s.peakDensity,s.peakDensity*vertical.hi*mask.hi*(.65+.35*noise.hi)+1.e-9)};
}
}
static bool BuildPlanetarySolarCertificateImpl(const PlanetaryCloudSettingsV1& s,
    const std::array<double,3>& center,const std::array<double,3>& sun,
    const std::array<double,3>& offset,double radius,
    PlanetarySolarCertificateV1& output,bool local) noexcept {
    if(!ValidSolarInput(s,center,sun,offset)||!std::isfinite(radius)||radius<0||radius>1.e6)return false;
    PlanetarySolarCertificateV1 result{};result.center=center;result.radiusMeters=radius;
    result.settings=s;result.sun=sun;result.offset=offset;
    if(!SamplePlanetarySolarReferenceV1(s,center,sun,offset,result.centerTransmittance))return false;
    const double r=std::hypot(center[0],center[1],center[2]);
    const double outer=s.planetRadiusMeters+s.topAltitudeMeters;
    const double inner=s.planetRadiusMeters+s.baseAltitudeMeters;
    const double b=SolarDot(center,sun);
    // Entire convex ball must lie inside shell, and all rays outward.
    // Fail closed at tangency, ground visibility and interval topology changes.
    constexpr double guard=1.e-5;
    if(r-radius<=inner+guard||r+radius>=outer-guard||b-radius<=guard){output=result;return true;}
    const double c=(outer-r)*(outer+r);
    const double length=c/(std::sqrt(b*b+c)+b);
    // Implicit exit-sphere derivative: |dt/dp|=Rtop/(p.dot(sun)+t).
    // Every p in the ball has dot>=b-radius, hence a uniform bound.
    const double lengthDelta=radius*outer/(b-radius)+guard;
    const double minLength=std::max(0.,length-lengthDelta),maxLength=length+lengthDelta;
    const double L=SolarDensityLipschitz(s);
    double lower=0,upper=0;
    for(int j=0;j<12;++j){
        const double f=(j+.5)/12,t=f*length;
        double density=0;
        if(!SamplePlanetaryCloudV1(s,{center[0]+sun[0]*t,center[1]+sun[1]*t,center[2]+sun[2]*t},offset,density))return false;
        const double delta=L*(radius+f*lengthDelta)+1.e-9;
        double lo=std::max(0.,density-delta),hi=std::min(s.peakDensity,density+delta);
        if(local){
            const auto range=SolarLocalDensityRange(s,{center[0]+sun[0]*t,center[1]+sun[1]*t,
                center[2]+sun[2]*t},offset,radius+f*lengthDelta);
            const double refinedLo=std::max(lo,range.lo),refinedHi=std::min(hi,range.hi);
            // Fail back to the global bound if numerical inconsistency is detected.
            if(refinedLo<=density&&density<=refinedHi){lo=refinedLo;hi=refinedHi;}
        }
        lower+=lo;upper+=hi;
    }
    const double tauLo=std::max(0.,lower*minLength*s.extinctionPerMeter/12-1.e-9);
    const double tauHi=upper*maxLength*s.extinctionPerMeter/12+1.e-9;
    result.lowerTransmittance=std::max(0.,std::exp(-std::min(tauHi,100.))-1.e-12);
    result.upperTransmittance=std::min(1.,std::exp(-std::min(tauLo,100.))+1.e-12);
    result.lowerTransmittance=std::min(result.lowerTransmittance,result.centerTransmittance);
    result.upperTransmittance=std::max(result.upperTransmittance,result.centerTransmittance);
    result.certified=true;output=result;return true;
}
bool BuildPlanetarySolarCertificateV1(const PlanetaryCloudSettingsV1& s,
    const std::array<double,3>& center,const std::array<double,3>& sun,
    const std::array<double,3>& offset,double radius,PlanetarySolarCertificateV1& output) noexcept {
    return BuildPlanetarySolarCertificateImpl(s,center,sun,offset,radius,output,false);
}
bool BuildPlanetarySolarLocalCertificateV1(const PlanetaryCloudSettingsV1& s,
    const std::array<double,3>& center,const std::array<double,3>& sun,
    const std::array<double,3>& offset,double radius,PlanetarySolarCertificateV1& output) noexcept {
    return BuildPlanetarySolarCertificateImpl(s,center,sun,offset,radius,output,true);
}
bool TryPlanetarySolarCertificateV1(const PlanetarySolarCertificateV1& c,
    const PlanetaryCloudSettingsV1& settings,const std::array<double,3>& sun,
    const std::array<double,3>& offset,const std::array<double,3>& p,double tolerance,double& transmittance) noexcept {
    if(!(c.settings==settings)||c.sun!=sun||c.offset!=offset)return false;
    if(!c.certified||!std::isfinite(tolerance)||tolerance<0||tolerance>1||
        !std::isfinite(c.radiusMeters)||c.radiusMeters<0||
        !std::isfinite(c.lowerTransmittance)||!std::isfinite(c.upperTransmittance)||
        !std::isfinite(c.centerTransmittance)||c.lowerTransmittance<0||c.upperTransmittance>1||
        c.centerTransmittance<c.lowerTransmittance||c.centerTransmittance>c.upperTransmittance)return false;
    for(int i=0;i<3;++i)if(!std::isfinite(p[i])||!std::isfinite(c.center[i]))return false;
    if(std::hypot(p[0]-c.center[0],p[1]-c.center[1],p[2]-c.center[2])>c.radiusMeters)return false;
    if(std::max(c.centerTransmittance-c.lowerTransmittance,c.upperTransmittance-c.centerTransmittance)>tolerance)return false;
    transmittance=c.centerTransmittance;return true;
}
bool PlanetarySolarCacheV1::Configure(double cellMeters,unsigned slots) noexcept {
    if(!std::isfinite(cellMeters)||cellMeters<1||cellMeters>10000||slots<1||slots>65536)return false;
    try{
        std::vector<Entry> replacement(slots);
        entries_.swap(replacement);cellMeters_=cellMeters;
        frameValid_=false;budget_=0;stats_={};return true;
    }catch(...){return false;}
}
bool PlanetarySolarCacheV1::BeginFrame(const PlanetaryCloudSettingsV1& settings,
    const std::array<double,3>& sun,const std::array<double,3>& offset,unsigned buildBudget) noexcept {
    if(entries_.empty()||!ValidSolarInput(settings,{0,0,0},sun,offset))return false;
    if(!frameValid_||!(settings_==settings)||sun_!=sun||offset_!=offset){
        for(auto& e:entries_)e.valid=false;
        if(frameValid_)++stats_.invalidations;
        settings_=settings;sun_=sun;offset_=offset;frameValid_=true;
    }
    budget_=std::min(buildBudget,static_cast<unsigned>(entries_.size()));
    return true;
}
bool PlanetarySolarCacheV1::Query(const std::array<double,3>& p,double tolerance,double& transmittance) noexcept {
    if(!frameValid_||!ValidSolarInput(settings_,p,sun_,offset_)||
        !std::isfinite(tolerance)||tolerance<0||tolerance>1)return false;
    ++stats_.queries;
    std::array<std::int64_t,3> key{};
    std::array<double,3> center{};
    std::uint64_t hash=14695981039346656037ull;
    for(int i=0;i<3;++i){
        key[i]=static_cast<std::int64_t>(std::floor(p[i]/cellMeters_));
        center[i]=(double(key[i])+.5)*cellMeters_;
        hash^=static_cast<std::uint64_t>(key[i]);hash*=1099511628211ull;
    }
    auto& e=entries_[hash%entries_.size()];
    if(!e.valid||e.key!=key){
        if(budget_){
            --budget_;
            const auto start=std::chrono::steady_clock::now();
            PlanetarySolarCertificateV1 cert{};
            const bool built=BuildPlanetarySolarLocalCertificateV1(settings_,center,sun_,offset_,
                std::sqrt(3.)*.5*cellMeters_+1.e-6,cert);
            stats_.buildNs+=std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now()-start).count();
            ++stats_.builds;
            if(built){
                if(e.valid)++stats_.collisions;
                e.key=key;e.certificate=cert;e.valid=true;
            }
        }else ++stats_.budgetMisses;
    }
    if(e.valid&&e.key==key){
        if(TryPlanetarySolarCertificateV1(e.certificate,settings_,sun_,offset_,p,tolerance,transmittance)){
            ++stats_.hits;return true;
        }
        ++stats_.rejected;
    }
    ++stats_.fallbacks;
    return SamplePlanetarySolarReferenceV1(settings_,p,sun_,offset_,transmittance);
}
namespace {
std::array<double,3> SolarCross(const std::array<double,3>& a,const std::array<double,3>& b) noexcept {
    return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};
}
std::array<double,3> SolarVolumePosition(const PlanetarySolarVolumeV1& v,double x,double y,double z) noexcept {
    std::array<double,3> p{};
    for(int i=0;i<3;++i)p[i]=v.desc.center[i]+v.right[i]*x+v.up[i]*y+v.sun[i]*z;
    return p;
}
bool SolarVolumeExitValid(const PlanetarySolarVolumeV1& v,const std::array<double,3>& end) noexcept {
    return SolarDot(end,v.sun)>0&&std::hypot(end[0],end[1],end[2])>
        v.settings.planetRadiusMeters+v.settings.topAltitudeMeters+1.e-5;
}
bool SolarVolumeDescValid(const PlanetarySolarVolumeDescV1& d) noexcept {
    for(double v:{d.halfWidthMeters,d.halfHeightMeters,d.backMeters,d.forwardMeters})
        if(!std::isfinite(v)||v<=0||v>1.e6)return false;
    if(!std::isfinite(d.minimumOutwardCosine)||d.minimumOutwardCosine<0||d.minimumOutwardCosine>1||
        (!d.compactColumns&&(d.minimumOutwardCosine!=0||d.skipEmptyWeather||d.certifyEmptyWind))||
        (d.certifyEmptyWind&&d.skipEmptyWeather))return false;
    return d.width>=2&&d.width<=257&&d.height>=2&&d.height<=257&&d.depth>=2&&d.depth<=257&&
        (d.compactColumns||std::uint64_t(d.width)*d.height*d.depth<=2000000);
}
}
namespace {
bool SolarVolumeCoordinates(const PlanetarySolarVolumeV1& v,const std::array<double,3>& p,
    double& fx,double& fy,double& lz) noexcept {
    const auto& d=v.desc;const auto& settings=v.settings;const auto& sun=v.sun;
    const double r=std::hypot(p[0],p[1],p[2]);
    // Only outward queries inside the cloud shell are admitted. A query
    // must not require a second shell segment or planet occlusion.
    if(r<=settings.planetRadiusMeters+settings.baseAltitudeMeters||
       r>=settings.planetRadiusMeters+settings.topAltitudeMeters||SolarDot(p,sun)<=0||
       SolarDot(p,sun)/r<d.minimumOutwardCosine)return false;
    const std::array<double,3> delta{p[0]-d.center[0],p[1]-d.center[1],p[2]-d.center[2]};
    const double lx=SolarDot(delta,v.right),ly=SolarDot(delta,v.up);lz=SolarDot(delta,sun);
    if(!std::isfinite(lx)||!std::isfinite(ly)||!std::isfinite(lz)||
        lx<-d.halfWidthMeters||lx>d.halfWidthMeters||ly<-d.halfHeightMeters||ly>d.halfHeightMeters||
        lz<-d.backMeters||lz>d.forwardMeters)return false;
    // Check the query's own exit too, not just the four surrounding columns.
    if(!SolarVolumeExitValid(v,SolarVolumePosition(v,lx,ly,d.forwardMeters)))return false;
    fx=std::clamp((lx+d.halfWidthMeters)/(2*d.halfWidthMeters)*(d.width-1),0.,double(d.width-1));
    fy=std::clamp((ly+d.halfHeightMeters)/(2*d.halfHeightMeters)*(d.height-1),0.,double(d.height-1));
    return true;
}
bool InitSolarVolume(const PlanetaryCloudSettingsV1& settings,
    const std::array<double,3>& sun,const std::array<double,3>& offset,
    const PlanetarySolarVolumeDescV1& d,PlanetarySolarVolumeV1& v) {
    if(!ValidSolarInput(settings,d.center,sun,offset)||!SolarVolumeDescValid(d))return false;
    v.settings=settings;v.desc=d;v.sun=sun;v.offset=offset;
    const std::array<double,3> axis=std::abs(sun[1])<.9?std::array<double,3>{0,1,0}:std::array<double,3>{1,0,0};
    v.right=SolarCross(axis,sun);
    const double norm=std::hypot(v.right[0],v.right[1],v.right[2]);
    if(norm<=0)return false;
    for(auto& x:v.right)x/=norm;
    v.up=SolarCross(sun,v.right);
    const std::size_t plane=std::size_t(d.width)*d.height;
    v.validColumns.assign(plane,0);
    if(d.compactColumns){v.columnOffsets.resize(plane+1);v.columnRanges.resize(plane);}
    if(d.certifyEmptyWind)v.columnWindRadius.resize(plane);
    return true;
}
std::array<double,3> SolarColumnOrigin(const PlanetarySolarVolumeV1& v,std::size_t col) noexcept {
    const auto& d=v.desc;
    const unsigned x=static_cast<unsigned>(col%d.width),y=static_cast<unsigned>(col/d.width);
    const double lx=-d.halfWidthMeters+2*d.halfWidthMeters*x/(d.width-1);
    const double ly=-d.halfHeightMeters+2*d.halfHeightMeters*y/(d.height-1);
    return SolarVolumePosition(v,lx,ly,0);
}
bool CompactSolarGeometry(const PlanetarySolarVolumeV1& v,std::size_t col,
    std::array<double,3>& origin,double& begin,double& end,unsigned& segments,bool& grazing) noexcept {
    const auto& settings=v.settings;const auto& d=v.desc;
    const auto& sun=v.sun;
    const unsigned x=static_cast<unsigned>(col%d.width),y=static_cast<unsigned>(col/d.width);
    const double dz=(d.backMeters+d.forwardMeters)/(d.depth-1);
    const double inner=settings.planetRadiusMeters+settings.baseAltitudeMeters;
    const double outer=settings.planetRadiusMeters+settings.topAltitudeMeters;

    const double lx=-d.halfWidthMeters+2*d.halfWidthMeters*x/(d.width-1);
    const double ly=-d.halfHeightMeters+2*d.halfHeightMeters*y/(d.height-1);
    origin=SolarVolumePosition(v,lx,ly,0);
    const double b=SolarDot(origin,sun);
    std::array<double,3> closest{};
    for(int i=0;i<3;++i)closest[i]=origin[i]-b*sun[i];
    const double impact=std::hypot(closest[0],closest[1],closest[2]);
    if(impact>=outer)return false;
    const double exitRoot=std::sqrt((outer-impact)*(outer+impact));
    if(exitRoot/outer<d.minimumOutwardCosine){grazing=true;return false;}
    const double enterRoot=impact<inner?std::sqrt((inner-impact)*(inner+impact)):0.;
    begin=std::max(-d.backMeters,enterRoot-b);end=exitRoot-b;
    if(!std::isfinite(begin)||!std::isfinite(end)||end<=begin||end>d.forwardMeters)return false;
    // Never exceed the original node budget. Resolve at least
    // as finely as the dense grid, with exact shell endpoints.
    segments=std::min(d.depth-1,std::max(1u,static_cast<unsigned>(std::ceil((end-begin)/dz))));
    return true;
}
bool AppendCompactSolarColumn(PlanetarySolarVolumeV1& v,std::size_t col){
    const auto& settings=v.settings;const auto& d=v.desc;const auto& offset=v.offset;
    const unsigned x=static_cast<unsigned>(col%d.width),y=static_cast<unsigned>(col/d.width);
    const double lx=-d.halfWidthMeters+2*d.halfWidthMeters*x/(d.width-1);
    const double ly=-d.halfHeightMeters+2*d.halfHeightMeters*y/(d.height-1);
    std::array<double,3> origin{};double begin=0,end=0;unsigned segments=0;bool grazing=false;
    if(!CompactSolarGeometry(v,col,origin,begin,end,segments,grazing)){
        if(grazing)++v.rejectedGrazingColumns;
        return true;
    }
    const double step=(end-begin)/segments;
    const auto first=v.opticalDepth.size();
    // Compact storage is bounded by actual node count rather
    // than the hypothetical dense lattice size.
    if(first+segments+1>2000000)return false;
    std::array<float,257> nodes{};
    std::uint64_t evals=0,skips=0,probes=0;
    double tau=0,emptyUntil=0;
    // Bound the offset perturbation at every midpoint of this column.
    // A single nonempty midpoint invalidates the whole zero certificate.
    double windRadius=d.certifyEmptyWind?1.e9:0.;
    std::array<double,3> emptyAnchor{};
    for(unsigned z=segments;z>0;--z){
        double density=0;
        const auto p=SolarVolumePosition(v,lx,ly,begin+(z-.5)*step);
        bool skip=false,known=false;
        double pattern=0;
        if(windRadius>0){
            if(settings.coverage==0||settings.peakDensity==0||settings.extinctionPerMeter==0)skip=true;
            else if(settings.coverage<1){
                const double r=std::hypot(p[0],p[1],p[2]);
                std::array<double,3> weather{};
                for(int i=0;i<3;++i)weather[i]=(p[i]*(settings.planetRadiusMeters/r)-offset[i])/settings.weatherScaleMeters;
                if(!EvaluatePlanetaryWeatherPatternV1(weather,pattern))return false;
                ++probes;known=true;
                // Both weather octaves have gradient norm <8 per unit.
                // The 1e-8 slack covers ordinary double coordinate error.
                const double margin=1-settings.coverage-pattern-1.e-8;
                windRadius=std::min(windRadius,std::max(0.,margin*settings.weatherScaleMeters/(8*(.7+.3*3))));
                skip=windRadius>0;
            }else windRadius=0;
        }
        if(d.skipEmptyWeather){
            if(settings.coverage==0||settings.peakDensity==0)skip=true;
            else if(settings.coverage<1){
                // Both endpoints lie outside the planet. Radial
                // projection to R is nonexpansive there; the
                // gradient-noise norm bound is 8 per unit.
                const double distance=std::hypot(p[0]-emptyAnchor[0],p[1]-emptyAnchor[1],p[2]-emptyAnchor[2]);
                if(emptyUntil>0&&distance<emptyUntil)skip=true;
                else {
                    const double r=std::hypot(p[0],p[1],p[2]);
                    std::array<double,3> weather{};
                    for(int i=0;i<3;++i)weather[i]=(p[i]*(settings.planetRadiusMeters/r)-offset[i])/settings.weatherScaleMeters;
                    if(!EvaluatePlanetaryWeatherPatternV1(weather,pattern))return false;
                    ++probes;known=true;
                    // Deliberate slack for double coordinate and
                    // interpolation roundoff; no approximate tau.
                    const double margin=1-settings.coverage-pattern-1.e-8;
                    emptyUntil=margin>0?margin*settings.weatherScaleMeters/(8*(.7+.3*3)):0;
                    emptyAnchor=p;
                    skip=emptyUntil>0;
                }
            }
        }
        if(skip)++skips;
        else{
            if(!SamplePlanetaryCloudImpl(settings,p,offset,density,known?&pattern:nullptr))return false;
            ++evals;
        }
        tau+=density*step*settings.extinctionPerMeter;
        nodes[z-1]=static_cast<float>(tau);
    }
    v.opticalDepth.insert(v.opticalDepth.end(),nodes.begin(),nodes.begin()+segments+1);
    v.densityEvaluations+=evals;v.skippedDensityEvaluations+=skips;v.weatherProbes+=probes;
    v.columnRanges[col]={begin,end};v.validColumns[col]=1;
    if(d.certifyEmptyWind)v.columnWindRadius[col]=windRadius;
    return true;
}
// Publish the CSR interval only after the column's complete prefix exists.
bool AdvanceCompactSolarVolume(PlanetarySolarVolumeV1& v,unsigned& next,unsigned budget){
    const auto plane=v.validColumns.size();
    for(unsigned i=0;i<budget&&next<plane;++i){
        v.columnOffsets[next]=static_cast<std::uint32_t>(v.opticalDepth.size());
        if(!AppendCompactSolarColumn(v,next))return false;
        ++next;
        v.columnOffsets[next]=static_cast<std::uint32_t>(v.opticalDepth.size());
        v.columnOffsets[plane]=static_cast<std::uint32_t>(v.opticalDepth.size());
    }
    return true;
}
}
bool PlanetarySolarVolumeBuilderV1::Begin(const PlanetaryCloudSettingsV1& settings,
    const std::array<double,3>& sun,const std::array<double,3>& offset,
    const PlanetarySolarVolumeDescV1& d) noexcept {
    if(!d.compactColumns)return false;
    if(initialized_&&volume_.settings==settings&&volume_.sun==sun&&volume_.offset==offset&&volume_.desc==d)return true;
    try{
        PlanetarySolarVolumeV1 next{};
        if(!InitSolarVolume(settings,sun,offset,d,next))return false;
        volume_=std::move(next);nextColumn_=0;initialized_=true;++generation_;return true;
    }catch(...){return false;}
}
bool PlanetarySolarVolumeBuilderV1::Advance(unsigned budget) noexcept {
    if(!initialized_)return false;
    try{return AdvanceCompactSolarVolume(volume_,nextColumn_,budget);}catch(...){return false;}
}
bool PlanetarySolarVolumeBuilderV1::Query(const std::array<double,3>& p,double& transmittance,bool& cacheHit) const noexcept {
    if(!initialized_)return false;
    double result=0;
    const bool hit=TrySamplePlanetarySolarVolumeV1(volume_,volume_.settings,volume_.sun,volume_.offset,p,result);
    if(!hit&&!SamplePlanetarySolarReferenceV1(volume_.settings,p,volume_.sun,volume_.offset,result))return false;
    transmittance=result;cacheHit=hit;return true;
}
bool PlanetarySolarDemandBuilderV1::Begin(const PlanetaryCloudSettingsV1& settings,
    const std::array<double,3>& sun,const std::array<double,3>& offset,
    const PlanetarySolarVolumeDescV1& d) noexcept {
    if(!d.compactColumns)return false;
    if(initialized_&&volume_.settings==settings&&volume_.sun==sun&&volume_.offset==offset&&volume_.desc==d)return true;
    try{
        PlanetarySolarVolumeV1 next{};
        if(!InitSolarVolume(settings,sun,offset,d,next))return false;
        const auto plane=next.validColumns.size();
        next.columnEnds.resize(plane);
        std::vector<std::uint8_t> attempted(plane,0);
        std::vector<std::uint32_t> votes(plane,0),requests;
        requests.reserve(plane);
        volume_=std::move(next);attempted_=std::move(attempted);votes_=std::move(votes);requests_=std::move(requests);
        completed_=lastDemanded_=lastReused_=0;initialized_=true;++generation_;return true;
    }catch(...){return false;}
}
bool PlanetarySolarDemandBuilderV1::BeginPersistent(const PlanetaryCloudSettingsV1& settings,
    const std::array<double,3>& sun,const std::array<double,3>& offset,
    const PlanetarySolarVolumeDescV1& d) noexcept {
    if(!d.compactColumns||!ValidSolarInput(settings,d.center,sun,offset)||!SolarVolumeDescValid(d))return false;
    if(initialized_&&volume_.settings==settings&&volume_.sun==sun&&volume_.offset==offset&&volume_.desc==d){
        lastReused_=0;return true;
    }
    // A translation is reusable only when sampling parameters and actual
    // floating-point ray origins coincide. Never infer equality from proximity.
    auto oldDesc=volume_.desc;oldDesc.center=d.center;
    if(!initialized_||!(volume_.settings==settings)||volume_.sun!=sun||volume_.offset!=offset||oldDesc!=d)
        return Begin(settings,sun,offset,d);
    const auto& prev=volume_;
    const std::array<double,3> delta{d.center[0]-prev.desc.center[0],d.center[1]-prev.desc.center[1],d.center[2]-prev.desc.center[2]};
    const double sx=SolarDot(delta,prev.right)/(2*d.halfWidthMeters/(d.width-1));
    const double sy=SolarDot(delta,prev.up)/(2*d.halfHeightMeters/(d.height-1));
    if(!std::isfinite(sx)||!std::isfinite(sy)||std::abs(sx)>=d.width||std::abs(sy)>=d.height)
        return Begin(settings,sun,offset,d);
    const int dx=static_cast<int>(std::round(sx)),dy=static_cast<int>(std::round(sy));
    try{
        PlanetarySolarVolumeV1 next{};
        if(!InitSolarVolume(settings,sun,offset,d,next))return false;
        const auto plane=next.validColumns.size();
        next.columnEnds.resize(plane);
        std::vector<std::uint8_t> attempted(plane,0);
        std::vector<std::uint32_t> votes(plane,0),requests;
        requests.reserve(plane);next.opticalDepth.reserve(prev.opticalDepth.size());
        unsigned reused=0;
        for(unsigned y=0;y<d.height;++y)for(unsigned x=0;x<d.width;++x){
            const int ox=int(x)+dx,oy=int(y)+dy;
            if(ox<0||oy<0||ox>=int(d.width)||oy>=int(d.height))continue;
            const auto oldCol=std::size_t(oy)*d.width+ox,col=std::size_t(y)*d.width+x;
            if(!attempted_[oldCol]||!prev.validColumns[oldCol])continue;
            // Compare the partial sums used by SolarVolumePosition before
            // adding sun*z; exact origin equality implies exact samples.
            if(SolarColumnOrigin(next,col)!=SolarColumnOrigin(prev,oldCol))continue;
            const auto first=prev.columnOffsets[oldCol],last=prev.columnEnds[oldCol];
            if(last<=first||last>prev.opticalDepth.size()||next.opticalDepth.size()+last-first>2000000)return false;
            next.columnOffsets[col]=static_cast<std::uint32_t>(next.opticalDepth.size());
            next.opticalDepth.insert(next.opticalDepth.end(),prev.opticalDepth.begin()+first,prev.opticalDepth.begin()+last);
            next.columnEnds[col]=static_cast<std::uint32_t>(next.opticalDepth.size());
            next.columnRanges[col]=prev.columnRanges[oldCol];next.validColumns[col]=attempted[col]=1;++reused;
            if(d.certifyEmptyWind)next.columnWindRadius[col]=prev.columnWindRadius[oldCol];
        }
        volume_=std::move(next);attempted_=std::move(attempted);votes_=std::move(votes);requests_=std::move(requests);
        completed_=lastReused_=reused;lastDemanded_=0;++generation_;return true;
    }catch(...){return false;}
}
bool PlanetarySolarDemandBuilderV1::BeginWindAware(const PlanetaryCloudSettingsV1& settings,
    const std::array<double,3>& sun,const std::array<double,3>& offset,
    const PlanetarySolarVolumeDescV1& d) noexcept {
    if(!ValidSolarInput(settings,d.center,sun,offset)||!SolarVolumeDescValid(d)||!d.compactColumns)return false;
    if(!initialized_||volume_.offset==offset||!d.certifyEmptyWind||!(volume_.settings==settings)||
        volume_.sun!=sun||volume_.desc!=d)return BeginPersistent(settings,sun,offset,d);
    const auto& prev=volume_;
    // Accumulate travel distance rather than accepting chained changes
    // relative to the original radius. Round toward a conservative margin.
    const double travel=std::hypot(offset[0]-prev.offset[0],offset[1]-prev.offset[1],offset[2]-prev.offset[2])+1.e-6;
    try{
        PlanetarySolarVolumeV1 next{};
        if(!InitSolarVolume(settings,sun,offset,d,next))return false;
        const auto plane=next.validColumns.size();
        next.columnEnds.resize(plane);
        std::vector<std::uint8_t> attempted(plane,0);
        std::vector<std::uint32_t> votes(plane,0),requests;
        requests.reserve(plane);
        unsigned reused=0;
        for(std::size_t col=0;col<plane;++col){
            if(!attempted_[col]||!prev.validColumns[col]||!(prev.columnWindRadius[col]>travel))continue;
            const auto first=prev.columnOffsets[col],last=prev.columnEnds[col];
            if(last<=first||last>prev.opticalDepth.size()||next.opticalDepth.size()+last-first>2000000)return false;
            // The certificate applies only to identically zero quadrature.
            // Check payload too; no nonzero optical depth may cross wind keys.
            if(!std::all_of(prev.opticalDepth.begin()+first,prev.opticalDepth.begin()+last,[](float x){return x==0;}))continue;
            next.columnOffsets[col]=static_cast<std::uint32_t>(next.opticalDepth.size());
            next.opticalDepth.resize(next.opticalDepth.size()+last-first,0);
            next.columnEnds[col]=static_cast<std::uint32_t>(next.opticalDepth.size());
            next.columnRanges[col]=prev.columnRanges[col];next.validColumns[col]=attempted[col]=1;
            next.columnWindRadius[col]=prev.columnWindRadius[col]-travel;++reused;
        }
        volume_=std::move(next);attempted_=std::move(attempted);votes_=std::move(votes);requests_=std::move(requests);
        completed_=lastReused_=reused;lastDemanded_=0;++generation_;return true;
    }catch(...){return false;}
}
bool PlanetarySolarDemandBuilderV1::Advance(std::span<const std::array<double,3>> positions,unsigned budget) noexcept {
    if(!initialized_)return false;
    try{
        // Reset only last batch's touched counters; no per-query allocations.
        for(auto col:requests_)votes_[col]=0;
        requests_.clear();lastDemanded_=0;
        const auto& d=volume_.desc;
        for(const auto& p:positions){
            if(!ValidSolarInput(volume_.settings,p,volume_.sun,volume_.offset))continue;
            double fx=0,fy=0,lz=0;
            if(!SolarVolumeCoordinates(volume_,p,fx,fy,lz))continue;
            const unsigned x=std::min(static_cast<unsigned>(fx),d.width-2),y=std::min(static_cast<unsigned>(fy),d.height-2);
            // The receiver checks all four neighbors even at exact grid nodes.
            for(unsigned dy=0;dy<2;++dy)for(unsigned dx=0;dx<2;++dx){
                const unsigned col=(y+dy)*d.width+x+dx;
                if(attempted_[col])continue;
                if(!votes_[col])requests_.push_back(col);
                if(votes_[col]!=UINT32_MAX)++votes_[col];
            }
        }
        lastDemanded_=static_cast<unsigned>(requests_.size());
        if(!budget||requests_.empty())return true;
        const auto count=std::min(budget,lastDemanded_);
        std::partial_sort(requests_.begin(),requests_.begin()+count,requests_.end(),[&](auto a,auto b){
            return votes_[a]!=votes_[b]?votes_[a]>votes_[b]:a<b;
        });
        for(unsigned i=0;i<count;++i){
            const auto col=requests_[i];
            volume_.columnOffsets[col]=static_cast<std::uint32_t>(volume_.opticalDepth.size());
            if(!AppendCompactSolarColumn(volume_,col))return false;
            volume_.columnEnds[col]=static_cast<std::uint32_t>(volume_.opticalDepth.size());
            attempted_[col]=1;++completed_;
        }
        return true;
    }catch(...){return false;}
}
bool PlanetarySolarDemandBuilderV1::Query(const std::array<double,3>& p,double& transmittance,bool& cacheHit) const noexcept {
    if(!initialized_)return false;
    double result=0;
    const bool hit=TrySamplePlanetarySolarVolumeV1(volume_,volume_.settings,volume_.sun,volume_.offset,p,result);
    if(!hit&&!SamplePlanetarySolarReferenceV1(volume_.settings,p,volume_.sun,volume_.offset,result))return false;
    transmittance=result;cacheHit=hit;return true;
}
bool BuildPlanetarySolarGpuLayoutV1(const PlanetaryCloudSettingsV1& settings,
    const std::array<double,3>& sun,const std::array<double,3>& offset,
    const PlanetarySolarVolumeDescV1& d,PlanetarySolarGpuLayoutV1& output) noexcept {
    if(!d.compactColumns||d.skipEmptyWeather||d.certifyEmptyWind)return false;
    try{
        PlanetarySolarVolumeV1 v{};
        if(!InitSolarVolume(settings,sun,offset,d,v))return false;
        // Restrict float packing to representable positive geometry.
        if(float(settings.topAltitudeMeters)<=float(settings.baseAltitudeMeters))return false;
        const auto bits=[](double x){return std::bit_cast<std::uint32_t>(float(x));};
        PlanetarySolarGpuLayoutV1 next{};
        const auto plane=v.validColumns.size();
        next.columns.reserve(plane*8);
        // Header: width, height, output count, reserved; four words/column:
        // offset, segment count, local begin, inverse length.
        next.receiverTable.resize(4+plane*4,0);
        next.receiverTable[0]=d.width;next.receiverTable[1]=d.height;
        for(std::size_t col=0;col<plane;++col){
            std::array<double,3> origin{};double begin=0,end=0;unsigned segments=0;bool grazing=false;
            if(!CompactSolarGeometry(v,col,origin,begin,end,segments,grazing))continue;
            if(next.nodeCount+segments+1>2000000)return false;
            const double step=(end-begin)/segments;
            const float fstep=float(step),fbegin=float(begin),fend=float(end);
            if(!(fstep>0)||!(fend>fbegin)||!std::isfinite(float(1/(end-begin))))return false;
            for(double x:origin)next.columns.push_back(bits(x));
            next.columns.push_back(bits(std::hypot(origin[0],origin[1],origin[2])-settings.planetRadiusMeters));
            next.columns.push_back(bits(begin));next.columns.push_back(bits(step));
            next.columns.push_back(segments);next.columns.push_back(next.nodeCount);
            const auto i=4+col*4;
            next.receiverTable[i]=next.nodeCount;next.receiverTable[i+1]=segments;
            next.receiverTable[i+2]=bits(begin);next.receiverTable[i+3]=bits(1/(end-begin));
            next.nodeCount+=segments+1;next.midpointCount+=segments;
        }
        next.receiverTable[2]=next.nodeCount;
        next.meta={static_cast<std::uint32_t>(next.columns.size()/8),bits(settings.planetRadiusMeters),
            bits(settings.baseAltitudeMeters),bits(settings.topAltitudeMeters),bits(settings.coverage),
            bits(settings.peakDensity),bits(settings.weatherScaleMeters),bits(settings.extinctionPerMeter),
            bits(offset[0]),bits(offset[1]),bits(offset[2]),bits(sun[0]),bits(sun[1]),bits(sun[2]),next.nodeCount};
        output=std::move(next);return true;
    }catch(...){return false;}
}
bool BuildPlanetarySolarVolumeV1(const PlanetaryCloudSettingsV1& settings,
    const std::array<double,3>& sun,const std::array<double,3>& offset,
    const PlanetarySolarVolumeDescV1& d,PlanetarySolarVolumeV1& output) noexcept {
    try{
        PlanetarySolarVolumeV1 v{};
        if(!InitSolarVolume(settings,sun,offset,d,v))return false;
        const std::size_t plane=v.validColumns.size();
        const double dz=(d.backMeters+d.forwardMeters)/(d.depth-1);
        if(d.compactColumns){
            unsigned next=0;
            if(!AdvanceCompactSolarVolume(v,next,static_cast<unsigned>(plane)))return false;
            output=std::move(v);return true;
        }
        v.opticalDepth.assign(plane*d.depth,0);
        for(unsigned y=0;y<d.height;++y)for(unsigned x=0;x<d.width;++x){
            const auto column=std::size_t(y)*d.width+x;
            const double lx=-d.halfWidthMeters+2*d.halfWidthMeters*x/(d.width-1);
            const double ly=-d.halfHeightMeters+2*d.halfHeightMeters*y/(d.height-1);
            if(!SolarVolumeExitValid(v,SolarVolumePosition(v,lx,ly,d.forwardMeters)))continue;
            double tau=0;
            for(unsigned z=d.depth-1;z>0;--z){
                const double lz=-d.backMeters+(z-.5)*dz;
                const auto p=SolarVolumePosition(v,lx,ly,lz);
                double density=0;
                // Outside the physical shell density is identically zero.
                const double r=std::hypot(p[0],p[1],p[2]);
                if(r>settings.planetRadiusMeters+settings.baseAltitudeMeters&&
                   r<settings.planetRadiusMeters+settings.topAltitudeMeters){
                    if(!SamplePlanetaryCloudV1(settings,p,offset,density))return false;
                    ++v.densityEvaluations;
                }
                tau+=density*dz*settings.extinctionPerMeter;
                v.opticalDepth[(z-1)*plane+column]=static_cast<float>(tau);
            }
            v.validColumns[column]=1;
        }
        output=std::move(v);return true;
    }catch(...){return false;}
}
bool TrySamplePlanetarySolarVolumeV1(const PlanetarySolarVolumeV1& v,
    const PlanetaryCloudSettingsV1& settings,const std::array<double,3>& sun,
    const std::array<double,3>& offset,const std::array<double,3>& p,double& transmittance) noexcept {
    if(!(v.settings==settings)||v.sun!=sun||v.offset!=offset||!ValidSolarInput(settings,p,sun,offset)||
        !SolarVolumeDescValid(v.desc))return false;
    const auto& d=v.desc;
    const std::size_t plane=std::size_t(d.width)*d.height;
    if(v.validColumns.size()!=plane)return false;
    if(d.compactColumns){
        if(v.columnOffsets.size()!=plane+1||v.columnRanges.size()!=plane||
            (!v.columnEnds.empty()&&v.columnEnds.size()!=plane)||
            (v.columnEnds.empty()&&(v.columnOffsets.front()!=0||v.columnOffsets.back()!=v.opticalDepth.size()))||
            v.opticalDepth.size()>plane*d.depth||v.opticalDepth.size()>2000000)return false;
    }else if(v.opticalDepth.size()!=plane*d.depth)return false;
    double fx=0,fy=0,lz=0;
    if(!SolarVolumeCoordinates(v,p,fx,fy,lz))return false;
    const double fz=std::clamp((lz+d.backMeters)/(d.backMeters+d.forwardMeters)*(d.depth-1),0.,double(d.depth-1));
    const unsigned x=std::min(static_cast<unsigned>(fx),d.width-2);
    const unsigned y=std::min(static_cast<unsigned>(fy),d.height-2);
    const unsigned z=std::min(static_cast<unsigned>(fz),d.depth-2);
    const double ux=fx-x,uy=fy-y,uz=fz-z;
    double tau=0;
    for(unsigned dy=0;dy<2;++dy)for(unsigned dx=0;dx<2;++dx){
        const std::size_t column=std::size_t(y+dy)*d.width+x+dx;
        if(!v.validColumns[column])return false;
        double a=0,b=0,t=uz;
        if(d.compactColumns){
            const auto first=v.columnOffsets[column],last=v.columnEnds.empty()?v.columnOffsets[column+1]:v.columnEnds[column];
            const auto range=v.columnRanges[column];
            if(last<=first||last-first<2||last-first>d.depth||last>v.opticalDepth.size()||
                !std::isfinite(range[0])||!std::isfinite(range[1])||range[1]<=range[0]||
                range[0]<-d.backMeters||range[1]>d.forwardMeters)return false;
            // Interpolate in the same world sun-depth coordinate, rather
            // than mixing different per-column normalized distances.
            const unsigned count=last-first;
            const double q=std::clamp((lz-range[0])/(range[1]-range[0]),0.,1.)*(count-1);
            const unsigned i=std::min(static_cast<unsigned>(q),count-2);
            t=q-i;a=v.opticalDepth[first+i];b=v.opticalDepth[first+i+1];
        }else{a=v.opticalDepth[z*plane+column];b=v.opticalDepth[(z+1)*plane+column];}
        if(!std::isfinite(a)||!std::isfinite(b)||a<0||b<0)return false;
        tau+=((1-t)*a+t*b)*(dx?ux:1-ux)*(dy?uy:1-uy);
    }
    transmittance=std::exp(-std::min(tau,100.));return true;
}
static double ApplyGradientCloudDetail(const std::array<double,3>& q,double base,double detail) noexcept {
    if(detail<=0||base<=0)return base;
    const double broad=CloudGradientNoise(q,3.5);
    const double fine=CloudGradientNoise(q,9.0);
    // Sharpen the core and erode the boundary with coherent multiscale
    // noise. No positive density can be introduced outside the envelope.
    const double core=std::sqrt(base);
    const double erosion=.22*detail*(.7*(1-broad)+.3*(1-fine));
    const double shaped=std::clamp((core-erosion)/(1-erosion),0.,1.);
    const double result=std::clamp(shaped*(.65+.35*broad+.15*fine)*1.5,0.,1.);
    return base+(result-base)*detail;
}
double EvaluateDetailedCloudEnvelopeV1(const std::array<double,3>& q,double blend,double detail) noexcept {
    for(double v:q)if(!std::isfinite(v)||std::abs(v)>=1)return 0;
    return ApplyGradientCloudDetail(q,EvaluateLobedCloudEnvelopeV1(q,blend),detail);
}
// Worley F1: one deterministically jittered feature per cell. Jitter
// restricted to [3/8,5/8] means a 3x3x3 search suffices for nearest F1.
static double CloudCellularF1(const std::array<double,3>& q) noexcept {
    int cell[3];double f[3];
    for(int i=0;i<3;++i){
        const double v=q[i]*4.5+17.;
        cell[i]=static_cast<int>(std::floor(v));f[i]=v-cell[i];
    }
    double best=2.;
    for(int z=-1;z<=1;++z)for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
        std::uint32_t h=std::uint32_t(cell[0]+x)*73856093u ^
            std::uint32_t(cell[1]+y)*19349663u ^ std::uint32_t(cell[2]+z)*83492791u;
        h^=h>>16;h*=0x7feb352du;h^=h>>15;
        const double dx=x+.375+.25*(h&255u)/255.-f[0];
        const double dy=y+.375+.25*((h>>8)&255u)/255.-f[1];
        const double dz=z+.375+.25*((h>>16)&255u)/255.-f[2];
        best=(std::min)(best,dx*dx+dy*dy+dz*dz);
    }
    return std::sqrt(best);
}
static double ApplyCellularCloudDetail(const std::array<double,3>& q,double base,double cellular) noexcept {
    if(base<=0||cellular<=0)return base;
    const double puff=std::clamp(1.-CloudCellularF1(q),0.,1.);
    const double threshold=.16+.20*(1-puff);
    const double shaped=std::clamp((std::sqrt(base)-threshold)/(1-threshold),0.,1.);
    const double dense=std::clamp(shaped*(.65+1.1*puff),0.,1.);
    return base+(dense-base)*cellular;
}
double EvaluateCellularCloudEnvelopeV1(const std::array<double,3>& q,double blend,double detail,double cellular) noexcept {
    return ApplyCellularCloudDetail(q,EvaluateDetailedCloudEnvelopeV1(q,blend,detail),cellular);
}
double EvaluateCumulusCloudEnvelopeV1(const std::array<double,3>& q,double blend,double detail,double cellular) noexcept {
    for(double v:q)if(!std::isfinite(v)||std::abs(v)>=1)return 0;
    if(blend<=0)return EvaluateCellularCloudEnvelopeV1(q,0,detail,cellular);
    const auto lobe=[&](double x,double y,double z,double rx,double ry,double rz){
        const double a=(q[0]-x)/rx,b=(q[1]-y)/ry,c=(q[2]-z)/rz;
        const double e=(std::max)(0.,1-a*a-b*b-c*c);
        return e*e;
    };
    // Wide condensation deck and separate rising turrets. All lobes
    // fit inside normalized bounds; base fade is applied after erosion.
    double empty=1-lobe(0,-.33,0,.87,.48,.78);
    empty*=1-lobe(-.49,-.14,.06,.46,.49,.56);
    empty*=1-lobe(.48,-.18,-.04,.49,.50,.58);
    empty*=1-lobe(-.25,.29,.08,.56,.65,.53);
    empty*=1-lobe(.35,.12,-.15,.48,.58,.53);
    empty*=1-lobe(-.10,.57,-.08,.38,.40,.40);
    empty*=1-lobe(.11,-.02,.44,.49,.51,.51);
    const double base=EvaluateLobedCloudEnvelopeV1(q,0);
    const double raw=base+(1-empty-base)*blend;
    const double shaped=ApplyCellularCloudDetail(q,ApplyGradientCloudDetail(q,raw,detail),cellular);
    const double u=std::clamp((q[1]+.67)/.14,0.,1.);
    return shaped*(1-blend+blend*u*u*(3-2*u));
}
bool BuildCumulusDensityAtlasV1(float blend,float detail,float cellular,
                                std::vector<std::uint8_t>& rgba,unsigned workers) {
    for(float v:{blend,detail,cellular})if(!std::isfinite(v)||v<0||v>1)return false;
    if(workers>kCloudCacheMaxWorkersV1)return false;
    try {
        std::vector<std::uint8_t> result(kCloudCacheWidthV1*kCloudCacheHeightV1*4u,0);
        constexpr unsigned n=kCloudCacheSideV1;
        // Whole atlas tile rows are disjoint and contiguous in memory.
        // Every node is independent; scheduling cannot alter arithmetic.
        constexpr unsigned tileRows=n/kCloudCacheTilesXV1;
        const auto bakeRow=[&](unsigned row) noexcept {
            for(unsigned y=0;y<n;++y)for(unsigned tile=0;tile<kCloudCacheTilesXV1;++tile)
                for(unsigned x=0;x<n;++x){
                    const unsigned z=row*kCloudCacheTilesXV1+tile;
                    const std::array<double,3> q{2.*x/(n-1)-1.,2.*y/(n-1)-1.,2.*z/(n-1)-1.};
                    const double rho=EvaluateCumulusCloudEnvelopeV1(q,blend,detail,cellular);
                    const auto i=((row*n+y)*kCloudCacheWidthV1+tile*n+x)*4u;
                    const auto encoded=static_cast<unsigned>(std::lround(65535*std::clamp(rho,0.,1.)));
                    result[i]=static_cast<std::uint8_t>(encoded>>8);
                    result[i+1]=static_cast<std::uint8_t>(encoded&255u);
                    result[i+3]=255;
                }
        };
#if !defined(__EMSCRIPTEN__)
        if(workers==0){
            const unsigned hw=std::thread::hardware_concurrency();
            workers=std::clamp(hw>2?hw-2:1u,1u,kCloudCacheMaxWorkersV1);
        }
        if(workers>1){
            std::atomic<unsigned> next{0};
            const auto run=[&]() noexcept {
                for(;;){
                    const unsigned row=next.fetch_add(1,std::memory_order_relaxed);
                    if(row>=tileRows)return;
                    bakeRow(row);
                }
            };
            // Caller is one worker; jthread joins on scope exit, including
            // thread-creation failure. No publication until all rows finish.
            std::vector<std::jthread> pool;
            pool.reserve(workers-1);
            for(unsigned i=1;i<workers;++i)pool.emplace_back(run);
            run();
        } else
#endif
        {
            for(unsigned row=0;row<tileRows;++row)bakeRow(row);
        }
        // Conservative occupancy for the *quantized* interpolated field.
        // Include one node of halo on both ends to cover boundary roundoff.
        constexpr unsigned block=kCloudCacheBlockSideV1;
        const auto index=[](unsigned x,unsigned y,unsigned z) noexcept {
            return ((z/kCloudCacheTilesXV1*n+y)*kCloudCacheWidthV1+(z%kCloudCacheTilesXV1*n+x))*4u;
        };
        for(unsigned bz=0;bz<n;bz+=block)for(unsigned by=0;by<n;by+=block)
            for(unsigned bx=0;bx<n;bx+=block){
                bool occupied=false;
                for(unsigned z=bz?bz-1:0;!occupied&&z<=std::min(n-1,bz+block+1);++z)
                    for(unsigned y=by?by-1:0;!occupied&&y<=std::min(n-1,by+block+1);++y)
                        for(unsigned x=bx?bx-1:0;x<=std::min(n-1,bx+block+1);++x){
                            const auto i=index(x,y,z);
                            if(result[i]||result[i+1]){occupied=true;break;}
                        }
                result[index(bx,by,bz)+2]=occupied?255:0;
            }
        rgba=std::move(result);return true;
    } catch(const std::exception&) {return false;}
}
bool ResolveCloudOriginV1(const WeatherPlacementV1& placement,float timeSeconds,
                          Float3& outOrigin) noexcept {
    if(!ValidPlacement(placement)||!std::isfinite(timeSeconds))return false;
    const double time=double(timeSeconds)+placement.timeOffsetSeconds;
    Float3 origin{};
    for(int i=0;i<3;++i) {
        const double x=double(placement.originMeters[i])+time*placement.windMetersPerSecond[i];
        if(!std::isfinite(x)||std::abs(x)>std::numeric_limits<float>::max())return false;
        origin[i]=static_cast<float>(x);
    }
    outOrigin=origin;return true;
}
bool SampleCloudLayerV1(const CloudLayerV1& layer,const WeatherProviderRegistryV1& providers,
                        const CloudQueryV1& query,float& outDensity) noexcept {
    const auto* model=providers.FindDensity(layer.densityId);
    if(!model||model->Version()!=layer.densityVersion||
       !model->Validate(layer.densityParameters)||!ValidCloudQuery(query))return false;
    if(layer.densityId==kCloudPlanetaryV1){
        if(!ValidPlacement(layer.placement)||layer.placement.bounded)return false;
        if(!layer.enabled){outDensity=0;return true;}
        std::array<double,3> p{},offset{};
        for(int i=0;i<3;++i){
            p[i]=double(query.worldPositionMeters[i])-layer.placement.originMeters[i];
            offset[i]=double(layer.placement.windMetersPerSecond[i])*
                (double(query.timeSeconds)+layer.placement.timeOffsetSeconds);
        }
        const auto& a=layer.densityParameters;
        double density=0;
        if(!SamplePlanetaryCloudV1({a[0],a[1],a[2],a[3],a[4],a[5],a[6]},p,offset,density))return false;
        outDensity=static_cast<float>(density);return true;
    }
    Float3 origin{};
    if(!ResolveCloudOriginV1(layer.placement,query.timeSeconds,origin))return false;
    CloudQueryV1 local=query;
    for(int i=0;i<3;++i) {
        const double x=double(query.worldPositionMeters[i])-origin[i];
        if(!std::isfinite(x)||std::abs(x)>std::numeric_limits<float>::max())return false;
        local.worldPositionMeters[i]=static_cast<float>(x);
    }
    if(!layer.enabled){outDensity=0;return true;}
    if(layer.placement.bounded)
        for(int i=0;i<3;++i)
            if(local.worldPositionMeters[i]<layer.placement.localMinMeters[i]||
               local.worldPositionMeters[i]>layer.placement.localMaxMeters[i]){
                outDensity=0;return true;
            }
    float result=-1;
    if(!model->Sample(local,layer.densityParameters,result)||
       !std::isfinite(result)||result<0||result>1)return false;
    outDensity=result;return true;
}
bool ValidateWeatherV1(const WeatherEnvironmentV1& e,const WeatherProviderRegistryV1& registry){
    if(e.schemaVersion!=kWeatherSchemaV1 ||
       e.fogLayers.size()>kWeatherMaxLayersV1 ||
       e.cloudLayers.size()>kWeatherMaxLayersV1 ||
       e.fogLayers.size()+e.cloudLayers.size()>kWeatherMaxLayersV1)return false;
    std::unordered_set<std::string> ids;
    for(const auto& f:e.fogLayers) {
        if(!Token(f.id)||!ids.insert(f.id).second||!Token(f.modelId)||
           !ValidPlacement(f.placement)||!ValidBlend(f.blend)||
           !ValidParams(f.parameters))return false;
        auto* p=registry.FindFog(f.modelId);
        if(!p||p->Version()!=f.modelVersion||!p->Validate(f.parameters))return false;
    }
    for(const auto& c:e.cloudLayers) {
        if(!Token(c.id)||!ids.insert(c.id).second||
           !Token(c.densityId)||!Token(c.lightingId)||
           !ValidPlacement(c.placement)||!ValidBlend(c.blend)||
           !ValidParams(c.densityParameters)||!ValidParams(c.lightingParameters))return false;
        if(c.densityId==kCloudPlanetaryV1&&c.placement.bounded)return false;
        auto* d=registry.FindDensity(c.densityId);
        auto* l=registry.FindLighting(c.lightingId);
        if(!d||!l||d->Version()!=c.densityVersion||
           l->Version()!=c.lightingVersion||
           !d->Validate(c.densityParameters)||
           !l->Validate(c.lightingParameters))return false;
    }
    return true;
}
bool SerializeWeatherV1(const WeatherEnvironmentV1& e,
                        const WeatherProviderRegistryV1& r,std::string& out) {
    if(!ValidateWeatherV1(e,r))return false;
    std::ostringstream os;os.imbue(std::locale::classic());
    os<<"BLACK_WEATHER "<<e.schemaVersion<<'\n'<<"FOG "<<e.fogLayers.size()<<'\n';
    for(const auto& f:e.fogLayers) {
        os<<"F "<<f.id<<' '<<f.modelId<<' '<<f.modelVersion<<' '
          <<unsigned(f.enabled)<<' '<<f.priority<<' '<<unsigned(f.blend);
        PutPlacement(os,f.placement);PutParams(os,f.parameters);os<<'\n';
    }
    os<<"CLOUD "<<e.cloudLayers.size()<<'\n';
    for(const auto& c:e.cloudLayers) {
        os<<"C "<<c.id<<' '<<c.densityId<<' '<<c.densityVersion
          <<' '<<c.lightingId<<' '<<c.lightingVersion<<' '
          <<unsigned(c.enabled)<<' '<<c.priority<<' '<<unsigned(c.blend);
        PutPlacement(os,c.placement);
        PutParams(os,c.densityParameters);PutParams(os,c.lightingParameters);
        os<<'\n';
    }
    os<<"END\n";
    out=os.str();return true;
}
bool DeserializeWeatherV1(std::string_view text,const WeatherProviderRegistryV1& r,
                          WeatherEnvironmentV1& out) {
    if(text.size()>32768)return false;
    std::istringstream is{std::string(text)};is.imbue(std::locale::classic());
    std::string tag;
    WeatherEnvironmentV1 tmp;
    std::size_t count=0;
    if(!(is>>tag>>tmp.schemaVersion)||tag!="BLACK_WEATHER"||
       tmp.schemaVersion!=kWeatherSchemaV1)return false;
    if(!(is>>tag>>count)||tag!="FOG"||count>kWeatherMaxLayersV1)return false;
    for(std::size_t i=0;i<count;++i) {
        FogLayerV1 f;
        if(!(is>>tag>>f.id>>f.modelId>>f.modelVersion)||tag!="F"||
           !GetFlags(is,f.enabled,f.priority,f.blend)||
           !GetPlacement(is,f.placement)||!GetParams(is,f.parameters))return false;
        tmp.fogLayers.push_back(std::move(f));
    }
    if(!(is>>tag>>count)||tag!="CLOUD"||
       count>kWeatherMaxLayersV1-tmp.fogLayers.size())return false;
    for(std::size_t i=0;i<count;++i) {
        CloudLayerV1 c;
        if(!(is>>tag>>c.id>>c.densityId>>c.densityVersion>>
             c.lightingId>>c.lightingVersion)||tag!="C"||
           !GetFlags(is,c.enabled,c.priority,c.blend)||
           !GetPlacement(is,c.placement)||
           !GetParams(is,c.densityParameters)||
           !GetParams(is,c.lightingParameters))return false;
        tmp.cloudLayers.push_back(std::move(c));
    }
    if(!(is>>tag)||tag!="END")return false;
    if(is>>tag)return false;
    if(!ValidateWeatherV1(tmp,r))return false;
    out=std::move(tmp);
    return true;
}
} // namespace black::horizon
