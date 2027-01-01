cmake_minimum_required(VERSION 3.25)
project(BlackEngine VERSION 0.1.0 LANGUAGES CXX)
include(cmake/BlackPhysics2D.cmake)
option(BLACK_ENGINE_CPU_ONLY "Build the portable CPU research subset" OFF)
option(BLACK_ENGINE_REQUIRE_NATIVE_GRAPHICS "Fail rather than silently selecting CPU-only research when native graphics is requested" OFF)
include(cmake/BlackPlatformQualification.cmake)
black_validate_native_graphics("${WIN32}" "${BLACK_ENGINE_CPU_ONLY}" "${BLACK_ENGINE_REQUIRE_NATIVE_GRAPHICS}")
option(BLACK_ENGINE_CHECK_VULKAN_HEADERS "Check Vulkan SDK headers in the CPU research build" OFF)
option(BLACK_ENGINE_FAST_VULKAN_DEV_BUILD "Use /O1 for the large MSVC Vulkan backend during local iteration" OFF)
# MSVC's compiler PDB server can otherwise reject independent target builds
# with C1041 when multiple compiler processes touch their vc*.pdb files.
# /FS serializes PDB writes without disabling parallel compilation.
if(MSVC)
    add_compile_options(/FS)
endif()

include(CTest)
# Black Echo is a device-independent CPU subsystem, available in both
# native and portable configurations without an audio SDK.
add_library(black_echo STATIC engine/black_echo.cpp engine/black_echo_control.cpp engine/black_echo_spatial.cpp engine/black_echo_wav.cpp)
target_compile_features(black_echo PUBLIC cxx_std_23)
target_include_directories(black_echo PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set_target_properties(black_echo PROPERTIES CXX_EXTENSIONS OFF)
if(BUILD_TESTING)
    find_package(Threads REQUIRED)
    add_executable(black_echo_tests tests/black_echo_tests.cpp)
    target_link_libraries(black_echo_tests PRIVATE black_echo Threads::Threads)
    set_target_properties(black_echo_tests PROPERTIES CXX_EXTENSIONS OFF)
    add_test(NAME black_echo COMMAND black_echo_tests)
    set_tests_properties(black_echo PROPERTIES TIMEOUT 20 LABELS "cpu;audio")
    add_executable(black_echo_wav_tests tests/black_echo_wav_tests.cpp)
    target_link_libraries(black_echo_wav_tests PRIVATE black_echo Threads::Threads)
    set_target_properties(black_echo_wav_tests PROPERTIES CXX_EXTENSIONS OFF)
    add_test(NAME black_echo_wav COMMAND black_echo_wav_tests)
    set_tests_properties(black_echo_wav PROPERTIES TIMEOUT 20 LABELS "cpu;audio")
endif()
# WASAPI is Windows-only, even for the CPU-only configuration. The actual
# device smoke is deliberately opt-in (black_echo_wasapi_tests --device).
if(WIN32)
    add_library(black_echo_wasapi STATIC engine/black_echo_wasapi.cpp)
    target_link_libraries(black_echo_wasapi PUBLIC black_echo PRIVATE ole32)
    set_target_properties(black_echo_wasapi PROPERTIES CXX_EXTENSIONS OFF)
    target_compile_definitions(black_echo_wasapi PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    if(MSVC)
        target_compile_options(black_echo_wasapi PRIVATE /W4 /permissive- /Zc:__cplusplus /EHsc)
    endif()
    if(BUILD_TESTING)
        add_executable(black_echo_wasapi_tests tests/black_echo_wasapi_tests.cpp)
        target_link_libraries(black_echo_wasapi_tests PRIVATE black_echo_wasapi Threads::Threads)
        set_target_properties(black_echo_wasapi_tests PROPERTIES CXX_EXTENSIONS OFF)
        add_test(NAME black_echo_wasapi_contract COMMAND black_echo_wasapi_tests)
        set_tests_properties(black_echo_wasapi_contract PROPERTIES TIMEOUT 20 LABELS "cpu;audio")
    endif()
endif()
include(cmake/BlackAssetImport.cmake)
include(cmake/BlackHorizonCpuSources.cmake)
if(NOT WIN32 OR BLACK_ENGINE_CPU_ONLY)
    message(STATUS "Black Engine: CPU research subset only; native graphics application currently requires Windows")
    if(BLACK_ENGINE_CHECK_VULKAN_HEADERS)
        include(cmake/FindBlackVulkanHeaders.cmake)
        black_find_vulkan_headers()
    endif()
    include(cmake/PortableResearch.cmake)
    return()
endif()
enable_language(RC)

add_library(black_geometry_validation STATIC
    engine/geometry_validation.cpp
)
target_compile_features(black_geometry_validation PUBLIC cxx_std_23)
target_include_directories(black_geometry_validation PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set_target_properties(black_geometry_validation PROPERTIES CXX_EXTENSIONS OFF)

add_library(black_horizon STATIC ${BLACK_HORIZON_CPU_SOURCES})
target_compile_features(black_horizon PUBLIC cxx_std_23)
target_include_directories(black_horizon PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set_target_properties(black_horizon PROPERTIES CXX_EXTENSIONS OFF)

add_library(black_math STATIC engine/black_math.cpp engine/camera.cpp engine/scene.cpp engine/bsx_asset.cpp engine/black_horizon_gi_scene.cpp)
target_compile_features(black_math PUBLIC cxx_std_23)
target_include_directories(black_math PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set_target_properties(black_math PROPERTIES CXX_EXTENSIONS OFF)
# scene.cpp validates meshes and now owns Horizon scene-lighting state.
# Both dependencies are part of black_math's public Scene surface.
target_link_libraries(black_math PUBLIC black_geometry_validation black_horizon)
include(cmake/BlackIntelligence.cmake)
include(cmake/BlackBvgCpuTests.cmake)

include(cmake/BlackMeshCpuTargets.cmake)

add_library(black_mesh_gpu_page_cache STATIC engine/black_mesh_gpu_page_cache.cpp)
target_compile_features(black_mesh_gpu_page_cache PUBLIC cxx_std_23)
target_include_directories(black_mesh_gpu_page_cache PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
target_link_libraries(black_mesh_gpu_page_cache PUBLIC black_mesh_gpu_lod black_mesh_page_residency)
set_target_properties(black_mesh_gpu_page_cache PROPERTIES CXX_EXTENSIONS OFF)
add_library(black_mesh_virtual_geometry_runtime STATIC engine/black_mesh_virtual_geometry_runtime.cpp engine/black_mesh_page_skin.cpp)
target_compile_features(black_mesh_virtual_geometry_runtime PUBLIC cxx_std_23)
target_include_directories(black_mesh_virtual_geometry_runtime PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
target_link_libraries(black_mesh_virtual_geometry_runtime PUBLIC black_mesh_streaming_runtime black_mesh_gpu_page_cache black_skin_deform)
set_target_properties(black_mesh_virtual_geometry_runtime PROPERTIES CXX_EXTENSIONS OFF)
add_library(black_frame_graph STATIC engine/frame_graph.cpp)
target_compile_features(black_frame_graph PUBLIC cxx_std_23)
target_include_directories(black_frame_graph PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set_target_properties(black_frame_graph PROPERTIES CXX_EXTENSIONS OFF)

# H3.6B-003 weather graph declarations remain separate from the renderer.
add_library(black_horizon_weather_graph STATIC engine/black_horizon_weather_graph.cpp)
target_compile_features(black_horizon_weather_graph PUBLIC cxx_std_23)
target_include_directories(black_horizon_weather_graph PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
target_link_libraries(black_horizon_weather_graph PUBLIC black_frame_graph)
set_target_properties(black_horizon_weather_graph PROPERTIES CXX_EXTENSIONS OFF)

add_library(black_renderer STATIC engine/renderer.cpp engine/render_material_upload.cpp)
target_compile_features(black_renderer PUBLIC cxx_std_23)
target_include_directories(black_renderer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set_target_properties(black_renderer PROPERTIES CXX_EXTENSIONS OFF)
target_compile_definitions(black_renderer PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(black_renderer PRIVATE /W4 /permissive- /Zc:__cplusplus /EHsc)
target_link_libraries(black_renderer PUBLIC black_math black_mesh_clusters black_mesh_culling black_mesh_lod_runtime black_mesh_gpu_lod PRIVATE black_rhi black_frame_graph black_mesh_virtual_geometry_runtime black_mesh_hzb_gpu black_horizon black_skin_deform)

add_library(black_diagnostics STATIC engine/process_diagnostics.cpp)
target_compile_features(black_diagnostics PUBLIC cxx_std_23)
target_include_directories(black_diagnostics PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set_target_properties(black_diagnostics PROPERTIES CXX_EXTENSIONS OFF)
target_compile_definitions(black_diagnostics PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(black_diagnostics PRIVATE /W4 /permissive- /Zc:__cplusplus /EHsc)
target_link_libraries(black_diagnostics PUBLIC black_math PRIVATE pdh dxgi)

add_library(black_crash_diagnostics STATIC engine/crash_diagnostics.cpp)
target_compile_features(black_crash_diagnostics PUBLIC cxx_std_23)
target_include_directories(black_crash_diagnostics PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set_target_properties(black_crash_diagnostics PROPERTIES CXX_EXTENSIONS OFF)
target_compile_definitions(black_crash_diagnostics PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(black_crash_diagnostics PRIVATE /W4 /permissive- /Zc:__cplusplus /EHsc)

# The exact precompiled DXBC header is stored as a deterministic ZIP instead of
# 17 MB of duplicated textual byte values. No runtime extraction or compiler
# installation is needed; both native consumers use the verified build output.
set(BLACK_D3D12_DXBC_ARCHIVE "${CMAKE_CURRENT_SOURCE_DIR}/engine/shaders/generated/black_d3d12_builtin_bytecode.zip")
set(BLACK_D3D12_DXBC_HEADER "${CMAKE_CURRENT_BINARY_DIR}/black_d3d12_builtin_bytecode.h")
add_custom_command(
    OUTPUT "${BLACK_D3D12_DXBC_HEADER}"
    BYPRODUCTS "${BLACK_D3D12_DXBC_HEADER}.sha256"
    COMMAND "${CMAKE_COMMAND}" "-DARCHIVE=${BLACK_D3D12_DXBC_ARCHIVE}"
            "-DDESTINATION=${CMAKE_CURRENT_BINARY_DIR}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/ExtractBlackD3D12Bytecode.cmake"
    DEPENDS "${BLACK_D3D12_DXBC_ARCHIVE}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/ExtractBlackD3D12Bytecode.cmake"
    VERBATIM
    COMMENT "Materialize and verify offline D3D12 shader bytecode")
add_custom_target(black_d3d12_bytecode_extract DEPENDS "${BLACK_D3D12_DXBC_HEADER}")

# Canonical Vulkan binaries are the single tracked bytecode representation.
# Materialize the C++ word arrays only in the build tree. Existing source-only
# generated headers still resolve through the engine/shaders include path.
set(BLACK_SPIRV_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/engine/shaders")
set(BLACK_SPIRV_BUILD_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(GLOB BLACK_SPIRV_MODULES CONFIGURE_DEPENDS "${BLACK_SPIRV_SOURCE_DIR}/*.spv")
set(BLACK_SPIRV_HEADERS)
foreach(_module IN LISTS BLACK_SPIRV_MODULES)
    get_filename_component(_stem "${_module}" NAME_WE)
    if(_stem STREQUAL "black_horizon_lit")
        set(_stem black_horizon_lit_frag)
    endif()
    list(APPEND BLACK_SPIRV_HEADERS "${BLACK_SPIRV_BUILD_DIR}/${_stem}.h")
endforeach()
add_custom_command(
    OUTPUT ${BLACK_SPIRV_HEADERS}
    COMMAND "${CMAKE_COMMAND}" "-DSHADERS=${BLACK_SPIRV_SOURCE_DIR}"
            "-DOUTPUT_DIR=${BLACK_SPIRV_BUILD_DIR}" -DTOUCH_OUTPUTS=ON
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/MaterializeBlackSpirvHeaders.cmake"
    DEPENDS ${BLACK_SPIRV_MODULES} "${CMAKE_CURRENT_SOURCE_DIR}/cmake/MaterializeBlackSpirvHeaders.cmake"
    VERBATIM
    COMMENT "Materialize canonical offline Vulkan shader words")
add_custom_target(black_spirv_headers DEPENDS ${BLACK_SPIRV_HEADERS})

add_library(black_rhi STATIC
    engine/rhi/rhi_capabilities.cpp
    engine/rhi/rhi_device.cpp
    engine/rhi/rhi_d3d11.cpp
    engine/rhi/rhi_d3d9.cpp
    engine/rhi/rhi_d3d12.cpp
    engine/rhi/rhi_vulkan.cpp
    engine/rhi/rhi_opengl.cpp
    # The WebGL/WebGL1/WebGPU backends compile only in the WASM targets
    # (tools/browser/build_wasm*.ps1) — GLES/gl3 + emscripten headers live in
    # the emscripten sysroot, not the native SDK include path.
)
target_compile_features(black_rhi PUBLIC cxx_std_23)
target_include_directories(black_rhi PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
target_include_directories(black_rhi PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
add_dependencies(black_rhi black_d3d12_bytecode_extract black_spirv_headers)
set_target_properties(black_rhi PROPERTIES CXX_EXTENSIONS OFF)
target_compile_definitions(black_rhi PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(black_rhi PRIVATE /W4 /permissive- /Zc:__cplusplus /EHsc)
target_link_libraries(black_rhi PRIVATE d3d12 d3d11 d3d9 dxgi dxguid d3dcompiler opengl32 black_crash_diagnostics)

# Discover Vulkan through CMake or a user-supplied header-only SDK.
# Native RHI loads the Vulkan loader dynamically; no import library is required.
include(cmake/FindBlackVulkanHeaders.cmake)
black_find_vulkan_headers()
# Stage only Vulkan ABI headers, avoiding unrelated Android NDK sysroot headers.
file(COPY "${BLACK_VULKAN_INCLUDE}/vulkan/vulkan_core.h"
          "${BLACK_VULKAN_INCLUDE}/vulkan/vk_platform.h"
     DESTINATION "${CMAKE_BINARY_DIR}/vulkan-platform/include/vulkan")
if(IS_DIRECTORY "${BLACK_VULKAN_INCLUDE}/vk_video")
    file(COPY "${BLACK_VULKAN_INCLUDE}/vk_video/"
         DESTINATION "${CMAKE_BINARY_DIR}/vulkan-platform/include/vk_video"
         FILES_MATCHING PATTERN "*.h")
endif()
target_include_directories(black_rhi PRIVATE "${CMAKE_BINARY_DIR}/vulkan-platform/include")
target_include_directories(black_rhi PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/engine/shaders)
if(MSVC AND BLACK_ENGINE_FAST_VULKAN_DEV_BUILD)
    # Explicit developer option only: default Release optimization is unchanged.
    set_property(SOURCE engine/rhi/rhi_vulkan.cpp APPEND PROPERTY COMPILE_OPTIONS /O1)
endif()

add_library(black_skin_gpu STATIC engine/skin_gpu.cpp)
target_compile_features(black_skin_gpu PUBLIC cxx_std_23)
target_include_directories(black_skin_gpu PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
target_link_libraries(black_skin_gpu PUBLIC black_skin_deform black_rhi)
set_target_properties(black_skin_gpu PROPERTIES CXX_EXTENSIONS OFF)
if(BUILD_TESTING)
    add_executable(skin_gpu_scale_benchmark tests/skin_gpu_scale_benchmark.cpp)
    target_link_libraries(skin_gpu_scale_benchmark PRIVATE black_skin_gpu black_math user32 gdi32)
    add_executable(skin_gpu_resident_tests tests/skin_gpu_resident_tests.cpp)
    target_link_libraries(skin_gpu_resident_tests PRIVATE black_skin_gpu black_math user32 gdi32)
    add_test(NAME skin_resident_d3d12 COMMAND skin_gpu_resident_tests d3d12)
    add_test(NAME skin_resident_vulkan COMMAND skin_gpu_resident_tests vulkan)
    set_tests_properties(skin_resident_d3d12 skin_resident_vulkan PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    add_executable(skin_gpu_tests tests/skin_gpu_tests.cpp)
    target_link_libraries(skin_gpu_tests PRIVATE black_skin_gpu black_math user32 gdi32)
    add_test(NAME skin_gpu_d3d12 COMMAND skin_gpu_tests d3d12)
    add_test(NAME skin_gpu_vulkan COMMAND skin_gpu_tests vulkan)
    add_test(NAME skin_gpu_warp COMMAND skin_gpu_tests d3d12 warp)
    set_tests_properties(skin_gpu_d3d12 skin_gpu_vulkan skin_gpu_warp PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 90 RUN_SERIAL TRUE)
endif()


add_library(black_mesh_hzb_gpu STATIC engine/black_mesh_hzb_gpu.cpp)
target_compile_features(black_mesh_hzb_gpu PUBLIC cxx_std_23)
target_include_directories(black_mesh_hzb_gpu PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
target_link_libraries(black_mesh_hzb_gpu PUBLIC black_mesh_hzb black_rhi)
set_target_properties(black_mesh_hzb_gpu PROPERTIES CXX_EXTENSIONS OFF)

if(BUILD_TESTING)
    add_executable(geometry_validation_tests
        tests/geometry_validation_tests.cpp
    )
    target_link_libraries(geometry_validation_tests PRIVATE black_geometry_validation)
    add_test(NAME geometry_validation COMMAND geometry_validation_tests)
    add_executable(horizon_baked_sky_contract_tests tests/horizon_baked_sky_contract_tests.cpp)
    target_include_directories(horizon_baked_sky_contract_tests PRIVATE engine)
    target_compile_features(horizon_baked_sky_contract_tests PRIVATE cxx_std_20)
    add_test(NAME horizon_baked_sky_contract COMMAND horizon_baked_sky_contract_tests)
    add_executable(baked_sky_editor_tests tests/baked_sky_editor_tests.cpp)
    target_include_directories(baked_sky_editor_tests PRIVATE engine)
    target_compile_features(baked_sky_editor_tests PRIVATE cxx_std_20)
    add_test(NAME baked_sky_editor COMMAND baked_sky_editor_tests)


    add_executable(black_math_tests tests/black_math_tests.cpp)
    target_link_libraries(black_math_tests PRIVATE black_math)
    add_test(NAME black_math COMMAND black_math_tests)
    add_test(NAME black_math_bounds
        COMMAND ${CMAKE_COMMAND} -DTEST_EXE=$<TARGET_FILE:black_math_tests>
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_mat4_bounds_ctest.cmake)
    set_tests_properties(black_math_bounds PROPERTIES TIMEOUT 30)

    add_executable(camera_tests tests/camera_tests.cpp)
    target_link_libraries(camera_tests PRIVATE black_math)
    add_test(NAME camera COMMAND camera_tests)

    add_executable(mesh_tests tests/mesh_tests.cpp)
    target_link_libraries(mesh_tests PRIVATE black_math)
    add_test(NAME mesh_ownership COMMAND mesh_tests)

    add_executable(mesh_obj_import_tests tests/mesh_obj_import_tests.cpp)
    target_compile_definitions(mesh_obj_import_tests PRIVATE
        BLACK_ENGINE_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(mesh_obj_import_tests PRIVATE
        black_mesh_obj_import
        black_mesh_lod_runtime
        black_mesh_gpu_lod
        black_mesh_page_residency)
    add_test(NAME mesh_obj_import COMMAND mesh_obj_import_tests)
    # Native CPU Scene bridge test: separately qualify runtime ownership and
    # mesh validation; no GPU/image or full Linux Scene parity is implied.
    add_executable(asset_scene_acceptance_tests tests/asset_scene_acceptance_tests.cpp)
    target_compile_definitions(asset_scene_acceptance_tests PRIVATE BLACK_ENGINE_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(asset_scene_acceptance_tests PRIVATE black_asset_import black_math)
    add_test(NAME asset_scene_acceptance COMMAND asset_scene_acceptance_tests)


    add_executable(black_horizon_tests tests/black_horizon_tests.cpp)
target_link_libraries(black_horizon_tests PRIVATE black_horizon)
add_test(NAME black_horizon COMMAND black_horizon_tests)
    add_executable(black_horizon_shadow_pages_tests tests/black_horizon_shadow_pages_tests.cpp)
    target_link_libraries(black_horizon_shadow_pages_tests PRIVATE black_horizon)
    add_test(NAME black_horizon_shadow_pages COMMAND black_horizon_shadow_pages_tests)
    add_executable(renderer_shadow_caster_identity_tests tests/renderer_shadow_caster_identity_tests.cpp)
    target_link_libraries(renderer_shadow_caster_identity_tests PRIVATE black_math black_horizon)
    add_test(NAME renderer_shadow_caster_identity COMMAND renderer_shadow_caster_identity_tests)
    add_executable(black_horizon_local_shadow_tests tests/black_horizon_local_shadow_tests.cpp)
    target_link_libraries(black_horizon_local_shadow_tests PRIVATE black_horizon)
    add_test(NAME black_horizon_local_shadow COMMAND black_horizon_local_shadow_tests)
    add_executable(black_horizon_gi_reference_tests tests/black_horizon_gi_reference_tests.cpp)
    target_link_libraries(black_horizon_gi_reference_tests PRIVATE black_horizon)
    add_test(NAME black_horizon_gi_reference COMMAND black_horizon_gi_reference_tests)
    add_executable(black_horizon_gi_probes_tests tests/black_horizon_gi_probes_tests.cpp)
    target_link_libraries(black_horizon_gi_probes_tests PRIVATE black_horizon)
    add_test(NAME black_horizon_gi_probes COMMAND black_horizon_gi_probes_tests)
    add_executable(black_horizon_gi_scene_tests tests/black_horizon_gi_scene_tests.cpp)
    target_link_libraries(black_horizon_gi_scene_tests PRIVATE black_math)
    add_test(NAME black_horizon_gi_scene COMMAND black_horizon_gi_scene_tests)
    add_executable(black_horizon_gi_surface_table_tests tests/black_horizon_gi_surface_table_tests.cpp)
    target_link_libraries(black_horizon_gi_surface_table_tests PRIVATE black_horizon)
    add_test(NAME black_horizon_gi_surface_table COMMAND black_horizon_gi_surface_table_tests)
    add_executable(black_horizon_gi_update_tests tests/black_horizon_gi_update_tests.cpp)
    target_link_libraries(black_horizon_gi_update_tests PRIVATE black_horizon)
    add_test(NAME black_horizon_gi_update COMMAND black_horizon_gi_update_tests)
    add_executable(black_horizon_gi_pipeline_schedule_tests tests/black_horizon_gi_pipeline_schedule_tests.cpp)
    target_link_libraries(black_horizon_gi_pipeline_schedule_tests PRIVATE black_horizon)
    add_test(NAME black_horizon_gi_pipeline_schedule COMMAND black_horizon_gi_pipeline_schedule_tests)
    add_executable(black_horizon_clustered_lighting_tests tests/black_horizon_clustered_lighting_tests.cpp)
    target_link_libraries(black_horizon_clustered_lighting_tests PRIVATE black_horizon)
    add_test(NAME black_horizon_clustered_lighting COMMAND black_horizon_clustered_lighting_tests)
    add_executable(black_horizon_lighting_cloud_optimization_tests tests/black_horizon_lighting_cloud_optimization_tests.cpp)
    target_link_libraries(black_horizon_lighting_cloud_optimization_tests PRIVATE black_horizon)
    add_test(NAME black_horizon_lighting_cloud_optimization COMMAND black_horizon_lighting_cloud_optimization_tests)
    add_executable(black_deferred_light_lists_tests tests/black_deferred_light_lists_tests.cpp)
    target_link_libraries(black_deferred_light_lists_tests PRIVATE black_horizon)
    add_test(NAME black_deferred_light_lists COMMAND black_deferred_light_lists_tests)


    add_executable(black_horizon_atmosphere_tests
        tests/black_horizon_atmosphere_tests.cpp)
    target_link_libraries(black_horizon_atmosphere_tests PRIVATE black_horizon)
    add_test(NAME black_horizon_atmosphere COMMAND black_horizon_atmosphere_tests)

    add_executable(black_horizon_weather_foundation_tests tests/black_horizon_weather_foundation_tests.cpp)
    target_link_libraries(black_horizon_weather_foundation_tests PRIVATE black_math)
    add_test(NAME black_horizon_weather_foundation COMMAND black_horizon_weather_foundation_tests)

    add_executable(black_horizon_weather_composition_tests tests/black_horizon_weather_composition_tests.cpp)
    target_link_libraries(black_horizon_weather_composition_tests PRIVATE black_horizon)
    add_test(NAME black_horizon_weather_composition COMMAND black_horizon_weather_composition_tests)

    add_executable(black_horizon_weather_graph_tests tests/black_horizon_weather_graph_tests.cpp)
    target_link_libraries(black_horizon_weather_graph_tests PRIVATE black_horizon_weather_graph)
    add_test(NAME black_horizon_weather_graph COMMAND black_horizon_weather_graph_tests)

    add_executable(black_horizon_environment_asset_tests
        tests/black_horizon_environment_asset_tests.cpp)
    target_link_libraries(black_horizon_environment_asset_tests PRIVATE black_horizon)
    add_test(NAME black_horizon_environment_asset COMMAND black_horizon_environment_asset_tests)

    add_executable(material_asset_tests tests/material_asset_tests.cpp)
    target_link_libraries(material_asset_tests PRIVATE black_math black_geometry_validation)
    add_test(NAME material_asset COMMAND material_asset_tests)

    add_executable(black_horizon_textured_pbr_tests tests/black_horizon_textured_pbr_tests.cpp)
    target_link_libraries(black_horizon_textured_pbr_tests PRIVATE black_horizon)
    add_test(NAME black_horizon_textured_pbr COMMAND black_horizon_textured_pbr_tests)

    add_executable(black_horizon_rgbe_tests tests/black_horizon_rgbe_tests.cpp)
    target_link_libraries(black_horizon_rgbe_tests PRIVATE black_horizon)
    add_test(NAME black_horizon_rgbe COMMAND black_horizon_rgbe_tests)

    add_executable(black_horizon_normal_tests tests/black_horizon_normal_tests.cpp)
    target_link_libraries(black_horizon_normal_tests PRIVATE black_horizon black_math)
    add_test(NAME black_horizon_normal COMMAND black_horizon_normal_tests)

add_executable(scene_tests tests/scene_tests.cpp)
    target_link_libraries(scene_tests PRIVATE black_math black_geometry_validation black_echo)
    add_test(NAME scene COMMAND scene_tests)

    foreach(editor_test IN ITEMS scene_editor_viewport_math scene_editor_gizmo scene_editor_object_tags scene_editor_object_tags_integration)
        add_executable(${editor_test}_tests tests/${editor_test}_tests.cpp)
        target_compile_features(${editor_test}_tests PRIVATE cxx_std_23)
        target_include_directories(${editor_test}_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
        target_link_libraries(${editor_test}_tests PRIVATE black_math black_geometry_validation)
        add_test(NAME ${editor_test} COMMAND ${editor_test}_tests)
        set_tests_properties(${editor_test} PROPERTIES TIMEOUT 20 LABELS "cpu;editor")
    endforeach()


    add_executable(bsx_asset_tests tests/bsx_asset_tests.cpp)
    target_link_libraries(bsx_asset_tests PRIVATE black_math black_geometry_validation)
    add_test(NAME bsx_asset COMMAND bsx_asset_tests)

    add_executable(black_mesh_page_reader_tests tests/black_mesh_page_reader_tests.cpp)
    target_link_libraries(black_mesh_page_reader_tests PRIVATE black_mesh_streaming_runtime)
    add_test(NAME black_mesh_page_reader COMMAND black_mesh_page_reader_tests)

    add_executable(black_mesh_asset_tests tests/black_mesh_asset_tests.cpp)
    target_link_libraries(black_mesh_asset_tests PRIVATE black_mesh_gpu_lod black_mesh_page_residency black_mesh_page_reader black_mesh_streaming_runtime black_mesh_gpu_page_cache black_mesh_virtual_geometry_runtime black_rhi)
    add_test(NAME black_mesh_asset COMMAND black_mesh_asset_tests)
    set_tests_properties(black_mesh_asset PROPERTIES ENVIRONMENT "BLACK_ENGINE_ASSET_GPU_BACKEND=d3d12")
    add_test(NAME black_mesh_asset_vulkan COMMAND black_mesh_asset_tests)
    set_tests_properties(black_mesh_asset_vulkan PROPERTIES ENVIRONMENT "BLACK_ENGINE_ASSET_GPU_BACKEND=vulkan")
    add_test(NAME black_mesh_asset_warp COMMAND black_mesh_asset_tests)
    set_tests_properties(black_mesh_asset_warp PROPERTIES ENVIRONMENT "BLACK_ENGINE_ASSET_GPU_BACKEND=warp")
    add_executable(
        black_mesh_page_residency_tests
        tests/black_mesh_page_residency_tests.cpp
    )
    target_link_libraries(
        black_mesh_page_residency_tests
        PRIVATE
            black_mesh_page_residency
            black_mesh_lod_runtime
    )
    add_test(
        NAME black_mesh_page_residency
        COMMAND black_mesh_page_residency_tests
    )

    add_executable(black_mesh_clusters_tests tests/black_mesh_clusters_tests.cpp)
    target_link_libraries(black_mesh_clusters_tests PRIVATE black_mesh_clusters)
    add_test(NAME black_mesh_clusters COMMAND black_mesh_clusters_tests)
    add_executable(black_mesh_transform_tests tests/black_mesh_transform_tests.cpp)
    target_link_libraries(black_mesh_transform_tests PRIVATE black_mesh_clusters)
    add_test(NAME black_mesh_transform COMMAND black_mesh_transform_tests)
    add_executable(black_mesh_simplification_tests tests/black_mesh_simplification_tests.cpp)
    target_link_libraries(black_mesh_simplification_tests PRIVATE black_mesh_simplification)
    add_test(NAME black_mesh_simplification COMMAND black_mesh_simplification_tests)
    add_executable(black_mesh_geometric_error_tests tests/black_mesh_geometric_error_tests.cpp)
    target_link_libraries(black_mesh_geometric_error_tests PRIVATE black_mesh_geometric_error black_mesh_simplification)
    add_test(NAME black_mesh_geometric_error COMMAND black_mesh_geometric_error_tests)
    add_executable(black_mesh_parent_representation_tests tests/black_mesh_parent_representation_tests.cpp)
    target_link_libraries(black_mesh_parent_representation_tests PRIVATE black_mesh_parent_representation)
    add_test(NAME black_mesh_parent_representation COMMAND black_mesh_parent_representation_tests)
    add_executable(black_mesh_lod_hierarchy_tests tests/black_mesh_lod_hierarchy_tests.cpp)
    target_link_libraries(black_mesh_lod_hierarchy_tests PRIVATE black_mesh_lod_hierarchy)
    add_test(NAME black_mesh_lod_hierarchy COMMAND black_mesh_lod_hierarchy_tests)
    add_executable(black_mesh_lod_transition_tests tests/black_mesh_lod_transition_tests.cpp)
    target_link_libraries(black_mesh_lod_transition_tests PRIVATE black_mesh_lod_transition)
    add_test(NAME black_mesh_lod_transition COMMAND black_mesh_lod_transition_tests)
    add_executable(black_mesh_recursive_spatial_lod_tests tests/black_mesh_recursive_spatial_lod_tests.cpp)
    target_link_libraries(black_mesh_recursive_spatial_lod_tests PRIVATE black_mesh_recursive_spatial_lod black_mesh_hierarchy)
    add_test(NAME black_mesh_recursive_spatial_lod COMMAND black_mesh_recursive_spatial_lod_tests)
    add_executable(black_mesh_spatial_lod_tests tests/black_mesh_spatial_lod_tests.cpp)
    target_link_libraries(black_mesh_spatial_lod_tests PRIVATE black_mesh_spatial_lod black_mesh_lod_transition)
    add_test(NAME black_mesh_spatial_lod COMMAND black_mesh_spatial_lod_tests)
    add_executable(black_mesh_lod_selection_tests tests/black_mesh_lod_selection_tests.cpp)
    target_link_libraries(black_mesh_lod_selection_tests PRIVATE black_mesh_lod_selection)
    add_test(NAME black_mesh_lod_selection COMMAND black_mesh_lod_selection_tests)

    add_executable(black_mesh_lod_runtime_tests tests/black_mesh_lod_runtime_tests.cpp)
    target_link_libraries(black_mesh_lod_runtime_tests PRIVATE black_mesh_lod_runtime)
    add_test(NAME black_mesh_lod_runtime COMMAND black_mesh_lod_runtime_tests)
    add_executable(black_mesh_gpu_lod_tests tests/black_mesh_gpu_lod_tests.cpp)
    target_link_libraries(black_mesh_gpu_lod_tests PRIVATE black_mesh_gpu_lod)
    add_test(NAME black_mesh_gpu_lod COMMAND black_mesh_gpu_lod_tests)

    add_executable(black_mesh_shader_parity_tests tests/black_mesh_shader_parity_tests.cpp)
    target_include_directories(black_mesh_shader_parity_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/engine)
    target_compile_features(black_mesh_shader_parity_tests PRIVATE cxx_std_23)
    target_compile_definitions(black_mesh_shader_parity_tests PRIVATE
        BLACK_ENGINE_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME black_mesh_shader_parity COMMAND black_mesh_shader_parity_tests)
    add_executable(black_mesh_hierarchy_tests tests/black_mesh_hierarchy_tests.cpp)
    target_link_libraries(black_mesh_hierarchy_tests PRIVATE black_mesh_hierarchy)
    add_test(NAME black_mesh_hierarchy COMMAND black_mesh_hierarchy_tests)

    add_executable(black_mesh_culling_tests tests/black_mesh_culling_tests.cpp)
    target_link_libraries(black_mesh_culling_tests PRIVATE black_mesh_culling)
    add_test(NAME black_mesh_culling COMMAND black_mesh_culling_tests)

    add_executable(black_mesh_hzb_tests tests/black_mesh_hzb_tests.cpp)
    target_link_libraries(black_mesh_hzb_tests PRIVATE black_mesh_hzb)
    add_test(NAME black_mesh_hzb COMMAND black_mesh_hzb_tests)

    add_executable(black_horizon_light_transform_precision_tests tests/black_horizon_light_transform_precision_tests.cpp)
    target_link_libraries(black_horizon_light_transform_precision_tests PRIVATE black_math black_horizon black_rhi)
    add_test(NAME black_horizon_light_transform_precision_d3d12 COMMAND black_horizon_light_transform_precision_tests d3d12)
    add_test(NAME black_horizon_light_transform_precision_vulkan COMMAND black_horizon_light_transform_precision_tests vulkan)
    add_executable(black_horizon_shadow_receiver_tests tests/black_horizon_shadow_receiver_tests.cpp)
    target_link_libraries(black_horizon_shadow_receiver_tests PRIVATE black_horizon black_rhi)
    add_test(NAME black_horizon_shadow_receiver_d3d12 COMMAND black_horizon_shadow_receiver_tests d3d12)
    add_test(NAME black_horizon_shadow_receiver_vulkan COMMAND black_horizon_shadow_receiver_tests vulkan)
    add_executable(black_horizon_shadow_clipmap_tests tests/black_horizon_shadow_clipmap_tests.cpp)
    target_link_libraries(black_horizon_shadow_clipmap_tests PRIVATE black_math black_horizon black_rhi)
    add_test(NAME black_horizon_shadow_clipmap_d3d12 COMMAND black_horizon_shadow_clipmap_tests d3d12)
    add_test(NAME black_horizon_shadow_clipmap_vulkan COMMAND black_horizon_shadow_clipmap_tests vulkan)
    add_test(NAME black_horizon_shadow_depth_only_d3d12 COMMAND black_horizon_shadow_clipmap_tests d3d12 depth-only)
    add_test(NAME black_horizon_shadow_depth_only_vulkan COMMAND black_horizon_shadow_clipmap_tests vulkan depth-only)
    add_executable(black_horizon_shadow_atlas_receiver_tests tests/black_horizon_shadow_atlas_receiver_tests.cpp)
    target_link_libraries(black_horizon_shadow_atlas_receiver_tests PRIVATE black_horizon black_rhi)
    add_test(NAME black_horizon_shadow_atlas_receiver_d3d12 COMMAND black_horizon_shadow_atlas_receiver_tests d3d12)
    add_test(NAME black_horizon_shadow_atlas_receiver_vulkan COMMAND black_horizon_shadow_atlas_receiver_tests vulkan)
    add_executable(black_horizon_shadow_atlas_tests tests/black_horizon_shadow_atlas_tests.cpp)
    target_link_libraries(black_horizon_shadow_atlas_tests PRIVATE black_horizon black_rhi)
    add_test(NAME black_horizon_shadow_atlas_d3d12 COMMAND black_horizon_shadow_atlas_tests d3d12)
    add_test(NAME black_horizon_shadow_atlas_vulkan COMMAND black_horizon_shadow_atlas_tests vulkan)
    add_executable(black_horizon_shadow_raster_tests tests/black_horizon_shadow_raster_tests.cpp)
    target_link_libraries(black_horizon_shadow_raster_tests PRIVATE black_horizon black_rhi)
    add_test(NAME black_horizon_shadow_raster_d3d12 COMMAND black_horizon_shadow_raster_tests d3d12)
    add_test(NAME black_horizon_shadow_raster_vulkan COMMAND black_horizon_shadow_raster_tests vulkan)
    add_executable(black_horizon_local_light_raster_tests tests/black_horizon_local_light_raster_tests.cpp)
    target_link_libraries(black_horizon_local_light_raster_tests PRIVATE black_math black_horizon black_rhi)
    add_test(NAME black_horizon_local_light_raster_d3d12 COMMAND black_horizon_local_light_raster_tests d3d12)
    add_test(NAME black_horizon_local_light_raster_vulkan COMMAND black_horizon_local_light_raster_tests vulkan)
    add_executable(black_cloud_history_gpu_tests tests/black_cloud_history_gpu_tests.cpp)
    target_link_libraries(black_cloud_history_gpu_tests PRIVATE black_horizon black_rhi)
    add_test(NAME black_cloud_history_live_producer_d3d12 COMMAND black_cloud_history_gpu_tests d3d12 liveproducer)
    add_test(NAME black_cloud_history_live_producer_vulkan COMMAND black_cloud_history_gpu_tests vulkan liveproducer)
    add_test(NAME black_cloud_history_gpu_d3d12 COMMAND black_cloud_history_gpu_tests d3d12)
    add_test(NAME black_cloud_history_gpu_vulkan COMMAND black_cloud_history_gpu_tests vulkan)
    add_executable(black_fp32_replay_probe_tests tests/black_fp32_replay_probe_tests.cpp)
    target_link_libraries(black_fp32_replay_probe_tests PRIVATE black_horizon black_rhi)
    add_test(NAME black_fp32_replay_probe_vulkan COMMAND black_fp32_replay_probe_tests)
    add_test(NAME black_fp32_replay_fragment_vulkan COMMAND black_fp32_replay_probe_tests nvidia fragment)
    foreach(mode ubo nested mixed multi interleaved dependency)
        add_test(NAME black_fp32_replay_${mode}_vulkan COMMAND black_fp32_replay_probe_tests nvidia ${mode})
    endforeach()
    add_executable(black_cloud_solar_gpu_tests tests/black_cloud_solar_gpu_tests.cpp)
    target_link_libraries(black_cloud_solar_gpu_tests PRIVATE black_horizon black_rhi)
    add_test(NAME black_cloud_solar_gpu_d3d12 COMMAND black_cloud_solar_gpu_tests d3d12)
    add_test(NAME black_cloud_solar_gpu_vulkan COMMAND black_cloud_solar_gpu_tests vulkan)
    add_executable(black_horizon_clustered_gpu_tests tests/black_horizon_clustered_gpu_tests.cpp)
    target_link_libraries(black_horizon_clustered_gpu_tests PRIVATE black_horizon black_rhi)
    add_test(NAME black_horizon_clustered_gpu_d3d12 COMMAND black_horizon_clustered_gpu_tests d3d12)
    add_test(NAME black_horizon_clustered_gpu_vulkan COMMAND black_horizon_clustered_gpu_tests vulkan)
    add_executable(black_mesh_hzb_gpu_tests tests/black_mesh_hzb_gpu_tests.cpp)
    target_link_libraries(black_mesh_hzb_gpu_tests PRIVATE black_mesh_hzb_gpu black_rhi)
    add_test(NAME black_mesh_hzb_gpu_d3d12 COMMAND black_mesh_hzb_gpu_tests d3d12)
    add_test(NAME black_mesh_hzb_gpu_d3d12_1080p_production COMMAND black_mesh_hzb_gpu_tests d3d12)
    set_tests_properties(black_mesh_hzb_gpu_d3d12_1080p_production PROPERTIES ENVIRONMENT
        "BLACK_MESH_HZB_TEST_WIDTH=1920;BLACK_MESH_HZB_TEST_HEIGHT=1080;BLACK_MESH_HZB_TEST_NO_CAPTURE=1;BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1")
    add_test(NAME black_mesh_hzb_gpu_vulkan COMMAND black_mesh_hzb_gpu_tests vulkan)
    add_test(NAME black_mesh_hzb_query_warp COMMAND black_mesh_hzb_gpu_tests d3d12)
    set_tests_properties(black_mesh_hzb_query_warp PROPERTIES
        ENVIRONMENT "BLACK_ENGINE_GPU=warp;BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1"
        SKIP_RETURN_CODE 77 TIMEOUT 60 LABELS "software-graphics")
    add_test(NAME black_mesh_hzb_gpu_d3d12_odd_production COMMAND black_mesh_hzb_gpu_tests d3d12)
    set_tests_properties(black_mesh_hzb_gpu_d3d12_odd_production PROPERTIES ENVIRONMENT
        "BLACK_MESH_HZB_TEST_WIDTH=641;BLACK_MESH_HZB_TEST_HEIGHT=361;BLACK_MESH_HZB_TEST_NO_READBACK=1;BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1")
    set_tests_properties(black_mesh_hzb_gpu_d3d12 black_mesh_hzb_gpu_vulkan
        black_mesh_hzb_gpu_d3d12_1080p_production black_mesh_hzb_gpu_d3d12_odd_production PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 45)

    if(WIN32)
        add_executable(black_mesh_hierarchy_spike tools/benchmark/black_mesh_hierarchy_spike.cpp)
        target_compile_features(black_mesh_hierarchy_spike PRIVATE cxx_std_23)
        target_include_directories(black_mesh_hierarchy_spike PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/engine)
        target_link_libraries(black_mesh_hierarchy_spike PRIVATE black_mesh_hierarchy black_mesh_clusters)
        add_executable(black_mesh_spike tools/benchmark/black_mesh_spike.cpp)
        target_compile_features(black_mesh_spike PRIVATE cxx_std_23)
        target_include_directories(black_mesh_spike PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/engine)
        target_link_libraries(black_mesh_spike PRIVATE black_mesh_clusters)
        add_executable(black_mesh_culling_spike tools/benchmark/black_mesh_culling_spike.cpp)
        target_compile_features(black_mesh_culling_spike PRIVATE cxx_std_23)
        target_include_directories(black_mesh_culling_spike PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/engine)
        target_link_libraries(black_mesh_culling_spike PRIVATE black_mesh_culling)

        add_executable(black_mesh_10m_acceptance tools/benchmark/black_mesh_10m_acceptance.cpp)
        target_compile_features(black_mesh_10m_acceptance PRIVATE cxx_std_23)
        target_compile_definitions(black_mesh_10m_acceptance PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        target_compile_options(black_mesh_10m_acceptance PRIVATE /W4 /permissive- /Zc:__cplusplus /EHsc)
        target_include_directories(black_mesh_10m_acceptance PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/engine)
        target_link_libraries(black_mesh_10m_acceptance PRIVATE black_renderer black_diagnostics black_mesh_page_residency)

        add_executable(black_mesh_wireframe_lod_demo tools/demo/black_mesh_wireframe_lod_demo.cpp)
        target_compile_features(black_mesh_wireframe_lod_demo PRIVATE cxx_std_23)
        target_compile_definitions(black_mesh_wireframe_lod_demo PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        target_compile_options(black_mesh_wireframe_lod_demo PRIVATE /W4 /permissive- /Zc:__cplusplus /EHsc)
        target_include_directories(black_mesh_wireframe_lod_demo PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/engine)
        target_link_libraries(black_mesh_wireframe_lod_demo PRIVATE black_renderer black_mesh_page_residency user32 gdi32)

        add_executable(black_mesh_gpu_culling_spike tools/benchmark/black_mesh_gpu_culling_spike.cpp)
        target_compile_features(black_mesh_gpu_culling_spike PRIVATE cxx_std_23)
        target_compile_definitions(black_mesh_gpu_culling_spike PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        target_compile_options(black_mesh_gpu_culling_spike PRIVATE /W4 /permissive- /Zc:__cplusplus /EHsc)
        target_include_directories(black_mesh_gpu_culling_spike PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/engine ${CMAKE_CURRENT_SOURCE_DIR}/tests)
        target_link_libraries(black_mesh_gpu_culling_spike PRIVATE black_renderer black_rhi user32 gdi32)
        add_executable(black_mesh_simplification_spike tools/benchmark/black_mesh_simplification_spike.cpp)
        target_compile_features(black_mesh_simplification_spike PRIVATE cxx_std_23)
        target_include_directories(black_mesh_simplification_spike PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/engine)
        target_link_libraries(black_mesh_simplification_spike PRIVATE black_mesh_simplification)
    endif()

    add_executable(frame_graph_tests tests/frame_graph_tests.cpp)
    target_link_libraries(frame_graph_tests PRIVATE black_frame_graph)
    add_test(NAME frame_graph COMMAND frame_graph_tests)

    add_executable(frame_arena_tests tests/frame_arena_tests.cpp)
    target_include_directories(frame_arena_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/engine)
    target_compile_features(frame_arena_tests PRIVATE cxx_std_23)
    add_test(NAME frame_arena COMMAND frame_arena_tests)

    if(WIN32)
        # Black-Lab: native deterministic visual/chaos/replay/authoring harness.
        add_executable(black_lab_native tests/black_lab_native.cpp)
        target_include_directories(black_lab_native PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
        target_compile_features(black_lab_native PRIVATE cxx_std_23)
        target_compile_definitions(black_lab_native PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        target_link_libraries(black_lab_native PRIVATE black_renderer black_rhi user32 gdi32 psapi)
        # Black-Lab native CPU policy/physics probes (actual production classes).
        add_executable(black_lab_research_native tests/black_lab_research_native.cpp)
        target_compile_features(black_lab_research_native PRIVATE cxx_std_23)
        target_include_directories(black_lab_research_native PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/engine)
        target_link_libraries(black_lab_research_native PRIVATE
            black_frame_graph black_mesh_page_residency black_horizon)
        add_test(NAME black_lab_framegraph_fuzz COMMAND black_lab_research_native framegraph 9871 200)
        add_test(NAME black_lab_residency_fuzz COMMAND black_lab_research_native residency 9871 3000)
        add_test(NAME black_lab_photometry_oracle COMMAND black_lab_research_native photometry 9871 16)
        add_test(NAME black_lab_smoke_d3d12 COMMAND black_lab_native showcase d3d12
            ${CMAKE_CURRENT_BINARY_DIR}/black-lab-ctest-d3d12 12345 0 1 0)
        add_test(NAME black_lab_smoke_vulkan COMMAND black_lab_native showcase vulkan
            ${CMAKE_CURRENT_BINARY_DIR}/black-lab-ctest-vulkan 12345 0 1 0)
        find_package(Python3 COMPONENTS Interpreter QUIET)
        if(Python3_Interpreter_FOUND)
            add_test(NAME black_fp32_replay_probe_sync COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_fp32_replay_probe.py --check)
            # H3.6B-005: exact canonical GLSL -> validated checked-in SPIR-V.
            # Unlike a GLSL-only diff, this catches stale Vulkan bytecode.
            add_test(NAME black_horizon_weather_dual_shader_sync
                COMMAND ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_weather_dual_shader.py --check)
            set_tests_properties(black_horizon_weather_dual_shader_sync PROPERTIES
                WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
            add_test(NAME black_horizon_weather_per_pixel_shader_sync
                COMMAND ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_weather_per_pixel_shader.py --check)
            set_tests_properties(black_horizon_weather_per_pixel_shader_sync PROPERTIES
                WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
            add_test(NAME black_horizon_planetary_reference_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_planetary_reference_shader.py --check)
            add_test(NAME black_horizon_shadow_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_shadow_page_shader.py --check)
            add_test(NAME black_cloud_solar_empty_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_solar_empty_shader.py --check)
            add_test(NAME black_cloud_solar_batched_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_solar_batched_shader.py --check)
            add_test(NAME black_cloud_solar_terminate_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_solar_terminate_shader.py --check)
            add_test(NAME black_cloud_solar_shared_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_solar_shared_shader.py --check)
            add_test(NAME black_cloud_solar_coherent_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_solar_coherent_shader.py --check)
            add_test(NAME black_cloud_solar_fragment_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_solar_fragment_shader.py --check)
            add_test(NAME black_cloud_planetary_history_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_planetary_history_shader.py --check)
            add_test(NAME black_cloud_history_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_cloud_history_shader.py --check)
            add_test(NAME black_cloud_solar_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_solar_column_shader.py --check)
            add_test(NAME black_horizon_clustered_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_clustered_lighting_shader.py --check)
            add_test(NAME black_scene_clustered_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_scene_clustered_shader.py --check)
            add_test(NAME black_scene_axis_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_scene_axis_shader.py --check)
            add_test(NAME black_scene_shadow_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_scene_shadow_shader.py --check)
            add_test(NAME black_scene_local_shadow_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_scene_local_shadow_shader.py --check)
            add_test(NAME black_scene_emissive_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_scene_emissive_shader.py --check)
            add_test(NAME black_scene_glass_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_scene_glass_shader.py --check)
            add_test(NAME black_scene_planar_glass_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_scene_planar_glass_shader.py --check)
            add_test(NAME black_scene_gi_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_scene_gi_shader.py --check)
            add_test(NAME black_scene_lit_planar_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_scene_lit_planar_shader.py --check)
            add_test(NAME black_scene_lit_planar_workload_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_scene_lit_planar_workload_shader.py --check)
            add_test(NAME black_scene_fused_mrt_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_scene_fused_mrt_shader.py --check)
            add_test(NAME black_scene_traversal_telemetry_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_scene_traversal_telemetry_shader.py --check)
            add_test(NAME black_scene_sentinel_cache_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_scene_sentinel_cache_shader.py --check)
            add_test(NAME black_scene_fallback_shell_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_scene_fallback_shell_shader.py --check)
            add_test(NAME black_scene_fallback_fine_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_scene_fallback_fine_shader.py --check)
            add_test(NAME black_scene_profile_no_fallback_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_scene_profile_no_fallback_shader.py --check)
            add_test(NAME black_scene_profile_toggle_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_scene_profile_toggle_shader.py --check)
            add_test(NAME black_scene_warped_triangle_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_scene_warped_triangle_shader.py --check)
            add_test(NAME black_scene_triangle_gi_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_scene_triangle_gi_shader.py --check)
            add_test(NAME black_scene_oriented_grid_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_scene_oriented_grid_shader.py --check)
            add_test(NAME black_scene_oriented_grid_early_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_scene_oriented_grid_early_shader.py --check)
            add_test(NAME black_scene_oriented_gi_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_scene_oriented_gi_shader.py --check)
            add_test(NAME black_scene_local_metric_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_scene_local_metric_shader.py --check)
            add_test(NAME black_scene_compact_plane_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_scene_compact_plane_shader.py --check)
            add_test(NAME black_scene_raster_plane_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_scene_raster_plane_shader.py --check)
            add_test(NAME black_bvg_queue_replay_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_bvg_queue_replay_shader.py --check)
            add_test(NAME black_bvg_live_queue_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_bvg_live_queue_shaders.py --check)
            add_test(NAME black_scene_sun_filter_cpu
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/test_scene_sun_filter.py)
            add_test(NAME black_horizon_pbr_work_skip_shader_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_pbr_work_skip_shader.py --check)
            add_test(NAME black_d3d12_builtin_bytecode_sync
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_d3d12_builtin_bytecode.py --check)
            add_test(NAME black_lab_python
                COMMAND ${Python3_EXECUTABLE} -m unittest discover -s tests -p test_black_lab_python.py -v)
            set_tests_properties(black_lab_python PROPERTIES WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
            # Permanent raw-frame parity gate: no screenshot-only vertical
            # normalization may conceal a renderer camera-origin regression.
            add_test(NAME black_lab_cross_api_visual
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/black_lab.py
                    suite --modules twin --exe $<TARGET_FILE:black_lab_native>
                    --output ${CMAKE_CURRENT_BINARY_DIR}/black_lab_ctest_twin_$<CONFIG>)
            set_tests_properties(black_lab_cross_api_visual PROPERTIES
                WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} TIMEOUT 90)
            # H3.5A: inspect the *complete* physical HDR sky+lit-surface
            # frame, not only the object's center pixel or a flipped capture.
            add_test(NAME renderer_horizon_h35_sun_coupling
                COMMAND ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tools/black_horizon_h35_verify.py
                    --exe $<TARGET_FILE:black_lab_native>
                    --output ${CMAKE_CURRENT_BINARY_DIR}/black_horizon_h35_$<CONFIG>)
            set_tests_properties(renderer_horizon_h35_sun_coupling PROPERTIES
                WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} TIMEOUT 180)
            # Regression for free-fly camera passing below the physical
            # atmosphere ground without crashing or modifying its view.
            add_test(NAME renderer_horizon_camera_boundary_flight
                COMMAND ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tools/black_horizon_camera_boundary_verify.py
                    --exe $<TARGET_FILE:black_lab_native>
                    --output ${CMAKE_CURRENT_BINARY_DIR}/black_horizon_camera_boundary_$<CONFIG>)
            set_tests_properties(renderer_horizon_camera_boundary_flight PROPERTIES
                WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} TIMEOUT 180)
            # H3.5B.1 opt-in local atmospheric depth preview must change
            # distant scene objects more than near ones on BOTH graphics APIs.
            # Also checks that canonical GLSL/SPIR-V shader artifacts match.
            add_test(NAME renderer_horizon_h35b_aerial_preview
                COMMAND ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tools/black_horizon_aerial_verify.py
                    --exe $<TARGET_FILE:black_lab_native>
                    --output ${CMAKE_CURRENT_BINARY_DIR}/black_horizon_h35b_$<CONFIG>)
            set_tests_properties(renderer_horizon_h35b_aerial_preview PROPERTIES
                WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} TIMEOUT 180)
            # H3.6A: verify independently toggled exponential sky fog and
            # procedural cloud-volume ray marching; static and live toggle
            # captures on D3D12/Vulkan with no stale SPIR-V or LUT rebuilds.
            add_test(NAME renderer_horizon_weather_fog_clouds
                COMMAND ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tools/black_horizon_weather_verify.py
                    --exe $<TARGET_FILE:black_lab_native>
                    --output ${CMAKE_CURRENT_BINARY_DIR}/black_horizon_weather_$<CONFIG>)
            set_tests_properties(renderer_horizon_weather_fog_clouds PROPERTIES
                WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} TIMEOUT 180)
            add_test(NAME black_lab_research_python
                COMMAND ${Python3_EXECUTABLE} -m unittest discover -s tests
                    -p test_black_lab_research_python.py -v)
            set_tests_properties(black_lab_research_python PROPERTIES
                WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
            # Ten bounded research probes using the real renderer and native
            # production FrameGraph, residency, shader and atmosphere code.
            # Intentionally separate from short per-commit smoke gates.
            add_test(NAME black_lab_research_suite
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/black_lab.py
                    suite --modules research --exe $<TARGET_FILE:black_lab_native>
                    --output ${CMAKE_CURRENT_BINARY_DIR}/black_lab_ctest_research_$<CONFIG>)
            set_tests_properties(black_lab_research_suite PROPERTIES
                WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} TIMEOUT 300
                LABELS "extended;gpu;research")
        endif()

        add_executable(renderer_black_horizon_showcase_tests tests/renderer_black_horizon_showcase_tests.cpp)
target_include_directories(renderer_black_horizon_showcase_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
target_compile_features(renderer_black_horizon_showcase_tests PRIVATE cxx_std_23)
target_compile_definitions(renderer_black_horizon_showcase_tests PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(renderer_black_horizon_showcase_tests PRIVATE black_renderer black_rhi user32 gdi32)
add_test(NAME renderer_black_horizon_showcase_d3d12 COMMAND renderer_black_horizon_showcase_tests)
set_tests_properties(renderer_black_horizon_showcase_d3d12 PROPERTIES
    ENVIRONMENT "BLACK_ENGINE_BLACK_HORIZON=1;BLACK_ENGINE_GPU_CULLING=0;BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1")
add_test(NAME renderer_black_horizon_showcase_vulkan COMMAND renderer_black_horizon_showcase_tests)
set_tests_properties(renderer_black_horizon_showcase_vulkan PROPERTIES
    ENVIRONMENT "BLACK_ENGINE_BLACK_HORIZON=1;BLACK_ENGINE_BACKEND=vulkan;BLACK_ENGINE_GPU_CULLING=0;BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1")

add_executable(skin_scene_gpu_tests tests/skin_scene_gpu_tests.cpp)
target_compile_definitions(skin_scene_gpu_tests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(skin_scene_gpu_tests PRIVATE black_renderer black_gltf_import black_skin_deform black_math user32 gdi32)
add_test(NAME skin_scene_gpu_d3d12 COMMAND skin_scene_gpu_tests d3d12)
add_test(NAME skin_scene_gpu_vulkan COMMAND skin_scene_gpu_tests vulkan)
add_test(NAME skin_scene_gpu_vulkan_point COMMAND skin_scene_gpu_tests vulkan point)
add_test(NAME skin_scene_gpu_d3d12_point COMMAND skin_scene_gpu_tests d3d12 point)
add_test(NAME skin_scene_gpu_vulkan_crowd COMMAND skin_scene_gpu_tests vulkan crowd)
add_test(NAME skin_scene_gpu_d3d12_crowd COMMAND skin_scene_gpu_tests d3d12 crowd)
set_tests_properties(skin_scene_gpu_vulkan_crowd skin_scene_gpu_d3d12_crowd PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE ENVIRONMENT "BLACK_ENGINE_D3D12_OFFLINE_SHADERS=1;BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1")
set_tests_properties(skin_scene_gpu_vulkan_point skin_scene_gpu_d3d12_point PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE)
set_tests_properties(skin_scene_gpu_d3d12_point PROPERTIES ENVIRONMENT "BLACK_ENGINE_D3D12_OFFLINE_SHADERS=1;BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1")
set_tests_properties(skin_scene_gpu_d3d12 skin_scene_gpu_vulkan PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
set_tests_properties(skin_scene_gpu_d3d12 PROPERTIES ENVIRONMENT "BLACK_ENGINE_D3D12_OFFLINE_SHADERS=1;BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1" TIMEOUT 300)
add_executable(obj_pbr_fidelity_tests tests/obj_pbr_fidelity_tests.cpp)
target_compile_definitions(obj_pbr_fidelity_tests PRIVATE BLACK_ENGINE_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(obj_pbr_fidelity_tests PRIVATE black_renderer black_math black_asset_import user32 gdi32)
add_test(NAME obj_pbr_fidelity_d3d12 COMMAND obj_pbr_fidelity_tests d3d12)
add_test(NAME obj_pbr_fidelity_vulkan COMMAND obj_pbr_fidelity_tests vulkan)
set_tests_properties(obj_pbr_fidelity_d3d12 obj_pbr_fidelity_vulkan PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
set_tests_properties(obj_pbr_fidelity_d3d12 PROPERTIES ENVIRONMENT "BLACK_ENGINE_D3D12_OFFLINE_SHADERS=1;BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1" TIMEOUT 300)
add_executable(renderer_black_horizon_tests tests/renderer_black_horizon_tests.cpp)
target_include_directories(renderer_black_horizon_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
target_compile_features(renderer_black_horizon_tests PRIVATE cxx_std_23)
target_compile_definitions(renderer_black_horizon_tests PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(renderer_black_horizon_tests PRIVATE black_renderer black_rhi user32 gdi32)
add_test(NAME renderer_black_horizon_d3d12 COMMAND renderer_black_horizon_tests)
set_tests_properties(renderer_black_horizon_d3d12 PROPERTIES
    ENVIRONMENT "BLACK_ENGINE_BLACK_HORIZON=1;BLACK_ENGINE_GPU_CULLING=0;BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1")
add_test(NAME renderer_black_horizon_vulkan COMMAND renderer_black_horizon_tests)
set_tests_properties(renderer_black_horizon_vulkan PROPERTIES
    ENVIRONMENT "BLACK_ENGINE_BLACK_HORIZON=1;BLACK_ENGINE_BACKEND=vulkan;BLACK_ENGINE_GPU_CULLING=0;BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1")

add_executable(renderer_scene_tests tests/renderer_scene_tests.cpp)
        target_include_directories(renderer_scene_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
        target_compile_features(renderer_scene_tests PRIVATE cxx_std_23)
        target_compile_definitions(renderer_scene_tests PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        target_compile_options(renderer_scene_tests PRIVATE /W4 /permissive- /Zc:__cplusplus /EHsc)
        target_link_libraries(renderer_scene_tests PRIVATE black_renderer black_rhi user32 gdi32)
        add_test(NAME renderer_scene COMMAND renderer_scene_tests)
        add_test(NAME renderer_extent COMMAND renderer_scene_tests --extent-only)
        set_tests_properties(renderer_extent PROPERTIES TIMEOUT 45)
        add_test(NAME renderer_replay_delay COMMAND renderer_scene_tests --replay-delay-only)
        set_tests_properties(renderer_replay_delay PROPERTIES TIMEOUT 30 RUN_SERIAL TRUE
            ENVIRONMENT "BLACK_ENGINE_BACKEND=d3d11;BLACK_ENGINE_GPU_CULLING=0;BLACK_ENGINE_BLACK_HORIZON=0;BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1")
        add_test(NAME renderer_encoder_abort COMMAND renderer_scene_tests --encoder-abort-only)
        set_tests_properties(renderer_encoder_abort PROPERTIES TIMEOUT 60)
        add_test(NAME renderer_multi_view COMMAND renderer_scene_tests --multi-renderer-transforms-only)
        set_tests_properties(renderer_multi_view PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
        set_tests_properties(renderer_scene PROPERTIES ENVIRONMENT "BLACK_ENGINE_GPU_CULLING=0")
        add_test(NAME renderer_scene_d3d11 COMMAND renderer_scene_tests)
        set_tests_properties(renderer_scene_d3d11 PROPERTIES ENVIRONMENT "BLACK_ENGINE_BACKEND=d3d11")
        add_test(NAME renderer_scene_vulkan COMMAND renderer_scene_tests)
        set_tests_properties(renderer_scene_vulkan PROPERTIES ENVIRONMENT "BLACK_ENGINE_BACKEND=vulkan;BLACK_ENGINE_GPU_CULLING=0")
        add_test(NAME renderer_scene_opengl COMMAND renderer_scene_tests)
        set_tests_properties(renderer_scene_opengl PROPERTIES ENVIRONMENT "BLACK_ENGINE_BACKEND=opengl")

        add_executable(renderer_adaptive_light_benchmark tests/renderer_adaptive_light_benchmark.cpp)
        target_include_directories(renderer_adaptive_light_benchmark PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
        target_compile_features(renderer_adaptive_light_benchmark PRIVATE cxx_std_23)
        target_compile_definitions(renderer_adaptive_light_benchmark PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        target_link_libraries(renderer_adaptive_light_benchmark PRIVATE black_renderer black_rhi user32 gdi32)
        if(Python3_Interpreter_FOUND)
            foreach(api d3d12 vulkan)
                add_test(NAME renderer_adaptive_light_${api}
                    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_adaptive_lighting.py
                        $<TARGET_FILE:renderer_adaptive_light_benchmark> ${api} smoke)
                add_test(NAME renderer_adaptive_light_transform_${api}
                    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_adaptive_lighting.py
                        $<TARGET_FILE:renderer_adaptive_light_benchmark> ${api} smoke transform)
            endforeach()
        endif()
        add_executable(renderer_sun_shadow_benchmark tests/renderer_sun_shadow_benchmark.cpp)
        target_include_directories(renderer_sun_shadow_benchmark PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
        target_compile_features(renderer_sun_shadow_benchmark PRIVATE cxx_std_23)
        target_compile_definitions(renderer_sun_shadow_benchmark PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        target_link_libraries(renderer_sun_shadow_benchmark PRIVATE black_renderer black_rhi user32 gdi32)
        if(Python3_Interpreter_FOUND)
            foreach(api d3d12 vulkan)
                add_test(NAME renderer_sun_shadow_${api}
                    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_sun_shadows.py
                        $<TARGET_FILE:renderer_sun_shadow_benchmark> ${api} smoke)
                add_test(NAME renderer_sun_clipmap_${api}
                    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_sun_shadows.py
                        $<TARGET_FILE:renderer_sun_shadow_benchmark> ${api} smoke clipmap)
                add_test(NAME renderer_sun_shadow_curved_${api}
                    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_sun_shadows.py
                        $<TARGET_FILE:renderer_sun_shadow_benchmark> ${api} smoke curved)
                add_test(NAME renderer_sun_clipmap_curved_${api}
                    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_sun_shadows.py
                        $<TARGET_FILE:renderer_sun_shadow_benchmark> ${api} smoke curved clipmap)
                set_tests_properties(renderer_sun_shadow_curved_${api} renderer_sun_clipmap_curved_${api}
                    PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE LABELS "native_graphics")
                foreach(family RANGE 1 3)
                    add_test(NAME renderer_sun_shadow_curved_family${family}_${api}
                        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_sun_shadows.py
                            $<TARGET_FILE:renderer_sun_shadow_benchmark> ${api} smoke curved family=${family})
                    add_test(NAME renderer_sun_clipmap_curved_family${family}_${api}
                        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_sun_shadows.py
                            $<TARGET_FILE:renderer_sun_shadow_benchmark> ${api} smoke curved clipmap family=${family})
                    set_tests_properties(renderer_sun_shadow_curved_family${family}_${api} renderer_sun_clipmap_curved_family${family}_${api}
                        PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE LABELS "native_graphics")
                endforeach()
                add_test(NAME renderer_sun_shadow_cache_${api}
                    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_sun_shadow_cache.py
                        $<TARGET_FILE:renderer_sun_shadow_benchmark> ${api} smoke)
                add_test(NAME renderer_sun_clipmap_cache_${api}
                    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_sun_shadow_cache.py
                        $<TARGET_FILE:renderer_sun_shadow_benchmark> ${api} smoke clipmap)
                add_test(NAME renderer_sun_clipmap_fast_plan_${api}
                    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_sun_clipmap_fast_plan.py
                        $<TARGET_FILE:renderer_sun_shadow_benchmark> ${api} smoke)
                add_test(NAME renderer_sun_clipmap_pan_plan_${api}
                    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_sun_clipmap_pan_plan.py
                        $<TARGET_FILE:renderer_sun_shadow_benchmark> ${api} smoke)
                add_test(NAME renderer_sun_shadow_uniform_ring_${api}
                    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_sun_shadow_uniform_ring.py
                        $<TARGET_FILE:renderer_sun_shadow_benchmark> ${api} smoke)
                add_test(NAME renderer_sun_clipmap_populated_pan_${api}
                    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_sun_clipmap_populated_pan.py
                        $<TARGET_FILE:renderer_sun_shadow_benchmark> ${api} smoke)
                add_test(NAME renderer_sun_clipmap_empty_alias_${api}
                    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_sun_clipmap_empty_alias.py
                        $<TARGET_FILE:renderer_sun_shadow_benchmark> ${api} smoke)
                add_test(NAME renderer_sun_clipmap_hierarchy_demand_${api}
                    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_sun_clipmap_hierarchy_demand.py
                        $<TARGET_FILE:renderer_sun_shadow_benchmark> ${api} smoke)
                add_test(NAME renderer_sun_clipmap_persistent_${api}
                    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_sun_clipmap_persistent.py
                        $<TARGET_FILE:renderer_sun_shadow_benchmark> ${api} smoke)
                add_test(NAME renderer_sun_clipmap_adaptive_atlas_${api}
                    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_sun_clipmap_adaptive_atlas.py
                        $<TARGET_FILE:renderer_sun_shadow_benchmark> ${api} smoke)
                add_test(NAME renderer_sun_clipmap_depth_only_${api}
                    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_sun_clipmap_depth_only.py
                        $<TARGET_FILE:renderer_sun_shadow_benchmark> ${api} smoke)
                add_test(NAME renderer_sun_clipmap_gpu_timing_${api}
                    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_sun_clipmap_gpu_timing.py
                        $<TARGET_FILE:renderer_sun_shadow_benchmark> ${api} smoke)
            endforeach()
        endif()
        add_executable(renderer_mixed_local_light_benchmark tests/renderer_mixed_local_light_benchmark.cpp)
        target_include_directories(renderer_mixed_local_light_benchmark PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
        target_compile_features(renderer_mixed_local_light_benchmark PRIVATE cxx_std_23)
        target_compile_definitions(renderer_mixed_local_light_benchmark PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        target_link_libraries(renderer_mixed_local_light_benchmark PRIVATE black_renderer black_rhi user32 gdi32)
        if(Python3_Interpreter_FOUND)
            add_test(NAME black_horizon_atmosphere_skyview_sync COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_atmosphere_skyview_shader.py --check)
            add_test(NAME black_horizon_atmosphere_background_sync COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_atmosphere_background_shader.py --check)
            add_test(NAME black_horizon_atmosphere_aerial_planetary_solar_sync COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_aerial_planetary_solar_shader.py --check)
            add_test(NAME black_horizon_atmosphere_aerial_planetary_sync COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_aerial_planetary_shader.py --check)
            add_test(NAME black_horizon_atmosphere_aerial_fog_sync COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_aerial_fog_shader.py --check)
            add_test(NAME black_horizon_atmosphere_aerial_cache_sync COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_aerial_transport_cache_shader.py --check)
            add_test(NAME black_horizon_atmosphere_aerial_sync COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/compile_aerial_perspective_shader.py --check)
            # Strict GPU uniform/transport probe coverage; HDR repeat counts remain diagnostic.
            add_test(NAME renderer_native_jointreplayprobe_vulkan COMMAND renderer_mixed_local_light_benchmark vulkan nativejointreplayprobe)
            foreach(api d3d12 vulkan)
                add_test(NAME renderer_native_jointgeometry_${api} COMMAND renderer_mixed_local_light_benchmark ${api} nativejointgeometry)
                add_test(NAME renderer_native_jointring_${api} COMMAND renderer_mixed_local_light_benchmark ${api} nativejointring)
                add_test(NAME renderer_native_jointsolar_${api} COMMAND renderer_mixed_local_light_benchmark ${api} nativejointsolar)
                add_test(NAME renderer_native_jointsparse_${api} COMMAND renderer_mixed_local_light_benchmark ${api} nativejointsparse)
                add_test(NAME renderer_native_jointcoherent_${api} COMMAND renderer_mixed_local_light_benchmark ${api} nativejointcoherent)
                add_test(NAME renderer_native_jointgradient_${api} COMMAND renderer_mixed_local_light_benchmark ${api} nativejointgradient)
                add_test(NAME renderer_native_jointempty_${api} COMMAND renderer_mixed_local_light_benchmark ${api} nativejointempty)
                add_test(NAME renderer_native_jointopaque_${api} COMMAND renderer_mixed_local_light_benchmark ${api} nativejointopaque)
                add_test(NAME renderer_native_jointsky_${api} COMMAND renderer_mixed_local_light_benchmark ${api} nativejointsky)
                add_test(NAME renderer_native_aerialcache_${api} COMMAND renderer_mixed_local_light_benchmark ${api} nativeaerialcache)
                add_test(NAME renderer_native_aerial_${api} COMMAND renderer_mixed_local_light_benchmark ${api} nativeaerial)
                add_test(NAME renderer_native_orbit_${api} COMMAND renderer_mixed_local_light_benchmark ${api} nativeorbit)
                add_test(NAME renderer_native_horizon_${api} COMMAND renderer_mixed_local_light_benchmark ${api} nativeprofile)
                add_test(NAME renderer_native_fogmaterial_${api} COMMAND renderer_mixed_local_light_benchmark ${api} nativefogmaterial)
                add_test(NAME renderer_native_meshsource_${api} COMMAND renderer_mixed_local_light_benchmark ${api} nativemeshsource)
                add_test(NAME renderer_native_meshsourcezero_${api} COMMAND renderer_mixed_local_light_benchmark ${api} nativemeshsourcezero)
                add_test(NAME renderer_native_shadowranges_${api} COMMAND renderer_mixed_local_light_benchmark ${api} nativeshadowranges)
                add_test(NAME renderer_native_shadowhierarchy_${api} COMMAND renderer_mixed_local_light_benchmark ${api} nativeshadowhierarchy)
                add_test(NAME renderer_native_shadowadaptive_${api} COMMAND renderer_mixed_local_light_benchmark ${api} nativeshadowadaptive)
                add_test(NAME renderer_native_clusterraster_${api} COMMAND renderer_mixed_local_light_benchmark ${api} nativeclusterraster)
                add_test(NAME renderer_native_clusterlifecycle_${api} COMMAND renderer_mixed_local_light_benchmark ${api} nativeclusterlifecycle)
                add_test(NAME renderer_mixed_local_light_${api}
                    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_mixed_local_lights.py
                        $<TARGET_FILE:renderer_mixed_local_light_benchmark> ${api} smoke)
            endforeach()
        endif()
        add_executable(renderer_local_light_benchmark tests/renderer_local_light_benchmark.cpp)
        target_include_directories(renderer_local_light_benchmark PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
        target_compile_features(renderer_local_light_benchmark PRIVATE cxx_std_23)
        target_compile_definitions(renderer_local_light_benchmark PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        target_link_libraries(renderer_local_light_benchmark PRIVATE black_renderer black_rhi user32 gdi32)
        if(Python3_Interpreter_FOUND)
            foreach(api d3d12 vulkan)
                add_test(NAME renderer_local_light_${api}
                    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_local_light_pbr.py
                        $<TARGET_FILE:renderer_local_light_benchmark> ${api} smoke)
                add_test(NAME renderer_local_light_ordered_${api}
                    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_local_light_ordered.py
                        $<TARGET_FILE:renderer_local_light_benchmark> ${api} smoke)
                add_test(NAME renderer_local_light_transform_${api}
                    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_local_light_transform.py
                        $<TARGET_FILE:renderer_local_light_benchmark> ${api} smoke)
            endforeach()
        endif()
        add_executable(renderer_pbr_work_benchmark tests/renderer_pbr_work_benchmark.cpp)
        target_include_directories(renderer_pbr_work_benchmark PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
        target_compile_features(renderer_pbr_work_benchmark PRIVATE cxx_std_23)
        target_compile_definitions(renderer_pbr_work_benchmark PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        target_link_libraries(renderer_pbr_work_benchmark PRIVATE black_renderer black_rhi user32 gdi32)
        if(Python3_Interpreter_FOUND)
            foreach(api d3d12 vulkan)
                add_test(NAME renderer_pbr_work_${api}
                    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_pbr_work_skip.py
                        $<TARGET_FILE:renderer_pbr_work_benchmark> ${api} smoke)
            endforeach()
        endif()
        add_executable(renderer_material_benchmark tests/renderer_material_benchmark.cpp)
        target_include_directories(renderer_material_benchmark PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
        target_compile_features(renderer_material_benchmark PRIVATE cxx_std_23)
        target_compile_definitions(renderer_material_benchmark PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        target_link_libraries(renderer_material_benchmark PRIVATE black_renderer black_rhi user32 gdi32)
        add_test(NAME renderer_material_benchmark_d3d12 COMMAND renderer_material_benchmark d3d12 smoke)
        add_test(NAME renderer_material_benchmark_vulkan COMMAND renderer_material_benchmark vulkan smoke)
        add_test(NAME renderer_material_cache_cpu COMMAND renderer_material_benchmark cpu)
        add_test(NAME renderer_runtime_capability_cpu COMMAND renderer_material_benchmark capability-cpu)
        add_test(NAME renderer_material_contract_d3d12 COMMAND renderer_material_benchmark d3d12 contract)
        add_test(NAME renderer_material_contract_vulkan COMMAND renderer_material_benchmark vulkan contract)
        set_tests_properties(renderer_material_contract_d3d12 renderer_material_contract_vulkan PROPERTIES TIMEOUT 60 LABELS "gpu;material;contract")
        add_test(NAME renderer_material_coverage_d3d12 COMMAND renderer_material_benchmark d3d12 coverage)
        add_test(NAME renderer_material_coverage_vulkan COMMAND renderer_material_benchmark vulkan coverage)
        set_tests_properties(renderer_material_coverage_d3d12 renderer_material_coverage_vulkan PROPERTIES TIMEOUT 45 LABELS "gpu;material;contract")
        add_test(NAME renderer_material_cull_d3d12 COMMAND renderer_material_benchmark d3d12 cull)
        add_test(NAME renderer_material_cull_vulkan COMMAND renderer_material_benchmark vulkan cull)
        set_tests_properties(renderer_material_cull_d3d12 renderer_material_cull_vulkan PROPERTIES TIMEOUT 45 LABELS "gpu;material;contract")
        add_executable(project_horizon_grounding_tests tests/project_horizon_grounding_tests.cpp)
        target_compile_features(project_horizon_grounding_tests PRIVATE cxx_std_23)
        target_compile_definitions(project_horizon_grounding_tests PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        target_link_libraries(project_horizon_grounding_tests PRIVATE black_renderer black_gltf_import)
        add_test(NAME project_horizon_grounding COMMAND project_horizon_grounding_tests)
        add_executable(project_horizon_manifest_capture tests/project_horizon_manifest_capture.cpp)
        target_include_directories(project_horizon_manifest_capture PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
        target_compile_features(project_horizon_manifest_capture PRIVATE cxx_std_23)
        target_compile_definitions(project_horizon_manifest_capture PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        target_link_libraries(project_horizon_manifest_capture PRIVATE black_renderer black_rhi black_gltf_import user32 gdi32)
        add_executable(black_scene_gbuffer_capture tests/black_scene_gbuffer_capture.cpp)
        target_link_libraries(black_scene_gbuffer_capture PRIVATE black_rhi black_frame_graph black_horizon black_math black_gltf_import user32 gdi32)
        add_executable(black_scene_pbr_capture tests/black_scene_pbr_capture.cpp)
        target_link_libraries(black_scene_pbr_capture PRIVATE black_rhi black_frame_graph black_horizon black_math black_gltf_import user32 gdi32)
        add_executable(project_horizon_capture tests/project_horizon_capture.cpp)
        target_include_directories(project_horizon_capture PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
        target_compile_features(project_horizon_capture PRIVATE cxx_std_23)
        target_compile_definitions(project_horizon_capture PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        target_link_libraries(project_horizon_capture PRIVATE black_renderer black_rhi black_gltf_import user32 gdi32)
        if(BLACK_ENGINE_INTELLIGENCE)
            add_executable(black_intelligence_renderer_warp_tests tests/black_intelligence_renderer_warp_tests.cpp)
            target_include_directories(black_intelligence_renderer_warp_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
            target_compile_features(black_intelligence_renderer_warp_tests PRIVATE cxx_std_23)
            target_compile_definitions(black_intelligence_renderer_warp_tests PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
            target_link_libraries(black_intelligence_renderer_warp_tests PRIVATE black_intelligence black_renderer black_rhi user32 gdi32)
            add_test(NAME black_intelligence_renderer_warp COMMAND black_intelligence_renderer_warp_tests)
            set_tests_properties(black_intelligence_renderer_warp PROPERTIES TIMEOUT 90 LABELS "software-graphics;intelligence" RUN_SERIAL TRUE)
        endif()
        add_executable(renderer_hdr_scene_verify tests/renderer_hdr_scene_tests.cpp)
        target_include_directories(renderer_hdr_scene_verify PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
        target_compile_features(renderer_hdr_scene_verify PRIVATE cxx_std_23)
        target_compile_definitions(renderer_hdr_scene_verify PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        target_compile_options(renderer_hdr_scene_verify PRIVATE /W4 /permissive- /Zc:__cplusplus /EHsc)
        target_link_libraries(renderer_hdr_scene_verify PRIVATE black_renderer black_rhi black_gltf_import user32 gdi32)
        add_test(NAME renderer_hdr_scene_d3d12 COMMAND renderer_hdr_scene_verify)
        # Windows Vulkan device teardown/reinitialization is isolated across
        # fresh processes: HDR graph/resize and material/PBR acceptance remain
        # separately visible instead of sharing two Renderer lifetimes.
        add_test(NAME renderer_hdr_scene_vulkan COMMAND renderer_hdr_scene_verify vulkan-hdr)
        add_test(NAME renderer_hdr_material_vulkan COMMAND renderer_hdr_scene_verify vulkan-material)

        add_executable(black_mesh_pbr_sidecar_ranges_tests tests/black_mesh_pbr_sidecar_ranges_tests.cpp)
        target_compile_features(black_mesh_pbr_sidecar_ranges_tests PRIVATE cxx_std_23)
        target_compile_definitions(black_mesh_pbr_sidecar_ranges_tests PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        target_link_libraries(black_mesh_pbr_sidecar_ranges_tests PRIVATE black_rhi black_frame_graph black_horizon black_math black_mesh_gpu_lod black_mesh_page_residency black_mesh_virtual_geometry_runtime user32 gdi32)
        add_test(NAME black_mesh_pbr_sidecar_ranges_warp COMMAND black_mesh_pbr_sidecar_ranges_tests warp)
        set_tests_properties(black_mesh_pbr_sidecar_ranges_warp PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE LABELS "software-graphics")
        add_test(NAME black_mesh_pbr_resident_pages_warp COMMAND black_mesh_pbr_sidecar_ranges_tests warp --resident)
        set_tests_properties(black_mesh_pbr_resident_pages_warp PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE LABELS "software-graphics")

        add_executable(renderer_opaque_depth_order_tests tests/renderer_opaque_depth_order_tests.cpp)
        target_compile_features(renderer_opaque_depth_order_tests PRIVATE cxx_std_23)
        target_compile_definitions(renderer_opaque_depth_order_tests PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        target_link_libraries(renderer_opaque_depth_order_tests PRIVATE black_renderer black_rhi user32 gdi32)
        add_test(NAME renderer_opaque_depth_order_warp COMMAND renderer_opaque_depth_order_tests warp)
        add_test(NAME renderer_opaque_depth_order_d3d12 COMMAND renderer_opaque_depth_order_tests d3d12)
        add_test(NAME renderer_opaque_depth_order_vulkan COMMAND renderer_opaque_depth_order_tests vulkan)
        set_tests_properties(renderer_opaque_depth_order_warp PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE LABELS "software-graphics")
        set_tests_properties(renderer_opaque_depth_order_d3d12 renderer_opaque_depth_order_vulkan PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE LABELS "native-graphics")
        add_executable(renderer_display_adjustment_tests tests/renderer_display_adjustment_tests.cpp)
        target_compile_features(renderer_display_adjustment_tests PRIVATE cxx_std_23)
        target_compile_definitions(renderer_display_adjustment_tests PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        target_link_libraries(renderer_display_adjustment_tests PRIVATE black_renderer black_rhi user32 gdi32)
        add_test(NAME renderer_display_adjustment_warp COMMAND renderer_display_adjustment_tests warp)
        add_test(NAME renderer_display_adjustment_warp_filmic COMMAND renderer_display_adjustment_tests warp filmic)
        add_test(NAME renderer_display_adjustment_warp_sdr COMMAND renderer_display_adjustment_tests warp sdr)
        add_test(NAME renderer_display_adjustment_warp_unsupported COMMAND renderer_display_adjustment_tests warp unsupported)
        add_test(NAME renderer_display_adjustment_d3d12 COMMAND renderer_display_adjustment_tests d3d12)
        add_test(NAME renderer_display_adjustment_vulkan COMMAND renderer_display_adjustment_tests vulkan)
        add_test(NAME renderer_display_adjustment_vulkan_filmic COMMAND renderer_display_adjustment_tests vulkan filmic)
        add_test(NAME renderer_display_adjustment_d3d12_sdr COMMAND renderer_display_adjustment_tests d3d12 sdr)
        add_test(NAME renderer_display_adjustment_vulkan_sdr COMMAND renderer_display_adjustment_tests vulkan sdr)

        # H3.6B-006: isolated process for new opt-in live weather path,
        # real D3D12/Vulkan swaps, camera movement, three-frame UBO reuse.
        add_executable(renderer_h36b_weather_live_tests tests/renderer_h36b_weather_live_tests.cpp)
        target_include_directories(renderer_h36b_weather_live_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
        target_compile_features(renderer_h36b_weather_live_tests PRIVATE cxx_std_23)
        target_compile_definitions(renderer_h36b_weather_live_tests PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        target_compile_options(renderer_h36b_weather_live_tests PRIVATE /W4 /permissive- /Zc:__cplusplus /EHsc)
        target_link_libraries(renderer_h36b_weather_live_tests PRIVATE black_renderer black_rhi user32 gdi32)
        add_test(NAME renderer_h36b_weather_live_d3d12 COMMAND renderer_h36b_weather_live_tests)
        add_test(NAME renderer_h36b_weather_live_vulkan COMMAND renderer_h36b_weather_live_tests vulkan)
        add_test(NAME renderer_h36b_lighting_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 lighting)
        add_test(NAME renderer_h36b_lighting_vulkan COMMAND renderer_h36b_weather_live_tests vulkan lighting)
        add_test(NAME renderer_h36b_volumes_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 volumes)
        add_test(NAME renderer_h36b_volumes_vulkan COMMAND renderer_h36b_weather_live_tests vulkan volumes)
        add_test(NAME renderer_h36b_gallery_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 gallery)
        add_test(NAME renderer_h36b_gallery_vulkan COMMAND renderer_h36b_weather_live_tests vulkan gallery)
        add_test(NAME renderer_h36b_cloud_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 cloud)
        add_test(NAME renderer_h36b_cloud_vulkan COMMAND renderer_h36b_weather_live_tests vulkan cloud)
        add_test(NAME renderer_h36b_cloud_edit_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 cloudedit)
        add_test(NAME renderer_h36b_cloud_edit_vulkan COMMAND renderer_h36b_weather_live_tests vulkan cloudedit)
        add_test(NAME renderer_h36b_cloud_edit_warp COMMAND renderer_h36b_weather_live_tests d3d12 cloudedit warp)
        set_tests_properties(renderer_h36b_cloud_edit_d3d12 renderer_h36b_cloud_edit_vulkan
            renderer_h36b_cloud_edit_warp PROPERTIES TIMEOUT 180)
        add_test(NAME renderer_h36b_suncloud_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 suncloud)
        add_test(NAME renderer_h36b_suncloud_vulkan COMMAND renderer_h36b_weather_live_tests vulkan suncloud)
        add_test(NAME renderer_h36b_lobed_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 lobed)
        add_test(NAME renderer_h36b_lobed_vulkan COMMAND renderer_h36b_weather_live_tests vulkan lobed)
        add_test(NAME renderer_h36b_skyfog_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 skyfog)
        add_test(NAME renderer_h36b_skyfog_vulkan COMMAND renderer_h36b_weather_live_tests vulkan skyfog)
        add_test(NAME renderer_h36b_detailed_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 detailed)
        add_test(NAME renderer_h36b_detailed_vulkan COMMAND renderer_h36b_weather_live_tests vulkan detailed)
        add_test(NAME renderer_h36b_detailedsky_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 detailedsky)
        add_test(NAME renderer_h36b_detailedsky_vulkan COMMAND renderer_h36b_weather_live_tests vulkan detailedsky)
        add_test(NAME renderer_h36b_cellular_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 cellular)
        add_test(NAME renderer_h36b_cellular_vulkan COMMAND renderer_h36b_weather_live_tests vulkan cellular)
        add_test(NAME renderer_h36b_cellularsky_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 cellularsky)
        add_test(NAME renderer_h36b_cellularsky_vulkan COMMAND renderer_h36b_weather_live_tests vulkan cellularsky)
        add_test(NAME renderer_h36b_cumulus_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 cumulus)
        add_test(NAME renderer_h36b_cumulus_vulkan COMMAND renderer_h36b_weather_live_tests vulkan cumulus)
        add_test(NAME renderer_h36b_cumulusbench_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 cumulusbench)
        add_test(NAME renderer_h36b_cumulusbench_vulkan COMMAND renderer_h36b_weather_live_tests vulkan cumulusbench)
        add_test(NAME renderer_h36b_solarbench_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 solarbench)
        add_test(NAME renderer_h36b_solarbench_vulkan COMMAND renderer_h36b_weather_live_tests vulkan solarbench)
        add_test(NAME renderer_h36b_fastcumulus_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 fastcumulus)
        add_test(NAME renderer_h36b_fastcumulus_vulkan COMMAND renderer_h36b_weather_live_tests vulkan fastcumulus)
        add_test(NAME renderer_h36b_cachebench_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 cachebench)
        add_test(NAME renderer_h36b_cachebench_vulkan COMMAND renderer_h36b_weather_live_tests vulkan cachebench)
        add_test(NAME renderer_h36b_cachecumulus_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 cachecumulus)
        add_test(NAME renderer_h36b_cachecumulus_vulkan COMMAND renderer_h36b_weather_live_tests vulkan cachecumulus)
        add_test(NAME renderer_h36b_cachelifecycle_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 cachelifecycle)
        add_test(NAME renderer_h36b_cachelifecycle_vulkan COMMAND renderer_h36b_weather_live_tests vulkan cachelifecycle)
        add_test(NAME renderer_h36b_asynccache_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 asynccache)
        add_test(NAME renderer_h36b_asynccache_vulkan COMMAND renderer_h36b_weather_live_tests vulkan asynccache)
        add_test(NAME renderer_h36b_cachelatency_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 cachelatency)
        add_test(NAME renderer_h36b_cachelatency_vulkan COMMAND renderer_h36b_weather_live_tests vulkan cachelatency)
        add_test(NAME renderer_h36b_adaptivemarch_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 adaptivemarch)
        add_test(NAME renderer_h36b_adaptivemarch_vulkan COMMAND renderer_h36b_weather_live_tests vulkan adaptivemarch)
        add_test(NAME renderer_h36b_emptyskip_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 emptyskip)
        add_test(NAME renderer_h36b_emptyskip_vulkan COMMAND renderer_h36b_weather_live_tests vulkan emptyskip)
        add_test(NAME renderer_h36b_planetary_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 planetary)
        add_test(NAME renderer_h36b_planetary_vulkan COMMAND renderer_h36b_weather_live_tests vulkan planetary)
        add_test(NAME renderer_h36b_planetlight_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 planetlight)
        add_test(NAME renderer_h36b_planetshow_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 planetshow)
        add_test(NAME renderer_h36b_planetshow_vulkan COMMAND renderer_h36b_weather_live_tests vulkan planetshow)
        add_test(NAME renderer_h36b_planetfast_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 planetfast)
        add_test(NAME renderer_h36b_planetfast_vulkan COMMAND renderer_h36b_weather_live_tests vulkan planetfast)
        add_test(NAME renderer_h36b_planetanalytic_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 planetanalytic)
        add_test(NAME renderer_h36b_planetanalytic_vulkan COMMAND renderer_h36b_weather_live_tests vulkan planetanalytic)
        add_test(NAME renderer_h36b_planethalf_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 planethalf)
        add_test(NAME renderer_h36b_planethalf_vulkan COMMAND renderer_h36b_weather_live_tests vulkan planethalf)
        add_test(NAME renderer_h36b_planetexact_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 planetexact)
        add_test(NAME renderer_h36b_planetexact_vulkan COMMAND renderer_h36b_weather_live_tests vulkan planetexact)
        add_test(NAME renderer_h36b_planetlattice_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 planetlattice)
        add_test(NAME renderer_h36b_planetframecache_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 planetframecache)
        add_test(NAME renderer_h36b_planetframecache_vulkan COMMAND renderer_h36b_weather_live_tests vulkan planetframecache)
        add_test(NAME renderer_h36b_planetlattice_vulkan COMMAND renderer_h36b_weather_live_tests vulkan planetlattice)
        add_test(NAME renderer_h36b_planetcornerhash_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 planetcornerhash)
        add_test(NAME renderer_h36b_planetcornerhash_vulkan COMMAND renderer_h36b_weather_live_tests vulkan planetcornerhash)
        add_test(NAME renderer_h36b_planetspecialized_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 planetspecialized)
        add_test(NAME renderer_h36b_planetspecialized_vulkan COMMAND renderer_h36b_weather_live_tests vulkan planetspecialized)
        add_test(NAME renderer_h36b_planetdeferred_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 planetdeferred)
        add_test(NAME renderer_h36b_planetdeferred_vulkan COMMAND renderer_h36b_weather_live_tests vulkan planetdeferred)
        add_test(NAME renderer_h36b_solarmotionhistory_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 solarmotionhistory smoke)
        add_test(NAME renderer_h36b_solarmotionhistory_vulkan COMMAND renderer_h36b_weather_live_tests vulkan solarmotionhistory smoke)
        add_test(NAME renderer_h36b_solarexacthistory_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 solarexacthistory smoke)
        add_test(NAME renderer_h36b_solarexacthistory_vulkan COMMAND renderer_h36b_weather_live_tests vulkan solarexacthistory smoke)
        add_test(NAME renderer_h36b_solaremptyincremental_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 solaremptyincremental smoke)
        add_test(NAME renderer_h36b_solaremptyincremental_vulkan COMMAND renderer_h36b_weather_live_tests vulkan solaremptyincremental smoke)
        add_test(NAME renderer_h36b_solarempty_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 solarempty smoke)
        add_test(NAME renderer_h36b_solarempty_vulkan COMMAND renderer_h36b_weather_live_tests vulkan solarempty smoke)
        add_test(NAME renderer_h36b_solarbatched_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 solarbatched smoke)
        add_test(NAME renderer_h36b_solarbatched_vulkan COMMAND renderer_h36b_weather_live_tests vulkan solarbatched smoke)
        add_test(NAME renderer_h36b_solarterminate_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 solarterminate smoke)
        add_test(NAME renderer_h36b_solarterminate_vulkan COMMAND renderer_h36b_weather_live_tests vulkan solarterminate smoke)
        add_test(NAME renderer_h36b_solarshared_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 solarshared smoke)
        add_test(NAME renderer_h36b_solarshared_vulkan COMMAND renderer_h36b_weather_live_tests vulkan solarshared smoke)
        add_test(NAME renderer_h36b_solarcoherent_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 solarcoherent smoke)
        add_test(NAME renderer_h36b_solarcoherent_vulkan COMMAND renderer_h36b_weather_live_tests vulkan solarcoherent smoke)
        add_test(NAME renderer_h36b_solarcachedynamic_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 solarcachedynamic smoke)
        add_test(NAME renderer_h36b_solarcachedynamic_vulkan COMMAND renderer_h36b_weather_live_tests vulkan solarcachedynamic smoke)
        add_test(NAME renderer_h36b_solarcachegpu_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 solarcachegpu)
        add_test(NAME renderer_h36b_solarcachegpu_vulkan COMMAND renderer_h36b_weather_live_tests vulkan solarcachegpu)
        add_test(NAME renderer_h36b_planetabove_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 planetabove)
        add_test(NAME renderer_h36b_planetabove_vulkan COMMAND renderer_h36b_weather_live_tests vulkan planetabove)
        add_test(NAME renderer_h36b_planetgradient_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 planetgradient)
        add_test(NAME renderer_h36b_planetgradient_vulkan COMMAND renderer_h36b_weather_live_tests vulkan planetgradient)
        add_test(NAME renderer_h36b_planetsolarreuse_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 planetsolarreuse)
        add_test(NAME renderer_h36b_planetsolarreuse_vulkan COMMAND renderer_h36b_weather_live_tests vulkan planetsolarreuse)
        add_test(NAME renderer_h36b_planetrefbench_d3d12 COMMAND renderer_h36b_weather_live_tests d3d12 planetrefbench smoke)
        add_test(NAME renderer_h36b_planetrefbench_vulkan COMMAND renderer_h36b_weather_live_tests vulkan planetrefbench smoke)
        add_test(NAME renderer_h36b_planetlight_vulkan COMMAND renderer_h36b_weather_live_tests vulkan planetlight)

        add_executable(renderer_gpu_culling_tests tests/renderer_gpu_culling_tests.cpp)
        target_include_directories(renderer_gpu_culling_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
        target_compile_features(renderer_gpu_culling_tests PRIVATE cxx_std_23)
        target_compile_definitions(renderer_gpu_culling_tests PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        target_compile_options(renderer_gpu_culling_tests PRIVATE /W4 /permissive- /Zc:__cplusplus /EHsc)
        target_link_libraries(renderer_gpu_culling_tests PRIVATE black_renderer black_rhi black_mesh_recursive_spatial_lod user32 gdi32)
        add_test(NAME renderer_gpu_culling_d3d12 COMMAND renderer_gpu_culling_tests)
        add_test(NAME renderer_gpu_culling_vulkan COMMAND renderer_gpu_culling_tests)
        add_test(NAME black_mesh_hierarchy_capacity_warp COMMAND renderer_gpu_culling_tests warp-hierarchy-only)
        add_test(NAME black_mesh_hierarchy_capacity_vulkan COMMAND renderer_gpu_culling_tests vulkan-hierarchy-only)
        set_tests_properties(black_mesh_hierarchy_capacity_vulkan PROPERTIES
            TIMEOUT 60 RUN_SERIAL TRUE LABELS "gpu;vulkan"
            ENVIRONMENT "BLACK_ENGINE_BACKEND=vulkan;BLACK_ENGINE_GPU=nvidia")
        set_tests_properties(black_mesh_hierarchy_capacity_warp PROPERTIES
            LABELS "software-graphics"
            ENVIRONMENT "BLACK_ENGINE_D3D12_OFFLINE_SHADERS=1;BLACK_ENGINE_D3D12_VERIFY_OFFLINE_SHADERS=1")
        set_tests_properties(renderer_gpu_culling_vulkan PROPERTIES ENVIRONMENT "BLACK_ENGINE_BACKEND=vulkan")

        add_executable(renderer_geometry_benchmark tests/renderer_geometry_benchmark.cpp)
        target_include_directories(renderer_geometry_benchmark PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
        target_compile_features(renderer_geometry_benchmark PRIVATE cxx_std_23)
        target_compile_definitions(renderer_geometry_benchmark PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        target_link_libraries(renderer_geometry_benchmark PRIVATE black_renderer black_rhi user32 gdi32)
        add_test(NAME renderer_geometry_benchmark_d3d12 COMMAND renderer_geometry_benchmark d3d12 smoke)
        add_test(NAME renderer_geometry_benchmark_vulkan COMMAND renderer_geometry_benchmark vulkan smoke)
        if(Python3_Interpreter_FOUND)
            foreach(api d3d12 vulkan)
                add_test(NAME renderer_shared_instances_${api}
                    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_shared_instance_geometry.py
                        $<TARGET_FILE:renderer_geometry_benchmark> ${api})
                add_test(NAME renderer_geometry_refit_${api}
                    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_geometry_refit.py
                        $<TARGET_FILE:renderer_geometry_benchmark> ${api})
            endforeach()
        endif()

        add_executable(renderer_gpu_lod_atlas_tests tests/renderer_gpu_lod_atlas_tests.cpp)
        target_include_directories(renderer_gpu_lod_atlas_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
        target_compile_features(renderer_gpu_lod_atlas_tests PRIVATE cxx_std_23)
        target_compile_definitions(renderer_gpu_lod_atlas_tests PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        target_compile_options(renderer_gpu_lod_atlas_tests PRIVATE /W4 /permissive- /Zc:__cplusplus /EHsc)
        target_link_libraries(renderer_gpu_lod_atlas_tests PRIVATE black_renderer black_rhi black_mesh_recursive_spatial_lod user32 gdi32)
        add_test(NAME renderer_stream_registration_recovery_warp
            COMMAND renderer_gpu_lod_atlas_tests --stream-registration-recovery)
        set_tests_properties(renderer_stream_registration_recovery_warp PROPERTIES
            TIMEOUT 90 RUN_SERIAL TRUE LABELS "software-graphics"
            ENVIRONMENT "BLACK_ENGINE_BLACK_HORIZON=0;BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1")
        add_test(NAME renderer_gpu_lod_owner_cache_d3d12 COMMAND renderer_gpu_lod_atlas_tests --owner-cache-only)
        set_tests_properties(renderer_gpu_lod_owner_cache_d3d12 PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE
            ENVIRONMENT "BLACK_ENGINE_BACKEND=d3d12;BLACK_ENGINE_GPU=nvidia;BLACK_ENGINE_BLACK_HORIZON=0")
        add_test(NAME renderer_gpu_lod_owner_cache_vulkan COMMAND renderer_gpu_lod_atlas_tests --owner-cache-only)
        set_tests_properties(renderer_gpu_lod_owner_cache_vulkan PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE
            ENVIRONMENT "BLACK_ENGINE_BACKEND=vulkan;BLACK_ENGINE_GPU=nvidia;BLACK_ENGINE_BLACK_HORIZON=0")
        add_test(NAME renderer_gpu_lod_atlas_d3d12 COMMAND renderer_gpu_lod_atlas_tests)
        add_test(NAME renderer_gpu_lod_atlas_vulkan COMMAND renderer_gpu_lod_atlas_tests)
        set_tests_properties(renderer_gpu_lod_atlas_vulkan PROPERTIES ENVIRONMENT "BLACK_ENGINE_BACKEND=vulkan")
        # Schedule the non-indirect hierarchy path explicitly; do not depend on
        # a developer's shell environment to exercise this fallback.
        foreach(api d3d12 vulkan)
            add_test(NAME renderer_gpu_culling_direct_${api} COMMAND renderer_gpu_culling_tests)
            add_test(NAME renderer_gpu_lod_atlas_direct_${api} COMMAND renderer_gpu_lod_atlas_tests)
            set_tests_properties(renderer_gpu_culling_direct_${api} renderer_gpu_lod_atlas_direct_${api}
                PROPERTIES RUN_SERIAL TRUE LABELS "gpu;${api};hierarchy-direct"
                ENVIRONMENT "BLACK_ENGINE_BACKEND=${api};BLACK_ENGINE_DISABLE_INDIRECT_DISPATCH=1")
        endforeach()
        add_test(NAME renderer_gpu_lod_atlas_no_validation_d3d12 COMMAND renderer_gpu_lod_atlas_tests)
        set_tests_properties(renderer_gpu_lod_atlas_no_validation_d3d12 PROPERTIES
            ENVIRONMENT "BLACK_ENGINE_ATLAS_TEST_NO_VALIDATION=1")
        add_test(NAME renderer_gpu_lod_atlas_no_validation_vulkan COMMAND renderer_gpu_lod_atlas_tests)
        set_tests_properties(renderer_gpu_lod_atlas_no_validation_vulkan PROPERTIES
            ENVIRONMENT "BLACK_ENGINE_BACKEND=vulkan;BLACK_ENGINE_ATLAS_TEST_NO_VALIDATION=1")
        add_test(NAME renderer_gpu_lod_terrain_preflight COMMAND renderer_gpu_lod_atlas_tests --legacy-terrain-preflight-only)
        set_tests_properties(renderer_gpu_lod_terrain_preflight PROPERTIES TIMEOUT 60 LABELS "cpu")
        foreach(api d3d12 vulkan)
            add_test(NAME renderer_native_terrain_parity_${api}
                COMMAND renderer_gpu_lod_atlas_tests --native-terrain-parity)
            add_test(NAME renderer_native_alpha_terrain_parity_${api}
                COMMAND renderer_gpu_lod_atlas_tests --native-alpha-terrain-parity)
            add_test(NAME renderer_legacy_terrain_atlas_parity_${api}
                COMMAND renderer_gpu_lod_atlas_tests --legacy-terrain-atlas-parity)
            set_tests_properties(renderer_native_terrain_parity_${api}
                renderer_native_alpha_terrain_parity_${api} renderer_legacy_terrain_atlas_parity_${api}
                PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE LABELS "native_graphics"
                ENVIRONMENT "BLACK_ENGINE_BACKEND=${api};BLACK_ENGINE_TERRAIN_PARITY_DUMP=")
        endforeach()
    endif()

    add_executable(retirement_tests tests/retirement_tests.cpp)
    target_link_libraries(retirement_tests PRIVATE black_math)
    add_test(NAME retirement COMMAND retirement_tests)

    add_executable(process_diagnostics_tests tests/process_diagnostics_tests.cpp)
    target_link_libraries(process_diagnostics_tests PRIVATE black_diagnostics)
    add_test(NAME process_diagnostics COMMAND process_diagnostics_tests)

    # The explicit nonfatal self-snapshot hook is compiled only into this dedicated test executable.
    add_executable(crash_diagnostics_tests tests/crash_diagnostics_tests.cpp engine/crash_diagnostics.cpp)
    target_compile_features(crash_diagnostics_tests PRIVATE cxx_std_23)
    target_include_directories(crash_diagnostics_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/engine)
    target_compile_definitions(crash_diagnostics_tests PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX BLACK_ENGINE_CRASH_TEST_HOOK)
    add_test(NAME crash_diagnostics COMMAND crash_diagnostics_tests)
    set_tests_properties(crash_diagnostics PROPERTIES TIMEOUT 20)

    add_executable(rhi_capabilities_tests tests/rhi_capabilities_tests.cpp)
    target_link_libraries(rhi_capabilities_tests PRIVATE black_rhi)
    add_test(NAME rhi_capabilities COMMAND rhi_capabilities_tests)

    add_executable(rhi_d3d12_shader_startup_tests tests/rhi_d3d12_shader_startup_tests.cpp)
    target_include_directories(rhi_d3d12_shader_startup_tests PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    add_dependencies(rhi_d3d12_shader_startup_tests black_d3d12_bytecode_extract)
    target_link_libraries(rhi_d3d12_shader_startup_tests PRIVATE black_rhi)
    add_test(NAME rhi_d3d12_shader_startup COMMAND rhi_d3d12_shader_startup_tests)
    add_executable(rhi_d3d12_cache_lifetime_tests tests/rhi_d3d12_cache_lifetime_tests.cpp)
    target_link_libraries(rhi_d3d12_cache_lifetime_tests PRIVATE black_rhi)
    add_test(NAME rhi_d3d12_cache_lifetime COMMAND rhi_d3d12_cache_lifetime_tests)
    set_tests_properties(rhi_d3d12_cache_lifetime PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
    add_test(NAME rhi_d3d12_staging COMMAND rhi_d3d12_cache_lifetime_tests --staging-only)
    set_tests_properties(rhi_d3d12_staging PROPERTIES TIMEOUT 45 SKIP_RETURN_CODE 77 RUN_SERIAL TRUE)
    add_test(NAME rhi_d3d12_ordered_teardown COMMAND rhi_d3d12_cache_lifetime_tests --ordered-teardown-only)
    set_tests_properties(rhi_d3d12_ordered_teardown PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)
    add_test(NAME rhi_d3d12_warp_ordered_teardown COMMAND rhi_d3d12_cache_lifetime_tests --warp-ordered-teardown-only)
    set_tests_properties(rhi_d3d12_warp_ordered_teardown PROPERTIES
        TIMEOUT 90 RUN_SERIAL TRUE LABELS "software-graphics"
        ENVIRONMENT "BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1")
    add_test(NAME rhi_d3d12_arena_recovery COMMAND rhi_d3d12_cache_lifetime_tests --arena-recovery-only)
    set_tests_properties(rhi_d3d12_arena_recovery PROPERTIES TIMEOUT 45 SKIP_RETURN_CODE 77 RUN_SERIAL TRUE)
    add_executable(black_mesh_streamed_scene_warp_tests tests/black_mesh_streamed_scene_warp_tests.cpp)
    target_link_libraries(black_mesh_streamed_scene_warp_tests PRIVATE black_renderer black_mesh_virtual_geometry_runtime black_rhi user32 gdi32)
    add_test(NAME black_mesh_streamed_scene_warp COMMAND black_mesh_streamed_scene_warp_tests)
    set_tests_properties(black_mesh_streamed_scene_warp PROPERTIES
        TIMEOUT 90 RUN_SERIAL TRUE LABELS "software-graphics"
        ENVIRONMENT "BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1")
    add_test(NAME black_mesh_native_base_pbr_warp
        COMMAND black_mesh_streamed_scene_warp_tests --pbr-warp)
    set_tests_properties(black_mesh_native_base_pbr_warp PROPERTIES
        TIMEOUT 180 RUN_SERIAL TRUE LABELS "software-graphics"
        ENVIRONMENT "BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1")
    add_test(NAME black_mesh_native_adaptive_pbr_warp
        COMMAND black_mesh_streamed_scene_warp_tests --adaptive-pbr-warp)
    set_tests_properties(black_mesh_native_adaptive_pbr_warp PROPERTIES
        TIMEOUT 180 RUN_SERIAL TRUE LABELS "software-graphics"
        ENVIRONMENT "BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1")
    add_test(NAME black_mesh_native_certified_mixed_pbr_warp
        COMMAND black_mesh_streamed_scene_warp_tests --mixed-pbr-warp)
    set_tests_properties(black_mesh_native_certified_mixed_pbr_warp PROPERTIES
        TIMEOUT 240 RUN_SERIAL TRUE LABELS "software-graphics"
        ENVIRONMENT "BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1")
    # Isolated compute proof using exact canonical offline shaders.
    add_test(NAME black_mesh_certified_gpu_key_prototype_warp
        COMMAND black_mesh_streamed_scene_warp_tests --gpu-key-warp)
    set_tests_properties(black_mesh_certified_gpu_key_prototype_warp PROPERTIES
        TIMEOUT 60 RUN_SERIAL TRUE LABELS "software-graphics"
        ENVIRONMENT "BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1;BLACK_ENGINE_D3D12_OFFLINE_SHADERS=1;BLACK_ENGINE_D3D12_VERIFY_OFFLINE_SHADERS=1")
    add_test(NAME black_mesh_native_gpu_certified_mixed_pbr_warp
        COMMAND black_mesh_streamed_scene_warp_tests --gpu-mixed-pbr-warp)
    set_tests_properties(black_mesh_native_gpu_certified_mixed_pbr_warp PROPERTIES
        TIMEOUT 360 RUN_SERIAL TRUE LABELS "software-graphics"
        ENVIRONMENT "BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1;BLACK_ENGINE_D3D12_OFFLINE_SHADERS=1;BLACK_ENGINE_D3D12_VERIFY_OFFLINE_SHADERS=1")
    add_test(NAME black_mesh_certified_resident_args_warp
        COMMAND black_mesh_streamed_scene_warp_tests --gpu-resident-mask-warp)
    set_tests_properties(black_mesh_certified_resident_args_warp PROPERTIES
        TIMEOUT 90 RUN_SERIAL TRUE LABELS "software-graphics"
        ENVIRONMENT "BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1;BLACK_ENGINE_D3D12_OFFLINE_SHADERS=1;BLACK_ENGINE_D3D12_VERIFY_OFFLINE_SHADERS=1")
    add_test(NAME black_mesh_native_gpu_resident_mask_pbr_warp
        COMMAND black_mesh_streamed_scene_warp_tests --gpu-raster-mask-warp)
    set_tests_properties(black_mesh_native_gpu_resident_mask_pbr_warp PROPERTIES
        TIMEOUT 360 RUN_SERIAL TRUE LABELS "software-graphics"
        ENVIRONMENT "BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1;BLACK_ENGINE_D3D12_OFFLINE_SHADERS=1;BLACK_ENGINE_D3D12_VERIFY_OFFLINE_SHADERS=1")
    option(BLACK_ENGINE_NATIVE_STREAMED_SCENE_TESTS
        "Opt in to physical NVIDIA D3D12/Vulkan streamed framebuffer tests" OFF)
    if(BLACK_ENGINE_NATIVE_STREAMED_SCENE_TESTS)
        add_test(NAME black_mesh_streamed_scene_native_d3d12
            COMMAND black_mesh_streamed_scene_warp_tests --d3d12)
        add_test(NAME black_mesh_streamed_scene_native_vulkan
            COMMAND black_mesh_streamed_scene_warp_tests --vulkan)
        add_test(NAME black_mesh_native_base_pbr_d3d12
            COMMAND black_mesh_streamed_scene_warp_tests --pbr-d3d12)
        add_test(NAME black_mesh_native_base_pbr_vulkan
            COMMAND black_mesh_streamed_scene_warp_tests --pbr-vulkan)
        add_test(NAME black_mesh_native_adaptive_pbr_d3d12
            COMMAND black_mesh_streamed_scene_warp_tests --adaptive-pbr-d3d12)
        add_test(NAME black_mesh_native_adaptive_pbr_vulkan
            COMMAND black_mesh_streamed_scene_warp_tests --adaptive-pbr-vulkan)
        set_tests_properties(black_mesh_native_adaptive_pbr_d3d12 black_mesh_native_adaptive_pbr_vulkan
            PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE LABELS "native-graphics"
            ENVIRONMENT "BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1")
        add_test(NAME black_mesh_native_certified_mixed_pbr_d3d12
            COMMAND black_mesh_streamed_scene_warp_tests --mixed-pbr-d3d12)
        add_test(NAME black_mesh_native_certified_mixed_pbr_vulkan
            COMMAND black_mesh_streamed_scene_warp_tests --mixed-pbr-vulkan)
        add_test(NAME black_mesh_certified_gpu_key_prototype_d3d12
            COMMAND black_mesh_streamed_scene_warp_tests --gpu-key-d3d12)
        add_test(NAME black_mesh_certified_gpu_key_prototype_vulkan
            COMMAND black_mesh_streamed_scene_warp_tests --gpu-key-vulkan)
        set_tests_properties(black_mesh_certified_gpu_key_prototype_d3d12 black_mesh_certified_gpu_key_prototype_vulkan
            PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE LABELS "native-graphics"
            ENVIRONMENT "BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1")
        add_test(NAME black_mesh_native_gpu_certified_mixed_pbr_d3d12
            COMMAND black_mesh_streamed_scene_warp_tests --gpu-mixed-pbr-d3d12)
        add_test(NAME black_mesh_native_gpu_certified_mixed_pbr_vulkan
            COMMAND black_mesh_streamed_scene_warp_tests --gpu-mixed-pbr-vulkan)
        set_tests_properties(black_mesh_native_gpu_certified_mixed_pbr_d3d12 black_mesh_native_gpu_certified_mixed_pbr_vulkan
            PROPERTIES TIMEOUT 360 RUN_SERIAL TRUE LABELS "native-graphics"
            ENVIRONMENT "BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1")
        add_test(NAME black_mesh_certified_resident_args_d3d12
            COMMAND black_mesh_streamed_scene_warp_tests --gpu-resident-mask-d3d12)
        add_test(NAME black_mesh_certified_resident_args_vulkan
            COMMAND black_mesh_streamed_scene_warp_tests --gpu-resident-mask-vulkan)
        set_tests_properties(black_mesh_certified_resident_args_d3d12 black_mesh_certified_resident_args_vulkan
            PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE LABELS "native-graphics"
            ENVIRONMENT "BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1")
        add_test(NAME black_mesh_native_gpu_resident_mask_pbr_d3d12
            COMMAND black_mesh_streamed_scene_warp_tests --gpu-raster-mask-d3d12)
        add_test(NAME black_mesh_native_gpu_resident_mask_pbr_vulkan
            COMMAND black_mesh_streamed_scene_warp_tests --gpu-raster-mask-vulkan)
        set_tests_properties(black_mesh_native_gpu_resident_mask_pbr_d3d12 black_mesh_native_gpu_resident_mask_pbr_vulkan
            PROPERTIES TIMEOUT 360 RUN_SERIAL TRUE LABELS "native-graphics"
            ENVIRONMENT "BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1")
        set_tests_properties(black_mesh_native_certified_mixed_pbr_d3d12 black_mesh_native_certified_mixed_pbr_vulkan
            PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE LABELS "native-graphics"
            ENVIRONMENT "BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1")
        set_tests_properties(black_mesh_native_base_pbr_d3d12 black_mesh_native_base_pbr_vulkan
            PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE LABELS "native-graphics"
            ENVIRONMENT "BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1")
        set_tests_properties(black_mesh_streamed_scene_native_d3d12 black_mesh_streamed_scene_native_vulkan
            PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE LABELS "native-graphics"
            ENVIRONMENT "BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1")
    endif()
    add_executable(black_mesh_extended_page_warp_tests tests/black_mesh_extended_page_warp_tests.cpp)
    target_link_libraries(black_mesh_extended_page_warp_tests PRIVATE black_mesh_virtual_geometry_runtime black_mesh_gpu_page_cache black_rhi)
    add_test(NAME black_mesh_extended_page_warp COMMAND black_mesh_extended_page_warp_tests)
    set_tests_properties(black_mesh_extended_page_warp PROPERTIES
        TIMEOUT 90 RUN_SERIAL TRUE LABELS "software-graphics"
        ENVIRONMENT "BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1")
    add_executable(rhi_d3d12_tests tests/rhi_d3d12_tests.cpp)
    target_link_libraries(rhi_d3d12_tests PRIVATE black_rhi black_frame_graph black_horizon black_math)
    add_test(NAME rhi_d3d12_placed_buffers COMMAND rhi_d3d12_tests --placed-buffers-only)
    set_tests_properties(rhi_d3d12_placed_buffers PROPERTIES TIMEOUT 45 SKIP_RETURN_CODE 77 RUN_SERIAL TRUE)
    add_test(NAME rhi_d3d12_warp_placed_buffers COMMAND rhi_d3d12_tests --warp-placed-buffers-only)
    set_tests_properties(rhi_d3d12_warp_placed_buffers PROPERTIES
        TIMEOUT 90 SKIP_RETURN_CODE 77 RUN_SERIAL TRUE LABELS "software-graphics"
        ENVIRONMENT "BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1")
    # Retain symbols for the optimized D3D12 regression executables. A Release
    # crash dump without a matching engine image/debug record cannot identify
    # the originating RHI call. Keep Release optimization and link folding.
    if(MSVC)
        target_compile_options(black_rhi PRIVATE "$<$<CONFIG:Release>:/Z7>")
        foreach(d3d12_test IN ITEMS rhi_d3d12_tests rhi_d3d12_cache_lifetime_tests)
            target_compile_options(${d3d12_test} PRIVATE "$<$<CONFIG:Release>:/Z7>")
            target_link_options(${d3d12_test} PRIVATE
                "$<$<CONFIG:Release>:/DEBUG:FULL;/OPT:REF;/OPT:ICF>")
        endforeach()
    endif()
    # Keep the CTest launch wrapper to preserve the GPU child process's
    # actual exit code. Earlier failures were intermittent, including a
    # recorded access violation; the wrapper itself is not proof of cause
    # or recovery. Never convert a failed child process into a pass.
    set(BLACK_ENGINE_D3D12_CTEST_WRAPPER
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_d3d12_ctest.cmake")
    # BE-026: each phase retains its original assertions. No-argument
    # rhi_d3d12_tests/rhi_vulkan_tests still run the full ordered suite.
    set(_rhi_shards surface sampling environment material compute lifecycle)
    function(black_add_d3d12_shards suffix gpu)
        foreach(phase IN LISTS _rhi_shards)
            if(phase STREQUAL "surface")
                set(test_name "rhi_d3d12${suffix}")
            else()
                set(test_name "rhi_d3d12${suffix}_${phase}")
            endif()
            add_test(NAME "${test_name}"
                COMMAND ${CMAKE_COMMAND}
                    "-DTEST_EXE=$<TARGET_FILE:rhi_d3d12_tests>"
                    "-DTEST_GPU=${gpu}"
                    "-DTEST_SHARD=${phase}"
                    -P "${BLACK_ENGINE_D3D12_CTEST_WRAPPER}")
            set_tests_properties("${test_name}" PROPERTIES
                TIMEOUT 150 RUN_SERIAL TRUE LABELS "rhi-shard;gpu;d3d12"
                SKIP_REGULAR_EXPRESSION "BLACK_RHI_NO_ADAPTER")
        endforeach()
    endfunction()
    black_add_d3d12_shards("" "")
    add_test(NAME rhi_d3d12_warp_compute
        COMMAND ${CMAKE_COMMAND}
            "-DTEST_EXE=$<TARGET_FILE:rhi_d3d12_tests>"
            "-DTEST_GPU=warp" "-DTEST_SHARD=compute"
            -P "${BLACK_ENGINE_D3D12_CTEST_WRAPPER}")
    set_tests_properties(rhi_d3d12_warp_compute PROPERTIES
        TIMEOUT 150 RUN_SERIAL TRUE LABELS "software-graphics"
        ENVIRONMENT "BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1")
    add_test(NAME rhi_d3d12_shard_invalid COMMAND rhi_d3d12_tests --shard=invalid)
    set_tests_properties(rhi_d3d12_shard_invalid PROPERTIES
        WILL_FAIL TRUE TIMEOUT 5 LABELS "rhi-shard-cli")

    add_executable(black_horizon_temporal_resolve_gpu_tests tests/black_horizon_temporal_resolve_gpu_tests.cpp)
    target_link_libraries(black_horizon_temporal_resolve_gpu_tests PRIVATE black_rhi black_horizon)
    add_test(NAME black_horizon_temporal_resolve_gpu COMMAND black_horizon_temporal_resolve_gpu_tests)
    add_executable(black_scene_light_tiles_tests tests/black_scene_light_tiles_tests.cpp)
    target_link_libraries(black_scene_light_tiles_tests PRIVATE black_horizon)
    add_test(NAME black_scene_light_tiles COMMAND black_scene_light_tiles_tests)
    add_executable(black_geometry_buffer_gpu_tests tests/black_geometry_buffer_gpu_tests.cpp)
    target_link_libraries(black_geometry_buffer_gpu_tests PRIVATE black_rhi black_frame_graph)
    add_test(NAME black_geometry_buffer_gpu COMMAND black_geometry_buffer_gpu_tests)
    add_executable(black_horizon_gi_adaptive_raster_tests tests/black_horizon_gi_adaptive_raster_tests.cpp)
    target_link_libraries(black_horizon_gi_adaptive_raster_tests PRIVATE black_rhi black_horizon)
    add_executable(black_horizon_gi_candidate_field_tests tests/black_horizon_gi_candidate_field_tests.cpp)
    target_link_libraries(black_horizon_gi_candidate_field_tests PRIVATE black_horizon)
    add_test(NAME black_horizon_gi_candidate_field COMMAND black_horizon_gi_candidate_field_tests)
    add_executable(black_horizon_gi_world_bake tests/black_horizon_gi_world_bake.cpp)
    target_link_libraries(black_horizon_gi_world_bake PRIVATE black_rhi black_horizon)
    add_executable(black_horizon_gi_region_atlas_gpu_tests tests/black_horizon_gi_region_atlas_gpu_tests.cpp)
    target_link_libraries(black_horizon_gi_region_atlas_gpu_tests PRIVATE black_rhi black_horizon)
    add_executable(black_horizon_gi_fast_live_gpu_tests tests/black_horizon_gi_fast_live_gpu_tests.cpp)
    target_link_libraries(black_horizon_gi_fast_live_gpu_tests PRIVATE black_rhi black_horizon)
    add_executable(black_horizon_gi_publication_gpu_tests tests/black_horizon_gi_publication_gpu_tests.cpp)
    target_link_libraries(black_horizon_gi_publication_gpu_tests PRIVATE black_rhi black_horizon)
    add_executable(black_horizon_gi_update_gpu_tests tests/black_horizon_gi_update_gpu_tests.cpp)
    target_link_libraries(black_horizon_gi_update_gpu_tests PRIVATE black_rhi black_horizon)
    add_executable(black_horizon_gi_pack_gpu_tests tests/black_horizon_gi_pack_gpu_tests.cpp)
    target_link_libraries(black_horizon_gi_pack_gpu_tests PRIVATE black_rhi black_horizon)
    add_executable(black_bvg_queue_replay_gpu_tests tests/black_bvg_queue_replay_gpu_tests.cpp)
    target_link_libraries(black_bvg_queue_replay_gpu_tests PRIVATE black_rhi black_horizon)
    add_executable(black_bvg_direct_input_gpu_tests tests/black_bvg_direct_input_gpu_tests.cpp)
    target_link_libraries(black_bvg_direct_input_gpu_tests PRIVATE black_rhi black_horizon)
    add_executable(black_bvg_parallel_prefix_gpu_tests tests/black_bvg_parallel_prefix_gpu_tests.cpp)
    target_link_libraries(black_bvg_parallel_prefix_gpu_tests PRIVATE black_rhi black_horizon)
    add_executable(black_horizon_gi_room_gpu_tests tests/black_horizon_gi_room_gpu_tests.cpp)
    target_link_libraries(black_horizon_gi_room_gpu_tests PRIVATE black_rhi black_horizon)
    add_executable(black_horizon_gi_adaptive_gpu_tests tests/black_horizon_gi_adaptive_gpu_tests.cpp)
    target_link_libraries(black_horizon_gi_adaptive_gpu_tests PRIVATE black_rhi black_horizon)
    add_executable(black_horizon_gi_surface_gpu_tests tests/black_horizon_gi_surface_gpu_tests.cpp)
    target_link_libraries(black_horizon_gi_surface_gpu_tests PRIVATE black_rhi black_horizon)
    add_executable(black_horizon_gi_dense_gpu_tests tests/black_horizon_gi_dense_gpu_tests.cpp)
    target_link_libraries(black_horizon_gi_dense_gpu_tests PRIVATE black_rhi black_horizon)
    add_executable(black_horizon_gi_hybrid_gpu_tests tests/black_horizon_gi_hybrid_gpu_tests.cpp)
    target_link_libraries(black_horizon_gi_hybrid_gpu_tests PRIVATE black_rhi black_horizon)
    add_executable(black_horizon_gi_visibility_gpu_tests tests/black_horizon_gi_visibility_gpu_tests.cpp)
    target_link_libraries(black_horizon_gi_visibility_gpu_tests PRIVATE black_rhi black_horizon)
    add_executable(black_horizon_gi_scene_gpu_tests tests/black_horizon_gi_scene_gpu_tests.cpp)
    target_link_libraries(black_horizon_gi_scene_gpu_tests PRIVATE black_rhi black_horizon)
    add_executable(black_horizon_gi_receiver_gpu_tests tests/black_horizon_gi_receiver_gpu_tests.cpp)
    target_link_libraries(black_horizon_gi_receiver_gpu_tests PRIVATE black_rhi black_horizon)
    add_test(NAME black_horizon_gi_receiver_vk COMMAND black_horizon_gi_receiver_gpu_tests vulkan)
    add_test(NAME black_horizon_gi_receiver_dx12 COMMAND black_horizon_gi_receiver_gpu_tests d3d12)
    set_tests_properties(black_horizon_gi_receiver_vk black_horizon_gi_receiver_dx12 PROPERTIES RUN_SERIAL TRUE)
    add_executable(black_horizon_gi_transport_gpu_tests tests/black_horizon_gi_transport_gpu_tests.cpp)
    target_link_libraries(black_horizon_gi_transport_gpu_tests PRIVATE black_rhi black_horizon)
    add_test(NAME black_horizon_gi_transport_vk COMMAND black_horizon_gi_transport_gpu_tests vulkan)
    add_test(NAME black_horizon_gi_transport_dx12 COMMAND black_horizon_gi_transport_gpu_tests d3d12)
    set_tests_properties(black_horizon_gi_transport_vk black_horizon_gi_transport_dx12 PROPERTIES RUN_SERIAL TRUE)
    add_executable(black_horizon_gi_trace_gpu_tests tests/black_horizon_gi_trace_gpu_tests.cpp)
    target_link_libraries(black_horizon_gi_trace_gpu_tests PRIVATE black_rhi black_horizon)
    add_test(NAME black_horizon_gi_trace_vk COMMAND black_horizon_gi_trace_gpu_tests vulkan)
    add_test(NAME black_horizon_gi_trace_dx12 COMMAND black_horizon_gi_trace_gpu_tests d3d12)
    set_tests_properties(black_horizon_gi_trace_vk black_horizon_gi_trace_dx12 PROPERTIES RUN_SERIAL TRUE)
    add_executable(black_horizon_local_shadow_atlas_gpu_tests tests/black_horizon_local_shadow_atlas_gpu_tests.cpp)
    target_link_libraries(black_horizon_local_shadow_atlas_gpu_tests PRIVATE black_rhi black_horizon)
    add_test(NAME black_horizon_local_shadow_atlas_vk COMMAND black_horizon_local_shadow_atlas_gpu_tests vulkan)
    add_test(NAME black_horizon_local_shadow_atlas_dx12 COMMAND black_horizon_local_shadow_atlas_gpu_tests d3d12)
    set_tests_properties(black_horizon_local_shadow_atlas_vk black_horizon_local_shadow_atlas_dx12 PROPERTIES RUN_SERIAL TRUE)

    add_executable(rhi_vulkan_tests tests/rhi_vulkan_tests.cpp)
    target_link_libraries(rhi_vulkan_tests PRIVATE black_rhi black_frame_graph black_horizon black_math)
    foreach(phase IN LISTS _rhi_shards)
        if(phase STREQUAL "surface")
            set(test_name rhi_vulkan)
        else()
            set(test_name "rhi_vulkan_${phase}")
        endif()
        add_test(NAME "${test_name}" COMMAND rhi_vulkan_tests "--shard=${phase}")
        set_tests_properties("${test_name}" PROPERTIES
            TIMEOUT 150 RUN_SERIAL TRUE LABELS "rhi-shard;gpu;vulkan"
            SKIP_RETURN_CODE 77)
    endforeach()
    add_test(NAME rhi_vulkan_shard_invalid COMMAND rhi_vulkan_tests --shard=invalid)
    set_tests_properties(rhi_vulkan_shard_invalid PROPERTIES
        WILL_FAIL TRUE TIMEOUT 5 LABELS "rhi-shard-cli")
    add_test(NAME rhi_vulkan_begin_recovery COMMAND rhi_vulkan_tests --begin-recovery-phase-only)
    set_tests_properties(rhi_vulkan_begin_recovery PROPERTIES TIMEOUT 45 SKIP_RETURN_CODE 77)
    add_test(NAME rhi_vulkan_abort_recovery COMMAND rhi_vulkan_tests --abort-recovery-only)
    set_tests_properties(rhi_vulkan_abort_recovery PROPERTIES TIMEOUT 45 SKIP_RETURN_CODE 77)
    add_test(NAME rhi_vulkan_failed_submit COMMAND rhi_vulkan_tests --failed-submit-only)
    set_tests_properties(rhi_vulkan_failed_submit PROPERTIES TIMEOUT 45 SKIP_RETURN_CODE 77)
    add_test(NAME rhi_vulkan_submission_timeline COMMAND rhi_vulkan_tests --submission-timeline-only)
    set_tests_properties(rhi_vulkan_submission_timeline PROPERTIES TIMEOUT 45 SKIP_RETURN_CODE 77 RUN_SERIAL TRUE)
    add_test(NAME rhi_vulkan_arena_recovery COMMAND rhi_vulkan_tests --arena-recovery-only)
    set_tests_properties(rhi_vulkan_arena_recovery PROPERTIES TIMEOUT 45 SKIP_RETURN_CODE 77 RUN_SERIAL TRUE)
    add_test(NAME rhi_vulkan_wsi_abort_recovery COMMAND rhi_vulkan_tests --wsi-abort-recovery-only)
    set_tests_properties(rhi_vulkan_wsi_abort_recovery PROPERTIES TIMEOUT 45 SKIP_RETURN_CODE 77)

    add_executable(rhi_opengl_tests tests/rhi_opengl_tests.cpp)
    target_link_libraries(rhi_opengl_tests PRIVATE black_rhi)
    add_test(NAME rhi_opengl COMMAND rhi_opengl_tests)

    # Potato-tier variants (verification hardening §2.2/2.3): the same suites
    # run with BLACK_ENGINE_GPU=igpu so the integrated GPU is exercised on
    # purpose. Suites exit SUCCESS with a note when no iGPU matches.
    add_executable(rhi_d3d9_tests tests/rhi_d3d9_tests.cpp)
    target_link_libraries(rhi_d3d9_tests PRIVATE black_rhi)
    add_test(NAME rhi_d3d9 COMMAND rhi_d3d9_tests)
    add_test(NAME rhi_d3d9_recovery COMMAND rhi_d3d9_tests --recovery-probe)
    set_tests_properties(rhi_d3d9_recovery PROPERTIES TIMEOUT 30 LABELS "gpu;d3d9;recovery")

    add_executable(rhi_d3d11_tests tests/rhi_d3d11_tests.cpp)
    target_link_libraries(rhi_d3d11_tests PRIVATE black_rhi)
    add_test(NAME rhi_d3d11 COMMAND rhi_d3d11_tests)
    add_test(NAME rhi_d3d11_igpu COMMAND rhi_d3d11_tests)
    set_tests_properties(rhi_d3d11_igpu PROPERTIES ENVIRONMENT "BLACK_ENGINE_GPU=igpu")

    black_add_d3d12_shards("_igpu" "igpu")
    # DISABLED with evidence: the Intel UHD (RaptorLake-S) Vulkan driver
    # segfaults at first acquire/render on this host (device creation, swap
    # chain and pipeline all succeed; the crash is driver-internal, exit 139,
    # frame 0, before any draw). Track BE-026 and docs/KNOWN_FAILURES.md;
    # keep the full qualification explicitly disabled until a documented
    # Intel driver update and separately authorized hardware check pass.
    add_test(NAME rhi_vulkan_igpu COMMAND rhi_vulkan_tests)
    set_tests_properties(rhi_vulkan_igpu PROPERTIES
        ENVIRONMENT "BLACK_ENGINE_GPU=igpu"
        DISABLED TRUE)
    add_test(NAME rhi_opengl_igpu COMMAND rhi_opengl_tests)
    set_tests_properties(rhi_opengl_igpu PROPERTIES ENVIRONMENT "BLACK_ENGINE_GPU=igpu")
endif()

if(WIN32)
    add_executable(black_bench tools/benchmark/bench.cpp)
    target_compile_features(black_bench PRIVATE cxx_std_23)
    target_compile_definitions(black_bench PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_compile_options(black_bench PRIVATE /W4 /permissive- /Zc:__cplusplus /EHsc)
    target_include_directories(black_bench PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/engine)
    target_link_libraries(black_bench PRIVATE black_renderer black_rhi black_diagnostics user32 gdi32)

    add_executable(black_engine WIN32
        apps/engine/main.cpp
        apps/engine/app.rc
        apps/engine/app.manifest
    )
    target_compile_features(black_engine PRIVATE cxx_std_23)
    target_compile_definitions(black_engine PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_compile_options(black_engine PRIVATE /W4 /permissive- /Zc:__cplusplus /EHsc
        $<$<CONFIG:Release>:/GL>)
    target_link_libraries(black_engine PRIVATE black_renderer black_math black_diagnostics black_gltf_import imm32 user32 gdi32 delayimp oleacc ole32 oleaut32 uuid uiautomationcore comctl32 msimg32)
    if(BLACK_ENGINE_INTELLIGENCE)
        target_compile_definitions(black_engine PRIVATE BLACK_ENGINE_INTELLIGENCE_EDITOR=1)
        target_link_libraries(black_engine PRIVATE black_intelligence)
    endif()
    target_link_options(black_engine PRIVATE
        $<$<CONFIG:Release>:/LTCG /OPT:REF /OPT:ICF>
        "/DELAYLOAD:d3d12.dll"
        "/DELAYLOAD:d3d11.dll"
        "/DELAYLOAD:d3d9.dll"
        "/DELAYLOAD:dxgi.dll"
        "/DELAYLOAD:d3dcompiler_47.dll"
        "/DELAYLOAD:opengl32.dll"
        "/DELAYLOAD:pdh.dll"
        "/DELAYLOAD:imm32.dll")
    set_target_properties(black_engine PROPERTIES CXX_EXTENSIONS OFF)

    add_executable(black_skin_preview apps/engine/skin_preview.cpp)
    target_compile_features(black_skin_preview PRIVATE cxx_std_23)
    target_compile_definitions(black_skin_preview PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_compile_options(black_skin_preview PRIVATE /W4 /permissive- /Zc:__cplusplus /EHsc)
    target_link_libraries(black_skin_preview PRIVATE black_renderer black_math black_gltf_import black_fbx_skin_import black_skin_playback black_animation_runtime black_skin_gpu black_character_cook_lib black_character_editor_session bcrypt user32 gdi32)
    set_target_properties(black_skin_preview PROPERTIES CXX_EXTENSIONS OFF)
    add_executable(black_geometry_cache_preview apps/engine/geometry_cache_preview.cpp)
    target_compile_features(black_geometry_cache_preview PRIVATE cxx_std_23)
    target_compile_definitions(black_geometry_cache_preview PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_compile_options(black_geometry_cache_preview PRIVATE /W4 /permissive- /Zc:__cplusplus /EHsc)
    target_link_libraries(black_geometry_cache_preview PRIVATE black_renderer black_math black_geometry_cache user32 gdi32)
    set_target_properties(black_geometry_cache_preview PROPERTIES CXX_EXTENSIONS OFF)

endif()
