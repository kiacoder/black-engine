// Black Engine RHI — Vulkan backend (backend #2).
//
// Platform boundary note (Article Zero): the Vulkan loader (vulkan-1.dll) and
// the Khronos header describing its ABI are platform components — the same
// category as windows.h and d3dcompiler_47.dll. Nothing third-party is
// shipped by the engine, and no third-party code runs inside it.
//
// Shader strategy (contract §9): GLSL sources are compiled to SPIR-V at BUILD
// time (glslc from the build toolchain — same constitutional category as the
// C++ compiler). CreateShader matches the incoming canonical source by exact
// content and serves the build-time-compiled module; anything else is
// rejected honestly. General source->SPIR-V translation remains open research.
//
// v1 scope (honest): Vulkan 1.3 dynamic rendering (no legacy render passes),
// FIFO/MAILBOX present, upload-heap-style HOST_VISIBLE buffers, one swap
// chain, two frames in flight, one command encoder.

#include "rhi_vulkan.h"
#include "rhi_slot_table.h"
#include "rhi_arena_allocator.h"
#include "rhi_flat_shader_source.h"
#include "../shaders/generated/stayborough_horizon_sky.h"
#include "../shaders/generated/horizon_baked_sky.h"
#include "../shaders/black_mesh_topdown_sources.h"
#include "../shaders/black_mesh_certified_frontier_sources.h"
#include "../shaders/black_horizon_clustered_lighting_sources.h"
#include "../shaders/black_horizon_gi_trace_sources.h"
#include "../shaders/black_horizon_gi_transport_sources.h"
#include "../shaders/black_horizon_gi_receiver_sources.h"
#include "../shaders/black_horizon_gi_pack_sources.h"
#include "../shaders/black_bvg_queue_replay_sources.h"
#include "../shaders/black_horizon_gi_update_sources.h"
#include "../shaders/black_horizon_gi_publication_sources.h"
#include "../shaders/black_horizon_gi_fast_receiver_sources.h"
#include "../shaders/black_horizon_gi_blend_sources.h"
#include "../shaders/black_horizon_gi_visibility_range_sources.h"
#include "../shaders/black_horizon_gi_visibility_selective_sources.h"
#include "../shaders/black_horizon_gi_moving_transport_sources.h"
#include "../shaders/black_horizon_gi_two_bounce_sources.h"
#include "../shaders/black_horizon_gi_visibility_sources.h"
#include "../shaders/black_horizon_gi_hybrid_sources.h"
#include "../shaders/black_horizon_gi_surface_sources.h"
#include "../shaders/black_horizon_gi_adaptive_surface_sources.h"
#include "../shaders/black_horizon_gi_floor_live_sources.h"
#include "../shaders/black_horizon_gi_room_live_sources.h"
#include "../shaders/black_horizon_gi_world_sources.h"
#include "../shaders/black_cloud_solar_compute_sources.h"
#include "../shaders/black_fp32_replay_probe_sources.h"
#include "../shaders/skin_gpu_sources.h"
#include "../shaders/skin_scene_gpu_sources.h"
#include "../shaders/black_mesh_page_skin_pack_sources.h"
#include "../shaders/black_cloud_history_compute_sources.h"
#include "../shaders/black_horizon_shadow_sources.h"
#include "../shaders/black_horizon_local_shadow_live_sources.h"
#include "../shaders/black_horizon_lit_sources.h"
#include "../shaders/black_horizon_atmosphere_transmittance_sources.h"
#include "../shaders/black_horizon_atmosphere_multiscatter_sources.h"
#include "../shaders/black_horizon_atmosphere_skyview_sources.h"
#include "../shaders/black_horizon_atmosphere_aerial_sources.h"
#include "../shaders/black_horizon_atmosphere_aerial_fog_sources.h"
#include "../shaders/black_horizon_atmosphere_aerial_planetary_sources.h"
#include "../shaders/black_horizon_atmosphere_aerial_planetary_solar_sources.h"
#include "../shaders/black_horizon_atmosphere_aerial_planetary_solar_sparse_sources.h"
#include "../shaders/black_horizon_atmosphere_aerial_planetary_solar_opaque_sources.h"
#include "../shaders/black_horizon_atmosphere_aerial_planetary_solar_replay_probe_sources.h"
#include "../shaders/black_horizon_atmosphere_aerial_planetary_solar_coherent_sources.h"
#include "../shaders/black_horizon_atmosphere_aerial_planetary_solar_gradient_sources.h"
#include "../shaders/black_horizon_atmosphere_aerial_planetary_solar_empty_sources.h"
#include "../shaders/black_horizon_atmosphere_aerial_cached_sources.h"
#include "../shaders/black_horizon_atmosphere_aerial_build_sources.h"
#include "../shaders/black_horizon_atmosphere_background_sources.h"
#include "../shaders/black_horizon_matrix_sources.h"
#include "../shaders/black_horizon_material_sources.h"
#include "../shaders/black_horizon_normal_mapped_pbr_sources.h"
#include "../shaders/black_horizon_emissive_pbr_sources.h"
#include "../shaders/black_horizon_pbr_work_skip_sources.h"
#include "../shaders/black_horizon_preview_sources.h"
#include "../shaders/black_horizon_sampled_sources.h"
#include "../shaders/black_horizon_weather_per_pixel_sources.h"
#include "../shaders/black_horizon_planetary_reference_sources.h"
#include "../shaders/black_horizon_planetary_clean_sources.h"
#include "../shaders/black_cloud_planetary_cached_sources.h"
#include "../shaders/black_cloud_planetary_coherent_sources.h"
#include "../shaders/black_cloud_planetary_shared_sources.h"
#include "../shaders/black_cloud_planetary_terminate_sources.h"
#include "../shaders/black_cloud_planetary_batched_sources.h"
#include "../shaders/black_cloud_planetary_history_sources.h"
#include "../shaders/black_cloud_planetary_empty_sources.h"
#include "../shaders/black_horizon_textured_pbr_sources.h"
#include "../shaders/black_horizon_uv_normal_sources.h"
#include "../shaders/black_horizon_uv_textured_pbr_sources.h"

#ifndef VK_USE_PLATFORM_WIN32_KHR
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#include <windows.h>
#include "platform/vulkan_loader.h"
// The loader ABI header (platform component, like windows.h). vulkan_core.h
// only — vulkan.h chains Android/Bionic headers that are not MSVC-compatible.
#include <vulkan/vulkan_core.h>

// Win32 surface extension ABI subset, declared first-party: the Khronos core
// header intentionally omits platform extension declarations (they live in
// vulkan_win32.h, which chains more platform surface machinery than we need).
// These values are part of the frozen Vulkan ABI.
struct VkWin32SurfaceCreateInfoKHR {
    VkStructureType sType;
    const void* pNext;
    VkFlags flags;
    HINSTANCE hinstance;
    HWND hwnd;
};
using PFN_vkCreateWin32SurfaceKHR = VkResult(VKAPI_PTR*)(VkInstance instance,
                                                         const VkWin32SurfaceCreateInfoKHR* pCreateInfo,
                                                         const VkAllocationCallbacks* pAllocator,
                                                         VkSurfaceKHR* pSurface);
static constexpr VkStructureType kVkStructureTypeWin32SurfaceCreateInfoKHR =
    static_cast<VkStructureType>(1000009000);

#include "deferred_retirement.h"
#include "rhi_capabilities.h"
#include "material_snapshot_cache.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstring>
#include <cstdio>
#include <cwchar>
#include <limits>
#include <string>
#include <vector>
#include <atomic>
#include <functional>
#include <list>
#include <mutex>
#include <unordered_map>

namespace black::rhi {
namespace {

// Canonical v1 shader sources. MUST stay byte-identical to the "glsl" entries
// in Renderer::Impl::kShaderSources (engine/renderer.cpp) — CreateShader
// matches by exact content against these and serves the build-time SPIR-V.
constexpr char kCanonicalCompute[] = R"(#version 450
// Black-Mesh: conservative GPU hierarchy + leaf frustum culling.
layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;
struct ClusterCullInput { vec4 boundsMin; vec4 boundsMax; uvec4 draw; };
struct HierarchyNodeInput { vec4 boundsMin; vec4 boundsMax; uvec4 meta; };
struct DrawIndexedArgs {
    uint indexCountPerInstance; uint instanceCount; uint firstIndex;
    int vertexOffset; uint firstInstance;
};
layout(std430, set = 0, binding = 0) readonly buffer Clusters { ClusterCullInput clusters[]; };
layout(std430, set = 0, binding = 1) readonly buffer Frustum { vec4 planes[6]; };
layout(std430, set = 0, binding = 2) writeonly buffer Arguments { DrawIndexedArgs args[]; };
layout(std430, set = 0, binding = 3) readonly buffer Params { uint counts[2]; };
layout(std430, set = 0, binding = 4) readonly buffer Hierarchy { HierarchyNodeInput nodes[]; };
bool intersectsFrustum(vec3 boundsMin, vec3 boundsMax) {
    for (uint p = 0; p < 6; ++p) {
        vec3 positive = mix(boundsMin, boundsMax, greaterThanEqual(planes[p].xyz, vec3(0.0)));
        if (dot(planes[p].xyz, positive) + planes[p].w < 0.0) return false;
    }
    return true;
}
void main() {
    uint id = gl_GlobalInvocationID.x;
    if (id >= counts[0]) return;
    ClusterCullInput cluster = clusters[id];
    bool visible = true;
    uint parent = cluster.draw.w;
    uint visited = 0;
    while (parent != 0xffffffffu && visited < counts[1]) {
        uint safeParent = parent < counts[1] ? parent : 0u;
        if (parent >= counts[1]) { visible = false; break; }
        HierarchyNodeInput node = nodes[safeParent];
        if (!intersectsFrustum(node.boundsMin.xyz, node.boundsMax.xyz)) {
            visible = false;
            break;
        }
        parent = node.meta.x;
        ++visited;
    }
    if (parent != 0xffffffffu && visited >= counts[1]) visible = false;
    if (visible) visible = intersectsFrustum(cluster.boundsMin.xyz, cluster.boundsMax.xyz);
    args[id].indexCountPerInstance = visible ? cluster.draw.x : 0u;
    args[id].instanceCount = visible ? 1u : 0u;
    args[id].firstIndex = cluster.draw.y;
    args[id].vertexOffset = int(cluster.draw.z);
    args[id].firstInstance = 0u;
})";

// Build-time-compiled SPIR-V (engine/shaders/*.vert|frag|comp -> compiler-generated uint arrays).
static const std::uint32_t kDemoVertSpirv[] =
#include "generated/demo_vert.h"
;
static const std::uint32_t kDemoFragSpirv[] =
#include "generated/demo_frag.h"
;
static const std::uint32_t kBlackHorizonLitFragSpirv[] =
#include "generated/black_horizon_lit_frag.h"
;
static const std::uint32_t kBlackHorizonAtmosphereTransmittanceFragSpirv[] =
#include "generated/black_horizon_atmosphere_transmittance_frag.h"
;
static const std::uint32_t kBlackHorizonAtmosphereMultiscatterFragSpirv[] =
#include "generated/black_horizon_atmosphere_multiscatter_frag.h"
;
static const std::uint32_t kBlackHorizonAtmosphereSkyViewFragSpirv[] =
#include "generated/black_horizon_atmosphere_skyview_frag.h"
;
static const std::uint32_t kBlackHorizonAtmosphereAerialBuildFragSpirv[] =
#include "generated/black_horizon_atmosphere_aerial_build_frag.h"
;
static const std::uint32_t kBlackHorizonAtmosphereAerialCachedFragSpirv[] =
#include "generated/black_horizon_atmosphere_aerial_cached_frag.h"
;
static const std::uint32_t kBlackHorizonAtmosphereAerialPlanetaryEmptySolarFragSpirv[] =
#include "generated/black_horizon_atmosphere_aerial_planetary_solar_empty_frag.h"
;
static const std::uint32_t kBlackHorizonAtmosphereAerialPlanetaryGradientSolarFragSpirv[] =
#include "generated/black_horizon_atmosphere_aerial_planetary_solar_gradient_frag.h"
;
static const std::uint32_t kBlackHorizonAtmosphereAerialPlanetaryCoherentSolarFragSpirv[] =
#include "generated/black_horizon_atmosphere_aerial_planetary_solar_coherent_frag.h"
;
static const std::uint32_t kBlackHorizonAtmosphereAerialPlanetarySparseSolarFragSpirv[] =
#include "generated/black_horizon_atmosphere_aerial_planetary_solar_sparse_frag.h"
;
static const std::uint32_t kBlackHorizonAtmosphereAerialPlanetaryOpaqueSolarFragSpirv[] =
#include "generated/black_horizon_atmosphere_aerial_planetary_solar_opaque_frag.h"
;
static const std::uint32_t kBlackHorizonAtmosphereAerialPlanetaryReplayProbeSolarFragSpirv[] =
#include "generated/black_horizon_atmosphere_aerial_planetary_solar_replay_probe_frag.h"
;
static const std::uint32_t kBlackHorizonAtmosphereAerialPlanetarySolarFragSpirv[] =
#include "generated/black_horizon_atmosphere_aerial_planetary_solar_frag.h"
;
static const std::uint32_t kBlackHorizonAtmosphereAerialPlanetaryFragSpirv[] =
#include "generated/black_horizon_atmosphere_aerial_planetary_frag.h"
;
static const std::uint32_t kBlackHorizonAtmosphereAerialFogFragSpirv[] =
#include "generated/black_horizon_atmosphere_aerial_fog_frag.h"
;
static const std::uint32_t kBlackHorizonAtmosphereAerialFragSpirv[] =
#include "generated/black_horizon_atmosphere_aerial_frag.h"
;
static const std::uint32_t kBlackHorizonAtmosphereBackgroundFragSpirv[] =
#include "generated/black_horizon_atmosphere_background_frag.h"
;
static const std::uint32_t kBlackHorizonNormalVertSpirv[] =
#include "generated/black_horizon_normal_vert.h"
;
static const std::uint32_t kBlackHorizonMatrixVertSpirv[] =
#include "generated/black_horizon_matrix_vert.h"
;
static const std::uint32_t kBlackHorizonMaterialFragSpirv[] =
#include "generated/black_horizon_material_frag.h"
;
static const std::uint32_t kBlackHorizonPreviewFragSpirv[] =
#include "generated/black_horizon_preview_frag.h"
;
static const std::uint32_t kBlackHorizonSampledFragSpirv[] =
#include "generated/black_horizon_sampled_frag.h"
;
static const std::uint32_t kBlackHorizonSampledLayoutFragSpirv[] =
#include "generated/black_horizon_sampled_layout_frag.h"
;
static const std::uint32_t kBlackHorizonAddressProbeFragSpirv[] =
#include "generated/black_horizon_address_probe_frag.h"
;
static const std::uint32_t kBlackHorizonMipProbeFragSpirv[] =
#include "generated/black_horizon_mip_probe_frag.h"
;
static const std::uint32_t kBlackHorizonTextureLightFragSpirv[] =
#include "generated/black_horizon_texture_light_frag.h"
;
static const std::uint32_t kBlackHorizonWeatherDualFragSpirv[] =
#include "generated/black_horizon_weather_dual_frag.h"
;
static const std::uint32_t kBlackHorizonWeatherPerPixelFragSpirv[] =
#include "generated/black_horizon_weather_per_pixel_frag.h"
;
static const std::uint32_t kPlanetaryEmptyFragSpirv[] =
#include "generated/black_cloud_planetary_empty_frag.h"
;
static const std::uint32_t kPlanetaryHistoryFragSpirv[] =
#include "generated/black_cloud_planetary_history_frag.h"
;
static const std::uint32_t kPlanetaryHistoryBuildSpirv[] =
#include "generated/black_cloud_planetary_history_comp.h"
;
static const std::uint32_t kPlanetaryBatchedFragSpirv[] =
#include "generated/black_cloud_planetary_batched_frag.h"
;
static const std::uint32_t kPlanetaryTerminateFragSpirv[] =
#include "generated/black_cloud_planetary_terminate_frag.h"
;
static const std::uint32_t kPlanetarySharedFragSpirv[] =
#include "generated/black_cloud_planetary_shared_frag.h"
;
static const std::uint32_t kPlanetaryCoherentFragSpirv[] =
#include "generated/black_cloud_planetary_coherent_frag.h"
;
static const std::uint32_t kPlanetaryCachedFragSpirv[] =
#include "generated/black_cloud_planetary_cached_frag.h"
;
static const std::uint32_t kPlanetaryCleanFragSpirv[] =
#include "generated/black_horizon_planetary_clean_frag.h"
;
static const std::uint32_t kPlanetaryReferenceFragSpirv[] =
#include "generated/black_horizon_planetary_reference_frag.h"
;
static const std::uint32_t kBlackHorizonEnvironmentMaterialFragSpirv[] =
#include "generated/black_horizon_environment_material_frag.h"
;
static const std::uint32_t kBlackHorizonTexturedPbrFragSpirv[] =
#include "generated/black_horizon_textured_pbr_frag.h"
;
static const std::uint32_t kBlackHorizonUvNormalVertSpirv[] =
#include "generated/black_horizon_uv_normal_vert.h"
;
static const std::uint32_t kBlackHorizonUvTexturedPbrFragSpirv[] =
#include "generated/black_horizon_uv_textured_pbr_frag.h"
;
static const std::uint32_t kBlackHorizonNormalMappedPbrVertSpirv[] =
#include "generated/black_horizon_normal_mapped_pbr_vert.h"
;
static const std::uint32_t kBlackHorizonNormalMappedPbrFragSpirv[] =
#include "generated/black_horizon_normal_mapped_pbr_frag.h"
;
static const std::uint32_t kBlackHorizonUvEmissivePbrFragSpirv[] =
#include "generated/black_horizon_uv_emissive_pbr_frag.h"
;
static const std::uint32_t kBlackHorizonPbrWorkSkipFragSpirv[] =
#include "generated/black_horizon_pbr_work_skip_frag.h"
;
static const std::uint32_t kBlackHorizonNormalEmissivePbrFragSpirv[] =
#include "generated/black_horizon_normal_emissive_pbr_frag.h"
;
static const std::uint32_t kBlackHorizonHdrRadianceFragSpirv[] =
#include "generated/black_horizon_hdr_radiance_frag.h"
;
static const std::uint32_t kBlackHorizonHdrToneFragSpirv[] =
#include "generated/black_horizon_hdr_tone_frag.h"
;
static const std::uint32_t kBlackHorizonHdrSceneCompositeFragSpirv[] =
#include "generated/black_horizon_hdr_scene_composite_frag.h"
;
static const std::uint32_t kDisplayAdjustmentFragSpirv[] =
#include "generated/black_display_adjustment_frag.h"
;
static const std::uint32_t kBlackHorizonHdrSceneSpatialAAFragSpirv[] =
#include "generated/black_horizon_hdr_scene_spatial_aa_frag.h"
;
static const std::uint32_t kBlackHorizonHdrSceneFilmicFragSpirv[] =
#include "generated/black_horizon_hdr_scene_filmic_frag.h"
;
static constexpr char kGeometryResolveGlsl[] =
#include "generated/black_geometry_resolve_source.h"
;
static const std::uint32_t kGeometryResolveSpirv[] =
#include "generated/black_geometry_resolve_frag.h"
;
static constexpr char kSceneGbufferGeometricCompactPlaneGlsl[] =
#include "generated/black_scene_gbuffer_geometric_fused_compact_plane_source.h"
;
static const std::uint32_t kSceneGbufferGeometricCompactPlaneSpirv[] =
#include "generated/black_scene_gbuffer_geometric_fused_compact_plane_frag.h"
;
static constexpr char kSceneGbufferMappedCompactPlaneGlsl[] =
#include "generated/black_scene_gbuffer_mapped_fused_compact_plane_source.h"
;
static const std::uint32_t kSceneGbufferMappedCompactPlaneSpirv[] =
#include "generated/black_scene_gbuffer_mapped_fused_compact_plane_frag.h"
;
static constexpr char kSceneGbufferGeometricRasterPlaneGlsl[] =
#include "generated/black_scene_gbuffer_geometric_fused_raster_plane_source.h"
;
static const std::uint32_t kSceneGbufferGeometricRasterPlaneSpirv[] =
#include "generated/black_scene_gbuffer_geometric_fused_raster_plane_frag.h"
;
static constexpr char kSceneGbufferMappedRasterPlaneGlsl[] =
#include "generated/black_scene_gbuffer_mapped_fused_raster_plane_source.h"
;
static const std::uint32_t kSceneGbufferMappedRasterPlaneSpirv[] =
#include "generated/black_scene_gbuffer_mapped_fused_raster_plane_frag.h"
;
static constexpr char kSceneGbufferGeometricFusedGlsl[] =
#include "generated/black_scene_gbuffer_geometric_fused_source.h"
;
static const std::uint32_t kSceneGbufferGeometricFusedSpirv[] =
#include "generated/black_scene_gbuffer_geometric_fused_frag.h"
;
static constexpr char kSceneGbufferMappedFusedGlsl[] =
#include "generated/black_scene_gbuffer_mapped_fused_source.h"
;
static const std::uint32_t kSceneGbufferMappedFusedSpirv[] =
#include "generated/black_scene_gbuffer_mapped_fused_frag.h"
;
static constexpr char kSceneGbufferGeometricGlsl[] =
#include "generated/black_scene_gbuffer_geometric_source.h"
;
static const std::uint32_t kSceneGbufferGeometricSpirv[] =
#include "generated/black_scene_gbuffer_geometric_frag.h"
;
static constexpr char kSceneGbufferMappedGlsl[] =
#include "generated/black_scene_gbuffer_mapped_source.h"
;
static const std::uint32_t kSceneGbufferMappedSpirv[] =
#include "generated/black_scene_gbuffer_mapped_frag.h"
;
static constexpr char kSceneForwardGeometricGlsl[] =
#include "generated/black_scene_forward_geometric_source.h"
;
static const std::uint32_t kSceneForwardGeometricSpirv[] =
#include "generated/black_scene_forward_geometric_frag.h"
;
static constexpr char kSceneForwardMappedGlsl[] =
#include "generated/black_scene_forward_mapped_source.h"
;
static const std::uint32_t kSceneForwardMappedSpirv[] =
#include "generated/black_scene_forward_mapped_frag.h"
;
static constexpr char kSceneDeferredResolveGlsl[] =
#include "generated/black_scene_deferred_resolve_source.h"
;
static const std::uint32_t kSceneDeferredResolveSpirv[] =
#include "generated/black_scene_deferred_resolve_frag.h"
;
static constexpr char kScenePbrForwardGeometricGlsl[] =
#include "generated/black_scene_pbr_forward_geometric_source.h"
;
static const std::uint32_t kScenePbrForwardGeometricSpirv[] =
#include "generated/black_scene_pbr_forward_geometric_frag.h"
;
static constexpr char kScenePbrForwardMappedGlsl[] =
#include "generated/black_scene_pbr_forward_mapped_source.h"
;
static const std::uint32_t kScenePbrForwardMappedSpirv[] =
#include "generated/black_scene_pbr_forward_mapped_frag.h"
;
static constexpr char kScenePbrTiledResolveGlsl[] =
#include "generated/black_scene_pbr_tiled_resolve_source.h"
;
static const std::uint32_t kScenePbrTiledResolveSpirv[] =
#include "generated/black_scene_pbr_tiled_resolve_frag.h"
;
static constexpr char kScenePlanarGeomGlsl[] =
#include "generated/black_scene_planar_geometric_source.h"
;
static const std::uint32_t kScenePlanarGeomSpirv[] =
#include "generated/black_scene_planar_geometric_frag.h"
;
static constexpr char kScenePlanarMappedGlsl[] =
#include "generated/black_scene_planar_mapped_source.h"
;
static const std::uint32_t kScenePlanarMappedSpirv[] =
#include "generated/black_scene_planar_mapped_frag.h"
;
static constexpr char kSceneGlassPlanarResolveGlsl[] =
#include "generated/black_scene_glass_planar_resolve_source.h"
;
static const std::uint32_t kSceneGlassPlanarResolveSpirv[] =
#include "generated/black_scene_glass_planar_resolve_frag.h"
;
static constexpr char kSceneGlassRasterGlsl[] =
#include "generated/black_scene_glass_raster_source.h"
;
static const std::uint32_t kSceneGlassRasterSpirv[] =
#include "generated/black_scene_glass_raster_frag.h"
;
static constexpr char kSceneGlassResolveGlsl[] =
#include "generated/black_scene_glass_resolve_source.h"
;
static const std::uint32_t kSceneGlassResolveSpirv[] =
#include "generated/black_scene_glass_resolve_frag.h"
;
static constexpr char kSceneLitPlanarGeomEmptyEqualGlsl[] =
#include "generated/black_scene_lit_planar_geometric_empty_equal_source.h"
;
static const std::uint32_t kSceneLitPlanarGeomEmptyEqualSpirv[] =
#include "generated/black_scene_lit_planar_geometric_empty_equal_frag.h"
;
static constexpr char kSceneLitPlanarMappedEmptyEqualGlsl[] =
#include "generated/black_scene_lit_planar_mapped_empty_equal_source.h"
;
static const std::uint32_t kSceneLitPlanarMappedEmptyEqualSpirv[] =
#include "generated/black_scene_lit_planar_mapped_empty_equal_frag.h"
;
static constexpr char kSceneLitPlanarGeomWorkloadGlsl[] =
#include "generated/black_scene_lit_planar_geometric_workload_source.h"
;
static const std::uint32_t kSceneLitPlanarGeomWorkloadSpirv[] =
#include "generated/black_scene_lit_planar_geometric_workload_frag.h"
;
static constexpr char kSceneLitPlanarMappedWorkloadGlsl[] =
#include "generated/black_scene_lit_planar_mapped_workload_source.h"
;
static const std::uint32_t kSceneLitPlanarMappedWorkloadSpirv[] =
#include "generated/black_scene_lit_planar_mapped_workload_frag.h"
;
static constexpr char kSceneLitPlanarGeomZeroEqualGlsl[] =
#include "generated/black_scene_lit_planar_geometric_zero_equal_source.h"
;
static const std::uint32_t kSceneLitPlanarGeomZeroEqualSpirv[] =
#include "generated/black_scene_lit_planar_geometric_zero_equal_frag.h"
;
static constexpr char kSceneLitPlanarMappedZeroEqualGlsl[] =
#include "generated/black_scene_lit_planar_mapped_zero_equal_source.h"
;
static const std::uint32_t kSceneLitPlanarMappedZeroEqualSpirv[] =
#include "generated/black_scene_lit_planar_mapped_zero_equal_frag.h"
;
static constexpr char kSceneLitPlanarGeomVectorEqualGlsl[] =
#include "generated/black_scene_lit_planar_geometric_vector_equal_source.h"
;
static const std::uint32_t kSceneLitPlanarGeomVectorEqualSpirv[] =
#include "generated/black_scene_lit_planar_geometric_vector_equal_frag.h"
;
static constexpr char kSceneLitPlanarMappedVectorEqualGlsl[] =
#include "generated/black_scene_lit_planar_mapped_vector_equal_source.h"
;
static const std::uint32_t kSceneLitPlanarMappedVectorEqualSpirv[] =
#include "generated/black_scene_lit_planar_mapped_vector_equal_frag.h"
;
static constexpr char kSceneLitPlanarGeomDepthGlsl[] =
#include "generated/black_scene_lit_planar_geometric_depth_source.h"
;
static const std::uint32_t kSceneLitPlanarGeomDepthSpirv[] =
#include "generated/black_scene_lit_planar_geometric_depth_frag.h"
;
static constexpr char kSceneLitPlanarGeomEqualGlsl[] =
#include "generated/black_scene_lit_planar_geometric_equal_source.h"
;
static const std::uint32_t kSceneLitPlanarGeomEqualSpirv[] =
#include "generated/black_scene_lit_planar_geometric_equal_frag.h"
;
static constexpr char kSceneLitPlanarMappedDepthGlsl[] =
#include "generated/black_scene_lit_planar_mapped_depth_source.h"
;
static const std::uint32_t kSceneLitPlanarMappedDepthSpirv[] =
#include "generated/black_scene_lit_planar_mapped_depth_frag.h"
;
static constexpr char kSceneLitPlanarMappedEqualGlsl[] =
#include "generated/black_scene_lit_planar_mapped_equal_source.h"
;
static const std::uint32_t kSceneLitPlanarMappedEqualSpirv[] =
#include "generated/black_scene_lit_planar_mapped_equal_frag.h"
;
static constexpr char kSceneLitPlanarGeomGlsl[] =
#include "generated/black_scene_lit_planar_geometric_source.h"
;
static const std::uint32_t kSceneLitPlanarGeomSpirv[] =
#include "generated/black_scene_lit_planar_geometric_frag.h"
;
static constexpr char kSceneLitPlanarMappedGlsl[] =
#include "generated/black_scene_lit_planar_mapped_source.h"
;
static const std::uint32_t kSceneLitPlanarMappedSpirv[] =
#include "generated/black_scene_lit_planar_mapped_frag.h"
;
static constexpr char kScenePbrGiSentinelCacheGlsl[] =
#include "generated/black_scene_pbr_gi_sentinel_cache_resolve_source.h"
;
static const std::uint32_t kScenePbrGiSentinelCacheSpirv[] =
#include "generated/black_scene_pbr_gi_sentinel_cache_resolve_frag.h"
;
static constexpr char kScenePbrGiTraversalTelemetryGlsl[] =
#include "generated/black_scene_pbr_gi_traversal_telemetry_resolve_source.h"
;
static const std::uint32_t kScenePbrGiTraversalTelemetrySpirv[] =
#include "generated/black_scene_pbr_gi_traversal_telemetry_resolve_frag.h"
;
static constexpr char kBvgLiveReceiverGlsl[]=
#include "generated/black_bvg_live_queue_receiver_source.h"
;
static const std::uint32_t kBvgLiveReceiverSpirv[]=
#include "generated/black_bvg_live_queue_receiver_frag.h"
;
static constexpr char kArea16QueueGlsl[]=
#include "generated/black_bvg_live_queue_resolve_area16_source.h"
;
static const std::uint32_t kArea16QueueSpirv[]=
#include "generated/black_bvg_live_queue_resolve_area16_frag.h"
;
static constexpr char kArea16ZeroGlsl[]=
#include "generated/black_scene_pbr_gi_warped_triangle_resolve_area16_source.h"
;
static const std::uint32_t kArea16ZeroSpirv[]=
#include "generated/black_scene_pbr_gi_warped_triangle_resolve_area16_frag.h"
;
static constexpr char kArea16GeomGlsl[]=
#include "generated/black_scene_lit_planar_geometric_equal_area16_source.h"
;
static const std::uint32_t kArea16GeomSpirv[]=
#include "generated/black_scene_lit_planar_geometric_equal_area16_frag.h"
;
static constexpr char kArea16MappedGlsl[]=
#include "generated/black_scene_lit_planar_mapped_equal_area16_source.h"
;
static const std::uint32_t kArea16MappedSpirv[]=
#include "generated/black_scene_lit_planar_mapped_equal_area16_frag.h"
;
static constexpr char kBvgLiveResolveGlsl[]=
#include "generated/black_bvg_live_queue_resolve_source.h"
;
static const std::uint32_t kBvgLiveResolveSpirv[]=
#include "generated/black_bvg_live_queue_resolve_frag.h"
;
static constexpr char kBvgLiveResetGlsl[]=
#include "generated/black_bvg_live_queue_reset_source.h"
;
static const std::uint32_t kBvgLiveResetSpirv[]=
#include "generated/black_bvg_live_queue_reset_comp.h"
;
static constexpr char kBvgLiveParallelPrefixGlsl[]=
#include "generated/black_bvg_live_queue_parallel_prefix_source.h"
;
static const std::uint32_t kBvgLiveParallelPrefixSpirv[]=
#include "generated/black_bvg_live_queue_parallel_prefix_comp.h"
;
static constexpr char kBvgLiveVectorTraceGlsl[]=
#include "generated/black_bvg_live_queue_vector_trace_source.h"
;
static const std::uint32_t kBvgLiveVectorTraceSpirv[]=
#include "generated/black_bvg_live_queue_vector_trace_comp.h"
;
static constexpr char kBvgLiveWeightedClassifyGlsl[]=
#include "generated/black_bvg_live_queue_weighted_classify_source.h"
;
static const std::uint32_t kBvgLiveWeightedClassifySpirv[]=
#include "generated/black_bvg_live_queue_weighted_classify_comp.h"
;
static constexpr char kBvgLiveCompactClassifyGlsl[]=
#include "generated/black_bvg_live_queue_compact_classify_source.h"
;
static const std::uint32_t kBvgLiveCompactClassifySpirv[]=
#include "generated/black_bvg_live_queue_compact_classify_comp.h"
;
static constexpr char kBvgLiveCompactScatterGlsl[]=
#include "generated/black_bvg_live_queue_compact_scatter_source.h"
;
static const std::uint32_t kBvgLiveCompactScatterSpirv[]=
#include "generated/black_bvg_live_queue_compact_scatter_comp.h"
;
static constexpr char kBvgLiveFusedClassifyGlsl[]=
#include "generated/black_bvg_live_queue_fused_classify_source.h"
;
static const std::uint32_t kBvgLiveFusedClassifySpirv[]=
#include "generated/black_bvg_live_queue_fused_classify_comp.h"
;
static constexpr char kBvgLiveFusedTraceGlsl[]=
#include "generated/black_bvg_live_queue_fused_trace_source.h"
;
static const std::uint32_t kBvgLiveFusedTraceSpirv[]=
#include "generated/black_bvg_live_queue_fused_trace_comp.h"
;
static constexpr char kBvgLiveDirectClassifyGlsl[]=
#include "generated/black_bvg_live_queue_direct_classify_source.h"
;
static const std::uint32_t kBvgLiveDirectClassifySpirv[]=
#include "generated/black_bvg_live_queue_direct_classify_comp.h"
;
static constexpr char kBvgLiveDirectTraceGlsl[]=
#include "generated/black_bvg_live_queue_direct_trace_source.h"
;
static const std::uint32_t kBvgLiveDirectTraceSpirv[]=
#include "generated/black_bvg_live_queue_direct_trace_comp.h"
;
static constexpr char kBvgBiasCapGlsl[]=
#include "generated/black_bvg_live_queue_bias_cap_source.h"
;
static const std::uint32_t kBvgBiasCapSpirv[]=
#include "generated/black_bvg_live_queue_bias_cap_frag.h"
;
static constexpr char kBvgLiveClassifyGlsl[]=
#include "generated/black_bvg_live_queue_classify_source.h"
;
static const std::uint32_t kBvgLiveClassifySpirv[]=
#include "generated/black_bvg_live_queue_classify_comp.h"
;
static constexpr char kBvgLivePrefixGlsl[]=
#include "generated/black_bvg_live_queue_prefix_source.h"
;
static const std::uint32_t kBvgLivePrefixSpirv[]=
#include "generated/black_bvg_live_queue_prefix_comp.h"
;
static constexpr char kBvgLiveScatterGlsl[]=
#include "generated/black_bvg_live_queue_scatter_source.h"
;
static const std::uint32_t kBvgLiveScatterSpirv[]=
#include "generated/black_bvg_live_queue_scatter_comp.h"
;
static constexpr char kBvgLiveTraceGlsl[]=
#include "generated/black_bvg_live_queue_trace_source.h"
;
static const std::uint32_t kBvgLiveTraceSpirv[]=
#include "generated/black_bvg_live_queue_trace_comp.h"
;
static constexpr char kScenePbrGiFallbackFineGlsl[] =
#include "generated/black_scene_pbr_gi_fallback_fine_resolve_source.h"
;
static const std::uint32_t kScenePbrGiFallbackFineSpirv[] =
#include "generated/black_scene_pbr_gi_fallback_fine_resolve_frag.h"
;
static constexpr char kScenePbrGiFallbackShellGlsl[] =
#include "generated/black_scene_pbr_gi_fallback_shell_resolve_source.h"
;
static const std::uint32_t kScenePbrGiFallbackShellSpirv[] =
#include "generated/black_scene_pbr_gi_fallback_shell_resolve_frag.h"
;
static constexpr char kScenePbrGiProfileToggleGlsl[] =
#include "generated/black_scene_pbr_gi_profile_toggle_resolve_source.h"
;
static const std::uint32_t kScenePbrGiProfileToggleSpirv[] =
#include "generated/black_scene_pbr_gi_profile_toggle_resolve_frag.h"
;
static constexpr char kScenePbrGiProfileNoFallbackGlsl[] =
#include "generated/black_scene_pbr_gi_profile_no_fallback_resolve_source.h"
;
static const std::uint32_t kScenePbrGiProfileNoFallbackSpirv[] =
#include "generated/black_scene_pbr_gi_profile_no_fallback_resolve_frag.h"
;
static constexpr char kScenePbrGiWarpedTriangleGlsl[] =
#include "generated/black_scene_pbr_gi_warped_triangle_resolve_source.h"
;
static const std::uint32_t kScenePbrGiWarpedTriangleSpirv[] =
#include "generated/black_scene_pbr_gi_warped_triangle_resolve_frag.h"
;
static constexpr char kScenePbrGiTriangleGlsl[] =
#include "generated/black_scene_pbr_gi_triangle_resolve_source.h"
;
static const std::uint32_t kScenePbrGiTriangleSpirv[] =
#include "generated/black_scene_pbr_gi_triangle_resolve_frag.h"
;
static constexpr char kScenePbrGiOrientedGridEarlyGlsl[] =
#include "generated/black_scene_pbr_gi_oriented_grid_early_resolve_source.h"
;
static const std::uint32_t kScenePbrGiOrientedGridEarlySpirv[] =
#include "generated/black_scene_pbr_gi_oriented_grid_early_resolve_frag.h"
;
static constexpr char kScenePbrGiOrientedGridGlsl[] =
#include "generated/black_scene_pbr_gi_oriented_grid_resolve_source.h"
;
static const std::uint32_t kScenePbrGiOrientedGridSpirv[] =
#include "generated/black_scene_pbr_gi_oriented_grid_resolve_frag.h"
;
static constexpr char kScenePbrGiOrientedGlsl[] =
#include "generated/black_scene_pbr_gi_oriented_resolve_source.h"
;
static const std::uint32_t kScenePbrGiOrientedSpirv[] =
#include "generated/black_scene_pbr_gi_oriented_resolve_frag.h"
;
static constexpr char kScenePbrGiLocalMetricGlsl[] =
#include "generated/black_scene_pbr_gi_local_metric_resolve_source.h"
;
static const std::uint32_t kScenePbrGiLocalMetricSpirv[] =
#include "generated/black_scene_pbr_gi_local_metric_resolve_frag.h"
;
static constexpr char kScenePbrGiResolveGlsl[] =
#include "generated/black_scene_pbr_gi_resolve_source.h"
;
static const std::uint32_t kScenePbrGiResolveSpirv[] =
#include "generated/black_scene_pbr_gi_resolve_frag.h"
;
static constexpr char kSceneEmissiveRasterGlsl[] =
#include "generated/black_scene_emissive_raster_source.h"
;
static const std::uint32_t kSceneEmissiveRasterSpirv[] =
#include "generated/black_scene_emissive_raster_frag.h"
;
static constexpr char kScenePbrEmissiveResolveGlsl[] =
#include "generated/black_scene_pbr_emissive_resolve_source.h"
;
static const std::uint32_t kScenePbrEmissiveResolveSpirv[] =
#include "generated/black_scene_pbr_emissive_resolve_frag.h"
;
static constexpr char kScenePbrLocalShadowResolveGlsl[] =
#include "generated/black_scene_pbr_local_shadow_resolve_source.h"
;
static const std::uint32_t kScenePbrLocalShadowResolveSpirv[] =
#include "generated/black_scene_pbr_local_shadow_resolve_frag.h"
;
static constexpr char kSceneSunVisibilityGlsl[] =
#include "generated/black_scene_sun_visibility_source.h"
;
static const std::uint32_t kSceneSunVisibilitySpirv[] =
#include "generated/black_scene_sun_visibility_frag.h"
;
static constexpr char kScenePbrShadowResolveGlsl[] =
#include "generated/black_scene_pbr_shadow_resolve_source.h"
;
static const std::uint32_t kScenePbrShadowResolveSpirv[] =
#include "generated/black_scene_pbr_shadow_resolve_frag.h"
;
static constexpr char kScenePbrAxisResolveGlsl[] =
#include "generated/black_scene_pbr_axis_resolve_source.h"
;
static const std::uint32_t kScenePbrAxisResolveSpirv[] =
#include "generated/black_scene_pbr_axis_resolve_frag.h"
;
static constexpr char kScenePbrClusteredResolveGlsl[] =
#include "generated/black_scene_pbr_clustered_resolve_source.h"
;
static const std::uint32_t kScenePbrClusteredResolveSpirv[] =
#include "generated/black_scene_pbr_clustered_resolve_frag.h"
;
static constexpr char kScenePbrResolveGlsl[] =
#include "generated/black_scene_pbr_resolve_source.h"
;
static const std::uint32_t kScenePbrResolveSpirv[] =
#include "generated/black_scene_pbr_resolve_frag.h"
;
static constexpr char kGeometryBufferGlsl[] =
#include "generated/black_geometry_buffer_source.h"
;
static const std::uint32_t kGeometryBufferSpirv[] =
#include "generated/black_geometry_buffer_frag.h"
;
static constexpr char kTemporalResolveGlsl[] =
#include "generated/black_horizon_temporal_resolve_source.h"
;
static const std::uint32_t kTemporalResolveSpirv[] =
#include "generated/black_horizon_temporal_resolve_frag.h"
;
static const std::uint32_t kBlackHorizonHdrSceneBloomFragSpirv[] =
#include "generated/black_horizon_hdr_scene_bloom_frag.h"
;
static const std::uint32_t kBlackHorizonCubeLod0FragSpirv[] =
#include "generated/black_horizon_cube_lod0_frag.h"
;
static const std::uint32_t kBlackHorizonCubeLod1FragSpirv[] =
#include "generated/black_horizon_cube_lod1_frag.h"
;
static const std::uint32_t kBlackHorizonNormalFragSpirv[] =
#include "generated/black_horizon_normal_frag.h"
;
static const std::uint32_t kBlackMeshCullSpirv[] =
#include "generated/black_mesh_cull_comp.h"
;

static const std::uint32_t kBlackMeshHierarchyCullSpirv[] =
#include "generated/black_mesh_hierarchy_cull_comp.h"
;
static const std::uint32_t kBlackMeshLodSelectSpirv[] =
#include "generated/black_mesh_lod_select_comp.h"
;
static const std::uint32_t kBlackMeshCertifiedFrontierSpirv[] =
#include "generated/black_mesh_certified_frontier_comp.h"
;
static const std::uint32_t kBlackMeshCertifiedResidentArgsSpirv[] =
#include "generated/black_mesh_certified_resident_args_comp.h"
;
static const std::uint32_t kBlackMeshPageRequestsSpirv[] =
#include "generated/black_mesh_page_requests_comp.h"
;
static const std::uint32_t kBlackMeshHzbReduceSpirv[] =
#include "generated/black_mesh_hzb_reduce_comp.h"
;
static const std::uint32_t kLocalLightTexturedPixelSpirv[] =
#include "generated/black_horizon_local_light_textured_frag.h"
;
static const std::uint32_t kLocalLightNormalPixelSpirv[] =
#include "generated/black_horizon_local_light_normal_frag.h"
;
static const std::uint32_t kLocalLightEmissivePixelSpirv[] =
#include "generated/black_horizon_local_light_emissive_frag.h"
;
static const std::uint32_t kLocalLightPbrPixelSpirv[] =
#include "generated/black_horizon_local_light_pbr_frag.h"
;
static const std::uint32_t kShadowClipmapVertexSpirv[] =
#include "generated/black_horizon_shadow_clipmap_vertex_vert.h"
;
static const std::uint32_t kShadowMaskVertexSpirv[] =
#include "generated/black_horizon_shadow_mask_vertex_vert.h"
;
static const std::uint32_t kShadowMaskPixelSpirv[] =
#include "generated/black_horizon_shadow_mask_pixel_frag.h"
;
static const std::uint32_t kShadowPageVertexSpirv[] =
#include "generated/black_horizon_shadow_page_vertex_vert.h"
;
static const std::uint32_t kLocalShadowTexturedPixelSpirv[] =
#include "generated/black_horizon_local_shadow_textured_frag.h"
;
static const std::uint32_t kSunClipmapTexturedPixelSpirv[] =
#include "generated/black_horizon_sun_clipmap_textured_frag.h"
;
static const std::uint32_t kLocalShadowNormalPixelSpirv[] =
#include "generated/black_horizon_local_shadow_normal_frag.h"
;
static const std::uint32_t kSunClipmapNormalPixelSpirv[] =
#include "generated/black_horizon_sun_clipmap_normal_frag.h"
;
static const std::uint32_t kLocalShadowEmissivePixelSpirv[] =
#include "generated/black_horizon_local_shadow_emissive_frag.h"
;
static const std::uint32_t kSunClipmapEmissivePixelSpirv[] =
#include "generated/black_horizon_sun_clipmap_emissive_frag.h"
;
static const std::uint32_t kLocalShadowPbrPixelSpirv[] =
#include "generated/black_horizon_local_shadow_pbr_frag.h"
;
static const std::uint32_t kSunClipmapPbrPixelSpirv[] =
#include "generated/black_horizon_sun_clipmap_pbr_frag.h"
;
static const std::uint32_t kSunShadowTexturedPixelSpirv[] =
#include "generated/black_horizon_sun_shadow_textured_frag.h"
;
static const std::uint32_t kSunShadowNormalPixelSpirv[] =
#include "generated/black_horizon_sun_shadow_normal_frag.h"
;
static const std::uint32_t kSunShadowEmissivePixelSpirv[] =
#include "generated/black_horizon_sun_shadow_emissive_frag.h"
;
static const std::uint32_t kSunShadowPbrPixelSpirv[] =
#include "generated/black_horizon_sun_shadow_pbr_frag.h"
;
static const std::uint32_t kShadowClipmapPixelSpirv[] =
#include "generated/black_horizon_shadow_clipmap_pixel_frag.h"
;
static const std::uint32_t kGiWorldTexturedPixelSpirv[] =
#include "generated/black_horizon_gi_world_textured_frag.h"
;
static const std::uint32_t kGiWorldTexturedNoReflectionPixelSpirv[] =
#include "generated/black_horizon_gi_world_textured_no_reflection_frag.h"
;
static const std::uint32_t kGiWorldTexturedCandidatesPixelSpirv[] =
#include "generated/black_horizon_gi_world_textured_candidates_frag.h"
;
static const std::uint32_t kGiWorldTexturedCandidatesReflectionPixelSpirv[] =
#include "generated/black_horizon_gi_world_textured_candidates_reflection_frag.h"
;
static const std::uint32_t kGiWorldTexturedPenumbraPixelSpirv[] =
#include "generated/black_horizon_gi_world_textured_penumbra_frag.h"
;
static const std::uint32_t kGiWorldTexturedPenumbraNoReflectionPixelSpirv[] =
#include "generated/black_horizon_gi_world_textured_penumbra_no_reflection_frag.h"
;
static const std::uint32_t kGiRoomTexturedPixelSpirv[] =
#include "generated/black_horizon_gi_room_textured_frag.h"
;
static const std::uint32_t kGiWorldNormalPixelSpirv[] =
#include "generated/black_horizon_gi_world_normal_frag.h"
;
static const std::uint32_t kGiWorldNormalNoReflectionPixelSpirv[] =
#include "generated/black_horizon_gi_world_normal_no_reflection_frag.h"
;
static const std::uint32_t kGiWorldNormalCandidatesPixelSpirv[] =
#include "generated/black_horizon_gi_world_normal_candidates_frag.h"
;
static const std::uint32_t kGiWorldNormalCandidatesReflectionPixelSpirv[] =
#include "generated/black_horizon_gi_world_normal_candidates_reflection_frag.h"
;
static const std::uint32_t kGiWorldNormalPenumbraPixelSpirv[] =
#include "generated/black_horizon_gi_world_normal_penumbra_frag.h"
;
static const std::uint32_t kGiWorldNormalPenumbraNoReflectionPixelSpirv[] =
#include "generated/black_horizon_gi_world_normal_penumbra_no_reflection_frag.h"
;
static const std::uint32_t kGiRoomNormalPixelSpirv[] =
#include "generated/black_horizon_gi_room_normal_frag.h"
;
static const std::uint32_t kGiWorldEmissivePixelSpirv[] =
#include "generated/black_horizon_gi_world_emissive_frag.h"
;
static const std::uint32_t kGiWorldEmissiveNoReflectionPixelSpirv[] =
#include "generated/black_horizon_gi_world_emissive_no_reflection_frag.h"
;
static const std::uint32_t kGiWorldEmissiveCandidatesPixelSpirv[] =
#include "generated/black_horizon_gi_world_emissive_candidates_frag.h"
;
static const std::uint32_t kGiWorldEmissiveCandidatesReflectionPixelSpirv[] =
#include "generated/black_horizon_gi_world_emissive_candidates_reflection_frag.h"
;
static const std::uint32_t kGiWorldEmissivePenumbraPixelSpirv[] =
#include "generated/black_horizon_gi_world_emissive_penumbra_frag.h"
;
static const std::uint32_t kGiWorldEmissivePenumbraNoReflectionPixelSpirv[] =
#include "generated/black_horizon_gi_world_emissive_penumbra_no_reflection_frag.h"
;
static const std::uint32_t kGiRoomEmissivePixelSpirv[] =
#include "generated/black_horizon_gi_room_emissive_frag.h"
;
static const std::uint32_t kGiWorldPbrPixelSpirv[] =
#include "generated/black_horizon_gi_world_pbr_frag.h"
;
static const std::uint32_t kGiWorldPbrNoReflectionPixelSpirv[] =
#include "generated/black_horizon_gi_world_pbr_no_reflection_frag.h"
;
static const std::uint32_t kGiWorldPbrCandidatesPixelSpirv[] =
#include "generated/black_horizon_gi_world_pbr_candidates_frag.h"
;
static const std::uint32_t kGiWorldPbrCandidatesReflectionPixelSpirv[] =
#include "generated/black_horizon_gi_world_pbr_candidates_reflection_frag.h"
;
static const std::uint32_t kGiWorldPbrPenumbraPixelSpirv[] =
#include "generated/black_horizon_gi_world_pbr_penumbra_frag.h"
;
static const std::uint32_t kGiWorldPbrPenumbraNoReflectionPixelSpirv[] =
#include "generated/black_horizon_gi_world_pbr_penumbra_no_reflection_frag.h"
;
static const std::uint32_t kGiRoomPbrPixelSpirv[] =
#include "generated/black_horizon_gi_room_pbr_frag.h"
;
static const std::uint32_t kGiFloorNormalPixelSpirv[] =
#include "generated/black_horizon_gi_floor_normal_frag.h"
;
static const std::uint32_t kGiFloorPbrPixelSpirv[] =
#include "generated/black_horizon_gi_floor_pbr_frag.h"
;
static const std::uint32_t kGiAdaptiveSurfacePixelSpirv[] =
#include "generated/black_horizon_gi_adaptive_surface_frag.h"
;
static const std::uint32_t kGiSurfacePixelSpirv[] =
#include "generated/black_horizon_gi_surface_frag.h"
;
static const std::uint32_t kPointShadowReceiverPixelSpirv[] =
#include "generated/black_horizon_point_shadow_receiver_pixel_frag.h"
;
static const std::uint32_t kShadowAtlasReceiverPixelSpirv[] =
#include "generated/black_horizon_shadow_atlas_receiver_pixel_frag.h"
;
static const std::uint32_t kShadowReceiverPixelSpirv[] =
#include "generated/black_horizon_shadow_receiver_pixel_frag.h"
;
static const std::uint32_t kShadowPagePixelSpirv[] =
#include "generated/black_horizon_shadow_page_pixel_frag.h"
;
static const std::uint32_t kClusterAxisRasterPixelSpirv[] =
#include "generated/black_horizon_cluster_axis_raster_frag.h"
;
static const std::uint32_t kLocalLightTransformSpirv[] =
#include "generated/black_horizon_local_light_transform_comp.h"
;
static const std::uint32_t kClusterAxisAssignSpirv[] =
#include "generated/black_horizon_cluster_axis_assign_comp.h"
;
static const std::uint32_t kClusterAxisEvaluateSpirv[] =
#include "generated/black_horizon_cluster_axis_evaluate_comp.h"
;
static const std::uint32_t kCloudHistoryBuildSpirv[] =
#include "generated/black_cloud_history_build_comp.h"
;
static const std::uint32_t kCloudHistoryValidateSpirv[] =
#include "generated/black_cloud_history_validate_comp.h"
;
static const std::uint32_t kSolarLookupComputeSpirv[] =
#include "generated/black_cloud_solar_lookup_comp.h"
;
static const std::uint32_t kFp32ReplayUboSpirv[] =
#include "generated/black_fp32_replay_probe_ubo_frag.h"
;
static const std::uint32_t kFp32ReplayDependencySpirv[] =
#include "generated/black_fp32_replay_probe_dependency_frag.h"
;
static const std::uint32_t kFp32ReplayProducerSpirv[] =
#include "generated/black_fp32_replay_probe_producer_comp.h"
;
static const std::uint32_t kFp32ReplayMultiSpirv[] =
#include "generated/black_fp32_replay_probe_multi_frag.h"
;
static const std::uint32_t kFp32ReplayNestedSpirv[] =
#include "generated/black_fp32_replay_probe_nested_frag.h"
;
static const std::uint32_t kFp32ReplayFragmentSpirv[] =
#include "generated/black_fp32_replay_probe_frag.h"
;
static const std::uint32_t kSkinSceneSpirv[] =
#include "generated/skin_scene_gpu_comp.h"
;
const std::uint32_t kPageSkinPackSpirv[] =
#include "generated/black_mesh_page_skin_pack_comp.h"
;

static const std::uint32_t kSkinGpuSpirv[] =
#include "generated/skin_gpu_comp.h"
;
static const std::uint32_t kFp32ReplayProbeSpirv[] =
#include "generated/black_fp32_replay_probe_comp.h"
;
static const std::uint32_t kSolarColumnComputeSpirv[] =
#include "generated/black_cloud_solar_compute_comp.h"
;
static const std::uint32_t kGiHybridComputeSpirv[] =
#include "generated/black_horizon_gi_hybrid_comp.h"
;
static const std::uint32_t kGiVisibilityBakeComputeSpirv[] =
#include "generated/black_horizon_gi_visibility_bake_comp.h"
;
static const std::uint32_t kGiVisibilitySampleComputeSpirv[] =
#include "generated/black_horizon_gi_visibility_sample_comp.h"
;
static const std::uint32_t kGiPublicationPixelSpirv[] =
#include "generated/black_horizon_gi_publication_frag.h"
;
static const std::uint32_t kGiFastTransportComputeSpirv[] =
#include "generated/black_horizon_gi_fast_transport_comp.h"
;
static const std::uint32_t kGiVisibilityComputeSpirv[] =
#include "generated/black_horizon_gi_visibility_comp.h"
;
static const std::uint32_t kGiTwoBounceTransportSpirv[] =
#include "generated/black_horizon_gi_two_bounce_comp.h"
;
static const std::uint32_t kGiWorldTwoBounceTransportSpirv[] =
#include "generated/black_horizon_gi_world_two_bounce_comp.h"
;
static const std::uint32_t kGiMovingTransportSpirv[] =
#include "generated/black_horizon_gi_moving_transport_comp.h"
;
static const std::uint32_t kGiVisibilitySelectiveSpirv[] =
#include "generated/black_horizon_gi_visibility_selective_comp.h"
;
static const std::uint32_t kGiVisibilityRangeSpirv[] =
#include "generated/black_horizon_gi_visibility_range_comp.h"
;
static const std::uint32_t kGiBlendComputeSpirv[] =
#include "generated/black_horizon_gi_blend_comp.h"
;
static const std::uint32_t kGiFastReceiverComputeSpirv[] =
#include "generated/black_horizon_gi_fast_receiver_comp.h"
;
static const std::uint32_t kGiUpdateTransportComputeSpirv[] =
#include "generated/black_horizon_gi_update_transport_comp.h"
;
static const std::uint32_t kGiUpdateReceiverComputeSpirv[] =
#include "generated/black_horizon_gi_update_receiver_comp.h"
;
static const std::uint32_t kGiUpdateStatusComputeSpirv[] =
#include "generated/black_horizon_gi_update_status_comp.h"
;
static const std::uint32_t kGiPackComputeSpirv[] =
#include "generated/black_horizon_gi_pack_comp.h"
;
static const std::uint32_t kBvgQueueReplaySpirv[] =
#include "generated/black_bvg_queue_replay_comp.h"
;
static const std::uint32_t kGiReceiverComputeSpirv[] =
#include "generated/black_horizon_gi_receiver_comp.h"
;
static const std::uint32_t kGiTransportComputeSpirv[] =
#include "generated/black_horizon_gi_transport_comp.h"
;
static const std::uint32_t kGiTraceComputeSpirv[] =
#include "generated/black_horizon_gi_trace_comp.h"
;
static const std::uint32_t kClusteredLightingComputeSpirv[] =
#include "generated/black_horizon_clustered_lighting_comp.h"
;
static const std::uint32_t kBlackMeshHzbQuerySpirv[] =
#include "generated/black_mesh_hzb_query_comp.h"
;
static const std::uint32_t kBlackMeshHierarchyCullVulkanHlslSpirv[] =
#include "generated/black_mesh_hierarchy_cull_vulkan_hlsl_spv.h"
;
static const std::uint32_t kBlackMeshLeafCullSpirv[] =
#include "generated/black_mesh_leaf_cull_comp.h"
;
static const std::uint32_t kBlackMeshLeafCullVulkanHlslSpirv[] =
#include "generated/black_mesh_leaf_cull_vulkan_hlsl_spv.h"
;

constexpr std::uint32_t kFramesInFlight = 2;
// Descriptor snapshots are immutable after dispatch recording. Grow them in
// small per-frame-slot pages and recycle a slot only after its fence completes;
// this keeps tiny scenes cheap without imposing an accidental scene-size cap.
constexpr std::uint32_t kComputeDescriptorPageSets = 256;

// ---------------------------------------------------------------------------
// Generation-checked slot storage. Index 0 is reserved as the null handle.
// ---------------------------------------------------------------------------
using detail::SlotTable;
using detail::InvalidSlotHandle;

// Everything destroyable hangs off one retirement object so the fence-tagged
// policy (same semantics as the D3D12 backend) can free any of them.
struct GpuObject {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkShaderModule shaderModule = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkDescriptorSetLayout descriptorSetLayout = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool = VK_NULL_HANDLE;
    VkSampler sampler = VK_NULL_HANDLE;
    bool operator==(const GpuObject&) const = default;
};
struct GpuObjectHash {
    std::size_t operator()(const GpuObject& object) const noexcept {
        std::size_t h=0;
        const auto add=[&](auto value) {
            h^=std::hash<decltype(value)>{}(value)+std::size_t(0x9e3779b9u)+(h<<6)+(h>>2);
        };
        add(object.buffer);add(object.memory);add(object.image);add(object.view);
        add(object.shaderModule);add(object.pipeline);add(object.layout);
        add(object.descriptorSetLayout);add(object.descriptorPool);add(object.sampler);
        return h;
    }
};

struct BufferEntry {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    std::uint64_t sizeBytes = 0;
};
struct TextureEntry {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    bool laidOut = false;
};
struct ShaderEntry {
    VkShaderModule module = VK_NULL_HANDLE;
};
struct PipelineEntry {
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
};
struct SwapChainEntry {
    VkSwapchainKHR swapChain = VK_NULL_HANDLE;
    std::vector<VkImage> images;
    std::vector<VkImageView> views;
    std::vector<VkBool32> firstUse;
    std::uint32_t imageCount = 0;
};

class VulkanDevice final : public IDevice {
    struct PipelineEntry;
    struct ComputePipelineEntry;
public:
    ~VulkanDevice() override {
        if (device_) {
            // The logical device can exist before initialization has loaded
            // all device entry points. No children are created before the
            // required cleanup procs have been validated.
            const VkResult idle = vkDeviceWaitIdle_ ? vkDeviceWaitIdle_(device_) : VK_ERROR_INITIALIZATION_FAILED;
            if (idle == VK_SUCCESS) SavePipelineCacheToDisk();
            ReleaseSwapChainObjects(swapChainObjects_);
            for (auto& slab : pendingOverflowUploads_) ReleaseOverflowUpload(slab);
            for (auto& slab : recordedOverflowUploads_) ReleaseOverflowUpload(slab);
            pendingOverflowUploads_.clear();
            recordedOverflowUploads_.clear();
            // The device is idle, so even objects retired before a submission
            // can be released safely during shutdown.
            retired_.TagPendingWith(0u);
            SweepRetired(UINT64_MAX);
            // Destroy any active persistent mappings before their backing
            // memory and any still-live shared heap after its placed images.
            if (vkUnmapMemory_)
                buffers_.ForEachOccupied([&](auto& entry) {
                    if (entry.persistentMapped && entry.memory) {
                        vkUnmapMemory_(device_, entry.memory);
                        entry.persistentMapped = nullptr;
                    }
                });
            for (auto& object : liveObjects_) ReleaseObject(object);
            liveObjects_.clear();
            liveObjectIndex_.clear();
            // Cached samplers outlive every pipeline/descriptor and retired child.
            for (auto sampler : graphicsSamplers_)
                if (sampler) vkDestroySampler_(device_,sampler,nullptr);
            if (vkFreeMemory_)
                textureHeaps_.ForEachOccupied([&](auto& heap) {
                    if (heap.memory) {
                        vkFreeMemory_(device_, heap.memory, nullptr);
                        heap.memory = VK_NULL_HANDLE;
                    }
                });
        }
        if (timestampQueryPool_ && vkDestroyQueryPool_)
            vkDestroyQueryPool_(device_, timestampQueryPool_, nullptr);
        timestampQueryPool_ = VK_NULL_HANDLE;
        if (pipelineCache_ && vkDestroyPipelineCache_) {
            vkDestroyPipelineCache_(device_, pipelineCache_, nullptr);
            pipelineCache_ = VK_NULL_HANDLE;
        }
        // 4.1: device-owned slabs and the staging ring outlive per-buffer
        // tracking; free them explicitly here (device still valid above).
        for (ArenaSlab& slab : arenaSlabs_) {
            if (slab.buffer) vkDestroyBuffer_(device_, slab.buffer, nullptr);
            if (slab.memory) vkFreeMemory_(device_, slab.memory, nullptr);
        }
        if (stagingMapped_ && stagingMemory_) vkUnmapMemory_(device_, stagingMemory_);
        if (stagingBuffer_) vkDestroyBuffer_(device_, stagingBuffer_, nullptr);
        if (stagingMemory_) vkFreeMemory_(device_, stagingMemory_, nullptr);
        if (uncertainReadbackFence_) vkDestroyFence_(device_, uncertainReadbackFence_, nullptr);
        if (uncertainReadbackBuffer_) vkDestroyBuffer_(device_, uncertainReadbackBuffer_, nullptr);
        if (uncertainReadbackMemory_) vkFreeMemory_(device_, uncertainReadbackMemory_, nullptr);
        for (const SignalFence& signal : signalFences_)
            if (signal.fence) vkDestroyFence_(device_, signal.fence, nullptr);
        signalFences_.clear();
        if(submissionTimeline_)vkDestroySemaphore_(device_,submissionTimeline_,nullptr);
        for (std::uint32_t i = 0; i < kFramesInFlight; ++i) {
            if (imageAvailable_[i]) vkDestroySemaphore_(device_, imageAvailable_[i], nullptr);
            if (inFlight_[i]) vkDestroyFence_(device_, inFlight_[i], nullptr);
        }
        if (commandPool_) vkDestroyCommandPool_(device_, commandPool_, nullptr);
        // All device children and allocations are gone before the logical
        // device, and the logical device must be gone before its instance.
        if (device_ && vkDestroyDevice_) {
            vkDestroyDevice_(device_, nullptr);
            device_ = VK_NULL_HANDLE;
        }
        if (surface_ && vkDestroySurfaceKHR_) vkDestroySurfaceKHR_(instance_, surface_, nullptr);
        if (instance_ && vkDestroyInstance_) vkDestroyInstance_(instance_, nullptr);
        vulkanLibrary_.Close();
    }

    bool Initialize(const DeviceDesc& desc) {
        gpuHint_ = desc.gpuHint ? desc.gpuHint : "";
        if (!LoadLibraryProcs()) return false;
        if (!CreateInstance()) return false;
        if (!PickPhysicalDevice()) return false;
        if (!CreateLogicalDevice()) return false;
        LoadPipelineCacheFromDisk();
        if (!CreateFrameResources()) return false;
        if (!CreateTimestampQueries()) lastError_ += " | note: Vulkan timestamp queries unavailable";
        if (!CreateStagingRing()) return false;
        initialized_ = true;
        return true;
    }

    // --- IDevice: identity ---------------------------------------------------
    black::rhi::Api Api() const noexcept override { return Api::Vulkan; }
    std::string_view BackendName() const noexcept override { return "Vulkan"; }
    Tier CapabilityTier() const noexcept override { return Tier::Crown; }
    std::uint32_t RasterSubpixelPrecisionBitsV1() const noexcept override { return rasterSubpixelPrecisionBits_; }
    std::string AdapterName() const override { return adapterName_; }
    std::string FloatingPointDiagnosticsV1() const override {
        if(!gipa_||!instance_||!physicalDevice_)return {};
        auto query=reinterpret_cast<PFN_vkGetPhysicalDeviceProperties2>(
            gipa_(instance_,"vkGetPhysicalDeviceProperties2"));
        if(!query)return {};
        VkPhysicalDeviceFloatControlsProperties fp{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FLOAT_CONTROLS_PROPERTIES};
        VkPhysicalDeviceProperties2 p{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
        p.pNext=&fp;query(physicalDevice_,&p);
        if(p.properties.apiVersion<VK_API_VERSION_1_2)return {};
        return std::string(p.properties.deviceName)+" api="+std::to_string(VK_VERSION_MAJOR(p.properties.apiVersion))+"."+
            std::to_string(VK_VERSION_MINOR(p.properties.apiVersion))+"."+std::to_string(VK_VERSION_PATCH(p.properties.apiVersion))+
            " vendor="+std::to_string(p.properties.vendorID)+" device="+std::to_string(p.properties.deviceID)+
            " driver_raw="+std::to_string(p.properties.driverVersion)+
            " fp32_rte="+std::to_string(fp.shaderRoundingModeRTEFloat32)+
            " fp32_rtz="+std::to_string(fp.shaderRoundingModeRTZFloat32)+
            " fp32_denorm_preserve="+std::to_string(fp.shaderDenormPreserveFloat32)+
            " fp32_denorm_flush="+std::to_string(fp.shaderDenormFlushToZeroFloat32)+
            " fp32_signedzero_inf_nan="+std::to_string(fp.shaderSignedZeroInfNanPreserveFloat32)+
            " denorm_independence="+std::to_string(fp.denormBehaviorIndependence)+
            " rounding_independence="+std::to_string(fp.roundingModeIndependence);
    }
    std::string_view ShaderLanguage() const noexcept override { return "glsl"; }
    std::string LastError() const override { return lastError_; }
    bool SupportsBufferUpdates() const noexcept override { return true; }
    bool SupportsInstanceStream() const noexcept override { return true; }
    bool SupportsCompletionWait() const noexcept override { return true; }
    bool SupportsWireframeRasterV1() const noexcept override { return fillModeNonSolidEnabled_; }
    bool SupportsSampledDepth32V1() const noexcept override {
        if (!initialized_ || physicalDevice_ == VK_NULL_HANDLE ||
            !vkGetPhysicalDeviceFormatProperties_) return false;
        VkFormatProperties props{};
        vkGetPhysicalDeviceFormatProperties_(
            physicalDevice_, VK_FORMAT_D32_SFLOAT, &props);
        const VkFormatFeatureFlags required =
            VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT |
            VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT |
            VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
        return (props.optimalTilingFeatures & required) == required;
    }
    bool SupportsGpuTimestamps() const noexcept override {
        return timestampQueryPool_ != VK_NULL_HANDLE && timestampPeriodNs_ > 0.0f &&
               timestampValidBits_ != 0 && vkCmdWriteTimestamp_ && vkGetQueryPoolResults_;
    }
    bool BeginGpuTimestamp(CommandListHandle handle) override {
        return BeginGpuTimestamp(handle, GpuTimestampScope::Frame);
    }
    bool BeginGpuTimestamp(CommandListHandle handle, GpuTimestampScope scope) override {
        const std::size_t scopeIndex = static_cast<std::size_t>(scope);
        if (!SupportsGpuTimestamps() || !ValidCommandList(handle) ||
            scopeIndex >= kGpuTimestampScopeCount)
            return FailText("BeginGpuTimestamp: timestamp queries unavailable, scope invalid, or command list invalid");
        timestampSlot_ = encoderSlot_;
        if (timestampRecording_[timestampSlot_][scopeIndex] ||
            timestampRecorded_[timestampSlot_][scopeIndex])
            return FailText("BeginGpuTimestamp: scope already active or recorded for this frame");
        const std::uint32_t first = static_cast<std::uint32_t>(
            (timestampSlot_ * kGpuTimestampScopeCount + scopeIndex) * 2);
        vkCmdResetQueryPool_(commandBuffers_[encoderSlot_], timestampQueryPool_, first, 2);
        vkCmdWriteTimestamp_(commandBuffers_[encoderSlot_], VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                             timestampQueryPool_, first);
        timestampRecording_[timestampSlot_][scopeIndex] = true;
        return true;
    }
    bool EndGpuTimestamp(CommandListHandle handle) override {
        return EndGpuTimestamp(handle, GpuTimestampScope::Frame);
    }
    bool EndGpuTimestamp(CommandListHandle handle, GpuTimestampScope scope) override {
        const std::size_t scopeIndex = static_cast<std::size_t>(scope);
        if (!SupportsGpuTimestamps() || !ValidCommandList(handle) ||
            scopeIndex >= kGpuTimestampScopeCount ||
            !timestampRecording_[timestampSlot_][scopeIndex])
            return FailText("EndGpuTimestamp: no active timestamp scope");
        if (!skipFrame_) {
            const std::uint32_t last = static_cast<std::uint32_t>(
                (timestampSlot_ * kGpuTimestampScopeCount + scopeIndex) * 2 + 1);
            vkCmdWriteTimestamp_(commandBuffers_[encoderSlot_], VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                                 timestampQueryPool_, last);
            timestampRecorded_[timestampSlot_][scopeIndex] = true;
        }
        timestampRecording_[timestampSlot_][scopeIndex] = false;
        return true;
    }
    std::uint64_t LastGpuTimeNanoseconds() const noexcept override {
        HarvestGpuTimestamps();
        return lastGpuTimeNanoseconds_;
    }
    std::uint64_t LastGpuTimestampSerial() const noexcept override {
        HarvestGpuTimestamps();
        return lastGpuTimestampSerial_;
    }
    std::uint64_t LastSubmittedSerial() const noexcept override {
        return submittedFrames_;
    }
    std::size_t CollectGpuTimestamps(GpuTimestampResult* out, std::size_t capacity) override {
        if (!out || !capacity) return 0;
        HarvestGpuTimestamps();
        const std::size_t count = std::min(capacity, timestampResultCount_);
        for (std::size_t i = 0; i < count; ++i)
            out[i] = timestampResults_[(timestampResultHead_ + i) % kTimestampResultCapacity];
        timestampResultHead_ = (timestampResultHead_ + count) % kTimestampResultCapacity;
        timestampResultCount_ -= count;
        return count;
    }

    // --- IDevice: swap chain -------------------------------------------------
    SwapChainHandle CreateSwapChain(const DeviceDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        if (!desc.nativeWindow) return FailHandle("CreateSwapChain requires a native window");
        hwnd_ = static_cast<HWND>(desc.nativeWindow);
        width_ = desc.surfaceWidth;
        height_ = desc.surfaceHeight;
        vsync_ = desc.vsync;
        if (!CreateSurface()) return {};
        if (!CreateSwapChainObjects(width_, height_)) return {};
        swapChainHandle_ = SwapChainHandle(Handle{1, 1});
        return swapChainHandle_;
    }

    bool ResizeSwapChain(std::uint32_t width, std::uint32_t height) override {
        if (submissionFailed_) return FailText("ResizeSwapChain: device recovery required");
        if (!width || !height) return true;
        if (encoderOpen_ || encoderReadyForSubmit_ || swapImageAcquired_ || acquireWaitPending_ || skipFrame_)
            return FailText("ResizeSwapChain: finish or abort the current frame first");
        const std::uint32_t oldWidth = width_;
        const std::uint32_t oldHeight = height_;
        if (!DestroySwapChainObjects()) return false;
        if (CreateSwapChainObjects(width, height)) {
            width_ = width;
            height_ = height;
            return true;
        }
        const std::string resizeError = lastError_;
        if (CreateSwapChainObjects(oldWidth, oldHeight)) {
            width_ = oldWidth;
            height_ = oldHeight;
            lastError_ = resizeError;
            return false;
        }
        const std::string rollbackError = lastError_;
        width_ = height_ = 0;
        lastError_ = resizeError + " | restoring previous swap chain failed: " + rollbackError;
        return false;
    }

    // --- 4.1 staging ring + arena helpers (open tasks §4.1) ------------------
    bool CreateStagingRing() {
        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size = kStagingBytes;
        info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        if (vkCreateBuffer_(device_, &info, nullptr, &stagingBuffer_) != VK_SUCCESS) {
            lastError_ = "vkCreateBuffer (staging ring) failed";
            return false;
        }
        VkMemoryRequirements requirements{};
        vkGetBufferMemoryRequirements_(device_, stagingBuffer_, &requirements);
        if (!AllocateMemory(requirements, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                              VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                            stagingMemory_)) {
            lastError_ = "CreateBuffer: no host-visible memory type for staging ring";
            return false;
        }
        if (vkBindBufferMemory_(device_, stagingBuffer_, stagingMemory_, 0) != VK_SUCCESS) {
            lastError_ = "vkBindBufferMemory (staging ring) failed";
            return false;
        }
        if (vkMapMemory_(device_, stagingMemory_, 0, kStagingBytes, 0, &stagingMapped_) != VK_SUCCESS) {
            lastError_ = "vkMapMemory (staging ring) failed";
            return false;
        }
        return true;
    }

    // Reserve only a contiguous gap before the oldest uncompleted span.
    // Queued spans (tag zero) are never treated as completed. Wrap may use
    // reclaimed space before the tail, but must not cross that live span.
    std::uint64_t AllocStaging(std::uint64_t bytes) {
        const auto capacity=arenaTestSmall_?4096ull:kStagingBytes;
        if(!bytes||bytes>capacity)return kTagInvalid;
        const auto aligned=(bytes+15ull)&~15ull;
        if(aligned>capacity)return kTagInvalid;
        const auto completed=CompletedValue();
        while(!stagingSpans_.empty()&&stagingSpans_.front().tag&&stagingSpans_.front().tag<=completed)
            stagingSpans_.erase(stagingSpans_.begin());
        if(stagingSpans_.empty())stagingHead_=0;
        else {
            const auto tail=stagingSpans_.front().begin;
            if(stagingHead_==tail)return kTagInvalid;
            if(stagingHead_<tail){
                if(aligned>tail-stagingHead_)return kTagInvalid;
            }else if(aligned>capacity-stagingHead_){
                if(aligned>tail)return kTagInvalid;
                stagingHead_=0;
                ++stagingWraps_;
            }
        }
        const auto offset=stagingHead_;
        stagingHead_+=aligned;
        stagingSpans_.push_back({offset,stagingHead_,0});
        return offset;
    }

    bool QueueStagedCopy(
        VkBuffer destination,
        std::uint64_t destinationOffset,
        const void* data,
        std::uint64_t bytes) {
        if (!destination || !data || bytes == 0u)
            return FailText("QueueStagedCopy: invalid arguments");

        if(bytes>UINT64_MAX-15u||bytes>SIZE_MAX)return FailText("QueueStagedCopy: overflow size");
        try {
            if(pendingCopies_.size()==pendingCopies_.capacity())pendingCopies_.reserve(pendingCopies_.size()*2+1);
            if(stagingSpans_.size()==stagingSpans_.capacity())stagingSpans_.reserve(stagingSpans_.size()*2+1);
        } catch(...) {return FailText("QueueStagedCopy: tracking allocation failed");}
        const std::uint64_t ringOffset = AllocStaging(bytes);
        if (ringOffset != kTagInvalid) {
            std::memcpy(
                static_cast<std::uint8_t*>(stagingMapped_) + ringOffset,
                data, static_cast<std::size_t>(bytes));
            pendingCopies_.push_back({
                destination, destinationOffset,
                stagingBuffer_, ringOffset, bytes
            });
            return true;
        }

        const auto aligned=(bytes+15ull)&~15ull;
        if(pendingOverflowUploads_.empty()||
           aligned>pendingOverflowUploads_.back().capacity-pendingOverflowUploads_.back().head){
            try {
                if(pendingOverflowUploads_.size()==pendingOverflowUploads_.capacity())
                    pendingOverflowUploads_.reserve(pendingOverflowUploads_.size()*2+1);
            } catch(...) {return FailText("QueueStagedCopy: overflow tracking allocation failed");}
            OverflowUpload slab;
            slab.capacity=(std::max)(std::uint64_t(16ull<<20),std::uint64_t(aligned));
            VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
            info.size=slab.capacity;info.usage=VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
            info.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
            if(vkCreateBuffer_(device_,&info,nullptr,&slab.object.buffer)!=VK_SUCCESS)
                return FailText("QueueStagedCopy: overflow slab buffer creation failed");
            VkMemoryRequirements requirements{};
            vkGetBufferMemoryRequirements_(device_,slab.object.buffer,&requirements);
            if(!AllocateMemory(requirements,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,slab.object.memory) ||
               vkBindBufferMemory_(device_,slab.object.buffer,slab.object.memory,0)!=VK_SUCCESS){
                ReleaseOverflowUpload(slab);
                return FailText("QueueStagedCopy: overflow slab memory/bind failed");
            }
            if(vkMapMemory_(device_,slab.object.memory,0,slab.capacity,0,&slab.mapped)!=VK_SUCCESS){
                slab.mapped=nullptr;ReleaseOverflowUpload(slab);
                return FailText("QueueStagedCopy: overflow slab map failed");
            }
            if(!slab.mapped){ReleaseOverflowUpload(slab);return FailText("QueueStagedCopy: overflow slab map returned null");}
            pendingOverflowUploads_.push_back(slab);
            ++overflowSlabCreates_;
        }
        auto& slab=pendingOverflowUploads_.back();
        const auto offset=slab.head;
        std::memcpy(static_cast<std::uint8_t*>(slab.mapped)+offset,data,static_cast<std::size_t>(bytes));
        slab.head+=aligned;
        pendingCopies_.push_back({destination,destinationOffset,slab.object.buffer,offset,bytes});
        ++overflowCopies_;
        return true;
    }

    struct OverflowUpload {
        GpuObject object{};
        void* mapped=nullptr;
        std::uint64_t capacity=0,head=0;
    };
    void ReleaseOverflowUpload(OverflowUpload& slab){
        if(slab.mapped)vkUnmapMemory_(device_,slab.object.memory);
        slab.mapped=nullptr;
        ReleaseObject(slab.object);
        slab.object={};
    }

    // Sub-allocated range from a device-local slab; grows the arena by one
    // slab when all current slabs are full. Freed ranges are reusable only
    // once their proving tag has completed.
    struct ArenaRange { int slab = -1; ArenaAllocator::Reservation reservation{}; };
    ArenaRange AllocArena(std::uint64_t aligned) {
        if (!arenaTestModeRead_) {
            char smallArenaFlag[2]{};
            arenaTestSmall_ = GetEnvironmentVariableA("BLACK_ENGINE_TEST_ARENA_SMALL", smallArenaFlag, 2) == 1 && smallArenaFlag[0] == '1';
            arenaTestModeRead_ = true;
        }
        const std::uint64_t capacity = arenaTestSmall_ ? 4096u : kArenaSlabBytes;
        if (!aligned || aligned > capacity) return {};
        const std::uint64_t completed = CompletedValue();
        for (size_t s = 0; s < arenaSlabs_.size(); ++s) {
            if (auto reservation = arenaSlabs_[s].ranges.Reserve(aligned, capacity, completed))
                return {static_cast<int>(s), reservation};
        }
        // Controlled tests use just one logical 4 KiB arena in the usual
        // native backing buffer. Production slabs grow normally.
        if (arenaTestSmall_ && !arenaSlabs_.empty()) return {};
        // Grow: one device-local slab (heap allocation amortized over 64 MiB).
        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size = kArenaSlabBytes;
        info.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                     VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT |
                     VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        VkBuffer buffer = VK_NULL_HANDLE;
        if (vkCreateBuffer_(device_, &info, nullptr, &buffer) != VK_SUCCESS) return {};
        VkMemoryRequirements requirements{};
        vkGetBufferMemoryRequirements_(device_, buffer, &requirements);
        VkDeviceMemory memory = VK_NULL_HANDLE;
        if (!AllocateMemory(requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, memory)) {
            vkDestroyBuffer_(device_, buffer, nullptr);
            return {};
        }
        if (vkBindBufferMemory_(device_, buffer, memory, 0) != VK_SUCCESS) {
            vkFreeMemory_(device_, memory, nullptr);
            vkDestroyBuffer_(device_, buffer, nullptr);
            return {};
        }
        ArenaSlab slab;
        slab.buffer = buffer;
        slab.memory = memory;
        const auto reservation = slab.ranges.Reserve(aligned, capacity, completed);
        try { arenaSlabs_.push_back(std::move(slab)); }
        catch (...) {
            vkDestroyBuffer_(device_, buffer, nullptr);
            vkFreeMemory_(device_, memory, nullptr);
            return {};
        }
        return {static_cast<int>(arenaSlabs_.size()) - 1, reservation};
    }

    // Records every queued copy into the freshly begun command buffer, grouped
    // per touched slab: copies, then one TRANSFER->VERTEX_INPUT buffer barrier
    // per slab. Copies precede every draw by command-buffer order. Recorded
    // copies are kept until Submit succeeds — a skipped frame re-queues them.
    void RecordPendingCopies() {
        if (pendingCopies_.empty()) return;
        recordedCopies_.swap(pendingCopies_);
        recordedOverflowUploads_.swap(pendingOverflowUploads_);
        std::vector<VkBuffer> touched;
        for (const PendingCopy& copy : recordedCopies_) {
            if (std::find(touched.begin(), touched.end(), copy.dst) == touched.end())
                touched.push_back(copy.dst);
        }
        // Prior queue submissions may still read this allocation. Queue
        // order alone is not a Vulkan memory/execution dependency.
        for (const PendingCopy& copy : recordedCopies_) {
            if(copy.orderedBatchStart){
                VkMemoryBarrier before{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
                before.srcAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT;
                before.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
                vkCmdPipelineBarrier_(commandBuffers_[encoderSlot_],VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT,0,1,&before,0,nullptr,0,nullptr);
            }
            VkBufferCopy region{
                copy.srcOffset, copy.dstOffset, copy.bytes};
            vkCmdCopyBuffer_(
                commandBuffers_[encoderSlot_], copy.srcBuffer,
                copy.dst, 1, &region);
        }
        VkBufferMemoryBarrier barrier{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT |
                               VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT |
                               VK_ACCESS_INDIRECT_COMMAND_READ_BIT;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.size = VK_WHOLE_SIZE;
        for (VkBuffer slab : touched) {
            barrier.buffer = slab;
            vkCmdPipelineBarrier_(commandBuffers_[encoderSlot_],
                                  VK_PIPELINE_STAGE_TRANSFER_BIT,
                                  VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                                      VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT, 0,
                                  0, nullptr, 1, &barrier, 0, nullptr);
        }
    }

    // --- IDevice: resources --------------------------------------------------
    BufferHandle CreateBuffer(const BufferDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        if (!desc.sizeBytes) return FailHandle("CreateBuffer: zero size");
        if (!desc.usage) return FailHandle("CreateBuffer: no usage");
        if (desc.sizeBytes > static_cast<std::uint64_t>((std::numeric_limits<size_t>::max)()))
            return FailHandle("CreateBuffer: size exceeds host addressable range");
        if (desc.persistentMap && desc.residency != MemoryResidency::HostVisible)
            return FailHandle("CreateBuffer: persistentMap requires HostVisible residency");
        if (desc.persistentMap &&
            (desc.usage & static_cast<std::uint16_t>(BufferUsage::Index)))
            return FailHandle("CreateBuffer: Vulkan updateable buffers are restricted to the vertex-stream path");
        if (desc.residency == MemoryResidency::Sparse)
            return FailHandle("CreateBuffer: sparse residency is not wired in v1");
        const std::uint16_t writableStorage =
            static_cast<std::uint16_t>(BufferUsage::Storage);
        const std::uint16_t readOnlyStorage =
            static_cast<std::uint16_t>(BufferUsage::StorageReadOnly);
        const std::uint16_t anyStorage = writableStorage | readOnlyStorage;
        if (desc.residency == MemoryResidency::Readback &&
            ((desc.usage & static_cast<std::uint16_t>(BufferUsage::CopyDestination)) == 0 ||
             (desc.usage & anyStorage) || desc.initialData || desc.persistentMap))
            return FailHandle("CreateBuffer: Readback requires CopyDestination and forbids storage/initialData/persistentMap");
        if (desc.residency == MemoryResidency::HostVisible &&
            (desc.usage & anyStorage))
            return FailHandle("CreateBuffer: storage buffers require DeviceLocal residency");

        if (desc.residency == MemoryResidency::DeviceLocal) {
            // 4.1 Vulkan parity (open tasks §4.1): a sub-allocated range of a
            // device-local slab; initial contents ride the staging ring into
            // the next command buffer before any draw. Same discipline as the
            // D3D12 backend (contract v1.7).
            if (submissionFailed_) return FailHandle("CreateBuffer: device recovery required");
            // An arena allocation is a single subrange of one slab. Requests
            // larger than the backing buffer were never valid (and must not
            // be allowed to create an out-of-bounds GPU address/range).
            if (desc.sizeBytes > kArenaSlabBytes)
                return FailHandle("CreateBuffer: device-local arena request exceeds slab capacity");
            const std::uint64_t aligned =
                (desc.sizeBytes + kArenaAllocAlign - 1) & ~(kArenaAllocAlign - 1);
            const ArenaRange range = AllocArena(aligned);
            if (range.slab < 0)
                return FailHandle("CreateBuffer: device-local arena slab creation failed");
            ArenaSlab& slab = arenaSlabs_[static_cast<size_t>(range.slab)];
            BufferEntry entry;
            entry.buffer = slab.buffer;
            entry.memory = slab.memory;
            entry.sizeBytes = desc.sizeBytes;
            entry.usage = desc.usage;
            entry.residency = desc.residency;
            entry.state = BufferState::Undefined;
            entry.slab = range.slab;
            entry.slabOffset = range.reservation.offset;
            entry.slabBytes = aligned;
            // Establish tracking before queuing any upload. Reserve vector
            // capacity so a CPU allocation failure cannot leave a half-queued
            // copy referencing an arena reservation that is rolled back.
            BufferHandle handle{};
            try {
                buffers_.PrepareRollback();
                if (desc.initialData) {
                    if (pendingCopies_.size() == pendingCopies_.capacity())
                        pendingCopies_.reserve(pendingCopies_.size() * 2 + 1);
                    if (pendingOverflowUploads_.size() == pendingOverflowUploads_.capacity())
                        pendingOverflowUploads_.reserve(pendingOverflowUploads_.size() * 2 + 1);
                    if (stagingSpans_.size() == stagingSpans_.capacity())
                        stagingSpans_.reserve(stagingSpans_.size() * 2 + 1);
                }
                handle = buffers_.Add(std::move(entry));
                char fail[2]{};
                const bool simulateFailure = arenaTestSmall_ &&
                    GetEnvironmentVariableA("BLACK_ENGINE_TEST_ARENA_UPLOAD_FAIL", fail, 2) == 1 && fail[0] == '1';
                if (!desc.initialData || (!simulateFailure &&
                    QueueStagedCopy(slab.buffer, range.reservation.offset, desc.initialData, desc.sizeBytes))) {
                    slab.ranges.Commit(range.reservation);
                    return handle;
                }
                if (simulateFailure) lastError_ = "CreateBuffer: injected arena upload refusal";
            } catch (...) {
                lastError_ = "CreateBuffer: arena tracking allocation failed";
            }
            // No copy was queued on these failure paths; the exact reservation
            // is safe to restore, even when it came from an existing free block.
            if (handle) { BufferEntry unused; buffers_.Take(handle, unused); }
            slab.ranges.Rollback(range.reservation);
            return {};
        }

        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size = desc.sizeBytes;
        info.usage = 0;
        if (desc.usage & static_cast<std::uint16_t>(BufferUsage::Vertex)) info.usage |= VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
        if (desc.usage & static_cast<std::uint16_t>(BufferUsage::Index)) info.usage |= VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
        if (desc.usage & static_cast<std::uint16_t>(BufferUsage::Uniform)) info.usage |= VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
        if (desc.usage & (writableStorage | readOnlyStorage)) info.usage |= VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        if (desc.usage & static_cast<std::uint16_t>(BufferUsage::IndirectArgs)) info.usage |= VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT;
        if (desc.usage & static_cast<std::uint16_t>(BufferUsage::CopySource)) info.usage |= VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        if (desc.usage & static_cast<std::uint16_t>(BufferUsage::CopyDestination)) info.usage |= VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        VkBuffer buffer = VK_NULL_HANDLE;
        if (vkCreateBuffer_(device_, &info, nullptr, &buffer) != VK_SUCCESS)
            return FailHandle("vkCreateBuffer failed");

        VkMemoryRequirements requirements{};
        vkGetBufferMemoryRequirements_(device_, buffer, &requirements);
        VkDeviceMemory memory = VK_NULL_HANDLE;
        // CPU-readback buffers should use cached coherent host memory where
        // available. Retain the coherent fallback and existing fence/map rules.
        constexpr VkMemoryPropertyFlags coherentHost=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
            VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        const bool cachedReadback=desc.residency==MemoryResidency::Readback &&
            AllocateMemory(requirements,coherentHost|VK_MEMORY_PROPERTY_HOST_CACHED_BIT,memory);
        if (!cachedReadback && !AllocateMemory(requirements,coherentHost,memory)) {
            vkDestroyBuffer_(device_, buffer, nullptr);
            return FailHandle("CreateBuffer: no host-visible memory type");
        }
        if (vkBindBufferMemory_(device_, buffer, memory, 0) != VK_SUCCESS) {
            vkFreeMemory_(device_, memory, nullptr);
            vkDestroyBuffer_(device_, buffer, nullptr);
            return FailHandle("vkBindBufferMemory failed");
        }
        if (desc.persistentMap) {
            void* mapped = nullptr;
            if (vkMapMemory_(device_, memory, 0, desc.sizeBytes, 0, &mapped) != VK_SUCCESS) {
                vkFreeMemory_(device_, memory, nullptr);
                vkDestroyBuffer_(device_, buffer, nullptr);
                return FailHandle("vkMapMemory (persistent) failed");
            }
            if (desc.initialData) {
                std::memcpy(mapped, desc.initialData, static_cast<size_t>(desc.sizeBytes));
            }
            GpuObject object;
            object.buffer = buffer;
            object.memory = memory;
            BufferEntry entry{buffer, memory, desc.sizeBytes};
            entry.usage = desc.usage;
            entry.residency = desc.residency;
            entry.state = BufferState::Undefined;
            entry.persistentMapped = static_cast<std::uint8_t*>(mapped);
            const BufferHandle handle = buffers_.Add(std::move(entry));
            Track(std::move(object));
            return handle;
        }
        if (desc.initialData) {
            void* mapped = nullptr;
            if (vkMapMemory_(device_, memory, 0, desc.sizeBytes, 0, &mapped) != VK_SUCCESS) {
                vkFreeMemory_(device_, memory, nullptr);
                vkDestroyBuffer_(device_, buffer, nullptr);
                return FailHandle("vkMapMemory failed");
            }
            std::memcpy(mapped, desc.initialData, static_cast<size_t>(desc.sizeBytes));
            vkUnmapMemory_(device_, memory);
        }
        GpuObject object;
        object.buffer = buffer;
        object.memory = memory;
        BufferEntry entry{buffer, memory, desc.sizeBytes};
        entry.usage = desc.usage;
        entry.residency = desc.residency;
        entry.state = desc.residency == MemoryResidency::Readback ? BufferState::CopyDestination : BufferState::Undefined;
        const BufferHandle handle = buffers_.Add(std::move(entry));
        Track(std::move(object));
        return handle;
    }

    bool SupportsOrderedBufferUpdatesV1() const noexcept override {return true;}
    bool QueueOrderedBufferUpdatesV1(const OrderedBufferUpdateV1* updates,std::size_t count) override {
        if(!initialized_||encoderOpen_||!updates||!count||count>65536)
            return FailText("OrderedBufferUpdates: invalid batch or encoder open");
        for(std::size_t i=0;i<count;++i){
            const auto& u=updates[i];const auto* e=buffers_.Get(u.buffer);
            if(!e||!u.data||!u.bytes||u.offset>e->sizeBytes||u.bytes>e->sizeBytes-u.offset||
                e->residency!=MemoryResidency::DeviceLocal||e->state!=BufferState::Undefined||
                !(e->usage&static_cast<std::uint16_t>(BufferUsage::CopyDestination))||
                (u.offset&3u)||(u.bytes&3u))
                return FailText("OrderedBufferUpdates: invalid destination or range");
        }
        const auto checkpoint=pendingCopies_.size();
        const auto overflowCheckpoint=pendingOverflowUploads_.size();
        const auto overflowHead=overflowCheckpoint?pendingOverflowUploads_.back().head:0;

        const auto rollback=[&](){
            pendingCopies_.resize(checkpoint);
            while(pendingOverflowUploads_.size()>overflowCheckpoint){
                ReleaseOverflowUpload(pendingOverflowUploads_.back());pendingOverflowUploads_.pop_back();
            }
            if(overflowCheckpoint)pendingOverflowUploads_.back().head=overflowHead;
            // Unused staging spans retain normal retirement tags.
        };
        char inject[2]{};
        const bool fail=GetEnvironmentVariableA("BLACK_ENGINE_TEST_ORDERED_UPLOAD_FAIL",inject,2)==1&&inject[0]=='1';
        for(std::size_t i=0;i<count;++i){
            const auto& u=updates[i];const auto* e=buffers_.Get(u.buffer);
            if((fail&&i==1)||!QueueStagedCopy(e->buffer,e->slabOffset+u.offset,u.data,u.bytes)){
                rollback();return FailText("OrderedBufferUpdates: staging batch failed");
            }
            pendingCopies_.back().orderedBatchStart=(i==0);
        }
        return true;
    }

    bool UpdateBuffer(BufferHandle handle, std::uint64_t offsetBytes,
                      const void* data, std::uint64_t sizeBytes) override {
        if (!initialized_) return FailText("Device not initialized");
        BufferEntry* entry = buffers_.Get(handle);
        if (!entry || !data || !sizeBytes || offsetBytes > entry->sizeBytes ||
            sizeBytes > entry->sizeBytes - offsetBytes)
            return FailText("UpdateBuffer: invalid buffer or range");
        if (entry->persistentMapped) {
            std::memcpy(entry->persistentMapped + static_cast<size_t>(offsetBytes), data,
                        static_cast<size_t>(sizeBytes));
            return true;
        }
        if (entry->residency != MemoryResidency::DeviceLocal ||
            !(entry->usage & static_cast<std::uint16_t>(BufferUsage::CopyDestination)) ||
            entry->state != BufferState::Undefined)
            return FailText("UpdateBuffer: non-mapped updates require an idle DeviceLocal CopyDestination buffer in Undefined state");
        return QueueStagedCopy(
            entry->buffer, entry->slabOffset + offsetBytes,
            data, sizeBytes);
    }

    TextureHandle CreateTexture(const TextureDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        if (!ValidateTextureShapeV1(desc) ||
            desc.residency != MemoryResidency::DeviceLocal)
            return FailHandle("CreateTexture: invalid texture dimension/extent/mips/residency");
        const bool depth = (desc.usage & static_cast<std::uint16_t>(TextureUsage::DepthStencil)) != 0;
        const bool color = (desc.usage & static_cast<std::uint16_t>(TextureUsage::RenderTarget)) != 0;
        if (depth == color) return FailHandle("CreateTexture: exactly one of DepthStencil or RenderTarget is required");
        if (desc.dimension == TextureDimensionV1::Cube &&
            (!color || !(desc.usage & static_cast<std::uint16_t>(TextureUsage::Sampled))))
            return FailHandle("CreateTexture: cube requires render-target and sampled usage");
        if (depth && desc.format != TextureFormat::Depth32_Float)
            return FailHandle("CreateTexture: only D32 depth is supported");
        if (color && desc.format != TextureFormat::RGBA8_Unorm &&
            desc.format != TextureFormat::RGBA8_SRGB &&
            desc.format != TextureFormat::RGBA16_Float && desc.format!=TextureFormat::RGBA32_Float)
            return FailHandle("CreateTexture: unsupported color target");
        if(desc.format==TextureFormat::RGBA32_Float &&
            (desc.dimension!=TextureDimensionV1::Texture2D||desc.mipLevels!=1||
             (desc.usage & ~static_cast<std::uint16_t>(TextureUsage::CopySource))!=(static_cast<std::uint16_t>(TextureUsage::RenderTarget)|static_cast<std::uint16_t>(TextureUsage::Sampled))))
            return FailHandle("RGBA32_Float requires committed single-mip sampled color");
        const VkFormat format = depth ? VK_FORMAT_D32_SFLOAT :
            desc.format==TextureFormat::RGBA32_Float?VK_FORMAT_R32G32B32A32_SFLOAT:
            (desc.format == TextureFormat::RGBA16_Float
                ? VK_FORMAT_R16G16B16A16_SFLOAT :
                (desc.format == TextureFormat::RGBA8_SRGB
                    ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM));
        if (format == VK_FORMAT_R32G32B32A32_SFLOAT || format == VK_FORMAT_R16G16B16A16_SFLOAT ||
            format == VK_FORMAT_R8G8B8A8_SRGB) {
            if (!vkGetPhysicalDeviceFormatProperties_)
                return FailHandle("CreateTexture: Vulkan format query unavailable");
            VkFormatProperties props{};
            vkGetPhysicalDeviceFormatProperties_(physicalDevice_, format, &props);
            VkFormatFeatureFlags required = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT;
            if (desc.usage & static_cast<std::uint16_t>(TextureUsage::Sampled))
                required |= VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT |
                    VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
            if ((props.optimalTilingFeatures & required) != required)
                return FailHandle("CreateTexture: render/sample format unsupported");
        }
        // Shader-readable D32 requires attachment, sample, and linear
        // filter capability for the existing combined-sampler path.
        if (depth && (desc.usage & static_cast<std::uint16_t>(TextureUsage::Sampled))) {
            if (desc.mipLevels != 1 ||
                (desc.usage & static_cast<std::uint16_t>(TextureUsage::Storage)))
                return FailHandle("CreateTexture: sampled D32 requires one mip and no storage usage");
            if (!SupportsSampledDepth32V1())
                return FailHandle("CreateTexture: sampled D32 linear filtering unsupported");
        }
        VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        info.imageType = VK_IMAGE_TYPE_2D;
        info.flags = desc.dimension == TextureDimensionV1::Cube
            ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0;
        info.format = format;
        info.extent = {desc.width, desc.height, 1};
        info.mipLevels = desc.mipLevels;
        info.arrayLayers = desc.dimension == TextureDimensionV1::Cube ? 6u : 1u;
        info.samples = VK_SAMPLE_COUNT_1_BIT;
        info.tiling = VK_IMAGE_TILING_OPTIMAL;
        info.usage = depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        if (desc.usage & static_cast<std::uint16_t>(TextureUsage::Sampled)) info.usage |= VK_IMAGE_USAGE_SAMPLED_BIT;
        if (desc.usage & static_cast<std::uint16_t>(TextureUsage::Storage)) info.usage |= VK_IMAGE_USAGE_STORAGE_BIT;
        if (desc.usage & static_cast<std::uint16_t>(TextureUsage::CopySource)) info.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        if (desc.usage & static_cast<std::uint16_t>(TextureUsage::CopyDestination)) info.usage |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        if (color) info.usage |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        VkImage image = VK_NULL_HANDLE;
        if (vkCreateImage_(device_, &info, nullptr, &image) != VK_SUCCESS)
            return FailHandle("vkCreateImage failed");
        VkMemoryRequirements requirements{};
        vkGetImageMemoryRequirements_(device_, image, &requirements);
        VkDeviceMemory memory = VK_NULL_HANDLE;
        if (!AllocateMemory(requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, memory)) {
            vkDestroyImage_(device_, image, nullptr);
            return FailHandle("CreateTexture: no compatible device-local memory type");
        }
        if (vkBindImageMemory_(device_, image, memory, 0) != VK_SUCCESS) {
            vkFreeMemory_(device_, memory, nullptr);
            vkDestroyImage_(device_, image, nullptr);
            return FailHandle("vkBindImageMemory failed");
        }
        VkImageViewCreateInfo viewInfo{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        viewInfo.image = image;
        viewInfo.viewType = desc.dimension == TextureDimensionV1::Cube
            ? VK_IMAGE_VIEW_TYPE_CUBE : VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = format;
        viewInfo.subresourceRange.aspectMask = depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
        viewInfo.subresourceRange.levelCount = desc.mipLevels;
        viewInfo.subresourceRange.layerCount =
            desc.dimension == TextureDimensionV1::Cube ? 6u : 1u;
        VkImageView view = VK_NULL_HANDLE;
        if (vkCreateImageView_(device_, &viewInfo, nullptr, &view) != VK_SUCCESS) {
            vkFreeMemory_(device_, memory, nullptr);
            vkDestroyImage_(device_, image, nullptr);
            return FailHandle("vkCreateImageView failed");
        }
        GpuObject object;
        object.image = image;
        object.memory = memory;
        object.view = view;
        TextureEntry entry;
        entry.image = image;
        entry.memory = memory;
        entry.view = view;
        entry.width = desc.width;
        entry.height = desc.height;
        entry.cube = desc.dimension == TextureDimensionV1::Cube;
        entry.mipLevels = desc.mipLevels;
        if (entry.cube) {
            for (std::uint32_t face = 0; face < 6; ++face) {
                for (std::uint32_t mip = 0; mip < desc.mipLevels; ++mip) {
                    VkImageViewCreateInfo faceDesc = viewInfo;
                    faceDesc.viewType = VK_IMAGE_VIEW_TYPE_2D;
                    faceDesc.subresourceRange.baseMipLevel = mip;
                    faceDesc.subresourceRange.levelCount = 1;
                    faceDesc.subresourceRange.baseArrayLayer = face;
                    faceDesc.subresourceRange.layerCount = 1;
                    VkImageView faceView = VK_NULL_HANDLE;
                    if (vkCreateImageView_(device_, &faceDesc, nullptr, &faceView) != VK_SUCCESS) {
                        for (VkImageView created : entry.faceViews)
                            vkDestroyImageView_(device_, created, nullptr);
                        vkDestroyImageView_(device_, view, nullptr);
                        vkDestroyImage_(device_, image, nullptr);
                        vkFreeMemory_(device_, memory, nullptr);
                        return FailHandle("CreateTexture: cube face/mip view failed");
                    }
                    entry.faceViews.push_back(faceView);
                }
            }
        }
        entry.depthStencil = depth;
        entry.renderTarget = (desc.usage & static_cast<std::uint16_t>(TextureUsage::RenderTarget)) != 0;
        entry.format = format;
        entry.copySource = (desc.usage & static_cast<std::uint16_t>(TextureUsage::CopySource)) != 0u;
        entry.copyDestination =
            (desc.usage & static_cast<std::uint16_t>(TextureUsage::CopyDestination)) != 0u;
        entry.sampled = (desc.usage & static_cast<std::uint16_t>(TextureUsage::Sampled)) != 0u;
        entry.state = TextureState::Undefined;
        for (VkImageView faceView : entry.faceViews)
            Track(GpuObject{.view = faceView});
        const TextureHandle result = textures_.Add(std::move(entry));
        Track(std::move(object));
        return result;
    }

    bool GetTextureMemoryRequirements(const TextureDesc& desc, TextureMemoryRequirements& out) override {
        if (!initialized_ || !ValidateTextureShapeV1(desc)) return FailText("GetTextureMemoryRequirements: invalid texture shape");
        const bool depth = (desc.usage & static_cast<std::uint16_t>(TextureUsage::DepthStencil)) != 0;
        const bool color = (desc.usage & static_cast<std::uint16_t>(TextureUsage::RenderTarget)) != 0;
        if (depth == color || (depth && desc.format != TextureFormat::Depth32_Float) ||
            (color && desc.format != TextureFormat::RGBA8_Unorm &&
             desc.format != TextureFormat::RGBA16_Float))
            return FailText("GetTextureMemoryRequirements: unsupported texture description");
        if (desc.format == TextureFormat::RGBA16_Float) {
            if (!vkGetPhysicalDeviceFormatProperties_)
                return FailText("GetTextureMemoryRequirements: Vulkan format query unavailable");
            VkFormatProperties props{};
            vkGetPhysicalDeviceFormatProperties_(
                physicalDevice_, VK_FORMAT_R16G16B16A16_SFLOAT, &props);
            VkFormatFeatureFlags features = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT;
            if (desc.usage & static_cast<std::uint16_t>(TextureUsage::Sampled))
                features |= VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT |
                    VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
            if ((props.optimalTilingFeatures & features) != features)
                return FailText("GetTextureMemoryRequirements: RGBA16_Float features unavailable");
        }
        VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        info.flags = VK_IMAGE_CREATE_ALIAS_BIT |
            (desc.dimension == TextureDimensionV1::Cube ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0u);
        info.imageType = VK_IMAGE_TYPE_2D;
        info.format = depth ? VK_FORMAT_D32_SFLOAT :
            (desc.format == TextureFormat::RGBA16_Float
                ? VK_FORMAT_R16G16B16A16_SFLOAT : VK_FORMAT_R8G8B8A8_UNORM);
        info.extent = {desc.width, desc.height, 1};
        info.mipLevels = desc.mipLevels;
        info.arrayLayers = desc.dimension == TextureDimensionV1::Cube ? 6u : 1u;
        info.samples = VK_SAMPLE_COUNT_1_BIT;
        info.tiling = VK_IMAGE_TILING_OPTIMAL;
        info.usage = depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        if (desc.usage & static_cast<std::uint16_t>(TextureUsage::Sampled)) info.usage |= VK_IMAGE_USAGE_SAMPLED_BIT;
        if (desc.usage & static_cast<std::uint16_t>(TextureUsage::Storage)) info.usage |= VK_IMAGE_USAGE_STORAGE_BIT;
        if (desc.usage & static_cast<std::uint16_t>(TextureUsage::CopySource)) info.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        if (desc.usage & static_cast<std::uint16_t>(TextureUsage::CopyDestination)) info.usage |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        if (color) info.usage |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        VkImage image = VK_NULL_HANDLE;
        if (vkCreateImage_(device_, &info, nullptr, &image) != VK_SUCCESS)
            return FailText("GetTextureMemoryRequirements: vkCreateImage failed");
        if (!vkGetImageMemoryRequirements2_) {
            vkDestroyImage_(device_, image, nullptr);
            return FailText("GetTextureMemoryRequirements: vkGetImageMemoryRequirements2 unavailable");
        }
        VkMemoryDedicatedRequirements dedicated{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_REQUIREMENTS};
        VkMemoryRequirements2 requirements2{VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2};
        requirements2.pNext = &dedicated;
        VkImageMemoryRequirementsInfo2 requirementsInfo{VK_STRUCTURE_TYPE_IMAGE_MEMORY_REQUIREMENTS_INFO_2};
        requirementsInfo.image = image;
        vkGetImageMemoryRequirements2_(device_, &requirementsInfo, &requirements2);
        vkDestroyImage_(device_, image, nullptr);
        out = {};
        out.sizeBytes = requirements2.memoryRequirements.size;
        out.alignmentBytes = requirements2.memoryRequirements.alignment;
        out.memoryTypeBits = requirements2.memoryRequirements.memoryTypeBits;
        out.dedicatedAllocationRequired = dedicated.requiresDedicatedAllocation == VK_TRUE;
        return true;
    }

    TextureHeapHandle CreateTextureHeap(const TextureHeapDesc& desc) override {
        if (!initialized_ || !desc.sizeBytes || !desc.alignmentBytes || !desc.memoryTypeBits)
            return FailHandle("CreateTextureHeap: invalid size/alignment/memory type mask");
        for (std::uint32_t i = 0; i < memoryProperties_.memoryTypeCount; ++i) {
            if ((desc.memoryTypeBits & (1u << i)) == 0) continue;
            if ((memoryProperties_.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) == 0)
                continue;
            VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
            allocation.allocationSize = desc.sizeBytes;
            allocation.memoryTypeIndex = i;
            TextureHeapEntry entry;
            if (vkAllocateMemory_(device_, &allocation, nullptr, &entry.memory) != VK_SUCCESS)
                continue;
            entry.sizeBytes = desc.sizeBytes;
            entry.alignmentBytes = desc.alignmentBytes;
            entry.memoryTypeBits = desc.memoryTypeBits;
            entry.memoryTypeIndex = i;
            return textureHeaps_.Add(std::move(entry));
        }
        return FailHandle("CreateTextureHeap: no compatible device-local memory type");
    }

    TextureHandle CreatePlacedTexture(const TextureDesc& desc, TextureHeapHandle heapHandle,
                                      std::uint64_t offsetBytes) override {
        if (!initialized_) return FailHandle("CreatePlacedTexture: device not initialized");
        if (desc.dimension != TextureDimensionV1::Texture2D || desc.mipLevels != 1)
            return FailHandle("CreatePlacedTexture: cube/mip alias images not implemented");
        TextureHeapEntry* heap = textureHeaps_.Get(heapHandle);
        if (!heap) return FailHandle("CreatePlacedTexture: invalid heap");
        const bool depth = (desc.usage & static_cast<std::uint16_t>(TextureUsage::DepthStencil)) != 0;
        const bool color = (desc.usage & static_cast<std::uint16_t>(TextureUsage::RenderTarget)) != 0;
        if (!ValidateTextureShapeV1(desc) || depth == color ||
            (depth && desc.format != TextureFormat::Depth32_Float) ||
            (color && desc.format != TextureFormat::RGBA8_Unorm &&
             desc.format != TextureFormat::RGBA16_Float) ||
            (depth && (desc.usage & static_cast<std::uint16_t>(TextureUsage::Sampled)) &&
             (!SupportsSampledDepth32V1() || (desc.usage & static_cast<std::uint16_t>(TextureUsage::Storage)))) ||
            desc.residency != MemoryResidency::DeviceLocal)
            return FailHandle("CreatePlacedTexture: supports sampled RGBA16F/RGBA8 color or D32 depth");
        const VkFormat format = depth ? VK_FORMAT_D32_SFLOAT :
            (desc.format == TextureFormat::RGBA16_Float
                ? VK_FORMAT_R16G16B16A16_SFLOAT : VK_FORMAT_R8G8B8A8_UNORM);
        VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        info.flags = VK_IMAGE_CREATE_ALIAS_BIT;
        info.imageType = VK_IMAGE_TYPE_2D;
        info.format = format;
        info.extent = {desc.width, desc.height, 1};
        info.mipLevels = 1;
        info.arrayLayers = 1;
        info.samples = VK_SAMPLE_COUNT_1_BIT;
        info.tiling = VK_IMAGE_TILING_OPTIMAL;
        info.usage = depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        if (desc.usage & static_cast<std::uint16_t>(TextureUsage::Sampled)) info.usage |= VK_IMAGE_USAGE_SAMPLED_BIT;
        if (desc.usage & static_cast<std::uint16_t>(TextureUsage::Storage)) info.usage |= VK_IMAGE_USAGE_STORAGE_BIT;
        if (desc.usage & static_cast<std::uint16_t>(TextureUsage::CopySource)) info.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        if (desc.usage & static_cast<std::uint16_t>(TextureUsage::CopyDestination)) info.usage |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        VkImage image = VK_NULL_HANDLE;
        if (vkCreateImage_(device_, &info, nullptr, &image) != VK_SUCCESS)
            return FailHandle("CreatePlacedTexture: vkCreateImage failed");
        if (!vkGetImageMemoryRequirements2_) {
            vkDestroyImage_(device_, image, nullptr);
            return FailHandle("CreatePlacedTexture: vkGetImageMemoryRequirements2 unavailable");
        }
        VkMemoryDedicatedRequirements dedicated{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_REQUIREMENTS};
        VkMemoryRequirements2 requirements2{VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2};
        requirements2.pNext = &dedicated;
        VkImageMemoryRequirementsInfo2 requirementsInfo{VK_STRUCTURE_TYPE_IMAGE_MEMORY_REQUIREMENTS_INFO_2};
        requirementsInfo.image = image;
        vkGetImageMemoryRequirements2_(device_, &requirementsInfo, &requirements2);
        const VkMemoryRequirements& requirements = requirements2.memoryRequirements;
        if (dedicated.requiresDedicatedAllocation ||
            (requirements.memoryTypeBits & (1u << heap->memoryTypeIndex)) == 0 ||
            offsetBytes % requirements.alignment != 0 ||
            offsetBytes > heap->sizeBytes || requirements.size > heap->sizeBytes - offsetBytes) {
            vkDestroyImage_(device_, image, nullptr);
            return FailHandle("CreatePlacedTexture: native image requirements do not fit shared memory");
        }
        if (vkBindImageMemory_(device_, image, heap->memory, offsetBytes) != VK_SUCCESS) {
            vkDestroyImage_(device_, image, nullptr);
            return FailHandle("CreatePlacedTexture: vkBindImageMemory failed");
        }
        VkImageViewCreateInfo viewInfo{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        viewInfo.image = image;
        viewInfo.viewType = desc.dimension == TextureDimensionV1::Cube
            ? VK_IMAGE_VIEW_TYPE_CUBE : VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = format;
        viewInfo.subresourceRange.aspectMask = depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
        viewInfo.subresourceRange.levelCount = desc.mipLevels;
        viewInfo.subresourceRange.layerCount =
            desc.dimension == TextureDimensionV1::Cube ? 6u : 1u;
        VkImageView view = VK_NULL_HANDLE;
        if (vkCreateImageView_(device_, &viewInfo, nullptr, &view) != VK_SUCCESS) {
            vkDestroyImage_(device_, image, nullptr);
            return FailHandle("CreatePlacedTexture: vkCreateImageView failed");
        }
        TextureEntry entry;
        entry.image = image;
        entry.view = view;
        entry.width = desc.width;
        entry.height = desc.height;
        entry.depthStencil = depth;
        entry.renderTarget = (desc.usage & static_cast<std::uint16_t>(TextureUsage::RenderTarget)) != 0;
        entry.format = format;
        entry.sampled = (desc.usage & static_cast<std::uint16_t>(TextureUsage::Sampled)) != 0u;
        entry.copySource = (desc.usage & static_cast<std::uint16_t>(TextureUsage::CopySource)) != 0u;
        entry.heap = heapHandle;
        entry.state = TextureState::Undefined;
        const TextureHandle result = textures_.Add(std::move(entry));
        ++heap->liveTextures;
        Track(GpuObject{.image = image, .view = view});
        return result;
    }

    bool AliasingBarrier(CommandListHandle handle, TextureHandle beforeHandle,
                         TextureHandle afterHandle) override {
        if (!ValidCommandList(handle)) return FailText("AliasingBarrier: invalid command list");
        TextureEntry* before = textures_.Get(beforeHandle);
        TextureEntry* after = textures_.Get(afterHandle);
        if (!before || !after || !before->heap || before->heap != after->heap ||
            beforeHandle == afterHandle)
            return FailText("AliasingBarrier: textures must be distinct occupants of the same shared allocation");
        if (!RememberTextureState(afterHandle, *after)) return false;
        VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        barrier.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        vkCmdPipelineBarrier_(commandBuffers_[encoderSlot_],
            VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
            0, 1, &barrier, 0, nullptr, 0, nullptr);
        after->state = TextureState::Undefined;
        after->laidOut = false;
        return true;
    }

    bool TransitionTexture(CommandListHandle handle, TextureHandle texture, TextureState after) override {
        if (!ValidCommandList(handle) || skipFrame_) return FailText("TransitionTexture: invalid command list/frame");
        TextureEntry* entry = textures_.Get(texture);
        if (!entry)
            return FailText("TransitionTexture: invalid texture");
        const TextureState before = entry->state;
        // Same-layout write-after-write still needs an execution/memory dependency
        // on Vulkan (notably the depth attachment reused by consecutive frames).
        const bool sameStateWrite = before == after &&
            (after == TextureState::ColorAttachment || after == TextureState::DepthAttachment ||
             after == TextureState::Storage || after == TextureState::CopyDestination);
        if (before == after && !sameStateWrite) return true;
        if (!RememberTextureState(texture, *entry)) return false;
        struct StateInfo { VkImageLayout layout; VkAccessFlags access; VkPipelineStageFlags stage; };
        const auto stateInfo = [](TextureState state, bool depth) -> StateInfo {
            switch (state) {
            case TextureState::Undefined: return {VK_IMAGE_LAYOUT_UNDEFINED, 0, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT};
            case TextureState::ColorAttachment: return {VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT};
            case TextureState::DepthAttachment: return {VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT};
            case TextureState::ShaderRead: return {VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT};
            case TextureState::Storage: return {VK_IMAGE_LAYOUT_GENERAL,
                VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT};
            case TextureState::CopySource: return {VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT};
            case TextureState::CopyDestination: return {VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT};
            case TextureState::Present: return {VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, 0, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT};
            }
            (void)depth;
            return {VK_IMAGE_LAYOUT_UNDEFINED, 0, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT};
        };
        const StateInfo src = stateInfo(before, entry->depthStencil);
        const StateInfo dst = stateInfo(after, entry->depthStencil);
        VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        barrier.srcAccessMask = src.access;
        barrier.dstAccessMask = dst.access;
        barrier.oldLayout = src.layout;
        barrier.newLayout = dst.layout;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = entry->image;
        barrier.subresourceRange = {
            static_cast<VkImageAspectFlags>(entry->depthStencil
                ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT),
            0, entry->mipLevels, 0, entry->cube ? 6u : 1u};
        vkCmdPipelineBarrier_(commandBuffers_[encoderSlot_], src.stage, dst.stage, 0,
                              0, nullptr, 0, nullptr, 1, &barrier);
        entry->state = after;
        entry->laidOut = true;
        return true;
    }

    bool BeginTextureRenderPass(CommandListHandle handle, TextureHandle color,
                                TextureHandle depth, const float clearColor[4]) override {
        if (!ValidCommandList(handle) || skipFrame_ || renderingActive_ || !clearColor)
            return FailText("BeginTextureRenderPass: invalid command list or nested pass");
        TextureEntry* colorEntry = textures_.Get(color);
        TextureEntry* depthEntry = textures_.Get(depth);
        if (!colorEntry || colorEntry->cube || colorEntry->depthStencil ||
            colorEntry->state != TextureState::ColorAttachment ||
            !depthEntry || !depthEntry->depthStencil || depthEntry->state != TextureState::DepthAttachment)
            return FailText("BeginTextureRenderPass: invalid attachment or state");
        VkRenderingAttachmentInfo colorAttachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        colorAttachment.imageView = colorEntry->view;
        colorAttachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        colorAttachment.clearValue.color = {clearColor[0], clearColor[1], clearColor[2], clearColor[3]};
        VkRenderingAttachmentInfo depthAttachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        depthAttachment.imageView = depthEntry->view;
        depthAttachment.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depthAttachment.storeOp = (depthEntry->copySource || depthEntry->sampled)
            ? VK_ATTACHMENT_STORE_OP_STORE
            : VK_ATTACHMENT_STORE_OP_DONT_CARE;
        depthAttachment.clearValue.depthStencil = {1.0f, 0};
        VkRenderingInfo renderingInfo{VK_STRUCTURE_TYPE_RENDERING_INFO};
        renderingInfo.renderArea = {{0, 0}, {colorEntry->width, colorEntry->height}};
        renderingInfo.layerCount = 1;
        renderingInfo.colorAttachmentCount = 1;
        renderingInfo.pColorAttachments = &colorAttachment;
        renderingInfo.pDepthAttachment = &depthAttachment;
        vkCmdBeginRendering_(commandBuffers_[encoderSlot_], &renderingInfo);
        renderingActive_ = true;
        renderingOffscreen_ = true;
        return true;
    }

    bool SupportsTextureMrtV1() const noexcept override { return initialized_ && vkCmdBeginRendering_; }
    bool SupportsTextureMrt3V1() const noexcept override { return SupportsTextureMrtV1(); }
    bool SupportsTextureMrt4V1() const noexcept override { return SupportsTextureMrtV1(); }
    bool BeginTextureMrtPassV1(CommandListHandle handle,const TextureHandle* colors,std::uint32_t count,
                               TextureHandle depth,const float (*clear)[4]) override {
        if(!ValidCommandList(handle)||skipFrame_||renderingActive_||!colors||!clear||(count!=2&&count!=3&&count!=4))
            return FailText("BeginTextureMrtPassV1: invalid pass/count");
        auto* z=textures_.Get(depth);
        if(!z||!z->depthStencil||z->cube||z->mipLevels!=1||z->state!=TextureState::DepthAttachment)
            return FailText("BeginTextureMrtPassV1: invalid depth");
        VkRenderingAttachmentInfo a[4]{};
        VkFormat formats[4]{};
        for(unsigned i=0;i<count;++i){
            auto* c=textures_.Get(colors[i]);
            if(!c||!c->renderTarget||c->depthStencil||c->cube||c->mipLevels!=1||
                c->state!=TextureState::ColorAttachment||c->width!=z->width||c->height!=z->height)
                return FailText("BeginTextureMrtPassV1: incompatible color");
            for(unsigned j=0;j<i;++j){
                if(colors[i]==colors[j])return FailText("BeginTextureMrtPassV1: duplicate color");
                if(c->heap&&c->heap==textures_.Get(colors[j])->heap)return FailText("BeginTextureMrtPassV1: shared color heap unsupported");
            }
            if(c->heap&&c->heap==z->heap)return FailText("BeginTextureMrtPassV1: shared depth heap unsupported");
            formats[i]=c->format;
            a[i].sType=VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
            a[i].imageView=c->view;a[i].imageLayout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            a[i].loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;a[i].storeOp=VK_ATTACHMENT_STORE_OP_STORE;
            for(unsigned k=0;k<4;++k)a[i].clearValue.color.float32[k]=clear[i][k];
        }
        VkRenderingAttachmentInfo d{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        d.imageView=z->view;d.imageLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        d.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;d.storeOp=VK_ATTACHMENT_STORE_OP_STORE;d.clearValue.depthStencil={1,0};
        VkRenderingInfo info{VK_STRUCTURE_TYPE_RENDERING_INFO};
        info.renderArea={{0,0},{z->width,z->height}};info.layerCount=1;
        info.colorAttachmentCount=count;info.pColorAttachments=a;info.pDepthAttachment=&d;
        vkCmdBeginRendering_(commandBuffers_[encoderSlot_],&info);
        mrtActive_=true;mrtCount_=count;std::copy_n(formats,count,mrtFormats_);
        boundPipeline_={};renderingActive_=true;renderingOffscreen_=true;return true;
    }

    bool BeginTextureRegionPassV1(CommandListHandle handle, TextureHandle color,
                                TextureHandle depth,std::uint32_t x,std::uint32_t y,
                                std::uint32_t w,std::uint32_t h,const float clearColor[4]) override {
        if (!ValidCommandList(handle) || skipFrame_ || renderingActive_ || !clearColor)
            return FailText("BeginTextureRegionPassV1: invalid command list or nested pass");
        TextureEntry* colorEntry = textures_.Get(color);
        TextureEntry* depthEntry = textures_.Get(depth);
        if (!colorEntry || colorEntry->cube || colorEntry->depthStencil ||
            colorEntry->state != TextureState::ColorAttachment ||
            !depthEntry || !depthEntry->depthStencil || depthEntry->state != TextureState::DepthAttachment)
            return FailText("BeginTextureRegionPassV1: invalid attachment or state");
        if(depthEntry->cube||!w||!h||colorEntry->width!=depthEntry->width||
           colorEntry->height!=depthEntry->height||std::uint64_t(x)+w>colorEntry->width||
           std::uint64_t(y)+h>colorEntry->height)
            return FailText("BeginTextureRegionPassV1: invalid rectangle");
        VkRenderingAttachmentInfo colorAttachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        colorAttachment.imageView = colorEntry->view;
        colorAttachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        colorAttachment.clearValue.color = {clearColor[0], clearColor[1], clearColor[2], clearColor[3]};
        VkRenderingAttachmentInfo depthAttachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        depthAttachment.imageView = depthEntry->view;
        depthAttachment.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        depthAttachment.clearValue.depthStencil = {1.0f, 0};
        VkRenderingInfo renderingInfo{VK_STRUCTURE_TYPE_RENDERING_INFO};
        renderingInfo.renderArea = {{int32_t(x),int32_t(y)},{w,h}};
        renderingInfo.layerCount = 1;
        renderingInfo.colorAttachmentCount = 1;
        renderingInfo.pColorAttachments = &colorAttachment;
        renderingInfo.pDepthAttachment = &depthAttachment;
        vkCmdBeginRendering_(commandBuffers_[encoderSlot_], &renderingInfo);
        const VkViewport viewport{float(x),float(y),float(w),float(h),0.f,1.f};
        const VkRect2D scissor{{int32_t(x),int32_t(y)},{w,h}};
        vkCmdSetViewport_(commandBuffers_[encoderSlot_],0,1,&viewport);
        vkCmdSetScissor_(commandBuffers_[encoderSlot_],0,1,&scissor);
        renderingActive_ = true;
        renderingOffscreen_ = true;
        return true;
    }

    bool SupportsDepthOnlyRegionPassV1() const noexcept override {return SupportsSampledDepth32V1();}
    bool BeginDepthRegionPassV1(CommandListHandle handle,TextureHandle depth,
        std::uint32_t x,std::uint32_t y,std::uint32_t w,std::uint32_t h) override {
        if(!ValidCommandList(handle)||skipFrame_||renderingActive_)
            return FailText("BeginDepthRegionPassV1: invalid command list or nested pass");
        const auto* z=textures_.Get(depth);
        if(!z||z->cube||!z->depthStencil||z->state!=TextureState::DepthAttachment)
            return FailText("BeginDepthRegionPassV1: invalid depth attachment/state");
        if(!w||!h||std::uint64_t(x)+w>z->width||std::uint64_t(y)+h>z->height)
            return FailText("BeginDepthRegionPassV1: invalid rectangle");
        VkRenderingAttachmentInfo attachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        attachment.imageView=z->view;attachment.imageLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        attachment.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;attachment.storeOp=VK_ATTACHMENT_STORE_OP_STORE;
        attachment.clearValue.depthStencil={1.f,0};
        VkRenderingInfo renderingInfo{VK_STRUCTURE_TYPE_RENDERING_INFO};
        renderingInfo.renderArea={{int32_t(x),int32_t(y)},{w,h}};
        renderingInfo.layerCount=1;renderingInfo.pDepthAttachment=&attachment;
        vkCmdBeginRendering_(commandBuffers_[encoderSlot_],&renderingInfo);
        const VkViewport viewport{float(x),float(y),float(w),float(h),0.f,1.f};
        const VkRect2D scissor{{int32_t(x),int32_t(y)},{w,h}};
        vkCmdSetViewport_(commandBuffers_[encoderSlot_],0,1,&viewport);
        vkCmdSetScissor_(commandBuffers_[encoderSlot_],0,1,&scissor);
        renderingActive_=true;renderingOffscreen_=true;
        return true;
    }
    bool BeginTextureCubeFacePass(CommandListHandle handle, TextureHandle cube,
                                  TextureHandle depth, std::uint32_t face,
                                  std::uint32_t mip, const float clearColor[4]) override {
        if (!ValidCommandList(handle) || skipFrame_ || renderingActive_ || !clearColor)
            return FailText("BeginTextureCubeFacePass: invalid command/frame/pass");
        const TextureEntry* color = textures_.Get(cube);
        const TextureEntry* z = textures_.Get(depth);
        if (!color || !color->cube || !color->view ||
            color->state != TextureState::ColorAttachment ||
            face >= 6 || mip >= color->mipLevels ||
            !z || !z->depthStencil || !z->view ||
            z->state != TextureState::DepthAttachment)
            return FailText("BeginTextureCubeFacePass: invalid cube face/mip/attachment");
        const auto width = std::max<std::uint32_t>(1, color->width >> mip);
        const auto height = std::max<std::uint32_t>(1, color->height >> mip);
        if (z->width != width || z->height != height ||
            color->faceViews.size() != 6u * color->mipLevels)
            return FailText("BeginTextureCubeFacePass: depth extent or face views mismatch");
        VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        ca.imageView = color->faceViews[face * color->mipLevels + mip];
        ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        ca.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        ca.clearValue.color = {clearColor[0], clearColor[1], clearColor[2], clearColor[3]};
        VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        da.imageView = z->view;
        da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        da.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        da.clearValue.depthStencil = {1.0f, 0};
        VkRenderingInfo info{VK_STRUCTURE_TYPE_RENDERING_INFO};
        info.renderArea = {{0,0},{width,height}};
        info.layerCount = 1;
        info.colorAttachmentCount = 1;
        info.pColorAttachments = &ca;
        info.pDepthAttachment = &da;
        vkCmdBeginRendering_(commandBuffers_[encoderSlot_], &info);
        renderingActive_ = true;
        renderingOffscreen_ = true;
        return true;
    }

    bool CopyTextureToSwapChain(CommandListHandle handle, TextureHandle source,
                                SwapChainHandle target) override {
        if (!ValidCommandList(handle) || skipFrame_ || renderingActive_ ||
            swapImageAcquired_ || acquireWaitPending_ || !ValidSwap(target))
            return FailText("CopyTextureToSwapChain: invalid command list/frame/pass, duplicate acquire, or swap chain");
        TextureEntry* src = textures_.Get(source);
        if (!src || src->cube || src->depthStencil ||
            src->state != TextureState::CopySource ||
            src->format != VK_FORMAT_R8G8B8A8_UNORM ||
            src->width != width_ || src->height != height_)
            return FailText("CopyTextureToSwapChain: source must be matching RGBA8 CopySource texture");
        SwapChainEntry& swap = swapChainObjects_;
        const VkResult acquired = AcquireImage(swap.swapChain, &acquiredImage_);
        if (acquired == VK_ERROR_OUT_OF_DATE_KHR) {
            if (!DestroySwapChainObjects() || !CreateSwapChainObjects(width_, height_)) return false;
            skipFrame_ = true;
            return true;
        }
        if (!CheckAcquire(acquired)) return false;
        swapImageAcquired_ = true;
        acquireWaitPending_ = true;
        VkImageMemoryBarrier toCopy{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        toCopy.srcAccessMask = 0;
        toCopy.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        toCopy.oldLayout = swap.firstUse[acquiredImage_] ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        toCopy.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toCopy.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toCopy.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toCopy.image = swap.images[acquiredImage_];
        toCopy.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier_(commandBuffers_[encoderSlot_],
            swap.firstUse[acquiredImage_] ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT : VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &toCopy);
        VkImageCopy region{};
        region.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.extent = {width_, height_, 1};
        vkCmdCopyImage_(commandBuffers_[encoderSlot_], src->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                        swap.images[acquiredImage_], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        VkImageMemoryBarrier toPresent{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        toPresent.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        toPresent.dstAccessMask = 0;
        toPresent.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toPresent.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        toPresent.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toPresent.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toPresent.image = swap.images[acquiredImage_];
        toPresent.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier_(commandBuffers_[encoderSlot_], VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr, 1, &toPresent);
        swap.firstUse[acquiredImage_] = VK_FALSE;
        return true;
    }

    bool CopyTextureToBuffer(CommandListHandle handle, TextureHandle source,
                             BufferHandle destination,
                             std::uint64_t destinationOffset,
                             std::uint32_t rowPitchBytes) override {
        if (!ValidCommandList(handle) || skipFrame_ || renderingActive_)
            return FailText("CopyTextureToBuffer: invalid command list/frame/pass");
        TextureEntry* src = textures_.Get(source);
        BufferEntry* dst = buffers_.Get(destination);
        if (!src || src->cube || !src->image ||
            src->state != TextureState::CopySource ||
            !dst || !dst->buffer ||
            !(dst->usage & static_cast<std::uint16_t>(BufferUsage::CopyDestination)) ||
            dst->state != BufferState::CopyDestination)
            return FailText("CopyTextureToBuffer: source/destination state or usage mismatch");
        const std::uint32_t texelBytes =
            src->format == VK_FORMAT_R32G32B32A32_SFLOAT ? 16u : src->format == VK_FORMAT_R16G16B16A16_SFLOAT ? 8u : 4u;
        if (src->format != VK_FORMAT_R32G32B32A32_SFLOAT && src->format != VK_FORMAT_R16G16B16A16_SFLOAT &&
            src->format != VK_FORMAT_R8G8B8A8_UNORM &&
            src->format != VK_FORMAT_R8G8B8A8_SRGB &&
            src->format != VK_FORMAT_D32_SFLOAT)
            return FailText("CopyTextureToBuffer: unsupported texel format");
        const std::uint64_t tightRowBytes =
            static_cast<std::uint64_t>(src->width) * texelBytes;
        if (rowPitchBytes < tightRowBytes || (rowPitchBytes & 255u) != 0u ||
            (destinationOffset & 511u) != 0u)
            return FailText("CopyTextureToBuffer: row pitch/offset alignment mismatch");
        const std::uint64_t copyBytes =
            static_cast<std::uint64_t>(rowPitchBytes) * src->height;
        if (destinationOffset > dst->sizeBytes ||
            copyBytes > dst->sizeBytes - destinationOffset)
            return FailText("CopyTextureToBuffer: destination range too small");
        if (!vkCmdCopyImageToBuffer_)
            return FailText("CopyTextureToBuffer: vkCmdCopyImageToBuffer unavailable");

        VkBufferImageCopy region{};
        region.bufferOffset = dst->slabOffset + destinationOffset;
        region.bufferRowLength = rowPitchBytes / texelBytes;
        region.bufferImageHeight = src->height;
        region.imageSubresource.aspectMask =
            src->depthStencil ? VK_IMAGE_ASPECT_DEPTH_BIT
                              : VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.mipLevel = 0u;
        region.imageSubresource.baseArrayLayer = 0u;
        region.imageSubresource.layerCount = 1u;
        region.imageExtent = {src->width, src->height, 1u};
        vkCmdCopyImageToBuffer_(
            commandBuffers_[encoderSlot_], src->image,
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            dst->buffer, 1u, &region);
        if (std::find(pendingBufferWrites_.begin(), pendingBufferWrites_.end(),
                      destination) == pendingBufferWrites_.end())
            pendingBufferWrites_.push_back(destination);
        return true;
    }

    bool CopyBufferToTexture2DV1(CommandListHandle handle, BufferHandle upload,
                                 std::uint64_t bufferOffset,
                                 std::uint32_t rowPitchBytes,
                                 TextureHandle texture) override {
        return CopyBufferToTexture2DMipV1(
            handle,upload,bufferOffset,rowPitchBytes,texture,0u);
    }

    bool CopyBufferToTexture2DMipV1(CommandListHandle handle, BufferHandle upload,
                                    std::uint64_t bufferOffset,
                                    std::uint32_t rowPitchBytes,
                                    TextureHandle texture, std::uint32_t mip) override {
        if (!ValidCommandList(handle) || skipFrame_ || renderingActive_)
            return FailText("CopyBufferToTexture2DMipV1: invalid command/frame/pass");
        const BufferEntry* src = buffers_.Get(upload);
        const TextureEntry* dst = textures_.Get(texture);
        if (!src || !src->buffer || src->residency != MemoryResidency::HostVisible ||
            !(src->usage & static_cast<std::uint16_t>(BufferUsage::CopySource)))
            return FailText("CopyBufferToTexture2DMipV1: requires HostVisible CopySource buffer");
        if (!dst || !dst->image || dst->cube || !dst->copyDestination ||
            dst->state != TextureState::CopyDestination || mip >= dst->mipLevels ||
            (dst->format != VK_FORMAT_R8G8B8A8_UNORM &&
             dst->format != VK_FORMAT_R8G8B8A8_SRGB))
            return FailText("CopyBufferToTexture2DMipV1: RGBA8 Texture2D CopyDestination/mip invalid");
        if (!vkCmdCopyBufferToImage_)
            return FailText("CopyBufferToTexture2DMipV1: Vulkan copy API unavailable");
        const std::uint32_t width=(std::max)(1u,dst->width>>mip);
        const std::uint32_t height=(std::max)(1u,dst->height>>mip);
        const std::uint64_t tightBytes = static_cast<std::uint64_t>(width) * 4u;
        if ((bufferOffset & 511u) || (rowPitchBytes & 255u) ||
            !rowPitchBytes || rowPitchBytes < tightBytes)
            return FailText("CopyBufferToTexture2DMipV1: invalid 512-byte offset / 256-byte row pitch");
        const std::uint64_t totalBytes =
            static_cast<std::uint64_t>(rowPitchBytes) * height;
        if (bufferOffset > src->sizeBytes || totalBytes > src->sizeBytes - bufferOffset)
            return FailText("CopyBufferToTexture2DMipV1: source buffer range too small");
        VkBufferImageCopy region{};
        region.bufferOffset = src->slabOffset + bufferOffset;
        region.bufferRowLength = rowPitchBytes / 4u;
        region.bufferImageHeight = height;
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.mipLevel = mip;
        region.imageSubresource.baseArrayLayer = 0u;
        region.imageSubresource.layerCount = 1u;
        region.imageExtent = {width,height,1u};
        vkCmdCopyBufferToImage_(
            commandBuffers_[encoderSlot_], src->buffer,
            dst->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &region);
        return true;
    }

    bool CopyBufferToCubeFaceMipV1(CommandListHandle handle, BufferHandle upload,
                                    std::uint64_t bufferOffset, std::uint32_t rowPitchBytes,
                                    TextureHandle cube, std::uint32_t face,
                                    std::uint32_t mip) override {
        if (!ValidCommandList(handle) || skipFrame_ || renderingActive_)
            return FailText("CopyBufferToCubeFaceMipV1: invalid command/frame/pass");
        const BufferEntry* src = buffers_.Get(upload);
        const TextureEntry* dst = textures_.Get(cube);
        if (!src || !src->buffer || src->residency != MemoryResidency::HostVisible ||
            !(src->usage & static_cast<std::uint16_t>(BufferUsage::CopySource)))
            return FailText("CopyBufferToCubeFaceMipV1: requires HostVisible CopySource buffer");
        if (!dst || !dst->image || !dst->cube || !dst->copyDestination ||
            dst->state != TextureState::CopyDestination ||
            dst->format != VK_FORMAT_R16G16B16A16_SFLOAT ||
            face >= 6 || mip >= dst->mipLevels)
            return FailText("CopyBufferToCubeFaceMipV1: Cube CopyDestination/face/mip/format invalid");
        if (!vkCmdCopyBufferToImage_)
            return FailText("CopyBufferToCubeFaceMipV1: Vulkan copy API unavailable");
        const std::uint32_t width = (std::max)(1u, dst->width >> mip);
        const std::uint32_t height = (std::max)(1u, dst->height >> mip);
        const std::uint64_t tightBytes = static_cast<std::uint64_t>(width) * 8u;
        if ((bufferOffset & 511u) || (rowPitchBytes & 255u) ||
            !rowPitchBytes || rowPitchBytes < tightBytes)
            return FailText("CopyBufferToCubeFaceMipV1: invalid 512-byte offset / 256-byte row pitch");
        const std::uint64_t totalBytes = static_cast<std::uint64_t>(rowPitchBytes) * height;
        if (bufferOffset > src->sizeBytes || totalBytes > src->sizeBytes - bufferOffset)
            return FailText("CopyBufferToCubeFaceMipV1: source buffer range too small");
        VkBufferImageCopy region{};
        region.bufferOffset = src->slabOffset + bufferOffset;
        region.bufferRowLength = rowPitchBytes / 8u;
        region.bufferImageHeight = height;
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.mipLevel = mip;
        region.imageSubresource.baseArrayLayer = face;
        region.imageSubresource.layerCount = 1u;
        region.imageExtent = {width, height, 1u};
        // HostVisible buffers are HOST_COHERENT in this RHI. Contents are
        // written before submission; queue submission establishes host-to-
        // device availability. The caller keeps the buffer until its fence.
        vkCmdCopyBufferToImage_(
            commandBuffers_[encoderSlot_], src->buffer,
            dst->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        return true;
    }

    ShaderHandle CreateShader(ShaderStage stage, const void* source, std::uint64_t sourceSize,
                              const char* entryPoint, const char* stageTarget) override {
        if (!initialized_) return FailHandle("Device not initialized");
        (void)entryPoint; // SPIR-V entry point is fixed at build time ("main").
        (void)stageTarget;
        if (!source || !sourceSize) return FailHandle("CreateShader: missing source");
        if (sourceSize > (std::numeric_limits<std::size_t>::max)())
            return FailHandle("CreateShader: source size exceeds addressable span");
        // Source is an explicit byte span. A single optional final NUL is
        // accepted for existing callers; embedded NULs are not source text.
        // Match only the supported build-time-compiled shader set.
        const char* text = static_cast<const char*>(source);
        const auto size = static_cast<std::size_t>(sourceSize);
        const auto* terminator = static_cast<const char*>(std::memchr(text, 0, size));
        if (terminator && terminator != text + size - 1)
            return FailHandle("CreateShader: embedded NUL in source span");
        const std::size_t length = size - (terminator ? 1u : 0u);
        if (!length) return FailHandle("CreateShader: empty source span");
        const std::uint32_t* spirv = nullptr;
        std::uint64_t spirvWords = 0;
        if (stage == ShaderStage::Vertex && length == std::strlen(kCanonicalVertex) &&
            std::memcmp(text, kCanonicalVertex, length) == 0) {
            spirv = kDemoVertSpirv;
            spirvWords = sizeof(kDemoVertSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Vertex &&
                   length == std::strlen(black::horizon::shaders::kShadowClipmapVertexGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kShadowClipmapVertexGlsl,length)==0) {
            spirv=kShadowClipmapVertexSpirv;
            spirvWords=sizeof(kShadowClipmapVertexSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Vertex &&
                   length == std::strlen(black::horizon::shaders::kShadowMaskVertexGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kShadowMaskVertexGlsl,length)==0) {
            spirv=kShadowMaskVertexSpirv;
            spirvWords=sizeof(kShadowMaskVertexSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kShadowMaskPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kShadowMaskPixelGlsl,length)==0) {
            spirv=kShadowMaskPixelSpirv;
            spirvWords=sizeof(kShadowMaskPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Vertex &&
                   length == std::strlen(black::horizon::shaders::kShadowPageVertexGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kShadowPageVertexGlsl,length)==0) {
            spirv=kShadowPageVertexSpirv;
            spirvWords=sizeof(kShadowPageVertexSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Vertex &&
                   length == std::strlen(black::horizon::shaders::kNormalVertexGlsl) &&
                   std::memcmp(text, black::horizon::shaders::kNormalVertexGlsl, length) == 0) {
            spirv = kBlackHorizonNormalVertSpirv;
            spirvWords = sizeof(kBlackHorizonNormalVertSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Vertex &&
                   length == std::strlen(black::horizon::shaders::kMatrixVertexGlsl) &&
                   std::memcmp(text, black::horizon::shaders::kMatrixVertexGlsl, length) == 0) {
            spirv = kBlackHorizonMatrixVertSpirv;
            spirvWords = sizeof(kBlackHorizonMatrixVertSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kCubeLod0PixelGlsl) &&
                   std::memcmp(text, black::horizon::shaders::kCubeLod0PixelGlsl, length) == 0) {
            spirv = kBlackHorizonCubeLod0FragSpirv;
            spirvWords = sizeof(kBlackHorizonCubeLod0FragSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kCubeLod1PixelGlsl) &&
                   std::memcmp(text, black::horizon::shaders::kCubeLod1PixelGlsl, length) == 0) {
            spirv = kBlackHorizonCubeLod1FragSpirv;
            spirvWords = sizeof(kBlackHorizonCubeLod1FragSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kDisplayAdjustmentPixelGlsl) &&
                   std::memcmp(text, black::horizon::shaders::kDisplayAdjustmentPixelGlsl, length) == 0) {
            spirv = kDisplayAdjustmentFragSpirv;
            spirvWords = sizeof(kDisplayAdjustmentFragSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kHdrSceneCompositePixelGlsl) &&
                   std::memcmp(text, black::horizon::shaders::kHdrSceneCompositePixelGlsl, length) == 0) {
            spirv = kBlackHorizonHdrSceneCompositeFragSpirv;
            spirvWords = sizeof(kBlackHorizonHdrSceneCompositeFragSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kHdrSceneSpatialAAPixelGlsl) &&
                   std::memcmp(text, black::horizon::shaders::kHdrSceneSpatialAAPixelGlsl, length) == 0) {
            spirv = kBlackHorizonHdrSceneSpatialAAFragSpirv;
            spirvWords = sizeof(kBlackHorizonHdrSceneSpatialAAFragSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kHdrSceneFilmicPixelGlsl) &&
                   std::memcmp(text, black::horizon::shaders::kHdrSceneFilmicPixelGlsl, length) == 0) {
            spirv = kBlackHorizonHdrSceneFilmicFragSpirv;
            spirvWords = sizeof(kBlackHorizonHdrSceneFilmicFragSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kGeometryResolveGlsl) &&
            std::memcmp(text,kGeometryResolveGlsl,length)==0) {
            spirv=kGeometryResolveSpirv;spirvWords=sizeof(kGeometryResolveSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneGbufferGeometricCompactPlaneGlsl) &&
            std::memcmp(text,kSceneGbufferGeometricCompactPlaneGlsl,length)==0) {
            spirv=kSceneGbufferGeometricCompactPlaneSpirv;spirvWords=sizeof(kSceneGbufferGeometricCompactPlaneSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneGbufferMappedCompactPlaneGlsl) &&
            std::memcmp(text,kSceneGbufferMappedCompactPlaneGlsl,length)==0) {
            spirv=kSceneGbufferMappedCompactPlaneSpirv;spirvWords=sizeof(kSceneGbufferMappedCompactPlaneSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneGbufferGeometricRasterPlaneGlsl) &&
            std::memcmp(text,kSceneGbufferGeometricRasterPlaneGlsl,length)==0) {
            spirv=kSceneGbufferGeometricRasterPlaneSpirv;spirvWords=sizeof(kSceneGbufferGeometricRasterPlaneSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneGbufferMappedRasterPlaneGlsl) &&
            std::memcmp(text,kSceneGbufferMappedRasterPlaneGlsl,length)==0) {
            spirv=kSceneGbufferMappedRasterPlaneSpirv;spirvWords=sizeof(kSceneGbufferMappedRasterPlaneSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneGbufferGeometricFusedGlsl) &&
            std::memcmp(text,kSceneGbufferGeometricFusedGlsl,length)==0) {
            spirv=kSceneGbufferGeometricFusedSpirv;spirvWords=sizeof(kSceneGbufferGeometricFusedSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneGbufferMappedFusedGlsl) &&
            std::memcmp(text,kSceneGbufferMappedFusedGlsl,length)==0) {
            spirv=kSceneGbufferMappedFusedSpirv;spirvWords=sizeof(kSceneGbufferMappedFusedSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneGbufferGeometricGlsl) &&
            std::memcmp(text,kSceneGbufferGeometricGlsl,length)==0) {
            spirv=kSceneGbufferGeometricSpirv;spirvWords=sizeof(kSceneGbufferGeometricSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneGbufferMappedGlsl) &&
            std::memcmp(text,kSceneGbufferMappedGlsl,length)==0) {
            spirv=kSceneGbufferMappedSpirv;spirvWords=sizeof(kSceneGbufferMappedSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneForwardGeometricGlsl) &&
            std::memcmp(text,kSceneForwardGeometricGlsl,length)==0) {
            spirv=kSceneForwardGeometricSpirv;spirvWords=sizeof(kSceneForwardGeometricSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneForwardMappedGlsl) &&
            std::memcmp(text,kSceneForwardMappedGlsl,length)==0) {
            spirv=kSceneForwardMappedSpirv;spirvWords=sizeof(kSceneForwardMappedSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneDeferredResolveGlsl) &&
            std::memcmp(text,kSceneDeferredResolveGlsl,length)==0) {
            spirv=kSceneDeferredResolveSpirv;spirvWords=sizeof(kSceneDeferredResolveSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kScenePbrForwardGeometricGlsl) &&
            std::memcmp(text,kScenePbrForwardGeometricGlsl,length)==0) {
            spirv=kScenePbrForwardGeometricSpirv;spirvWords=sizeof(kScenePbrForwardGeometricSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kScenePbrForwardMappedGlsl) &&
            std::memcmp(text,kScenePbrForwardMappedGlsl,length)==0) {
            spirv=kScenePbrForwardMappedSpirv;spirvWords=sizeof(kScenePbrForwardMappedSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kScenePbrTiledResolveGlsl) &&
            std::memcmp(text,kScenePbrTiledResolveGlsl,length)==0) {
            spirv=kScenePbrTiledResolveSpirv;spirvWords=sizeof(kScenePbrTiledResolveSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneSunVisibilityGlsl) &&
            std::memcmp(text,kSceneSunVisibilityGlsl,length)==0) {
            spirv=kSceneSunVisibilitySpirv;spirvWords=sizeof(kSceneSunVisibilitySpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kScenePlanarGeomGlsl) &&
            std::memcmp(text,kScenePlanarGeomGlsl,length)==0) {
            spirv=kScenePlanarGeomSpirv;spirvWords=sizeof(kScenePlanarGeomSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kScenePlanarMappedGlsl) &&
            std::memcmp(text,kScenePlanarMappedGlsl,length)==0) {
            spirv=kScenePlanarMappedSpirv;spirvWords=sizeof(kScenePlanarMappedSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneGlassPlanarResolveGlsl) &&
            std::memcmp(text,kSceneGlassPlanarResolveGlsl,length)==0) {
            spirv=kSceneGlassPlanarResolveSpirv;spirvWords=sizeof(kSceneGlassPlanarResolveSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneGlassRasterGlsl) &&
            std::memcmp(text,kSceneGlassRasterGlsl,length)==0) {
            spirv=kSceneGlassRasterSpirv;spirvWords=sizeof(kSceneGlassRasterSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneGlassResolveGlsl) &&
            std::memcmp(text,kSceneGlassResolveGlsl,length)==0) {
            spirv=kSceneGlassResolveSpirv;spirvWords=sizeof(kSceneGlassResolveSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneLitPlanarGeomEmptyEqualGlsl) &&
            std::memcmp(text,kSceneLitPlanarGeomEmptyEqualGlsl,length)==0) {
            spirv=kSceneLitPlanarGeomEmptyEqualSpirv;spirvWords=sizeof(kSceneLitPlanarGeomEmptyEqualSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneLitPlanarMappedEmptyEqualGlsl) &&
            std::memcmp(text,kSceneLitPlanarMappedEmptyEqualGlsl,length)==0) {
            spirv=kSceneLitPlanarMappedEmptyEqualSpirv;spirvWords=sizeof(kSceneLitPlanarMappedEmptyEqualSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneLitPlanarGeomWorkloadGlsl) &&
            std::memcmp(text,kSceneLitPlanarGeomWorkloadGlsl,length)==0) {
            spirv=kSceneLitPlanarGeomWorkloadSpirv;spirvWords=sizeof(kSceneLitPlanarGeomWorkloadSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneLitPlanarMappedWorkloadGlsl) &&
            std::memcmp(text,kSceneLitPlanarMappedWorkloadGlsl,length)==0) {
            spirv=kSceneLitPlanarMappedWorkloadSpirv;spirvWords=sizeof(kSceneLitPlanarMappedWorkloadSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneLitPlanarGeomZeroEqualGlsl) &&
            std::memcmp(text,kSceneLitPlanarGeomZeroEqualGlsl,length)==0) {
            spirv=kSceneLitPlanarGeomZeroEqualSpirv;spirvWords=sizeof(kSceneLitPlanarGeomZeroEqualSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneLitPlanarMappedZeroEqualGlsl) &&
            std::memcmp(text,kSceneLitPlanarMappedZeroEqualGlsl,length)==0) {
            spirv=kSceneLitPlanarMappedZeroEqualSpirv;spirvWords=sizeof(kSceneLitPlanarMappedZeroEqualSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneLitPlanarGeomVectorEqualGlsl) &&
            std::memcmp(text,kSceneLitPlanarGeomVectorEqualGlsl,length)==0) {
            spirv=kSceneLitPlanarGeomVectorEqualSpirv;spirvWords=sizeof(kSceneLitPlanarGeomVectorEqualSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneLitPlanarMappedVectorEqualGlsl) &&
            std::memcmp(text,kSceneLitPlanarMappedVectorEqualGlsl,length)==0) {
            spirv=kSceneLitPlanarMappedVectorEqualSpirv;spirvWords=sizeof(kSceneLitPlanarMappedVectorEqualSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneLitPlanarGeomDepthGlsl) &&
            std::memcmp(text,kSceneLitPlanarGeomDepthGlsl,length)==0) {
            spirv=kSceneLitPlanarGeomDepthSpirv;spirvWords=sizeof(kSceneLitPlanarGeomDepthSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneLitPlanarGeomEqualGlsl) &&
            std::memcmp(text,kSceneLitPlanarGeomEqualGlsl,length)==0) {
            spirv=kSceneLitPlanarGeomEqualSpirv;spirvWords=sizeof(kSceneLitPlanarGeomEqualSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneLitPlanarMappedDepthGlsl) &&
            std::memcmp(text,kSceneLitPlanarMappedDepthGlsl,length)==0) {
            spirv=kSceneLitPlanarMappedDepthSpirv;spirvWords=sizeof(kSceneLitPlanarMappedDepthSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneLitPlanarMappedEqualGlsl) &&
            std::memcmp(text,kSceneLitPlanarMappedEqualGlsl,length)==0) {
            spirv=kSceneLitPlanarMappedEqualSpirv;spirvWords=sizeof(kSceneLitPlanarMappedEqualSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneLitPlanarGeomGlsl) &&
            std::memcmp(text,kSceneLitPlanarGeomGlsl,length)==0) {
            spirv=kSceneLitPlanarGeomSpirv;spirvWords=sizeof(kSceneLitPlanarGeomSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneLitPlanarMappedGlsl) &&
            std::memcmp(text,kSceneLitPlanarMappedGlsl,length)==0) {
            spirv=kSceneLitPlanarMappedSpirv;spirvWords=sizeof(kSceneLitPlanarMappedSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kScenePbrGiSentinelCacheGlsl) &&
            std::memcmp(text,kScenePbrGiSentinelCacheGlsl,length)==0) {
            spirv=kScenePbrGiSentinelCacheSpirv;spirvWords=sizeof(kScenePbrGiSentinelCacheSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kScenePbrGiTraversalTelemetryGlsl) &&
            std::memcmp(text,kScenePbrGiTraversalTelemetryGlsl,length)==0) {
            spirv=kScenePbrGiTraversalTelemetrySpirv;spirvWords=sizeof(kScenePbrGiTraversalTelemetrySpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kBvgLiveReceiverGlsl) && std::memcmp(text,kBvgLiveReceiverGlsl,length)==0) {
            spirv=kBvgLiveReceiverSpirv;spirvWords=sizeof(kBvgLiveReceiverSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kArea16QueueGlsl) && std::memcmp(text,kArea16QueueGlsl,length)==0) {
            spirv=kArea16QueueSpirv;spirvWords=sizeof(kArea16QueueSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kArea16ZeroGlsl) && std::memcmp(text,kArea16ZeroGlsl,length)==0) {
            spirv=kArea16ZeroSpirv;spirvWords=sizeof(kArea16ZeroSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kArea16GeomGlsl) && std::memcmp(text,kArea16GeomGlsl,length)==0) {
            spirv=kArea16GeomSpirv;spirvWords=sizeof(kArea16GeomSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kArea16MappedGlsl) && std::memcmp(text,kArea16MappedGlsl,length)==0) {
            spirv=kArea16MappedSpirv;spirvWords=sizeof(kArea16MappedSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kBvgLiveResolveGlsl) && std::memcmp(text,kBvgLiveResolveGlsl,length)==0) {
            spirv=kBvgLiveResolveSpirv;spirvWords=sizeof(kBvgLiveResolveSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute && length == std::strlen(kBvgLiveResetGlsl) && std::memcmp(text,kBvgLiveResetGlsl,length)==0) {
            spirv=kBvgLiveResetSpirv;spirvWords=sizeof(kBvgLiveResetSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute && length == std::strlen(kBvgLiveParallelPrefixGlsl) && std::memcmp(text,kBvgLiveParallelPrefixGlsl,length)==0) {
            spirv=kBvgLiveParallelPrefixSpirv;spirvWords=sizeof(kBvgLiveParallelPrefixSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute && length == std::strlen(kBvgLiveVectorTraceGlsl) && std::memcmp(text,kBvgLiveVectorTraceGlsl,length)==0) {
            spirv=kBvgLiveVectorTraceSpirv;spirvWords=sizeof(kBvgLiveVectorTraceSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute && length == std::strlen(kBvgLiveWeightedClassifyGlsl) && std::memcmp(text,kBvgLiveWeightedClassifyGlsl,length)==0) {
            spirv=kBvgLiveWeightedClassifySpirv;spirvWords=sizeof(kBvgLiveWeightedClassifySpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute && length == std::strlen(kBvgLiveCompactClassifyGlsl) && std::memcmp(text,kBvgLiveCompactClassifyGlsl,length)==0) {
            spirv=kBvgLiveCompactClassifySpirv;spirvWords=sizeof(kBvgLiveCompactClassifySpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute && length == std::strlen(kBvgLiveCompactScatterGlsl) && std::memcmp(text,kBvgLiveCompactScatterGlsl,length)==0) {
            spirv=kBvgLiveCompactScatterSpirv;spirvWords=sizeof(kBvgLiveCompactScatterSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute && length == std::strlen(kBvgLiveFusedClassifyGlsl) && std::memcmp(text,kBvgLiveFusedClassifyGlsl,length)==0) {
            spirv=kBvgLiveFusedClassifySpirv;spirvWords=sizeof(kBvgLiveFusedClassifySpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute && length == std::strlen(kBvgLiveFusedTraceGlsl) && std::memcmp(text,kBvgLiveFusedTraceGlsl,length)==0) {
            spirv=kBvgLiveFusedTraceSpirv;spirvWords=sizeof(kBvgLiveFusedTraceSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute && length == std::strlen(kBvgLiveDirectClassifyGlsl) && std::memcmp(text,kBvgLiveDirectClassifyGlsl,length)==0) {
            spirv=kBvgLiveDirectClassifySpirv;spirvWords=sizeof(kBvgLiveDirectClassifySpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute && length == std::strlen(kBvgLiveDirectTraceGlsl) && std::memcmp(text,kBvgLiveDirectTraceGlsl,length)==0) {
            spirv=kBvgLiveDirectTraceSpirv;spirvWords=sizeof(kBvgLiveDirectTraceSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kBvgBiasCapGlsl) && std::memcmp(text,kBvgBiasCapGlsl,length)==0) {
            spirv=kBvgBiasCapSpirv;spirvWords=sizeof(kBvgBiasCapSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute && length == std::strlen(kBvgLiveClassifyGlsl) && std::memcmp(text,kBvgLiveClassifyGlsl,length)==0) {
            spirv=kBvgLiveClassifySpirv;spirvWords=sizeof(kBvgLiveClassifySpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute && length == std::strlen(kBvgLivePrefixGlsl) && std::memcmp(text,kBvgLivePrefixGlsl,length)==0) {
            spirv=kBvgLivePrefixSpirv;spirvWords=sizeof(kBvgLivePrefixSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute && length == std::strlen(kBvgLiveScatterGlsl) && std::memcmp(text,kBvgLiveScatterGlsl,length)==0) {
            spirv=kBvgLiveScatterSpirv;spirvWords=sizeof(kBvgLiveScatterSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute && length == std::strlen(kBvgLiveTraceGlsl) && std::memcmp(text,kBvgLiveTraceGlsl,length)==0) {
            spirv=kBvgLiveTraceSpirv;spirvWords=sizeof(kBvgLiveTraceSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kScenePbrGiFallbackFineGlsl) &&
            std::memcmp(text,kScenePbrGiFallbackFineGlsl,length)==0) {
            spirv=kScenePbrGiFallbackFineSpirv;spirvWords=sizeof(kScenePbrGiFallbackFineSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kScenePbrGiFallbackShellGlsl) &&
            std::memcmp(text,kScenePbrGiFallbackShellGlsl,length)==0) {
            spirv=kScenePbrGiFallbackShellSpirv;spirvWords=sizeof(kScenePbrGiFallbackShellSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kScenePbrGiProfileToggleGlsl) &&
            std::memcmp(text,kScenePbrGiProfileToggleGlsl,length)==0) {
            spirv=kScenePbrGiProfileToggleSpirv;spirvWords=sizeof(kScenePbrGiProfileToggleSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kScenePbrGiProfileNoFallbackGlsl) &&
            std::memcmp(text,kScenePbrGiProfileNoFallbackGlsl,length)==0) {
            spirv=kScenePbrGiProfileNoFallbackSpirv;spirvWords=sizeof(kScenePbrGiProfileNoFallbackSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kScenePbrGiWarpedTriangleGlsl) &&
            std::memcmp(text,kScenePbrGiWarpedTriangleGlsl,length)==0) {
            spirv=kScenePbrGiWarpedTriangleSpirv;spirvWords=sizeof(kScenePbrGiWarpedTriangleSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kScenePbrGiTriangleGlsl) &&
            std::memcmp(text,kScenePbrGiTriangleGlsl,length)==0) {
            spirv=kScenePbrGiTriangleSpirv;spirvWords=sizeof(kScenePbrGiTriangleSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kScenePbrGiOrientedGridEarlyGlsl) &&
            std::memcmp(text,kScenePbrGiOrientedGridEarlyGlsl,length)==0) {
            spirv=kScenePbrGiOrientedGridEarlySpirv;spirvWords=sizeof(kScenePbrGiOrientedGridEarlySpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kScenePbrGiOrientedGridGlsl) &&
            std::memcmp(text,kScenePbrGiOrientedGridGlsl,length)==0) {
            spirv=kScenePbrGiOrientedGridSpirv;spirvWords=sizeof(kScenePbrGiOrientedGridSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kScenePbrGiOrientedGlsl) &&
            std::memcmp(text,kScenePbrGiOrientedGlsl,length)==0) {
            spirv=kScenePbrGiOrientedSpirv;spirvWords=sizeof(kScenePbrGiOrientedSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kScenePbrGiLocalMetricGlsl) &&
            std::memcmp(text,kScenePbrGiLocalMetricGlsl,length)==0) {
            spirv=kScenePbrGiLocalMetricSpirv;spirvWords=sizeof(kScenePbrGiLocalMetricSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kScenePbrGiResolveGlsl) &&
            std::memcmp(text,kScenePbrGiResolveGlsl,length)==0) {
            spirv=kScenePbrGiResolveSpirv;spirvWords=sizeof(kScenePbrGiResolveSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kSceneEmissiveRasterGlsl) &&
            std::memcmp(text,kSceneEmissiveRasterGlsl,length)==0) {
            spirv=kSceneEmissiveRasterSpirv;spirvWords=sizeof(kSceneEmissiveRasterSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kScenePbrEmissiveResolveGlsl) &&
            std::memcmp(text,kScenePbrEmissiveResolveGlsl,length)==0) {
            spirv=kScenePbrEmissiveResolveSpirv;spirvWords=sizeof(kScenePbrEmissiveResolveSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kScenePbrLocalShadowResolveGlsl) &&
            std::memcmp(text,kScenePbrLocalShadowResolveGlsl,length)==0) {
            spirv=kScenePbrLocalShadowResolveSpirv;spirvWords=sizeof(kScenePbrLocalShadowResolveSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kScenePbrShadowResolveGlsl) &&
            std::memcmp(text,kScenePbrShadowResolveGlsl,length)==0) {
            spirv=kScenePbrShadowResolveSpirv;spirvWords=sizeof(kScenePbrShadowResolveSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kScenePbrAxisResolveGlsl) &&
            std::memcmp(text,kScenePbrAxisResolveGlsl,length)==0) {
            spirv=kScenePbrAxisResolveSpirv;spirvWords=sizeof(kScenePbrAxisResolveSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kScenePbrClusteredResolveGlsl) &&
            std::memcmp(text,kScenePbrClusteredResolveGlsl,length)==0) {
            spirv=kScenePbrClusteredResolveSpirv;spirvWords=sizeof(kScenePbrClusteredResolveSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kScenePbrResolveGlsl) &&
            std::memcmp(text,kScenePbrResolveGlsl,length)==0) {
            spirv=kScenePbrResolveSpirv;spirvWords=sizeof(kScenePbrResolveSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kGeometryBufferGlsl) &&
            std::memcmp(text,kGeometryBufferGlsl,length)==0) {
            spirv=kGeometryBufferSpirv;
            spirvWords=sizeof(kGeometryBufferSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kTemporalResolveGlsl) &&
                   std::memcmp(text,kTemporalResolveGlsl,length)==0) {
            spirv=kTemporalResolveSpirv;
            spirvWords=sizeof(kTemporalResolveSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kHdrSceneBloomPixelGlsl) &&
                   std::memcmp(text, black::horizon::shaders::kHdrSceneBloomPixelGlsl, length) == 0) {
            spirv = kBlackHorizonHdrSceneBloomFragSpirv;
            spirvWords = sizeof(kBlackHorizonHdrSceneBloomFragSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(
                       black::horizon::shaders::kAtmosphereTransmittancePixelGlsl) &&
                   std::memcmp(
                       text,
                       black::horizon::shaders::kAtmosphereTransmittancePixelGlsl,
                       length) == 0) {
            spirv = kBlackHorizonAtmosphereTransmittanceFragSpirv;
            spirvWords =
                sizeof(kBlackHorizonAtmosphereTransmittanceFragSpirv) /
                sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(
                       black::horizon::shaders::kAtmosphereMultipleScatteringPixelGlsl) &&
                   std::memcmp(
                       text,
                       black::horizon::shaders::kAtmosphereMultipleScatteringPixelGlsl,
                       length) == 0) {
            spirv = kBlackHorizonAtmosphereMultiscatterFragSpirv;
            spirvWords =
                sizeof(kBlackHorizonAtmosphereMultiscatterFragSpirv) /
                sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(
                       black::horizon::shaders::kAtmosphereSkyViewPixelGlsl) &&
                   std::memcmp(
                       text,
                       black::horizon::shaders::kAtmosphereSkyViewPixelGlsl,
                       length) == 0) {
            spirv = kBlackHorizonAtmosphereSkyViewFragSpirv;
            spirvWords =
                sizeof(kBlackHorizonAtmosphereSkyViewFragSpirv) /
                sizeof(std::uint32_t);
        } else if(stage==ShaderStage::Pixel&&
                   length==std::strlen(black::horizon::shaders::kAtmosphereAerialBuildPixelGlsl)&&
                   std::memcmp(text,black::horizon::shaders::kAtmosphereAerialBuildPixelGlsl,length)==0){
            spirv=kBlackHorizonAtmosphereAerialBuildFragSpirv;
            spirvWords=sizeof(kBlackHorizonAtmosphereAerialBuildFragSpirv)/sizeof(std::uint32_t);
        } else if(stage==ShaderStage::Pixel&&
                   length==std::strlen(black::horizon::shaders::kAtmosphereAerialCachedPixelGlsl)&&
                   std::memcmp(text,black::horizon::shaders::kAtmosphereAerialCachedPixelGlsl,length)==0){
            spirv=kBlackHorizonAtmosphereAerialCachedFragSpirv;
            spirvWords=sizeof(kBlackHorizonAtmosphereAerialCachedFragSpirv)/sizeof(std::uint32_t);
        } else if(stage==ShaderStage::Pixel&&
                   length==std::strlen(black::horizon::shaders::kAtmosphereAerialPlanetarySolarEmptyPixelGlsl)&&
                   std::memcmp(text,black::horizon::shaders::kAtmosphereAerialPlanetarySolarEmptyPixelGlsl,length)==0){
            spirv=kBlackHorizonAtmosphereAerialPlanetaryEmptySolarFragSpirv;
            spirvWords=sizeof(kBlackHorizonAtmosphereAerialPlanetaryEmptySolarFragSpirv)/sizeof(std::uint32_t);
        } else if(stage==ShaderStage::Pixel&&
                   length==std::strlen(black::horizon::shaders::kAtmosphereAerialPlanetarySolarGradientPixelGlsl)&&
                   std::memcmp(text,black::horizon::shaders::kAtmosphereAerialPlanetarySolarGradientPixelGlsl,length)==0){
            spirv=kBlackHorizonAtmosphereAerialPlanetaryGradientSolarFragSpirv;
            spirvWords=sizeof(kBlackHorizonAtmosphereAerialPlanetaryGradientSolarFragSpirv)/sizeof(std::uint32_t);
        } else if(stage==ShaderStage::Pixel&&
                   length==std::strlen(black::horizon::shaders::kAtmosphereAerialPlanetarySolarCoherentPixelGlsl)&&
                   std::memcmp(text,black::horizon::shaders::kAtmosphereAerialPlanetarySolarCoherentPixelGlsl,length)==0){
            spirv=kBlackHorizonAtmosphereAerialPlanetaryCoherentSolarFragSpirv;
            spirvWords=sizeof(kBlackHorizonAtmosphereAerialPlanetaryCoherentSolarFragSpirv)/sizeof(std::uint32_t);
        } else if(stage==ShaderStage::Pixel&&
                   length==std::strlen(black::horizon::shaders::kAtmosphereAerialPlanetarySolarSparsePixelGlsl)&&
                   std::memcmp(text,black::horizon::shaders::kAtmosphereAerialPlanetarySolarSparsePixelGlsl,length)==0){
            spirv=kBlackHorizonAtmosphereAerialPlanetarySparseSolarFragSpirv;
            spirvWords=sizeof(kBlackHorizonAtmosphereAerialPlanetarySparseSolarFragSpirv)/sizeof(std::uint32_t);
        } else if(stage==ShaderStage::Pixel&&
                   length==std::strlen(black::horizon::shaders::kAtmosphereAerialPlanetarySolarOpaquePixelGlsl)&&
                   std::memcmp(text,black::horizon::shaders::kAtmosphereAerialPlanetarySolarOpaquePixelGlsl,length)==0){
            spirv=kBlackHorizonAtmosphereAerialPlanetaryOpaqueSolarFragSpirv;
            spirvWords=sizeof(kBlackHorizonAtmosphereAerialPlanetaryOpaqueSolarFragSpirv)/sizeof(std::uint32_t);
        } else if(stage==ShaderStage::Pixel&&
                   length==std::strlen(black::horizon::shaders::kAtmosphereAerialPlanetarySolarReplayProbePixelGlsl)&&
                   std::memcmp(text,black::horizon::shaders::kAtmosphereAerialPlanetarySolarReplayProbePixelGlsl,length)==0){
            spirv=kBlackHorizonAtmosphereAerialPlanetaryReplayProbeSolarFragSpirv;
            spirvWords=sizeof(kBlackHorizonAtmosphereAerialPlanetaryReplayProbeSolarFragSpirv)/sizeof(std::uint32_t);
        } else if(stage==ShaderStage::Pixel&&
                   length==std::strlen(black::horizon::shaders::kAtmosphereAerialPlanetarySolarPixelGlsl)&&
                   std::memcmp(text,black::horizon::shaders::kAtmosphereAerialPlanetarySolarPixelGlsl,length)==0){
            spirv=kBlackHorizonAtmosphereAerialPlanetarySolarFragSpirv;
            spirvWords=sizeof(kBlackHorizonAtmosphereAerialPlanetarySolarFragSpirv)/sizeof(std::uint32_t);
        } else if(stage==ShaderStage::Pixel&&
                   length==std::strlen(black::horizon::shaders::kAtmosphereAerialPlanetaryPixelGlsl)&&
                   std::memcmp(text,black::horizon::shaders::kAtmosphereAerialPlanetaryPixelGlsl,length)==0){
            spirv=kBlackHorizonAtmosphereAerialPlanetaryFragSpirv;
            spirvWords=sizeof(kBlackHorizonAtmosphereAerialPlanetaryFragSpirv)/sizeof(std::uint32_t);
        } else if(stage==ShaderStage::Pixel&&
                   length==std::strlen(black::horizon::shaders::kAtmosphereAerialFogPixelGlsl)&&
                   std::memcmp(text,black::horizon::shaders::kAtmosphereAerialFogPixelGlsl,length)==0){
            spirv=kBlackHorizonAtmosphereAerialFogFragSpirv;
            spirvWords=sizeof(kBlackHorizonAtmosphereAerialFogFragSpirv)/sizeof(std::uint32_t);
        } else if(stage==ShaderStage::Pixel&&
                   length==std::strlen(black::horizon::shaders::kAtmosphereAerialPixelGlsl)&&
                   std::memcmp(text,black::horizon::shaders::kAtmosphereAerialPixelGlsl,length)==0){
            spirv=kBlackHorizonAtmosphereAerialFragSpirv;
            spirvWords=sizeof(kBlackHorizonAtmosphereAerialFragSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(
                       black::horizon::shaders::kAtmosphereBackgroundPixelGlsl) &&
                   std::memcmp(
                       text,
                       black::horizon::shaders::kAtmosphereBackgroundPixelGlsl,
                       length) == 0) {
            spirv = kBlackHorizonAtmosphereBackgroundFragSpirv;
            spirvWords =
                sizeof(kBlackHorizonAtmosphereBackgroundFragSpirv) /
                sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kHdrRadiancePixelGlsl) &&
                   std::memcmp(text, black::horizon::shaders::kHdrRadiancePixelGlsl, length) == 0) {
            spirv = kBlackHorizonHdrRadianceFragSpirv;
            spirvWords = sizeof(kBlackHorizonHdrRadianceFragSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kHdrTonePixelGlsl) &&
                   std::memcmp(text, black::horizon::shaders::kHdrTonePixelGlsl, length) == 0) {
            spirv = kBlackHorizonHdrToneFragSpirv;
            spirvWords = sizeof(kBlackHorizonHdrToneFragSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Vertex &&
                   length == std::strlen(black::horizon::shaders::kUvNormalVertexGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kUvNormalVertexGlsl,length)==0) {
            spirv=kBlackHorizonUvNormalVertSpirv;
            spirvWords=sizeof(kBlackHorizonUvNormalVertSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kUvTexturedPbrPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kUvTexturedPbrPixelGlsl,length)==0) {
            spirv=kBlackHorizonUvTexturedPbrFragSpirv;
            spirvWords=sizeof(kBlackHorizonUvTexturedPbrFragSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Vertex &&
                   length == std::strlen(black::horizon::shaders::kNormalMappedPbrVertexGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kNormalMappedPbrVertexGlsl,length)==0) {
            spirv=kBlackHorizonNormalMappedPbrVertSpirv;
            spirvWords=sizeof(kBlackHorizonNormalMappedPbrVertSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kNormalMappedPbrPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kNormalMappedPbrPixelGlsl,length)==0) {
            spirv=kBlackHorizonNormalMappedPbrFragSpirv;
            spirvWords=sizeof(kBlackHorizonNormalMappedPbrFragSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kUvEmissivePbrPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kUvEmissivePbrPixelGlsl,length)==0) {
            spirv=kBlackHorizonUvEmissivePbrFragSpirv;
            spirvWords=sizeof(kBlackHorizonUvEmissivePbrFragSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kLocalLightTexturedPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kLocalLightTexturedPixelGlsl,length)==0) {
            spirv=kLocalLightTexturedPixelSpirv;
            spirvWords=sizeof(kLocalLightTexturedPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kLocalLightNormalPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kLocalLightNormalPixelGlsl,length)==0) {
            spirv=kLocalLightNormalPixelSpirv;
            spirvWords=sizeof(kLocalLightNormalPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kLocalLightEmissivePixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kLocalLightEmissivePixelGlsl,length)==0) {
            spirv=kLocalLightEmissivePixelSpirv;
            spirvWords=sizeof(kLocalLightEmissivePixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kLocalLightPbrPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kLocalLightPbrPixelGlsl,length)==0) {
            spirv=kLocalLightPbrPixelSpirv;
            spirvWords=sizeof(kLocalLightPbrPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kLocalShadowTexturedPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kLocalShadowTexturedPixelGlsl,length)==0) {
            spirv=kLocalShadowTexturedPixelSpirv;
            spirvWords=sizeof(kLocalShadowTexturedPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kSunClipmapTexturedPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kSunClipmapTexturedPixelGlsl,length)==0) {
            spirv=kSunClipmapTexturedPixelSpirv;
            spirvWords=sizeof(kSunClipmapTexturedPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kLocalShadowNormalPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kLocalShadowNormalPixelGlsl,length)==0) {
            spirv=kLocalShadowNormalPixelSpirv;
            spirvWords=sizeof(kLocalShadowNormalPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kSunClipmapNormalPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kSunClipmapNormalPixelGlsl,length)==0) {
            spirv=kSunClipmapNormalPixelSpirv;
            spirvWords=sizeof(kSunClipmapNormalPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kLocalShadowEmissivePixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kLocalShadowEmissivePixelGlsl,length)==0) {
            spirv=kLocalShadowEmissivePixelSpirv;
            spirvWords=sizeof(kLocalShadowEmissivePixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kSunClipmapEmissivePixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kSunClipmapEmissivePixelGlsl,length)==0) {
            spirv=kSunClipmapEmissivePixelSpirv;
            spirvWords=sizeof(kSunClipmapEmissivePixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kLocalShadowPbrPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kLocalShadowPbrPixelGlsl,length)==0) {
            spirv=kLocalShadowPbrPixelSpirv;
            spirvWords=sizeof(kLocalShadowPbrPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kSunClipmapPbrPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kSunClipmapPbrPixelGlsl,length)==0) {
            spirv=kSunClipmapPbrPixelSpirv;
            spirvWords=sizeof(kSunClipmapPbrPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kSunShadowTexturedPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kSunShadowTexturedPixelGlsl,length)==0) {
            spirv=kSunShadowTexturedPixelSpirv;
            spirvWords=sizeof(kSunShadowTexturedPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kSunShadowNormalPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kSunShadowNormalPixelGlsl,length)==0) {
            spirv=kSunShadowNormalPixelSpirv;
            spirvWords=sizeof(kSunShadowNormalPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kSunShadowEmissivePixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kSunShadowEmissivePixelGlsl,length)==0) {
            spirv=kSunShadowEmissivePixelSpirv;
            spirvWords=sizeof(kSunShadowEmissivePixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kSunShadowPbrPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kSunShadowPbrPixelGlsl,length)==0) {
            spirv=kSunShadowPbrPixelSpirv;
            spirvWords=sizeof(kSunShadowPbrPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kShadowClipmapPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kShadowClipmapPixelGlsl,length)==0) {
            spirv=kShadowClipmapPixelSpirv;
            spirvWords=sizeof(kShadowClipmapPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiWorldTexturedPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiWorldTexturedPixelGlsl,length)==0) {
            spirv=kGiWorldTexturedPixelSpirv;
            spirvWords=sizeof(kGiWorldTexturedPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiWorldTexturedNoReflectionPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiWorldTexturedNoReflectionPixelGlsl,length)==0) {
            spirv=kGiWorldTexturedNoReflectionPixelSpirv;
            spirvWords=sizeof(kGiWorldTexturedNoReflectionPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiWorldTexturedCandidatesPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiWorldTexturedCandidatesPixelGlsl,length)==0) {
            spirv=kGiWorldTexturedCandidatesPixelSpirv;
            spirvWords=sizeof(kGiWorldTexturedCandidatesPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiWorldTexturedCandidatesReflectionPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiWorldTexturedCandidatesReflectionPixelGlsl,length)==0) {
            spirv=kGiWorldTexturedCandidatesReflectionPixelSpirv;
            spirvWords=sizeof(kGiWorldTexturedCandidatesReflectionPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiWorldTexturedPenumbraPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiWorldTexturedPenumbraPixelGlsl,length)==0) {
            spirv=kGiWorldTexturedPenumbraPixelSpirv;
            spirvWords=sizeof(kGiWorldTexturedPenumbraPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiWorldTexturedPenumbraNoReflectionPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiWorldTexturedPenumbraNoReflectionPixelGlsl,length)==0) {
            spirv=kGiWorldTexturedPenumbraNoReflectionPixelSpirv;
            spirvWords=sizeof(kGiWorldTexturedPenumbraNoReflectionPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiRoomTexturedPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiRoomTexturedPixelGlsl,length)==0) {
            spirv=kGiRoomTexturedPixelSpirv;
            spirvWords=sizeof(kGiRoomTexturedPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiWorldNormalPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiWorldNormalPixelGlsl,length)==0) {
            spirv=kGiWorldNormalPixelSpirv;
            spirvWords=sizeof(kGiWorldNormalPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiWorldNormalNoReflectionPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiWorldNormalNoReflectionPixelGlsl,length)==0) {
            spirv=kGiWorldNormalNoReflectionPixelSpirv;
            spirvWords=sizeof(kGiWorldNormalNoReflectionPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiWorldNormalCandidatesPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiWorldNormalCandidatesPixelGlsl,length)==0) {
            spirv=kGiWorldNormalCandidatesPixelSpirv;
            spirvWords=sizeof(kGiWorldNormalCandidatesPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiWorldNormalCandidatesReflectionPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiWorldNormalCandidatesReflectionPixelGlsl,length)==0) {
            spirv=kGiWorldNormalCandidatesReflectionPixelSpirv;
            spirvWords=sizeof(kGiWorldNormalCandidatesReflectionPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiWorldNormalPenumbraPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiWorldNormalPenumbraPixelGlsl,length)==0) {
            spirv=kGiWorldNormalPenumbraPixelSpirv;
            spirvWords=sizeof(kGiWorldNormalPenumbraPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiWorldNormalPenumbraNoReflectionPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiWorldNormalPenumbraNoReflectionPixelGlsl,length)==0) {
            spirv=kGiWorldNormalPenumbraNoReflectionPixelSpirv;
            spirvWords=sizeof(kGiWorldNormalPenumbraNoReflectionPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiRoomNormalPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiRoomNormalPixelGlsl,length)==0) {
            spirv=kGiRoomNormalPixelSpirv;
            spirvWords=sizeof(kGiRoomNormalPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiWorldEmissivePixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiWorldEmissivePixelGlsl,length)==0) {
            spirv=kGiWorldEmissivePixelSpirv;
            spirvWords=sizeof(kGiWorldEmissivePixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiWorldEmissiveNoReflectionPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiWorldEmissiveNoReflectionPixelGlsl,length)==0) {
            spirv=kGiWorldEmissiveNoReflectionPixelSpirv;
            spirvWords=sizeof(kGiWorldEmissiveNoReflectionPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiWorldEmissiveCandidatesPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiWorldEmissiveCandidatesPixelGlsl,length)==0) {
            spirv=kGiWorldEmissiveCandidatesPixelSpirv;
            spirvWords=sizeof(kGiWorldEmissiveCandidatesPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiWorldEmissiveCandidatesReflectionPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiWorldEmissiveCandidatesReflectionPixelGlsl,length)==0) {
            spirv=kGiWorldEmissiveCandidatesReflectionPixelSpirv;
            spirvWords=sizeof(kGiWorldEmissiveCandidatesReflectionPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiWorldEmissivePenumbraPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiWorldEmissivePenumbraPixelGlsl,length)==0) {
            spirv=kGiWorldEmissivePenumbraPixelSpirv;
            spirvWords=sizeof(kGiWorldEmissivePenumbraPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiWorldEmissivePenumbraNoReflectionPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiWorldEmissivePenumbraNoReflectionPixelGlsl,length)==0) {
            spirv=kGiWorldEmissivePenumbraNoReflectionPixelSpirv;
            spirvWords=sizeof(kGiWorldEmissivePenumbraNoReflectionPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiRoomEmissivePixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiRoomEmissivePixelGlsl,length)==0) {
            spirv=kGiRoomEmissivePixelSpirv;
            spirvWords=sizeof(kGiRoomEmissivePixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiWorldPbrPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiWorldPbrPixelGlsl,length)==0) {
            spirv=kGiWorldPbrPixelSpirv;
            spirvWords=sizeof(kGiWorldPbrPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiWorldPbrNoReflectionPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiWorldPbrNoReflectionPixelGlsl,length)==0) {
            spirv=kGiWorldPbrNoReflectionPixelSpirv;
            spirvWords=sizeof(kGiWorldPbrNoReflectionPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiWorldPbrCandidatesPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiWorldPbrCandidatesPixelGlsl,length)==0) {
            spirv=kGiWorldPbrCandidatesPixelSpirv;
            spirvWords=sizeof(kGiWorldPbrCandidatesPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiWorldPbrCandidatesReflectionPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiWorldPbrCandidatesReflectionPixelGlsl,length)==0) {
            spirv=kGiWorldPbrCandidatesReflectionPixelSpirv;
            spirvWords=sizeof(kGiWorldPbrCandidatesReflectionPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiWorldPbrPenumbraPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiWorldPbrPenumbraPixelGlsl,length)==0) {
            spirv=kGiWorldPbrPenumbraPixelSpirv;
            spirvWords=sizeof(kGiWorldPbrPenumbraPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiWorldPbrPenumbraNoReflectionPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiWorldPbrPenumbraNoReflectionPixelGlsl,length)==0) {
            spirv=kGiWorldPbrPenumbraNoReflectionPixelSpirv;
            spirvWords=sizeof(kGiWorldPbrPenumbraNoReflectionPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiRoomPbrPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiRoomPbrPixelGlsl,length)==0) {
            spirv=kGiRoomPbrPixelSpirv;
            spirvWords=sizeof(kGiRoomPbrPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiFloorNormalPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiFloorNormalPixelGlsl,length)==0) {
            spirv=kGiFloorNormalPixelSpirv;
            spirvWords=sizeof(kGiFloorNormalPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiFloorPbrPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiFloorPbrPixelGlsl,length)==0) {
            spirv=kGiFloorPbrPixelSpirv;
            spirvWords=sizeof(kGiFloorPbrPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiAdaptiveSurfacePixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiAdaptiveSurfacePixelGlsl,length)==0) {
            spirv=kGiAdaptiveSurfacePixelSpirv;
            spirvWords=sizeof(kGiAdaptiveSurfacePixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiPublicationPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiPublicationPixelGlsl,length)==0) {
            spirv=kGiPublicationPixelSpirv;
            spirvWords=sizeof(kGiPublicationPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kGiSurfacePixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiSurfacePixelGlsl,length)==0) {
            spirv=kGiSurfacePixelSpirv;
            spirvWords=sizeof(kGiSurfacePixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kPointShadowReceiverPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kPointShadowReceiverPixelGlsl,length)==0) {
            spirv=kPointShadowReceiverPixelSpirv;
            spirvWords=sizeof(kPointShadowReceiverPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kShadowAtlasReceiverPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kShadowAtlasReceiverPixelGlsl,length)==0) {
            spirv=kShadowAtlasReceiverPixelSpirv;
            spirvWords=sizeof(kShadowAtlasReceiverPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kShadowReceiverPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kShadowReceiverPixelGlsl,length)==0) {
            spirv=kShadowReceiverPixelSpirv;
            spirvWords=sizeof(kShadowReceiverPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kShadowPagePixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kShadowPagePixelGlsl,length)==0) {
            spirv=kShadowPagePixelSpirv;
            spirvWords=sizeof(kShadowPagePixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kClusterAxisRasterPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kClusterAxisRasterPixelGlsl,length)==0) {
            spirv=kClusterAxisRasterPixelSpirv;
            spirvWords=sizeof(kClusterAxisRasterPixelSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kPbrWorkSkipPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kPbrWorkSkipPixelGlsl,length)==0) {
            spirv=kBlackHorizonPbrWorkSkipFragSpirv;
            spirvWords=sizeof(kBlackHorizonPbrWorkSkipFragSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kNormalEmissivePbrPixelGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kNormalEmissivePbrPixelGlsl,length)==0) {
            spirv=kBlackHorizonNormalEmissivePbrFragSpirv;
            spirvWords=sizeof(kBlackHorizonNormalEmissivePbrFragSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kTexturedPbrPixelGlsl) &&
                   std::memcmp(text, black::horizon::shaders::kTexturedPbrPixelGlsl, length) == 0) {
            spirv = kBlackHorizonTexturedPbrFragSpirv;
            spirvWords = sizeof(kBlackHorizonTexturedPbrFragSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kEnvironmentMaterialPixelGlsl) &&
                   std::memcmp(text, black::horizon::shaders::kEnvironmentMaterialPixelGlsl, length) == 0) {
            spirv = kBlackHorizonEnvironmentMaterialFragSpirv;
            spirvWords = sizeof(kBlackHorizonEnvironmentMaterialFragSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kTextureLightPixelGlsl) &&
                   std::memcmp(text, black::horizon::shaders::kTextureLightPixelGlsl, length) == 0) {
            spirv = kBlackHorizonTextureLightFragSpirv;
            spirvWords = sizeof(kBlackHorizonTextureLightFragSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kWeatherDualHdrDepthPixelGlsl) &&
                   std::memcmp(text, black::horizon::shaders::kWeatherDualHdrDepthPixelGlsl, length) == 0) {
            spirv = kBlackHorizonWeatherDualFragSpirv;
            spirvWords = sizeof(kBlackHorizonWeatherDualFragSpirv) / sizeof(std::uint32_t);
        } else if(stage==ShaderStage::Pixel &&
                   length==std::strlen(black::horizon::shaders::kPlanetaryEmptyGlsl)&&
                   std::memcmp(text,black::horizon::shaders::kPlanetaryEmptyGlsl,length)==0){
            spirv=kPlanetaryEmptyFragSpirv;
            spirvWords=sizeof(kPlanetaryEmptyFragSpirv)/sizeof(std::uint32_t);
        } else if(stage==ShaderStage::Pixel &&
                   length==std::strlen(black::horizon::shaders::kPlanetaryHistoryGlsl)&&
                   std::memcmp(text,black::horizon::shaders::kPlanetaryHistoryGlsl,length)==0){
            spirv=kPlanetaryHistoryFragSpirv;
            spirvWords=sizeof(kPlanetaryHistoryFragSpirv)/sizeof(std::uint32_t);
        } else if(stage==ShaderStage::Pixel &&
                   length==std::strlen(black::horizon::shaders::kPlanetaryBatchedGlsl)&&
                   std::memcmp(text,black::horizon::shaders::kPlanetaryBatchedGlsl,length)==0){
            spirv=kPlanetaryBatchedFragSpirv;
            spirvWords=sizeof(kPlanetaryBatchedFragSpirv)/sizeof(std::uint32_t);
        } else if(stage==ShaderStage::Pixel &&
                   length==std::strlen(black::horizon::shaders::kPlanetaryTerminateGlsl)&&
                   std::memcmp(text,black::horizon::shaders::kPlanetaryTerminateGlsl,length)==0){
            spirv=kPlanetaryTerminateFragSpirv;
            spirvWords=sizeof(kPlanetaryTerminateFragSpirv)/sizeof(std::uint32_t);
        } else if(stage==ShaderStage::Pixel &&
                   length==std::strlen(black::horizon::shaders::kPlanetarySharedGlsl)&&
                   std::memcmp(text,black::horizon::shaders::kPlanetarySharedGlsl,length)==0){
            spirv=kPlanetarySharedFragSpirv;
            spirvWords=sizeof(kPlanetarySharedFragSpirv)/sizeof(std::uint32_t);
        } else if(stage==ShaderStage::Pixel &&
                   length==std::strlen(black::horizon::shaders::kPlanetaryCoherentGlsl)&&
                   std::memcmp(text,black::horizon::shaders::kPlanetaryCoherentGlsl,length)==0){
            spirv=kPlanetaryCoherentFragSpirv;
            spirvWords=sizeof(kPlanetaryCoherentFragSpirv)/sizeof(std::uint32_t);
        } else if(stage==ShaderStage::Pixel &&
                   length==std::strlen(black::horizon::shaders::kPlanetaryCachedGlsl)&&
                   std::memcmp(text,black::horizon::shaders::kPlanetaryCachedGlsl,length)==0){
            spirv=kPlanetaryCachedFragSpirv;
            spirvWords=sizeof(kPlanetaryCachedFragSpirv)/sizeof(std::uint32_t);
        } else if(stage==ShaderStage::Pixel &&
                   length==std::strlen(black::horizon::shaders::kPlanetaryCleanGlsl)&&
                   std::memcmp(text,black::horizon::shaders::kPlanetaryCleanGlsl,length)==0){
            spirv=kPlanetaryCleanFragSpirv;
            spirvWords=sizeof(kPlanetaryCleanFragSpirv)/sizeof(std::uint32_t);
        } else if(stage==ShaderStage::Pixel &&
                   length==std::strlen(black::horizon::shaders::kPlanetaryReferenceGlsl)&&
                   std::memcmp(text,black::horizon::shaders::kPlanetaryReferenceGlsl,length)==0){
            spirv=kPlanetaryReferenceFragSpirv;
            spirvWords=sizeof(kPlanetaryReferenceFragSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kWeatherPerPixelGlsl) &&
                   std::memcmp(text, black::horizon::shaders::kWeatherPerPixelGlsl, length) == 0) {
            spirv = kBlackHorizonWeatherPerPixelFragSpirv;
            spirvWords = sizeof(kBlackHorizonWeatherPerPixelFragSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kSampledLayoutPixelGlsl) &&
                   std::memcmp(text, black::horizon::shaders::kSampledLayoutPixelGlsl, length) == 0) {
            spirv = kBlackHorizonSampledLayoutFragSpirv;
            spirvWords = sizeof(kBlackHorizonSampledLayoutFragSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kFp32ReplayUboGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kFp32ReplayUboGlsl,length)==0) {
            spirv=kFp32ReplayUboSpirv;
            spirvWords=sizeof(kFp32ReplayUboSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kFp32ReplayDependencyGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kFp32ReplayDependencyGlsl,length)==0) {
            spirv=kFp32ReplayDependencySpirv;
            spirvWords=sizeof(kFp32ReplayDependencySpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kFp32ReplayMultiGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kFp32ReplayMultiGlsl,length)==0) {
            spirv=kFp32ReplayMultiSpirv;
            spirvWords=sizeof(kFp32ReplayMultiSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kFp32ReplayNestedGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kFp32ReplayNestedGlsl,length)==0) {
            spirv=kFp32ReplayNestedSpirv;
            spirvWords=sizeof(kFp32ReplayNestedSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kFp32ReplayFragmentGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kFp32ReplayFragmentGlsl,length)==0) {
            spirv=kFp32ReplayFragmentSpirv;
            spirvWords=sizeof(kFp32ReplayFragmentSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kSampledPixelGlsl) &&
                   std::memcmp(text, black::horizon::shaders::kSampledPixelGlsl, length) == 0) {
            spirv = kBlackHorizonSampledFragSpirv;
            spirvWords = sizeof(kBlackHorizonSampledFragSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kAddressProbePixelGlsl) &&
                   std::memcmp(text, black::horizon::shaders::kAddressProbePixelGlsl, length) == 0) {
            spirv = kBlackHorizonAddressProbeFragSpirv;
            spirvWords = sizeof(kBlackHorizonAddressProbeFragSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kMipProbePixelGlsl) &&
                   std::memcmp(text, black::horizon::shaders::kMipProbePixelGlsl, length) == 0) {
            spirv = kBlackHorizonMipProbeFragSpirv;
            spirvWords = sizeof(kBlackHorizonMipProbeFragSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kPreviewPixelGlsl) &&
                   std::memcmp(text, black::horizon::shaders::kPreviewPixelGlsl, length) == 0) {
            spirv = kBlackHorizonPreviewFragSpirv;
            spirvWords = sizeof(kBlackHorizonPreviewFragSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kMaterialPixelGlsl) &&
                   std::memcmp(text, black::horizon::shaders::kMaterialPixelGlsl, length) == 0) {
            spirv = kBlackHorizonMaterialFragSpirv;
            spirvWords = sizeof(kBlackHorizonMaterialFragSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kNormalPixelGlsl) &&
                   std::memcmp(text, black::horizon::shaders::kNormalPixelGlsl, length) == 0) {
            spirv = kBlackHorizonNormalFragSpirv;
            spirvWords = sizeof(kBlackHorizonNormalFragSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Vertex && length == sizeof(kStayboroughSkyVertexGlsl)-1 &&
            std::memcmp(text,kStayboroughSkyVertexGlsl,length)==0) {
            spirv=kStayboroughSkyVertexSpirv;
            spirvWords=sizeof(kStayboroughSkyVertexSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
            length == sizeof(horizon::shaders::kBakedSkyGlsl)-1 &&
            std::memcmp(text,horizon::shaders::kBakedSkyGlsl,length)==0) {
            spirv=horizon::shaders::kBakedSkySpirv;
            spirvWords=sizeof(horizon::shaders::kBakedSkySpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == sizeof(kStayboroughSkyGlsl)-1 &&
            std::memcmp(text,kStayboroughSkyGlsl,length)==0) {
            spirv=kStayboroughSkySpirv;
            spirvWords=sizeof(kStayboroughSkySpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kCanonicalPixel) &&
                   std::memcmp(text, kCanonicalPixel, length) == 0) {
            spirv = kDemoFragSpirv;
            spirvWords = sizeof(kDemoFragSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Pixel &&
                   length == std::strlen(black::horizon::shaders::kLitPixelGlsl) &&
                   std::memcmp(text, black::horizon::shaders::kLitPixelGlsl, length) == 0) {
            spirv = kBlackHorizonLitFragSpirv;
            spirvWords = sizeof(kBlackHorizonLitFragSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute && length == std::strlen(kCanonicalCompute) &&
            std::memcmp(text, kCanonicalCompute, length) == 0) {
            spirv = kBlackMeshCullSpirv;
            spirvWords = sizeof(kBlackMeshCullSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::shaders::kHierarchyCullGlsl) &&
                   std::memcmp(text, black::shaders::kHierarchyCullGlsl, length) == 0) {
            spirv = kBlackMeshHierarchyCullSpirv;
            spirvWords = sizeof(kBlackMeshHierarchyCullSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::shaders::kLodSelectGlsl) &&
                   std::memcmp(text, black::shaders::kLodSelectGlsl, length) == 0) {
            spirv = kBlackMeshLodSelectSpirv;
            spirvWords = sizeof(kBlackMeshLodSelectSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::shaders::kCertifiedFrontierGlsl) &&
                   std::memcmp(text, black::shaders::kCertifiedFrontierGlsl, length) == 0) {
            spirv = kBlackMeshCertifiedFrontierSpirv;
            spirvWords = sizeof(kBlackMeshCertifiedFrontierSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::shaders::kCertifiedResidentArgsGlsl) &&
                   std::memcmp(text, black::shaders::kCertifiedResidentArgsGlsl, length) == 0) {
            spirv = kBlackMeshCertifiedResidentArgsSpirv;
            spirvWords = sizeof(kBlackMeshCertifiedResidentArgsSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::shaders::kPageRequestsGlsl) &&
                   std::memcmp(text, black::shaders::kPageRequestsGlsl, length) == 0) {
            spirv = kBlackMeshPageRequestsSpirv;
            spirvWords = sizeof(kBlackMeshPageRequestsSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::shaders::kHzbReduceGlsl) &&
                   std::memcmp(text, black::shaders::kHzbReduceGlsl, length) == 0) {
            spirv = kBlackMeshHzbReduceSpirv;
            spirvWords = sizeof(kBlackMeshHzbReduceSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kLocalLightTransformGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kLocalLightTransformGlsl,length)==0) {
            spirv=kLocalLightTransformSpirv;
            spirvWords=sizeof(kLocalLightTransformSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kClusterAxisAssignGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kClusterAxisAssignGlsl,length)==0) {
            spirv=kClusterAxisAssignSpirv;
            spirvWords=sizeof(kClusterAxisAssignSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kClusterAxisEvaluateGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kClusterAxisEvaluateGlsl,length)==0) {
            spirv=kClusterAxisEvaluateSpirv;
            spirvWords=sizeof(kClusterAxisEvaluateSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kPlanetaryHistoryBuildGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kPlanetaryHistoryBuildGlsl,length)==0) {
            spirv=kPlanetaryHistoryBuildSpirv;
            spirvWords=sizeof(kPlanetaryHistoryBuildSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kCloudHistoryBuildGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kCloudHistoryBuildGlsl,length)==0) {
            spirv=kCloudHistoryBuildSpirv;
            spirvWords=sizeof(kCloudHistoryBuildSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kCloudHistoryValidateGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kCloudHistoryValidateGlsl,length)==0) {
            spirv=kCloudHistoryValidateSpirv;
            spirvWords=sizeof(kCloudHistoryValidateSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kSolarLookupComputeGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kSolarLookupComputeGlsl,length)==0) {
            spirv=kSolarLookupComputeSpirv;
            spirvWords=sizeof(kSolarLookupComputeSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kFp32ReplayProducerGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kFp32ReplayProducerGlsl,length)==0) {
            spirv=kFp32ReplayProducerSpirv;
            spirvWords=sizeof(kFp32ReplayProducerSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::skin_scene_gpu::shaders::kSkinSceneGlsl) &&
                   std::memcmp(text,black::skin_scene_gpu::shaders::kSkinSceneGlsl,length)==0) {
            spirv=kSkinSceneSpirv;
            spirvWords=sizeof(kSkinSceneSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::mesh::shaders::kPageSkinPackGlsl) &&
                   std::memcmp(text,black::mesh::shaders::kPageSkinPackGlsl,length)==0) {
            spirv=kPageSkinPackSpirv;
            spirvWords=sizeof(kPageSkinPackSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::skin_gpu::shaders::kSkinGpuGlsl) &&
                   std::memcmp(text,black::skin_gpu::shaders::kSkinGpuGlsl,length)==0) {
            spirv=kSkinGpuSpirv;
            spirvWords=sizeof(kSkinGpuSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kFp32ReplayProbeGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kFp32ReplayProbeGlsl,length)==0) {
            spirv=kFp32ReplayProbeSpirv;
            spirvWords=sizeof(kFp32ReplayProbeSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kSolarColumnComputeGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kSolarColumnComputeGlsl,length)==0) {
            spirv=kSolarColumnComputeSpirv;
            spirvWords=sizeof(kSolarColumnComputeSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kGiHybridComputeGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiHybridComputeGlsl,length)==0) {
            spirv=kGiHybridComputeSpirv;
            spirvWords=sizeof(kGiHybridComputeSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kGiVisibilityBakeComputeGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiVisibilityBakeComputeGlsl,length)==0) {
            spirv=kGiVisibilityBakeComputeSpirv;
            spirvWords=sizeof(kGiVisibilityBakeComputeSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kGiVisibilitySampleComputeGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiVisibilitySampleComputeGlsl,length)==0) {
            spirv=kGiVisibilitySampleComputeSpirv;
            spirvWords=sizeof(kGiVisibilitySampleComputeSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kGiFastTransportComputeGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiFastTransportComputeGlsl,length)==0) {
            spirv=kGiFastTransportComputeSpirv;
            spirvWords=sizeof(kGiFastTransportComputeSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kGiVisibilityComputeGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiVisibilityComputeGlsl,length)==0) {
            spirv=kGiVisibilityComputeSpirv;
            spirvWords=sizeof(kGiVisibilityComputeSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kGiTwoBounceTransportGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiTwoBounceTransportGlsl,length)==0) {
            spirv=kGiTwoBounceTransportSpirv;
            spirvWords=sizeof(kGiTwoBounceTransportSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kGiWorldTwoBounceTransportGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiWorldTwoBounceTransportGlsl,length)==0) {
            spirv=kGiWorldTwoBounceTransportSpirv;
            spirvWords=sizeof(kGiWorldTwoBounceTransportSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kGiMovingTransportGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiMovingTransportGlsl,length)==0) {
            spirv=kGiMovingTransportSpirv;
            spirvWords=sizeof(kGiMovingTransportSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kGiVisibilitySelectiveGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiVisibilitySelectiveGlsl,length)==0) {
            spirv=kGiVisibilitySelectiveSpirv;
            spirvWords=sizeof(kGiVisibilitySelectiveSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kGiVisibilityRangeGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiVisibilityRangeGlsl,length)==0) {
            spirv=kGiVisibilityRangeSpirv;
            spirvWords=sizeof(kGiVisibilityRangeSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kGiBlendGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiBlendGlsl,length)==0) {
            spirv=kGiBlendComputeSpirv;
            spirvWords=sizeof(kGiBlendComputeSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kGiFastReceiverComputeGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiFastReceiverComputeGlsl,length)==0) {
            spirv=kGiFastReceiverComputeSpirv;
            spirvWords=sizeof(kGiFastReceiverComputeSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kGiUpdateTransportComputeGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiUpdateTransportComputeGlsl,length)==0) {
            spirv=kGiUpdateTransportComputeSpirv;
            spirvWords=sizeof(kGiUpdateTransportComputeSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kGiUpdateReceiverComputeGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiUpdateReceiverComputeGlsl,length)==0) {
            spirv=kGiUpdateReceiverComputeSpirv;
            spirvWords=sizeof(kGiUpdateReceiverComputeSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kGiUpdateStatusComputeGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiUpdateStatusComputeGlsl,length)==0) {
            spirv=kGiUpdateStatusComputeSpirv;
            spirvWords=sizeof(kGiUpdateStatusComputeSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kBvgQueueReplayGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kBvgQueueReplayGlsl,length)==0) {
            spirv=kBvgQueueReplaySpirv;
            spirvWords=sizeof(kBvgQueueReplaySpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kGiPackComputeGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiPackComputeGlsl,length)==0) {
            spirv=kGiPackComputeSpirv;
            spirvWords=sizeof(kGiPackComputeSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kGiReceiverComputeGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiReceiverComputeGlsl,length)==0) {
            spirv=kGiReceiverComputeSpirv;
            spirvWords=sizeof(kGiReceiverComputeSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kGiTransportComputeGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiTransportComputeGlsl,length)==0) {
            spirv=kGiTransportComputeSpirv;
            spirvWords=sizeof(kGiTransportComputeSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kGiTraceComputeGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiTraceComputeGlsl,length)==0) {
            spirv=kGiTraceComputeSpirv;
            spirvWords=sizeof(kGiTraceComputeSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kClusteredLightingComputeGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kClusteredLightingComputeGlsl,length)==0) {
            spirv=kClusteredLightingComputeSpirv;
            spirvWords=sizeof(kClusteredLightingComputeSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::shaders::kHzbQueryGlsl) &&
                   std::memcmp(text, black::shaders::kHzbQueryGlsl, length) == 0) {
            spirv = kBlackMeshHzbQuerySpirv;
            spirvWords = sizeof(kBlackMeshHzbQuerySpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::shaders::kHierarchyCullVulkanHlsl) &&
                   std::memcmp(text, black::shaders::kHierarchyCullVulkanHlsl, length) == 0) {
            spirv = kBlackMeshHierarchyCullVulkanHlslSpirv;
            spirvWords = sizeof(kBlackMeshHierarchyCullVulkanHlslSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::shaders::kLeafCullGlsl) &&
                   std::memcmp(text, black::shaders::kLeafCullGlsl, length) == 0) {
            spirv = kBlackMeshLeafCullSpirv;
            spirvWords = sizeof(kBlackMeshLeafCullSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::shaders::kLeafCullVulkanHlsl) &&
                   std::memcmp(text, black::shaders::kLeafCullVulkanHlsl, length) == 0) {
            spirv = kBlackMeshLeafCullVulkanHlslSpirv;
            spirvWords = sizeof(kBlackMeshLeafCullVulkanHlslSpirv) / sizeof(std::uint32_t);
        }
        if (!spirv) {
            lastError_ = "CreateShader: source/stage is not in the build-time-compiled Vulkan shader set";
            return {};
        }
        VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        info.codeSize = spirvWords * sizeof(std::uint32_t);
        info.pCode = spirv;
        VkShaderModule module = VK_NULL_HANDLE;
        if (vkCreateShaderModule_(device_, &info, nullptr, &module) != VK_SUCCESS)
            return FailHandle("vkCreateShaderModule failed");
        GpuObject object;
        object.shaderModule = module;
        const bool planetaryReplayCandidate=
            spirv==kBlackHorizonAtmosphereAerialPlanetaryFragSpirv||
            spirv==kBlackHorizonAtmosphereAerialPlanetarySolarFragSpirv||
            spirv==kBlackHorizonAtmosphereAerialPlanetaryReplayProbeSolarFragSpirv;
        const ShaderHandle handle = shaders_.Add(ShaderEntry{module, stage, planetaryReplayCandidate, static_cast<std::uint8_t>((spirv==kSceneGbufferGeometricCompactPlaneSpirv||spirv==kSceneGbufferMappedCompactPlaneSpirv||spirv==kSceneGbufferGeometricRasterPlaneSpirv||spirv==kSceneGbufferMappedRasterPlaneSpirv)?4:(spirv==kSceneGbufferGeometricFusedSpirv||spirv==kSceneGbufferMappedFusedSpirv)?3:(spirv==kGeometryBufferSpirv||spirv==kSceneGbufferGeometricSpirv||spirv==kSceneGbufferMappedSpirv||spirv==kSceneGlassRasterSpirv||spirv==kBvgLiveReceiverSpirv)?2:0),
            static_cast<std::uint8_t>(spirv==kSceneGbufferMappedCompactPlaneSpirv?8:spirv==kSceneGbufferGeometricCompactPlaneSpirv?7:spirv==kSceneGbufferMappedRasterPlaneSpirv?6:spirv==kSceneGbufferGeometricRasterPlaneSpirv?5:spirv==kSceneGbufferMappedFusedSpirv?4:spirv==kSceneGbufferGeometricFusedSpirv?3:(spirv==kSceneGbufferMappedSpirv||spirv==kSceneForwardMappedSpirv)?2:
                (spirv==kSceneGbufferGeometricSpirv||spirv==kSceneForwardGeometricSpirv||spirv==kSceneGlassRasterSpirv)?1:0),
            spirv==kSceneDeferredResolveSpirv, static_cast<std::uint8_t>(spirv==kBvgLiveReceiverSpirv?12:(spirv==kBvgLiveResolveSpirv||spirv==kArea16QueueSpirv)?13:(spirv==kScenePbrForwardGeometricSpirv||spirv==kScenePlanarGeomSpirv)?1:(spirv==kScenePbrForwardMappedSpirv||spirv==kScenePlanarMappedSpirv)?2:(spirv==kScenePbrResolveSpirv||spirv==kScenePbrTiledResolveSpirv)?3:(spirv==kScenePbrClusteredResolveSpirv||spirv==kScenePbrAxisResolveSpirv)?4:spirv==kScenePbrShadowResolveSpirv?5:spirv==kScenePbrLocalShadowResolveSpirv?6:spirv==kScenePbrEmissiveResolveSpirv?7:(spirv==kScenePbrGiLocalMetricSpirv||spirv==kScenePbrGiOrientedSpirv||spirv==kScenePbrGiOrientedGridSpirv||spirv==kScenePbrGiOrientedGridEarlySpirv||spirv==kScenePbrGiTriangleSpirv||spirv==kScenePbrGiWarpedTriangleSpirv||spirv==kArea16ZeroSpirv||spirv==kScenePbrGiProfileNoFallbackSpirv||spirv==kScenePbrGiProfileToggleSpirv||spirv==kScenePbrGiFallbackShellSpirv||spirv==kScenePbrGiFallbackFineSpirv||spirv==kBvgBiasCapSpirv||spirv==kScenePbrGiTraversalTelemetrySpirv||spirv==kScenePbrGiSentinelCacheSpirv)?11:spirv==kScenePbrGiResolveSpirv?8:(spirv==kSceneLitPlanarGeomSpirv||spirv==kSceneLitPlanarGeomDepthSpirv||spirv==kSceneLitPlanarGeomEqualSpirv||spirv==kArea16GeomSpirv||spirv==kSceneLitPlanarGeomVectorEqualSpirv||spirv==kSceneLitPlanarGeomZeroEqualSpirv||spirv==kSceneLitPlanarGeomEmptyEqualSpirv||spirv==kSceneLitPlanarGeomWorkloadSpirv)?9:(spirv==kSceneLitPlanarMappedSpirv||spirv==kSceneLitPlanarMappedDepthSpirv||spirv==kSceneLitPlanarMappedEqualSpirv||spirv==kArea16MappedSpirv||spirv==kSceneLitPlanarMappedVectorEqualSpirv||spirv==kSceneLitPlanarMappedZeroEqualSpirv||spirv==kSceneLitPlanarMappedEmptyEqualSpirv||spirv==kSceneLitPlanarMappedWorkloadSpirv)?10:0)});
        Track(std::move(object));
        return handle;
    }

    PipelineHandle CreatePipeline(const PipelineDesc& desc) override {
        if(desc.depthEqualV1&&(!desc.depthTest||desc.depthWrite||!desc.renderTargetCount))return FailHandle("CreatePipeline: depth equality requires read-only color pass");
        if (!initialized_) return FailHandle("Device not initialized");
        const ShaderEntry* vertex = shaders_.Get(desc.vertexShader);
        const ShaderEntry* pixel = shaders_.Get(desc.pixelShader);
        const bool depthOnly=desc.renderTargetCount==0;
        const bool depthCutout=desc.depthAlphaTestV1;
        const bool hasPixel=!depthOnly||depthCutout;
        if (!vertex || vertex->stage != ShaderStage::Vertex ||
            (hasPixel&&(!pixel||pixel->stage!=ShaderStage::Pixel)))
            return FailHandle("CreatePipeline: invalid vertex/pixel shader handles or stages");
        if(depthCutout){
            const auto* l=desc.graphicsResourceLayoutV1;
            if(!depthOnly||!desc.normalStreamV1||!desc.texcoordStreamV1||
                !l||!IsGraphicsTextureUniformLayoutV1(*l)||
                l->bindings[0].binding!=3||l->bindings[0].kind!=GraphicsResourceKindV1::SampledTexture2D||
                l->bindings[1].binding!=5||l->bindings[1].kind!=GraphicsResourceKindV1::UniformBuffer)
                return FailHandle("CreatePipeline: depth alpha-test requires D32 UV0 texture3 uniform5 layout");
        }
        if(depthOnly&&(desc.depthFormat!=TextureFormat::Depth32_Float||
            !desc.depthTest||!desc.depthWrite||desc.directionalLightingV1||
            desc.tangentStreamV1||desc.normalMatrixV1||desc.tangentFrameV1||
            desc.materialV1||desc.sampledColorTextureV1||
            (!depthCutout&&(desc.pixelShader||desc.normalStreamV1||desc.texcoordStreamV1||desc.graphicsResourceLayoutV1))||
            desc.blendModeV1!=GraphicsBlendModeV1::Opaque))
            return FailHandle("CreatePipeline: depth-only requires D32 opaque pipeline or explicit cutout ABI");
        if(desc.fillModeV1!=GraphicsFillModeV1::Solid&&
           (desc.fillModeV1!=GraphicsFillModeV1::Wireframe||!fillModeNonSolidEnabled_))
            return FailHandle("CreatePipeline: invalid or unsupported fill mode");
        if ((desc.cullModeV1 != GraphicsCullModeV1::None &&
             desc.cullModeV1 != GraphicsCullModeV1::Back) ||
            (desc.frontFaceV1 != GraphicsFrontFaceV1::Clockwise &&
             desc.frontFaceV1 != GraphicsFrontFaceV1::CounterClockwise) ||
            (desc.blendModeV1 != GraphicsBlendModeV1::Opaque &&
             desc.blendModeV1 != GraphicsBlendModeV1::Alpha) ||
            (desc.colorWriteMaskV1 != 0xFu &&
             desc.colorWriteMaskV1 != 0x7u))
            return FailHandle("CreatePipeline: invalid graphics raster/blend/color-write mode");
        if (desc.sampledColorTextureV1 && desc.graphicsResourceLayoutV1)
            return FailHandle("CreatePipeline: legacy and versioned sampled layouts cannot be combined");
        bool sampledTextureEnabled = desc.sampledColorTextureV1;
        std::uint32_t sampledTextureBinding = 0;
        GraphicsTextureAddressV1 sampledAddressU = GraphicsTextureAddressV1::Clamp;
        GraphicsTextureAddressV1 sampledAddressV = GraphicsTextureAddressV1::Clamp;
        bool sampledCubeEnabled = false;
        bool textureLightLayoutEnabled = false;
        std::uint32_t textureLightBindingCount = 0;
        std::array<GraphicsResourceBindingV1, 16> textureLightBindings{};
        if (const auto* graphicsLayout = desc.graphicsResourceLayoutV1) {
            if (!ValidateGraphicsResourceLayoutV1(*graphicsLayout))
                return FailHandle("CreatePipeline: invalid graphics resource layout V1");
            if (graphicsLayout->bindingCount == 1 &&
                graphicsLayout->bindings[0].kind == GraphicsResourceKindV1::SampledTexture2D &&
                graphicsLayout->bindings[0].stage == GraphicsResourceStageV1::Fragment) {
                sampledTextureEnabled = true;
                sampledTextureBinding = graphicsLayout->bindings[0].binding;
                sampledAddressU = graphicsLayout->bindings[0].addressU;
                sampledAddressV = graphicsLayout->bindings[0].addressV;
            } else if (graphicsLayout->bindingCount == 1 &&
                graphicsLayout->bindings[0].kind == GraphicsResourceKindV1::SampledTextureCube &&
                graphicsLayout->bindings[0].stage == GraphicsResourceStageV1::Fragment) {
                sampledTextureEnabled = true;
                sampledCubeEnabled = true;
                sampledTextureBinding = graphicsLayout->bindings[0].binding;
            } else if (IsGraphicsSceneLitPlanarLayoutV1(*graphicsLayout) || IsGraphicsSceneGiResolveLayoutV1(*graphicsLayout) || IsGraphicsSceneGiLocalMetricLayoutV1(*graphicsLayout) || IsGraphicsBvgLiveQueueLayoutV1(*graphicsLayout) || IsGraphicsScenePlanarGlassLayoutV1(*graphicsLayout) || IsGraphicsSceneGlassResolveLayoutV1(*graphicsLayout) || IsGraphicsSceneEmissiveResolveLayoutV1(*graphicsLayout) || IsGraphicsSceneLocalShadowResolveLayoutV1(*graphicsLayout) || IsGraphicsSceneShadowResolveLayoutV1(*graphicsLayout) || IsGraphicsSceneClusteredResolveLayoutV1(*graphicsLayout) || IsGraphicsScenePbrLayoutV1(*graphicsLayout,false) || IsGraphicsScenePbrLayoutV1(*graphicsLayout,true) ||
                       IsGraphicsSceneFusedMaterialLayoutV1(*graphicsLayout) || IsGraphicsSceneGeometryMaterialLayoutV1(*graphicsLayout) ||
                       IsGraphicsGeometryResolveLayoutV1(*graphicsLayout) ||
                       IsGraphicsTemporalResolveLayoutV1(*graphicsLayout) ||
                       IsGraphicsUniformOnlyLayoutV1(*graphicsLayout) ||
                       IsGraphicsTextureUniformLayoutV1(*graphicsLayout) ||
                       IsGraphicsAtmosphereSkyViewLayoutV1(*graphicsLayout) ||
                       IsGraphicsAtmosphereBackgroundLayoutV1(*graphicsLayout) ||
                       IsGraphicsAtmosphereAerialLayoutV1(*graphicsLayout) ||
                       IsGraphicsAtmosphereAerialCachedLayoutV1(*graphicsLayout) ||
                       IsGraphicsAtmosphereAerialSolarLayoutV1(*graphicsLayout) ||
                       IsGraphicsAtmosphereAerialSolarGradientLayoutV1(*graphicsLayout) ||
                       IsGraphicsTextureLightLayoutV1(*graphicsLayout) ||
                       IsGraphicsWeatherCacheLayoutV1(*graphicsLayout) ||
                       IsGraphicsEnvironmentMaterialLayoutV1(*graphicsLayout) ||
                       IsGraphicsPbrMaterialLayoutV1(*graphicsLayout) ||
                       IsGraphicsNormalMappedPbrLayoutV1(*graphicsLayout) ||
                       IsGraphicsEmissiveNormalMappedPbrLayoutV1(*graphicsLayout) ||
                       IsGraphicsSceneLitPbrLayoutV1(*graphicsLayout) ||
                       IsGraphicsLocalLightLayoutV1(*graphicsLayout) || IsGraphicsSolarCacheLayoutV1(*graphicsLayout) || IsGraphicsSolarHistoryLayoutV1(*graphicsLayout) || IsGraphicsSunShadowLayoutV1(*graphicsLayout) || IsGraphicsPointShadowLayoutV1(*graphicsLayout)) {
                textureLightLayoutEnabled = true;
                textureLightBindingCount = graphicsLayout->bindingCount;
                std::copy_n(graphicsLayout->bindings, graphicsLayout->bindingCount,
                            textureLightBindings.begin());
            } else {
                return FailHandle("CreatePipeline: graphics resource layout kind/count unsupported");
            }
        }
        if ((sampledTextureEnabled || textureLightLayoutEnabled) &&
            (!vkCreateDescriptorSetLayout_ || !vkDestroyDescriptorSetLayout_ ||
             !vkCreateDescriptorPool_ || !vkDestroyDescriptorPool_ ||
             !vkAllocateDescriptorSets_ || !vkUpdateDescriptorSets_ ||
             !vkCmdBindDescriptorSets_ || !vkCreateSampler_ || !vkDestroySampler_))
            return FailHandle("CreatePipeline: H0.1B Vulkan descriptor/sampler functions unavailable");
        if(pixel&&pixel->geometryMrt!=(desc.renderTargetCount>1?desc.renderTargetCount:0))return FailHandle("CreatePipeline: fragment output count mismatch");
        if(pixel&&pixel->sceneMaterial){
            const bool fused=pixel->sceneMaterial>=3,rasterPlane=pixel->sceneMaterial>=5,compactPlane=pixel->sceneMaterial>=7,mapped=pixel->sceneMaterial==2||pixel->sceneMaterial==4||pixel->sceneMaterial==6||pixel->sceneMaterial==8;
            if(fused&&(desc.renderTargetCount!=(rasterPlane?4u:3u)||(rasterPlane&&desc.renderTargetFormats[3]!=(compactPlane?TextureFormat::RGBA16_Float:TextureFormat::RGBA32_Float))||desc.renderTargetFormats[0]!=TextureFormat::RGBA8_Unorm||
                desc.renderTargetFormats[1]!=TextureFormat::RGBA16_Float||desc.renderTargetFormats[2]!=TextureFormat::RGBA16_Float||
                !desc.depthTest||!desc.depthWrite))return FailHandle("CreatePipeline: fused material attachment ABI mismatch");
            if(!desc.graphicsResourceLayoutV1||!(fused?IsGraphicsSceneFusedMaterialLayoutV1(*desc.graphicsResourceLayoutV1):IsGraphicsSceneGeometryMaterialLayoutV1(*desc.graphicsResourceLayoutV1))||
               desc.graphicsResourceLayoutV1->bindingCount!=(mapped?4u:3u)+(fused?1u:0u)||!desc.normalStreamV1||!desc.texcoordStreamV1||
               desc.tangentStreamV1!=mapped||desc.tangentFrameV1!=mapped||desc.normalMatrixV1==mapped)
                return FailHandle("CreatePipeline: scene material vertex/layout mismatch");
        }
        if(pixel&&pixel->sceneResolve&&(!desc.graphicsResourceLayoutV1||
            !IsGraphicsGeometryResolveLayoutV1(*desc.graphicsResourceLayoutV1)||desc.depthTest||desc.depthWrite))
            return FailHandle("CreatePipeline: scene resolve ABI mismatch");
        if(pixel&&(pixel->scenePbr==12||pixel->scenePbr==13)){
            const bool receiver=pixel->scenePbr==12;
            if(!desc.graphicsResourceLayoutV1||
                !(receiver?IsGraphicsSceneGiLocalMetricLayoutV1(*desc.graphicsResourceLayoutV1):IsGraphicsBvgLiveQueueLayoutV1(*desc.graphicsResourceLayoutV1))||
                desc.renderTargetCount!=(receiver?2u:1u)||desc.renderTargetFormats[0]!=TextureFormat::RGBA32_Float||
                (receiver&&desc.renderTargetFormats[1]!=TextureFormat::RGBA32_Float)||desc.depthTest||desc.depthWrite)
                return FailHandle("CreatePipeline: BVG live queue ABI mismatch");
        }else if(pixel&&(pixel->scenePbr==4||pixel->scenePbr==5||pixel->scenePbr==6||pixel->scenePbr==7||pixel->scenePbr==8||pixel->scenePbr==11)){
            if(!desc.graphicsResourceLayoutV1||
               !(pixel->scenePbr==11?IsGraphicsSceneGiLocalMetricLayoutV1(*desc.graphicsResourceLayoutV1):pixel->scenePbr==8?IsGraphicsSceneGiResolveLayoutV1(*desc.graphicsResourceLayoutV1):pixel->scenePbr==7?IsGraphicsSceneEmissiveResolveLayoutV1(*desc.graphicsResourceLayoutV1):pixel->scenePbr==6?IsGraphicsSceneLocalShadowResolveLayoutV1(*desc.graphicsResourceLayoutV1):pixel->scenePbr==5?IsGraphicsSceneShadowResolveLayoutV1(*desc.graphicsResourceLayoutV1):IsGraphicsSceneClusteredResolveLayoutV1(*desc.graphicsResourceLayoutV1))||
               desc.renderTargetCount!=1||desc.renderTargetFormats[0]!=TextureFormat::RGBA32_Float||
               desc.depthTest||desc.depthWrite)
                return FailHandle("CreatePipeline: BDL1 resolve ABI mismatch");
        }else if(pixel&&(pixel->scenePbr==9||pixel->scenePbr==10)){
            const bool mapped=pixel->scenePbr==10;
            if(!desc.graphicsResourceLayoutV1||!IsGraphicsSceneLitPlanarLayoutV1(*desc.graphicsResourceLayoutV1)||
               desc.graphicsResourceLayoutV1->bindingCount!=(mapped?10u:9u)||desc.renderTargetCount!=1||
               desc.renderTargetFormats[0]!=TextureFormat::RGBA32_Float||!desc.normalStreamV1||!desc.texcoordStreamV1||
               desc.tangentStreamV1!=mapped||desc.tangentFrameV1!=mapped||desc.normalMatrixV1==mapped)
                return FailHandle("CreatePipeline: lit planar ABI mismatch");
        }else if(pixel&&pixel->scenePbr){
            const bool resolve=pixel->scenePbr==3,mapped=pixel->scenePbr==2;
            if(!desc.graphicsResourceLayoutV1||!IsGraphicsScenePbrLayoutV1(*desc.graphicsResourceLayoutV1,resolve)||
               desc.graphicsResourceLayoutV1->bindingCount!=(mapped?5u:4u)||desc.renderTargetCount!=1||
               desc.renderTargetFormats[0]!=TextureFormat::RGBA32_Float||
               (resolve?(desc.depthTest||desc.depthWrite):(!desc.normalStreamV1||!desc.texcoordStreamV1||
                desc.tangentStreamV1!=mapped||desc.tangentFrameV1!=mapped||desc.normalMatrixV1==mapped)))
                return FailHandle("CreatePipeline: PBR prototype ABI mismatch");
        }
        if(desc.renderTargetCount>4 || (desc.renderTargetCount>=2 &&
            desc.blendModeV1!=GraphicsBlendModeV1::Opaque))
            return FailHandle("CreatePipeline: MRT V1 requires two to four opaque targets");
        for(unsigned i=0;i<desc.renderTargetCount;++i)
            if(desc.renderTargetFormats[i]!=TextureFormat::RGBA8_Unorm &&
               desc.renderTargetFormats[i]!=TextureFormat::RGBA8_SRGB &&
               desc.renderTargetFormats[i]!=TextureFormat::RGBA16_Float &&
               desc.renderTargetFormats[i]!=TextureFormat::RGBA32_Float)
                return FailHandle("CreatePipeline: unsupported graphics target format");
        if (desc.depthFormat != TextureFormat::Depth32_Float)
            return FailHandle("CreatePipeline: v1 requires a D32_FLOAT depth attachment");

        if (desc.materialV1 && (!desc.normalMatrixV1 || !desc.normalStreamV1))
            return FailHandle("CreatePipeline: material V1 requires normal stream and matrix");
        if (desc.tangentFrameV1 && !desc.tangentStreamV1)
            return FailHandle("CreatePipeline: tangent frame requires tangent stream");
        if (desc.tangentFrameV1 && (desc.normalMatrixV1 || desc.materialV1))
            return FailHandle("CreatePipeline: tangent frame replaces normalMatrixV1/materialV1");

        // The stable shader ABI keeps WVP/light/normal/material at fixed byte
        // offsets, but Vulkan ranges need only describe blocks this pipeline
        // actually uses. Normal transforms therefore no longer imply the
        // legacy directional-light fragment range.
        std::array<VkPushConstantRange, 4> pushRanges{};
        std::uint32_t pushRangeCount = 0;
        std::uint32_t requiredPushBytes = 64u;
        pushRanges[pushRangeCount++] =
            {VK_SHADER_STAGE_VERTEX_BIT, 0, 64};
        if (desc.directionalLightingV1) {
            pushRanges[pushRangeCount++] =
                {VK_SHADER_STAGE_FRAGMENT_BIT, 64, 64};
            requiredPushBytes = std::max(requiredPushBytes, 128u);
        }
        if (desc.normalMatrixV1 || desc.tangentFrameV1) {
            const std::uint32_t normalBytes=desc.tangentFrameV1 ? 96u : 48u;
            pushRanges[pushRangeCount++] =
                {VK_SHADER_STAGE_VERTEX_BIT, 128, normalBytes};
            requiredPushBytes = std::max(
                requiredPushBytes,128u+normalBytes);
        }
        if (desc.materialV1) {
            pushRanges[pushRangeCount++] =
                {VK_SHADER_STAGE_FRAGMENT_BIT, 176, 32};
            requiredPushBytes = std::max(requiredPushBytes, 208u);
        }
        VkPhysicalDeviceProperties properties{};
        vkGetPhysicalDeviceProperties_(physicalDevice_, &properties);
        if (properties.limits.maxPushConstantsSize < requiredPushBytes)
            return FailHandle(
                "CreatePipeline: insufficient Vulkan push constants for requested graphics blocks");
        VkDescriptorSetLayout sampledLayout = VK_NULL_HANDLE;
        VkSampler sampledSampler = VK_NULL_HANDLE;
        std::array<VkSampler, 16> multiSamplers{};
        const auto createAddressedSampler =
            [&](GraphicsTextureAddressV1 addressU,
                GraphicsTextureAddressV1 addressV,
                float maxLod,VkSampler& out,std::uint32_t anisotropy=1) {
                if(anisotropy>1&&(!samplerAnisotropyEnabled_||float(anisotropy)>properties.limits.maxSamplerAnisotropy))return false;
                // All graphics samplers use linear filters, clamp W, and 16 max
                // LOD. Two address modes per axis and five validated anisotropy
                // levels bound the cache to twenty distinct native objects.
                if (maxLod!=16.0f || (anisotropy!=1 && anisotropy!=2 &&
                    anisotropy!=4 && anisotropy!=8 && anisotropy!=16))return false;
                const unsigned level=anisotropy==1?0:anisotropy==2?1:anisotropy==4?2:anisotropy==8?3:4;
                const unsigned address=(addressU==GraphicsTextureAddressV1::Repeat?2u:0u)|
                                       (addressV==GraphicsTextureAddressV1::Repeat?1u:0u);
                auto& cached=graphicsSamplers_[address*5u+level];
                if(cached){out=cached;++materialSnapshotStats_.samplerCacheHits;return true;}
                VkSamplerCreateInfo samplerDesc{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
                samplerDesc.magFilter = VK_FILTER_LINEAR;
                samplerDesc.minFilter = VK_FILTER_LINEAR;
                samplerDesc.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
                samplerDesc.addressModeU = addressU == GraphicsTextureAddressV1::Repeat
                    ? VK_SAMPLER_ADDRESS_MODE_REPEAT
                    : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
                samplerDesc.addressModeV = addressV == GraphicsTextureAddressV1::Repeat
                    ? VK_SAMPLER_ADDRESS_MODE_REPEAT
                    : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
                samplerDesc.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
                samplerDesc.maxLod = maxLod;
                samplerDesc.anisotropyEnable=anisotropy>1?VK_TRUE:VK_FALSE;
                samplerDesc.maxAnisotropy = float(anisotropy);
                VkSampler created=VK_NULL_HANDLE;
                if(vkCreateSampler_(device_, &samplerDesc, nullptr, &created)!=VK_SUCCESS)return false;
                cached=out=created;
                ++materialSnapshotStats_.samplerCreates;
                return true;
            };
        if (sampledTextureEnabled || textureLightLayoutEnabled) {
            std::array<VkDescriptorSetLayoutBinding, 16> bindings{};
            const std::uint32_t bindingCount = textureLightLayoutEnabled
                ? textureLightBindingCount : 1u;
            for (std::uint32_t i = 0; i < bindingCount; ++i) {
                auto& b = bindings[i];
                b.binding = textureLightLayoutEnabled ? textureLightBindings[i].binding :
                    sampledTextureBinding;
                b.descriptorType = (textureLightLayoutEnabled &&
                    textureLightBindings[i].kind == GraphicsResourceKindV1::UniformBuffer)
                    ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER
                    : (textureLightLayoutEnabled&&textureLightBindings[i].kind==GraphicsResourceKindV1::ReadOnlyStorageBuffer
                        ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER);
                b.descriptorCount = 1;
                b.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
            }
            VkDescriptorSetLayoutCreateInfo layoutDesc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
            layoutDesc.bindingCount = bindingCount;
            layoutDesc.pBindings = bindings.data();
            if (vkCreateDescriptorSetLayout_(device_, &layoutDesc, nullptr, &sampledLayout) != VK_SUCCESS)
                return FailHandle("CreatePipeline: sampled image descriptor layout failed");
            if (textureLightLayoutEnabled) {
                for (std::uint32_t i = 0; i < textureLightBindingCount; ++i) {
                    const auto& binding = textureLightBindings[i];
                    if (binding.kind != GraphicsResourceKindV1::SampledTexture2D &&
                        binding.kind != GraphicsResourceKindV1::SampledTextureCube)
                        continue;
                    const float maxLod = 16.0f;
                    if (!createAddressedSampler(
                            binding.addressU,binding.addressV,maxLod,multiSamplers[i],binding.maxAnisotropy)) {
                        vkDestroyDescriptorSetLayout_(device_, sampledLayout, nullptr);
                        return FailHandle("CreatePipeline: multi-resource sampler failed");
                    }
                }
            } else {
                const float maxLod = 16.0f;
                if (!createAddressedSampler(
                        sampledAddressU,sampledAddressV,maxLod,sampledSampler)) {
                    vkDestroyDescriptorSetLayout_(device_, sampledLayout, nullptr);
                    return FailHandle("CreatePipeline: sampled color sampler failed");
                }
            }
        }
        VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        layoutInfo.pushConstantRangeCount = pushRangeCount;
        layoutInfo.pPushConstantRanges = pushRanges.data();
        if (sampledLayout) {
            layoutInfo.setLayoutCount = 1;
            layoutInfo.pSetLayouts = &sampledLayout;
        }
        VkPipelineLayout layout = VK_NULL_HANDLE;
        if (vkCreatePipelineLayout_(device_, &layoutInfo, nullptr, &layout) != VK_SUCCESS) {
            if (sampledLayout) vkDestroyDescriptorSetLayout_(device_, sampledLayout, nullptr);
            return FailHandle("vkCreatePipelineLayout failed");
        }

        VkPipelineShaderStageCreateInfo stages[2] = {};
        stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = vertex->module;
        stages[0].pName = "main";
        stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = hasPixel?pixel->module:VK_NULL_HANDLE;
        stages[1].pName = "main";

        if (desc.texcoordStreamV1 && !desc.normalStreamV1)
            return FailHandle("CreatePipeline: UV0 stream requires normal stream");
        if (desc.tangentStreamV1 &&
            (!desc.normalStreamV1 || !desc.texcoordStreamV1))
            return FailHandle("CreatePipeline: tangent stream requires normal and UV0 streams");
        VkVertexInputBindingDescription bindings[5] = {
            {0, sizeof(float) * 6, VK_VERTEX_INPUT_RATE_VERTEX},
            {1, sizeof(float) * 16, VK_VERTEX_INPUT_RATE_INSTANCE},
            {2, sizeof(float) * 3, VK_VERTEX_INPUT_RATE_VERTEX},
            {3, sizeof(float) * 2, VK_VERTEX_INPUT_RATE_VERTEX},
            {4, sizeof(float) * 4, VK_VERTEX_INPUT_RATE_VERTEX},
        };
        VkVertexInputAttributeDescription attributes[9] = {
            {0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0},
            {1, 0, VK_FORMAT_R32G32B32_SFLOAT, sizeof(float) * 3},
            {2, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 0},
            {3, 1, VK_FORMAT_R32G32B32A32_SFLOAT, sizeof(float) * 4},
            {4, 1, VK_FORMAT_R32G32B32A32_SFLOAT, sizeof(float) * 8},
            {5, 1, VK_FORMAT_R32G32B32A32_SFLOAT, sizeof(float) * 12},
            {6, 2, VK_FORMAT_R32G32B32_SFLOAT, 0},
            {7, 3, VK_FORMAT_R32G32_SFLOAT, 0},
            {8, 4, VK_FORMAT_R32G32B32A32_SFLOAT, 0},
        };
        VkPipelineVertexInputStateCreateInfo vertexInput{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        vertexInput.vertexBindingDescriptionCount = desc.tangentStreamV1 ? 5u :
            (desc.texcoordStreamV1 ? 4u : (desc.normalStreamV1 ? 3u : 2u));
        vertexInput.pVertexBindingDescriptions = bindings;
        vertexInput.vertexAttributeDescriptionCount = desc.tangentStreamV1 ? 9u :
            (desc.texcoordStreamV1 ? 8u : (desc.normalStreamV1 ? 7u : 6u));
        vertexInput.pVertexAttributeDescriptions = attributes;

        VkPipelineInputAssemblyStateCreateInfo inputAssembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

        VkPipelineViewportStateCreateInfo viewportState{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        viewportState.viewportCount = 1; // dynamic
        viewportState.scissorCount = 1;  // dynamic

        VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        raster.polygonMode = desc.fillModeV1==GraphicsFillModeV1::Wireframe
            ? VK_POLYGON_MODE_LINE : VK_POLYGON_MODE_FILL;
        raster.cullMode = desc.cullModeV1 == GraphicsCullModeV1::Back
            ? VK_CULL_MODE_BACK_BIT : VK_CULL_MODE_NONE;
        // The engine uses a positive-height Vulkan viewport, whose
        // framebuffer Y direction reverses source-space winding relative to
        // D3D12. Map the abstract front-face convention so a source-space CCW
        // triangle has the same semantic front side on both native backends.
        raster.frontFace =
            desc.frontFaceV1 == GraphicsFrontFaceV1::CounterClockwise
                ? VK_FRONT_FACE_CLOCKWISE
                : VK_FRONT_FACE_COUNTER_CLOCKWISE;
        raster.lineWidth = 1.0f;

        VkPipelineMultisampleStateCreateInfo multisample{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

        VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        depth.depthTestEnable = desc.depthTest ? VK_TRUE : VK_FALSE;
        depth.depthWriteEnable = desc.depthWrite ? VK_TRUE : VK_FALSE;
        depth.depthCompareOp = desc.depthEqualV1 ? VK_COMPARE_OP_EQUAL : VK_COMPARE_OP_LESS;
        depth.minDepthBounds = 0.0f;
        depth.maxDepthBounds = 1.0f;

        VkPipelineColorBlendAttachmentState attachmentBlend{};
        attachmentBlend.blendEnable =
            desc.blendModeV1 == GraphicsBlendModeV1::Alpha ? VK_TRUE : VK_FALSE;
        attachmentBlend.srcColorBlendFactor =
            desc.blendModeV1 == GraphicsBlendModeV1::Alpha
                ? VK_BLEND_FACTOR_SRC_ALPHA : VK_BLEND_FACTOR_ONE;
        attachmentBlend.dstColorBlendFactor =
            desc.blendModeV1 == GraphicsBlendModeV1::Alpha
                ? VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA : VK_BLEND_FACTOR_ZERO;
        attachmentBlend.colorBlendOp = VK_BLEND_OP_ADD;
        attachmentBlend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        attachmentBlend.dstAlphaBlendFactor =
            desc.blendModeV1 == GraphicsBlendModeV1::Alpha
                ? VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA : VK_BLEND_FACTOR_ZERO;
        attachmentBlend.alphaBlendOp = VK_BLEND_OP_ADD;
        attachmentBlend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
            VK_COLOR_COMPONENT_B_BIT |
            (desc.colorWriteMaskV1 == 0xFu ? VK_COLOR_COMPONENT_A_BIT : 0u);
        VkPipelineColorBlendStateCreateInfo colorBlend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        const VkPipelineColorBlendAttachmentState blends[4]={attachmentBlend,attachmentBlend,attachmentBlend,attachmentBlend};
        colorBlend.attachmentCount = desc.renderTargetCount;
        colorBlend.pAttachments = depthOnly?nullptr:blends;

        VkDynamicState dynamicStates[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dynamicState{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dynamicState.dynamicStateCount = 2;
        dynamicState.pDynamicStates = dynamicStates;

        VkPipelineRenderingCreateInfo renderingInfo{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        renderingInfo.colorAttachmentCount = desc.renderTargetCount;
        VkFormat colorFormats[4]{};
        for(unsigned i=0;i<desc.renderTargetCount;++i){
            const auto f=desc.renderTargetFormats[i];
            colorFormats[i]=f==TextureFormat::RGBA32_Float?VK_FORMAT_R32G32B32A32_SFLOAT:
                f==TextureFormat::RGBA16_Float?VK_FORMAT_R16G16B16A16_SFLOAT:
                f==TextureFormat::RGBA8_SRGB?VK_FORMAT_R8G8B8A8_SRGB:VK_FORMAT_R8G8B8A8_UNORM;
        }
        renderingInfo.pColorAttachmentFormats = depthOnly?nullptr:colorFormats;
        renderingInfo.depthAttachmentFormat = VK_FORMAT_D32_SFLOAT;
        renderingInfo.stencilAttachmentFormat = VK_FORMAT_UNDEFINED;

        VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        // Diagnostic only. Scope this to the affected three fragment modules.
        if(pixel&&pixel->planetaryReplayCandidate){
            char noOpt[2]{};
            if(GetEnvironmentVariableA("BLACK_VK_REPLAY_DISABLE_OPTIMIZATION",noOpt,2)==1&&noOpt[0]=='1'){
                info.flags|=VK_PIPELINE_CREATE_DISABLE_OPTIMIZATION_BIT;
                std::printf("PRWSI_PIPELINE disable_optimization=1\n");
                std::fflush(stdout);
            }
        }
        info.pNext = &renderingInfo;
        info.stageCount = hasPixel?2u:1u;
        info.pStages = stages;
        info.pVertexInputState = &vertexInput;
        info.pInputAssemblyState = &inputAssembly;
        info.pViewportState = &viewportState;
        info.pRasterizationState = &raster;
        info.pMultisampleState = &multisample;
        info.pDepthStencilState = &depth;
        info.pColorBlendState = &colorBlend;
        info.pDynamicState = &dynamicState;
        info.layout = layout;
        VkPipeline pipeline = VK_NULL_HANDLE;
        if (vkCreateGraphicsPipelines_(device_, pipelineCache_, 1, &info, nullptr, &pipeline) != VK_SUCCESS) {
            vkDestroyPipelineLayout_(device_, layout, nullptr);
            if (sampledLayout) vkDestroyDescriptorSetLayout_(device_, sampledLayout, nullptr);
            return FailHandle("vkCreateGraphicsPipelines failed");
        }
        pipelineCacheDirty_ = true;
        GpuObject object;
        object.pipeline = pipeline;
        object.layout = layout;
        object.descriptorSetLayout = sampledLayout;
        PipelineEntry pipelineEntry{};
        pipelineEntry.pipeline = pipeline;
        pipelineEntry.layout = layout;
        pipelineEntry.mrt=desc.renderTargetCount>=2;
        if(pipelineEntry.mrt){pipelineEntry.mrtCount=desc.renderTargetCount;std::copy_n(colorFormats,desc.renderTargetCount,pipelineEntry.mrtFormats);}
        pipelineEntry.directionalLightingV1 = desc.directionalLightingV1;
        pipelineEntry.normalStreamV1 = desc.normalStreamV1;
        pipelineEntry.texcoordStreamV1 = desc.texcoordStreamV1;
        pipelineEntry.tangentStreamV1 = desc.tangentStreamV1;
        pipelineEntry.normalMatrixV1 = desc.normalMatrixV1;
        pipelineEntry.tangentFrameV1 = desc.tangentFrameV1;
        pipelineEntry.materialV1 = desc.materialV1;
        pipelineEntry.sampledLayout = sampledLayout;
        pipelineEntry.sampledSampler = sampledSampler;
        pipelineEntry.multiSamplers = multiSamplers;
        pipelineEntry.sampledBinding = sampledTextureEnabled ? sampledTextureBinding : UINT32_MAX;
        pipelineEntry.sampledCube = sampledCubeEnabled;
        pipelineEntry.textureLightLayoutV1 = textureLightLayoutEnabled;
        pipelineEntry.multiBindingCount = textureLightBindingCount;
        pipelineEntry.multiBindings = textureLightBindings;
        const PipelineHandle handle = pipelines_.Add(std::move(pipelineEntry));
        Track(std::move(object));
        return handle;
    }

    bool SupportsCompute() const noexcept override {
        return initialized_ && vkCreateComputePipelines_ && vkCmdDispatch_ &&
               vkCreateDescriptorSetLayout_ && vkDestroyDescriptorSetLayout_ &&
               vkCreateDescriptorPool_ && vkDestroyDescriptorPool_ && vkAllocateDescriptorSets_ &&
               vkUpdateDescriptorSets_ && vkCmdBindDescriptorSets_ && vkCreatePipelineLayout_ &&
               vkDestroyPipelineLayout_ && vkCmdPipelineBarrier_ && vkCmdCopyBuffer_;
    }
    bool SupportsStorageBuffers() const noexcept override { return SupportsCompute(); }
    bool SupportsComputeSampledTexture2D() const noexcept override { return SupportsCompute(); }
    bool SupportsIndirectDraw() const noexcept override { return initialized_ && vkCmdDrawIndexedIndirect_; }
    bool SupportsIndirectDrawCount() const noexcept override { return initialized_ && vkCmdDrawIndexedIndirectCount_; }
    bool SupportsIndirectDispatch() const noexcept override { return initialized_ && vkCmdDispatchIndirect_; }

    ComputePipelineHandle CreateComputePipeline(const ComputePipelineDesc& desc) override {
        if (!SupportsCompute()) return FailHandle("CreateComputePipeline: Vulkan compute entry points unavailable");
        const ShaderEntry* shader = shaders_.Get(desc.computeShader);
        if (!shader || shader->stage != ShaderStage::Compute)
            return FailHandle("CreateComputePipeline: shader handle is not a compute shader");
        if (!desc.storageBindings || !desc.storageBindingCount || desc.storageBindingCount > 24)
            return FailHandle("CreateComputePipeline: storage binding layout must contain 1..24 entries");
        ComputePipelineEntry entry;
        entry.bindings.assign(desc.storageBindings, desc.storageBindings + desc.storageBindingCount);
        for (auto& frameBound : entry.bound) frameBound.assign(desc.storageBindingCount, 0);
        std::vector<VkDescriptorSetLayoutBinding> layoutBindings(desc.storageBindingCount);
        for (std::uint32_t i = 0; i < desc.storageBindingCount; ++i) {
            for (std::uint32_t j = 0; j < i; ++j)
                if (entry.bindings[i].binding == entry.bindings[j].binding)
                    return FailHandle("CreateComputePipeline: duplicate logical binding");
            layoutBindings[i].binding = entry.bindings[i].binding;
            const auto& b=entry.bindings[i];
            if((b.sampledTexture2D&&b.uniformBuffer)||((b.sampledTexture2D||b.uniformBuffer)&&b.access!=StorageBufferAccess::ReadOnly))return FailHandle("CreateComputePipeline: invalid sampled/uniform read-only binding");
            layoutBindings[i].descriptorType = b.sampledTexture2D?VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:b.uniformBuffer?VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            layoutBindings[i].descriptorCount = 1;
            layoutBindings[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        }
        VkDescriptorSetLayoutCreateInfo setLayoutInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        setLayoutInfo.bindingCount = static_cast<std::uint32_t>(layoutBindings.size());
        setLayoutInfo.pBindings = layoutBindings.data();
        if (vkCreateDescriptorSetLayout_(device_, &setLayoutInfo, nullptr, &entry.setLayout) != VK_SUCCESS)
            return FailHandle("CreateComputePipeline: vkCreateDescriptorSetLayout failed");
        VkPipelineLayoutCreateInfo pipelineLayoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pipelineLayoutInfo.setLayoutCount = 1;
        pipelineLayoutInfo.pSetLayouts = &entry.setLayout;
        if (vkCreatePipelineLayout_(device_, &pipelineLayoutInfo, nullptr, &entry.layout) != VK_SUCCESS) {
            vkDestroyDescriptorSetLayout_(device_, entry.setLayout, nullptr);
            return FailHandle("CreateComputePipeline: vkCreatePipelineLayout failed");
        }
        VkPipelineShaderStageCreateInfo stage{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        stage.module = shader->module;
        stage.pName = "main";
        VkComputePipelineCreateInfo pipelineInfo{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        pipelineInfo.stage = stage;
        pipelineInfo.layout = entry.layout;
        if (vkCreateComputePipelines_(device_, pipelineCache_, 1, &pipelineInfo, nullptr, &entry.pipeline) != VK_SUCCESS) {
            vkDestroyPipelineLayout_(device_, entry.layout, nullptr);
            vkDestroyDescriptorSetLayout_(device_, entry.setLayout, nullptr);
            return FailHandle("CreateComputePipeline: vkCreateComputePipelines failed");
        }
        pipelineCacheDirty_ = true;
        GpuObject object;
        object.pipeline = entry.pipeline;
        object.layout = entry.layout;
        object.descriptorSetLayout = entry.setLayout;
        const ComputePipelineHandle handle = computePipelines_.Add(std::move(entry));
        Track(std::move(object));
        return handle;
    }

    bool GrowComputeDescriptorSnapshots(
        ComputePipelineEntry& entry,
        std::uint32_t slot) {
        if (slot >= kFramesInFlight || entry.bindings.empty() ||
            !entry.setLayout)
            return FailText(
                "GrowComputeDescriptorSnapshots: invalid pipeline/slot");

        std::uint32_t buffers=0,images=0,uniforms=0;
        for(const auto& b:entry.bindings){if(b.sampledTexture2D)++images;else if(b.uniformBuffer)++uniforms;else ++buffers;}
        VkDescriptorPoolSize poolSizes[3]{};std::uint32_t poolCount=0;
        if(buffers)poolSizes[poolCount++]={VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,buffers*kComputeDescriptorPageSets};
        if(images)poolSizes[poolCount++]={VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,images*kComputeDescriptorPageSets};
        if(uniforms)poolSizes[poolCount++]={VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,uniforms*kComputeDescriptorPageSets};
        VkDescriptorPoolCreateInfo poolInfo{
            VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO
        };
        poolInfo.maxSets = kComputeDescriptorPageSets;
        poolInfo.poolSizeCount = poolCount;
        poolInfo.pPoolSizes = poolSizes;

        VkDescriptorPool pool = VK_NULL_HANDLE;
        if (vkCreateDescriptorPool_(
                device_, &poolInfo, nullptr, &pool) != VK_SUCCESS)
            return FailText(
                "BindComputePipeline: descriptor snapshot pool growth failed");

        try {
            std::vector<VkDescriptorSetLayout> layouts(
                kComputeDescriptorPageSets, entry.setLayout);
            std::vector<VkDescriptorSet> sets(
                kComputeDescriptorPageSets, VK_NULL_HANDLE);
            VkDescriptorSetAllocateInfo alloc{
                VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO
            };
            alloc.descriptorPool = pool;
            alloc.descriptorSetCount = kComputeDescriptorPageSets;
            alloc.pSetLayouts = layouts.data();
            if (vkAllocateDescriptorSets_(
                    device_, &alloc, sets.data()) != VK_SUCCESS) {
                vkDestroyDescriptorPool_(device_, pool, nullptr);
                return FailText(
                    "BindComputePipeline: descriptor snapshot allocation failed");
            }

            entry.descriptorPools.push_back(pool);
            auto& frameSets = entry.descriptorSets[slot];
            frameSets.insert(
                frameSets.end(), sets.begin(), sets.end());
        } catch (const std::bad_alloc&) {
            if (!entry.descriptorPools.empty() &&
                entry.descriptorPools.back() == pool)
                entry.descriptorPools.pop_back();
            vkDestroyDescriptorPool_(device_, pool, nullptr);
            return FailText(
                "BindComputePipeline: descriptor snapshot CPU allocation failed");
        }

        Track(GpuObject{.descriptorPool = pool});
        return true;
    }

    bool BindComputePipeline(CommandListHandle handle, ComputePipelineHandle pipeline) override {
        if (!ValidCommandList(handle) || renderingActive_)
            return FailText("BindComputePipeline: invalid command list or active graphics pass");
        ComputePipelineEntry* entry = computePipelines_.Get(pipeline);
        if (!entry) return FailText("BindComputePipeline: invalid pipeline handle");
        const std::uint32_t slot = encoderSlot_;
        if (entry->descriptorEpoch[slot] != descriptorFrameEpoch_[slot]) {
            entry->descriptorEpoch[slot] = descriptorFrameEpoch_[slot];
            entry->descriptorCursor[slot] = 0;
        }
        auto& frameSets = entry->descriptorSets[slot];
        if (entry->descriptorCursor[slot] >= frameSets.size() &&
            !GrowComputeDescriptorSnapshots(*entry, slot))
            return false;
        entry->activeDescriptorSets[slot] =
            frameSets[entry->descriptorCursor[slot]++];
        entry->descriptorDispatched[slot] = false;
        vkCmdBindPipeline_(commandBuffers_[slot], VK_PIPELINE_BIND_POINT_COMPUTE, entry->pipeline);
        std::fill(entry->bound[slot].begin(), entry->bound[slot].end(), std::uint8_t{0});
        activeComputePipeline_ = pipeline;
        return true;
    }

    bool BindComputeUniformBuffer(CommandListHandle handle,std::uint32_t binding,BufferHandle buffer) override {
        if(!ValidCommandList(handle)||renderingActive_)return FailText("BindComputeUniformBuffer: invalid command or active rendering");
        auto* p=computePipelines_.Get(activeComputePipeline_);const auto* t=buffers_.Get(buffer);
        if(!p||p->activeDescriptorSets[encoderSlot_]==VK_NULL_HANDLE||p->descriptorDispatched[encoderSlot_]||
           !t||!(t->usage&uint16_t(BufferUsage::Uniform))||!t->buffer||t->residency!=MemoryResidency::HostVisible||
           t->sizeBytes<256||t->sizeBytes>16384||(t->sizeBytes&255u))
            return FailText("BindComputeUniformBuffer: invalid uniform or descriptor snapshot");
        const auto it=std::find_if(p->bindings.begin(),p->bindings.end(),[binding](const auto& b){return b.binding==binding;});
        if(it==p->bindings.end()||!it->uniformBuffer)return FailText("BindComputeUniformBuffer: binding not declared as uniform");
        VkDescriptorBufferInfo info{t->buffer,t->slabOffset,t->sizeBytes};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};write.dstSet=p->activeDescriptorSets[encoderSlot_];
        write.dstBinding=binding;write.descriptorCount=1;write.descriptorType=VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;write.pBufferInfo=&info;
        vkUpdateDescriptorSets_(device_,1,&write,0,nullptr);p->bound[encoderSlot_][it-p->bindings.begin()]=1;return true;
    }

    bool BindComputeSampledTexture2D(CommandListHandle handle,std::uint32_t binding,TextureHandle texture) override {
        if(!ValidCommandList(handle)||renderingActive_)return FailText("BindComputeSampledTexture2D: invalid command or active rendering");
        auto* p=computePipelines_.Get(activeComputePipeline_);const auto* t=textures_.Get(texture);
        if(!p||p->activeDescriptorSets[encoderSlot_]==VK_NULL_HANDLE||p->descriptorDispatched[encoderSlot_]||
           !t||!t->sampled||!t->view||t->cube||t->mipLevels!=1||t->state!=TextureState::ShaderRead)
            return FailText("BindComputeSampledTexture2D: invalid sampled image/state or descriptor snapshot");
        const auto it=std::find_if(p->bindings.begin(),p->bindings.end(),[binding](const auto& b){return b.binding==binding;});
        if(it==p->bindings.end()||!it->sampledTexture2D)return FailText("BindComputeSampledTexture2D: binding not declared as image");
        VkDescriptorImageInfo image{};image.imageView=t->view;image.imageLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};write.dstSet=p->activeDescriptorSets[encoderSlot_];
        write.dstBinding=binding;write.descriptorCount=1;write.descriptorType=VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;write.pImageInfo=&image;
        vkUpdateDescriptorSets_(device_,1,&write,0,nullptr);p->bound[encoderSlot_][it-p->bindings.begin()]=1;return true;
    }

    bool BindStorageBuffer(CommandListHandle handle, std::uint32_t binding, BufferHandle buffer,
                           std::uint64_t offsetBytes, std::uint64_t sizeBytes) override {
        if (!ValidCommandList(handle) || renderingActive_)
            return FailText("BindStorageBuffer: invalid command list or active graphics pass");
        ComputePipelineEntry* pipeline = computePipelines_.Get(activeComputePipeline_);
        BufferEntry* entry = buffers_.Get(buffer);
        if (!pipeline || pipeline->activeDescriptorSets[encoderSlot_] == VK_NULL_HANDLE ||
            pipeline->descriptorDispatched[encoderSlot_])
            return FailText("BindStorageBuffer: rebind the compute pipeline before changing bindings after a dispatch");
        const std::uint16_t writableStorage =
            static_cast<std::uint16_t>(BufferUsage::Storage);
        const std::uint16_t readOnlyStorage =
            static_cast<std::uint16_t>(BufferUsage::StorageReadOnly);
        if (!entry || !(entry->usage & (writableStorage | readOnlyStorage)) ||
            !sizeBytes || offsetBytes > entry->sizeBytes || sizeBytes > entry->sizeBytes - offsetBytes ||
            (offsetBytes & 3u) || (entry->slabOffset + offsetBytes) % physicalStorageAlignment_ != 0)
            return FailText("BindStorageBuffer: invalid pipeline, storage buffer, or range/alignment");
        const auto found = std::find_if(pipeline->bindings.begin(), pipeline->bindings.end(),
            [binding](const ComputeStorageBindingDesc& desc) { return desc.binding == binding; });
        if (found == pipeline->bindings.end()||found->sampledTexture2D||found->uniformBuffer) return FailText("BindStorageBuffer: binding is not declared as a buffer");
        const std::size_t bindingIndex = static_cast<std::size_t>(found - pipeline->bindings.begin());
        const bool writable = found->access != StorageBufferAccess::ReadOnly;
        if (writable && !(entry->usage & writableStorage))
            return FailText("BindStorageBuffer: writable binding requires BufferUsage::Storage");
        // StorageWrite's Vulkan barrier makes writes available but does not
        // establish shader-read visibility for a read-modify-write consumer.
        // Require the logical read/write state before accepting that binding.
        if (found->access == StorageBufferAccess::ReadWrite && entry->state != BufferState::StorageReadWrite)
            return FailText("BindStorageBuffer: Vulkan read/write binding requires StorageReadWrite state");
        if (writable && entry->state != BufferState::StorageWrite && entry->state != BufferState::StorageReadWrite)
            return FailText("BindStorageBuffer: writable binding requires StorageWrite/StorageReadWrite state");
        if (!writable && entry->state != BufferState::StorageRead && entry->state != BufferState::StorageReadWrite)
            return FailText("BindStorageBuffer: read-only binding requires StorageRead/StorageReadWrite state");
        VkDescriptorBufferInfo bufferInfo{};
        bufferInfo.buffer = entry->buffer;
        bufferInfo.offset = entry->slabOffset + offsetBytes;
        bufferInfo.range = sizeBytes;
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = pipeline->activeDescriptorSets[encoderSlot_];
        write.dstBinding = binding;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        write.pBufferInfo = &bufferInfo;
        vkUpdateDescriptorSets_(device_, 1, &write, 0, nullptr);
        pipeline->bound[encoderSlot_][bindingIndex] = 1;
        if (writable && std::find(pendingBufferWrites_.begin(), pendingBufferWrites_.end(), buffer) == pendingBufferWrites_.end())
            pendingBufferWrites_.push_back(buffer);
        return true;
    }

    bool Dispatch(CommandListHandle handle, std::uint32_t x, std::uint32_t y, std::uint32_t z) override {
        if (!ValidCommandList(handle) || renderingActive_ || !computePipelines_.Get(activeComputePipeline_) ||
            !x || !y || !z || x > 65535 || y > 65535 || z > 65535)
            return FailText("Dispatch: invalid command list/pipeline/dimensions or active graphics pass");
        ComputePipelineEntry* pipeline = computePipelines_.Get(activeComputePipeline_);
        if (!pipeline || std::find(pipeline->bound[encoderSlot_].begin(), pipeline->bound[encoderSlot_].end(), 0) != pipeline->bound[encoderSlot_].end())
            return FailText("Dispatch: every declared storage binding must be populated");
        const VkDescriptorSet set = pipeline->activeDescriptorSets[encoderSlot_];
        if (set == VK_NULL_HANDLE) return FailText("Dispatch: BindComputePipeline must establish a descriptor snapshot");
        vkCmdBindDescriptorSets_(commandBuffers_[encoderSlot_], VK_PIPELINE_BIND_POINT_COMPUTE,
                                 pipeline->layout, 0, 1, &set, 0, nullptr);
        vkCmdDispatch_(commandBuffers_[encoderSlot_], x, y, z);
        pipeline->descriptorDispatched[encoderSlot_] = true;
        return true;
    }

    bool TransitionBuffer(CommandListHandle handle, BufferHandle buffer, BufferState after) override {
        if (!ValidCommandList(handle)) return FailText("TransitionBuffer: invalid command list");
        BufferEntry* entry = buffers_.Get(buffer);
        if (!entry || !entry->buffer) return FailText("TransitionBuffer: invalid buffer");
        struct StateInfo { VkAccessFlags access; VkPipelineStageFlags stage; };
        const auto info = [](BufferState state) -> StateInfo {
            switch (state) {
            case BufferState::Undefined: return {0, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT};
            case BufferState::VertexRead: return {VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT};
            case BufferState::IndexRead: return {VK_ACCESS_INDEX_READ_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT};
            case BufferState::UniformRead: return {VK_ACCESS_UNIFORM_READ_BIT, VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT};
            case BufferState::FragmentStorageRead: return {VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT};
            case BufferState::StorageRead: return {VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT};
            case BufferState::StorageWrite: return {VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT};
            case BufferState::StorageReadWrite: return {VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT};
            case BufferState::IndirectArgument: return {VK_ACCESS_INDIRECT_COMMAND_READ_BIT, VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT};
            case BufferState::CopySource: return {VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT};
            case BufferState::CopyDestination: return {VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT};
            case BufferState::HostRead: return {VK_ACCESS_HOST_READ_BIT, VK_PIPELINE_STAGE_HOST_BIT};
            }
            return {0, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT};
        };
        const StateInfo src = info(entry->state), dst = info(after);
        if (entry->state == after && after != BufferState::StorageWrite && after != BufferState::StorageReadWrite)
            return true;
        if (!RememberBufferState(buffer, *entry)) return false;
        VkBufferMemoryBarrier barrier{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
        barrier.srcAccessMask = src.access;
        barrier.dstAccessMask = dst.access;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.buffer = entry->buffer;
        barrier.offset = entry->slabOffset;
        barrier.size = entry->sizeBytes;
        vkCmdPipelineBarrier_(commandBuffers_[encoderSlot_], src.stage, dst.stage, 0,
                              0, nullptr, 1, &barrier, 0, nullptr);
        entry->state = after;
        return true;
    }

    bool CopyBuffer(CommandListHandle handle, BufferHandle source, std::uint64_t sourceOffset,
                    BufferHandle destination, std::uint64_t destinationOffset, std::uint64_t bytes) override {
        if (!ValidCommandList(handle) || !bytes) return FailText("CopyBuffer: invalid command list or size");
        BufferEntry* src = buffers_.Get(source);
        BufferEntry* dst = buffers_.Get(destination);
        if (!src || !dst || !(src->usage & static_cast<std::uint16_t>(BufferUsage::CopySource)) ||
            !(dst->usage & static_cast<std::uint16_t>(BufferUsage::CopyDestination)) ||
            sourceOffset > src->sizeBytes || bytes > src->sizeBytes - sourceOffset ||
            destinationOffset > dst->sizeBytes || bytes > dst->sizeBytes - destinationOffset ||
            src->state != BufferState::CopySource || dst->state != BufferState::CopyDestination)
            return FailText("CopyBuffer: usage, range, or state mismatch");
        VkBufferCopy region{src->slabOffset + sourceOffset, dst->slabOffset + destinationOffset, bytes};
        vkCmdCopyBuffer_(commandBuffers_[encoderSlot_], src->buffer, dst->buffer, 1, &region);
        if (std::find(pendingBufferWrites_.begin(), pendingBufferWrites_.end(), destination) == pendingBufferWrites_.end())
            pendingBufferWrites_.push_back(destination);
        return true;
    }

    bool ProbeReadbackMappingV1(BufferHandle buffer) override {
        BufferEntry* entry = buffers_.Get(buffer);
        if (!entry || entry->residency != MemoryResidency::Readback ||
            entry->state != BufferState::HostRead || entry->lastWriteFence > CompletedValue())
            return FailText("ProbeReadbackMappingV1: requires completed HostRead Readback buffer");
        void* mapped = nullptr;
        if (vkMapMemory_(device_, entry->memory, 0, entry->sizeBytes, 0, &mapped) != VK_SUCCESS)
            return FailText("ProbeReadbackMappingV1: vkMapMemory failed");
        vkUnmapMemory_(device_, entry->memory);
        return true;
    }

    bool ReadBuffer(BufferHandle buffer, std::uint64_t offset, void* destination, std::uint64_t bytes) override {
        BufferEntry* entry = buffers_.Get(buffer);
        if (!entry || entry->residency != MemoryResidency::Readback || entry->state != BufferState::HostRead ||
            !destination || !bytes || offset > entry->sizeBytes || bytes > entry->sizeBytes - offset ||
            entry->lastWriteFence > CompletedValue())
            return FailText("ReadBuffer: requires a completed HostRead Readback buffer and valid range");
        void* mapped = nullptr;
        if (vkMapMemory_(device_, entry->memory, 0, entry->sizeBytes, 0, &mapped) != VK_SUCCESS)
            return FailText("ReadBuffer: vkMapMemory failed");
        std::memcpy(destination, static_cast<const std::uint8_t*>(mapped) + offset, static_cast<size_t>(bytes));
        vkUnmapMemory_(device_, entry->memory);
        return true;
    }

    bool DispatchIndirect(CommandListHandle handle, BufferHandle args, std::uint64_t offset) override {
        if (!ValidCommandList(handle) || renderingActive_ || !vkCmdDispatchIndirect_)
            return FailText("DispatchIndirect: invalid command list, active rendering, or unavailable entry point");
        ComputePipelineEntry* pipeline = computePipelines_.Get(activeComputePipeline_);
        if (!pipeline || pipeline->descriptorDispatched[encoderSlot_])
            return FailText("DispatchIndirect: bind a fresh compute pipeline before dispatch");
        if (std::find(pipeline->bound[encoderSlot_].begin(), pipeline->bound[encoderSlot_].end(),
                      std::uint8_t{0}) != pipeline->bound[encoderSlot_].end())
            return FailText("DispatchIndirect: every declared storage binding must be populated");
        const VkDescriptorSet set = pipeline->activeDescriptorSets[encoderSlot_];
        if (set == VK_NULL_HANDLE)
            return FailText("DispatchIndirect: BindComputePipeline must establish a descriptor snapshot");
        BufferEntry* entry = buffers_.Get(args);
        if (!entry || !(entry->usage & static_cast<std::uint16_t>(BufferUsage::IndirectArgs)) ||
            entry->state != BufferState::IndirectArgument || (offset & 3u) ||
            offset > entry->sizeBytes || sizeof(DispatchIndirectArgs) > entry->sizeBytes - offset ||
            ((entry->slabOffset + offset) & 3u))
            return FailText("DispatchIndirect: invalid indirect buffer/range/state/alignment");

        // BindComputePipeline allocates an immutable per-dispatch descriptor
        // snapshot. Direct Dispatch binds that snapshot immediately before
        // vkCmdDispatch; the indirect path must do the same or Vulkan sees an
        // unbound descriptor set at execution (undefined behavior on drivers).
        vkCmdBindDescriptorSets_(commandBuffers_[encoderSlot_], VK_PIPELINE_BIND_POINT_COMPUTE,
                                 pipeline->layout, 0, 1, &set, 0, nullptr);
        vkCmdDispatchIndirect_(commandBuffers_[encoderSlot_], entry->buffer, entry->slabOffset + offset);
        pipeline->descriptorDispatched[encoderSlot_] = true;
        return true;
    }

    bool DrawIndexedIndirectCount(CommandListHandle handle, BufferHandle args, std::uint64_t offset,
                                  BufferHandle countBuffer, std::uint64_t countOffset,
                                  std::uint32_t maxCount, std::uint32_t stride) override {
        if(mrtActive_)return FailText("MRT V1 indirect unsupported");
        if (!ValidCommandList(handle) || !renderingActive_ || !vkCmdDrawIndexedIndirectCount_ ||
            !maxCount || stride != sizeof(DrawIndexedIndirectArgs))
            return FailText("DrawIndexedIndirectCount: invalid pass/count/stride or Vulkan entry point");
        BufferEntry* arguments = buffers_.Get(args);
        BufferEntry* count = buffers_.Get(countBuffer);
        const std::uint64_t argumentBytes = static_cast<std::uint64_t>(maxCount - 1) * stride +
                                            sizeof(DrawIndexedIndirectArgs);
        if (!arguments || !count ||
            !(arguments->usage & static_cast<std::uint16_t>(BufferUsage::IndirectArgs)) ||
            !(count->usage & static_cast<std::uint16_t>(BufferUsage::IndirectArgs)) ||
            arguments->state != BufferState::IndirectArgument ||
            count->state != BufferState::IndirectArgument ||
            (offset & 3u) || (countOffset & 3u) ||
            offset > arguments->sizeBytes || argumentBytes > arguments->sizeBytes - offset ||
            countOffset > count->sizeBytes || sizeof(std::uint32_t) > count->sizeBytes - countOffset)
            return FailText("DrawIndexedIndirectCount: invalid argument/count buffer range or state");
        const VkDeviceSize argumentOffset = arguments->slabOffset + offset;
        const VkDeviceSize effectiveCountOffset = count->slabOffset + countOffset;
        if ((argumentOffset & 3u) || (effectiveCountOffset & 3u))
            return FailText("DrawIndexedIndirectCount: effective offsets are not four-byte aligned");
        const auto* pipeline=pipelines_.Get(boundPipeline_);
        if(!pipeline||(pipeline->texcoordStreamV1&&!graphicsTexcoordReady_)||
           (pipeline->tangentStreamV1&&!graphicsTangentReady_))return FailText("DrawIndexedIndirectCount: missing graphics pipeline or material vertex stream");
        if(pipeline->textureLightLayoutV1&&!CommitGraphicsMultiResourceSnapshot())return false;
        vkCmdDrawIndexedIndirectCount_(commandBuffers_[encoderSlot_], arguments->buffer,
            argumentOffset, count->buffer, effectiveCountOffset, maxCount, stride);
        return true;
    }
    bool DrawIndexedIndirect(CommandListHandle handle, BufferHandle args, std::uint64_t offset,
                             std::uint32_t count, std::uint32_t stride) override {
        if(mrtActive_)return FailText("MRT V1 indirect unsupported");
        if (!ValidCommandList(handle) || !renderingActive_ || !vkCmdDrawIndexedIndirect_ || !count ||
            stride != sizeof(DrawIndexedIndirectArgs))
            return FailText("DrawIndexedIndirect: invalid pass/count/stride");
        BufferEntry* entry = buffers_.Get(args);
        const std::uint64_t bytes = static_cast<std::uint64_t>(count - 1) * stride + sizeof(DrawIndexedIndirectArgs);
        if (!entry || !(entry->usage & static_cast<std::uint16_t>(BufferUsage::IndirectArgs)) ||
            entry->state != BufferState::IndirectArgument || (offset & 3u) ||
            offset > entry->sizeBytes || bytes > entry->sizeBytes - offset)
            return FailText("DrawIndexedIndirect: invalid indirect buffer/range/state");
        const auto* pipeline=pipelines_.Get(boundPipeline_);
        if(!pipeline||(pipeline->texcoordStreamV1&&!graphicsTexcoordReady_)||
           (pipeline->tangentStreamV1&&!graphicsTangentReady_))return FailText("DrawIndexedIndirect: missing graphics pipeline or material vertex stream");
        if(pipeline->textureLightLayoutV1&&!CommitGraphicsMultiResourceSnapshot())return false;
        vkCmdDrawIndexedIndirect_(commandBuffers_[encoderSlot_], entry->buffer,
                                  entry->slabOffset + offset, count, stride);
        return true;
    }

    using IDevice::Destroy;
    void Destroy(ComputePipelineHandle handle) override {
        ComputePipelineEntry entry;
        if (computePipelines_.Take(handle, entry)) Retire(entry);
    }

    void Destroy(BufferHandle handle) override {
        BufferEntry entry;
        if (!buffers_.Take(handle, entry)) return;
        if (entry.persistentMapped && entry.memory) {
            vkUnmapMemory_(device_, entry.memory);
            entry.persistentMapped = nullptr;
        }
        if (entry.slab >= 0) {
            // Shared slab: free the range (tagged at the next Submit); never
            // retire the slab buffer/memory other buffers are using.
            ArenaSlab& slab = arenaSlabs_[static_cast<size_t>(entry.slab)];
            slab.ranges.Free(entry.slabOffset, entry.slabBytes);
        } else {
            Retire(entry);
        }
    }

    void Destroy(TextureHandle handle) override {
        TextureEntry entry;
        if (textures_.Take(handle, entry)) {
            if (entry.heap) {
                if (TextureHeapEntry* heap = textureHeaps_.Get(entry.heap); heap && heap->liveTextures)
                    --heap->liveTextures;
            }
            Retire(entry);
        }
    }

    void Destroy(TextureHeapHandle handle) override {
        TextureHeapEntry entry;
        if (!textureHeaps_.Get(handle)) return;
        if (textureHeaps_.Get(handle)->liveTextures != 0) {
            lastError_ = "Destroy(TextureHeap): placed textures are still live";
            return;
        }
        if (textureHeaps_.Take(handle, entry) && entry.memory) {
            GpuObject object;
            object.memory = entry.memory;
            Retire(object);
        }
    }

    void Destroy(ShaderHandle handle) override {
        ShaderEntry entry;
        if (shaders_.Take(handle, entry)) Retire(entry);
    }

    void Destroy(PipelineHandle handle) override {
        PipelineEntry entry;
        if (pipelines_.Take(handle, entry)) Retire(entry);
    }

    // A finite host budget is independent of the driver's TDR policy.
    static constexpr std::uint64_t kNativeWaitTimeoutNs = 10'000'000'000ull;
    bool CheckFenceWait(VkResult result, const char* operation) {
        if (result == VK_SUCCESS) return true;
        if (result == VK_TIMEOUT) {
            lastError_ = std::string(operation) + ": GPU fence timeout; completion not proven";
            return false;
        }
        submissionFailed_ = true;
        lastError_ = std::string(operation) + ": native fence wait failed; device recovery required";
        return false;
    }

    VkResult AcquireImage(VkSwapchainKHR swap, std::uint32_t* index) {
        char timeoutTest[2]{};
        if (!injectedAcquireTimeoutConsumed_ &&
            GetEnvironmentVariableA("BLACK_ENGINE_TEST_VK_ACQUIRE_TIMEOUT_ONCE", timeoutTest, 2) == 1 &&
            timeoutTest[0] == '1') {
            injectedAcquireTimeoutConsumed_ = true;
            return VK_TIMEOUT; // no native acquire, no semaphore/image owned
        }
        return vkAcquireNextImageKHR_(device_, swap, kNativeWaitTimeoutNs,
                                      imageAvailable_[encoderSlot_], VK_NULL_HANDLE, index);
    }

    bool CheckAcquire(VkResult result) {
        if (result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR) return true;
        if (result == VK_TIMEOUT || result == VK_NOT_READY) {
            return FailText("Swap chain acquire timed out; no image acquired");
        }
        submissionFailed_ = true;
        return FailText("Swap chain acquire failed; device recovery required");
    }

    // --- IDevice: command encoding ------------------------------------------
    CommandListHandle BeginCommandList() override {
        std::lock_guard lock(submissionMutex_);
        if (!initialized_) return FailHandle("Device not initialized");
        if (submissionFailed_) return FailHandle("BeginCommandList: device recovery required after encoder/queue failure");
        if (encoderOpen_) return FailHandle("BeginCommandList: encoder already open");
        if (encoderReadyForSubmit_) return FailHandle("BeginCommandList: recorded list awaits submission");
        if (swapImageAcquired_ || acquireWaitPending_ || skipFrame_)
            return FailHandle("BeginCommandList: submitted frame awaits Present");
        materialSnapshotCache_.Clear();
        char snapshotFlag[2]{};
        const auto snapshotLength=GetEnvironmentVariableA("BLACK_ENGINE_MATERIAL_SNAPSHOT_REUSE",snapshotFlag,2);
        const auto snapshotMode=MaterialSnapshotModeV1(snapshotLength==0?std::string_view{}:
            snapshotLength==1?std::string_view(snapshotFlag,1):std::string_view("invalid"));
        materialSnapshotReuse_=snapshotMode!=0;
        materialSnapshotMulti_=snapshotMode==2;
        const std::uint32_t slot = currentFrame_;
        activeComputePipeline_ = {};
        if (!CheckFenceWait(vkWaitForFences_(device_, 1, &inFlight_[slot], VK_TRUE, kNativeWaitTimeoutNs),
                            "BeginCommandList"))
            return {};
        LastGpuTimeNanoseconds(); // harvest completed scopes before resetting this slot's queries
        timestampSlot_ = slot;
        timestampRecorded_[slot].fill(false);
        timestampRecording_[slot].fill(false);
        // Do not reset the completed fence during Begin. If recording cannot
        // start, its retry must still observe the previous signaled fence.
        char refusal[2]{};
        if (!injectedBeginRefusalConsumed_ &&
            GetEnvironmentVariableA("BLACK_ENGINE_TEST_VK_BEGIN_REFUSAL_ONCE", refusal, 2) == 1 &&
            refusal[0] == '1') {
            injectedBeginRefusalConsumed_ = true;
            return FailHandle("BeginCommandList: injected pre-recording refusal");
        }
        // Everything retired with a tag up to this slot's last submitted frame
        // is provably complete now — same policy as the D3D12 backend.
        completedValue_ = (std::max)(completedValue_, lastSubmitted_[slot]);
        SweepRetired(lastSubmitted_[slot]);
        if (vkResetCommandBuffer_(commandBuffers_[slot], 0) != VK_SUCCESS)
            return FailHandle("vkResetCommandBuffer failed");
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        if (vkBeginCommandBuffer_(commandBuffers_[slot], &begin) != VK_SUCCESS)
            return FailHandle("vkBeginCommandBuffer failed");
        encoderOpen_ = true;
        encoderSlot_ = slot;
        ++descriptorFrameEpoch_[slot];
        if (descriptorFrameEpoch_[slot] == 0) ++descriptorFrameEpoch_[slot];
        // 4.1: batched staging copies ride this frame's command buffer, ahead
        // of any draw.
        RecordPendingCopies();
        return CommandListHandle(Handle{1, 1});
    }

    bool BeginRenderPass(CommandListHandle handle, SwapChainHandle target, TextureHandle depth,
                         const float clearColor[4]) override {
        if (!ValidCommandList(handle) || renderingActive_ || skipFrame_ ||
            swapImageAcquired_ || acquireWaitPending_ || !clearColor)
            return FailText("BeginRenderPass: invalid list/pass, clear color, or duplicate acquire");
        if (target != swapChainHandle_ || !swapChainPopulated_)
            return FailText("BeginRenderPass: invalid swap chain");
        TextureEntry* depthEntry = textures_.Get(depth);
        if (!depthEntry || !depthEntry->depthStencil)
            return FailText("BeginRenderPass: invalid depth target");
        if (depthEntry->state != TextureState::Undefined &&
            depthEntry->state != TextureState::DepthAttachment)
            return FailText("BeginRenderPass: depth target must be in DepthAttachment state");
        if (!RememberTextureState(depth, *depthEntry)) return false;
        SwapChainEntry& swap = swapChainObjects_;

        std::uint32_t imageIndex = 0;
        const VkResult acquired = AcquireImage(swap.swapChain, &imageIndex);
        if (acquired == VK_ERROR_OUT_OF_DATE_KHR) {
            // Transient swap-chain state (window moved/resized by the OS):
            // recreate and report an honestly empty frame for this cycle.
            if (!DestroySwapChainObjects() || !CreateSwapChainObjects(width_, height_)) return false;
            skipFrame_ = true;
            return true;
        }
        if (!CheckAcquire(acquired)) return false;
        acquiredImage_ = imageIndex;
        swapImageAcquired_ = true;
        acquireWaitPending_ = true;

        VkImageMemoryBarrier toColor{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        toColor.srcAccessMask = 0;
        toColor.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        toColor.oldLayout = swap.firstUse[imageIndex] ? VK_IMAGE_LAYOUT_UNDEFINED
                                                      : VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        toColor.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        toColor.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toColor.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toColor.image = swap.images[imageIndex];
        toColor.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VkImageMemoryBarrier toDepth{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        toDepth.srcAccessMask = 0;
        toDepth.dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        toDepth.oldLayout = depthEntry->laidOut ? VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL
                                                : VK_IMAGE_LAYOUT_UNDEFINED;
        toDepth.newLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        toDepth.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toDepth.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toDepth.image = depthEntry->image;
        toDepth.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
        VkImageMemoryBarrier barriers[2] = {toColor, toDepth};
        std::uint32_t barrierCount = depthEntry->laidOut ? 1 : 2;
        vkCmdPipelineBarrier_(commandBuffers_[encoderSlot_], VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                              VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr,
                              barrierCount, barriers);
        swap.firstUse[imageIndex] = false;
        depthEntry->laidOut = true;
        depthEntry->state = TextureState::DepthAttachment;

        VkRenderingAttachmentInfo colorAttachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        colorAttachment.imageView = swap.views[imageIndex];
        colorAttachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        colorAttachment.clearValue.color = {clearColor[0], clearColor[1], clearColor[2], clearColor[3]};
        VkRenderingAttachmentInfo depthAttachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        depthAttachment.imageView = depthEntry->view;
        depthAttachment.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depthAttachment.storeOp = (depthEntry->copySource || depthEntry->sampled)
            ? VK_ATTACHMENT_STORE_OP_STORE
            : VK_ATTACHMENT_STORE_OP_DONT_CARE;
        depthAttachment.clearValue.depthStencil = {1.0f, 0};
        VkRenderingInfo renderingInfo{VK_STRUCTURE_TYPE_RENDERING_INFO};
        renderingInfo.renderArea = {{0, 0}, {width_, height_}};
        renderingInfo.layerCount = 1;
        renderingInfo.colorAttachmentCount = 1;
        renderingInfo.pColorAttachments = &colorAttachment;
        renderingInfo.pDepthAttachment = &depthAttachment;
        vkCmdBeginRendering_(commandBuffers_[encoderSlot_], &renderingInfo);
        renderingActive_ = true;
        return true;
    }

    void SetViewport(CommandListHandle handle, std::uint32_t width, std::uint32_t height) override {
        if (!ValidCommandList(handle) || skipFrame_) return;
        const VkViewport viewport{0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height),
                                  0.0f, 1.0f};
        const VkRect2D scissor{{0, 0}, {width, height}};
        vkCmdSetViewport_(commandBuffers_[encoderSlot_], 0, 1, &viewport);
        vkCmdSetScissor_(commandBuffers_[encoderSlot_], 0, 1, &scissor);
    }

    void SetPipeline(CommandListHandle handle, PipelineHandle pipelineHandle) override {
        if (!ValidCommandList(handle) || skipFrame_) return;
        const PipelineEntry* entry = pipelines_.Get(pipelineHandle);
        if (!entry) { lastError_ = "SetPipeline: invalid pipeline handle"; return; }
        if(entry->mrt!=mrtActive_||(mrtActive_&&(entry->mrtCount!=mrtCount_||!std::equal(entry->mrtFormats,entry->mrtFormats+entry->mrtCount,mrtFormats_)))){
            boundPipeline_={};FailText("SetPipeline: incompatible MRT attachments");return;
        }
        vkCmdBindPipeline_(commandBuffers_[encoderSlot_], VK_PIPELINE_BIND_POINT_GRAPHICS, entry->pipeline);
        boundPipeline_ = pipelineHandle;
        graphicsTexcoordReady_ = false;
        graphicsTangentReady_ = false;
        graphicsMultiTextures_ = {};
        graphicsMultiUniforms_ = {};
    }

    // Every recorded graphics draw gets its own immutable descriptor-set
    // snapshot. Fence completion is proven at BeginCommandList before
    // descriptor sets for that frame slot can be reused.
    bool GrowSampledGraphicsDescriptorSnapshots(PipelineEntry& pipeline,
                                                std::uint32_t slot) {
        constexpr std::uint32_t kPageSets = 32;
        if (!pipeline.sampledLayout || slot >= kFramesInFlight)
            return FailText("H0.1B: invalid graphics descriptor layout or frame slot");
        std::uint32_t sampledImageCount=1u;
        std::uint32_t uniformCount=0u,storageCount=0u;
        if (pipeline.textureLightLayoutV1) {
            sampledImageCount=0u;
            for (std::uint32_t i=0;i<pipeline.multiBindingCount;++i) {
                const auto kind=pipeline.multiBindings[i].kind;
                if (kind==GraphicsResourceKindV1::SampledTexture2D ||
                    kind==GraphicsResourceKindV1::SampledTextureCube)
                    ++sampledImageCount;
                else if (kind==GraphicsResourceKindV1::UniformBuffer)
                    ++uniformCount;
                else if(kind==GraphicsResourceKindV1::ReadOnlyStorageBuffer)++storageCount;
            }
        }
        std::array<VkDescriptorPoolSize,3> poolSizes{};
        std::uint32_t poolSizeCount=0u;
        if (sampledImageCount>0u) {
            poolSizes[poolSizeCount++]={
                VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                kPageSets*sampledImageCount};
        }
        if (uniformCount>0u) {
            poolSizes[poolSizeCount++]={
                VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                kPageSets*uniformCount};
        }
        if(storageCount)poolSizes[poolSizeCount++]={VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,kPageSets*storageCount};
        VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        poolInfo.maxSets = kPageSets;
        poolInfo.poolSizeCount = poolSizeCount;
        poolInfo.pPoolSizes = poolSizes.data();
        VkDescriptorPool pool = VK_NULL_HANDLE;
        if (vkCreateDescriptorPool_(device_, &poolInfo, nullptr, &pool) != VK_SUCCESS)
            return FailText("H0.1B: graphics descriptor pool allocation failed");
        std::vector<VkDescriptorSetLayout> layouts(kPageSets, pipeline.sampledLayout);
        std::vector<VkDescriptorSet> sets(kPageSets, VK_NULL_HANDLE);
        VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        alloc.descriptorPool = pool;
        alloc.descriptorSetCount = kPageSets;
        alloc.pSetLayouts = layouts.data();
        if (vkAllocateDescriptorSets_(device_, &alloc, sets.data()) != VK_SUCCESS) {
            vkDestroyDescriptorPool_(device_, pool, nullptr);
            return FailText("H0.1B: graphics descriptor snapshot allocation failed");
        }
        try {
            pipeline.sampledPools.push_back(pool);
            auto& frameSets = pipeline.sampledSets[slot];
            frameSets.insert(frameSets.end(), sets.begin(), sets.end());
        } catch (const std::bad_alloc&) {
            // The pipeline's pool vector and descriptor set vector must remain
            // consistent even if a CPU allocation fails.
            if (!pipeline.sampledPools.empty() && pipeline.sampledPools.back() == pool)
                pipeline.sampledPools.pop_back();
            vkDestroyDescriptorPool_(device_, pool, nullptr);
            return FailText("H0.1B: descriptor snapshot CPU allocation failed");
        }
        Track(GpuObject{.descriptorPool = pool});
        return true;
    }

    bool BindSampledColorTextureV1(CommandListHandle handle, TextureHandle texture) override {
        return BindGraphicsTexture2DV1(handle, 0, texture);
    }

    bool BindGraphicsTexture2DV1(CommandListHandle handle, std::uint32_t binding,
                                 TextureHandle texture) override {
        const PipelineEntry* multi = pipelines_.Get(boundPipeline_);
        if (multi && multi->textureLightLayoutV1) {
            if (!ValidCommandList(handle) || skipFrame_ || !renderingActive_)
                return FailText("H0.1C.3: active graphics pass required");
            const TextureEntry* entry = textures_.Get(texture);
            if (!entry || !entry->sampled || entry->cube ||
                !entry->view || entry->state != TextureState::ShaderRead)
                return FailText("H0.1C.3: invalid sampled texture");
            std::uint32_t imageSlot = 0;
            for (std::uint32_t bindingIndex=0;
                 bindingIndex<multi->multiBindingCount;++bindingIndex) {
                const auto& b=multi->multiBindings[bindingIndex];
                if (b.kind == GraphicsResourceKindV1::SampledTexture2D ||
                    b.kind == GraphicsResourceKindV1::SampledTextureCube) {
                    if (b.kind == GraphicsResourceKindV1::SampledTexture2D &&
                        b.binding == binding) {
                        graphicsMultiTextures_[imageSlot] = texture;
                        return true;
                    }
                    ++imageSlot;
                }
            }
            return FailText("H0.1C.3: sampled texture binding not declared");
        }
        if (!ValidCommandList(handle) || skipFrame_ || !renderingActive_)
            return FailText("BindSampledColorTextureV1: active graphics pass required");
        PipelineEntry* pipeline = pipelines_.Get(boundPipeline_);
        const TextureEntry* entry = textures_.Get(texture);
        if (!pipeline || !pipeline->sampledLayout || !pipeline->sampledSampler ||
            pipeline->sampledCube || pipeline->sampledBinding != binding)
            return FailText("BindGraphicsTexture2DV1: sampled graphics binding not declared");
        if (!entry || !entry->sampled || entry->cube ||
            !entry->view || entry->state != TextureState::ShaderRead)
            return FailText("BindSampledColorTextureV1: Texture2D needs Sampled usage and ShaderRead state");
        const std::uint32_t slot = encoderSlot_;
        if (pipeline->sampledEpoch[slot] != descriptorFrameEpoch_[slot]) {
            pipeline->sampledEpoch[slot] = descriptorFrameEpoch_[slot];
            pipeline->sampledCursor[slot] = 0;
        }
        auto& sets = pipeline->sampledSets[slot];
        if (pipeline->sampledCursor[slot] >= sets.size() &&
            !GrowSampledGraphicsDescriptorSnapshots(*pipeline, slot))
            return false;
        const VkDescriptorSet set = sets[pipeline->sampledCursor[slot]++];
        VkDescriptorImageInfo image{};
        image.sampler = pipeline->sampledSampler;
        image.imageView = entry->view;
        image.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = set;
        write.dstBinding = pipeline->sampledBinding;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo = &image;
        vkUpdateDescriptorSets_(device_, 1, &write, 0, nullptr);
        vkCmdBindDescriptorSets_(commandBuffers_[slot], VK_PIPELINE_BIND_POINT_GRAPHICS,
                                 pipeline->layout, 0, 1, &set, 0, nullptr);
        return true;
    }

    bool BindGraphicsCubeV1(CommandListHandle handle, std::uint32_t binding,
                             TextureHandle texture) override {
        const PipelineEntry* multi = pipelines_.Get(boundPipeline_);
        if (multi && multi->textureLightLayoutV1) {
            if (!ValidCommandList(handle) || skipFrame_ || !renderingActive_)
                return FailText("BindGraphicsCubeV1: active multi-resource pass required");
            const TextureEntry* image = textures_.Get(texture);
            if (!image || !image->cube || !image->sampled || !image->view ||
                image->state != TextureState::ShaderRead)
                return FailText("BindGraphicsCubeV1: requires ShaderRead sampled Cube");
            std::uint32_t textureSlot = 0;
            for (std::uint32_t bindingIndex=0;
                 bindingIndex<multi->multiBindingCount;++bindingIndex) {
                const auto& b=multi->multiBindings[bindingIndex];
                if (b.kind == GraphicsResourceKindV1::SampledTexture2D ||
                    b.kind == GraphicsResourceKindV1::SampledTextureCube) {
                    if (b.kind == GraphicsResourceKindV1::SampledTextureCube &&
                        b.binding == binding) {
                        graphicsMultiTextures_[textureSlot] = texture;
                        return true;
                    }
                    ++textureSlot;
                }
            }
            return FailText("BindGraphicsCubeV1: Cube binding not declared");
        }
        if (!ValidCommandList(handle) || skipFrame_ || !renderingActive_)
            return FailText("BindGraphicsCubeV1: active graphics pass required");
        PipelineEntry* pipeline = pipelines_.Get(boundPipeline_);
        const TextureEntry* entry = textures_.Get(texture);
        if (!pipeline || !pipeline->sampledCube || !pipeline->sampledLayout ||
            !pipeline->sampledSampler || pipeline->sampledBinding != binding)
            return FailText("BindGraphicsCubeV1: TextureCube binding not declared");
        if (!entry || !entry->cube || !entry->sampled || !entry->view ||
            entry->state != TextureState::ShaderRead)
            return FailText("BindGraphicsCubeV1: requires ShaderRead sampled Cube");
        const std::uint32_t slot = encoderSlot_;
        if (pipeline->sampledEpoch[slot] != descriptorFrameEpoch_[slot]) {
            pipeline->sampledEpoch[slot] = descriptorFrameEpoch_[slot];
            pipeline->sampledCursor[slot] = 0;
        }
        auto& sets = pipeline->sampledSets[slot];
        if (pipeline->sampledCursor[slot] >= sets.size() &&
            !GrowSampledGraphicsDescriptorSnapshots(*pipeline, slot))
            return false;
        const VkDescriptorSet set = sets[pipeline->sampledCursor[slot]++];
        VkDescriptorImageInfo image{};
        image.sampler = pipeline->sampledSampler;
        image.imageView = entry->view;
        image.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = set;
        write.dstBinding = pipeline->sampledBinding;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo = &image;
        vkUpdateDescriptorSets_(device_, 1, &write, 0, nullptr);
        vkCmdBindDescriptorSets_(commandBuffers_[slot], VK_PIPELINE_BIND_POINT_GRAPHICS,
                                 pipeline->layout, 0, 1, &set, 0, nullptr);
        return true;
    }

    bool BindGraphicsStorageBufferV1(CommandListHandle handle,std::uint32_t binding,BufferHandle buffer) override {
        if(!ValidCommandList(handle)||skipFrame_||!renderingActive_)return FailText("GraphicsStorage: active pass required");
        const auto* pipeline=pipelines_.Get(boundPipeline_);if(!pipeline||!pipeline->textureLightLayoutV1)return false;
        const auto* e=buffers_.Get(buffer);
        const auto usage=static_cast<std::uint16_t>(BufferUsage::StorageReadOnly)|static_cast<std::uint16_t>(BufferUsage::Storage);
        if(!e||!(e->usage&usage)||e->residency!=MemoryResidency::DeviceLocal||
            e->state!=BufferState::FragmentStorageRead||!e->sizeBytes||(e->sizeBytes&3u)||e->sizeBytes>64u*1024u*1024u)
            return FailText("GraphicsStorage: invalid whole-buffer fragment SRV");
        for(unsigned i=0;i<pipeline->multiBindingCount;++i){
            const auto& b=pipeline->multiBindings[i];
            if(b.kind==GraphicsResourceKindV1::ReadOnlyStorageBuffer&&b.binding==binding){
                graphicsMultiUniforms_[binding]=buffer;return true;
            }
        }
        return FailText("GraphicsStorage: undeclared slot");
    }

    bool BindGraphicsUniformBufferV1(CommandListHandle handle, std::uint32_t binding,
                                     BufferHandle buffer) override {
        if (!ValidCommandList(handle) || skipFrame_ || !renderingActive_)
            return FailText("H0.1C.3: active graphics pass required");
        const PipelineEntry* pipeline = pipelines_.Get(boundPipeline_);
        if (!pipeline || !pipeline->textureLightLayoutV1)
            return FailText("H0.1C.3: missing uniform-capable graphics pipeline");
        const BufferEntry* entry = buffers_.Get(buffer);
        if (!entry || !(entry->usage & static_cast<std::uint16_t>(BufferUsage::Uniform)) ||
            entry->residency != MemoryResidency::HostVisible ||
            entry->sizeBytes < 256 || entry->sizeBytes>16384 ||
            (entry->sizeBytes & 255u) || !entry->buffer)
            return FailText("H0.1C.3: expected valid 256-byte HostVisible uniform buffer");
        for (std::uint32_t bindingIndex=0;
             bindingIndex<pipeline->multiBindingCount;++bindingIndex) {
            const auto& b=pipeline->multiBindings[bindingIndex];
            if (b.kind==GraphicsResourceKindV1::UniformBuffer &&
                b.binding==binding) {
                graphicsMultiUniforms_[binding]=buffer;
                return true;
            }
        }
        return FailText("H0.1C.3: uniform binding was not declared");
    }

    MaterialSnapshotStatsV1 MaterialSnapshotStats() const noexcept override {return materialSnapshotStats_;}
    SubmissionStatsV1 SubmissionStats() const noexcept override {
        return {submissionTimeline_!=VK_NULL_HANDLE,timelineSignals_,legacySignalFences_,indexedRetirements_,overflowSlabCreates_,overflowCopies_,stagingWraps_};
    }
    bool CommitGraphicsMultiResourceSnapshot() {
        PipelineEntry* pipeline=pipelines_.Get(boundPipeline_);
        if (!pipeline || !pipeline->textureLightLayoutV1 ||
            !pipeline->sampledLayout)
            return FailText("H0.1C.3: no multi-resource pipeline");

        const TextureEntry* textures[7]{};
        std::array<const BufferEntry*,16> uniforms{};
        std::uint32_t validatedImageSlot=0;
        std::uint32_t expectedImages=0;
        std::uint32_t uniformCount=0,storageCount=0;
        for (std::uint32_t bindingIndex=0;
             bindingIndex<pipeline->multiBindingCount;++bindingIndex) {
            const auto& binding=pipeline->multiBindings[bindingIndex];
            if (binding.kind==GraphicsResourceKindV1::SampledTexture2D ||
                binding.kind==GraphicsResourceKindV1::SampledTextureCube) {
                ++expectedImages;
                if (validatedImageSlot>=std::size(textures))
                    return FailText("H1.0G: too many sampled images");
                const TextureEntry* image=
                    textures_.Get(graphicsMultiTextures_[validatedImageSlot]);
                const bool expectsCube=
                    binding.kind==GraphicsResourceKindV1::SampledTextureCube;
                if (!image || !image->view || !image->sampled ||
                    (image->depthStencil && expectsCube) ||
                    image->state!=TextureState::ShaderRead ||
                    image->cube!=expectsCube)
                    return FailText(
                        "H0.2C.3B.2: missing typed sampled image before draw");
                textures[validatedImageSlot++]=image;
            } else if (binding.kind==GraphicsResourceKindV1::UniformBuffer) {
                ++uniformCount;
                const BufferEntry* uniform=
                    buffers_.Get(graphicsMultiUniforms_[binding.binding]);
                if (!uniform || !uniform->buffer ||
                    !(uniform->usage &
                      static_cast<std::uint16_t>(BufferUsage::Uniform)) ||
                    uniform->residency!=MemoryResidency::HostVisible ||
                    uniform->sizeBytes<256 || uniform->sizeBytes>16384 ||
                    (uniform->sizeBytes & 255u))
                    return FailText(
                        "H1.0G: missing valid aligned uniform buffer before draw");
                uniforms[binding.binding]=uniform;
            } else if(binding.kind==GraphicsResourceKindV1::ReadOnlyStorageBuffer){
                const auto* e=buffers_.Get(graphicsMultiUniforms_[binding.binding]);
                const auto usage=static_cast<std::uint16_t>(BufferUsage::StorageReadOnly)|static_cast<std::uint16_t>(BufferUsage::Storage);
                if(!e||!(e->usage&usage)||e->residency!=MemoryResidency::DeviceLocal||
                    e->state!=BufferState::FragmentStorageRead||!e->sizeBytes||(e->sizeBytes&3u)||e->sizeBytes>64u*1024u*1024u)
                    return FailText("GraphicsStorage: missing valid fragment SRV");
                uniforms[binding.binding]=e;++storageCount;
            } else {
                return FailText("H1.0G: unsupported multi-resource binding kind");
            }
        }
        if (validatedImageSlot!=expectedImages ||
            validatedImageSlot>7u ||
            (uniformCount<1u&&storageCount!=2u&&
              !IsGraphicsGeometryResolveLayoutV1(GraphicsResourceLayoutV1{1,pipeline->multiBindings.data(),pipeline->multiBindingCount})) ||
            uniformCount>3u)
            return FailText(
                "H3.2: expected zero-five images and one-two uniforms");

        ++materialSnapshotStats_.requests;
        const std::uint32_t slot=encoderSlot_;
        const MaterialSnapshotKeyV1 key{boundPipeline_,graphicsMultiTextures_,graphicsMultiUniforms_};
        if(const auto* cached=materialSnapshotReuse_?materialSnapshotCache_.Find(key,materialSnapshotMulti_):nullptr){
            vkCmdBindDescriptorSets_(commandBuffers_[slot],VK_PIPELINE_BIND_POINT_GRAPHICS,
                pipeline->layout,0,1,cached,0,nullptr);
            ++materialSnapshotStats_.descriptorSetOrTableBinds;
            ++materialSnapshotStats_.hits;return true;
        }
        if (pipeline->sampledEpoch[slot]!=descriptorFrameEpoch_[slot]) {
            pipeline->sampledEpoch[slot]=descriptorFrameEpoch_[slot];
            pipeline->sampledCursor[slot]=0;
        }
        auto& sets=pipeline->sampledSets[slot];
        if (pipeline->sampledCursor[slot]>=sets.size() &&
            !GrowSampledGraphicsDescriptorSnapshots(*pipeline,slot))
            return false;
        const VkDescriptorSet set=sets[pipeline->sampledCursor[slot]++];

        std::array<VkDescriptorImageInfo,7> imageInfos{};
        std::array<VkDescriptorBufferInfo,16> bufferInfos{};
        std::array<VkWriteDescriptorSet,16> writes{};
        std::uint32_t imageSlot=0;
        for (std::uint32_t i=0;i<pipeline->multiBindingCount;++i) {
            const auto& binding=pipeline->multiBindings[i];
            auto& write=writes[i];
            write={VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            write.dstSet=set;
            write.dstBinding=binding.binding;
            write.descriptorCount=1;
            if (binding.kind==GraphicsResourceKindV1::UniformBuffer) {
                auto& info=bufferInfos[i];
                info.buffer=uniforms[binding.binding]->buffer;
                info.offset=0;
                info.range=uniforms[binding.binding]->sizeBytes;
                write.descriptorType=VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
                write.pBufferInfo=&info;
            } else if(binding.kind==GraphicsResourceKindV1::ReadOnlyStorageBuffer){
                auto& info=bufferInfos[i];const auto* e=uniforms[binding.binding];
                info.buffer=e->buffer;info.offset=e->slabOffset;info.range=e->sizeBytes;
                write.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;write.pBufferInfo=&info;
            } else {
                if (!pipeline->multiSamplers[i])
                    return FailText(
                        "H1.0B.5: sampled binding has no pipeline sampler");
                auto& img=imageInfos[imageSlot];
                img.sampler=pipeline->multiSamplers[i];
                img.imageView=textures[imageSlot]->view;
                img.imageLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
                ++imageSlot;
                write.descriptorType=
                    VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                write.pImageInfo=&img;
            }
        }
        vkUpdateDescriptorSets_(
            device_,pipeline->multiBindingCount,writes.data(),0,nullptr);
        ++materialSnapshotStats_.builds;
        materialSnapshotStats_.descriptorsWritten+=pipeline->multiBindingCount;
        if(materialSnapshotReuse_){
            materialSnapshotCache_.Store(key,set,materialSnapshotMulti_);
        }
        vkCmdBindDescriptorSets_(
            commandBuffers_[slot],VK_PIPELINE_BIND_POINT_GRAPHICS,
            pipeline->layout,0,1,&set,0,nullptr);
        ++materialSnapshotStats_.descriptorSetOrTableBinds;
        return true;
    }

    void SetPushConstants(CommandListHandle handle, const void* data, std::uint32_t byteSize) override {
        if (!ValidCommandList(handle) || skipFrame_) return;
        if (!data || byteSize != 64) { lastError_ = "SetPushConstants: expected 64 bytes (16 floats)"; return; }
        const PipelineEntry* bound = pipelines_.Get(boundPipeline_);
        if (!bound) { lastError_ = "SetPushConstants: no pipeline bound"; return; }
        vkCmdPushConstants_(commandBuffers_[encoderSlot_], bound->layout, VK_SHADER_STAGE_VERTEX_BIT,
                            0, byteSize, data);
    }

    bool SetDirectionalLightingV1(CommandListHandle handle, const void* data,
                                  std::uint32_t byteSize) override {
        if (!ValidCommandList(handle) || skipFrame_ || !data || byteSize != 64) {
            lastError_ = "SetDirectionalLightingV1: invalid encoder, frame, or size";
            return false;
        }
        const PipelineEntry* bound = pipelines_.Get(boundPipeline_);
        if (!bound || !bound->directionalLightingV1) {
            lastError_ = "SetDirectionalLightingV1: lit graphics pipeline not bound";
            return false;
        }
        vkCmdPushConstants_(commandBuffers_[encoderSlot_], bound->layout,
                            VK_SHADER_STAGE_FRAGMENT_BIT, 64, 64, data);
        return true;
    }

    void BindVertexBuffer(CommandListHandle handle, BufferHandle buffer, std::uint32_t stride) override {
        if (!ValidCommandList(handle) || skipFrame_) return;
        (void)stride; // stride is fixed by the pipeline vertex-input state in v1
        const BufferEntry* entry = buffers_.Get(buffer);
        if (!entry) { lastError_ = "BindVertexBuffer: invalid buffer handle"; return; }
        // 4.1: slab-backed buffers bind at their sub-allocation offset.
        const VkDeviceSize offset = entry->slab >= 0
                                        ? static_cast<VkDeviceSize>(entry->slabOffset)
                                        : static_cast<VkDeviceSize>(0);
        vkCmdBindVertexBuffers_(commandBuffers_[encoderSlot_], 0, 1, &entry->buffer, &offset);
    }

    bool SupportsVertexIndexBufferRangesV1() const noexcept override {return true;}
    bool BindVertexBufferRangeV1(CommandListHandle handle,BufferHandle buffer,std::uint64_t offset,
                                 std::uint64_t bytes,std::uint32_t stride) override {
        const auto* entry=buffers_.Get(buffer);
        if(!ValidCommandList(handle)||skipFrame_||!entry||!stride||!bytes||bytes%stride||(offset&3u)||
           !(entry->usage&static_cast<std::uint16_t>(BufferUsage::Vertex))||
           offset>entry->sizeBytes||bytes>entry->sizeBytes-offset)
            return FailText("BindVertexBufferRangeV1: invalid range or usage");
        const VkDeviceSize physical=(entry->slab>=0?entry->slabOffset:0)+offset;
        vkCmdBindVertexBuffers_(commandBuffers_[encoderSlot_],0,1,&entry->buffer,&physical);return true;
    }
    bool BindIndexBufferRangeV1(CommandListHandle handle,BufferHandle buffer,std::uint64_t offset,std::uint64_t bytes) override {
        const auto* entry=buffers_.Get(buffer);
        if(!ValidCommandList(handle)||skipFrame_||!entry||!bytes||(offset&3u)||(bytes&3u)||
           !(entry->usage&static_cast<std::uint16_t>(BufferUsage::Index))||
           offset>entry->sizeBytes||bytes>entry->sizeBytes-offset)
            return FailText("BindIndexBufferRangeV1: invalid range or usage");
        const VkDeviceSize physical=(entry->slab>=0?entry->slabOffset:0)+offset;
        vkCmdBindIndexBuffer_(commandBuffers_[encoderSlot_],entry->buffer,physical,VK_INDEX_TYPE_UINT32);return true;
    }
    bool SetNormalMatrixV1(CommandListHandle handle, const void* data,
                           std::uint32_t byteSize) override {
        if (!ValidCommandList(handle) || skipFrame_ || !data || byteSize != 48) {
            lastError_ = "SetNormalMatrixV1: invalid encoder or size";
            return false;
        }
        const PipelineEntry* bound = pipelines_.Get(boundPipeline_);
        if (!bound || !bound->normalMatrixV1 || bound->tangentFrameV1) {
            lastError_ = "SetNormalMatrixV1: 48-byte normal-only pipeline not bound";
            return false;
        }
        vkCmdPushConstants_(commandBuffers_[encoderSlot_], bound->layout,
                            VK_SHADER_STAGE_VERTEX_BIT, 128, 48, data);
        return true;
    }

    bool SetTangentFrameV1(CommandListHandle handle, const void* data,
                           std::uint32_t byteSize) override {
        if (!ValidCommandList(handle) || skipFrame_ || !data || byteSize != 96) {
            lastError_ = "SetTangentFrameV1: invalid encoder or size";
            return false;
        }
        const PipelineEntry* bound = pipelines_.Get(boundPipeline_);
        if (!bound || !bound->tangentFrameV1) {
            lastError_ = "SetTangentFrameV1: 96-byte tangent-frame pipeline not bound";
            return false;
        }
        vkCmdPushConstants_(commandBuffers_[encoderSlot_], bound->layout,
                            VK_SHADER_STAGE_VERTEX_BIT, 128, 96, data);
        return true;
    }

    bool SetMaterialV1(CommandListHandle handle, const void* data,
                       std::uint32_t byteSize) override {
        if (!ValidCommandList(handle) || skipFrame_ || !data || byteSize != 32) {
            lastError_ = "SetMaterialV1: invalid encoder or size";
            return false;
        }
        const PipelineEntry* bound = pipelines_.Get(boundPipeline_);
        if (!bound || !bound->materialV1) {
            lastError_ = "SetMaterialV1: material pipeline not bound";
            return false;
        }
        vkCmdPushConstants_(commandBuffers_[encoderSlot_], bound->layout,
                            VK_SHADER_STAGE_FRAGMENT_BIT, 176, 32, data);
        return true;
    }

    bool SupportsMaterialVertexBufferRangesV1() const noexcept override {return true;}
    bool BindMaterialSidecarRange(CommandListHandle handle,BufferHandle buffer,
        std::uint64_t offset,std::uint64_t bytes,std::uint32_t stride,
        std::uint32_t slot,std::uint32_t expected) {
        const auto* pipeline=pipelines_.Get(boundPipeline_);
        const bool declared=pipeline&&(slot==2u?pipeline->normalStreamV1:
            slot==3u?pipeline->texcoordStreamV1:pipeline->tangentStreamV1);
        const auto* entry=buffers_.Get(buffer);
        if(!ValidCommandList(handle)||skipFrame_||!renderingActive_||!declared||
           stride!=expected||!entry||!bytes||bytes%stride||(offset&3u)||
           !(entry->usage&static_cast<std::uint16_t>(BufferUsage::Vertex))||
           offset>entry->sizeBytes||bytes>entry->sizeBytes-offset)
            return FailText("BindMaterialSidecarRange: invalid material stream range");
        // Like slot-0 ranges, this validates the logical span on the host;
        // vkCmdBindVertexBuffers binds its physical start, not a byte limit.
        const VkDeviceSize physical=(entry->slab>=0?entry->slabOffset:0)+offset;
        vkCmdBindVertexBuffers_(commandBuffers_[encoderSlot_],slot,1,&entry->buffer,&physical);
        return true;
    }
    bool BindNormalBufferRangeV1(CommandListHandle h,BufferHandle b,std::uint64_t o,std::uint64_t n,std::uint32_t s) override {
        return BindMaterialSidecarRange(h,b,o,n,s,2u,12u);
    }
    bool BindTexcoordBufferRangeV1(CommandListHandle h,BufferHandle b,std::uint64_t o,std::uint64_t n,std::uint32_t s) override {
        if(!BindMaterialSidecarRange(h,b,o,n,s,3u,8u))return false;
        graphicsTexcoordReady_=true;return true;
    }
    bool BindTangentBufferRangeV1(CommandListHandle h,BufferHandle b,std::uint64_t o,std::uint64_t n,std::uint32_t s) override {
        if(!BindMaterialSidecarRange(h,b,o,n,s,4u,16u))return false;
        graphicsTangentReady_=true;return true;
    }

    bool BindNormalBuffer(CommandListHandle handle, BufferHandle buffer,
                          std::uint32_t stride) override {
        if (!ValidCommandList(handle) || skipFrame_ || stride != 12) {
            lastError_ = "BindNormalBuffer: invalid encoder or float3 stride";
            return false;
        }
        const PipelineEntry* bound = pipelines_.Get(boundPipeline_);
        if (!bound || !bound->normalStreamV1) {
            lastError_ = "BindNormalBuffer: opt-in normal-stream pipeline not bound";
            return false;
        }
        const BufferEntry* entry = buffers_.Get(buffer);
        if (!entry || entry->sizeBytes < 12) {
            lastError_ = "BindNormalBuffer: invalid normal buffer";
            return false;
        }
        const VkDeviceSize offset = entry->slab >= 0
            ? static_cast<VkDeviceSize>(entry->slabOffset)
            : static_cast<VkDeviceSize>(0);
        vkCmdBindVertexBuffers_(commandBuffers_[encoderSlot_], 2, 1, &entry->buffer, &offset);
        return true;
    }

    bool BindTexcoordBufferV1(CommandListHandle handle, BufferHandle buffer,
                              std::uint32_t stride) override {
        if (!ValidCommandList(handle) || skipFrame_ || !renderingActive_ ||
            stride != 8)
            return FailText("BindTexcoordBufferV1: requires active graphics encoder and float2 UV");
        const PipelineEntry* pipeline=pipelines_.Get(boundPipeline_);
        if (!pipeline || !pipeline->texcoordStreamV1)
            return FailText("BindTexcoordBufferV1: UV0 layout not declared");
        const BufferEntry* entry=buffers_.Get(buffer);
        if (!entry || entry->sizeBytes<8 ||
            (entry->usage & static_cast<std::uint16_t>(BufferUsage::Vertex))==0)
            return FailText("BindTexcoordBufferV1: invalid vertex UV0 buffer");
        const VkDeviceSize offset=entry->slab>=0
            ? static_cast<VkDeviceSize>(entry->slabOffset) : 0;
        vkCmdBindVertexBuffers_(commandBuffers_[encoderSlot_],3,1,&entry->buffer,&offset);
        graphicsTexcoordReady_ = true;
        return true;
    }

    bool BindTangentBufferV1(CommandListHandle handle, BufferHandle buffer,
                             std::uint32_t stride) override {
        if (!ValidCommandList(handle) || skipFrame_ || !renderingActive_ ||
            stride != 16)
            return FailText(
                "BindTangentBufferV1: requires active graphics encoder and float4 tangent");
        const PipelineEntry* pipeline=pipelines_.Get(boundPipeline_);
        if (!pipeline || !pipeline->tangentStreamV1)
            return FailText("BindTangentBufferV1: tangent layout not declared");
        const BufferEntry* entry=buffers_.Get(buffer);
        if (!entry || entry->sizeBytes<16 ||
            (entry->usage & static_cast<std::uint16_t>(BufferUsage::Vertex))==0)
            return FailText("BindTangentBufferV1: invalid vertex tangent buffer");
        const VkDeviceSize offset=entry->slab>=0
            ? static_cast<VkDeviceSize>(entry->slabOffset) : 0;
        vkCmdBindVertexBuffers_(commandBuffers_[encoderSlot_],4,1,&entry->buffer,&offset);
        graphicsTangentReady_ = true;
        return true;
    }

    void BindIndexBuffer(CommandListHandle handle, BufferHandle buffer) override {
        if (!ValidCommandList(handle) || skipFrame_) return;
        const BufferEntry* entry = buffers_.Get(buffer);
        if (!entry) { lastError_ = "BindIndexBuffer: invalid buffer handle"; return; }
        const VkDeviceSize offset = entry->slab >= 0
                                        ? static_cast<VkDeviceSize>(entry->slabOffset)
                                        : static_cast<VkDeviceSize>(0);
        vkCmdBindIndexBuffer_(commandBuffers_[encoderSlot_], entry->buffer, offset, VK_INDEX_TYPE_UINT32);
    }

    bool DrawIndexedRangeV1(CommandListHandle handle,BufferHandle buffer,
                            std::uint32_t first,std::uint32_t count) override {
        if(!ValidCommandList(handle)||!encoderOpen_||skipFrame_||!renderingActive_||
           !count||first%3||count%3)return FailText("DrawIndexedRangeV1: invalid pass or triangle range");
        const auto* entry=buffers_.Get(buffer);
        if(!entry||!(entry->usage&static_cast<std::uint16_t>(BufferUsage::Index))||
           std::uint64_t(first)+count>entry->sizeBytes/4)
            return FailText("DrawIndexedRangeV1: invalid index buffer/range");
        const auto* pipeline=pipelines_.Get(boundPipeline_);
        if(!pipeline||(pipeline->texcoordStreamV1&&!graphicsTexcoordReady_)||
           (pipeline->tangentStreamV1&&!graphicsTangentReady_))return FailText("DrawIndexedRangeV1: missing pipeline/stream");
        if(pipeline->textureLightLayoutV1&&!CommitGraphicsMultiResourceSnapshot())return false;
        BindIndexBuffer(handle,buffer);
        vkCmdDrawIndexed_(commandBuffers_[encoderSlot_],count,1,first,0,0);return true;
    }

    void DrawIndexed(CommandListHandle handle, std::uint32_t indexCount) override {
        if (!ValidCommandList(handle) || skipFrame_) return;
        const PipelineEntry* pipeline = pipelines_.Get(boundPipeline_);
        if(mrtActive_&&!pipeline){FailText("DrawIndexed: missing MRT pipeline");return;}
        if (pipeline && pipeline->texcoordStreamV1 && !graphicsTexcoordReady_) {
            FailText("DrawIndexed: UV0 stream required before draw");
            return;
        }
        if (pipeline && pipeline->tangentStreamV1 && !graphicsTangentReady_) {
            FailText("DrawIndexed: tangent stream required before draw");
            return;
        }
        if (pipeline && pipeline->textureLightLayoutV1 &&
            !CommitGraphicsMultiResourceSnapshot()) return;
        vkCmdDrawIndexed_(commandBuffers_[encoderSlot_], indexCount, 1, 0, 0, 0);
    }

    void BindInstanceBuffer(CommandListHandle handle, BufferHandle buffer,
                            std::uint32_t stride) override {
        if (!ValidCommandList(handle) || skipFrame_) return;
        (void)stride;
        if (!buffer) return;
        const BufferEntry* entry = buffers_.Get(buffer);
        if (!entry) { lastError_ = "BindInstanceBuffer: invalid buffer handle"; return; }
        const VkDeviceSize offset = entry->slab >= 0
                                        ? static_cast<VkDeviceSize>(entry->slabOffset)
                                        : static_cast<VkDeviceSize>(0);
        vkCmdBindVertexBuffers_(commandBuffers_[encoderSlot_], 1, 1, &entry->buffer, &offset);
    }

    void DrawIndexedInstanced(CommandListHandle handle, std::uint32_t indexCount,
                              std::uint32_t instanceCount,
                              std::uint32_t firstInstance = 0) override {
        if (!ValidCommandList(handle) || skipFrame_ || !instanceCount) return;
        if(mrtActive_){FailText("DrawIndexedInstanced: MRT V1 unsupported");return;}
        const PipelineEntry* pipeline = pipelines_.Get(boundPipeline_);
        if (pipeline && pipeline->textureLightLayoutV1 &&
            !CommitGraphicsMultiResourceSnapshot()) return;
        vkCmdDrawIndexed_(commandBuffers_[encoderSlot_], indexCount, instanceCount, 0, 0, firstInstance);
    }

    void EndRenderPass(CommandListHandle handle) override {
        if (!ValidCommandList(handle) || skipFrame_) return;
        if (!renderingActive_) { lastError_ = "EndRenderPass: no active render pass"; return; }
        vkCmdEndRendering_(commandBuffers_[encoderSlot_]);
        if (renderingOffscreen_) { if(mrtActive_)boundPipeline_={};mrtActive_=false; renderingOffscreen_ = false; renderingActive_ = false; return; }
        if (!swapChainPopulated_) { lastError_ = "EndRenderPass: no swap chain"; return; }
        SwapChainEntry& swap = swapChainObjects_;
        VkImageMemoryBarrier toPresent{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        toPresent.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        toPresent.dstAccessMask = 0;
        toPresent.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        toPresent.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        toPresent.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toPresent.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toPresent.image = swap.images[acquiredImage_];
        toPresent.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier_(commandBuffers_[encoderSlot_], VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                              VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1,
                              &toPresent);
        renderingActive_ = false;
    }

    void EndCommandList(CommandListHandle handle) override {
        if (!ValidCommandList(handle) || !encoderOpen_) return;
        if (vkEndCommandBuffer_(commandBuffers_[encoderSlot_]) != VK_SUCCESS)
            lastError_ = "vkEndCommandBuffer failed";
        else {
            encoderOpen_ = false;
            encoderReadyForSubmit_ = true;
        }
    }

    bool AbortCommandList(CommandListHandle handle) override {
        // Only a never-submitted list can be discarded. The frame fence was
        // proven complete at Begin and has not been reset yet.
        if (!ValidCommandListToken(handle) || submissionFailed_ ||
            (!encoderOpen_ && !encoderReadyForSubmit_))
            return FailText("AbortCommandList: no unsubmitted command list or device recovery required");

        // A WSI acquire owns a swapchain image and an outstanding binary
        // semaphore signal. Only a known unconsumed acquire can be drained;
        // never guess whether a failed or already submitted wait executed.
        const bool acquiredWsi = swapImageAcquired_;
        if (acquiredWsi != acquireWaitPending_ ||
            (acquiredWsi && (!swapChainPopulated_ || !imageAvailable_[encoderSlot_]))) {
            submissionFailed_ = true;
            return FailText("AbortCommandList: inconsistent WSI acquire state; device recovery required");
        }

        // Preserve the queued upload order: copies recorded at Begin must be
        // replayed *before* copies queued while the abandoned list was open.
        // Reserve before resetting so allocation failure cannot lose ownership
        // of a queued staging span or overflow upload.
        if (recordedCopies_.size() > pendingCopies_.max_size() - pendingCopies_.size() ||
            recordedOverflowUploads_.size() > pendingOverflowUploads_.max_size() - pendingOverflowUploads_.size()) {
            submissionFailed_ = true;
            return FailText("AbortCommandList: upload requeue overflow; device recovery required");
        }
        try {
            pendingCopies_.reserve(pendingCopies_.size() + recordedCopies_.size());
            pendingOverflowUploads_.reserve(pendingOverflowUploads_.size() + recordedOverflowUploads_.size());
        } catch (...) {
            submissionFailed_ = true;
            return FailText("AbortCommandList: upload requeue allocation failed; device recovery required");
        }
        if (vkResetCommandBuffer_(commandBuffers_[encoderSlot_], 0) != VK_SUCCESS) {
            submissionFailed_ = true;
            return FailText("AbortCommandList: vkResetCommandBuffer failed; device recovery required");
        }

        // Generation-checked handles avoid restoring stale state into a
        // destroyed/reused texture or buffer slot. Repeated transitions are
        // undone in reverse order.
        for (auto it = textureStateUndo_.rbegin(); it != textureStateUndo_.rend(); ++it)
            if (auto* entry = textures_.Get(it->handle)) {
                entry->state = it->state;
                entry->laidOut = it->laidOut;
            }
        for (auto it = bufferStateUndo_.rbegin(); it != bufferStateUndo_.rend(); ++it)
            if (auto* entry = buffers_.Get(it->handle)) entry->state = it->state;
        textureStateUndo_.clear();
        bufferStateUndo_.clear();
        pendingCopies_.insert(pendingCopies_.begin(), recordedCopies_.begin(), recordedCopies_.end());
        recordedCopies_.clear();
        pendingOverflowUploads_.insert(pendingOverflowUploads_.begin(),
            recordedOverflowUploads_.begin(), recordedOverflowUploads_.end());
        recordedOverflowUploads_.clear();
        // No abandoned work submitted: do not advance serials, reset fences,
        // tag staging or retired ranges, or publish writes/timestamp queries.
        pendingBufferWrites_.clear();
        timestampRecorded_[encoderSlot_].fill(false);
        timestampRecording_[encoderSlot_].fill(false);

        encoderOpen_ = false;
        encoderReadyForSubmit_ = false;
        renderingActive_ = false;
        renderingOffscreen_ = false;
        mrtActive_ = false;
        mrtCount_ = 0;
        boundPipeline_ = {};
        activeComputePipeline_ = {};
        graphicsTexcoordReady_ = false;
        graphicsTangentReady_ = false;
        graphicsMultiTextures_ = {};
        graphicsMultiUniforms_ = {};
        materialSnapshotCache_.Clear();
        skipFrame_ = false;
        if (acquiredWsi) {
            // The abandoned commands never executed. Consume only the
            // acquire semaphore with a zero-command wait, then prove device
            // idle and replace the old swapchain (which owns the acquired
            // image). No partial render/present, frame serial, staging or
            // retirement fence is associated with this wait.
            const VkPipelineStageFlags stage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
            VkSubmitInfo drain{VK_STRUCTURE_TYPE_SUBMIT_INFO};
            drain.waitSemaphoreCount = 1;
            drain.pWaitSemaphores = &imageAvailable_[encoderSlot_];
            drain.pWaitDstStageMask = &stage;
            // Once attempted, consumption is no longer known until idle.
            // On failure poison the device; never retry the semaphore wait.
            acquireWaitPending_ = false;
            if (vkQueueSubmit_(queue_, 1, &drain, VK_NULL_HANDLE) != VK_SUCCESS) {
                submissionFailed_ = true;
                return FailText("AbortCommandList: WSI acquire drain failed; device recovery required");
            }
            try {
                if (!DestroySwapChainObjects() || !CreateSwapChainObjects(width_, height_)) {
                    submissionFailed_ = true;
                    lastError_ = "AbortCommandList: WSI recovery failed: " + lastError_;
                    return false;
                }
            } catch (...) {
                submissionFailed_ = true;
                return FailText("AbortCommandList: WSI recreation failed; device recovery required");
            }
        }
        return true;
    }

    // --- IDevice: submission & synchronization -------------------------------
    std::uint64_t Submit(CommandListHandle handle) override {
        std::lock_guard lock(submissionMutex_);
        if (!ValidCommandListToken(handle) || encoderOpen_ || !encoderReadyForSubmit_ || submissionFailed_) {
            lastError_ = "Submit: no closed, unsubmitted command list";
            return 0;
        }
        if (swapImageAcquired_ != acquireWaitPending_) {
            submissionFailed_ = true;
            lastError_ = "Submit: inconsistent WSI acquire; device recovery required";
            return 0;
        }
        if(submittedFrames_==UINT64_MAX){lastError_="Submit: serial exhausted";return 0;}
        const std::uint64_t fenceValue = submittedFrames_ + 1;
        VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSubmitInfo info{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        if (swapImageAcquired_) {
            info.waitSemaphoreCount = 1;
            info.pWaitSemaphores = &imageAvailable_[encoderSlot_];
            info.pWaitDstStageMask = &waitStage;
            info.signalSemaphoreCount = 1;
            info.pSignalSemaphores = &swapChainObjects_.renderDone[acquiredImage_];
        }
        // Timeline and WSI binary semaphores share one native submission.
        // Values for binary semaphores are ignored but their array counts
        // must still match VkSubmitInfo when timeline values are present.
        VkTimelineSemaphoreSubmitInfo timeline{VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO};
        std::array<VkSemaphore,2> signals{};
        std::array<std::uint64_t,2> signalValues{};
        const std::uint64_t binaryWaitValue=0;
        if(submissionTimeline_){
            if(info.signalSemaphoreCount)signals[0]=*info.pSignalSemaphores;
            signals[info.signalSemaphoreCount]=submissionTimeline_;
            signalValues[info.signalSemaphoreCount]=fenceValue;
            ++info.signalSemaphoreCount;
            info.pSignalSemaphores=signals.data();
            timeline.signalSemaphoreValueCount=info.signalSemaphoreCount;
            timeline.pSignalSemaphoreValues=signalValues.data();
            timeline.waitSemaphoreValueCount=info.waitSemaphoreCount;
            timeline.pWaitSemaphoreValues=info.waitSemaphoreCount?&binaryWaitValue:nullptr;
            info.pNext=&timeline;
        }
        // Offscreen-only or out-of-date acquisition: submit the recorded
        // work without waiting on an unsignaled WSI semaphore. Keep skipFrame_
        // until Present consumes it; preserve resource transitions and copies.
        info.commandBufferCount = 1;
        info.pCommandBuffers = &commandBuffers_[encoderSlot_];
        // Only reset a fence when a closed, previously unsubmitted command
        // buffer is ready to be submitted. A failed reset or queue submit
        // cannot be treated as a reusable slot or a proven completion.
        encoderReadyForSubmit_ = false;
        if (vkResetFences_(device_, 1, &inFlight_[encoderSlot_]) != VK_SUCCESS) {
            submissionFailed_ = true;
            lastError_ = "vkResetFences before submit failed; device recovery required";
            return 0;
        }
        // A failed native submission does not prove whether an attempted
        // semaphore wait executed. Only the successful path may present;
        // neither Abort nor a later Begin may repeat this wait on failure.
        acquireWaitPending_ = false;
        // Test the exact post-reset failure branch without submitting any work
        // to the native queue. Limit the seam to offscreen command lists so it
        // cannot leave an actual acquired semaphore/image outstanding.
        char failedSubmitTest[2]{};
        const bool simulateSubmitFailure = !swapImageAcquired_ && !injectedSubmitFailureConsumed_ &&
            GetEnvironmentVariableA("BLACK_ENGINE_TEST_VK_SUBMIT_FAILURE_ONCE", failedSubmitTest, 2) == 1 &&
            failedSubmitTest[0] == '1';
        injectedSubmitFailureConsumed_ |= simulateSubmitFailure;
        const VkResult submitted = simulateSubmitFailure ? VK_ERROR_INITIALIZATION_FAILED :
            vkQueueSubmit_(queue_, 1, &info, inFlight_[encoderSlot_]);
        if (submitted != VK_SUCCESS) {
            submissionFailed_ = true;
            lastError_ = "vkQueueSubmit failed; device recovery required";
            return 0;
        }

        submittedFrames_ = fenceValue;
        lastSubmitted_[encoderSlot_] = fenceValue;
        for (BufferHandle written : pendingBufferWrites_)
            if (BufferEntry* buffer = buffers_.Get(written)) buffer->lastWriteFence = fenceValue;
        pendingBufferWrites_.clear();
        const bool hasTimestamps = std::any_of(
            timestampRecorded_[encoderSlot_].begin(),
            timestampRecorded_[encoderSlot_].end(), [](bool recorded) { return recorded; });
        if (hasTimestamps) gpuTimestampFenceValues_[encoderSlot_] = fenceValue;
        // 4.1: staging spans recorded into this buffer and arena ranges freed
        // since the last submit become reusable once this frame completes
        // (consumed via the conservative CompletedValue() rule).
        for(auto& slab:recordedOverflowUploads_){
            if(slab.mapped)vkUnmapMemory_(device_,slab.object.memory);
            slab.mapped=nullptr;
            retired_.Retire(std::move(slab.object));
        }
        recordedOverflowUploads_.clear();
        // Copies queued after Begin can still reference staging ranges and
        // retired destinations. Conservatively hold all untagged ranges until
        // a successful submission has drained pending copies.
        if (pendingCopies_.empty()) {
            for (StagingSpan& span : stagingSpans_)
                if (!span.tag) span.tag = fenceValue;
            for (ArenaSlab& slab : arenaSlabs_)
                slab.ranges.TagPending(fenceValue);
            retired_.TagPendingWith(fenceValue);
        }
        recordedCopies_.clear();
        textureStateUndo_.clear();
        bufferStateUndo_.clear();
        return fenceValue;
    }

    std::uint64_t Signal() override {
        std::lock_guard lock(submissionMutex_);
        if (submissionFailed_) {
            lastError_ = "Signal: device recovery required";
            return 0;
        }
        if (!device_ || !queue_ || !vkCreateFence_ || !vkQueueSubmit_) {
            lastError_ = "Signal: Vulkan device/queue unavailable";
            return 0;
        }
        if(submittedFrames_==UINT64_MAX){lastError_="Signal: serial exhausted";return 0;}
        if(submissionTimeline_){
            const std::uint64_t value=submittedFrames_+1;
            VkTimelineSemaphoreSubmitInfo timeline{VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO};
            timeline.signalSemaphoreValueCount=1;
            timeline.pSignalSemaphoreValues=&value;
            VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
            submit.pNext=&timeline;
            submit.signalSemaphoreCount=1;
            submit.pSignalSemaphores=&submissionTimeline_;
            if(vkQueueSubmit_(queue_,1,&submit,VK_NULL_HANDLE)!=VK_SUCCESS){
                submissionFailed_=true;
                lastError_="Signal: timeline queue submission failed; device recovery required";
                return 0;
            }
            submittedFrames_=value;
            ++timelineSignals_;
            return value;
        }
        VkFenceCreateInfo fenceInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        VkFence fence = VK_NULL_HANDLE;
        if (vkCreateFence_(device_, &fenceInfo, nullptr, &fence) != VK_SUCCESS) {
            lastError_ = "Signal: vkCreateFence failed";
            return 0;
        }
        // An empty queue submission is ordered after all earlier work on this queue.
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        // Track the fence before attempting native submission. A failed submit
        // is not proof that the fence is unused; keep it until teardown.
        try { signalFences_.push_back({0, fence}); }
        catch (...) {
            vkDestroyFence_(device_, fence, nullptr);
            lastError_ = "Signal: fence tracking allocation failed";
            return 0;
        }
        if (vkQueueSubmit_(queue_, 1, &submit, fence) != VK_SUCCESS) {
            submissionFailed_ = true;
            lastError_ = "Signal: empty vkQueueSubmit failed; device recovery required";
            return 0;
        }
        const std::uint64_t value = submittedFrames_ + 1;
        submittedFrames_ = value;
        signalFences_.back().value = value;
        ++legacySignalFences_;
        return value;
    }

    std::uint64_t CompletedValue() const override {
        std::lock_guard lock(submissionMutex_);
        if(submissionTimeline_){
            std::uint64_t value=0;
            if(vkGetSemaphoreCounterValue_(device_,submissionTimeline_,&value)==VK_SUCCESS &&
               value<=submittedFrames_)completedValue_=(std::max)(completedValue_,value);
            return completedValue_;
        }
        if (!vkGetFenceStatus_ || !device_) return completedValue_;
        for (std::uint32_t i = 0; i < kFramesInFlight; ++i) {
            if (lastSubmitted_[i] && vkGetFenceStatus_(device_, inFlight_[i]) == VK_SUCCESS)
                completedValue_ = (std::max)(completedValue_, lastSubmitted_[i]);
        }
        for (auto it = signalFences_.begin(); it != signalFences_.end();) {
            if (it->value && vkGetFenceStatus_(device_, it->fence) == VK_SUCCESS) {
                completedValue_ = (std::max)(completedValue_, it->value);
                vkDestroyFence_(device_, it->fence, nullptr);
                it = signalFences_.erase(it);
            } else {
                ++it;
            }
        }
        return completedValue_;
    }

    bool WaitForValue(std::uint64_t fenceValue) override {
        std::lock_guard lock(submissionMutex_);
        if (fenceValue == 0 || fenceValue > submittedFrames_) {
            lastError_ = "WaitForValue: unknown or future submission value";
            return false;
        }
        // Test-only deterministic failure seam. The native fence must complete
        // before the injected device-loss-style error is reported, preserving
        // all retirement/reuse safety guarantees.
        const auto finishCompletedWait = [this]() {
            if (!injectedDeviceLossConsumed_) {
                char value[8]{};
                const DWORD length = GetEnvironmentVariableA(
                    "BLACK_ENGINE_INJECT_DEVICE_LOSS_ONCE", value,
                    static_cast<DWORD>(sizeof(value)));
                if (length == 1u && value[0] == '1') {
                    injectedDeviceLossConsumed_ = true;
                    lastError_ =
                        "WaitForValue: injected Vulkan device loss after fence completion";
                    return false;
                }
            }
            return true;
        };
        char timeoutTest[2]{};
        if (!injectedWaitTimeoutConsumed_ &&
            GetEnvironmentVariableA("BLACK_ENGINE_TEST_GPU_WAIT_TIMEOUT_ONCE", timeoutTest, 2) == 1 &&
            timeoutTest[0] == '1') {
            injectedWaitTimeoutConsumed_ = true;
            return CheckFenceWait(VK_TIMEOUT, "WaitForValue");
        }
        if (CompletedValue() >= fenceValue) return finishCompletedWait();
        if(submissionTimeline_){
            VkSemaphoreWaitInfo wait{VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO};
            wait.semaphoreCount=1;
            wait.pSemaphores=&submissionTimeline_;
            wait.pValues=&fenceValue;
            if(!CheckFenceWait(vkWaitSemaphores_(device_,&wait,kNativeWaitTimeoutNs),"WaitForValue (timeline)"))return false;
            completedValue_=(std::max)(completedValue_,fenceValue);
            return finishCompletedWait();
        }
        for (std::uint32_t i = 0; i < kFramesInFlight; ++i) {
            if (lastSubmitted_[i] == fenceValue) {
                if (!CheckFenceWait(vkWaitForFences_(device_, 1, &inFlight_[i], VK_TRUE, kNativeWaitTimeoutNs),
                                    "WaitForValue")) return false;
                completedValue_ = (std::max)(completedValue_, fenceValue);
                return finishCompletedWait();
            }
        }
        for (auto it = signalFences_.begin(); it != signalFences_.end(); ++it) {
            if (it->value == fenceValue) {
                if (!CheckFenceWait(vkWaitForFences_(device_, 1, &it->fence, VK_TRUE, kNativeWaitTimeoutNs),
                                    "WaitForValue (Signal)")) return false;
                completedValue_ = (std::max)(completedValue_, fenceValue);
                vkDestroyFence_(device_, it->fence, nullptr);
                signalFences_.erase(it);
                return finishCompletedWait();
            }
        }
        lastError_ = "WaitForValue: known value is not tracked and completion was not proven";
        return false;
    }

    // Verification readback (v1.4): the swap chain image sits in
    // PRESENT_SRC_KHR after the frame fence completes and Present has not yet
    // run, so a one-shot TRANSFER pass can legally flip it
    // PRESENT_SRC -> TRANSFER_SRC -> copy -> TRANSFER_SRC -> PRESENT_SRC.
    // Called between Submit(+fence wait) and Present by the test suites.
    bool ReadSwapChainPixels(SwapChainHandle handle, std::uint32_t x, std::uint32_t y,
                             std::uint32_t width, std::uint32_t height,
                             std::vector<std::uint8_t>& outRgba) override {
        if (!initialized_ || submissionFailed_ || handle != swapChainHandle_)
            return FailText("ReadSwapChainPixels: invalid swap chain or device recovery required");
        if (!swapChainPopulated_ || !swapImageAcquired_ || skipFrame_ ||
            acquiredImage_ >= swapChainObjects_.imageCount)
            return FailText("ReadSwapChainPixels: requires an acquired image before Present");
        if (!swapChainObjects_.transferSource)
            return FailText("ReadSwapChainPixels: surface does not support transfer-source usage");
        if (!width || !height || x > width_ || y > height_ ||
            width > width_-x || height > height_-y)
            return FailText("ReadSwapChainPixels: invalid region");
        if (encoderOpen_ || encoderReadyForSubmit_ || acquireWaitPending_ ||
            !lastSubmitted_[encoderSlot_] || CompletedValue() < lastSubmitted_[encoderSlot_])
            return FailText("ReadSwapChainPixels: requires completed frame submission");
        if (vkCmdCopyImageToBuffer_ == nullptr)
            return FailText("ReadSwapChainPixels: vkCmdCopyImageToBuffer unavailable");

        const VkDeviceSize stagingSize = static_cast<VkDeviceSize>(width) * height * 4;
        VkBufferCreateInfo bufferInfo{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bufferInfo.size = stagingSize;
        bufferInfo.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        VkBuffer staging = VK_NULL_HANDLE;
        if (vkCreateBuffer_(device_, &bufferInfo, nullptr, &staging) != VK_SUCCESS)
            return FailText("ReadSwapChainPixels: vkCreateBuffer failed");
        VkMemoryRequirements requirements{};
        vkGetBufferMemoryRequirements_(device_, staging, &requirements);
        VkDeviceMemory memory = VK_NULL_HANDLE;
        if (!AllocateMemory(requirements, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                                VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, memory)) {
            vkDestroyBuffer_(device_, staging, nullptr);
            return FailText("ReadSwapChainPixels: no host-visible memory type");
        }
        if (vkBindBufferMemory_(device_, staging, memory, 0) != VK_SUCCESS) {
            vkDestroyBuffer_(device_, staging, nullptr);
            vkFreeMemory_(device_, memory, nullptr);
            return FailText("ReadSwapChainPixels: vkBindBufferMemory failed");
        }

        VkFenceCreateInfo fenceInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        VkFence fence = VK_NULL_HANDLE;
        if (vkCreateFence_(device_, &fenceInfo, nullptr, &fence) != VK_SUCCESS) {
            vkDestroyBuffer_(device_, staging, nullptr);
            vkFreeMemory_(device_, memory, nullptr);
            return FailText("ReadSwapChainPixels: vkCreateFence failed");
        }

        VkCommandBufferAllocateInfo allocate{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        allocate.commandPool = commandPool_;
        allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocate.commandBufferCount = 1;
        VkCommandBuffer readback = VK_NULL_HANDLE;
        if (vkAllocateCommandBuffers_(device_, &allocate, &readback) != VK_SUCCESS) {
            vkDestroyFence_(device_, fence, nullptr);
            vkDestroyBuffer_(device_, staging, nullptr);
            vkFreeMemory_(device_, memory, nullptr);
            return FailText("ReadSwapChainPixels: vkAllocateCommandBuffers failed");
        }

        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        if (vkBeginCommandBuffer_(readback, &begin) != VK_SUCCESS) {
            vkFreeCommandBuffers_(device_, commandPool_, 1, &readback);
            vkDestroyFence_(device_, fence, nullptr);
            vkDestroyBuffer_(device_, staging, nullptr);
            vkFreeMemory_(device_, memory, nullptr);
            return FailText("ReadSwapChainPixels: vkBeginCommandBuffer failed");
        }

        SwapChainEntry& swap = swapChainObjects_;
        VkImageMemoryBarrier toTransfer{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        toTransfer.srcAccessMask = 0;
        toTransfer.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        toTransfer.oldLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        toTransfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        toTransfer.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toTransfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toTransfer.image = swap.images[acquiredImage_];
        toTransfer.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier_(readback, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                              VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1,
                              &toTransfer);

        VkBufferImageCopy region{};
        region.bufferOffset = 0;
        region.bufferRowLength = 0; // tightly packed rows
        region.bufferImageHeight = 0;
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageOffset = {static_cast<int32_t>(x), static_cast<int32_t>(y), 0};
        region.imageExtent = {width, height, 1};
        vkCmdCopyImageToBuffer_(readback, swap.images[acquiredImage_],
                                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, staging, 1, &region);

        VkImageMemoryBarrier backToPresent = toTransfer;
        backToPresent.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        backToPresent.dstAccessMask = 0;
        backToPresent.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        backToPresent.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        vkCmdPipelineBarrier_(readback, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                              VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1,
                              &backToPresent);
        VkBufferMemoryBarrier hostRead{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
        hostRead.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        hostRead.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        hostRead.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        hostRead.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        hostRead.buffer = staging;
        hostRead.offset = 0;
        hostRead.size = stagingSize;
        vkCmdPipelineBarrier_(readback, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                              0, 0, nullptr, 1, &hostRead, 0, nullptr);
        if (vkEndCommandBuffer_(readback) != VK_SUCCESS) {
            vkFreeCommandBuffers_(device_, commandPool_, 1, &readback);
            vkDestroyFence_(device_, fence, nullptr);
            vkDestroyBuffer_(device_, staging, nullptr);
            vkFreeMemory_(device_, memory, nullptr);
            return FailText("ReadSwapChainPixels: vkEndCommandBuffer failed");
        }

        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &readback;
        // Preserve temporary native ownership across uncertain submit/wait.
        // Recovery must not free a potentially pending command or staging buffer.
        const VkResult submitted = vkQueueSubmit_(queue_, 1, &submit, fence);
        if (submitted != VK_SUCCESS ||
            !CheckFenceWait(vkWaitForFences_(device_, 1, &fence, VK_TRUE, kNativeWaitTimeoutNs),
                            "ReadSwapChainPixels")) {
            submissionFailed_ = true;
            uncertainReadbackFence_ = fence;
            uncertainReadbackBuffer_ = staging;
            uncertainReadbackMemory_ = memory;
            // The command pool retains readback until idle teardown.
            if (submitted != VK_SUCCESS)
                return FailText("ReadSwapChainPixels: queue submission failed; device recovery required");
            lastError_ += "; device recovery required";
            return false;
        }

        void* mapped = nullptr;
        if (vkMapMemory_(device_, memory, 0, stagingSize, 0, &mapped) != VK_SUCCESS) {
            vkFreeCommandBuffers_(device_, commandPool_, 1, &readback);
            vkDestroyFence_(device_, fence, nullptr);
            vkDestroyBuffer_(device_, staging, nullptr);
            vkFreeMemory_(device_, memory, nullptr);
            return FailText("ReadSwapChainPixels: vkMapMemory failed");
        }
        outRgba.assign(static_cast<std::uint8_t*>(mapped),
                       static_cast<std::uint8_t*>(mapped) + stagingSize);
        vkUnmapMemory_(device_, memory);

        vkFreeCommandBuffers_(device_, commandPool_, 1, &readback);
        vkDestroyFence_(device_, fence, nullptr);
        vkDestroyBuffer_(device_, staging, nullptr);
        vkFreeMemory_(device_, memory, nullptr);
        return true;
    }

    // --- IDevice: presentation ----------------------------------------------
    bool FinishOffscreenReplayFrameV1(std::uint64_t serial) override {
        if (!initialized_ || submissionFailed_ || encoderOpen_ || encoderReadyForSubmit_ ||
            swapImageAcquired_ || acquireWaitPending_ || skipFrame_ ||
            !serial || serial != submittedFrames_ || serial != lastSubmitted_[encoderSlot_] ||
            CompletedValue() < serial || currentFrame_ != encoderSlot_)
            return FailText("FinishOffscreenReplayFrameV1: requires completed offscreen frame");
        AdvanceFrame();
        return true;
    }

    bool Present(SwapChainHandle handle) override {
        if (submissionFailed_) return FailText("Present: device recovery required");
        if (!ValidSwap(handle)) return FailText("Present: invalid swap chain");
        if (encoderOpen_ || encoderReadyForSubmit_ || acquireWaitPending_)
            return FailText("Present: requires submitted frame");
        if (skipFrame_) {
            skipFrame_ = false; // acquisition skipped: no swapchain image to present
            AdvanceFrame();
            return true;
        }
        if (!swapChainPopulated_ || !swapImageAcquired_) return FailText("Present: no acquired swap chain image");
        SwapChainEntry& swap = swapChainObjects_;
        VkPresentInfoKHR info{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        info.waitSemaphoreCount = 1;
        info.pWaitSemaphores = &swap.renderDone[acquiredImage_];
        info.swapchainCount = 1;
        info.pSwapchains = &swap.swapChain;
        info.pImageIndices = &acquiredImage_;
        const VkResult presented = vkQueuePresentKHR_(queue_, &info);
        if (presented == VK_ERROR_OUT_OF_DATE_KHR) {
            swapImageAcquired_ = false;
            if (!DestroySwapChainObjects() || !CreateSwapChainObjects(width_, height_)) {
                submissionFailed_ = true;
                return false;
            }
            AdvanceFrame();
            return true;
        }
        if (presented != VK_SUCCESS && presented != VK_SUBOPTIMAL_KHR) {
            // The wait may have been consumed. Never retry a failed present
            // against an image/semaphore with uncertain ownership.
            submissionFailed_ = true;
            return FailText("vkQueuePresentKHR failed; device recovery required");
        }
        swapImageAcquired_ = false;
        AdvanceFrame();
        return true;
    }

private:
    struct BufferEntry {
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        std::uint64_t sizeBytes = 0;
        std::uint16_t usage = 0;
        MemoryResidency residency = MemoryResidency::DeviceLocal;
        BufferState state = BufferState::Undefined;
        std::uint64_t lastWriteFence = 0;
        std::uint8_t* persistentMapped = nullptr;
        // 4.1: device-local sub-allocated slab range (slab < 0 = dedicated,
        // e.g. legacy HostVisible buffers). Destroy frees the range and never
        // retires the shared slab buffer/memory.
        int slab = -1;
        std::uint64_t slabOffset = 0;
        std::uint64_t slabBytes = 0;
    };
    struct TextureEntry {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkFormat format = VK_FORMAT_UNDEFINED;
        std::vector<VkImageView> faceViews;
        bool cube = false;
        std::uint32_t mipLevels = 1;
        bool laidOut = false;
        TextureState state = TextureState::Undefined;
        std::uint32_t width = 0;
        std::uint32_t height = 0;
        bool depthStencil = false;
        bool copySource = false;
        bool copyDestination = false;
        bool sampled = false;
        bool renderTarget = false;
        TextureHeapHandle heap{};
    };
    struct TextureHeapEntry {
        VkDeviceMemory memory = VK_NULL_HANDLE;
        std::uint64_t sizeBytes = 0;
        std::uint64_t alignmentBytes = 0;
        std::uint32_t memoryTypeBits = 0;
        std::uint32_t memoryTypeIndex = UINT32_MAX;
        std::uint32_t liveTextures = 0;
    };
    struct ShaderEntry {
        VkShaderModule module = VK_NULL_HANDLE;
        ShaderStage stage = ShaderStage::Pixel;
        bool planetaryReplayCandidate = false;
        std::uint8_t geometryMrt=0;
        std::uint8_t sceneMaterial=0;
        bool sceneResolve=false;
        std::uint8_t scenePbr=0;
    };
    struct PipelineEntry {
        VkPipeline pipeline = VK_NULL_HANDLE;
        VkPipelineLayout layout = VK_NULL_HANDLE;
        bool mrt=false;
        unsigned mrtCount=0;
        VkFormat mrtFormats[4]{};
        bool directionalLightingV1 = false;
        bool normalStreamV1 = false;
        bool texcoordStreamV1 = false;
        bool tangentStreamV1 = false;
        bool normalMatrixV1 = false;
        bool tangentFrameV1 = false;
        bool materialV1 = false;
        VkDescriptorSetLayout sampledLayout = VK_NULL_HANDLE;
        VkSampler sampledSampler = VK_NULL_HANDLE;
        std::array<VkSampler, 16> multiSamplers{};
        std::uint32_t sampledBinding = UINT32_MAX;
        bool sampledCube = false;
        bool textureLightLayoutV1 = false;
        std::uint32_t multiBindingCount = 0;
        std::array<GraphicsResourceBindingV1, 16> multiBindings{};
        std::vector<VkDescriptorPool> sampledPools;
        std::array<std::vector<VkDescriptorSet>, kFramesInFlight> sampledSets{};
        std::array<std::uint64_t, kFramesInFlight> sampledEpoch{};
        std::array<std::uint32_t, kFramesInFlight> sampledCursor{};
    };
    struct ComputePipelineEntry {
        VkPipeline pipeline = VK_NULL_HANDLE;
        VkPipelineLayout layout = VK_NULL_HANDLE;
        VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
        // Descriptor contents are immutable after a dispatch has recorded a
        // command using the set. Each frame slot owns a growable set vector;
        // the slot is recycled only after its proving fence has completed.
        std::vector<VkDescriptorPool> descriptorPools;
        std::array<std::vector<VkDescriptorSet>, kFramesInFlight>
            descriptorSets;
        std::array<VkDescriptorSet, kFramesInFlight> activeDescriptorSets{};
        std::array<std::uint64_t, kFramesInFlight> descriptorEpoch{};
        std::array<std::uint32_t, kFramesInFlight> descriptorCursor{};
        std::array<bool, kFramesInFlight> descriptorDispatched{};
        std::array<std::vector<std::uint8_t>, kFramesInFlight> bound{};
        std::vector<ComputeStorageBindingDesc> bindings;
    };
    struct SwapChainEntry {
        VkSwapchainKHR swapChain = VK_NULL_HANDLE;
        std::vector<VkImage> images;
        std::vector<VkImageView> views;
        // Present waits outlive submit fences: reuse only on reacquisition of this image.
        std::vector<VkSemaphore> renderDone;
        bool transferSource=false;
        std::vector<VkBool32> firstUse;
        std::uint32_t imageCount = 0;
    };


    bool LoadLibraryProcs() {
        if (!vulkanLibrary_.Open()) return FailText("vulkan-1.dll (Vulkan loader) not found");
        const auto getInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(
            vulkanLibrary_.Symbol<void*>("vkGetInstanceProcAddr"));
        if (!getInstanceProcAddr) return FailText("vkGetInstanceProcAddr missing from loader");
        gipa_ = getInstanceProcAddr;
        vkCreateInstance_ = reinterpret_cast<PFN_vkCreateInstance>(gipa_(nullptr, "vkCreateInstance"));
        vkEnumerateInstanceExtensionProperties_ =
            reinterpret_cast<PFN_vkEnumerateInstanceExtensionProperties>(
                gipa_(nullptr, "vkEnumerateInstanceExtensionProperties"));
        if (!vkCreateInstance_ || !vkEnumerateInstanceExtensionProperties_)
            return FailText("Vulkan loader missing core entry points");
        return true;
    }

    template <typename T>
    T InstanceProc(const char* name) {
        return reinterpret_cast<T>(gipa_(instance_, name));
    }

    template <typename T>
    T DeviceProc(const char* name) {
        return reinterpret_cast<T>(gdpa_(device_, name));
    }

    bool CreateInstance() {
        const char* extensions[] = {"VK_KHR_surface", "VK_KHR_win32_surface"};
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName = "Black Engine";
        app.applicationVersion = 1;
        app.pEngineName = "Black Engine";
        app.engineVersion = 1;
        app.apiVersion = VK_API_VERSION_1_3;
        VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        info.pApplicationInfo = &app;
        info.enabledExtensionCount = 2;
        info.ppEnabledExtensionNames = extensions;
        if (vkCreateInstance_(&info, nullptr, &instance_) != VK_SUCCESS)
            return FailText("vkCreateInstance failed");
        vkDestroyInstance_ = InstanceProc<PFN_vkDestroyInstance>("vkDestroyInstance");
        vkEnumeratePhysicalDevices_ =
            InstanceProc<PFN_vkEnumeratePhysicalDevices>("vkEnumeratePhysicalDevices");
        vkGetPhysicalDeviceFeatures_ = InstanceProc<PFN_vkGetPhysicalDeviceFeatures>("vkGetPhysicalDeviceFeatures");
        if(!vkGetPhysicalDeviceFeatures_)return FailText("Vulkan feature query unavailable");
        vkGetPhysicalDeviceFeatures2_=InstanceProc<PFN_vkGetPhysicalDeviceFeatures2>("vkGetPhysicalDeviceFeatures2");
        vkGetPhysicalDeviceProperties_ =
            InstanceProc<PFN_vkGetPhysicalDeviceProperties>("vkGetPhysicalDeviceProperties");
        vkGetPhysicalDeviceQueueFamilyProperties_ =
            InstanceProc<PFN_vkGetPhysicalDeviceQueueFamilyProperties>("vkGetPhysicalDeviceQueueFamilyProperties");
        vkGetPhysicalDeviceMemoryProperties_ =
            InstanceProc<PFN_vkGetPhysicalDeviceMemoryProperties>("vkGetPhysicalDeviceMemoryProperties");
        vkGetPhysicalDeviceFormatProperties_ =
            InstanceProc<PFN_vkGetPhysicalDeviceFormatProperties>("vkGetPhysicalDeviceFormatProperties");
        vkGetPhysicalDeviceSurfaceSupportKHR_ =
            InstanceProc<PFN_vkGetPhysicalDeviceSurfaceSupportKHR>("vkGetPhysicalDeviceSurfaceSupportKHR");
        vkGetPhysicalDeviceSurfaceCapabilitiesKHR_ =
            InstanceProc<PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR>("vkGetPhysicalDeviceSurfaceCapabilitiesKHR");
        vkGetPhysicalDeviceSurfaceFormatsKHR_ =
            InstanceProc<PFN_vkGetPhysicalDeviceSurfaceFormatsKHR>("vkGetPhysicalDeviceSurfaceFormatsKHR");
        vkGetPhysicalDeviceSurfacePresentModesKHR_ =
            InstanceProc<PFN_vkGetPhysicalDeviceSurfacePresentModesKHR>("vkGetPhysicalDeviceSurfacePresentModesKHR");
        vkCreateDevice_ = InstanceProc<PFN_vkCreateDevice>("vkCreateDevice");
        vkDestroyDevice_ = InstanceProc<PFN_vkDestroyDevice>("vkDestroyDevice");
        vkGetDeviceProcAddr_ = InstanceProc<PFN_vkGetDeviceProcAddr>("vkGetDeviceProcAddr");
        vkDestroySurfaceKHR_ = InstanceProc<PFN_vkDestroySurfaceKHR>("vkDestroySurfaceKHR");
        vkCreateWin32SurfaceKHR_ = InstanceProc<PFN_vkCreateWin32SurfaceKHR>("vkCreateWin32SurfaceKHR");
        if (!vkDestroyInstance_ || !vkEnumeratePhysicalDevices_ || !vkCreateDevice_ ||
            !vkDestroyDevice_ || !vkGetDeviceProcAddr_ ||
            !vkDestroySurfaceKHR_ || !vkCreateWin32SurfaceKHR_)
            return FailText("Vulkan loader missing instance entry points");
        return true;
    }

    bool PickPhysicalDevice() {
        std::uint32_t count = 0;
        if (vkEnumeratePhysicalDevices_(instance_, &count, nullptr) != VK_SUCCESS || !count)
            return FailText("No Vulkan physical devices");
        std::vector<VkPhysicalDevice> devices(count);
        if (vkEnumeratePhysicalDevices_(instance_, &count, devices.data()) != VK_SUCCESS)
            return FailText("vkEnumeratePhysicalDevices failed");
        // v1.4 gpuHint: "igpu"/"intel"/"nvidia"/"amd"/"index:N" pre-filters the
        // candidate list (potato-tier verification must run the iGPU on
        // purpose — a silent fallback to the discrete GPU would lie).
        if (!gpuHint_.empty()) {
            std::vector<VkPhysicalDevice> filtered;
            if (gpuHint_.rfind("index:", 0) == 0) {
                std::uint32_t ordinal = 0;
                const char* begin = gpuHint_.data() + 6;
                const char* end = gpuHint_.data() + gpuHint_.size();
                const auto parsed = std::from_chars(begin, end, ordinal);
                if (parsed.ec == std::errc{} && parsed.ptr == end && ordinal < devices.size())
                    filtered.push_back(devices[ordinal]);
            } else {
                const bool wantIntel = gpuHint_ == "intel" || gpuHint_ == "igpu";
                const bool wantIntegrated = gpuHint_ == "igpu";
                const bool wantNvidia = gpuHint_ == "nvidia";
                const bool wantAmd = gpuHint_ == "amd";
                for (VkPhysicalDevice candidate : devices) {
                    VkPhysicalDeviceProperties properties{};
                    vkGetPhysicalDeviceProperties_(candidate, &properties);
                    const bool vendorMatch = (wantIntel && properties.vendorID == 0x8086) ||
                                             (wantNvidia && properties.vendorID == 0x10DE) ||
                                             (wantAmd && properties.vendorID == 0x1002);
                    const bool typeMatch = wantIntegrated &&
                        properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU;
                    if (vendorMatch || typeMatch) filtered.push_back(candidate);
                }
            }
            if (filtered.empty())
                return FailText("PickPhysicalDevice: no Vulkan device matches gpuHint "" + gpuHint_ + """);
            devices = filtered;
        }
        for (VkPhysicalDevice candidate : devices) {
            VkPhysicalDeviceProperties properties{};
            vkGetPhysicalDeviceProperties_(candidate, &properties);
            std::uint32_t familyCount = 0;
            vkGetPhysicalDeviceQueueFamilyProperties_(candidate, &familyCount, nullptr);
            std::vector<VkQueueFamilyProperties> families(familyCount);
            vkGetPhysicalDeviceQueueFamilyProperties_(candidate, &familyCount, families.data());
            for (std::uint32_t family = 0; family < familyCount; ++family) {
                const VkQueueFlags flags = families[family].queueFlags;
                if ((flags & VK_QUEUE_GRAPHICS_BIT) && (flags & VK_QUEUE_COMPUTE_BIT)) {
                    physicalDevice_ = candidate;
                    queueFamily_ = family;
                    timestampValidBits_ = families[family].timestampValidBits;
                    timestampPeriodNs_ = properties.limits.timestampPeriod;
                    rasterSubpixelPrecisionBits_ = properties.limits.subPixelPrecisionBits;
                    physicalStorageAlignment_ = (std::max)(VkDeviceSize{1}, properties.limits.minStorageBufferOffsetAlignment);
                    if (properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) break;
                }
            }
            if (physicalDevice_ && properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
                adapterName_ = properties.deviceName;
                break;
            }
            if (!physicalDevice_) adapterName_ = properties.deviceName;
        }
        if (!physicalDevice_) return FailText("No Vulkan device with a graphics+compute queue");
        vkGetPhysicalDeviceMemoryProperties_(physicalDevice_, &memoryProperties_);
        return true;
    }

    bool CreateLogicalDevice() {
        const float priority = 1.0f;
        VkDeviceQueueCreateInfo queueInfo{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        queueInfo.queueFamilyIndex = queueFamily_;
        queueInfo.queueCount = 1;
        queueInfo.pQueuePriorities = &priority;
        VkPhysicalDeviceVulkan13Features features13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
        features13.dynamicRendering = VK_TRUE;
        VkPhysicalDeviceTimelineSemaphoreFeatures timelineFeatures{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES};
        if(vkGetPhysicalDeviceFeatures2_){
            VkPhysicalDeviceFeatures2 supported2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
            supported2.pNext=&timelineFeatures;
            vkGetPhysicalDeviceFeatures2_(physicalDevice_,&supported2);
        }
        timelineEnabled_=timelineFeatures.timelineSemaphore==VK_TRUE;
        if(timelineEnabled_)features13.pNext=&timelineFeatures;
        VkDeviceCreateInfo info{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        VkPhysicalDeviceFeatures supported{}, enabled{};
        vkGetPhysicalDeviceFeatures_(physicalDevice_, &supported);
        enabled.samplerAnisotropy=supported.samplerAnisotropy;
        samplerAnisotropyEnabled_=enabled.samplerAnisotropy==VK_TRUE;
        enabled.fillModeNonSolid=supported.fillModeNonSolid;
        fillModeNonSolidEnabled_=enabled.fillModeNonSolid==VK_TRUE;
        info.pEnabledFeatures=&enabled;
        info.pNext = &features13;
        info.queueCreateInfoCount = 1;
        info.pQueueCreateInfos = &queueInfo;
        const char* extensions[] = {"VK_KHR_swapchain"};
        info.enabledExtensionCount = 1;
        info.ppEnabledExtensionNames = extensions;
        if (vkCreateDevice_(physicalDevice_, &info, nullptr, &device_) != VK_SUCCESS)
            return FailText("vkCreateDevice failed");
        gdpa_ = vkGetDeviceProcAddr_;

        // Load wait-idle immediately: even a partially initialized logical
        // device must be destroyed before destroying the instance.
        vkDeviceWaitIdle_ = DeviceProc<PFN_vkDeviceWaitIdle>("vkDeviceWaitIdle");
        vkGetDeviceQueue_ = DeviceProc<PFN_vkGetDeviceQueue>("vkGetDeviceQueue");
        if (!vkDeviceWaitIdle_ || !vkGetDeviceQueue_)
            return FailText("Vulkan loader missing device lifetime entry points");
        vkGetDeviceQueue_(device_, queueFamily_, 0, &queue_);
        vkDestroySemaphore_ = DeviceProc<PFN_vkDestroySemaphore>("vkDestroySemaphore");
        vkDestroyFence_ = DeviceProc<PFN_vkDestroyFence>("vkDestroyFence");
        vkCreateCommandPool_ = DeviceProc<PFN_vkCreateCommandPool>("vkCreateCommandPool");
        vkDestroyCommandPool_ = DeviceProc<PFN_vkDestroyCommandPool>("vkDestroyCommandPool");
        vkAllocateCommandBuffers_ = DeviceProc<PFN_vkAllocateCommandBuffers>("vkAllocateCommandBuffers");
        vkFreeCommandBuffers_ = DeviceProc<PFN_vkFreeCommandBuffers>("vkFreeCommandBuffers");
        vkCreateBuffer_ = DeviceProc<PFN_vkCreateBuffer>("vkCreateBuffer");
        vkCmdCopyImageToBuffer_ = DeviceProc<PFN_vkCmdCopyImageToBuffer>("vkCmdCopyImageToBuffer");
        vkCmdCopyBufferToImage_ = DeviceProc<PFN_vkCmdCopyBufferToImage>("vkCmdCopyBufferToImage");
        vkDestroyBuffer_ = DeviceProc<PFN_vkDestroyBuffer>("vkDestroyBuffer");
        vkGetBufferMemoryRequirements_ =
            DeviceProc<PFN_vkGetBufferMemoryRequirements>("vkGetBufferMemoryRequirements");
        vkAllocateMemory_ = DeviceProc<PFN_vkAllocateMemory>("vkAllocateMemory");
        vkFreeMemory_ = DeviceProc<PFN_vkFreeMemory>("vkFreeMemory");
        vkBindBufferMemory_ = DeviceProc<PFN_vkBindBufferMemory>("vkBindBufferMemory");
        vkMapMemory_ = DeviceProc<PFN_vkMapMemory>("vkMapMemory");
        vkUnmapMemory_ = DeviceProc<PFN_vkUnmapMemory>("vkUnmapMemory");
        vkCreateImage_ = DeviceProc<PFN_vkCreateImage>("vkCreateImage");
        vkDestroyImage_ = DeviceProc<PFN_vkDestroyImage>("vkDestroyImage");
        vkGetImageMemoryRequirements_ =
            DeviceProc<PFN_vkGetImageMemoryRequirements>("vkGetImageMemoryRequirements");
        vkGetImageMemoryRequirements2_ =
            DeviceProc<PFN_vkGetImageMemoryRequirements2>("vkGetImageMemoryRequirements2");
        vkBindImageMemory_ = DeviceProc<PFN_vkBindImageMemory>("vkBindImageMemory");
        vkCreateImageView_ = DeviceProc<PFN_vkCreateImageView>("vkCreateImageView");
        vkDestroyImageView_ = DeviceProc<PFN_vkDestroyImageView>("vkDestroyImageView");
        vkCreateShaderModule_ = DeviceProc<PFN_vkCreateShaderModule>("vkCreateShaderModule");
        vkDestroyShaderModule_ = DeviceProc<PFN_vkDestroyShaderModule>("vkDestroyShaderModule");
        vkCreateGraphicsPipelines_ = DeviceProc<PFN_vkCreateGraphicsPipelines>("vkCreateGraphicsPipelines");
        vkCreateComputePipelines_ = DeviceProc<PFN_vkCreateComputePipelines>("vkCreateComputePipelines");
        vkCreateDescriptorSetLayout_ = DeviceProc<PFN_vkCreateDescriptorSetLayout>("vkCreateDescriptorSetLayout");
        vkDestroyDescriptorSetLayout_ = DeviceProc<PFN_vkDestroyDescriptorSetLayout>("vkDestroyDescriptorSetLayout");
        vkCreateDescriptorPool_ = DeviceProc<PFN_vkCreateDescriptorPool>("vkCreateDescriptorPool");
        vkDestroyDescriptorPool_ = DeviceProc<PFN_vkDestroyDescriptorPool>("vkDestroyDescriptorPool");
        vkAllocateDescriptorSets_ = DeviceProc<PFN_vkAllocateDescriptorSets>("vkAllocateDescriptorSets");
        vkUpdateDescriptorSets_ = DeviceProc<PFN_vkUpdateDescriptorSets>("vkUpdateDescriptorSets");
        vkCreateSampler_ = DeviceProc<PFN_vkCreateSampler>("vkCreateSampler");
        vkDestroySampler_ = DeviceProc<PFN_vkDestroySampler>("vkDestroySampler");
        vkCreatePipelineCache_ = DeviceProc<PFN_vkCreatePipelineCache>("vkCreatePipelineCache");
        vkDestroyPipelineCache_ = DeviceProc<PFN_vkDestroyPipelineCache>("vkDestroyPipelineCache");
        vkGetPipelineCacheData_ = DeviceProc<PFN_vkGetPipelineCacheData>("vkGetPipelineCacheData");
        vkDestroyPipeline_ = DeviceProc<PFN_vkDestroyPipeline>("vkDestroyPipeline");
        vkCreatePipelineLayout_ = DeviceProc<PFN_vkCreatePipelineLayout>("vkCreatePipelineLayout");
        vkDestroyPipelineLayout_ = DeviceProc<PFN_vkDestroyPipelineLayout>("vkDestroyPipelineLayout");
        vkCreateSwapchainKHR_ = DeviceProc<PFN_vkCreateSwapchainKHR>("vkCreateSwapchainKHR");
        vkDestroySwapchainKHR_ = DeviceProc<PFN_vkDestroySwapchainKHR>("vkDestroySwapchainKHR");
        vkGetSwapchainImagesKHR_ = DeviceProc<PFN_vkGetSwapchainImagesKHR>("vkGetSwapchainImagesKHR");
        vkAcquireNextImageKHR_ = DeviceProc<PFN_vkAcquireNextImageKHR>("vkAcquireNextImageKHR");
        vkQueuePresentKHR_ = DeviceProc<PFN_vkQueuePresentKHR>("vkQueuePresentKHR");
        vkQueueSubmit_ = DeviceProc<PFN_vkQueueSubmit>("vkQueueSubmit");
        vkCreateSemaphore_ = DeviceProc<PFN_vkCreateSemaphore>("vkCreateSemaphore");
        vkGetSemaphoreCounterValue_=DeviceProc<PFN_vkGetSemaphoreCounterValue>("vkGetSemaphoreCounterValue");
        vkWaitSemaphores_=DeviceProc<PFN_vkWaitSemaphores>("vkWaitSemaphores");
        vkCreateFence_ = DeviceProc<PFN_vkCreateFence>("vkCreateFence");
        vkWaitForFences_ = DeviceProc<PFN_vkWaitForFences>("vkWaitForFences");
        vkGetFenceStatus_ = DeviceProc<PFN_vkGetFenceStatus>("vkGetFenceStatus");
        vkResetFences_ = DeviceProc<PFN_vkResetFences>("vkResetFences");
        vkResetCommandBuffer_ = DeviceProc<PFN_vkResetCommandBuffer>("vkResetCommandBuffer");
        vkCreateQueryPool_ = DeviceProc<PFN_vkCreateQueryPool>("vkCreateQueryPool");
        vkDestroyQueryPool_ = DeviceProc<PFN_vkDestroyQueryPool>("vkDestroyQueryPool");
        vkCmdResetQueryPool_ = DeviceProc<PFN_vkCmdResetQueryPool>("vkCmdResetQueryPool");
        vkCmdWriteTimestamp_ = DeviceProc<PFN_vkCmdWriteTimestamp>("vkCmdWriteTimestamp");
        vkGetQueryPoolResults_ = DeviceProc<PFN_vkGetQueryPoolResults>("vkGetQueryPoolResults");
        vkBeginCommandBuffer_ = DeviceProc<PFN_vkBeginCommandBuffer>("vkBeginCommandBuffer");
        vkEndCommandBuffer_ = DeviceProc<PFN_vkEndCommandBuffer>("vkEndCommandBuffer");
        vkCmdBeginRendering_ = DeviceProc<PFN_vkCmdBeginRendering>("vkCmdBeginRendering");
        vkCmdEndRendering_ = DeviceProc<PFN_vkCmdEndRendering>("vkCmdEndRendering");
        vkCmdSetViewport_ = DeviceProc<PFN_vkCmdSetViewport>("vkCmdSetViewport");
        vkCmdSetScissor_ = DeviceProc<PFN_vkCmdSetScissor>("vkCmdSetScissor");
        vkCmdBindPipeline_ = DeviceProc<PFN_vkCmdBindPipeline>("vkCmdBindPipeline");
        vkCmdBindDescriptorSets_ = DeviceProc<PFN_vkCmdBindDescriptorSets>("vkCmdBindDescriptorSets");
        vkCmdDispatch_ = DeviceProc<PFN_vkCmdDispatch>("vkCmdDispatch");
        vkCmdDispatchIndirect_ = DeviceProc<PFN_vkCmdDispatchIndirect>("vkCmdDispatchIndirect");
        vkCmdDrawIndexedIndirect_ = DeviceProc<PFN_vkCmdDrawIndexedIndirect>("vkCmdDrawIndexedIndirect");
        vkCmdDrawIndexedIndirectCount_ = DeviceProc<PFN_vkCmdDrawIndexedIndirectCount>("vkCmdDrawIndexedIndirectCount");
        vkCmdPushConstants_ = DeviceProc<PFN_vkCmdPushConstants>("vkCmdPushConstants");
        vkCmdBindVertexBuffers_ = DeviceProc<PFN_vkCmdBindVertexBuffers>("vkCmdBindVertexBuffers");
        vkCmdBindIndexBuffer_ = DeviceProc<PFN_vkCmdBindIndexBuffer>("vkCmdBindIndexBuffer");
        vkCmdCopyBuffer_ = DeviceProc<PFN_vkCmdCopyBuffer>("vkCmdCopyBuffer");
        vkCmdCopyImage_ = DeviceProc<PFN_vkCmdCopyImage>("vkCmdCopyImage");
        vkCmdDrawIndexed_ = DeviceProc<PFN_vkCmdDrawIndexed>("vkCmdDrawIndexed");
        vkCmdPipelineBarrier_ = DeviceProc<PFN_vkCmdPipelineBarrier>("vkCmdPipelineBarrier");
        if (!vkQueueSubmit_ || !vkQueuePresentKHR_ || !vkAcquireNextImageKHR_ ||
            !vkCmdBeginRendering_ || !vkCmdCopyImage_)
            return FailText("Vulkan loader missing device entry points");
        // Validate creation/cleanup functions needed by partial initialization
        // and mandatory child cleanup before any device children are allocated.
        if (!vkCreateCommandPool_ || !vkDestroyCommandPool_ || !vkAllocateCommandBuffers_ ||
            !vkCreateSemaphore_ || !vkDestroySemaphore_ || !vkCreateFence_ || !vkDestroyFence_ ||
            !vkCreateBuffer_ || !vkDestroyBuffer_ || !vkGetBufferMemoryRequirements_ ||
            !vkAllocateMemory_ || !vkFreeMemory_ || !vkBindBufferMemory_ || !vkMapMemory_ ||
            !vkUnmapMemory_ || !vkDestroyImage_ || !vkDestroyImageView_ ||
            !vkDestroyShaderModule_ || !vkDestroyPipeline_ || !vkDestroyPipelineLayout_ ||
            !vkDestroyDescriptorPool_ || !vkDestroyDescriptorSetLayout_ || !vkDestroySampler_ ||
            !vkDestroySwapchainKHR_)
            return FailText("Vulkan loader missing required resource lifetime entry points");
        return true;
    }

    void HarvestGpuTimestamps() const noexcept {
        if (!SupportsGpuTimestamps() || timestampResultCount_ >= kTimestampResultCapacity) return;
        const std::uint64_t completed = CompletedValue();
        while (timestampResultCount_ < kTimestampResultCapacity) {
            std::uint32_t candidateSlot = UINT32_MAX;
            std::uint64_t candidateFence = UINT64_MAX;
            for (std::uint32_t slot = 0; slot < kFramesInFlight; ++slot) {
                const std::uint64_t value = gpuTimestampFenceValues_[slot];
                if (value != 0 && value <= completed && value < candidateFence) {
                    candidateFence = value;
                    candidateSlot = slot;
                }
            }
            if (candidateSlot == UINT32_MAX) break;
            std::array<std::uint64_t, kGpuTimestampScopeCount> durations{};
            std::array<bool, kGpuTimestampScopeCount> present{};
            std::size_t resultCount = 0;
            bool ready = true;
            for (std::size_t scope = 0; scope < kGpuTimestampScopeCount; ++scope) {
                if (!timestampRecorded_[candidateSlot][scope]) continue;
                const std::uint32_t first = static_cast<std::uint32_t>(
                    (candidateSlot * kGpuTimestampScopeCount + scope) * 2);
                std::uint64_t timestamps[2]{};
                const VkResult result = vkGetQueryPoolResults_(device_, timestampQueryPool_,
                    first, 2, sizeof(timestamps), timestamps, sizeof(std::uint64_t),
                    VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT);
                if (result != VK_SUCCESS) {
                    ready = false;
                    break;
                }
                std::uint64_t ticks = timestamps[1] - timestamps[0];
                if (timestampValidBits_ < 64)
                    ticks &= (std::uint64_t{1} << timestampValidBits_) - 1;
                const long double ns = static_cast<long double>(ticks) *
                                       static_cast<long double>(timestampPeriodNs_);
                durations[scope] = static_cast<std::uint64_t>(ns);
                present[scope] = true;
                ++resultCount;
            }
            if (!ready || resultCount > kTimestampResultCapacity - timestampResultCount_) break;
            for (std::size_t scope = 0; scope < kGpuTimestampScopeCount; ++scope) {
                if (!present[scope]) continue;
                const std::uint64_t duration = durations[scope];
                const auto scopeId = static_cast<GpuTimestampScope>(scope);
                const std::size_t tail =
                    (timestampResultHead_ + timestampResultCount_) % kTimestampResultCapacity;
                timestampResults_[tail] = {candidateFence, duration, scopeId};
                ++timestampResultCount_;
                if (scopeId == GpuTimestampScope::Frame) {
                    lastGpuTimeNanoseconds_ = duration;
                    lastGpuTimestampSerial_ = candidateFence;
                }
            }
            gpuTimestampFenceValues_[candidateSlot] = 0;
            timestampRecorded_[candidateSlot].fill(false);
        }
    }

    bool CreateTimestampQueries() {
        if (!timestampValidBits_ || timestampPeriodNs_ <= 0.0f ||
            !vkCreateQueryPool_ || !vkDestroyQueryPool_ || !vkCmdResetQueryPool_ ||
            !vkCmdWriteTimestamp_ || !vkGetQueryPoolResults_)
            return false;
        VkQueryPoolCreateInfo info{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        info.queryType = VK_QUERY_TYPE_TIMESTAMP;
        info.queryCount = kFramesInFlight * kGpuTimestampScopeCount * 2;
        if (vkCreateQueryPool_(device_, &info, nullptr, &timestampQueryPool_) != VK_SUCCESS) {
            timestampQueryPool_ = VK_NULL_HANDLE;
            return false;
        }
        return true;
    }

    bool CreateFrameResources() {
        // A feature-capable adapter gets a single timeline. If loader support
        // is missing or creation fails, retain the established frame/fence
        // fallback rather than silently losing compatibility.
        if(timelineEnabled_ && vkGetSemaphoreCounterValue_ && vkWaitSemaphores_){
            VkSemaphoreTypeCreateInfo type{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
            type.semaphoreType=VK_SEMAPHORE_TYPE_TIMELINE;
            type.initialValue=0;
            VkSemaphoreCreateInfo info{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
            info.pNext=&type;
            VkSemaphore timeline=VK_NULL_HANDLE;
            if(vkCreateSemaphore_(device_,&info,nullptr,&timeline)==VK_SUCCESS)
                submissionTimeline_=timeline;
        }
        VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        poolInfo.queueFamilyIndex = queueFamily_;
        if (vkCreateCommandPool_(device_, &poolInfo, nullptr, &commandPool_) != VK_SUCCESS)
            return FailText("vkCreateCommandPool failed");
        VkCommandBufferAllocateInfo allocate{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        allocate.commandPool = commandPool_;
        allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocate.commandBufferCount = kFramesInFlight;
        if (vkAllocateCommandBuffers_(device_, &allocate, commandBuffers_.data()) != VK_SUCCESS)
            return FailText("vkAllocateCommandBuffers failed");
        for (std::uint32_t i = 0; i < kFramesInFlight; ++i) {
            VkSemaphoreCreateInfo semaphoreInfo{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
            if (vkCreateSemaphore_(device_, &semaphoreInfo, nullptr, &imageAvailable_[i]) != VK_SUCCESS)
                return FailText("vkCreateSemaphore failed");
            VkFenceCreateInfo fenceInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
            fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
            if (vkCreateFence_(device_, &fenceInfo, nullptr, &inFlight_[i]) != VK_SUCCESS)
                return FailText("vkCreateFence failed");
        }
        return true;
    }

    bool CreateSurface() {
        VkWin32SurfaceCreateInfoKHR info{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
        info.hinstance = GetModuleHandleW(nullptr);
        info.hwnd = hwnd_;
        if (vkCreateWin32SurfaceKHR_(instance_, &info, nullptr, &surface_) != VK_SUCCESS)
            return FailText("vkCreateWin32SurfaceKHR failed");
        VkBool32 supported = VK_FALSE;
        if (vkGetPhysicalDeviceSurfaceSupportKHR_(physicalDevice_, queueFamily_, surface_,
                                                  &supported) != VK_SUCCESS ||
            !supported)
            return FailText("Queue family does not support presentation");
        return true;
    }

    bool CreateSwapChainObjects(std::uint32_t width, std::uint32_t height) {
        SwapChainEntry entry;
        VkSurfaceCapabilitiesKHR capabilities{};
        if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR_(physicalDevice_, surface_, &capabilities) != VK_SUCCESS)
            return FailText("vkGetPhysicalDeviceSurfaceCapabilitiesKHR failed");
        std::uint32_t formatCount = 0;
        if (vkGetPhysicalDeviceSurfaceFormatsKHR_(physicalDevice_, surface_, &formatCount, nullptr) != VK_SUCCESS ||
            !formatCount)
            return FailText("No swap chain surface formats");
        std::vector<VkSurfaceFormatKHR> formats(formatCount);
        if (vkGetPhysicalDeviceSurfaceFormatsKHR_(physicalDevice_, surface_, &formatCount, formats.data()) != VK_SUCCESS)
            return FailText("vkGetPhysicalDeviceSurfaceFormatsKHR failed");
        bool hasRgba8 = false;
        for (const auto& format : formats) {
            if (format.format == VK_FORMAT_R8G8B8A8_UNORM &&
                format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
                hasRgba8 = true;
                break;
            }
        }
        if (!hasRgba8) return FailText("Surface does not offer R8G8B8A8_UNORM (v1 requirement)");
        std::uint32_t presentModeCount = 0;
        if (vkGetPhysicalDeviceSurfacePresentModesKHR_(physicalDevice_, surface_, &presentModeCount, nullptr) != VK_SUCCESS)
            return FailText("No present modes");
        std::vector<VkPresentModeKHR> presentModes(presentModeCount);
        if (vkGetPhysicalDeviceSurfacePresentModesKHR_(physicalDevice_, surface_, &presentModeCount, presentModes.data()) != VK_SUCCESS)
            return FailText("vkGetPhysicalDeviceSurfacePresentModesKHR failed");
        VkPresentModeKHR presentMode = VK_PRESENT_MODE_FIFO_KHR; // always supported
        if (!vsync_) {
            for (VkPresentModeKHR mode : presentModes) {
                if (mode == VK_PRESENT_MODE_MAILBOX_KHR) { presentMode = VK_PRESENT_MODE_MAILBOX_KHR; break; }
            }
        }

        // Explicit diagnostic override, never silently fall back from a
        // requested presentation mode. Default selection remains unchanged.
        char replayWsi[32]{};
        const DWORD replayWsiLength=GetEnvironmentVariableA("BLACK_VK_REPLAY_WSI_MODE",replayWsi,sizeof(replayWsi));
        if(replayWsiLength){
            if(replayWsiLength>=sizeof(replayWsi))return FailText("Invalid replay WSI mode");
            if(std::strcmp(replayWsi,"fifo")==0)presentMode=VK_PRESENT_MODE_FIFO_KHR;
            else if(std::strcmp(replayWsi,"mailbox")==0)presentMode=VK_PRESENT_MODE_MAILBOX_KHR;
            else if(std::strcmp(replayWsi,"auto")!=0)return FailText("Invalid replay WSI mode");
            if(std::find(presentModes.begin(),presentModes.end(),presentMode)==presentModes.end())
                return FailText("Requested replay WSI mode unsupported");
        }
        if ((capabilities.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT) == 0)
            return FailText("Vulkan surface images do not support transfer-destination usage required by offscreen composite");
        VkSwapchainCreateInfoKHR info{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        info.surface = surface_;
        info.minImageCount = std::max<std::uint32_t>(2, capabilities.minImageCount);
        info.imageFormat = VK_FORMAT_R8G8B8A8_UNORM;
        info.imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
        info.imageExtent = {width, height};
        info.imageArrayLayers = 1;
        info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        entry.transferSource = (capabilities.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) != 0;
        if (entry.transferSource) info.imageUsage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        info.preTransform = capabilities.currentTransform;
        info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        info.presentMode = presentMode;
        info.clipped = VK_TRUE;
        if (vkCreateSwapchainKHR_(device_, &info, nullptr, &entry.swapChain) != VK_SUCCESS)
            return FailText("vkCreateSwapchainKHR failed");
        std::uint32_t imageCount = 0;
        const auto failCreate = [&](const char* message) {
            ReleaseSwapChainObjects(entry);
            return FailText(message);
        };
        try {
        if (vkGetSwapchainImagesKHR_(device_, entry.swapChain, &imageCount, nullptr) != VK_SUCCESS || !imageCount)
            return failCreate("vkGetSwapchainImagesKHR failed");
        entry.images.resize(imageCount);
        if (vkGetSwapchainImagesKHR_(device_, entry.swapChain, &imageCount, entry.images.data()) != VK_SUCCESS)
            return failCreate("vkGetSwapchainImagesKHR failed");
        entry.images.resize(imageCount);
        entry.imageCount = imageCount;
        entry.views.resize(imageCount);
        entry.renderDone.resize(imageCount);
        entry.firstUse.assign(imageCount, VK_TRUE);
        for (std::uint32_t i = 0; i < imageCount; ++i) {
            VkImageViewCreateInfo viewInfo{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            viewInfo.image = entry.images[i];
            viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
            viewInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
            viewInfo.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            if (vkCreateImageView_(device_, &viewInfo, nullptr, &entry.views[i]) != VK_SUCCESS)
                return failCreate("vkCreateImageView failed");
            VkSemaphoreCreateInfo semaphoreInfo{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
            if (vkCreateSemaphore_(device_, &semaphoreInfo, nullptr, &entry.renderDone[i]) != VK_SUCCESS)
                return failCreate("vkCreateSemaphore (swapchain image) failed");
        }
        } catch (...) {
            return failCreate("CreateSwapChainObjects: child allocation failed");
        }
        swapChainObjects_ = std::move(entry);
        swapChainPopulated_ = true;
        if(replayWsiLength){
            std::printf("PRWSI requested=%s actual=%s images=%u\n",replayWsi,
                presentMode==VK_PRESENT_MODE_MAILBOX_KHR?"mailbox":"fifo",imageCount);
            std::fflush(stdout);
        }
        return true;
    }

    // Caller has drained device work, or this entry was never submitted.
    void ReleaseSwapChainObjects(SwapChainEntry& entry) {
        for (VkSemaphore semaphore : entry.renderDone)
            if (semaphore) vkDestroySemaphore_(device_, semaphore, nullptr);
        for (VkImageView view : entry.views)
            if (view) vkDestroyImageView_(device_, view, nullptr);
        if (entry.swapChain) vkDestroySwapchainKHR_(device_, entry.swapChain, nullptr);
        entry = SwapChainEntry{};
    }

    bool DestroySwapChainObjects() {
        if (acquireWaitPending_)
            return FailText("DestroySwapChainObjects: acquired image wait still pending");
        if (!swapChainPopulated_) return true;
        if (vkDeviceWaitIdle_(device_) != VK_SUCCESS) return FailText("vkDeviceWaitIdle failed");
        ReleaseSwapChainObjects(swapChainObjects_);
        swapChainPopulated_ = false;
        swapImageAcquired_ = false;
        return true;
    }

    bool AllocateMemory(const VkMemoryRequirements& requirements, VkMemoryPropertyFlags properties,
                        VkDeviceMemory& memory) {
        for (std::uint32_t i = 0; i < memoryProperties_.memoryTypeCount; ++i) {
            const bool typeAllowed = (requirements.memoryTypeBits & (1u << i)) != 0;
            const bool typeHasProperties =
                (memoryProperties_.memoryTypes[i].propertyFlags & properties) == properties;
            if (typeAllowed && typeHasProperties) {
                VkMemoryAllocateInfo info{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
                info.allocationSize = requirements.size;
                info.memoryTypeIndex = i;
                if (vkAllocateMemory_(device_, &info, nullptr, &memory) == VK_SUCCESS) return true;
            }
        }
        return false;
    }

    GpuObject Track(GpuObject&& object) {
        // Never silently stop owning live native children. RetireObject
        // removes entries (without reordering the remaining dependency
        // sequence), so storage scales with currently live objects.
        liveObjects_.push_back(object);
        const auto node=std::prev(liveObjects_.end());
        try {
            if(!liveObjectIndex_.emplace(object,node).second)liveObjects_.pop_back();
        } catch (...) {
            liveObjects_.pop_back();
            throw;
        }
        return object;
    }

    void ReleaseObject(const GpuObject& object) {
        if (object.pipeline) vkDestroyPipeline_(device_, object.pipeline, nullptr);
        if (object.layout) vkDestroyPipelineLayout_(device_, object.layout, nullptr);
        if (object.descriptorPool) vkDestroyDescriptorPool_(device_, object.descriptorPool, nullptr);
        if (object.sampler) vkDestroySampler_(device_, object.sampler, nullptr);
        if (object.descriptorSetLayout) vkDestroyDescriptorSetLayout_(device_, object.descriptorSetLayout, nullptr);
        if (object.shaderModule) vkDestroyShaderModule_(device_, object.shaderModule, nullptr);
        if (object.view) vkDestroyImageView_(device_, object.view, nullptr);
        if (object.image) vkDestroyImage_(device_, object.image, nullptr);
        if (object.buffer) vkDestroyBuffer_(device_, object.buffer, nullptr);
        if (object.memory) vkFreeMemory_(device_, object.memory, nullptr);
    }

    void Retire(const GpuObject& object) {
        RetireObject(object);
    }

    void Retire(const BufferEntry& entry) {
        GpuObject object;
        object.buffer = entry.buffer;
        object.memory = entry.memory;
        RetireObject(object);
    }
    void Retire(const TextureEntry& entry) {
        for (VkImageView faceView : entry.faceViews)
            RetireObject(GpuObject{.view = faceView});
        GpuObject object;
        object.image = entry.image;
        object.memory = entry.memory;
        object.view = entry.view;
        RetireObject(object);
    }
    void Retire(const ShaderEntry& entry) {
        GpuObject object;
        object.shaderModule = entry.module;
        RetireObject(object);
    }
    void Retire(const PipelineEntry& entry) {
        for (const VkDescriptorPool pool : entry.sampledPools) {
            if (pool) RetireObject(GpuObject{.descriptorPool = pool});
        }
        GpuObject object;
        object.pipeline = entry.pipeline;
        object.layout = entry.layout;
        object.descriptorSetLayout = entry.sampledLayout;
        RetireObject(object);
    }
    void Retire(const ComputePipelineEntry& entry) {
        for (const auto pool : entry.descriptorPools) {
            if (!pool) continue;
            GpuObject poolObject;
            poolObject.descriptorPool = pool;
            RetireObject(poolObject);
        }
        GpuObject object;
        object.pipeline = entry.pipeline;
        object.layout = entry.layout;
        object.descriptorSetLayout = entry.setLayout;
        RetireObject(object);
    }
    void RetireObject(const GpuObject& object) {
        retired_.Retire(object);
        // Drop it from the live table so shutdown does not double-destroy.
        const auto found=liveObjectIndex_.find(object);
        if(found!=liveObjectIndex_.end()){
            liveObjects_.erase(found->second);
            liveObjectIndex_.erase(found);
            ++indexedRetirements_;
        }
    }

    void SweepRetired(std::uint64_t completedTag) {
        retired_.Sweep(completedTag, [this](const GpuObject& object) { ReleaseObject(object); });
    }

    bool ValidCommandListToken(CommandListHandle handle) const {
        return initialized_ && handle == CommandListHandle(Handle{1, 1});
    }

    bool ValidCommandList(CommandListHandle handle) const {
        return ValidCommandListToken(handle) && encoderOpen_ && !submissionFailed_;
    }

    bool RememberTextureState(TextureHandle handle, const TextureEntry& entry) {
        try {
            textureStateUndo_.push_back({handle, entry.state, entry.laidOut});
        } catch (...) {
            return FailText("Texture transition: rollback journal allocation failed");
        }
        return true;
    }

    bool RememberBufferState(BufferHandle handle, const BufferEntry& entry) {
        try {
            bufferStateUndo_.push_back({handle, entry.state});
        } catch (...) {
            return FailText("Buffer transition: rollback journal allocation failed");
        }
        return true;
    }

    bool ValidSwap(SwapChainHandle handle) const {
        return initialized_ && handle == swapChainHandle_;
    }

    bool FailText(const char* text) {
        lastError_ = text;
        return false;
    }

    InvalidSlotHandle FailHandle(const char* text) {
        lastError_ = text;
        return {};
    }

    void AdvanceFrame() { currentFrame_ = (currentFrame_ + 1) % kFramesInFlight; }

    black::platform::VulkanLoader vulkanLibrary_;
    PFN_vkGetInstanceProcAddr gipa_ = nullptr;
    PFN_vkGetDeviceProcAddr gdpa_ = nullptr;
    VkInstance instance_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;
    std::uint32_t queueFamily_ = 0;
    VkPhysicalDeviceMemoryProperties memoryProperties_{};
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    HWND hwnd_ = nullptr;
    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    std::string gpuHint_; // v1.4 adapter hint (empty = backend default)
    bool vsync_ = true;
    std::string adapterName_ = "Unknown adapter";
    std::string lastError_;
    bool initialized_ = false;

    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    std::array<VkCommandBuffer, kFramesInFlight> commandBuffers_{};
    std::array<VkSemaphore, kFramesInFlight> imageAvailable_{};
    std::array<VkFence, kFramesInFlight> inFlight_{};
    std::array<std::uint64_t, kFramesInFlight> lastSubmitted_{};
    VkQueryPool timestampQueryPool_ = VK_NULL_HANDLE;
    std::uint32_t timestampValidBits_ = 0;
    float timestampPeriodNs_ = 0.0f;
    std::uint32_t rasterSubpixelPrecisionBits_ = 0;
    VkDeviceSize physicalStorageAlignment_ = 1;
    mutable std::array<std::uint64_t, kFramesInFlight> gpuTimestampFenceValues_{};
    mutable std::array<std::array<bool, kGpuTimestampScopeCount>, kFramesInFlight> timestampRecorded_{};
    std::array<std::array<bool, kGpuTimestampScopeCount>, kFramesInFlight> timestampRecording_{};
    std::uint32_t timestampSlot_ = 0;
    static constexpr std::size_t kTimestampResultCapacity = 256;
    mutable std::array<GpuTimestampResult, kTimestampResultCapacity> timestampResults_{};
    mutable std::size_t timestampResultHead_ = 0;
    mutable std::size_t timestampResultCount_ = 0;
    mutable std::uint64_t lastGpuTimeNanoseconds_ = 0;
    mutable std::uint64_t lastGpuTimestampSerial_ = 0;
    struct SignalFence { std::uint64_t value = 0; VkFence fence = VK_NULL_HANDLE; };
    mutable std::vector<SignalFence> signalFences_;
    mutable std::recursive_mutex submissionMutex_;
    bool timelineEnabled_=false;
    VkSemaphore submissionTimeline_=VK_NULL_HANDLE;
    std::uint64_t timelineSignals_=0,legacySignalFences_=0,indexedRetirements_=0;
    VkFence uncertainReadbackFence_ = VK_NULL_HANDLE;
    VkBuffer uncertainReadbackBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory uncertainReadbackMemory_ = VK_NULL_HANDLE;
    mutable std::uint64_t completedValue_ = 0;
    std::atomic<std::uint64_t> submittedFrames_{0};
    std::uint32_t currentFrame_ = 0;
    std::uint32_t encoderSlot_ = 0;
    std::array<std::uint64_t, kFramesInFlight> descriptorFrameEpoch_{};
    std::uint32_t acquiredImage_ = 0;
    bool encoderOpen_ = false;
    bool encoderReadyForSubmit_ = false;
    bool submissionFailed_ = false;
    bool injectedBeginRefusalConsumed_ = false;
    bool renderingActive_ = false;
    bool mrtActive_=false;
    unsigned mrtCount_=0;
    VkFormat mrtFormats_[4]{};
    bool renderingOffscreen_ = false;
    bool swapImageAcquired_ = false;
    // True only from a successful acquire until its wait submission is
    // attempted. A failed submit poisons ownership rather than guessing.
    bool acquireWaitPending_ = false;
    bool skipFrame_ = false;
    bool injectedDeviceLossConsumed_ = false;
    bool injectedWaitTimeoutConsumed_ = false;
    bool injectedAcquireTimeoutConsumed_ = false;
    bool injectedSubmitFailureConsumed_ = false;

    SlotTable<BufferEntry, BufferHandle> buffers_;
    // 4.1 Vulkan parity (open tasks §4.1, contract v1.7): device-local
    // sub-allocated slab + staging ring, mirroring the D3D12 design. Reuse
    // tags ride submittedFrames_ / the conservative CompletedValue() rule —
    // the same discipline SweepRetired already trusts for destruction.
    static constexpr std::uint64_t kArenaSlabBytes = 64ull << 20; // 64 MiB
    static constexpr std::uint64_t kArenaAllocAlign = 256;
    static constexpr std::uint64_t kStagingBytes = 64ull << 20;   // 64 MiB
    static constexpr std::uint64_t kTagInvalid = ~std::uint64_t{0};
    struct ArenaSlab {
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        ArenaAllocator ranges;
    };
    std::vector<ArenaSlab> arenaSlabs_;
    bool arenaTestModeRead_ = false, arenaTestSmall_ = false;
    VkBuffer stagingBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory stagingMemory_ = VK_NULL_HANDLE;
    void* stagingMapped_ = nullptr;
    std::uint64_t stagingHead_ = 0;
    struct StagingSpan { std::uint64_t begin = 0, end = 0, tag = 0; }; // tag 0 = queued, not yet submitted
    std::vector<StagingSpan> stagingSpans_;
    struct PendingCopy {
        VkBuffer dst = VK_NULL_HANDLE;
        std::uint64_t dstOffset = 0;
        VkBuffer srcBuffer = VK_NULL_HANDLE;
        std::uint64_t srcOffset = 0;
        std::uint64_t bytes = 0;
        bool orderedBatchStart=false;
    };
    std::vector<PendingCopy> pendingCopies_;    // queued, not yet recorded
    std::vector<PendingCopy> recordedCopies_;   // recorded into the open command buffer
    std::vector<OverflowUpload> pendingOverflowUploads_;
    std::vector<OverflowUpload> recordedOverflowUploads_;
    std::uint64_t overflowSlabCreates_=0,overflowCopies_=0,stagingWraps_=0;
    PFN_vkCmdCopyBuffer vkCmdCopyBuffer_ = nullptr;
    PFN_vkCmdCopyImage vkCmdCopyImage_ = nullptr;
    SlotTable<TextureEntry, TextureHandle> textures_;
    SlotTable<TextureHeapEntry, TextureHeapHandle> textureHeaps_;
    SlotTable<ShaderEntry, ShaderHandle> shaders_;
    SlotTable<PipelineEntry, PipelineHandle> pipelines_;
    SlotTable<ComputePipelineEntry, ComputePipelineHandle> computePipelines_;
    ComputePipelineHandle activeComputePipeline_{};
    std::vector<BufferHandle> pendingBufferWrites_;
    struct TextureStateUndo { TextureHandle handle; TextureState state; bool laidOut; };
    struct BufferStateUndo { BufferHandle handle; BufferState state; };
    std::vector<TextureStateUndo> textureStateUndo_;
    std::vector<BufferStateUndo> bufferStateUndo_;
    SwapChainEntry swapChainObjects_;
    bool swapChainPopulated_ = false;
    SwapChainHandle swapChainHandle_;
    PipelineHandle boundPipeline_;
    bool graphicsTexcoordReady_ = false;
    bool graphicsTangentReady_ = false;
    // Only immutable descriptor identities from the current command list.
    MaterialSnapshotStatsV1 materialSnapshotStats_{};
    bool materialSnapshotReuse_=false,materialSnapshotMulti_=false;
    MaterialSnapshotCacheV1<VkDescriptorSet> materialSnapshotCache_;
    std::array<TextureHandle, 7> graphicsMultiTextures_{};
    std::array<BufferHandle, 16> graphicsMultiUniforms_{};
    std::array<VkSampler,20> graphicsSamplers_{};
    std::list<GpuObject> liveObjects_;
    std::unordered_map<GpuObject,std::list<GpuObject>::iterator,GpuObjectHash> liveObjectIndex_;
    DeferredRetirement<GpuObject> retired_;

    // Function pointers (loaded via vkGetInstanceProcAddr/vkGetDeviceProcAddr):
    PFN_vkGetDeviceQueue vkGetDeviceQueue_ = nullptr;
    PFN_vkCreateInstance vkCreateInstance_ = nullptr;
    PFN_vkEnumerateInstanceExtensionProperties vkEnumerateInstanceExtensionProperties_ = nullptr;
    PFN_vkDestroyInstance vkDestroyInstance_ = nullptr;
    PFN_vkEnumeratePhysicalDevices vkEnumeratePhysicalDevices_ = nullptr;
    PFN_vkGetPhysicalDeviceFeatures vkGetPhysicalDeviceFeatures_ = nullptr;
    PFN_vkGetPhysicalDeviceFeatures2 vkGetPhysicalDeviceFeatures2_=nullptr;
    bool samplerAnisotropyEnabled_=false;
    bool fillModeNonSolidEnabled_=false;
    PFN_vkGetPhysicalDeviceProperties vkGetPhysicalDeviceProperties_ = nullptr;
    PFN_vkGetPhysicalDeviceQueueFamilyProperties vkGetPhysicalDeviceQueueFamilyProperties_ = nullptr;
    PFN_vkGetPhysicalDeviceMemoryProperties vkGetPhysicalDeviceMemoryProperties_ = nullptr;
    PFN_vkGetPhysicalDeviceFormatProperties vkGetPhysicalDeviceFormatProperties_ = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceSupportKHR vkGetPhysicalDeviceSurfaceSupportKHR_ = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR vkGetPhysicalDeviceSurfaceCapabilitiesKHR_ = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceFormatsKHR vkGetPhysicalDeviceSurfaceFormatsKHR_ = nullptr;
    PFN_vkGetPhysicalDeviceSurfacePresentModesKHR vkGetPhysicalDeviceSurfacePresentModesKHR_ = nullptr;
    PFN_vkCreateDevice vkCreateDevice_ = nullptr;
    PFN_vkDestroyDevice vkDestroyDevice_ = nullptr;
    PFN_vkGetDeviceProcAddr vkGetDeviceProcAddr_ = nullptr;
    PFN_vkDestroySurfaceKHR vkDestroySurfaceKHR_ = nullptr;
    PFN_vkCreateWin32SurfaceKHR vkCreateWin32SurfaceKHR_ = nullptr;
    PFN_vkDestroySemaphore vkDestroySemaphore_ = nullptr;
    PFN_vkDestroyFence vkDestroyFence_ = nullptr;
    PFN_vkCreateCommandPool vkCreateCommandPool_ = nullptr;
    PFN_vkDestroyCommandPool vkDestroyCommandPool_ = nullptr;
    PFN_vkAllocateCommandBuffers vkAllocateCommandBuffers_ = nullptr;
    PFN_vkCreateBuffer vkCreateBuffer_ = nullptr;
    PFN_vkDestroyBuffer vkDestroyBuffer_ = nullptr;
    PFN_vkGetBufferMemoryRequirements vkGetBufferMemoryRequirements_ = nullptr;
    PFN_vkAllocateMemory vkAllocateMemory_ = nullptr;
    PFN_vkFreeMemory vkFreeMemory_ = nullptr;
    PFN_vkBindBufferMemory vkBindBufferMemory_ = nullptr;
    PFN_vkMapMemory vkMapMemory_ = nullptr;
    PFN_vkUnmapMemory vkUnmapMemory_ = nullptr;
    PFN_vkCreateImage vkCreateImage_ = nullptr;
    PFN_vkDestroyImage vkDestroyImage_ = nullptr;
    PFN_vkGetImageMemoryRequirements vkGetImageMemoryRequirements_ = nullptr;
    PFN_vkGetImageMemoryRequirements2 vkGetImageMemoryRequirements2_ = nullptr;
    PFN_vkBindImageMemory vkBindImageMemory_ = nullptr;
    PFN_vkCreateImageView vkCreateImageView_ = nullptr;
    PFN_vkDestroyImageView vkDestroyImageView_ = nullptr;
    PFN_vkCreateShaderModule vkCreateShaderModule_ = nullptr;
    PFN_vkDestroyShaderModule vkDestroyShaderModule_ = nullptr;
    PFN_vkCreateGraphicsPipelines vkCreateGraphicsPipelines_ = nullptr;
    PFN_vkCreateComputePipelines vkCreateComputePipelines_ = nullptr;
    PFN_vkCreateDescriptorSetLayout vkCreateDescriptorSetLayout_ = nullptr;
    PFN_vkDestroyDescriptorSetLayout vkDestroyDescriptorSetLayout_ = nullptr;
    PFN_vkCreateDescriptorPool vkCreateDescriptorPool_ = nullptr;
    PFN_vkDestroyDescriptorPool vkDestroyDescriptorPool_ = nullptr;
    PFN_vkAllocateDescriptorSets vkAllocateDescriptorSets_ = nullptr;
    PFN_vkUpdateDescriptorSets vkUpdateDescriptorSets_ = nullptr;
    PFN_vkCreateSampler vkCreateSampler_ = nullptr;
    PFN_vkDestroySampler vkDestroySampler_ = nullptr;
    PFN_vkCreatePipelineCache vkCreatePipelineCache_ = nullptr;
    PFN_vkDestroyPipelineCache vkDestroyPipelineCache_ = nullptr;
    PFN_vkGetPipelineCacheData vkGetPipelineCacheData_ = nullptr;
    VkPipelineCache pipelineCache_ = VK_NULL_HANDLE;
    std::wstring pipelineCachePath_;
    bool pipelineCacheDirty_ = false;

    void LoadPipelineCacheFromDisk() {
        if (!vkCreatePipelineCache_ || !vkDestroyPipelineCache_) return;
        // Diagnostic isolation only: never erase or overwrite the user's disk cache.
        wchar_t mode[16]{};
        if(GetEnvironmentVariableW(L"BLACK_VK_PIPELINE_CACHE_MODE",mode,16)){
            if(std::wcscmp(mode,L"off")==0)return;
            if(std::wcscmp(mode,L"empty")==0){
                VkPipelineCacheCreateInfo empty{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
                vkCreatePipelineCache_(device_,&empty,nullptr,&pipelineCache_);
                return;
            }
        }
        wchar_t localAppData[MAX_PATH]{};
        if (!GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, MAX_PATH)) return;
        std::wstring dir = std::wstring(localAppData) + L"\\BlackEngine";
        CreateDirectoryW(dir.c_str(), nullptr);
        dir += L"\\pso_cache";
        CreateDirectoryW(dir.c_str(), nullptr);
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties_(physicalDevice_, &props);
        wchar_t fileName[128]{};
        swprintf_s(fileName, L"\\vulkan_%04x_%04x.bin", props.vendorID, props.deviceID);
        pipelineCachePath_ = dir + fileName;

        std::vector<std::uint8_t> initialData;
        HANDLE file = CreateFileW(pipelineCachePath_.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            LARGE_INTEGER size{};
            if (GetFileSizeEx(file, &size) && size.QuadPart > 0 && size.QuadPart < (32ll << 20)) {
                initialData.resize(static_cast<std::size_t>(size.QuadPart));
                DWORD read = 0;
                if (!ReadFile(file, initialData.data(), static_cast<DWORD>(size.QuadPart), &read, nullptr) ||
                    read != static_cast<DWORD>(size.QuadPart)) {
                    initialData.clear();
                }
            }
            CloseHandle(file);
        }
        VkPipelineCacheCreateInfo cacheInfo{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
        if (!initialData.empty()) {
            cacheInfo.initialDataSize = initialData.size();
            cacheInfo.pInitialData = initialData.data();
        }
        if (vkCreatePipelineCache_(device_, &cacheInfo, nullptr, &pipelineCache_) != VK_SUCCESS &&
            !initialData.empty()) {
            // Incompatible or corrupt disk cache: fall back cleanly to an empty cache.
            VkPipelineCacheCreateInfo emptyInfo{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
            vkCreatePipelineCache_(device_, &emptyInfo, nullptr, &pipelineCache_);
        }
    }

    void SavePipelineCacheToDisk() {
        if (!pipelineCache_ || !vkGetPipelineCacheData_ || !pipelineCacheDirty_ || pipelineCachePath_.empty()) return;
        std::size_t bytes = 0;
        if (vkGetPipelineCacheData_(device_, pipelineCache_, &bytes, nullptr) != VK_SUCCESS ||
            bytes == 0 || bytes > (32ull << 20)) return;
        std::vector<std::uint8_t> data(bytes);
        if (vkGetPipelineCacheData_(device_, pipelineCache_, &bytes, data.data()) != VK_SUCCESS) return;
        HANDLE file = CreateFileW(pipelineCachePath_.c_str(), GENERIC_WRITE, 0, nullptr,
                                  CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteFile(file, data.data(), static_cast<DWORD>(bytes), &written, nullptr);
            CloseHandle(file);
        }
        pipelineCacheDirty_ = false;
    }
    PFN_vkDestroyPipeline vkDestroyPipeline_ = nullptr;
    PFN_vkCreatePipelineLayout vkCreatePipelineLayout_ = nullptr;
    PFN_vkDestroyPipelineLayout vkDestroyPipelineLayout_ = nullptr;
    PFN_vkCreateSwapchainKHR vkCreateSwapchainKHR_ = nullptr;
    PFN_vkDestroySwapchainKHR vkDestroySwapchainKHR_ = nullptr;
    PFN_vkGetSwapchainImagesKHR vkGetSwapchainImagesKHR_ = nullptr;
    PFN_vkAcquireNextImageKHR vkAcquireNextImageKHR_ = nullptr;
    PFN_vkQueuePresentKHR vkQueuePresentKHR_ = nullptr;
    PFN_vkQueueSubmit vkQueueSubmit_ = nullptr;
    PFN_vkCreateSemaphore vkCreateSemaphore_ = nullptr;
    PFN_vkGetSemaphoreCounterValue vkGetSemaphoreCounterValue_=nullptr;
    PFN_vkWaitSemaphores vkWaitSemaphores_=nullptr;
    PFN_vkCreateFence vkCreateFence_ = nullptr;
    PFN_vkWaitForFences vkWaitForFences_ = nullptr;
    PFN_vkGetFenceStatus vkGetFenceStatus_ = nullptr;
    PFN_vkResetFences vkResetFences_ = nullptr;
    PFN_vkResetCommandBuffer vkResetCommandBuffer_ = nullptr;
    PFN_vkCreateQueryPool vkCreateQueryPool_ = nullptr;
    PFN_vkDestroyQueryPool vkDestroyQueryPool_ = nullptr;
    PFN_vkCmdResetQueryPool vkCmdResetQueryPool_ = nullptr;
    PFN_vkCmdWriteTimestamp vkCmdWriteTimestamp_ = nullptr;
    PFN_vkGetQueryPoolResults vkGetQueryPoolResults_ = nullptr;
    PFN_vkBeginCommandBuffer vkBeginCommandBuffer_ = nullptr;
    PFN_vkEndCommandBuffer vkEndCommandBuffer_ = nullptr;
    PFN_vkCmdBeginRendering vkCmdBeginRendering_ = nullptr;
    PFN_vkCmdEndRendering vkCmdEndRendering_ = nullptr;
    PFN_vkCmdSetViewport vkCmdSetViewport_ = nullptr;
    PFN_vkCmdSetScissor vkCmdSetScissor_ = nullptr;
    PFN_vkCmdBindPipeline vkCmdBindPipeline_ = nullptr;
    PFN_vkCmdBindDescriptorSets vkCmdBindDescriptorSets_ = nullptr;
    PFN_vkCmdDispatch vkCmdDispatch_ = nullptr;
    PFN_vkCmdDispatchIndirect vkCmdDispatchIndirect_ = nullptr;
    PFN_vkCmdDrawIndexedIndirect vkCmdDrawIndexedIndirect_ = nullptr;
    PFN_vkCmdDrawIndexedIndirectCount vkCmdDrawIndexedIndirectCount_ = nullptr;
    PFN_vkCmdPushConstants vkCmdPushConstants_ = nullptr;
    PFN_vkCmdBindVertexBuffers vkCmdBindVertexBuffers_ = nullptr;
    PFN_vkCmdBindIndexBuffer vkCmdBindIndexBuffer_ = nullptr;
    PFN_vkCmdDrawIndexed vkCmdDrawIndexed_ = nullptr;
    PFN_vkCmdPipelineBarrier vkCmdPipelineBarrier_ = nullptr;
    PFN_vkCmdCopyImageToBuffer vkCmdCopyImageToBuffer_ = nullptr;
    PFN_vkCmdCopyBufferToImage vkCmdCopyBufferToImage_ = nullptr;
    PFN_vkFreeCommandBuffers vkFreeCommandBuffers_ = nullptr;
    PFN_vkDeviceWaitIdle vkDeviceWaitIdle_ = nullptr;
};

} // namespace

std::unique_ptr<IDevice> CreateVulkanDevice(const DeviceDesc& desc, std::string& outError) {
    auto device = std::make_unique<VulkanDevice>();
    if (!device->Initialize(desc)) {
        outError = device->LastError();
        return nullptr;
    }
    return device;
}

} // namespace black::rhi
