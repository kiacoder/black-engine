#pragma once
// H3.6B foundation: backend-neutral, versioned Scene weather configuration.
// This module owns no GPU objects and does not schedule rendering passes.
#include "black_horizon.h"
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace black::horizon {

inline constexpr std::uint32_t kWeatherSchemaV1 = 1;
inline constexpr std::size_t kWeatherMaxLayersV1 = 32;
inline constexpr std::size_t kWeatherMaxParametersV1 = 16;

// Composition is a declaration for a future HDR weather compositor.
// Neither option implies that a compositor is implemented in this milestone.
enum class WeatherBlendV1 : std::uint8_t { Physical = 0, Replace = 1 };

struct WeatherPlacementV1 {
    Float3 originMeters{};
    bool bounded = false;
    Float3 localMinMeters{};
    Float3 localMaxMeters{};
    Float3 windMetersPerSecond{};
    float timeOffsetSeconds = 0.0f;
    friend bool operator==(const WeatherPlacementV1&, const WeatherPlacementV1&) = default;
};

struct FogLayerV1 {
    std::string id;
    std::string modelId = "fog.none";
    std::uint32_t modelVersion = 1;
    bool enabled = false;
    std::uint32_t priority = 0;
    WeatherBlendV1 blend = WeatherBlendV1::Physical;
    WeatherPlacementV1 placement{};
    std::vector<float> parameters;
    friend bool operator==(const FogLayerV1&, const FogLayerV1&) = default;
};

struct CloudLayerV1 {
    std::string id;
    std::string densityId = "cloud.density.none";
    std::uint32_t densityVersion = 1;
    std::vector<float> densityParameters;
    std::string lightingId = "cloud.lighting.none";
    std::uint32_t lightingVersion = 1;
    std::vector<float> lightingParameters;
    bool enabled = false;
    std::uint32_t priority = 0;
    WeatherBlendV1 blend = WeatherBlendV1::Physical;
    WeatherPlacementV1 placement{};
    friend bool operator==(const CloudLayerV1&, const CloudLayerV1&) = default;
};

struct WeatherEnvironmentV1 {
    std::uint32_t schemaVersion = kWeatherSchemaV1;
    std::vector<FogLayerV1> fogLayers;
    std::vector<CloudLayerV1> cloudLayers;
    friend bool operator==(const WeatherEnvironmentV1&,
                           const WeatherEnvironmentV1&) = default;
};

struct FogRayV1 {
    float cameraAltitudeMeters = 0.0f;
    float directionY = 0.0f;
    float distanceMeters = 0.0f;
    // Optional start of a camera-distance segment [startDistance, distance].
    // Appended to preserve prior three-value aggregate construction.
    float startDistanceMeters = 0.0f;
};
struct CloudQueryV1 {
    Float3 worldPositionMeters{};
    float timeSeconds = 0.0f;
};
struct CloudLightingQueryV1 {
    Float3 sunDirectionToLight{0.0f, 1.0f, 0.0f};
    Float3 sunRadiance{};
    Float3 skyRadiance{};
    float density = 0.0f;
    // H3.6B-013: camera-to-sample unit ray and direct-sun optical transmission.
    Float3 viewRayDirection{0,0,-1};
    float sunTransmittance=1.0f;
};

// Providers are read-only CPU contracts. The future renderer chooses GPU
// implementations by capabilities; it must not call virtual CPU methods per pixel.
class FogModelV1 {
public:
    virtual ~FogModelV1() = default;
    virtual std::string_view Id() const noexcept = 0;
    virtual std::uint32_t Version() const noexcept = 0;
    virtual bool Validate(std::span<const float> parameters) const noexcept = 0;
    virtual bool Transmittance(const FogRayV1& ray,
                               std::span<const float> parameters,
                               float& out) const noexcept = 0;
};
class CloudDensityProviderV1 {
public:
    virtual ~CloudDensityProviderV1() = default;
    virtual std::string_view Id() const noexcept = 0;
    virtual std::uint32_t Version() const noexcept = 0;
    virtual bool Validate(std::span<const float> parameters) const noexcept = 0;
    virtual bool Sample(const CloudQueryV1& query,
                        std::span<const float> parameters,
                        float& outDensity) const noexcept = 0;
};
class CloudLightingProviderV1 {
public:
    virtual ~CloudLightingProviderV1() = default;
    virtual std::string_view Id() const noexcept = 0;
    virtual std::uint32_t Version() const noexcept = 0;
    virtual bool Validate(std::span<const float> parameters) const noexcept = 0;
    virtual bool Evaluate(const CloudLightingQueryV1& query,
                          std::span<const float> parameters,
                          Float3& outRadiance) const noexcept = 0;
};

// Explicit instance registry: no global mutable provider state, no unknown
// provider silently replaced with a no-op.
class WeatherProviderRegistryV1 {
public:
    bool Register(std::shared_ptr<const FogModelV1> provider);
    bool Register(std::shared_ptr<const CloudDensityProviderV1> provider);
    bool Register(std::shared_ptr<const CloudLightingProviderV1> provider);
    const FogModelV1* FindFog(std::string_view id) const noexcept;
    const CloudDensityProviderV1* FindDensity(std::string_view id) const noexcept;
    const CloudLightingProviderV1* FindLighting(std::string_view id) const noexcept;
private:
    std::unordered_map<std::string, std::shared_ptr<const FogModelV1>> fog_;
    std::unordered_map<std::string, std::shared_ptr<const CloudDensityProviderV1>> density_;
    std::unordered_map<std::string, std::shared_ptr<const CloudLightingProviderV1>> lighting_;
};

// H3.6B-012: finite-support cloud density, local radii XYZ (meters),
// peak normalized density, extinction coefficient (1/meters).
// The origin is the field center; the layer adapter handles translation.
inline constexpr std::string_view kCloudEllipsoidV1="cloud.density.ellipsoid";
// Same first five parameters, plus lobe blend [0,1]. Finite in the
// radii AABB. Zero blend exactly reproduces the ellipsoid field.
inline constexpr std::string_view kCloudLobedV1="cloud.density.lobed";
// Radii, peak, extinction, lobe blend, detail strength [0,1].
inline constexpr std::string_view kCloudDetailedV1="cloud.density.gradient";
// Gradient parameters plus cellular strength [0,1].
inline constexpr std::string_view kCloudCellularV1="cloud.density.cellular";
// Same eight parameters as cellular; flat-base rising cumulus envelope.
inline constexpr std::string_view kCloudCumulusV1="cloud.density.cumulus";
// VQ015 CPU-only planetary shell. All positions are planet-centered meters.
// Parameters: radius, base altitude, top altitude, coverage [0,1],
// horizontal weather scale (m), peak density [0,1], extinction (1/m).
inline constexpr std::string_view kCloudPlanetaryV1="cloud.density.planetary";
struct PlanetaryCloudSettingsV1 {
    double planetRadiusMeters=6360000;
    double baseAltitudeMeters=1500;
    double topAltitudeMeters=4500;
    double coverage=.65;
    double weatherScaleMeters=12000;
    double peakDensity=.85;
    double extinctionPerMeter=.002;
    friend bool operator==(const PlanetaryCloudSettingsV1&,const PlanetaryCloudSettingsV1&)=default;
};
struct PlanetaryCloudIntervalV1 { double beginMeters=0,endMeters=0; };
struct PlanetaryCloudIntervalsV1 {
    std::array<PlanetaryCloudIntervalV1,2> segments{};
    unsigned count=0;
};
// Black-Cloud BC001: conservative weather-pattern bounds for one coarse
// noise lattice cell (coordinate = weatherPos + 17). Children are the
// aligned 3x3x3 octave cells, X-fastest. Values round UP to UNORM16.
// This bounds the CPU mathematical pattern, not a GPU coordinate transform.
struct PlanetaryWeatherCellBoundsV1 {
    std::array<std::uint16_t,27> childUpper{};
    std::uint16_t parentUpper=65535;
};
bool BuildPlanetaryWeatherCellBoundsV1(const std::array<int,3>& cell,
    PlanetaryWeatherCellBoundsV1& output) noexcept;
// BC002: each original fine cell is subdivided into 2x2x2 octants.
// X-fastest 6^3 spatial layout; conservative upper UNORM16 controls.
struct PlanetaryWeatherRefinedBoundsV1 {
    std::array<std::uint16_t,216> leafUpper{};
    std::array<std::uint16_t,27> childUpper{};
    std::uint16_t parentUpper=65535;
};
bool BuildPlanetaryWeatherRefinedBoundsV1(const std::array<int,3>& cell,
    PlanetaryWeatherRefinedBoundsV1& output) noexcept;
// BC003: three bounded 32^3 cell windows, one per noise octave.
// Four bytes pack the exact eight 4-bit corner gradient IDs, X-fastest.
// 8x4 slices per window; windows stacked vertically in a linear RGBA8 atlas.
inline constexpr unsigned kPlanetaryGradientSideV1=32;
inline constexpr unsigned kPlanetaryGradientWidthV1=256;
inline constexpr unsigned kPlanetaryGradientHeightV1=384;
using PlanetaryGradientOriginsV1=std::array<std::array<int,3>,3>;
bool BuildPlanetaryGradientAtlasV1(const PlanetaryGradientOriginsV1& origins,
    std::vector<std::uint8_t>& rgba) noexcept;
bool EvaluatePlanetaryWeatherPatternV1(const std::array<double,3>& weatherPos,
    double& pattern) noexcept;
bool ValidatePlanetaryCloudV1(const PlanetaryCloudSettingsV1& settings) noexcept;
// Unit ray, clipped by scene distance and first entry into the solid planet.
// At most two disjoint shell segments; invalid input preserves output.
bool IntersectPlanetaryCloudV1(const PlanetaryCloudSettingsV1& settings,
    const std::array<double,3>& position,const std::array<double,3>& unitDirection,
    double maxDistanceMeters,PlanetaryCloudIntervalsV1& output) noexcept;
// Continuous seam-free 3D weather field on the radial projection.
// Pattern offset advects weather without moving the physical shell.
bool SamplePlanetaryCloudV1(const PlanetaryCloudSettingsV1& settings,
    const std::array<double,3>& position,const std::array<double,3>& patternOffsetMeters,
    double& density) noexcept;
// BC019-B: CPU oracle for motion-aware zero-cloud transport history.
 // Only sky rays with unchanged shell topology can reuse a certificate.
 // It certifies discrete 64-midpoint cloud extinction, not fog or HDR.
struct PlanetaryEmptyViewHistoryV1 {
    PlanetaryCloudSettingsV1 settings{};
    std::array<double,3> origin{},direction{},offset{};
    PlanetaryCloudIntervalsV1 intervals{};
    double radiusMeters=0;
    bool certified=false;
};
bool BuildPlanetaryEmptyViewHistoryV1(const PlanetaryCloudSettingsV1&,
    const std::array<double,3>& origin,const std::array<double,3>& unitDirection,
    const std::array<double,3>& offset,double pathMeters,bool sky,
    PlanetaryEmptyViewHistoryV1&) noexcept;
bool TryPlanetaryEmptyViewHistoryV1(const PlanetaryEmptyViewHistoryV1&,
    const PlanetaryCloudSettingsV1&,const std::array<double,3>& origin,
    const std::array<double,3>& unitDirection,const std::array<double,3>& offset,
    double pathMeters,bool sky) noexcept;
// BC005: a CPU solar transport certificate for an outward, in-shell ball.
// Bounds refer to the existing twelve midpoint samples, not a continuous
// optical integral or GPU floating-point implementation. Cache keys must
// include all settings, normalized sun direction and exact pattern offset.
struct PlanetarySolarCertificateV1 {
    PlanetaryCloudSettingsV1 settings{};
    std::array<double,3> sun{},offset{},center{};
    double radiusMeters=0;
    double centerTransmittance=1;
    double lowerTransmittance=0,upperTransmittance=1;
    bool certified=false;
};
bool SamplePlanetarySolarReferenceV1(const PlanetaryCloudSettingsV1& settings,
    const std::array<double,3>& position,const std::array<double,3>& sun,
    const std::array<double,3>& offset,double& transmittance) noexcept;
bool BuildPlanetarySolarCertificateV1(const PlanetaryCloudSettingsV1& settings,
    const std::array<double,3>& center,const std::array<double,3>& sun,
    const std::array<double,3>& offset,double radiusMeters,
    PlanetarySolarCertificateV1& output) noexcept;
// BC006: local Bernstein range refinement of the CPU certificate.
// Same dependencies and fail-closed topology as BC005, intersected with
// its global derivative bounds. Floating-point guards are not GPU proofs.
bool BuildPlanetarySolarLocalCertificateV1(const PlanetaryCloudSettingsV1& settings,
    const std::array<double,3>& center,const std::array<double,3>& sun,
    const std::array<double,3>& offset,double radiusMeters,
    PlanetarySolarCertificateV1& output) noexcept;
// Explicit tolerance only: returns false when out of ball or uncertainty
// exceeds the caller's absolute transmittance budget. No automatic default.
bool TryPlanetarySolarCertificateV1(const PlanetarySolarCertificateV1& certificate,
    const PlanetaryCloudSettingsV1& settings,const std::array<double,3>& sun,
    const std::array<double,3>& offset,const std::array<double,3>& position,
    double maxAbsoluteError,double& transmittance) noexcept;
// BC007: bounded CPU research cache. A cell is covered by its enclosing
// sphere. Misses, collisions, exhausted build budget and rejected
// certificates always use the original CPU solar reference.
struct PlanetarySolarCacheStatsV1 {
    std::uint64_t queries=0,hits=0,fallbacks=0,builds=0,rejected=0,budgetMisses=0,collisions=0,invalidations=0;
    std::uint64_t buildNs=0;
};
class PlanetarySolarCacheV1 {
public:
    bool Configure(double cellMeters,unsigned slots) noexcept;
    bool BeginFrame(const PlanetaryCloudSettingsV1& settings,const std::array<double,3>& sun,
        const std::array<double,3>& offset,unsigned buildBudget) noexcept;
    bool Query(const std::array<double,3>& position,double tolerance,double& transmittance) noexcept;
    const PlanetarySolarCacheStatsV1& Stats() const noexcept {return stats_;}
private:
    struct Entry {
        std::array<std::int64_t,3> key{};
        PlanetarySolarCertificateV1 certificate{};
        bool valid=false;
    };
    std::vector<Entry> entries_;
    PlanetaryCloudSettingsV1 settings_{};
    std::array<double,3> sun_{},offset_{};
    double cellMeters_=0;
    unsigned budget_=0;
    bool frameValid_=false;
    PlanetarySolarCacheStatsV1 stats_{};
};
// BC009 CPU research: directional optical-depth volume, with one density
// evaluation per light-space segment and a reverse prefix sum per column.
// Trilinear optical-depth reconstruction is approximate, not a certificate.
struct PlanetarySolarVolumeDescV1 {
    std::array<double,3> center{};
    double halfWidthMeters=6000,halfHeightMeters=6000;
    double backMeters=4000,forwardMeters=12000;
    unsigned width=33,height=33,depth=129; // node counts, including both boundaries
    // BC010: compact outward-shell columns, sampled at most depth nodes.
    // The cosine gate is a research policy, NOT an error certificate.
    bool compactColumns=false;
    double minimumOutwardCosine=0;
    // BC011: skip zero-weather runs in compact columns. CPU only.
    bool skipEmptyWeather=false;
    // BC015: certify zero midpoint columns for a bounded wind displacement.
    bool certifyEmptyWind=false;
    friend bool operator==(const PlanetarySolarVolumeDescV1&,const PlanetarySolarVolumeDescV1&)=default;
};
struct PlanetarySolarVolumeV1 {
    PlanetaryCloudSettingsV1 settings{};
    PlanetarySolarVolumeDescV1 desc{};
    std::array<double,3> sun{},offset{},right{},up{};
    std::vector<float> opticalDepth; // dense: x fastest; compact: CSR column nodes
    std::vector<std::uint8_t> validColumns;
    std::vector<std::uint32_t> columnOffsets; // compact only, plane+1
    std::vector<std::uint32_t> columnEnds; // demand mode: independent end per column
    std::vector<std::array<double,2>> columnRanges; // local sun-depth start/end
    std::vector<double> columnWindRadius; // remaining zero-mask certificate, meters
    std::uint64_t rejectedGrazingColumns=0;
    std::uint64_t skippedDensityEvaluations=0,weatherProbes=0;
    std::uint64_t densityEvaluations=0;
};
// BC017: geometry-only GPU build packet. No CPU density integration.
struct PlanetarySolarGpuLayoutV1 {
    std::vector<std::uint32_t> columns,meta,receiverTable;
    std::uint32_t nodeCount=0;
    std::uint64_t midpointCount=0;
};
bool BuildPlanetarySolarGpuLayoutV1(const PlanetaryCloudSettingsV1&,
    const std::array<double,3>& sun,const std::array<double,3>& offset,
    const PlanetarySolarVolumeDescV1&,PlanetarySolarGpuLayoutV1&) noexcept;
bool BuildPlanetarySolarVolumeV1(const PlanetaryCloudSettingsV1& settings,
    const std::array<double,3>& sun,const std::array<double,3>& offset,
    const PlanetarySolarVolumeDescV1& desc,PlanetarySolarVolumeV1& output) noexcept;
// False leaves output untouched; caller must use reference transport.
bool TrySamplePlanetarySolarVolumeV1(const PlanetarySolarVolumeV1& volume,
    const PlanetaryCloudSettingsV1& settings,const std::array<double,3>& sun,
    const std::array<double,3>& offset,const std::array<double,3>& position,
    double& transmittance) noexcept;
// BC012: bounded CPU construction of a compact volume. Completed columns
// remain readable while later columns are pending. Exact dependency keys.
class PlanetarySolarVolumeBuilderV1 {
public:
    bool Begin(const PlanetaryCloudSettingsV1&,const std::array<double,3>& sun,
        const std::array<double,3>& offset,const PlanetarySolarVolumeDescV1&) noexcept;
    bool Advance(unsigned columnBudget) noexcept;
    bool Query(const std::array<double,3>& position,double& transmittance,bool& cacheHit) const noexcept;
    const PlanetarySolarVolumeV1& Volume() const noexcept {return volume_;}
    unsigned CompletedColumns() const noexcept {return nextColumn_;}
    bool Complete() const noexcept {return initialized_&&nextColumn_==volume_.validColumns.size();}
    std::uint64_t Generation() const noexcept {return generation_;}
private:
    PlanetarySolarVolumeV1 volume_{};
    unsigned nextColumn_=0;
    std::uint64_t generation_=0;
    bool initialized_=false;
};
// BC013: explicit demand batch, ranked by current query frequency.
class PlanetarySolarDemandBuilderV1 {
public:
    bool Begin(const PlanetaryCloudSettingsV1&,const std::array<double,3>& sun,
        const std::array<double,3>& offset,const PlanetarySolarVolumeDescV1&) noexcept;
    bool Advance(std::span<const std::array<double,3>> positions,unsigned columnBudget) noexcept;
    bool Query(const std::array<double,3>& position,double& transmittance,bool& cacheHit) const noexcept;
    const PlanetarySolarVolumeV1& Volume() const noexcept {return volume_;}
    unsigned CompletedColumns() const noexcept {return completed_;}
    unsigned LastDemandedColumns() const noexcept {return lastDemanded_;}
    unsigned LastReusedColumns() const noexcept {return lastReused_;}
    bool BeginWindAware(const PlanetaryCloudSettingsV1&,const std::array<double,3>& sun,
        const std::array<double,3>& offset,const PlanetarySolarVolumeDescV1&) noexcept;
    // Optional exact overlap reuse on grid recentering; default unchanged.
    bool BeginPersistent(const PlanetaryCloudSettingsV1&,const std::array<double,3>& sun,
        const std::array<double,3>& offset,const PlanetarySolarVolumeDescV1&) noexcept;
    std::uint64_t Generation() const noexcept {return generation_;}
private:
    PlanetarySolarVolumeV1 volume_{};
    std::vector<std::uint8_t> attempted_;
    std::vector<std::uint32_t> votes_,requests_;
    unsigned completed_=0,lastDemanded_=0,lastReused_=0;
    std::uint64_t generation_=0;
    bool initialized_=false;
};
double EvaluateCumulusCloudEnvelopeV1(const std::array<double,3>& q,double blend,double detail,double cellular) noexcept;
double EvaluateCellularCloudEnvelopeV1(const std::array<double,3>& q,double blend,double detail,double cellular) noexcept;
double EvaluateDetailedCloudEnvelopeV1(const std::array<double,3>& q,double blend,double detail) noexcept;
// Internal normalized envelope shared by CPU provider and numerical oracle.
double EvaluateLobedCloudEnvelopeV1(const std::array<double,3>& q,double blend) noexcept;
inline constexpr std::string_view kCloudConstantLightV1="cloud.lighting.constant";
// Parameters: single-scatter albedo [0,1], HG anisotropy [-.8,.8].
inline constexpr std::string_view kCloudSunLightV1="cloud.lighting.sun.single";
// Albedo, HG g, broad scattering approximation weight [0,.5].
inline constexpr std::string_view kCloudBroadLightV1="cloud.lighting.sun.broad";
// Resolve the advected layer origin at caller-supplied time. Bounds move
// with the field. Output is unchanged on invalid/nonrepresentable input.
// VQ010: 192^3 local density nodes, 12 by 16 tiles, 16-bit density in RG.
inline constexpr unsigned kCloudCacheSideV1=192;
// B at macrocell anchors stores conservative occupancy of interpolated RG.
inline constexpr unsigned kCloudCacheBlockSideV1=16;
inline constexpr unsigned kCloudCacheTilesXV1=12;
inline constexpr unsigned kCloudCacheWidthV1=kCloudCacheSideV1*kCloudCacheTilesXV1;
inline constexpr unsigned kCloudCacheHeightV1=kCloudCacheSideV1*(kCloudCacheSideV1/kCloudCacheTilesXV1);
// 0 chooses up to four workers on native builds; 1 is the serial oracle.
// Counts above the cap are rejected without changing the output.
inline constexpr unsigned kCloudCacheMaxWorkersV1=4;
bool BuildCumulusDensityAtlasV1(float blend,float detail,float cellular,
                                std::vector<std::uint8_t>& rgba,
                                unsigned workers=0);
bool ResolveCloudOriginV1(const WeatherPlacementV1& placement,float timeSeconds,
                          Float3& outOrigin) noexcept;
// Provider coordinates are local to the resolved origin. Disabled layers
// and points outside authored local bounds return zero.
bool SampleCloudLayerV1(const CloudLayerV1& layer,
                        const WeatherProviderRegistryV1& providers,
                        const CloudQueryV1& query,float& outDensity) noexcept;

WeatherProviderRegistryV1 MakeBuiltinWeatherRegistryV1();
bool ValidateWeatherV1(const WeatherEnvironmentV1& environment,
                       const WeatherProviderRegistryV1& providers);
// Deterministic, bounded UTF-8-agnostic ASCII token format, with exact float
// round-trip and strict version checking. Outputs change only on success.
bool SerializeWeatherV1(const WeatherEnvironmentV1& environment,
                        const WeatherProviderRegistryV1& providers,
                        std::string& outText);
bool DeserializeWeatherV1(std::string_view text,
                          const WeatherProviderRegistryV1& providers,
                          WeatherEnvironmentV1& outEnvironment);

} // namespace black::horizon
