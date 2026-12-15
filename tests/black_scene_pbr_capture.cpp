#include "geometry_buffer_v1.h"
#include "scene_light_tiles_v1.h"
#include "deferred_light_lists_v1.h"
#include "black_horizon_shadow_pages.h"
#include "black_horizon_gi_world_field.h"
#include "black_horizon_bvg_boundary_field.h"
#include "black_bvg_frustum.h"
#include "black_bvg_surface_transport.h"
#include "black_horizon_atmosphere.h"
#include "shaders/black_horizon_sampled_sources.h"
#include "black_horizon_local_shadow.h"
#include <limits>
#include "shaders/black_horizon_shadow_sources.h"
#include "shaders/black_horizon_clustered_lighting_sources.h"
#include "gltf_import.h"
#include "black_horizon_normal.h"
#include "shaders/black_horizon_uv_normal_sources.h"
#include "shaders/black_horizon_normal_mapped_pbr_sources.h"
#include "rhi_test_common.h"
#include "black_bvg_live_queue.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <chrono>
#include <cstring>
#include <cmath>
#include <array>
#include <vector>
#include <algorithm>
using namespace black;
using namespace black::rhi;
namespace fs=std::filesystem;
static constexpr char gGeomCompactPlane[] =
#include "../engine/shaders/generated/black_scene_gbuffer_geometric_fused_compact_plane_source.h"
;
static constexpr char gMappedCompactPlane[] =
#include "../engine/shaders/generated/black_scene_gbuffer_mapped_fused_compact_plane_source.h"
;
static constexpr char gGeomRasterPlane[] =
#include "../engine/shaders/generated/black_scene_gbuffer_geometric_fused_raster_plane_source.h"
;
static constexpr char gMappedRasterPlane[] =
#include "../engine/shaders/generated/black_scene_gbuffer_mapped_fused_raster_plane_source.h"
;
static constexpr char gGeomFused[]=
#include "../engine/shaders/generated/black_scene_gbuffer_geometric_fused_source.h"
;
static constexpr char gMappedFused[]=
#include "../engine/shaders/generated/black_scene_gbuffer_mapped_fused_source.h"
;
static constexpr char gGeom[]=
#include "../engine/shaders/generated/black_scene_gbuffer_geometric_source.h"
;
static constexpr char gMapped[]=
#include "../engine/shaders/generated/black_scene_gbuffer_mapped_source.h"
;
static constexpr char fGeom[]=
#include "../engine/shaders/generated/black_scene_pbr_forward_geometric_source.h"
;
static constexpr char fMapped[]=
#include "../engine/shaders/generated/black_scene_pbr_forward_mapped_source.h"
;
static constexpr char resolveSource[]=
#include "../engine/shaders/generated/black_scene_pbr_resolve_source.h"
;
static constexpr char tiledResolveSource[]=
#include "../engine/shaders/generated/black_scene_pbr_tiled_resolve_source.h"
;
static constexpr char planarGeomSource[]=
#include "../engine/shaders/generated/black_scene_planar_geometric_source.h"
;
static constexpr char planarMappedSource[]=
#include "../engine/shaders/generated/black_scene_planar_mapped_source.h"
;
static constexpr char planarResolveSource[]=
#include "../engine/shaders/generated/black_scene_glass_planar_resolve_source.h"
;
static constexpr char glassRasterSource[]=
#include "../engine/shaders/generated/black_scene_glass_raster_source.h"
;
static constexpr char glassResolveSource[]=
#include "../engine/shaders/generated/black_scene_glass_resolve_source.h"
;
static constexpr char litPlanarGeomSource[]=
#include "../engine/shaders/generated/black_scene_lit_planar_geometric_source.h"
;
static constexpr char litPlanarMappedSource[]=
#include "../engine/shaders/generated/black_scene_lit_planar_mapped_source.h"
;
static constexpr char litPlanarGeomEmptyEqualSource[]=
#include "../engine/shaders/generated/black_scene_lit_planar_geometric_empty_equal_source.h"
;
static constexpr char litPlanarMappedEmptyEqualSource[]=
#include "../engine/shaders/generated/black_scene_lit_planar_mapped_empty_equal_source.h"
;
static constexpr char litPlanarGeomZeroEqualSource[]=
#include "../engine/shaders/generated/black_scene_lit_planar_geometric_zero_equal_source.h"
;
static constexpr char litPlanarMappedZeroEqualSource[]=
#include "../engine/shaders/generated/black_scene_lit_planar_mapped_zero_equal_source.h"
;
static constexpr char litPlanarGeomVectorEqualSource[]=
#include "../engine/shaders/generated/black_scene_lit_planar_geometric_vector_equal_source.h"
;
static constexpr char litPlanarMappedVectorEqualSource[]=
#include "../engine/shaders/generated/black_scene_lit_planar_mapped_vector_equal_source.h"
;
static constexpr char litPlanarGeomDepthSource[]=
#include "../engine/shaders/generated/black_scene_lit_planar_geometric_depth_source.h"
;
static constexpr char litPlanarGeomEqualSource[]=
#include "../engine/shaders/generated/black_scene_lit_planar_geometric_equal_source.h"
;
static constexpr char litPlanarMappedDepthSource[]=
#include "../engine/shaders/generated/black_scene_lit_planar_mapped_depth_source.h"
;
static constexpr char litPlanarMappedEqualSource[]=
#include "../engine/shaders/generated/black_scene_lit_planar_mapped_equal_source.h"
;
static constexpr char litPlanarGeomWorkloadSource[]=
#include "../engine/shaders/generated/black_scene_lit_planar_geometric_workload_source.h"
;
static constexpr char litPlanarMappedWorkloadSource[]=
#include "../engine/shaders/generated/black_scene_lit_planar_mapped_workload_source.h"
;
static constexpr char giSentinelCacheSource[]=
#include "../engine/shaders/generated/black_scene_pbr_gi_sentinel_cache_resolve_source.h"
;
static constexpr char giTraversalTelemetrySource[]=
#include "../engine/shaders/generated/black_scene_pbr_gi_traversal_telemetry_resolve_source.h"
;
static constexpr char giBiasCapSource[]=
#include "../engine/shaders/generated/black_bvg_live_queue_bias_cap_source.h"
;
static constexpr char giFallbackFineSource[]=
#include "../engine/shaders/generated/black_scene_pbr_gi_fallback_fine_resolve_source.h"
;
static constexpr char giFallbackShellSource[]=
#include "../engine/shaders/generated/black_scene_pbr_gi_fallback_shell_resolve_source.h"
;
static constexpr char giProfileToggleSource[]=
#include "../engine/shaders/generated/black_scene_pbr_gi_profile_toggle_resolve_source.h"
;
static constexpr char giProfileNoFallbackSource[]=
#include "../engine/shaders/generated/black_scene_pbr_gi_profile_no_fallback_resolve_source.h"
;
static constexpr char giWarpedTriangleSource[]=
#include "../engine/shaders/generated/black_scene_pbr_gi_warped_triangle_resolve_source.h"
;
static constexpr char giTriangleSource[]=
#include "../engine/shaders/generated/black_scene_pbr_gi_triangle_resolve_source.h"
;
static constexpr char giOrientedGridEarlySource[]=
#include "../engine/shaders/generated/black_scene_pbr_gi_oriented_grid_early_resolve_source.h"
;
static constexpr char giOrientedGridSource[]=
#include "../engine/shaders/generated/black_scene_pbr_gi_oriented_grid_resolve_source.h"
;
static constexpr char giOrientedSource[]=
#include "../engine/shaders/generated/black_scene_pbr_gi_oriented_resolve_source.h"
;
static constexpr char giLocalMetricSource[]=
#include "../engine/shaders/generated/black_scene_pbr_gi_local_metric_resolve_source.h"
;
static constexpr char giResolveSource[]=
#include "../engine/shaders/generated/black_scene_pbr_gi_resolve_source.h"
;
static constexpr char emissiveRasterSource[]=
#include "../engine/shaders/generated/black_scene_emissive_raster_source.h"
;
static constexpr char emissiveResolveSource[]=
#include "../engine/shaders/generated/black_scene_pbr_emissive_resolve_source.h"
;
static constexpr char localShadowResolveSource[]=
#include "../engine/shaders/generated/black_scene_pbr_local_shadow_resolve_source.h"
;
static constexpr char sunVisibilitySource[]=
#include "../engine/shaders/generated/black_scene_sun_visibility_source.h"
;
static constexpr char shadowResolveSource[]=
#include "../engine/shaders/generated/black_scene_pbr_shadow_resolve_source.h"
;
static constexpr char axisResolveSource[]=
#include "../engine/shaders/generated/black_scene_pbr_axis_resolve_source.h"
;
static constexpr char clusteredResolveSource[]=
#include "../engine/shaders/generated/black_scene_pbr_clustered_resolve_source.h"
;
static constexpr char fullscreenVertex[]=R"BH(#version 450
layout(push_constant) uniform Push { mat4 worldViewProjection; } pushConstants;
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 color;
layout(location = 2) in vec4 instanceRow0;
layout(location = 3) in vec4 instanceRow1;
layout(location = 4) in vec4 instanceRow2;
layout(location = 5) in vec4 instanceRow3;
layout(location = 0) out vec3 fragColor;
void main() {
    mat4 instanceWvp = mat4(instanceRow0, instanceRow1, instanceRow2, instanceRow3);
    mat4 wvp = (instanceRow3.w != 0.0 || instanceRow0.x != 0.0 || instanceRow1.y != 0.0 || instanceRow2.z != 0.0)
        ? instanceWvp : pushConstants.worldViewProjection;
    gl_Position = wvp * vec4(position, 1.0);
    fragColor = color;
}
)BH";
static constexpr char skyColorPixel[] = R"(#version 450
layout(location = 0) in vec3 fragColor;
layout(location = 0) out vec4 outColor;
void main() {
    outColor = vec4(fragColor, 1.0);
}
)";
struct MaterialParams {float base[4],material[4],alpha[4],emission[4]{},padding[48]{};};
static_assert(sizeof(MaterialParams)==256);
static constexpr char Area16QueueSource[]=
#include "../engine/shaders/generated/black_bvg_live_queue_resolve_area16_source.h"
;
static constexpr char Area16ZeroSource[]=
#include "../engine/shaders/generated/black_scene_pbr_gi_warped_triangle_resolve_area16_source.h"
;
static constexpr char Area16GeomSource[]=
#include "../engine/shaders/generated/black_scene_lit_planar_geometric_equal_area16_source.h"
;
static constexpr char Area16MappedSource[]=
#include "../engine/shaders/generated/black_scene_lit_planar_mapped_equal_area16_source.h"
;
struct alignas(16) CameraLights {
    float eye[4]{},right[4]{},up[4]{},forward[4]{},projection[4]{},sunDirCount[4]{},sunColorLux[4]{};
    float lights[32][4]{};
    float padding[36]{};
};
static_assert(sizeof(CameraLights)==768);
struct Asset {
    BufferHandle vb,ib,nb,uv,tangent,params;
    TextureHandle base,mr,normal,emission;
    PipelineHandle gbuffer,forward,emissivePipe,planarPipe,planarDepthPipe;
    bool windowPane=false;
    unsigned count=0;bool blend=false,mapped=false,masked=false;
    horizon::ShadowBoundsV1 bounds{};
};
struct Item {Asset* asset;math::Mat4 world;};
static bool inside(const fs::path& root,const fs::path& path){
    auto r=root.begin(),p=path.begin();for(;r!=root.end();++r,++p)if(p==path.end()||*r!=*p)return false;return p!=path.end();
}
int wmain(int argc,wchar_t**argv){
    if(argc<5||argc>48){std::cerr<<"invalid capture argument count\n";return 2;}
    bool mips=false,tiled=false,clustered=false,allLights=false,gpuAxis=false,moving=false,sunMask=false,sunPcf=false,tightBias=false,repairWinding=false,receiverBias=false,localShadows=false,emissive=false,emissiveZero=false,glass=false,glassPlanar=false,gi=false,giZero=false,filmic=false,bvgTemporal=false,bvgMotion=false,bvgRepair=false,bvgFastPlanar=false,bvgBoundaryGi=false,bvgFrustum=false,bvgFused=false,bvgLeanReadback=false,bvgStageHost=false,bvgClearCert=false,bvgSoftGi=false,bvgSurfaceGi=false,bvgAreaLights=false,bvgFilteredProbes=false,bvgMeshCharts=false,bvgMetricBias=false,bvgReceiverRepair=false,bvgFarSun=false,bvgWideSun=false,bvgFarPlane=false,bvgFarPlaneCoherent=false,bvgFarPlaneNormalFallback=false,bvgRasterPlane=false,bvgCompactPlane=false,bvgLocalMetric=false,bvgRefinedCharts=false,bvgOrientedCharts=false,bvgExpandedOriented=false,bvgOrientedGrid=false,bvgOrientedGridEarly=false,bvgTriangleGi=false,bvgWarpedTriangle=false,bvgProfileNoFallback=false;
    unsigned bvgProfileToggle=0,bvgFallbackShell=0,bvgFallbackFine=0,bvgSentinelCache=0;
    bool bvgTraversalTelemetry=false,bvgLiveQueue=false,bvgLiveInline=false,bvgLiveOverflow=false,bvgLiveDirect=false,bvgBiasCap=false,bvgLiveFused=false,bvgQueueProfile=false,bvgQueueCompact=false,bvgQueueWeighted=false,bvgQueueVector=false,bvgDiagnosticForwardFinal=false,bvgPlanarVector=false,bvgPlanarZero=false,bvgPlanarEmpty=false,bvgReflectionTelemetry=false,bvgChart50Refined=false,bvgLfxRefinedCharts=false,bvgManifestReboundCharts=false;
    bool bvgArea16=false;
    unsigned bvgView=0;
    for(int i=5;i<argc;++i){
        std::wstring arg(argv[i]);
        if(arg==L"--mips"&&!mips)mips=true;
        else if(arg==L"--tiled"&&!tiled&&!clustered)tiled=true;
        else if(arg==L"--clustered"&&!clustered&&!tiled)clustered=true;
        else if(arg==L"--all-lights"&&!clustered&&!tiled){clustered=true;allLights=true;}
        else if(arg==L"--gpu-axis"&&!clustered&&!tiled){clustered=true;gpuAxis=true;}
        else if(arg==L"--moving-lights"&&!moving)moving=true;
        else if(arg==L"--sun-mask"&&!sunMask)sunMask=true;
        else if(arg==L"--sun-pcf"&&!sunMask){sunMask=true;sunPcf=true;}
        else if(arg==L"--sun-pcf-tight"&&!sunMask){sunMask=true;sunPcf=true;tightBias=true;}
        else if(arg==L"--repair-winding"&&!repairWinding)repairWinding=true;
        else if(arg==L"--receiver-bias"&&!receiverBias)receiverBias=true;
        else if(arg==L"--local-shadows"&&!localShadows)localShadows=true;
        else if(arg==L"--emissive"&&!emissive)emissive=true;
        else if(arg==L"--emissive-zero"&&!emissive){emissive=true;emissiveZero=true;}
        else if(arg==L"--glass"&&!glass)glass=true;
        else if(arg==L"--glass-planar"&&!glass){glass=true;glassPlanar=true;}
        else if(arg==L"--gi"&&!gi)gi=true;
        else if(arg==L"--gi-zero"&&!gi){gi=true;giZero=true;}
        else if(arg==L"--filmic"&&!filmic)filmic=true;
        else if(arg==L"--bvg-temporal"&&!bvgTemporal)bvgTemporal=true;
        else if(arg==L"--bvg-motion"&&!bvgMotion)bvgMotion=true;
        else if(arg==L"--bvg-repair"&&!bvgRepair)bvgRepair=true;
        else if(arg==L"--bvg-fast-planar"&&!bvgFastPlanar)bvgFastPlanar=true;
        else if(arg==L"--bvg-boundary-gi"&&!bvgBoundaryGi)bvgBoundaryGi=true;
        else if(arg==L"--bvg-frustum"&&!bvgFrustum)bvgFrustum=true;
        else if(arg==L"--bvg-fused"&&!bvgFused)bvgFused=true;
        else if(arg==L"--bvg-lean-readback"&&!bvgLeanReadback)bvgLeanReadback=true;
        else if(arg==L"--bvg-diagnostic-forward-final"&&!bvgDiagnosticForwardFinal)bvgDiagnosticForwardFinal=true;
        else if(arg==L"--bvg-planar-vector"&&!bvgPlanarVector)bvgPlanarVector=true;
        else if(arg==L"--bvg-planar-zero"&&!bvgPlanarZero)bvgPlanarZero=true;
        else if(arg==L"--bvg-planar-empty"&&!bvgPlanarEmpty)bvgPlanarEmpty=true;
        else if(arg==L"--bvg-reflection-telemetry"&&!bvgReflectionTelemetry)bvgReflectionTelemetry=true;
        else if(arg==L"--bvg-chart50-refined"&&!bvgChart50Refined)bvgChart50Refined=true;
        else if(arg==L"--bvg-lfx-refined-charts"&&!bvgLfxRefinedCharts)bvgLfxRefinedCharts=true;
        else if(arg==L"--bvg-manifest-rebound-charts"&&!bvgManifestReboundCharts)bvgManifestReboundCharts=true;
        else if(arg==L"--bvg-stage-host"&&!bvgStageHost)bvgStageHost=true;
        else if(arg==L"--bvg-clear-cert"&&!bvgClearCert)bvgClearCert=true;
        else if(arg==L"--bvg-soft-gi"&&!bvgSoftGi)bvgSoftGi=true;
        else if(arg==L"--bvg-surface-gi"&&!bvgSurfaceGi)bvgSurfaceGi=true;
        else if(arg==L"--bvg-area-lights"&&!bvgAreaLights)bvgAreaLights=true;
        else if(arg==L"--bvg-area16"&&!bvgArea16)bvgArea16=true;
        else if(arg==L"--bvg-filtered-probes"&&!bvgFilteredProbes)bvgFilteredProbes=true;
        else if(arg==L"--bvg-mesh-charts"&&!bvgMeshCharts)bvgMeshCharts=true;
        else if(arg==L"--bvg-refined-charts"&&!bvgRefinedCharts)bvgRefinedCharts=true;
        else if(arg==L"--bvg-oriented-charts"&&!bvgOrientedCharts)bvgOrientedCharts=true;
        else if(arg==L"--bvg-expanded-oriented"&&!bvgExpandedOriented)bvgExpandedOriented=true;
        else if(arg==L"--bvg-oriented-grid"&&!bvgOrientedGrid)bvgOrientedGrid=true;
        else if(arg==L"--bvg-oriented-grid-early"&&!bvgOrientedGridEarly)bvgOrientedGridEarly=true;
        else if(arg==L"--bvg-triangle-gi"&&!bvgTriangleGi)bvgTriangleGi=true;
        else if(arg==L"--bvg-warped-triangle"&&!bvgWarpedTriangle)bvgWarpedTriangle=true;
        else if(arg==L"--bvg-profile-no-fallback"&&!bvgProfileNoFallback)bvgProfileNoFallback=true;
        else if(arg==L"--bvg-sentinel-cache-on"&&!bvgSentinelCache)bvgSentinelCache=1;
        else if(arg==L"--bvg-sentinel-cache-reference"&&!bvgSentinelCache)bvgSentinelCache=2;
        else if(arg==L"--bvg-traversal-telemetry"&&!bvgTraversalTelemetry)bvgTraversalTelemetry=true;
        else if(arg==L"--bvg-live-queue"&&!bvgLiveQueue)bvgLiveQueue=true;
        else if(arg==L"--bvg-live-queue-inline"&&!bvgLiveQueue){bvgLiveQueue=true;bvgLiveInline=true;}
        else if(arg==L"--bvg-live-queue-overflow-test"&&!bvgLiveQueue){bvgLiveQueue=true;bvgLiveOverflow=true;}
        else if(arg==L"--bvg-live-queue-direct"&&!bvgLiveQueue){bvgLiveQueue=true;bvgLiveDirect=true;}
        else if(arg==L"--bvg-live-queue-fused"&&!bvgLiveQueue){bvgLiveQueue=true;bvgLiveDirect=true;bvgLiveFused=true;}
        else if(arg==L"--bvg-queue-profile"&&!bvgQueueProfile)bvgQueueProfile=true;
        else if(arg==L"--bvg-live-queue-compact"&&!bvgLiveQueue){bvgLiveQueue=true;bvgLiveDirect=true;bvgLiveFused=true;bvgQueueCompact=true;}
        else if(arg==L"--bvg-live-queue-weighted"&&!bvgLiveQueue){bvgLiveQueue=true;bvgLiveDirect=true;bvgLiveFused=true;bvgQueueCompact=true;bvgQueueWeighted=true;}
        else if(arg==L"--bvg-live-queue-vector"&&!bvgLiveQueue){bvgLiveQueue=true;bvgLiveDirect=true;bvgLiveFused=true;bvgQueueCompact=true;bvgQueueWeighted=true;bvgQueueVector=true;}
        else if(arg==L"--bvg-live-queue-compact-overflow"&&!bvgLiveQueue){bvgLiveQueue=true;bvgLiveDirect=true;bvgLiveFused=true;bvgQueueCompact=true;bvgLiveOverflow=true;}
        else if(arg==L"--bvg-local-bias-cap"&&!bvgBiasCap)bvgBiasCap=true;
        else if(arg==L"--bvg-fallback-fine-on"&&!bvgFallbackFine)bvgFallbackFine=1;
        else if(arg==L"--bvg-fallback-fine-reference"&&!bvgFallbackFine)bvgFallbackFine=2;
        else if(arg==L"--bvg-fallback-shell-on"&&!bvgFallbackShell)bvgFallbackShell=1;
        else if(arg==L"--bvg-fallback-shell-reference"&&!bvgFallbackShell)bvgFallbackShell=2;
        else if(arg==L"--bvg-profile-toggle-on"&&!bvgProfileToggle)bvgProfileToggle=1;
        else if(arg==L"--bvg-profile-toggle-off"&&!bvgProfileToggle)bvgProfileToggle=2;
        else if(arg==L"--bvg-view-side"&&!bvgView)bvgView=1;
        else if(arg==L"--bvg-view-close"&&!bvgView)bvgView=2;
        else if(arg==L"--bvg-metric-bias"&&!bvgMetricBias)bvgMetricBias=true;
        else if(arg==L"--bvg-receiver-repair"&&!bvgReceiverRepair)bvgReceiverRepair=true;
        else if(arg==L"--bvg-far-sun"&&!bvgFarSun)bvgFarSun=true;
        else if(arg==L"--bvg-wide-sun"&&!bvgWideSun)bvgWideSun=true;
        else if(arg==L"--bvg-far-plane"&&!bvgFarPlane)bvgFarPlane=true;
        else if(arg==L"--bvg-far-plane-coherent"&&!bvgFarPlaneCoherent)bvgFarPlaneCoherent=true;
        else if(arg==L"--bvg-far-plane-normal-fallback"&&!bvgFarPlaneNormalFallback)bvgFarPlaneNormalFallback=true;
        else if(arg==L"--bvg-raster-plane"&&!bvgRasterPlane)bvgRasterPlane=true;
        else if(arg==L"--bvg-compact-plane"&&!bvgCompactPlane)bvgCompactPlane=true;
        else if(arg==L"--bvg-local-metric"&&!bvgLocalMetric)bvgLocalMetric=true;
        else return 2;
    }
    if(bvgArea16&&(!bvgAreaLights||!bvgReceiverRepair||bvgMetricBias||!bvgFastPlanar||!bvgWarpedTriangle||!(bvgQueueVector||giZero)||bvgReflectionTelemetry||bvgPlanarEmpty||bvgPlanarZero||bvgPlanarVector))return 2;
    if(bvgLiveQueue&&(bvgFallbackFine!=1||bvgTraversalTelemetry))return 2;
    if(bvgChart50Refined&&(!bvgRefinedCharts||!bvgSurfaceGi||bvgLfxRefinedCharts))return 2;
    if(bvgLfxRefinedCharts&&(!bvgRefinedCharts||!bvgSurfaceGi))return 2;
    if(bvgManifestReboundCharts&&(!bvgRefinedCharts||!bvgSurfaceGi||bvgChart50Refined||bvgLfxRefinedCharts))return 2;
    if(bvgReflectionTelemetry&&(!bvgFastPlanar||!gi||!glassPlanar||bvgPlanarEmpty||bvgPlanarZero||bvgPlanarVector||bvgTraversalTelemetry||bvgFallbackFine!=1))return 2;
    if(bvgPlanarEmpty&&(bvgPlanarZero||bvgPlanarVector||!bvgQueueVector||!bvgFastPlanar||!gi||!bvgDiagnosticForwardFinal||!bvgLeanReadback||!bvgMotion||!bvgTemporal))return 2;
    if(bvgPlanarZero&&(bvgPlanarVector||!bvgQueueVector||!bvgFastPlanar||!gi||!bvgDiagnosticForwardFinal||!bvgLeanReadback||!bvgMotion||!bvgTemporal))return 2;
    if(bvgPlanarVector&&(!bvgQueueVector||!bvgFastPlanar||!gi||!bvgDiagnosticForwardFinal||!bvgLeanReadback||!bvgMotion||!bvgTemporal))return 2;
    if(bvgQueueProfile&&(!bvgLiveFused||bvgLiveInline))return 2;
    if(bvgBiasCap&&(bvgLiveQueue||bvgFallbackFine!=1||bvgTraversalTelemetry))return 2;
    if((bvgSentinelCache&&(!bvgWarpedTriangle||giZero||bvgFallbackFine||bvgFallbackShell||bvgTraversalTelemetry||bvgProfileToggle||bvgProfileNoFallback))||(bvgTraversalTelemetry&&!bvgFallbackFine)||(bvgFallbackFine&&(!bvgWarpedTriangle||giZero||bvgFallbackShell||bvgProfileToggle||bvgProfileNoFallback))||(bvgFallbackShell&&(!bvgWarpedTriangle||giZero||bvgProfileToggle||bvgProfileNoFallback))||(bvgProfileToggle&&(!bvgWarpedTriangle||giZero||bvgProfileNoFallback))||(bvgProfileNoFallback&&(!bvgWarpedTriangle||giZero))||(bvgWarpedTriangle&&!bvgTriangleGi)||(bvgTriangleGi&&!bvgOrientedGridEarly)||(bvgOrientedGridEarly&&!bvgOrientedGrid)||(bvgOrientedGrid&&!bvgExpandedOriented)||(bvgExpandedOriented&&!bvgOrientedCharts)||(bvgOrientedCharts&&(!bvgRefinedCharts||!bvgCompactPlane||bvgLocalMetric||!gi))||(bvgRefinedCharts&&!bvgMeshCharts)||(bvgLocalMetric&&(!bvgCompactPlane||!bvgReceiverRepair||bvgMetricBias||!gi))||(bvgCompactPlane&&!bvgRasterPlane)||(bvgRasterPlane&&(!bvgFused||!bvgFarPlane||bvgFarPlaneCoherent||bvgFarPlaneNormalFallback))||(bvgFarPlaneNormalFallback&&!bvgFarPlaneCoherent)||(bvgFarPlaneCoherent&&!bvgFarPlane)||(bvgFarPlane&&(!bvgFarSun||bvgWideSun||!receiverBias))||(bvgWideSun&&!bvgFarSun)||(bvgFarSun&&!bvgRepair)||(bvgReceiverRepair&&!bvgAreaLights)||(bvgMetricBias&&!bvgAreaLights)||(bvgMeshCharts&&!bvgFilteredProbes)||(bvgAreaLights&&bvgSurfaceGi&&!bvgFilteredProbes)||(bvgFilteredProbes&&!bvgSurfaceGi)||(bvgAreaLights&&!bvgRepair)||(bvgSurfaceGi&&(!bvgRepair||bvgSoftGi||bvgBoundaryGi))||(bvgSoftGi&&(!bvgRepair||bvgBoundaryGi))||(bvgClearCert&&!bvgBoundaryGi)||(bvgFused&&!emissive)||(bvgBoundaryGi&&!bvgRepair)||(bvgFastPlanar&&!bvgRepair)||(bvgRepair&&(!gi||!glassPlanar||!filmic))||(moving&&!clustered)||(sunMask&&!gpuAxis)||(receiverBias&&!sunPcf)||(localShadows&&(!sunMask||moving))||(emissive&&!localShadows)||(glass&&!emissive)||(gi&&(!emissive||moving))||((bvgTemporal||bvgMotion)&&(!filmic||!sunMask||moving)))return 2;
    try{
    const auto root=fs::canonical(argv[1]),manifest=fs::canonical(argv[2]),out=fs::path(argv[3]);
    const unsigned W=std::wstring(argv[4])==L"1080p"?1920:1280,H=W==1920?1080:720;
    if((std::wstring(argv[4])!=L"1080p"&&std::wstring(argv[4])!=L"720p")||!inside(root,manifest)||
       fs::file_size(manifest)>65536||fs::exists(out))return 2;
    fs::create_directories(out);
    std::ifstream in(manifest);std::string magic,weather;unsigned count;
    math::Vec3 eye,target;float fov,nearPlane,az,el,lux;
    if(!(in>>magic>>count>>eye.x>>eye.y>>eye.z>>target.x>>target.y>>target.z>>fov>>nearPlane>>az>>el>>lux>>weather)||
       magic!="HORIZON_SCENE_V3"||count<1||count>256||!std::isfinite(fov)||fov<30||fov>100||
       !std::isfinite(nearPlane)||nearPlane<.1f||nearPlane>10)return 2;
    // Camera-only holdouts: retain the original manifest bytes and baked
    // lighting provenance. Do not edit the manifest to change viewpoint.
    if(bvgView==1){eye={3.2f,34.45f,-2.0f};target={7.0f,33.9f,.8f};}
    if(bvgView==2){eye={3.8f,34.15f,1.8f};target={7.2f,33.65f,.2f};}
    HWND hwnd=rhi_test::CreateHiddenWindow(L"Black Scene GBuffer Capture");
    if(!hwnd)return 1;
    struct Window{HWND h;~Window(){DestroyWindow(h);}} guard{hwnd};
    DeviceDesc dd{};dd.nativeWindow=hwnd;dd.surfaceWidth=W;dd.surfaceHeight=H;dd.vsync=false;dd.gpuHint="nvidia";
    std::string err;auto dev=CreateDevice(Api::Vulkan,dd,err);
    if(!dev){std::cerr<<err;return 1;}
    auto fail=[&](const char* msg){std::cerr<<msg<<": "<<err<<" | "<<dev->LastError()<<"\n";return 1;};
    if(!dev->SupportsTextureMrtV1()||(bvgRasterPlane&&!dev->SupportsTextureMrt4V1())||(bvgFused&&!dev->SupportsTextureMrt3V1())||!dev->SupportsGpuTimestamps())return fail("capability");
    auto shader=[&](ShaderStage stage,const char* s){return dev->CreateShader(stage,s,std::strlen(s),"main",stage==ShaderStage::Vertex?"vs_5_0":"ps_5_0");};
    const auto vg=shader(ShaderStage::Vertex,horizon::shaders::kUvNormalVertexGlsl);
    const auto vm=shader(ShaderStage::Vertex,horizon::shaders::kNormalMappedPbrVertexGlsl);
    const auto vf=shader(ShaderStage::Vertex,fullscreenVertex);
    const auto pg=shader(ShaderStage::Pixel,bvgCompactPlane?gGeomCompactPlane:bvgRasterPlane?gGeomRasterPlane:bvgFused?gGeomFused:gGeom),pm=shader(ShaderStage::Pixel,bvgCompactPlane?gMappedCompactPlane:bvgRasterPlane?gMappedRasterPlane:bvgFused?gMappedFused:gMapped);
    const auto fg=shader(ShaderStage::Pixel,fGeom),fm=shader(ShaderStage::Pixel,fMapped),rs=shader(ShaderStage::Pixel,bvgArea16?(giZero?Area16ZeroSource:Area16QueueSource):bvgLiveQueue?bvg_live::resolveSource:bvgBiasCap?giBiasCapSource:bvgSentinelCache?giSentinelCacheSource:bvgTraversalTelemetry?giTraversalTelemetrySource:bvgFallbackFine?giFallbackFineSource:bvgFallbackShell?giFallbackShellSource:bvgProfileToggle?giProfileToggleSource:bvgProfileNoFallback?giProfileNoFallbackSource:bvgWarpedTriangle?giWarpedTriangleSource:bvgTriangleGi?giTriangleSource:bvgOrientedGridEarly?giOrientedGridEarlySource:bvgOrientedGrid?giOrientedGridSource:bvgOrientedCharts?giOrientedSource:bvgLocalMetric?giLocalMetricSource:gi?giResolveSource:emissive?emissiveResolveSource:localShadows?localShadowResolveSource:sunMask?shadowResolveSource:gpuAxis?axisResolveSource:clustered?clusteredResolveSource:tiled?tiledResolveSource:resolveSource);
    const auto planarG=glassPlanar?shader(ShaderStage::Pixel,gi?litPlanarGeomSource:planarGeomSource):ShaderHandle{},planarM=glassPlanar?shader(ShaderStage::Pixel,gi?litPlanarMappedSource:planarMappedSource):ShaderHandle{};
    if(glassPlanar&&(!planarG||!planarM))return fail("planar shaders");
    const auto pdG=bvgFastPlanar?shader(ShaderStage::Pixel,litPlanarGeomDepthSource):ShaderHandle{},pdM=bvgFastPlanar?shader(ShaderStage::Pixel,litPlanarMappedDepthSource):ShaderHandle{};
    const auto peG=bvgFastPlanar?shader(ShaderStage::Pixel,bvgArea16?Area16GeomSource:bvgReflectionTelemetry?litPlanarGeomWorkloadSource:bvgPlanarEmpty?litPlanarGeomEmptyEqualSource:bvgPlanarZero?litPlanarGeomZeroEqualSource:bvgPlanarVector?litPlanarGeomVectorEqualSource:litPlanarGeomEqualSource):ShaderHandle{},peM=bvgFastPlanar?shader(ShaderStage::Pixel,bvgArea16?Area16MappedSource:bvgReflectionTelemetry?litPlanarMappedWorkloadSource:bvgPlanarEmpty?litPlanarMappedEmptyEqualSource:bvgPlanarZero?litPlanarMappedZeroEqualSource:bvgPlanarVector?litPlanarMappedVectorEqualSource:litPlanarMappedEqualSource):ShaderHandle{};
    if(bvgFastPlanar&&(!pdG||!pdM||!peG||!peM))return fail("planar depth prepass shaders");
    const auto es=emissive?shader(ShaderStage::Pixel,emissiveRasterSource):ShaderHandle{};
    if(!vg||!vm||!vf||!pg||!pm||!fg||!fm||!rs||(emissive&&!es))return fail("shaders");
    auto buffer=[&](BufferUsage usage,const void* initial,std::uint64_t size,MemoryResidency residency=MemoryResidency::HostVisible){
        BufferDesc b{};b.usage=static_cast<unsigned short>(usage);b.initialData=initial;b.sizeBytes=size;b.residency=residency;return dev->CreateBuffer(b);
    };
    std::uint64_t assetBytes=0;
    auto reserve=[&](std::uint64_t n){if(n>1024ull*1024*1024-assetBytes)return false;assetBytes+=n;return true;};
    auto texture=[&](const horizon::MaterialImageRgba8V1& source,horizon::ColorEncodingV1 encoding,bool normal=false,bool mask=false)->TextureHandle{
        const horizon::MaterialImageRgba8V1 white{1,1,encoding,{255,255,255,255}};
        const auto& img=source.width?source:white;
        if(!horizon::ValidateMaterialImageRgba8V1(img))return {};
        std::vector<horizon::MaterialMipLevelRgba8V1> levels;
        // Alpha-mask coverage preservation has not yet been qualified.
        if(mips&&!mask){
            if(!(normal?horizon::BuildNormalMapMipChainRgba8V1(img,levels):horizon::BuildMaterialMipChainRgba8V1(img,levels)))return {};
        }else levels.push_back({img.width,img.height,img.rgba});
        if(levels.empty()||levels.size()>16)return {};
        std::vector<unsigned> pitch(levels.size());
        std::vector<std::uint64_t> offsets(levels.size());
        std::uint64_t size=0;
        for(unsigned i=0;i<levels.size();++i){
            const auto& level=levels[i];
            if(!reserve(level.rgba.size()))return {};
            pitch[i]=(level.width*4+255)&~255u;
            size=(size+511)&~511ull;offsets[i]=size;size+=std::uint64_t(pitch[i])*level.height;
        }
        std::vector<unsigned char> uploadBytes(static_cast<std::size_t>(size));
        for(unsigned i=0;i<levels.size();++i){
            const auto& level=levels[i];
            for(unsigned y=0;y<level.height;++y)std::memcpy(uploadBytes.data()+offsets[i]+std::size_t(y)*pitch[i],
                level.rgba.data()+std::size_t(y)*level.width*4,level.width*4);
        }
        TextureDesc d{};d.width=img.width;d.height=img.height;d.mipLevels=static_cast<std::uint8_t>(levels.size());
        d.format=img.encoding==horizon::ColorEncodingV1::SRGB?TextureFormat::RGBA8_SRGB:TextureFormat::RGBA8_Unorm;
        d.usage=static_cast<unsigned short>(TextureUsage::RenderTarget)|static_cast<unsigned short>(TextureUsage::Sampled)|static_cast<unsigned short>(TextureUsage::CopyDestination);
        auto t=dev->CreateTexture(d);
        auto b=buffer(BufferUsage::CopySource,uploadBytes.data(),uploadBytes.size());
        if(!t||!b)return {};
        auto cmd=dev->BeginCommandList();
        if(!cmd||!dev->TransitionTexture(cmd,t,TextureState::CopyDestination))return {};
        for(unsigned i=0;i<levels.size();++i)
            if(!dev->CopyBufferToTexture2DMipV1(cmd,b,offsets[i],pitch[i],t,i))return {};
        if(!dev->TransitionTexture(cmd,t,TextureState::ShaderRead))return {};
        dev->EndCommandList(cmd);const auto fence=dev->Submit(cmd);
        if(!fence||!dev->WaitForValue(fence))return {};
        dev->Destroy(b);return t;
    };
    CameraLights camera{};
    struct TileUniform { CameraLights camera; horizon::SceneLightTilesV1 tiles; };
    static_assert(sizeof(TileUniform)==8960);
    static_assert(offsetof(TileUniform,tiles)==768);
    TileUniform tileUniform{};
    BufferDesc cameraDesc{};cameraDesc.usage=static_cast<unsigned short>(BufferUsage::Uniform);
    cameraDesc.sizeBytes=tiled?sizeof(tileUniform):sizeof(camera);cameraDesc.initialData=tiled?static_cast<const void*>(&tileUniform):static_cast<const void*>(&camera);cameraDesc.residency=MemoryResidency::HostVisible;
    cameraDesc.persistentMap=true;
    auto cameraBuffer=dev->CreateBuffer(cameraDesc);
    if(!cameraBuffer)return fail("camera uniform");
    std::map<unsigned,std::array<PipelineHandle,5>> pipelines;
    auto getPipelines=[&](const horizon::MaterialAssetV1& m,bool mapped)->std::array<PipelineHandle,5>{
        const horizon::TextureAddressV1 wraps[]={m.wrapU,m.wrapV,m.metallicRoughnessWrapU,m.metallicRoughnessWrapV,m.normalWrapU,m.normalWrapV};
        unsigned key=mapped?64:0;for(unsigned i=0;i<6;++i)if(wraps[i]==horizon::TextureAddressV1::Repeat)key|=1u<<i;
        if(emissive){if(m.emissiveWrapU==horizon::TextureAddressV1::Repeat)key|=128;if(m.emissiveWrapV==horizon::TextureAddressV1::Repeat)key|=256;}
        if(auto it=pipelines.find(key);it!=pipelines.end())return it->second;
        GraphicsResourceBindingV1 b[5]{};
        b[0].binding=3;b[1].binding=4;b[2].binding=5;b[2].kind=GraphicsResourceKindV1::UniformBuffer;b[3].binding=6;
        for(unsigned i=0;i<3;++i){auto& a=b[i==2?3:i];a.addressU=static_cast<GraphicsTextureAddressV1>(wraps[i*2]);a.addressV=static_cast<GraphicsTextureAddressV1>(wraps[i*2+1]);}
        GraphicsResourceLayoutV1 layout{1,b,mapped?4u:3u};
        if(!IsGraphicsSceneGeometryMaterialLayoutV1(layout))return {};
        PipelineDesc p{};p.vertexShader=mapped?vm:vg;p.pixelShader=mapped?pm:pg;p.renderTargetCount=2;
        p.renderTargetFormats[0]=TextureFormat::RGBA8_Unorm;p.renderTargetFormats[1]=TextureFormat::RGBA16_Float;p.depthFormat=TextureFormat::Depth32_Float;
        p.normalStreamV1=true;p.texcoordStreamV1=true;p.normalMatrixV1=!mapped;p.tangentStreamV1=mapped;p.tangentFrameV1=mapped;
        p.frontFaceV1=repairWinding?GraphicsFrontFaceV1::Clockwise:GraphicsFrontFaceV1::CounterClockwise;p.graphicsResourceLayoutV1=&layout;
        PipelineHandle g{};
        if(bvgFused){
            GraphicsResourceBindingV1 fb[5]{};std::copy_n(b,layout.bindingCount,fb);
            auto& e=fb[layout.bindingCount];e.binding=8;
            e.addressU=static_cast<GraphicsTextureAddressV1>(m.emissiveWrapU);e.addressV=static_cast<GraphicsTextureAddressV1>(m.emissiveWrapV);
            GraphicsResourceLayoutV1 fusedLayout{1,fb,layout.bindingCount+1};
            if(!IsGraphicsSceneFusedMaterialLayoutV1(fusedLayout))return {};
            p.graphicsResourceLayoutV1=&fusedLayout;p.renderTargetCount=3;p.renderTargetFormats[2]=TextureFormat::RGBA16_Float;
            // Deliberately challenge the output count and ordered attachment ABI.
            p.renderTargetCount=2;if(dev->CreatePipeline(p))return {};
            p.renderTargetCount=3;p.renderTargetFormats[2]=TextureFormat::RGBA8_Unorm;if(dev->CreatePipeline(p))return {};
            p.renderTargetFormats[2]=TextureFormat::RGBA16_Float;
            if(bvgRasterPlane){p.renderTargetCount=4;p.renderTargetFormats[3]=bvgCompactPlane?TextureFormat::RGBA16_Float:TextureFormat::RGBA32_Float;}
            g=dev->CreatePipeline(p);
            p.graphicsResourceLayoutV1=&layout;
        }else g=dev->CreatePipeline(p);
        p.pixelShader=mapped?fm:fg;p.renderTargetCount=1;
        p.renderTargetFormats[0]=TextureFormat::RGBA32_Float;
        b[layout.bindingCount]={};b[layout.bindingCount].binding=7;b[layout.bindingCount].kind=GraphicsResourceKindV1::UniformBuffer;
        ++layout.bindingCount;
        if(!IsGraphicsScenePbrLayoutV1(layout,false)){err="PBR layout validation";return {};}
        const auto f=dev->CreatePipeline(p);
        PipelineHandle mirror{},mirrorPrepass{};
        if(glassPlanar){
            p.pixelShader=mapped?planarM:planarG;
            if(gi){
                GraphicsResourceBindingV1 mb[10]{};
                std::copy_n(b,layout.bindingCount,mb);
                unsigned n=layout.bindingCount;
                mb[n].binding=8;mb[n].addressU=static_cast<GraphicsTextureAddressV1>(m.emissiveWrapU);mb[n++].addressV=static_cast<GraphicsTextureAddressV1>(m.emissiveWrapV);
                mb[n++].binding=10;mb[n++].binding=11;
                mb[n].binding=13;mb[n++].kind=GraphicsResourceKindV1::ReadOnlyStorageBuffer;
                mb[n].binding=14;mb[n++].kind=GraphicsResourceKindV1::UniformBuffer;
                GraphicsResourceLayoutV1 ml{1,mb,n};p.graphicsResourceLayoutV1=&ml;
                if(bvgFastPlanar){
                    p.pixelShader=mapped?pdM:pdG;mirrorPrepass=dev->CreatePipeline(p);
                    p.pixelShader=mapped?peM:peG;p.depthWrite=false;p.depthEqualV1=true;
                }
                mirror=dev->CreatePipeline(p);p.graphicsResourceLayoutV1=&layout;
                p.depthWrite=true;p.depthEqualV1=false;
            }else mirror=dev->CreatePipeline(p);
        }
        PipelineHandle e{};
        if(emissive){
            b[1].addressU=static_cast<GraphicsTextureAddressV1>(m.emissiveWrapU);
            b[1].addressV=static_cast<GraphicsTextureAddressV1>(m.emissiveWrapV);
            layout.bindingCount=3;
            p.vertexShader=vg;p.pixelShader=es;p.normalMatrixV1=true;p.tangentStreamV1=false;p.tangentFrameV1=false;
            p.renderTargetFormats[0]=TextureFormat::RGBA16_Float;e=dev->CreatePipeline(p);
        }
        if(!g||!f||(emissive&&!e)||(glassPlanar&&!mirror)||(bvgFastPlanar&&!mirrorPrepass))return {};
        return pipelines.emplace(key,std::array<PipelineHandle,5>{g,f,e,mirror,mirrorPrepass}).first->second;
    };
    std::map<std::pair<std::string,float>,Asset> assets;
    std::vector<Item> items,glassItems;std::uint64_t triangles=0;unsigned skipped=0,mappedDraws=0;
    auto glassPixel=glass?shader(ShaderStage::Pixel,glassRasterSource):ShaderHandle{};
    if(glass&&!glassPixel)return fail("glass raster shader");
    for(unsigned i=0;i<count;++i){
        std::string path;float x,y,z,s,scale;unsigned lod;
        if(!(in>>path>>x>>y>>z>>s>>scale>>lod)||!std::isfinite(s)||s<.01f||s>100||
            !std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z)||!std::isfinite(scale)||scale<0||scale>2)return 2;
        const auto full=fs::canonical(root/path);
        if(!inside(root,full)||!fs::is_regular_file(full)||fs::file_size(full)>64ull*1024*1024)return 2;
        auto [it,inserted]=assets.try_emplace({path,scale});auto& a=it->second;
        if(inserted){
            MeshData mesh;auto imp=ImportGlbMeshV1(full.wstring(),mesh,err);
            if(!imp||!mesh.material||!ValidateMeshAttributeStreams(mesh)||mesh.normals.size()!=mesh.vertices.size()||
               mesh.texcoords0.size()!=mesh.vertices.size())return fail("asset import");
            const auto& m=*mesh.material;a.blend=m.alphaMode==horizon::AlphaModeV1::Blend;
            if(a.blend&&glass){
                a.windowPane=path.find("architecture/v46_glass/")!=std::string::npos;
                for(unsigned j=0;j<3;++j){a.bounds.min[j]=(std::numeric_limits<float>::max)();a.bounds.max[j]=-(std::numeric_limits<float>::max)();}
                for(const auto& v:mesh.vertices)for(unsigned j=0;j<3;++j){a.bounds.min[j]=(std::min)(a.bounds.min[j],v.position[j]);a.bounds.max[j]=(std::max)(a.bounds.max[j],v.position[j]);}
                if(m.metallicFactor!=0||m.normalMap.width||!reserve(mesh.vertices.size()*(sizeof(MeshVertex)+sizeof(MeshNormal)+sizeof(MeshTexcoord))+mesh.indices.size()*4ull+256))return fail("unsupported glass material");
                a.vb=buffer(BufferUsage::Vertex,mesh.vertices.data(),mesh.vertices.size()*sizeof(MeshVertex),MemoryResidency::DeviceLocal);
                a.ib=buffer(BufferUsage::Index,mesh.indices.data(),mesh.indices.size()*4,MemoryResidency::DeviceLocal);
                a.nb=buffer(BufferUsage::Vertex,mesh.normals.data(),mesh.normals.size()*sizeof(MeshNormal),MemoryResidency::DeviceLocal);
                a.uv=buffer(BufferUsage::Vertex,mesh.texcoords0.data(),mesh.texcoords0.size()*sizeof(MeshTexcoord),MemoryResidency::DeviceLocal);
                a.base=texture(m.baseColor,horizon::ColorEncodingV1::SRGB);a.mr=texture(m.metallicRoughness,horizon::ColorEncodingV1::Linear);
                MaterialParams mp{};std::copy(m.baseColorFactor.begin(),m.baseColorFactor.end(),mp.base);mp.material[1]=m.roughnessFactor;
                a.params=buffer(BufferUsage::Uniform,&mp,sizeof(mp));a.count=static_cast<unsigned>(mesh.indices.size());
                GraphicsResourceBindingV1 gb[3]{};gb[0].binding=3;gb[1].binding=4;gb[2].binding=5;gb[2].kind=GraphicsResourceKindV1::UniformBuffer;
                gb[0].addressU=static_cast<GraphicsTextureAddressV1>(m.wrapU);gb[0].addressV=static_cast<GraphicsTextureAddressV1>(m.wrapV);
                gb[1].addressU=static_cast<GraphicsTextureAddressV1>(m.metallicRoughnessWrapU);gb[1].addressV=static_cast<GraphicsTextureAddressV1>(m.metallicRoughnessWrapV);
                GraphicsResourceLayoutV1 gl{1,gb,3};PipelineDesc gp{};gp.vertexShader=vg;gp.pixelShader=glassPixel;gp.renderTargetCount=2;
                gp.renderTargetFormats[0]=gp.renderTargetFormats[1]=TextureFormat::RGBA16_Float;gp.depthFormat=TextureFormat::Depth32_Float;
                gp.normalStreamV1=true;gp.texcoordStreamV1=true;gp.normalMatrixV1=true;gp.frontFaceV1=GraphicsFrontFaceV1::Clockwise;gp.graphicsResourceLayoutV1=&gl;
                a.gbuffer=dev->CreatePipeline(gp);
                if(!a.vb||!a.ib||!a.nb||!a.uv||!a.base||!a.mr||!a.params||!a.gbuffer)return fail("glass resources");
            }else if(!a.blend){
                a.mapped=m.normalMap.width!=0;a.masked=m.alphaMode==horizon::AlphaModeV1::Mask;
                if(a.mapped&&mesh.tangents.size()!=mesh.vertices.size())return fail("tangent stream");
                if(!reserve(mesh.vertices.size()*(sizeof(MeshVertex)+sizeof(MeshNormal)+sizeof(MeshTexcoord)+(a.mapped?sizeof(MeshTangent):0))+mesh.indices.size()*4ull+256))return fail("asset byte budget");
                for(unsigned j=0;j<3;++j){
                    a.bounds.min[j]=(std::numeric_limits<float>::max)();a.bounds.max[j]=-(std::numeric_limits<float>::max)();
                }
                for(const auto& v:mesh.vertices)for(unsigned j=0;j<3;++j){
                    a.bounds.min[j]=(std::min)(a.bounds.min[j],v.position[j]);a.bounds.max[j]=(std::max)(a.bounds.max[j],v.position[j]);
                }
                a.vb=buffer(BufferUsage::Vertex,mesh.vertices.data(),mesh.vertices.size()*sizeof(MeshVertex),MemoryResidency::DeviceLocal);
                a.ib=buffer(BufferUsage::Index,mesh.indices.data(),mesh.indices.size()*4,MemoryResidency::DeviceLocal);
                a.nb=buffer(BufferUsage::Vertex,mesh.normals.data(),mesh.normals.size()*sizeof(MeshNormal),MemoryResidency::DeviceLocal);
                a.uv=buffer(BufferUsage::Vertex,mesh.texcoords0.data(),mesh.texcoords0.size()*sizeof(MeshTexcoord),MemoryResidency::DeviceLocal);
                if(a.mapped)a.tangent=buffer(BufferUsage::Vertex,mesh.tangents.data(),mesh.tangents.size()*sizeof(MeshTangent),MemoryResidency::DeviceLocal);
                a.base=texture(m.baseColor,horizon::ColorEncodingV1::SRGB,false,m.alphaMode==horizon::AlphaModeV1::Mask);
                a.mr=texture(m.metallicRoughness,horizon::ColorEncodingV1::Linear);
                if(a.mapped)a.normal=texture(m.normalMap,horizon::ColorEncodingV1::Linear,true);
                MaterialParams params{};std::copy(m.baseColorFactor.begin(),m.baseColorFactor.end(),params.base);
                params.material[0]=m.metallicFactor;params.material[1]=m.roughnessFactor;
                params.material[2]=m.normalScale*scale;params.material[3]=m.doubleSided?1.f:0.f;
                params.alpha[0]=m.alphaCutoff;params.alpha[1]=m.alphaMode==horizon::AlphaModeV1::Mask?1.f:0.f;
                if(gi&&m.doubleSided){
                    // Explicit Station atlas contract: bark in first 3/8,
                    // needles in remaining 5/8; grass has no bark band.
                    const bool tree=path.find("external/v16_dense_conifers/")==0||path.find("external/v16_medium_conifers/")==0||path.find("external/v20_far_conifers/")==0;
                    if(tree&&m.baseColor.width==128&&m.baseColor.height==16){params.alpha[2]=1.f;params.alpha[3]=.25f;}
                    else if(path=="external/v16_grass/asset.glb"){params.alpha[2]=2.f;params.alpha[3]=.25f;}
                }
                if(emissive){a.emission=texture(m.emissive,horizon::ColorEncodingV1::SRGB);if(!emissiveZero)std::copy(m.emissiveFactor.begin(),m.emissiveFactor.end(),params.emission);}
                a.params=buffer(BufferUsage::Uniform,&params,sizeof(params));
                const auto p=getPipelines(m,a.mapped);a.gbuffer=p[0];a.forward=p[1];a.emissivePipe=p[2];a.planarPipe=p[3];a.planarDepthPipe=p[4];a.count=static_cast<unsigned>(mesh.indices.size());
                if(!a.vb||!a.ib||!a.nb||!a.uv||!a.base||!a.mr||!a.params||!a.gbuffer||!a.forward||(emissive&&(!a.emission||!a.emissivePipe))||(a.mapped&&(!a.normal||!a.tangent)))return fail("asset upload/pipeline");
            }
        }
        if(a.blend){if(glass){auto world=math::Identity();world.at(0,0)=world.at(1,1)=world.at(2,2)=s;world.at(3,0)=x;world.at(3,1)=y;world.at(3,2)=z;glassItems.push_back({&a,world});}else ++skipped;continue;}
        triangles+=a.count/3;if(triangles>3000000)return 2;
        mappedDraws+=a.mapped;
        auto world=math::Identity();world.at(0,0)=world.at(1,1)=world.at(2,2)=s;world.at(3,0)=x;world.at(3,1)=y;world.at(3,2)=z;
        items.push_back({&a,world});
    }
    unsigned lights=0;
    if(!(in>>lights)||lights>(clustered?horizon::DeferredLightListsV1::maxLights:16u))return fail("light count");
    std::vector<std::array<float,4>> records(lights*2);
    for(unsigned i=0;i<lights;++i){
        auto& pr=records[2*i];auto& ci=records[2*i+1];
        if(!(in>>pr[0]>>pr[1]>>pr[2]>>ci[0]>>ci[1]>>ci[2]>>ci[3]>>pr[3]))return fail("point light input");
        for(float x:pr)if(!std::isfinite(x))return fail("light position");
        for(float x:ci)if(!std::isfinite(x)||x<0||x>10000)return fail("light color/intensity");
        if(pr[3]<=0||pr[3]>1000)return fail("light radius");
        if(i<16){std::copy(pr.begin(),pr.end(),camera.lights[2*i]);
                 std::copy(ci.begin(),ci.end(),camera.lights[2*i+1]);}
    }
    if(localShadows&&(lights==0||lights>16))return fail("local atlas requires 1–16 static authored lights");
    const auto originalRecords=records;
    horizon::Float3 sun{};
    if(!horizon::SunDirectionToLightFromAnglesV1(az*.01745329252f,el*.01745329252f,sun)||!std::isfinite(lux)||lux<0||lux>150)return fail("sun");
    std::copy(sun.begin(),sun.end(),camera.sunDirCount);camera.sunDirCount[3]=float((std::min)(lights,16u));
    camera.sunColorLux[0]=1;camera.sunColorLux[1]=el<20?.72f:.96f;camera.sunColorLux[2]=el<20?.45f:.91f;camera.sunColorLux[3]=lux;
    std::cout<<"point_lights="<<lights<<" mip_chain="<<mips<<" assets="<<assets.size()<<" draws="<<items.size()<<" normal_mapped="<<mappedDraws<<" skipped_blend="<<skipped<<" triangles="<<triangles<<" asset_payload_bytes="<<assetBytes<<"\n"<<std::flush;
    GeometryBufferV1 gb;if(!gb.Initialize(*dev,W,H,3,160ull*1024*1024,err))return fail("GBuffer allocate");
    auto desc=GeometryBufferV1::Descriptors(W,H);
    auto hdr=desc[0];hdr.format=TextureFormat::RGBA32_Float;
    auto result=dev->CreateTexture(hdr),forward=dev->CreateTexture(hdr),dummy=dev->CreateTexture(desc[2]),forwardDepth=dev->CreateTexture(desc[2]);
    if(!result||!forward||!dummy||!forwardDepth)return fail("targets");
    BufferHandle recordBuffer{};
    if(clustered){
        BufferDesc bd{};bd.usage=static_cast<uint16_t>(BufferUsage::StorageReadOnly)|static_cast<uint16_t>(BufferUsage::CopyDestination);
        bd.residency=MemoryResidency::DeviceLocal;bd.sizeBytes=records.empty()?8:records.size()*sizeof(records[0]);
        const uint32_t zero[2]={};bd.initialData=records.empty()?static_cast<const void*>(zero):records.data();
        recordBuffer=dev->CreateBuffer(bd);if(!recordBuffer)return fail("light records");
    }
    BufferHandle giBuffer{};uint64_t giBufferBytes=0,giGeometryBytes=0;
    horizon::SunLightV1 skySun{};
    if(gi){
        const auto fixtureRel=fs::relative(manifest,root); if(fixtureRel!=fs::path("scenes/v63_operations_repaired/scene.txt")&&!(bvgArea16&&bvgSurfaceGi&&fixtureRel==fs::path("scenes/v63_operations_repaired/scene_pre_dec07_seam_repair.txt")))return fail("GI field requires exact authored Station fixture");
        const auto path=root/"analysis/gi_quality_v31_operations_repaired"/(bvgSoftGi?"soft_support.field":"tight.field");
        const auto bytes=fs::file_size(path);
        if(!bytes||bytes%4||bytes>84ull*1024*1024)return fail("GI field size");
        std::vector<unsigned> field(size_t(bytes/4));
        std::ifstream f(path,std::ios::binary);
        if(!f.read(reinterpret_cast<char*>(field.data()),bytes)||!horizon::ValidateGiWorldFieldV1(field)||field[0]!=horizon::kGiWorldMagicV5)return fail("GI field validation");
        if(bvgQueueVector){
            if(field.size()<20||field[2]!=16u||!field[16]||!field[17]||
               uint64_t(field[18])!=4ull+12ull*field[16]||
               uint64_t(field[3])!=uint64_t(field[18])+12ull*field[17]||
               16ull+field[3]>field.size()||(field[3]%4u))return fail("vector geometry layout");
            giGeometryBytes=(16ull+field[3])*4ull;
        }
        if(bvgBoundaryGi){
            const auto bp=path.parent_path()/"boundary.field";const auto size=fs::file_size(bp);
            if(!size||size%4||size>84ull*1024*1024)return fail("boundary GI field size");
            std::vector<unsigned> packed(size_t(size/4));std::ifstream bf(bp,std::ios::binary);
            if(!bf.read(reinterpret_cast<char*>(packed.data()),size)||!horizon::ValidateBvgBoundaryFieldV1(field,packed))return fail("boundary GI field validation");
            if(bvgClearCert){
                const size_t base=field.size(),rays=packed[base+2];
                if(rays%8||packed.size()+rays/8>21000000)return fail("boundary clear mask size");
                for(size_t face=0;face<rays/8;++face){
                    unsigned mask=0;
                    for(unsigned k=0;k<8;++k)
                        if(packed[base+4+16*face+2*k+1]==0)mask|=1u<<(2*k);
                    packed.push_back(mask);
                }
            }
            field.swap(packed);
        }

        horizon::SunLightV1 sl;sl.directional.directionToLight=sun;
        sl.directional.color={camera.sunColorLux[0],camera.sunColorLux[1],camera.sunColorLux[2]};
        sl.directional.illuminanceLux=lux;skySun=sl;
        std::array<horizon::Float3,6> faces{};
        if(!horizon::EvaluateAtmosphereDiffuseCubeV1({},sl,40.f,faces,true))return fail("atmospheric sky irradiance");
        for(unsigned i=0;i<6;++i)for(unsigned j=0;j<3;++j)camera.padding[4+i*4+j]=faces[i][j];
        // Atmosphere scattering uses the original Sun; the direct surface
        // BRDF consumes the attenuated Sun, never double-counting extinction.
        horizon::SceneLightingV1 authored{},surface{};authored.sun=sl;
        horizon::SceneAtmosphereV1 atmosphere{};atmosphere.enabled=true;
        if(!horizon::AttenuateSceneSunAtCameraAltitudeV1(authored,atmosphere,40.f,surface))return fail("surface Sun attenuation");
        for(unsigned j=0;j<3;++j)camera.sunColorLux[j]=surface.sun.directional.color[j];
        std::cout<<"surface sun RGB="<<camera.sunColorLux[0]<<","<<camera.sunColorLux[1]<<","<<camera.sunColorLux[2]<<"\\n";
        camera.padding[28]=giZero?0.f:(bvgFallbackShell==2||bvgFallbackFine==2||bvgSentinelCache==2)?3.f:bvgProfileToggle==2?2.f:1.f;camera.padding[29]=9.75f;
        // Station's measured ceiling fixture half diagonal ~0.55m. This
        // is a bounded one-sided near-field luminaire approximation, not
        // a generic physical area light or a change to the baked GI field.
        if(bvgAreaLights){camera.padding[32]=bvgLocalMetric?5.f:bvgReceiverRepair?(bvgMetricBias?3.f:4.f):(bvgMetricBias?2.f:1.f);camera.padding[33]=.53375f;camera.padding[34]=.11375f;camera.padding[35]=.258f;}
        camera.padding[30]=bvgRepair?.55f:0.f;camera.padding[31]=bvgSurfaceGi?3.f:(bvgSoftGi?2.f:(bvgRepair?1.f:0.f));
        if(bvgSurfaceGi){
            const auto sp=path.parent_path()/(bvgManifestReboundCharts?"surface_mesh_refined_v54_manifest_rebound.field":bvgLfxRefinedCharts?"surface_mesh_refined_v54_lfx_refined.field":bvgChart50Refined?"surface_mesh_refined_v54_chart50.field":bvgRefinedCharts?"surface_mesh_refined_runtime.field":bvgMeshCharts?"surface_mesh_runtime.field":bvgFilteredProbes?"surface_filtered_runtime.field":"surface_transport_runtime.field");
            const auto bytes=fs::file_size(sp);
            if(!bytes||bytes%4||bytes>5200000)return fail("surface transport size");
            std::vector<unsigned> charts(size_t(bytes/4));std::ifstream sf(sp,std::ios::binary);
            if(!sf.read(reinterpret_cast<char*>(charts.data()),bytes))return fail("surface transport read");
            const auto manifestSize=fs::file_size(manifest);
            if(!manifestSize||manifestSize>1024*1024)return fail("surface manifest size");
            std::vector<unsigned char> manifestBytes(static_cast<size_t>(manifestSize));
            std::ifstream mf(manifest,std::ios::binary);
            if(!mf.read(reinterpret_cast<char*>(manifestBytes.data()),manifestSize))return fail("surface manifest read");
            if(!horizon::ValidateBvgSurfaceTransportV1(charts,horizon::BvgSurfaceFingerprintV1(field),horizon::BvgSurfaceManifestFingerprintV1(manifestBytes),camera.sunDirCount,camera.sunColorLux,camera.padding[30],records))return fail("surface transport validation");
            const auto baseHash=horizon::BvgSurfaceFingerprintV1(field);
            field.insert(field.end(),charts.begin(),charts.end());
            if(bvgOrientedCharts){
                const auto op=path.parent_path()/(bvgManifestReboundCharts?"surface_oriented_expanded_v54_manifest_rebound_runtime.field":bvgLfxRefinedCharts?"surface_oriented_expanded_v54_lfx_refined_runtime.field":bvgChart50Refined?"surface_oriented_expanded_v54_chart50_runtime.field":bvgExpandedOriented?"surface_oriented_expanded_runtime.field":"surface_oriented_runtime.field");
                const auto count=fs::file_size(op);
                if(!count||count%4||count>2400000)return fail("oriented transport size");
                std::vector<unsigned> oriented(size_t(count/4));std::ifstream of(op,std::ios::binary);
                if(!of.read(reinterpret_cast<char*>(oriented.data()),count)||
                   !horizon::ValidateBvgOrientedTransportV1(oriented,baseHash,horizon::BvgSurfaceFingerprintV1(charts)))return fail("oriented transport validation");
                field.insert(field.end(),oriented.begin(),oriented.end());
                if(bvgOrientedGrid){
                    const auto grid=horizon::BuildBvgOrientedGridV1(oriented);
                    if(grid.empty())return fail("oriented grid domain");
                    field.insert(field.end(),grid.begin(),grid.end());
                    if(bvgTriangleGi){
                        const auto tp=path.parent_path()/(bvgManifestReboundCharts?"surface_triangle_warped_v54_manifest_rebound_runtime.field":bvgLfxRefinedCharts?"surface_triangle_warped_v54_lfx_refined_runtime.field":bvgChart50Refined?"surface_triangle_warped_v54_chart50_runtime.field":bvgWarpedTriangle?"surface_triangle_warped_runtime.field":"surface_triangle_runtime.field");
                        const auto sz=fs::file_size(tp);
                        if(!sz||sz%4||sz>2400000)return fail("triangle transport size");
                        std::vector<unsigned> triangle(size_t(sz/4));std::ifstream tf(tp,std::ios::binary);
                        if(!tf.read(reinterpret_cast<char*>(triangle.data()),sz)||
                           !horizon::ValidateBvgTriangleTransportV1(triangle,horizon::BvgSurfaceFingerprintV1(oriented),horizon::BvgSurfaceFingerprintV1(charts),bvgWarpedTriangle))return fail("triangle transport validation");
                        field.insert(field.end(),triangle.begin(),triangle.end());
                        std::cout<<"triangle GI triangles="<<triangle[2]<<" texels="<<triangle[3]<<" bytes="<<sz<<"\n";
                    }
                    std::cout<<"oriented grid cells="<<(grid.size()-8)/2<<" bytes="<<grid.size()*4<<"\n";
                }
                std::cout<<"oriented transport patches="<<oriented[2]<<" texels="<<oriented[3]<<" bytes="<<count<<"\n";
            }
            std::cout<<"surface transport texels="<<charts[3]<<" bytes="<<bytes<<"\n";
        }
        if(bvgSentinelCache){
            const auto fp=path.parent_path()/"fallback_sentinel_selective.field";const auto bytes=fs::file_size(fp);
            if(!bytes||bytes%4||bytes>16ull*1024*1024)return fail("sentinel cache size");
            std::vector<unsigned> packed(size_t(bytes/4));std::ifstream ff(fp,std::ios::binary);
            if(!ff.read(reinterpret_cast<char*>(packed.data()),bytes)||!horizon::ValidateBvgSentinelCacheV1(std::span<const unsigned>(field).first(field[1]),packed))return fail("sentinel cache validation");
            const unsigned base=unsigned(field.size());
            field.insert(field.end(),packed.begin(),packed.end());field.push_back(base);
            std::cout<<"sentinel cache rays="<<packed[3]<<" bytes="<<bytes<<"\n";
        }
        if(bvgFallbackFine){
            const auto fp=path.parent_path()/"fallback_refinement.field";const auto bytes=fs::file_size(fp);
            if(!bytes||bytes%4||bytes>16ull*1024*1024)return fail("fallback refinement size");
            std::vector<unsigned> packed(size_t(bytes/4));std::ifstream ff(fp,std::ios::binary);
            if(!ff.read(reinterpret_cast<char*>(packed.data()),bytes)||!horizon::ValidateBvgFallbackRefinementV1(std::span<const unsigned>(field).first(field[1]),packed))return fail("fallback refinement validation");
            const unsigned base=unsigned(field.size());
            field.insert(field.end(),packed.begin(),packed.end());field.push_back(base);
            std::cout<<"fallback refined rays="<<packed[3]<<" bytes="<<bytes<<"\n";
        }
        if(bvgFallbackShell){
            const auto bp=path.parent_path()/"boundary.field";const auto bytes=fs::file_size(bp);
            if(!bytes||bytes%4||bytes>84ull*1024*1024)return fail("fallback shell size");
            std::vector<unsigned> packed(size_t(bytes/4));std::ifstream bf(bp,std::ios::binary);
            if(!bf.read(reinterpret_cast<char*>(packed.data()),bytes))return fail("fallback shell read");
            const auto shell=horizon::BuildBvgFallbackShellV1(std::span<const unsigned>(field).first(field[1]),packed);
            if(shell.empty())return fail("fallback shell validation");
            const unsigned base=unsigned(field.size());
            field.insert(field.end(),shell.begin(),shell.end());field.push_back(base);
            std::cout<<"fallback shell appendix bytes="<<(shell.size()+1)*4<<"\n";
        }
        giBufferBytes=field.size()*4ull;giBuffer=buffer(BufferUsage::StorageReadOnly,field.data(),giBufferBytes,MemoryResidency::DeviceLocal);
        if(!giBuffer)return fail("GI field buffer");
        std::cout<<"GI field words="<<field.size()<<" sky Y+="<<faces[2][0]<<","<<faces[2][1]<<","<<faces[2][2]<<"\n";
    }
    GraphicsResourceBindingV1 b[12]{};for(unsigned i=0;i<3;++i)b[i].binding=i;
    b[3].binding=7;b[3].kind=GraphicsResourceKindV1::UniformBuffer;
    b[4].binding=8;b[4].kind=GraphicsResourceKindV1::ReadOnlyStorageBuffer;
    b[5].binding=9;b[5].kind=GraphicsResourceKindV1::ReadOnlyStorageBuffer;
    b[6].binding=10;b[7].binding=11;b[8].binding=12;b[9].binding=13;b[9].kind=GraphicsResourceKindV1::ReadOnlyStorageBuffer;b[10].binding=14;b[11].binding=15;b[11].kind=GraphicsResourceKindV1::ReadOnlyStorageBuffer;GraphicsResourceLayoutV1 l{1,b,bvgLiveQueue?12u:(bvgLocalMetric||bvgOrientedCharts)?11u:gi?10u:emissive?9u:localShadows?8u:sunMask?7u:clustered?6u:4u};PipelineDesc p{};p.vertexShader=vf;p.pixelShader=rs;p.renderTargetFormats[0]=TextureFormat::RGBA32_Float;p.depthFormat=TextureFormat::Depth32_Float;p.depthTest=false;p.depthWrite=false;p.graphicsResourceLayoutV1=&l;
    auto resolve=dev->CreatePipeline(p);if(!resolve)return fail("resolve pipeline");
    bvg_live::Queue liveQueue;
    TextureHandle queuePos{},queueNorm{};PipelineHandle queueReceiver{};
    BufferHandle queueCountRead{},queueIdsRead{},queueResultRead{};
    std::ofstream queueTiming,queueStages;
    if(bvgLiveQueue){
        if(!bvgLiveFused){auto rsh=shader(ShaderStage::Pixel,bvg_live::receiverSource);
        auto rd=p;GraphicsResourceLayoutV1 rl{1,b,11};rd.graphicsResourceLayoutV1=&rl;rd.pixelShader=rsh;
        rd.renderTargetCount=2;rd.renderTargetFormats[1]=TextureFormat::RGBA32_Float;
        queueReceiver=dev->CreatePipeline(rd);queuePos=dev->CreateTexture(hdr);queueNorm=dev->CreateTexture(hdr);
        if(!rsh||!queueReceiver||!queuePos||!queueNorm)return fail("live receiver init");}
        if(!liveQueue.Init(*dev,W,H,bvgLiveOverflow,bvgLiveDirect,bvgLiveFused,bvgQueueCompact,bvgQueueWeighted,bvgQueueVector))return fail("live queue init");
        queueCountRead=buffer(BufferUsage::CopyDestination,nullptr,8,MemoryResidency::Readback);
        queueIdsRead=buffer(BufferUsage::CopyDestination,nullptr,liveQueue.ids.size,MemoryResidency::Readback);
        queueResultRead=buffer(BufferUsage::CopyDestination,nullptr,liveQueue.result.size,MemoryResidency::Readback);
        queueTiming.open(out/"queue_timing.csv");queueTiming<<"frame,queue_ns\n";
        if(bvgQueueProfile){queueStages.open(out/"queue_stages.csv");queueStages<<"frame,reset_ns,classify_ns,prefix_ns,scatter_ns,trace_ns\n";if(!queueStages)return fail("queue stages");}
        if(!queueCountRead||!queueIdsRead||!queueResultRead||!queueTiming)return fail("queue evidence resources");
    }
    ComputePipelineHandle assign{};
    if(gpuAxis&&lights){
        const auto* src=horizon::shaders::kClusterAxisAssignGlsl;
        auto sh=dev->CreateShader(ShaderStage::Compute,src,std::strlen(src),"main","comp");
        const ComputeStorageBindingDesc bindings[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadWrite}};
        ComputePipelineDesc pd{sh,bindings,2};
        assign=dev->CreateComputePipeline(pd);
        if(!sh||!assign)return fail("axis compute pipeline");
        dev->Destroy(sh);
    }
    const MeshVertex full[3]={{{-1,-1,.5f},{0,0,0}},{{3,-1,.5f},{0,0,0}},{{-1,3,.5f},{0,0,0}}};
    const unsigned idx[3]={0,1,2};
    auto vb=buffer(BufferUsage::Vertex,full,sizeof(full)),ib=buffer(BufferUsage::Index,idx,sizeof(idx));
    const unsigned pitch=(W*4+255)&~255u,pitchN=(W*8+255)&~255u,pitchHdr=(W*16+255)&~255u;
    auto rowPitch=[&](unsigned i){return i==1?pitchN:i>=3?pitchHdr:pitch;};
    std::array<BufferHandle,5> read{};
    for(unsigned i=0;i<5;++i)read[i]=buffer(BufferUsage::CopyDestination,nullptr,std::uint64_t(rowPitch(i))*H,MemoryResidency::Readback);
    if(!vb||!ib||std::any_of(read.begin(),read.end(),[](auto h){return !h;}))return fail("readback resources");
    const float clear[4][4]={{0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0}};
    // V6.1 static bounded sun map. Scope: room-scale opaque casters.
    constexpr unsigned shadowSize=2048;
    TextureHandle sunDepth{},visibility{},pointDepth{};
    TextureDesc pointDesc{};
    PipelineHandle visibilityPipe{},shadowPipe{};
    BufferHandle shadowUniform{},visibilityRead{};
    TextureDesc shadowDesc{},visibilityDesc=desc[0];
    struct alignas(16) ShadowUniform {float camera[20]{},matrix[16]{},params[4]{},pad[24]{};} su;
    static_assert(sizeof(ShadowUniform)==256);
    math::Mat4 shadowMatrix{},farShadowMatrix{};
    if(sunMask){
        if(!dev->SupportsDepthOnlyRegionPassV1())return fail("depth-only shadow capability");
        horizon::DirectionalShadowDescV1 sd;sd.directionToLight=sun;sd.cameraPosition={eye.x,eye.y,eye.z};
        sd.receiverBounds={{eye.x-100,eye.y-100,eye.z-100},{eye.x+100,eye.y+100,eye.z+100}};
        sd.pagesPerAxis=2;sd.levels=1;
        horizon::DirectionalShadowPlanV1 sp;
        if(!horizon::BuildDirectionalShadowPlanV1(sd,{},sp))return fail("shadow basis");
        double cx=eye.x*sp.right[0]+eye.y*sp.right[1]+eye.z*sp.right[2];
        double cy=eye.x*sp.up[0]+eye.y*sp.up[1]+eye.z*sp.up[2];
        sp.pages[0].minX=cx-25;sp.pages[0].maxX=cx+25;
        sp.pages[0].minY=cy-25;sp.pages[0].maxY=cy+25;sp.pages[0].guardWorld=0;
        std::array<double,16> matrix{};
        if(!horizon::DirectionalShadowPageMatrixV1(sp,0,matrix))return fail("shadow matrix");
        for(unsigned i=0;i<16;++i)shadowMatrix.values[i]=su.matrix[i]=float(matrix[i]);
        su.params[0]=float((tightBias?.03:.06)/(sp.maxDepth-sp.minDepth));
        su.params[1]=sunPcf?1.f:0.f;
        su.params[2]=receiverBias?1.f:0.f;
        su.params[3]=float(.12/(sp.maxDepth-sp.minDepth));
        if(bvgFarSun){
            // Conservative scene-wide orthographic projection of all opaque
            // receiver/caster AABBs. Keep the existing near page unchanged.
            double lo[3]={1e30,1e30,1e30},hi[3]={-1e30,-1e30,-1e30};
            for(const auto& item:items)for(unsigned corner=0;corner<8;++corner){
                double p[3];
                for(unsigned j=0;j<3;++j)p[j]=((corner&(1u<<j))?item.asset->bounds.max[j]:item.asset->bounds.min[j])*item.world.at(j,j)+item.world.at(3,j);
                for(unsigned j=0;j<3;++j){
                    const auto& axis=j==0?sp.right:j==1?sp.up:sp.forward;
                    double v=0;for(unsigned k=0;k<3;++k)v+=p[k]*axis[k];
                    lo[j]=(std::min)(lo[j],v);hi[j]=(std::max)(hi[j],v);
                }
            }
            for(unsigned j=0;j<3;++j){if(!std::isfinite(lo[j])||!std::isfinite(hi[j])||hi[j]<=lo[j]||hi[j]-lo[j]>10000)return fail("far sun bounds");lo[j]-=1;hi[j]+=1;}
            // Intermediate 128m receiver footprint, with scene-wide caster
            // depth. The wide fallback experiment remains selectable.
            if(!bvgWideSun){lo[0]=cx-64;hi[0]=cx+64;lo[1]=cy-64;hi[1]=cy+64;}
            sp.pages[0].minX=lo[0];sp.pages[0].maxX=hi[0];sp.pages[0].minY=lo[1];sp.pages[0].maxY=hi[1];sp.minDepth=lo[2];sp.maxDepth=hi[2];
            if(!horizon::DirectionalShadowPageMatrixV1(sp,0,matrix))return fail("far shadow matrix");
            for(unsigned i=0;i<16;++i)farShadowMatrix.values[i]=su.pad[i]=float(matrix[i]);
            su.pad[16]=float(.06/(sp.maxDepth-sp.minDepth));su.pad[17]=1.f;su.pad[18]=bvgCompactPlane?5.f:bvgRasterPlane?4.f:bvgFarPlaneNormalFallback?3.f:(bvgFarPlaneCoherent?2.f:(bvgFarPlane?1.f:0.f));su.pad[19]=float((bvgFarPlane?2.0:.12)/(sp.maxDepth-sp.minDepth));
            std::cout<<"far sun footprint "<<hi[0]-lo[0]<<" x "<<hi[1]-lo[1]<<" depth "<<hi[2]-lo[2]<<"\n";
        }
        shadowDesc.height=shadowSize;shadowDesc.width=shadowSize*(bvgFarSun?2u:1u);shadowDesc.format=TextureFormat::Depth32_Float;
        shadowDesc.usage=static_cast<uint16_t>(TextureUsage::DepthStencil)|static_cast<uint16_t>(TextureUsage::Sampled)|static_cast<uint16_t>(TextureUsage::CopySource);
        visibilityDesc.format=TextureFormat::RGBA8_Unorm;
        sunDepth=dev->CreateTexture(shadowDesc);visibility=dev->CreateTexture(visibilityDesc);
        visibilityRead=buffer(BufferUsage::CopyDestination,nullptr,uint64_t(pitch)*H,MemoryResidency::Readback);
        BufferDesc ud{};ud.usage=static_cast<uint16_t>(BufferUsage::Uniform);ud.sizeBytes=sizeof(su);ud.initialData=&su;
        ud.residency=MemoryResidency::HostVisible;ud.persistentMap=true;shadowUniform=dev->CreateBuffer(ud);
        auto sv=shader(ShaderStage::Vertex,horizon::shaders::kShadowPageVertexGlsl);
        auto mv=shader(ShaderStage::Pixel,sunVisibilitySource);
        PipelineDesc sh{};sh.vertexShader=sv;sh.renderTargetCount=0;sh.depthTest=true;sh.depthWrite=true;
        sh.depthFormat=TextureFormat::Depth32_Float;shadowPipe=dev->CreatePipeline(sh);
        GraphicsResourceBindingV1 mb[4]{};mb[0].binding=0;mb[1].binding=1;mb[2].binding=7;mb[2].kind=GraphicsResourceKindV1::UniformBuffer;mb[3].binding=2;
        GraphicsResourceLayoutV1 ml{1,mb,4};PipelineDesc mp{};mp.vertexShader=vf;mp.pixelShader=mv;
        mp.renderTargetFormats[0]=TextureFormat::RGBA8_Unorm;mp.depthFormat=TextureFormat::Depth32_Float;mp.depthTest=false;mp.depthWrite=false;mp.graphicsResourceLayoutV1=&ml;
        visibilityPipe=dev->CreatePipeline(mp);
        if(!sunDepth||!visibility||!visibilityRead||!shadowUniform||!shadowPipe||!visibilityPipe)return fail("shadow resources");
        auto sr=buffer(BufferUsage::CopyDestination,nullptr,uint64_t(shadowDesc.width)*shadowSize*4,MemoryResidency::Readback);
        auto cmd=dev->BeginCommandList();
        if(!sr||!cmd||!dev->TransitionTexture(cmd,sunDepth,TextureState::DepthAttachment)||
           !dev->BeginGpuTimestamp(cmd,GpuTimestampScope::SunShadow)||
           !dev->BeginDepthRegionPassV1(cmd,sunDepth,0,0,shadowSize,shadowSize))return fail("sun raster begin");
        dev->SetViewport(cmd,shadowSize,shadowSize);dev->SetPipeline(cmd,shadowPipe);
        unsigned draws=0,skippedMasks=0;
        for(const auto& item:items){
            const auto& a=*item.asset;if(a.masked){++skippedMasks;continue;}
            const auto wvp=math::Multiply(item.world,shadowMatrix);dev->SetPushConstants(cmd,wvp.values.data(),64);
            dev->BindVertexBuffer(cmd,a.vb,sizeof(MeshVertex));if(!dev->DrawIndexedRangeV1(cmd,a.ib,0,a.count))return fail("sun raster draw");++draws;
        }
        dev->EndRenderPass(cmd);
        if(bvgFarSun){
            if(!dev->BeginDepthRegionPassV1(cmd,sunDepth,shadowSize,0,shadowSize,shadowSize))return fail("far sun raster begin");
            dev->SetPipeline(cmd,shadowPipe);
            for(const auto& item:items){
                const auto& a=*item.asset;if(a.masked){++skippedMasks;continue;}
                const auto wvp=math::Multiply(item.world,farShadowMatrix);dev->SetPushConstants(cmd,wvp.values.data(),64);
                dev->BindVertexBuffer(cmd,a.vb,sizeof(MeshVertex));if(!dev->DrawIndexedRangeV1(cmd,a.ib,0,a.count))return fail("far sun raster draw");++draws;
            }
            dev->EndRenderPass(cmd);
        }
        if(!dev->EndGpuTimestamp(cmd,GpuTimestampScope::SunShadow)||!dev->TransitionTexture(cmd,sunDepth,TextureState::CopySource)||
           !dev->TransitionBuffer(cmd,sr,BufferState::CopyDestination)||!dev->CopyTextureToBuffer(cmd,sunDepth,sr,0,shadowDesc.width*4)||
           !dev->TransitionBuffer(cmd,sr,BufferState::HostRead)||!dev->TransitionTexture(cmd,sunDepth,TextureState::ShaderRead))return fail("sun raster capture");
        dev->EndCommandList(cmd);auto fence=dev->Submit(cmd);if(!fence||!dev->WaitForValue(fence))return fail("sun fence");
        std::vector<float> depths(size_t(shadowDesc.width)*shadowSize);
        if(!dev->ReadBuffer(sr,0,depths.data(),depths.size()*4))return fail("sun depth readback");
        std::ofstream sf(out/"shadow_depth.raw",std::ios::binary);sf.write(reinterpret_cast<const char*>(depths.data()),depths.size()*4);
        GpuTimestampResult ts[32]{};auto n=dev->CollectGpuTimestamps(ts,32);
        std::ofstream stats(out/"sun_raster.csv");stats<<"draws,skipped_masks,raster_ns\n";
        uint64_t ns=0;for(unsigned i=0;i<n;++i)if(ts[i].submissionSerial==fence&&ts[i].scope==GpuTimestampScope::SunShadow)ns=ts[i].durationNanoseconds;
        stats<<draws<<','<<skippedMasks<<','<<ns<<'\n';if(!ns||!sf||!stats)return fail("sun evidence");
        dev->Destroy(sr);
    }
    if(localShadows){
        horizon::PointShadowAtlasDescV1 ad;ad.columns=12;ad.rows=8;ad.maxPayloadBytes=32ull*1024*1024;
        if(bvgArea16){ad.faceTexels=512;ad.guardTexels=4;ad.maxPayloadBytes=128ull*1024*1024;}
        const unsigned areaOrder=bvgArea16?4u:(bvgAreaLights?2u:1u),areaSamples=areaOrder*areaOrder;
        horizon::PointShadowAtlasLayoutV1 atlas;
        if(!horizon::BuildPointShadowAtlasLayoutV1(ad,atlas))return fail("point atlas layout");
        pointDesc=shadowDesc;pointDesc.width=atlas.width;pointDesc.height=atlas.height;
        pointDepth=dev->CreateTexture(pointDesc);if(!pointDepth)return fail("point atlas texture");
        std::vector<horizon::ShadowCasterV1> casters;
        for(unsigned i=0;i<items.size();++i){
            const auto& it=items[i];if(it.asset->masked)continue;
            horizon::ShadowCasterV1 c;c.id=i+1;c.contentRevision=1;
            for(unsigned k=0;k<3;++k){
                c.bounds.min[k]=it.asset->bounds.min[k]*it.world.at(k,k)+it.world.at(3,k)-.001f;
                c.bounds.max[k]=it.asset->bounds.max[k]*it.world.at(k,k)+it.world.at(3,k)+.001f;
            }
            casters.push_back(c);
        }
        auto cmd=dev->BeginCommandList();
        if(!cmd||!dev->TransitionTexture(cmd,pointDepth,TextureState::DepthAttachment)||
            !dev->BeginGpuTimestamp(cmd,GpuTimestampScope::PointShadow))return fail("point begin");
        unsigned draws=0;
        for(unsigned i=0;i<lights;++i)for(unsigned sample=0;sample<areaSamples;++sample){
            const auto& pr=records[2*i];
            horizon::PointShadowDescV1 pd;pd.lightId=i+1;pd.position={pr[0],pr[1],pr[2]};pd.radius=pr[3];pd.nearPlane=.1f;
            if(bvgAreaLights){
                pd.faceTexels=128;pd.guardTexels=1;pd.radius+=.65f;
                constexpr float gauss=.57735026919f;
                constexpr float nodes[4]={-.8611363116f,-.3399810436f,.3399810436f,.8611363116f};
                pd.position[0]+=(bvgArea16?nodes[sample&3u]:((sample&1u)?gauss:-gauss))*camera.padding[33];
                pd.position[1]+=camera.padding[35];
                pd.position[2]+=(bvgArea16?nodes[sample>>2u]:((sample&2u)?gauss:-gauss))*camera.padding[34];
            }
            horizon::PointShadowPlanV1 plan;if(!horizon::BuildPointShadowPlanV1(pd,casters,plan))return fail("point plan");
            for(unsigned f=0;f<6;++f){
                horizon::PointShadowTileV1 t;
                if(!horizon::PointShadowAtlasTileV1(atlas,i*6+f,t))return fail("point tile");
                if(bvgAreaLights){t.extent/=areaOrder;t.x+=(sample%areaOrder)*t.extent;t.y+=(sample/areaOrder)*t.extent;}
                if(!dev->BeginDepthRegionPassV1(cmd,pointDepth,t.x,t.y,t.extent,t.extent))return fail("point tile");
                std::array<double,16> matrix{};if(!horizon::PointShadowFaceMatrixV1(pd,f,matrix))return fail("point matrix");
                math::Mat4 m{};for(unsigned k=0;k<16;++k)m.values[k]=float(matrix[k]);
                dev->SetPipeline(cmd,shadowPipe);
                for(auto index:horizon::PointShadowFaceCastersV1(plan,f)){
                    const auto& it=items[plan.casters[index].id-1];const auto& a=*it.asset;
                    const auto wvp=math::Multiply(it.world,m);dev->SetPushConstants(cmd,wvp.values.data(),64);
                    dev->BindVertexBuffer(cmd,a.vb,sizeof(MeshVertex));if(!dev->DrawIndexedRangeV1(cmd,a.ib,0,a.count))return fail("point draw");++draws;
                }
                dev->EndRenderPass(cmd);
            }
        }
        const unsigned pointPitch=(atlas.width*4+255)&~255u;
        auto pointRead=buffer(BufferUsage::CopyDestination,nullptr,uint64_t(pointPitch)*atlas.height,MemoryResidency::Readback);
        if(!pointRead||!dev->EndGpuTimestamp(cmd,GpuTimestampScope::PointShadow)||
            !dev->TransitionTexture(cmd,pointDepth,TextureState::CopySource)||
            !dev->TransitionBuffer(cmd,pointRead,BufferState::CopyDestination)||
            !dev->CopyTextureToBuffer(cmd,pointDepth,pointRead,0,pointPitch)||
            !dev->TransitionBuffer(cmd,pointRead,BufferState::HostRead)||
            !dev->TransitionTexture(cmd,pointDepth,TextureState::ShaderRead))return fail("point finish");
        dev->EndCommandList(cmd);const auto fence=dev->Submit(cmd);if(!fence||!dev->WaitForValue(fence))return fail("point fence");
        std::vector<unsigned char> pointData(size_t(pointPitch)*atlas.height);
        if(!dev->ReadBuffer(pointRead,0,pointData.data(),pointData.size()))return fail("point readback");
        std::ofstream pf(out/"point_depth.raw",std::ios::binary);
        for(unsigned y=0;y<atlas.height;++y)pf.write(reinterpret_cast<const char*>(pointData.data()+size_t(y)*pointPitch),atlas.width*4ull);
        if(!pf)return fail("point depth capture");
        dev->Destroy(pointRead);
        GpuTimestampResult ts[32]{};auto n=dev->CollectGpuTimestamps(ts,32);
        uint64_t ns=0;for(unsigned i=0;i<n;++i)if(ts[i].submissionSerial==fence&&ts[i].scope==GpuTimestampScope::PointShadow)ns=ts[i].durationNanoseconds;
        std::ofstream f(out/"point_raster.csv");f<<"lights,faces,draws,atlas_bytes,raster_ns,area_samples,sample_tile_extent\n"<<lights<<','<<lights*6*areaSamples<<','<<draws<<','<<atlas.payloadBytes<<','<<ns<<','<<areaSamples<<','<<atlas.tileExtent/areaOrder<<'\n';
        if(!f||!ns)return fail("point evidence");
    }
    TextureDesc emissionDesc=desc[0];emissionDesc.format=TextureFormat::RGBA16_Float;
    TextureHandle emissionTarget{},emissionDepth{},rasterPlaneTarget{};BufferHandle emissionRead{},rasterPlaneRead{};
    TextureDesc rasterPlaneDesc=hdr;
    if(bvgCompactPlane)rasterPlaneDesc.format=TextureFormat::RGBA16_Float;
    const unsigned rasterPlanePitch=bvgCompactPlane?pitchN:pitchHdr;
    if(bvgRasterPlane){rasterPlaneTarget=dev->CreateTexture(rasterPlaneDesc);rasterPlaneRead=buffer(BufferUsage::CopyDestination,nullptr,uint64_t(rasterPlanePitch)*H,MemoryResidency::Readback);if(!rasterPlaneTarget||!rasterPlaneRead)return fail("raster plane resources");}
    if(emissive){
        emissionTarget=dev->CreateTexture(emissionDesc);if(!bvgFused)emissionDepth=dev->CreateTexture(desc[2]);
        emissionRead=buffer(BufferUsage::CopyDestination,nullptr,uint64_t(pitchN)*H,MemoryResidency::Readback);
        if(!emissionTarget||(!bvgFused&&!emissionDepth)||!emissionRead)return fail("emission resources");
    }
    const unsigned MW=W/2,MH=H/2;
    float planeX=0,planeSide=0;
    TextureDesc mirrorHdr=hdr,mirrorDepthDesc=desc[2];mirrorHdr.width=mirrorDepthDesc.width=MW;mirrorHdr.height=mirrorDepthDesc.height=MH;
    TextureHandle mirrorTarget{},mirrorDepth{};BufferHandle mirrorUniform{},mirrorRead{};
    CameraLights mirrorCamera{};
    BufferHandle skyVb{},skyIb{};PipelineHandle skyPipe{};unsigned skyIndexCount=0;
    if(glassPlanar){
        // Station window planes selected by visible pane centers, not a hardcoded X.
        const auto v=math::LookAtRH(eye,target,{0,1,0});
        const auto pr=math::PerspectiveFovRH(fov*.01745329252f,float(W)/H,nearPlane,100000);
        std::map<int,unsigned> scores;
        for(const auto& it:glassItems){
            const auto& a=*it.asset;if(!a.windowPane||a.bounds.max[0]-a.bounds.min[0]>.002f)continue;
            float q[3]{};
            for(unsigned k=0;k<3;++k)q[k]=(a.bounds.min[k]+a.bounds.max[k])*.5f*it.world.at(k,k)+it.world.at(3,k);
            const float dx[]={q[0]-eye.x,q[1]-eye.y,q[2]-eye.z};float x=0,y=0,z=0;
            for(unsigned k=0;k<3;++k){x+=dx[k]*v.at(k,0);y+=dx[k]*v.at(k,1);z-=dx[k]*v.at(k,2);}
            if(z>nearPlane&&std::abs(x*pr.at(0,0))<z*1.1f&&std::abs(y*pr.at(1,1))<z*1.1f)++scores[int(std::lround(q[0]*1000))];
        }
        unsigned best=0;for(auto [k,v]:scores)if(v>best){best=v;planeX=float(k)*.001f;}
        if(!best||std::abs(eye.x-planeX)<.1f)return fail("no visible planar window group");
        planeSide=eye.x<planeX?-1.f:1.f;
        camera.padding[0]=planeX;camera.padding[1]=planeSide;
        mirrorTarget=dev->CreateTexture(mirrorHdr);mirrorDepth=dev->CreateTexture(mirrorDepthDesc);
        BufferDesc md=cameraDesc;md.initialData=&mirrorCamera;mirrorUniform=dev->CreateBuffer(md);
        mirrorRead=buffer(BufferUsage::CopyDestination,nullptr,uint64_t((MW*16+255)&~255u)*MH,MemoryResidency::Readback);
        if(!mirrorTarget||!mirrorDepth||!mirrorUniform||!mirrorRead)return fail("planar resources");
        if(bvgRepair){
            // A static world-space angular patch at 1km, with a 20% border
            // for the capture camera path. Atmospheric transfer samples
            // are generated by the existing independent CPU sky evaluator.
            constexpr unsigned NX=32,NY=16;
            auto e=eye,t=target;e.x=2*planeX-e.x;t.x=2*planeX-t.x;
            const auto view=math::LookAtRH(e,t,{0,1,0});
            const auto proj=math::PerspectiveFovRH(fov*.01745329252f,float(W)/H,nearPlane,100000);
            std::vector<MeshVertex> verts((NX+1)*(NY+1));std::vector<horizon::Float3> dirs(verts.size()),colors(verts.size());
            std::vector<unsigned> inds;inds.reserve(NX*NY*6);
            const float pos[]={e.x,e.y,e.z};
            for(unsigned y=0;y<=NY;++y)for(unsigned x=0;x<=NX;++x){
                auto i=y*(NX+1)+x;float sx=(2.f*x/NX-1.f)*1.2f,sy=(2.f*y/NY-1.f)*1.2f;
                float norm=0;
                for(unsigned k=0;k<3;++k){const float d=-view.at(k,2)+sx*view.at(k,0)/proj.at(0,0)+sy*view.at(k,1)/proj.at(1,1);
                    dirs[i][k]=d;norm+=d*d;verts[i].position[k]=pos[k]+1000.f*d;}
                for(float& d:dirs[i])d/=std::sqrt(norm);
            }
            horizon::AtmosphereSettingsV1 atmosphere{};
            if(!horizon::EvaluateAtmosphereSkyBatchLutV1(atmosphere,{0,atmosphere.planetRadiusMeters+40.f,0},sun,dirs,colors))return fail("reflected sky batch");
            for(unsigned i=0;i<verts.size();++i)for(unsigned k=0;k<3;++k){
                const float value=colors[i][k]*skySun.directional.color[k]*skySun.directional.illuminanceLux;
                if(!std::isfinite(value)||value<0)return fail("reflected sky radiance");
                verts[i].color[k]=value;
            }
            for(unsigned y=0;y<NY;++y)for(unsigned x=0;x<NX;++x){unsigned i=y*(NX+1)+x;for(auto j:{i,i+1,i+NX+1,i+1,i+NX+2,i+NX+1})inds.push_back(j);}
            skyVb=buffer(BufferUsage::Vertex,verts.data(),verts.size()*sizeof(MeshVertex));skyIb=buffer(BufferUsage::Index,inds.data(),inds.size()*sizeof(unsigned));
            skyIndexCount=static_cast<unsigned>(inds.size());
            PipelineDesc sp{};sp.vertexShader=vf;sp.pixelShader=shader(ShaderStage::Pixel,skyColorPixel);
            sp.renderTargetFormats[0]=TextureFormat::RGBA32_Float;sp.depthFormat=TextureFormat::Depth32_Float;sp.depthTest=false;sp.depthWrite=false;sp.colorWriteMaskV1=0x7;
            skyPipe=dev->CreatePipeline(sp);if(!skyVb||!skyIb||!skyPipe)return fail("reflected sky resources");
        }
        std::cout<<"planar_x="<<planeX<<" side="<<planeSide<<" pane_centers="<<best<<" reflection_resolution="<<MW<<"x"<<MH<<"\n";
    }
    TextureHandle glassTint{},glassNormal{},glassDepth{},glassOutput{};
    BufferHandle glassRead[4]{};PipelineHandle glassResolve{};
    if(glass){
        glassTint=dev->CreateTexture(desc[1]);glassNormal=dev->CreateTexture(desc[1]);glassDepth=dev->CreateTexture(desc[2]);glassOutput=dev->CreateTexture(hdr);
        glassRead[0]=buffer(BufferUsage::CopyDestination,nullptr,uint64_t(pitchN)*H,MemoryResidency::Readback);
        glassRead[1]=buffer(BufferUsage::CopyDestination,nullptr,uint64_t(pitchN)*H,MemoryResidency::Readback);
        glassRead[2]=buffer(BufferUsage::CopyDestination,nullptr,uint64_t(pitch)*H,MemoryResidency::Readback);
        glassRead[3]=buffer(BufferUsage::CopyDestination,nullptr,uint64_t(pitchHdr)*H,MemoryResidency::Readback);
        GraphicsResourceBindingV1 gb[6]{};const unsigned n=glassPlanar?5:4;for(unsigned i=0;i<n;++i)gb[i].binding=i;gb[n].binding=7;gb[n].kind=GraphicsResourceKindV1::UniformBuffer;
        GraphicsResourceLayoutV1 gl{1,gb,n+1};PipelineDesc gp{};gp.vertexShader=vf;gp.pixelShader=shader(ShaderStage::Pixel,glassPlanar?planarResolveSource:glassResolveSource);
        gp.renderTargetFormats[0]=TextureFormat::RGBA32_Float;gp.depthFormat=TextureFormat::Depth32_Float;gp.depthTest=false;gp.depthWrite=false;gp.graphicsResourceLayoutV1=&gl;
        glassResolve=dev->CreatePipeline(gp);
        if(!glassTint||!glassNormal||!glassDepth||!glassOutput||!glassResolve||std::any_of(std::begin(glassRead),std::end(glassRead),[](auto h){return !h;}))return fail("glass targets");
        std::cout<<"glass_draws="<<glassItems.size()<<"\n";
    }
    TextureDesc displayDesc=desc[0];TextureHandle display{};PipelineHandle displayPipe{};BufferHandle displayRead{},displayVb{};
    if(filmic){
        display=dev->CreateTexture(displayDesc);
        displayRead=buffer(BufferUsage::CopyDestination,nullptr,uint64_t(pitch)*H,MemoryResidency::Readback);
        MeshVertex toneTri[3];std::copy_n(full,3,toneTri);for(auto& v:toneTri)v.color[0]=bvgRepair?.12f:.18f;
        displayVb=buffer(BufferUsage::Vertex,toneTri,sizeof(toneTri));
        PipelineDesc post{};post.vertexShader=vf;post.pixelShader=shader(ShaderStage::Pixel,horizon::shaders::kHdrSceneFilmicPixelGlsl);
        post.renderTargetFormats[0]=TextureFormat::RGBA8_Unorm;post.depthFormat=TextureFormat::Depth32_Float;
        post.depthTest=false;post.depthWrite=false;post.sampledColorTextureV1=true;
        displayPipe=dev->CreatePipeline(post);
        if(!display||!displayRead||!displayVb||!displayPipe)return fail("filmic output resources");
    }
    std::array<uint64_t,4> rejectedDraws{},rejectedTriangles{};
    auto drawScene=[&](CommandListHandle cmd,const math::Mat4& vp,bool gbuffer,bool mirror=false,bool prepass=false){
        dev->SetViewport(cmd,mirror?MW:W,mirror?MH:H);
        for(const auto& item:items){const auto& a=*item.asset;
            if(mirror&&bvgFastPlanar){
                const float bound=(planeSide>0?a.bounds.max[0]:a.bounds.min[0])*item.world.at(0,0)+item.world.at(3,0);
                if(planeSide*(bound-planeX)<.009f)continue;
            }
            const auto wvp=math::Multiply(item.world,vp);
            if(bvgFrustum&&math::BvgBoxOutsideFrustum(a.bounds.min.data(),a.bounds.max.data(),wvp)){
                unsigned pass=mirror?2:gbuffer?0:1;++rejectedDraws[pass];rejectedTriangles[pass]+=a.count/3;continue;
            }
            dev->SetPipeline(cmd,mirror?(prepass?a.planarDepthPipe:a.planarPipe):gbuffer?a.gbuffer:a.forward);
            dev->SetPushConstants(cmd,wvp.values.data(),64);
            if(a.mapped){horizon::GpuTangentFrameV1 t{};if(!horizon::PackTangentFrameV1(item.world,t)||!dev->SetTangentFrameV1(cmd,&t,sizeof(t))||!dev->BindTangentBufferV1(cmd,a.tangent,sizeof(MeshTangent)))return false;}
            else{horizon::GpuNormalMatrixV1 n{};if(!horizon::PackNormalMatrixV1(item.world,n)||!dev->SetNormalMatrixV1(cmd,&n,sizeof(n)))return false;}
            if(!dev->BindNormalBuffer(cmd,a.nb,sizeof(MeshNormal))||!dev->BindTexcoordBufferV1(cmd,a.uv,sizeof(MeshTexcoord))||
               !dev->BindGraphicsTexture2DV1(cmd,3,a.base)||!dev->BindGraphicsTexture2DV1(cmd,4,a.mr)||
               !dev->BindGraphicsUniformBufferV1(cmd,5,a.params)||(a.mapped&&!dev->BindGraphicsTexture2DV1(cmd,6,a.normal))||
               (!gbuffer&&!dev->BindGraphicsUniformBufferV1(cmd,7,mirror?mirrorUniform:cameraBuffer)))return false;
            if(gbuffer&&bvgFused&&!dev->BindGraphicsTexture2DV1(cmd,8,a.emission))return false;
            if(mirror&&gi&&(!dev->BindGraphicsTexture2DV1(cmd,8,a.emission)||
                !dev->BindGraphicsTexture2DV1(cmd,10,sunDepth)||!dev->BindGraphicsTexture2DV1(cmd,11,pointDepth)||
                !dev->BindGraphicsStorageBufferV1(cmd,13,giBuffer)||!dev->BindGraphicsUniformBufferV1(cmd,14,shadowUniform)))return false;
            dev->BindVertexBuffer(cmd,a.vb,sizeof(MeshVertex));if(!dev->DrawIndexedRangeV1(cmd,a.ib,0,a.count))return false;
        }return true;
    };
    std::ofstream csv(out/"timing.csv");csv<<"frame,forward_first,geometry_ns,resolve_ns,forward_ns,geometry_cpu_ns,resolve_cpu_ns,forward_cpu_ns\n";
    std::ofstream tileStats(out/"tiles.csv");tileStats<<"frame,build_ns,tile_count,candidate_count,all_light_count\n";
    std::ofstream clusterStats(out/"clusters.csv");clusterStats<<"frame,build_ns,create_ns,words,mode,refs\n";
    std::ofstream axisStats(out/"axis.csv");axisStats<<"frame,assign_ns,grid_bytes,view_bytes\n";
    BufferHandle persistentGrid{},persistentView{};
    std::vector<uint32_t> fixedHeader;
    uint64_t fixedViewBytes=0;
    unsigned axisAllocations=0,axisReuses=0;
    std::ofstream resourceStats(out/"resources.csv");resourceStats<<"frame,axis_allocations,axis_reuses,view_upload_bytes\n";
    std::ofstream emissionStats(out/"emission.csv");emissionStats<<"frame,raster_ns,mode\n";
    std::ofstream shadowStats(out/"visibility.csv");shadowStats<<"frame,visibility_ns\n";
    std::ofstream glassStats(out/"glass.csv");glassStats<<"frame,raster_ns,resolve_ns,planar_ns\n";
    std::ofstream copyStats(out/"readback.csv");copyStats<<"frame,mode,copy_bytes,gpu_ns,submit_wait_cpu_ns\n";
    std::ofstream displayStats(out/"display.csv");displayStats<<"frame,filmic_ns\n";
    std::ofstream cullingStats(out/"frustum.csv");cullingStats<<"frame,main_draws,forward_draws,reflection_draws,emission_draws,main_triangles,forward_triangles,reflection_triangles,emission_triangles\n";
    std::ofstream frameTiming(out/"frame_timing.csv");frameTiming<<"frame,gpu_ns,record_cpu_ns,submit_wait_cpu_ns,submit_epoch_ns,complete_epoch_ns\n";
    constexpr unsigned frames=80;
    // Precommit bounded host storage before timing starts. Only diagnostic
    // file writes move after the render loop; GPU copies and fences are unchanged.
    struct HostCapture {fs::path path;size_t offset,bytes;};
    std::vector<HostCapture> hostCaptures;
    std::vector<unsigned char> hostStage;
    size_t hostCursor=0;
    if(bvgStageHost){
        const uint64_t common=uint64_t(pitchHdr+2*pitch)*H+sizeof(CameraLights);
        const uint64_t motionBytes=common+uint64_t(pitchN+pitch)*H;
        const uint64_t size=(bvgTemporal?8*common:0)+(bvgMotion?8*motionBytes:0);
        if(!size||size>1536ull*1024*1024)return fail("host stage size");
        hostStage.resize(static_cast<size_t>(size));hostCaptures.reserve(96);
    }
    std::ofstream hostStats(out/"host_capture.csv");hostStats<<"frame,bytes,host_read_write_ns\n";
    if(bvgTemporal)fs::create_directories(out/"temporal");
    if(bvgMotion)fs::create_directories(out/"motion");
    for(unsigned frame=0;frame<frames;++frame){
        rejectedDraws.fill(0);rejectedTriangles.fill(0);
        const bool repeat=bvgTemporal&&frame>=72;
        const bool motionCapture=bvgMotion&&frame>=64&&frame<72;
        const unsigned poseFrame=repeat?frames-1:frame;
        auto pos=eye;pos.x+=.10f*std::sin(float(poseFrame)*.35f);pos.z+=.08f*std::sin(float(poseFrame)*.25f);
        const auto view=math::LookAtRH(pos,target,{0,1,0});
        const auto proj=math::PerspectiveFovRH(fov*.01745329252f,float(W)/H,nearPlane,100000);
        camera.eye[0]=pos.x;camera.eye[1]=pos.y;camera.eye[2]=pos.z;
        for(unsigned i=0;i<3;++i){
            camera.right[i]=view.at(i,0)/proj.at(0,0);
            camera.up[i]=-view.at(i,1)/proj.at(1,1);
            camera.forward[i]=-view.at(i,2);
        }
        camera.projection[0]=-proj.at(2,2);camera.projection[1]=proj.at(3,2);
        camera.projection[2]=1.f/W;camera.projection[3]=1.f/H;
        if(moving&&lights){
            for(unsigned i=0;i<lights;++i){
                auto& pr=records[2*i];auto& ci=records[2*i+1];
                pr=originalRecords[2*i];ci=originalRecords[2*i+1];
                pr[0]+=(frame>=40?2.f:-1.f)*std::sin(float(i+1)*.31f);
                pr[2]+=.35f*std::sin(float(frame)*.17f+float(i));
                if((i+frame/10)%7==0)ci[3]=0;
                if(i<16){std::copy(pr.begin(),pr.end(),camera.lights[2*i]);
                         std::copy(ci.begin(),ci.end(),camera.lights[2*i+1]);}
            }
            if(!dev->UpdateBuffer(recordBuffer,0,records.data(),records.size()*sizeof(records[0])))return fail("moving records upload");
        }
        if(tiled){
            const auto begin=std::chrono::steady_clock::now();
            tileUniform.camera=camera;
            if(!tileUniform.tiles.build(W,H,camera.eye,camera.right,camera.up,camera.forward,camera.projection,camera.lights,lights))return fail("tile cull");
            const auto elapsed=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-begin).count();
            unsigned total=0,nt=((W+31)/32)*((H+31)/32);
            for(unsigned i=0;i<nt;++i){auto mask=tileUniform.tiles.masks[i];while(mask){mask&=mask-1;++total;}}
            tileStats<<frame<<','<<elapsed<<','<<nt<<','<<total<<','<<nt*lights<<'\n';
            if(!dev->UpdateBuffer(cameraBuffer,0,&tileUniform,sizeof(tileUniform)))return fail("update tiles");
            if(frame+1==frames){std::ofstream f(out/"tile_masks.raw",std::ios::binary);f.write(reinterpret_cast<const char*>(tileUniform.tiles.masks.data()),sizeof(tileUniform.tiles.masks));if(!f)return fail("tile capture");}
        }else if(!dev->UpdateBuffer(cameraBuffer,0,&camera,sizeof(camera)))return fail("update camera");
        BufferHandle gridBuffer{},viewBuffer{},axisRead{};
        uint32_t axisWords=0,axisDispatch=0;
        uint64_t viewBytes=0;
        if(clustered){
            const auto start=std::chrono::steady_clock::now();
            horizon::LightClusterDescV1 d{};d.tilesX=(W+31)/32;d.tilesY=(H+31)/32;d.slices=24;
            d.nearZ=nearPlane;d.farZ=200;d.tanHalfX=1.f/proj.at(0,0);d.tanHalfY=1.f/proj.at(1,1);
            std::vector<horizon::LocalLightV1> ls(lights);
            for(unsigned i=0;i<lights;++i){
                auto& light=ls[i];const auto& pr=records[2*i];const auto& ci=records[2*i+1];
                double delta[3]={double(pr[0])-pos.x,double(pr[1])-pos.y,double(pr[2])-pos.z};
                double scale=1;
                for(unsigned j=0;j<3;++j)scale+=std::abs(delta[j])+std::abs(double(pr[j]));
                for(unsigned j=0;j<3;++j){
                    light.position[0]+=float(delta[j]*view.at(j,0));
                    light.position[1]-=float(delta[j]*view.at(j,1));
                    light.position[2]-=float(delta[j]*view.at(j,2));
                }
                light.radius=float(double(pr[3])+.02+scale*.0001);
                light.color={ci[0],ci[1],ci[2]};light.intensityCandela=ci[3];
            }
            horizon::DeferredLightListsV1 table;
            std::vector<uint32_t> packedView;
            if(gpuAxis&&lights){
                if(!horizon::BuildLightAxisLayoutV1(d,lights,1,table.words,axisWords))return fail("axis layout");
                axisDispatch=(axisWords-uint32_t(table.words.size())+63)/64;
                if(!persistentGrid){
                    fixedHeader=table.words;
                    table.words.resize(axisWords,0);
                }else if(table.words!=fixedHeader)return fail("persistent axis header changed");
                packedView.reserve(lights*16);
                for(const auto& l:ls){
                    for(float v:l.position)packedView.push_back(std::bit_cast<uint32_t>(v));
                    packedView.push_back(std::bit_cast<uint32_t>(l.radius));
                    for(float v:l.color)packedView.push_back(std::bit_cast<uint32_t>(v));
                    packedView.push_back(std::bit_cast<uint32_t>(l.intensityCandela));
                    packedView.resize(packedView.size()+8,0);
                }
                viewBytes=packedView.size()*4ull;
            }else if(!table.Build(d,ls,allLights?10u:horizon::DeferredLightListsV1::maxWords))return fail("cluster build");
            const auto end=std::chrono::steady_clock::now();
            BufferDesc bd{};bd.usage=static_cast<uint16_t>(BufferUsage::StorageReadOnly)|static_cast<uint16_t>(BufferUsage::CopyDestination);
            if(axisDispatch)bd.usage|=static_cast<uint16_t>(BufferUsage::Storage)|static_cast<uint16_t>(BufferUsage::CopySource);
            bd.sizeBytes=table.words.size()*4ull;bd.initialData=table.words.data();bd.residency=MemoryResidency::DeviceLocal;
            if(axisDispatch){
                if(!persistentGrid){
                    persistentGrid=dev->CreateBuffer(bd);
                    BufferDesc vd{};vd.usage=static_cast<uint16_t>(BufferUsage::StorageReadOnly)|static_cast<uint16_t>(BufferUsage::CopyDestination);
                    vd.sizeBytes=viewBytes;vd.initialData=packedView.data();vd.residency=MemoryResidency::DeviceLocal;
                    persistentView=dev->CreateBuffer(vd);fixedViewBytes=viewBytes;
                    if(!persistentGrid||!persistentView)return fail("persistent axis resources");
                    axisAllocations+=2;
                }else{
                    if(viewBytes!=fixedViewBytes||!dev->UpdateBuffer(persistentView,0,packedView.data(),viewBytes))return fail("persistent view update");
                    ++axisReuses;
                }
                gridBuffer=persistentGrid;viewBuffer=persistentView;
            }else{
                gridBuffer=dev->CreateBuffer(bd);if(!gridBuffer)return fail("cluster buffer");
            }
            if(axisDispatch){
                if(frame+1==frames){
                    axisRead=buffer(BufferUsage::CopyDestination,nullptr,axisWords*4ull,MemoryResidency::Readback);
                    if(!axisRead)return fail("axis read buffer");
                }
            }
            const auto createEnd=std::chrono::steady_clock::now();
            clusterStats<<frame<<','<<std::chrono::duration_cast<std::chrono::nanoseconds>(end-start).count()<<','
                <<std::chrono::duration_cast<std::chrono::nanoseconds>(createEnd-end).count()<<','<<(axisDispatch?axisWords:table.words.size())<<','<<(axisDispatch?2u:table.words[1])<<','<<(axisDispatch?0u:table.words[8])<<'\n';
            if(frame+1==frames){
                std::ofstream f(out/"cluster_words.raw",std::ios::binary);
                if(!axisDispatch)f.write(reinterpret_cast<const char*>(table.words.data()),table.words.size()*4);
                std::ofstream lr(out/"light_records.raw",std::ios::binary);
                lr.write(reinterpret_cast<const char*>(records.data()),records.size()*sizeof(records[0]));
                if(!f||!lr)return fail("cluster evidence");
            }
        }
        if(sunMask){
            std::memcpy(su.camera,&camera,sizeof(su.camera));
            if(!dev->UpdateBuffer(shadowUniform,0,&su,sizeof(su)))return fail("shadow camera");
            if(frame+1==frames){std::ofstream f(out/"shadow_uniform.raw",std::ios::binary);f.write(reinterpret_cast<const char*>(&su),sizeof(su));if(!f)return fail("shadow uniform capture");}
        }
        math::Mat4 mirrorVP{};
        if(glassPlanar){
            auto e=pos,t=target;e.x=2*planeX-e.x;t.x=2*planeX-t.x;
            const auto mv=math::LookAtRH(e,t,{0,1,0});
            mirrorCamera=camera;mirrorCamera.eye[0]=e.x;
            for(unsigned i=0;i<3;++i){mirrorCamera.right[i]=mv.at(i,0)/proj.at(0,0);mirrorCamera.up[i]=-mv.at(i,1)/proj.at(1,1);mirrorCamera.forward[i]=-mv.at(i,2);}
            mirrorCamera.projection[2]=1.f/MW;mirrorCamera.projection[3]=1.f/MH;
            if(!dev->UpdateBuffer(mirrorUniform,0,&mirrorCamera,sizeof(mirrorCamera)))return fail("mirror camera");
            mirrorVP=math::Multiply(mv,proj);for(int i=0;i<4;++i)mirrorVP.at(i,1)=-mirrorVP.at(i,1);
        }
        auto vp=math::Multiply(view,proj);
        if(frame+1==frames){std::ofstream f(out/"camera.raw",std::ios::binary);f.write(reinterpret_cast<const char*>(&camera),sizeof(camera));if(!f)return fail("camera record");}
        for(int i=0;i<4;++i)vp.at(i,1)=-vp.at(i,1);
        GeometryBufferV1::Handles h{};if(!gb.Acquire(h,err))return fail("lease");
        FrameGraph graph;FrameGraphResource r[7];
        for(unsigned i=0;i<7;++i){FrameGraphResourceDesc d{};d.texture=i==3||i==5?hdr:desc[i<3?i:2];d.transient=i<3;r[i]=graph.CreateResource("plane"+std::to_string(i),d);}
        const bool runForward=!bvgDiagnosticForwardFinal||!bvgLeanReadback||frame+1==frames;
        const bool forwardFirst=runForward&&(frame&1u)!=0;
        FrameGraphPass fwd{};
        auto addForward=[&](){return graph.AddPass("forward",{{r[5],FrameGraphUsage::ColorAttachmentWrite},{r[6],FrameGraphUsage::DepthAttachmentWrite}});};
        if(forwardFirst)fwd=addForward();
        FrameGraphResource er{},ed{},rp{};FrameGraphPass ep{};
        std::vector<FrameGraphUse> geometryUses={{r[0],FrameGraphUsage::ColorAttachmentWrite},{r[1],FrameGraphUsage::ColorAttachmentWrite},{r[2],FrameGraphUsage::DepthAttachmentWrite}};
        if(bvgFused){FrameGraphResourceDesc d{};d.texture=emissionDesc;d.transient=false;er=graph.CreateResource("fused emission",d);geometryUses.push_back({er,FrameGraphUsage::ColorAttachmentWrite});}
        if(bvgRasterPlane){FrameGraphResourceDesc d{};d.texture=rasterPlaneDesc;d.transient=false;rp=graph.CreateResource("raster plane",d);geometryUses.push_back({rp,FrameGraphUsage::ColorAttachmentWrite});}
        const auto geo=graph.AddPass("geometry",geometryUses);
        FrameGraphResource sm{},vis{};FrameGraphPass visibilityPass{};
        if(sunMask){
            FrameGraphResourceDesc sd{};sd.texture=shadowDesc;sd.imported=true;sd.transient=false;sd.hasInitialUsage=true;sd.initialUsage=FrameGraphUsage::ShaderRead;
            sm=graph.CreateResource("static sun depth",sd);sd={};sd.texture=visibilityDesc;sd.transient=false;
            vis=graph.CreateResource("sun visibility",sd);
            std::vector<FrameGraphUse> vu={{r[1],FrameGraphUsage::ShaderRead},{r[2],FrameGraphUsage::ShaderRead},{sm,FrameGraphUsage::ShaderRead},{vis,FrameGraphUsage::ColorAttachmentWrite},{r[4],FrameGraphUsage::DepthAttachmentWrite}};if(bvgRasterPlane)vu.push_back({rp,FrameGraphUsage::ShaderRead});visibilityPass=graph.AddPass("sun visibility",vu);
        }
        std::vector<FrameGraphUse> uses={{r[0],FrameGraphUsage::ShaderRead},{r[1],FrameGraphUsage::ShaderRead},{r[2],FrameGraphUsage::ShaderRead},{r[3],FrameGraphUsage::ColorAttachmentWrite},{r[4],FrameGraphUsage::DepthAttachmentWrite}};
        if(sunMask)uses.push_back({vis,FrameGraphUsage::ShaderRead});
        FrameGraphResource pointResource{};
        if(localShadows){FrameGraphResourceDesc pd{};pd.texture=pointDesc;pd.imported=true;pd.transient=false;pd.hasInitialUsage=true;pd.initialUsage=FrameGraphUsage::ShaderRead;pointResource=graph.CreateResource("static point atlas",pd);uses.push_back({pointResource,FrameGraphUsage::ShaderRead});}
        if(emissive&&!bvgFused){
            FrameGraphResourceDesc d{};d.texture=emissionDesc;d.transient=false;er=graph.CreateResource("emission",d);
            d.texture=desc[2];ed=graph.CreateResource("emission depth",d);
            ep=graph.AddPass("emission raster",{{er,FrameGraphUsage::ColorAttachmentWrite},{ed,FrameGraphUsage::DepthAttachmentWrite}});
        }
        if(emissive)uses.push_back({er,FrameGraphUsage::ShaderRead});
        if(bvgLocalMetric||bvgOrientedCharts)uses.push_back({rp,FrameGraphUsage::ShaderRead});
        FrameGraphResource qp{},qn{};FrameGraphPass qpre{},qcompute{};
        if(bvgLiveFused){qcompute=graph.AddPass("GI queue fused compute",{{r[0],FrameGraphUsage::ShaderRead},{r[1],FrameGraphUsage::ShaderRead},{r[2],FrameGraphUsage::ShaderRead},{rp,FrameGraphUsage::ShaderRead}});}
        else if(bvgLiveQueue){
            FrameGraphResourceDesc qd{};qd.texture=hdr;qd.transient=false;
            qp=graph.CreateResource("GI queue positions",qd);qn=graph.CreateResource("GI queue normals",qd);
            std::vector<FrameGraphUse> qu={{r[0],FrameGraphUsage::ShaderRead},{r[1],FrameGraphUsage::ShaderRead},{r[2],FrameGraphUsage::ShaderRead},{er,FrameGraphUsage::ShaderRead},{rp,FrameGraphUsage::ShaderRead},{vis,FrameGraphUsage::ShaderRead},{pointResource,FrameGraphUsage::ShaderRead},{qp,FrameGraphUsage::ColorAttachmentWrite},{qn,FrameGraphUsage::ColorAttachmentWrite},{r[4],FrameGraphUsage::DepthAttachmentWrite}};
            qpre=graph.AddPass("GI queue receiver",qu);
            const auto usage=bvgLiveDirect?FrameGraphUsage::ShaderRead:FrameGraphUsage::CopySource;
            qcompute=graph.AddPass("GI queue compute",{{qp,usage},{qn,usage}});
        }
        const auto light=graph.AddPass("resolve",uses);
        FrameGraphResource gt{},gn{},gd{},go{},mr{},md{};FrameGraphPass gr{},gc{},mp{};
        if(glassPlanar){FrameGraphResourceDesc d{};d.texture=mirrorHdr;d.transient=false;mr=graph.CreateResource("planar reflection",d);d.texture=mirrorDepthDesc;md=graph.CreateResource("planar depth",d);std::vector<FrameGraphUse> mu={{mr,FrameGraphUsage::ColorAttachmentWrite},{md,FrameGraphUsage::DepthAttachmentWrite}};if(gi){mu.push_back({sm,FrameGraphUsage::ShaderRead});mu.push_back({pointResource,FrameGraphUsage::ShaderRead});}mp=graph.AddPass("planar reflection",mu);}
        if(glass){
            FrameGraphResourceDesc g{};g.transient=false;g.texture=desc[1];gt=graph.CreateResource("glass tint",g);gn=graph.CreateResource("glass normals",g);
            g.texture=desc[2];gd=graph.CreateResource("glass depth",g);g.texture=hdr;go=graph.CreateResource("glass output",g);
            gr=graph.AddPass("glass surface raster",{{gt,FrameGraphUsage::ColorAttachmentWrite},{gn,FrameGraphUsage::ColorAttachmentWrite},{gd,FrameGraphUsage::DepthAttachmentWrite}});
            std::vector<FrameGraphUse> gu={{gt,FrameGraphUsage::ShaderRead},{gn,FrameGraphUsage::ShaderRead},{gd,FrameGraphUsage::ShaderRead},{r[3],FrameGraphUsage::ShaderRead},{go,FrameGraphUsage::ColorAttachmentWrite},{r[4],FrameGraphUsage::DepthAttachmentWrite}};if(glassPlanar)gu.push_back({mr,FrameGraphUsage::ShaderRead});gc=graph.AddPass("glass optical composite",gu);
        }
        FrameGraphResource dr{};FrameGraphPass dp{};
        if(filmic){FrameGraphResourceDesc d{};d.texture=displayDesc;d.transient=false;dr=graph.CreateResource("filmic display",d);dp=graph.AddPass("filmic output",{{glass?go:r[3],FrameGraphUsage::ShaderRead},{dr,FrameGraphUsage::ColorAttachmentWrite},{r[4],FrameGraphUsage::DepthAttachmentWrite}});}
        if(runForward&&!forwardFirst)fwd=addForward();
        FrameGraphPass copy{};
        const bool fullReadback=!bvgLeanReadback||frame+1==frames;
        const bool geometryReadback=fullReadback||motionCapture;
        uint64_t copiedBytes=0;
        if(frame+1==frames||repeat||motionCapture){
            std::vector<FrameGraphUse> readUses={{r[3],FrameGraphUsage::CopySource}};
            if(geometryReadback){readUses.push_back({r[0],FrameGraphUsage::CopySource});readUses.push_back({r[1],FrameGraphUsage::CopySource});}
            if(fullReadback){readUses.push_back({r[2],FrameGraphUsage::CopySource});readUses.push_back({r[5],FrameGraphUsage::CopySource});}
            if(sunMask)readUses.push_back({vis,FrameGraphUsage::CopySource});
            if(fullReadback&&emissive)readUses.push_back({er,FrameGraphUsage::CopySource});
            if(fullReadback&&bvgRasterPlane)readUses.push_back({rp,FrameGraphUsage::CopySource});
            if(fullReadback&&glass)for(auto g:{gt,gn,gd,go})readUses.push_back({g,FrameGraphUsage::CopySource});
            if(fullReadback&&glassPlanar)readUses.push_back({mr,FrameGraphUsage::CopySource});
            if(filmic)readUses.push_back({dr,FrameGraphUsage::CopySource});
            copy=graph.AddPass("readback",readUses);
        }
        CompiledFrameGraph plan;if(!graph.Compile(plan,err))return fail("graph compile");
        const auto recordStart=std::chrono::steady_clock::now();
        auto cmd=dev->BeginCommandList();if(!cmd||!dev->BeginGpuTimestamp(cmd,GpuTimestampScope::Frame))return fail("command");
        if(axisDispatch){
            if(!dev->TransitionBuffer(cmd,viewBuffer,BufferState::StorageRead)||
               !dev->TransitionBuffer(cmd,gridBuffer,BufferState::StorageReadWrite)||
               !dev->BindComputePipeline(cmd,assign)||
               !dev->BindStorageBuffer(cmd,0,viewBuffer,0,viewBytes)||
               !dev->BindStorageBuffer(cmd,1,gridBuffer,0,axisWords*4ull)||
               !dev->BeginGpuTimestamp(cmd,GpuTimestampScope::Compute)||
               !dev->Dispatch(cmd,axisDispatch,1,1)||
               !dev->EndGpuTimestamp(cmd,GpuTimestampScope::Compute))return fail("axis assignment");
        }
        if(clustered&&(!dev->TransitionBuffer(cmd,recordBuffer,BufferState::FragmentStorageRead)||
                       !dev->TransitionBuffer(cmd,gridBuffer,BufferState::FragmentStorageRead)))return fail("cluster storage transitions");
        if(gi&&!dev->TransitionBuffer(cmd,giBuffer,BufferState::FragmentStorageRead))return fail("GI field transition");
        std::vector<TextureHandle> bindings={h[0],h[1],h[2],result,dummy,forward,forwardDepth};
        if(bvgFused)bindings.push_back(emissionTarget);
        if(bvgRasterPlane)bindings.push_back(rasterPlaneTarget);
        if(sunMask){bindings.push_back(sunDepth);bindings.push_back(visibility);}
        if(localShadows)bindings.push_back(pointDepth);
        if(emissive&&!bvgFused){bindings.push_back(emissionTarget);bindings.push_back(emissionDepth);}
        if(bvgLiveQueue&&!bvgLiveFused){bindings.push_back(queuePos);bindings.push_back(queueNorm);}
        if(glassPlanar){bindings.push_back(mirrorTarget);bindings.push_back(mirrorDepth);}
        if(glass)for(auto g:{glassTint,glassNormal,glassDepth,glassOutput})bindings.push_back(g);
        if(filmic)bindings.push_back(display);
        FrameGraphExecution ex(*dev,cmd,plan,bindings);
        if(filmic&&!ex.EnablePassTiming(dp,GpuTimestampScope::AerialCache,true))return fail("display timing");
        if(glassPlanar&&!ex.EnablePassTiming(mp,GpuTimestampScope::Weather,true))return fail("planar timing");
        if(glass&&(!ex.EnablePassTiming(gr,GpuTimestampScope::IndirectDraw,true)||!ex.EnablePassTiming(gc,GpuTimestampScope::TemporalResolve,true)))return fail("glass timing");
        if(emissive&&!bvgFused&&!ex.EnablePassTiming(ep,GpuTimestampScope::GlobalIllumination,true))return fail("emission timing");
        if(sunMask&&!ex.EnablePassTiming(visibilityPass,GpuTimestampScope::SunShadow,true))return fail("visibility timing");
        if(!ex.EnablePassTiming(geo,GpuTimestampScope::GeometryBuffer,true)||!ex.EnablePassTiming(light,GpuTimestampScope::Composite,true)||(runForward&&!ex.EnablePassTiming(fwd,GpuTimestampScope::SceneRaster,true)))return fail("timing");
        if(copy&&!ex.EnablePassTiming(copy,GpuTimestampScope::Readback,true))return fail("readback timing");
        auto recordDeferred=[&](){
            if(!ex.BeginPass(geo,err))return false;
            const TextureHandle colors[]={h[0],h[1],emissionTarget,rasterPlaneTarget};
            if(bvgFused&&frame==0){
                const TextureHandle dup[]={h[0],h[1],h[0]};
                if(dev->BeginTextureMrtPassV1(cmd,dup,3,h[2],clear))return false;
            }
            if(!dev->BeginTextureMrtPassV1(cmd,colors,bvgRasterPlane?4:bvgFused?3:2,h[2],clear)||!drawScene(cmd,vp,true))return false;
            dev->EndRenderPass(cmd);if(!ex.EndPass(geo,err))return false;
            if(sunMask){
                if(!ex.BeginPass(visibilityPass,err)||!dev->BeginTextureRenderPass(cmd,visibility,dummy,clear[0]))return false;
                dev->SetViewport(cmd,W,H);dev->SetPipeline(cmd,visibilityPipe);const auto identity=math::Identity();dev->SetPushConstants(cmd,identity.values.data(),64);
                if(!dev->BindGraphicsTexture2DV1(cmd,0,h[2])||!dev->BindGraphicsTexture2DV1(cmd,1,sunDepth)||!dev->BindGraphicsTexture2DV1(cmd,2,bvgRasterPlane?rasterPlaneTarget:h[1])||!dev->BindGraphicsUniformBufferV1(cmd,7,shadowUniform))return false;
                dev->BindVertexBuffer(cmd,vb,sizeof(MeshVertex));if(!dev->DrawIndexedRangeV1(cmd,ib,0,3))return false;
                dev->EndRenderPass(cmd);if(!ex.EndPass(visibilityPass,err))return false;
            }
            if(emissive&&!bvgFused){
                if(!ex.BeginPass(ep,err)||!dev->BeginTextureRenderPass(cmd,emissionTarget,emissionDepth,clear[0]))return false;
                dev->SetViewport(cmd,W,H);
                for(const auto& item:items){
                    const auto& a=*item.asset;const auto wvp=math::Multiply(item.world,vp);
                    if(bvgFrustum&&math::BvgBoxOutsideFrustum(a.bounds.min.data(),a.bounds.max.data(),wvp)){
                        ++rejectedDraws[3];rejectedTriangles[3]+=a.count/3;continue;
                    }
                    dev->SetPipeline(cmd,a.emissivePipe);dev->SetPushConstants(cmd,wvp.values.data(),64);
                    horizon::GpuNormalMatrixV1 n{};
                    if(!horizon::PackNormalMatrixV1(item.world,n)||!dev->SetNormalMatrixV1(cmd,&n,sizeof(n))||
                        !dev->BindNormalBuffer(cmd,a.nb,sizeof(MeshNormal))||!dev->BindTexcoordBufferV1(cmd,a.uv,sizeof(MeshTexcoord))||
                        !dev->BindGraphicsTexture2DV1(cmd,3,a.base)||!dev->BindGraphicsTexture2DV1(cmd,4,a.emission)||
                        !dev->BindGraphicsUniformBufferV1(cmd,5,a.params))return false;
                    dev->BindVertexBuffer(cmd,a.vb,sizeof(MeshVertex));if(!dev->DrawIndexedRangeV1(cmd,a.ib,0,a.count))return false;
                }
                dev->EndRenderPass(cmd);if(!ex.EndPass(ep,err))return false;
            }
            if(bvgLiveQueue){
                if(!dev->BeginGpuTimestamp(cmd,GpuTimestampScope::GlobalIllumination))return false;
                if(!bvgLiveFused){if(!ex.BeginPass(qpre,err))return false;
                const TextureHandle colors[]={queuePos,queueNorm};
                if(!dev->BeginTextureMrtPassV1(cmd,colors,2,dummy,clear))return false;
                dev->SetViewport(cmd,W,H);dev->SetPipeline(cmd,queueReceiver);const auto identity=math::Identity();dev->SetPushConstants(cmd,identity.values.data(),64);
                for(unsigned i=0;i<3;++i)if(!dev->BindGraphicsTexture2DV1(cmd,i,h[i]))return false;
                if(!dev->BindGraphicsUniformBufferV1(cmd,7,cameraBuffer)||!dev->BindGraphicsTexture2DV1(cmd,10,visibility)||
                    !dev->BindGraphicsTexture2DV1(cmd,11,pointDepth)||!dev->BindGraphicsTexture2DV1(cmd,12,emissionTarget)||
                    !dev->BindGraphicsStorageBufferV1(cmd,13,giBuffer)||!dev->BindGraphicsTexture2DV1(cmd,14,rasterPlaneTarget)||
                    !dev->BindGraphicsStorageBufferV1(cmd,8,recordBuffer)||!dev->BindGraphicsStorageBufferV1(cmd,9,gridBuffer))return false;
                dev->BindVertexBuffer(cmd,vb,sizeof(MeshVertex));if(!dev->DrawIndexedRangeV1(cmd,ib,0,3))return false;
                dev->EndRenderPass(cmd);if(!ex.EndPass(qpre,err))return false;}
                if(!ex.BeginPass(qcompute,err))return false;
                if(!liveQueue.Record(*dev,cmd,{giBuffer,giBufferBytes},bvgLiveFused?h[2]:queuePos,bvgLiveFused?h[1]:queueNorm,pitchHdr,bvgLiveInline,{cameraBuffer,sizeof(camera)},h[0],rasterPlaneTarget,bvgQueueProfile,giGeometryBytes)||
                    !ex.EndPass(qcompute,err)||!dev->EndGpuTimestamp(cmd,GpuTimestampScope::GlobalIllumination))return false;
            }
            if(!ex.BeginPass(light,err)||!dev->BeginTextureRenderPass(cmd,result,dummy,clear[0]))return false;
            dev->SetViewport(cmd,W,H);dev->SetPipeline(cmd,resolve);const auto identity=math::Identity();dev->SetPushConstants(cmd,identity.values.data(),64);
            for(unsigned i=0;i<3;++i)if(!dev->BindGraphicsTexture2DV1(cmd,i,h[i]))return false;
            if(!dev->BindGraphicsUniformBufferV1(cmd,7,cameraBuffer))return false;
            if(sunMask&&!dev->BindGraphicsTexture2DV1(cmd,10,visibility))return false;
            if(localShadows&&!dev->BindGraphicsTexture2DV1(cmd,11,pointDepth))return false;
            if(emissive&&!dev->BindGraphicsTexture2DV1(cmd,12,emissionTarget))return false;
            if(gi&&!dev->BindGraphicsStorageBufferV1(cmd,13,giBuffer))return false;
            if(bvgLiveQueue&&!dev->BindGraphicsStorageBufferV1(cmd,15,liveQueue.result.h))return false;
             if((bvgLocalMetric||bvgOrientedCharts)&&!dev->BindGraphicsTexture2DV1(cmd,14,rasterPlaneTarget))return false;
            if(clustered&&(!dev->BindGraphicsStorageBufferV1(cmd,8,recordBuffer)||
                           !dev->BindGraphicsStorageBufferV1(cmd,9,gridBuffer)))return false;
            dev->BindVertexBuffer(cmd,vb,sizeof(MeshVertex));if(!dev->DrawIndexedRangeV1(cmd,ib,0,3))return false;
            dev->EndRenderPass(cmd);if(!ex.EndPass(light,err))return false;
            if(glassPlanar){
                if(!ex.BeginPass(mp,err)||!dev->BeginTextureRenderPass(cmd,mirrorTarget,mirrorDepth,clear[0]))return false;
                if(bvgRepair){dev->SetViewport(cmd,MW,MH);dev->SetPipeline(cmd,skyPipe);dev->SetPushConstants(cmd,mirrorVP.values.data(),64);
                    dev->BindVertexBuffer(cmd,skyVb,sizeof(MeshVertex));if(!dev->DrawIndexedRangeV1(cmd,skyIb,0,skyIndexCount))return false;}
                if(bvgFastPlanar&&!drawScene(cmd,mirrorVP,false,true,true))return false;
                if(!drawScene(cmd,mirrorVP,false,true))return false;dev->EndRenderPass(cmd);if(!ex.EndPass(mp,err))return false;
            }
            if(glass){
                TextureHandle targets[]={glassTint,glassNormal};
                if(!ex.BeginPass(gr,err)||!dev->BeginTextureMrtPassV1(cmd,targets,2,glassDepth,clear))return false;
                dev->SetViewport(cmd,W,H);
                for(const auto& item:glassItems){
                    const auto& a=*item.asset;dev->SetPipeline(cmd,a.gbuffer);
                    const auto wvp=math::Multiply(item.world,vp);dev->SetPushConstants(cmd,wvp.values.data(),64);
                    horizon::GpuNormalMatrixV1 n{};
                    if(!horizon::PackNormalMatrixV1(item.world,n)||!dev->SetNormalMatrixV1(cmd,&n,sizeof(n))||
                        !dev->BindNormalBuffer(cmd,a.nb,sizeof(MeshNormal))||!dev->BindTexcoordBufferV1(cmd,a.uv,sizeof(MeshTexcoord))||
                        !dev->BindGraphicsTexture2DV1(cmd,3,a.base)||!dev->BindGraphicsTexture2DV1(cmd,4,a.mr)||!dev->BindGraphicsUniformBufferV1(cmd,5,a.params))return false;
                    dev->BindVertexBuffer(cmd,a.vb,sizeof(MeshVertex));if(!dev->DrawIndexedRangeV1(cmd,a.ib,0,a.count))return false;
                }
                dev->EndRenderPass(cmd);if(!ex.EndPass(gr,err)||!ex.BeginPass(gc,err)||!dev->BeginTextureRenderPass(cmd,glassOutput,dummy,clear[0]))return false;
                dev->SetViewport(cmd,W,H);dev->SetPipeline(cmd,glassResolve);dev->SetPushConstants(cmd,identity.values.data(),64);
                const TextureHandle inputs[]={result,glassTint,glassNormal,glassDepth};
                for(unsigned i=0;i<4;++i)if(!dev->BindGraphicsTexture2DV1(cmd,i,inputs[i]))return false;
                if(glassPlanar&&!dev->BindGraphicsTexture2DV1(cmd,4,mirrorTarget))return false;
                if(!dev->BindGraphicsUniformBufferV1(cmd,7,cameraBuffer))return false;
                dev->BindVertexBuffer(cmd,vb,sizeof(MeshVertex));if(!dev->DrawIndexedRangeV1(cmd,ib,0,3))return false;
                dev->EndRenderPass(cmd);if(!ex.EndPass(gc,err))return false;
            }
            if(filmic){
                if(!ex.BeginPass(dp,err)||!dev->BeginTextureRenderPass(cmd,display,dummy,clear[0]))return false;
                dev->SetViewport(cmd,W,H);dev->SetPipeline(cmd,displayPipe);dev->SetPushConstants(cmd,identity.values.data(),64);
                if(!dev->BindSampledColorTextureV1(cmd,glass?glassOutput:result))return false;
                dev->BindVertexBuffer(cmd,displayVb,sizeof(MeshVertex));if(!dev->DrawIndexedRangeV1(cmd,ib,0,3))return false;
                dev->EndRenderPass(cmd);if(!ex.EndPass(dp,err))return false;
            }
            return true;
        };
        auto recordForward=[&](){
            if(!ex.BeginPass(fwd,err)||!dev->BeginTextureRenderPass(cmd,forward,forwardDepth,clear[0])||!drawScene(cmd,vp,false))return false;
            dev->EndRenderPass(cmd);return ex.EndPass(fwd,err);
        };
        if(forwardFirst?(!recordForward()||!recordDeferred()):(!recordDeferred()||(runForward&&!recordForward())))return fail("record passes");
        if(copy){
            if(!ex.BeginPass(copy,err))return fail("copy begin");
            const TextureHandle t[]={h[0],h[1],h[2],result,forward};
            for(unsigned i=0;i<5;++i){
                if(!fullReadback&&i!=3&&!(geometryReadback&&i<2))continue;
                if(!dev->TransitionBuffer(cmd,read[i],BufferState::CopyDestination)||!dev->CopyTextureToBuffer(cmd,t[i],read[i],0,rowPitch(i))||!dev->TransitionBuffer(cmd,read[i],BufferState::HostRead))return fail("copy");
                copiedBytes+=uint64_t(rowPitch(i))*H;
            }
            if(sunMask&&(!dev->TransitionBuffer(cmd,visibilityRead,BufferState::CopyDestination)||!dev->CopyTextureToBuffer(cmd,visibility,visibilityRead,0,pitch)||!dev->TransitionBuffer(cmd,visibilityRead,BufferState::HostRead)))return fail("visibility copy");
            if(sunMask)copiedBytes+=uint64_t(pitch)*H;
            if(fullReadback&&emissive&&(!dev->TransitionBuffer(cmd,emissionRead,BufferState::CopyDestination)||!dev->CopyTextureToBuffer(cmd,emissionTarget,emissionRead,0,pitchN)||!dev->TransitionBuffer(cmd,emissionRead,BufferState::HostRead)))return fail("emission copy");
            if(fullReadback&&emissive)copiedBytes+=uint64_t(pitchN)*H;
            if(fullReadback&&bvgRasterPlane){if(!dev->TransitionBuffer(cmd,rasterPlaneRead,BufferState::CopyDestination)||!dev->CopyTextureToBuffer(cmd,rasterPlaneTarget,rasterPlaneRead,0,rasterPlanePitch)||!dev->TransitionBuffer(cmd,rasterPlaneRead,BufferState::HostRead))return fail("raster plane copy");copiedBytes+=uint64_t(rasterPlanePitch)*H;}
            if(fullReadback&&glass){
                copiedBytes+=uint64_t(2*pitchN+pitch+pitchHdr)*H;
                const TextureHandle t[]={glassTint,glassNormal,glassDepth,glassOutput};
                const unsigned pitches[]={pitchN,pitchN,pitch,pitchHdr};
                for(unsigned i=0;i<4;++i)if(!dev->TransitionBuffer(cmd,glassRead[i],BufferState::CopyDestination)||!dev->CopyTextureToBuffer(cmd,t[i],glassRead[i],0,pitches[i])||!dev->TransitionBuffer(cmd,glassRead[i],BufferState::HostRead))return fail("glass copy");
            }
            if(fullReadback&&glassPlanar&&(!dev->TransitionBuffer(cmd,mirrorRead,BufferState::CopyDestination)||!dev->CopyTextureToBuffer(cmd,mirrorTarget,mirrorRead,0,(MW*16+255)&~255u)||!dev->TransitionBuffer(cmd,mirrorRead,BufferState::HostRead)))return fail("planar readback");
            if(fullReadback&&glassPlanar)copiedBytes+=uint64_t((MW*16+255)&~255u)*MH;
            if(filmic&&(!dev->TransitionBuffer(cmd,displayRead,BufferState::CopyDestination)||!dev->CopyTextureToBuffer(cmd,display,displayRead,0,pitch)||!dev->TransitionBuffer(cmd,displayRead,BufferState::HostRead)))return fail("display copy");
            if(filmic)copiedBytes+=uint64_t(pitch)*H;
            if(!ex.EndPass(copy,err))return fail("copy end");
        }
        if(bvgLiveQueue&&frame+1==frames){
            auto save=[&](bvg_live::Queue::B src,BufferHandle dst,uint64_t size){
                return dev->TransitionBuffer(cmd,src.h,BufferState::CopySource)&&dev->TransitionBuffer(cmd,dst,BufferState::CopyDestination)&&
                    dev->CopyBuffer(cmd,src.h,0,dst,0,size)&&dev->TransitionBuffer(cmd,dst,BufferState::HostRead);
            };
            if(!save(liveQueue.ids,queueIdsRead,liveQueue.ids.size)||!save(liveQueue.result,queueResultRead,liveQueue.result.size)||
                !save(liveQueue.ids,queueCountRead,8))return fail("queue evidence copy");
        }
        if(axisRead&&(!dev->TransitionBuffer(cmd,gridBuffer,BufferState::CopySource)||
            !dev->TransitionBuffer(cmd,axisRead,BufferState::CopyDestination)||
            !dev->CopyBuffer(cmd,gridBuffer,0,axisRead,0,axisWords*4ull)||
            !dev->TransitionBuffer(cmd,axisRead,BufferState::HostRead)))return fail("axis capture");
        // The fixture waits for every submission before the next CPU upload.
        // Return only updated buffers to Undefined for the existing RHI staged update contract.
        if(axisDispatch&&!dev->TransitionBuffer(cmd,viewBuffer,BufferState::Undefined))return fail("view recycle");
        if(moving&&lights&&!dev->TransitionBuffer(cmd,recordBuffer,BufferState::Undefined))return fail("record recycle");
        if(!ex.Complete(err))return fail("graph completion");
        if(!dev->EndGpuTimestamp(cmd,GpuTimestampScope::Frame))return fail("frame timestamp");
        dev->EndCommandList(cmd);const auto submitStart=std::chrono::steady_clock::now();const auto submitEpoch=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::system_clock::now().time_since_epoch()).count();const auto fence=dev->Submit(cmd);
        if(!fence||!gb.MarkSubmitted(h,fence)||!dev->WaitForValue(fence))return fail("fence");
        const auto completeEpoch=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        const auto submitWaitNs=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-submitStart).count();
        if(bvgLiveQueue&&frame+1==frames){
            unsigned counts[2]{};if(!dev->ReadBuffer(queueCountRead,0,counts,8))return fail("queue count");
            const unsigned count=counts[0],requested=counts[1];
            if(requested>W*H||count>liveQueue.capacity||count!=(requested>liveQueue.capacity?0u:requested))return fail("queue capacity");
            std::vector<unsigned> rawIds(size_t(count)+2),raw(liveQueue.result.size/4),q(size_t(count)+1),r(size_t(W)*H*8,0);
            if(!dev->ReadBuffer(queueIdsRead,0,rawIds.data(),rawIds.size()*4ull)||!dev->ReadBuffer(queueResultRead,0,raw.data(),liveQueue.result.size)||rawIds[0]!=count||rawIds[1]!=requested)return fail("queue readback");
            q[0]=count;std::copy(rawIds.begin()+2,rawIds.end(),q.begin()+1);
            for(size_t id=0;id<size_t(W)*H;++id){
                const unsigned slot=raw[id];if(!slot)continue;
                if(slot>count||q[slot]!=id)return fail("sparse queue mapping");
                std::copy_n(raw.data()+size_t(W)*H+8ull*(slot-1),8,r.data()+8*id);
            }
            std::ofstream meta(out/"queue_capacity.csv");meta<<"capacity,requested,published,device_buffer_bytes,direct_input\n"<<liveQueue.capacity<<','<<requested<<','<<count<<','<<(liveQueue.pos.size+liveQueue.norm.size+liveQueue.key.size+liveQueue.hist.size+liveQueue.ids.size+liveQueue.args.size+liveQueue.result.size)<<','<<bvgLiveDirect<<'\n';
             if(bvgLiveFused){std::ofstream f(out/"queue_fused_input.txt");f<<0<<'\n';}
             if(bvgQueueCompact){std::ofstream f(out/"queue_compact_input.txt");f<<0<<'\n';}
             if(bvgQueueVector){std::ofstream f(out/"queue_vector_geometry.txt");f<<giGeometryBytes<<'\n';}
            if(!meta)return fail("queue capacity evidence");
            std::vector<unsigned char> seen(size_t(W)*H);unsigned valid=0;
            for(unsigned i=1;i<q.size();++i){if(q[i]>=seen.size()||seen[q[i]]++||(!bvgLiveInline&&(r[8ull*q[i]+3]>>16)!=0x4251u))return fail("queue permutation/result");}
            for(size_t i=0;i<seen.size();++i){const bool hit=(r[8*i+3]>>16)==0x4251u;if(hit!=(!bvgLiveInline&&bool(seen[i])))return fail("queue publication");valid+=hit;}
            std::ofstream qi(out/"queue_ids.raw",std::ios::binary),qr(out/"queue_result.raw",std::ios::binary);
            qi.write(reinterpret_cast<const char*>(q.data()),q.size()*4ull);qr.write(reinterpret_cast<const char*>(r.data()),r.size()*4ull);
            if(!qi||!qr)return fail("queue files");
            std::cout<<"LIVE_QUEUE count="<<count<<" published="<<valid<<" requested="<<requested<<" capacity="<<liveQueue.capacity<<" unique=1\n";
        }
        if(axisRead){
            std::vector<uint32_t> data(axisWords);
            if(!dev->ReadBuffer(axisRead,0,data.data(),axisWords*4ull))return fail("axis readback");
            std::ofstream f(out/"cluster_words.raw",std::ios::binary);
            f.write(reinterpret_cast<const char*>(data.data()),axisWords*4ull);
            if(!f)return fail("axis capture file");
            dev->Destroy(axisRead);
        }
        if(viewBuffer&&viewBuffer!=persistentView)dev->Destroy(viewBuffer);
        if(gridBuffer&&gridBuffer!=persistentGrid)dev->Destroy(gridBuffer);
        resourceStats<<frame<<','<<axisAllocations<<','<<axisReuses<<','<<viewBytes<<'\n';
        GpuTimestampResult ts[32]{};auto n=dev->CollectGpuTimestamps(ts,32);
        uint64_t readbackNs=0,frameNs=0;
        std::uint64_t stages[5]{};
        std::uint64_t times[10]{};for(unsigned i=0;i<n;++i)if(ts[i].submissionSerial==fence){
            if(ts[i].scope==GpuTimestampScope::Readback)readbackNs=ts[i].durationNanoseconds;
            if(ts[i].scope==GpuTimestampScope::Frame)frameNs=ts[i].durationNanoseconds;
            const unsigned scope=unsigned(ts[i].scope),base=unsigned(GpuTimestampScope::BvgQueueReset);
            if(scope>=base&&scope<base+5)stages[scope-base]=ts[i].durationNanoseconds;
            if(ts[i].scope==GpuTimestampScope::GeometryBuffer)times[0]=ts[i].durationNanoseconds;
            if(ts[i].scope==GpuTimestampScope::Composite)times[1]=ts[i].durationNanoseconds;
            if(ts[i].scope==GpuTimestampScope::SceneRaster)times[2]=ts[i].durationNanoseconds;
            if(ts[i].scope==GpuTimestampScope::Compute)times[3]=ts[i].durationNanoseconds;
            if(ts[i].scope==GpuTimestampScope::SunShadow)times[4]=ts[i].durationNanoseconds;
            if(ts[i].scope==GpuTimestampScope::GlobalIllumination)times[5]=ts[i].durationNanoseconds;
            if(ts[i].scope==GpuTimestampScope::IndirectDraw)times[6]=ts[i].durationNanoseconds;
            if(ts[i].scope==GpuTimestampScope::TemporalResolve)times[7]=ts[i].durationNanoseconds;
            if(ts[i].scope==GpuTimestampScope::Weather)times[8]=ts[i].durationNanoseconds;
            if(ts[i].scope==GpuTimestampScope::AerialCache)times[9]=ts[i].durationNanoseconds;
        }
        if(!frameNs||!frameTiming)return fail("frame timing");
        frameTiming<<frame<<','<<frameNs<<','<<std::chrono::duration_cast<std::chrono::nanoseconds>(submitStart-recordStart).count()<<','<<submitWaitNs<<','<<submitEpoch<<','<<completeEpoch<<'\n';
        if(bvgLiveQueue){if(!times[5])return fail("queue timing");queueTiming<<frame<<','<<times[5]<<'\n';}
        if(bvgQueueProfile){queueStages<<frame;for(auto ns:stages){if(!ns)return fail("missing queue stage timing");queueStages<<','<<ns;}queueStages<<'\n';}
        if(bool(copy)!=bool(readbackNs))return fail("readback timestamp");
        copyStats<<frame<<','<<(copy?(fullReadback?"full":motionCapture?"motion":"temporal"):"none")<<','<<copiedBytes<<','<<readbackNs<<','<<submitWaitNs<<'\n';
        if(!times[0]||!times[1]||bool(times[2])!=runForward||(axisDispatch&&!times[3]))return fail("missing timestamps");
        if(sunMask&&!times[4])return fail("visibility timestamp");
        if(emissive&&!bvgFused&&!times[5])return fail("emission timestamp");
        if(glass&&(!times[6]||!times[7]))return fail("glass timestamps");
        if(glassPlanar&&!times[8])return fail("planar timestamp");
        if(filmic&&!times[9])return fail("display timestamp");
        displayStats<<frame<<','<<times[9]<<'\n';
        const auto hostBegin=std::chrono::steady_clock::now();
        const size_t hostBefore=hostCursor;
        if(repeat||motionCapture){
            const auto prefix=std::to_string(frame)+"_";
            const auto folder=out/(repeat?"temporal":"motion");
            auto save=[&](const char* name,BufferHandle b,size_t bytes){
                auto path=folder/(prefix+name+".raw");
                if(bvgStageHost){
                    if(bytes>hostStage.size()-hostCursor||!dev->ReadBuffer(b,0,hostStage.data()+hostCursor,bytes))return false;
                    hostCaptures.push_back({std::move(path),hostCursor,bytes});hostCursor+=bytes;return true;
                }
                std::vector<unsigned char> data(bytes);if(!dev->ReadBuffer(b,0,data.data(),bytes))return false;
                std::ofstream f(path,std::ios::binary);f.write(reinterpret_cast<const char*>(data.data()),bytes);return bool(f);
            };
            if(!save("display",displayRead,size_t(pitch)*H)||!save("hdr",read[3],size_t(pitchHdr)*H)||!save("visibility",visibilityRead,size_t(pitch)*H))return fail("temporal readback");
            if(motionCapture&&(!save("normal",read[1],size_t(pitchN)*H)||!save("material",read[0],size_t(pitch)*H)))return fail("motion geometry readback");
            if(bvgStageHost){
                if(sizeof(camera)>hostStage.size()-hostCursor)return fail("host camera bounds");
                std::memcpy(hostStage.data()+hostCursor,&camera,sizeof(camera));
                hostCaptures.push_back({folder/(prefix+"camera.raw"),hostCursor,sizeof(camera)});hostCursor+=sizeof(camera);
            }else{
                std::ofstream f(folder/(prefix+"camera.raw"),std::ios::binary);f.write(reinterpret_cast<const char*>(&camera),sizeof(camera));if(!f)return fail("temporal camera");
            }
        }
        hostStats<<frame<<','<<hostCursor-hostBefore<<','<<std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-hostBegin).count()<<'\n';
        if(filmic&&frame+1==frames){std::vector<unsigned char> data(size_t(pitch)*H);if(!dev->ReadBuffer(displayRead,0,data.data(),data.size()))return fail("display readback");std::ofstream f(out/"display.raw",std::ios::binary);f.write(reinterpret_cast<const char*>(data.data()),data.size());if(!f)return fail("display file");}
        glassStats<<frame<<','<<times[6]<<','<<times[7]<<','<<times[8]<<'\n';
        if(glassPlanar&&frame+1==frames){std::vector<unsigned char> data(size_t((MW*16+255)&~255u)*MH);if(!dev->ReadBuffer(mirrorRead,0,data.data(),data.size()))return fail("planar read");std::ofstream f(out/(bvgReflectionTelemetry?"reflection_workload.raw":"planar.raw"),std::ios::binary);f.write(reinterpret_cast<const char*>(data.data()),data.size());if(!f)return fail("planar file");}
        if(glass&&frame+1==frames){const unsigned pitches[]={pitchN,pitchN,pitch,pitchHdr};const char* names[]={"glass_tint.raw","glass_normal.raw","glass_depth.raw","glass_hdr.raw"};for(unsigned i=0;i<4;++i){std::vector<unsigned char> data(size_t(pitches[i])*H);if(!dev->ReadBuffer(glassRead[i],0,data.data(),data.size()))return fail("glass readback");std::ofstream f(out/names[i],std::ios::binary);f.write(reinterpret_cast<const char*>(data.data()),data.size());if(!f)return fail("glass file");}}
        cullingStats<<frame;for(auto n:rejectedDraws)cullingStats<<','<<n;for(auto n:rejectedTriangles)cullingStats<<','<<n;cullingStats<<'\n';
        emissionStats<<frame<<','<<(bvgLiveQueue?0:times[5])<<','<<(bvgFused?"fused":"separate")<<'\n';
        if(bvgRasterPlane&&frame+1==frames){std::vector<unsigned char> data(size_t(rasterPlanePitch)*H);if(!dev->ReadBuffer(rasterPlaneRead,0,data.data(),data.size()))return fail("raster plane read");std::ofstream f(out/"raster_plane.raw",std::ios::binary);f.write(reinterpret_cast<const char*>(data.data()),data.size());if(!f)return fail("raster plane file");}
        if(emissive&&frame+1==frames){std::vector<unsigned char> data(size_t(pitchN)*H);if(!dev->ReadBuffer(emissionRead,0,data.data(),data.size()))return fail("emission read");std::ofstream f(out/"emission.raw",std::ios::binary);f.write(reinterpret_cast<const char*>(data.data()),data.size());if(!f)return fail("emission file");}
        shadowStats<<frame<<','<<times[4]<<'\n';
        if(sunMask&&frame+1==frames){
            std::vector<unsigned char> data(size_t(pitch)*H);if(!dev->ReadBuffer(visibilityRead,0,data.data(),data.size()))return fail("visibility readback");
            std::ofstream f(out/"visibility.raw",std::ios::binary);f.write(reinterpret_cast<const char*>(data.data()),data.size());if(!f)return fail("visibility file");
        }
        axisStats<<frame<<','<<times[3]<<','<<axisWords*4ull<<','<<viewBytes<<'\n';
        std::uint64_t cpuTimes[3]{};
        for(auto& t:ex.Timings()){
            if(t.scope==GpuTimestampScope::GeometryBuffer)cpuTimes[0]=t.cpuNanoseconds;
            if(t.scope==GpuTimestampScope::Composite)cpuTimes[1]=t.cpuNanoseconds;
            if(t.scope==GpuTimestampScope::SceneRaster)cpuTimes[2]=t.cpuNanoseconds;
        }
        csv<<frame<<','<<forwardFirst<<','<<times[0]<<','<<times[1]<<','<<times[2];
        for(auto t:cpuTimes)csv<<','<<t;
        csv<<'\n';
        if(frame+1==frames)for(unsigned i=0;i<5;++i){
            std::vector<unsigned char> data(std::size_t(rowPitch(i))*H);
            if(!dev->ReadBuffer(read[i],0,data.data(),data.size()))return fail("capture");
            std::ofstream file(out/(bvgTraversalTelemetry&&i==3?"traversal.raw":"plane"+std::to_string(i)+".raw"),std::ios::binary);file.write(reinterpret_cast<const char*>(data.data()),data.size());if(!file)return fail("file");
        }
    }
    if(bvgStageHost){
        if(hostCursor!=hostStage.size())return fail("incomplete host stage");
        const auto begin=std::chrono::steady_clock::now();
        for(const auto& item:hostCaptures){
            std::ofstream f(item.path,std::ios::binary);f.write(reinterpret_cast<const char*>(hostStage.data()+item.offset),item.bytes);
            if(!f)return fail("staged diagnostic write");
        }
        std::ofstream f(out/"host_flush.csv");f<<"files,bytes,cpu_ns\n"<<hostCaptures.size()<<','<<hostCursor<<','<<std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-begin).count()<<'\n';
        if(!f)return fail("host flush telemetry");
    }
    std::cout<<"PASS scene material GBuffer: "<<W<<"x"<<H<<" bytes="<<gb.AllocatedBytes()<<" frames="<<frames<<"\n";
    if(persistentView)dev->Destroy(persistentView);
    if(persistentGrid)dev->Destroy(persistentGrid);
    if(assign)dev->Destroy(assign);
    if(recordBuffer)dev->Destroy(recordBuffer);
    return csv?0:1;
    }catch(const std::exception& e){std::cerr<<e.what();return 1;}
}
