cmake_minimum_required(VERSION 3.25)
project(BlackEngine VERSION 0.1.0 LANGUAGES CXX RC)

# MSVC's compiler PDB server can otherwise reject independent target builds
# with C1041 when multiple compiler processes touch their vc*.pdb files.
# /FS serializes PDB writes without disabling parallel compilation.
if(MSVC)
    add_compile_options(/FS)
endif()

add_library(black_geometry_validation STATIC
    engine/geometry_validation.cpp
)
target_compile_features(black_geometry_validation PUBLIC cxx_std_23)
target_include_directories(black_geometry_validation PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set_target_properties(black_geometry_validation PROPERTIES CXX_EXTENSIONS OFF)

add_library(black_horizon STATIC
    engine/black_horizon.cpp
    engine/black_horizon_atmosphere.cpp
    engine/black_horizon_normal.cpp
    engine/black_horizon_environment_asset.cpp
    engine/black_horizon_rgbe.cpp
    engine/black_horizon_textured_pbr.cpp
)
target_compile_features(black_horizon PUBLIC cxx_std_23)
target_include_directories(black_horizon PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set_target_properties(black_horizon PROPERTIES CXX_EXTENSIONS OFF)

add_library(black_mesh_obj_import STATIC engine/mesh_obj_import.cpp)
target_compile_features(black_mesh_obj_import PUBLIC cxx_std_23)
target_include_directories(black_mesh_obj_import PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set_target_properties(black_mesh_obj_import PROPERTIES CXX_EXTENSIONS OFF)

add_library(black_png_image STATIC engine/png_image.cpp)
target_compile_features(black_png_image PUBLIC cxx_std_23)
target_include_directories(black_png_image PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set_target_properties(black_png_image PROPERTIES CXX_EXTENSIONS OFF)

add_library(black_gltf_import STATIC engine/gltf_import.cpp)
target_compile_features(black_gltf_import PUBLIC cxx_std_23)
target_include_directories(black_gltf_import PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
target_link_libraries(black_gltf_import PUBLIC black_png_image)
set_target_properties(black_gltf_import PROPERTIES CXX_EXTENSIONS OFF)

add_library(black_math STATIC engine/black_math.cpp engine/camera.cpp engine/scene.cpp engine/bsx_asset.cpp)
target_compile_features(black_math PUBLIC cxx_std_23)
target_include_directories(black_math PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set_target_properties(black_math PROPERTIES CXX_EXTENSIONS OFF)
# scene.cpp validates meshes and now owns Horizon scene-lighting state.
# Both dependencies are part of black_math's public Scene surface.
target_link_libraries(black_math PUBLIC black_geometry_validation black_horizon)

add_library(black_mesh_clusters STATIC engine/black_mesh_clusters.cpp)
target_compile_features(black_mesh_clusters PUBLIC cxx_std_23)
target_include_directories(black_mesh_clusters PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set_target_properties(black_mesh_clusters PROPERTIES CXX_EXTENSIONS OFF)
add_library(black_mesh_simplification STATIC engine/black_mesh_simplification.cpp)
target_compile_features(black_mesh_simplification PUBLIC cxx_std_23)
target_include_directories(black_mesh_simplification PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set_target_properties(black_mesh_simplification PROPERTIES CXX_EXTENSIONS OFF)
add_library(black_mesh_geometric_error STATIC engine/black_mesh_geometric_error.cpp)
target_compile_features(black_mesh_geometric_error PUBLIC cxx_std_23)
target_include_directories(black_mesh_geometric_error PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set_target_properties(black_mesh_geometric_error PROPERTIES CXX_EXTENSIONS OFF)
add_library(black_mesh_parent_representation STATIC engine/black_mesh_parent_representation.cpp)
target_compile_features(black_mesh_parent_representation PUBLIC cxx_std_23)
target_include_directories(black_mesh_parent_representation PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
target_link_libraries(black_mesh_parent_representation PUBLIC black_mesh_clusters black_mesh_simplification black_mesh_geometric_error)
set_target_properties(black_mesh_parent_representation PROPERTIES CXX_EXTENSIONS OFF)
add_library(black_mesh_lod_hierarchy STATIC engine/black_mesh_lod_hierarchy.cpp)
target_compile_features(black_mesh_lod_hierarchy PUBLIC cxx_std_23)
target_include_directories(black_mesh_lod_hierarchy PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
target_link_libraries(black_mesh_lod_hierarchy PUBLIC black_mesh_parent_representation)
set_target_properties(black_mesh_lod_hierarchy PROPERTIES CXX_EXTENSIONS OFF)
add_library(black_mesh_spatial_lod STATIC engine/black_mesh_spatial_lod.cpp)
target_compile_features(black_mesh_spatial_lod PUBLIC cxx_std_23)
target_include_directories(black_mesh_spatial_lod PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
target_link_libraries(black_mesh_spatial_lod PUBLIC black_mesh_parent_representation)
set_target_properties(black_mesh_spatial_lod PROPERTIES CXX_EXTENSIONS OFF)
add_library(black_mesh_lod_transition STATIC engine/black_mesh_lod_transition.cpp)
target_compile_features(black_mesh_lod_transition PUBLIC cxx_std_23)
target_include_directories(black_mesh_lod_transition PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set_target_properties(black_mesh_lod_transition PROPERTIES CXX_EXTENSIONS OFF)
add_library(black_mesh_recursive_spatial_lod STATIC engine/black_mesh_recursive_spatial_lod.cpp)
target_compile_features(black_mesh_recursive_spatial_lod PUBLIC cxx_std_23)
target_include_directories(black_mesh_recursive_spatial_lod PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
target_link_libraries(black_mesh_recursive_spatial_lod PUBLIC black_mesh_spatial_lod black_mesh_lod_selection black_mesh_lod_transition)
set_target_properties(black_mesh_recursive_spatial_lod PROPERTIES CXX_EXTENSIONS OFF)
add_library(black_mesh_lod_selection STATIC engine/black_mesh_lod_selection.cpp)
target_compile_features(black_mesh_lod_selection PUBLIC cxx_std_23)
target_include_directories(black_mesh_lod_selection PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set_target_properties(black_mesh_lod_selection PROPERTIES CXX_EXTENSIONS OFF)

add_library(black_mesh_lod_runtime STATIC engine/black_mesh_lod_runtime.cpp)
target_compile_features(black_mesh_lod_runtime PUBLIC cxx_std_23)
target_include_directories(black_mesh_lod_runtime PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
target_link_libraries(black_mesh_lod_runtime PUBLIC black_mesh_recursive_spatial_lod black_math)
set_target_properties(black_mesh_lod_runtime PROPERTIES CXX_EXTENSIONS OFF)
add_library(black_mesh_hierarchy STATIC engine/black_mesh_hierarchy.cpp)
target_compile_features(black_mesh_hierarchy PUBLIC cxx_std_23)
target_include_directories(black_mesh_hierarchy PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
target_link_libraries(black_mesh_hierarchy PUBLIC black_mesh_clusters)
set_target_properties(black_mesh_hierarchy PROPERTIES CXX_EXTENSIONS OFF)
add_library(black_mesh_gpu_lod STATIC engine/black_mesh_gpu_lod.cpp engine/black_mesh_asset.cpp)
target_compile_features(black_mesh_gpu_lod PUBLIC cxx_std_23)
target_include_directories(black_mesh_gpu_lod PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
target_link_libraries(black_mesh_gpu_lod PUBLIC black_mesh_recursive_spatial_lod black_mesh_hierarchy black_math)
set_target_properties(black_mesh_gpu_lod PROPERTIES CXX_EXTENSIONS OFF)

add_library(black_mesh_page_residency STATIC engine/black_mesh_page_residency.cpp)
add_library(black_mesh_page_reader STATIC engine/black_mesh_page_reader.cpp)
target_compile_features(black_mesh_page_reader PUBLIC cxx_std_23)
target_include_directories(black_mesh_page_reader PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
target_link_libraries(black_mesh_page_reader PUBLIC black_mesh_page_residency black_mesh_gpu_lod)
set_target_properties(black_mesh_page_reader PROPERTIES CXX_EXTENSIONS OFF)
add_library(black_mesh_streaming_runtime STATIC engine/black_mesh_streaming_runtime.cpp)
target_compile_features(black_mesh_streaming_runtime PUBLIC cxx_std_23)
target_include_directories(black_mesh_streaming_runtime PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
target_link_libraries(black_mesh_streaming_runtime PUBLIC black_mesh_page_reader black_mesh_page_residency)
set_target_properties(black_mesh_streaming_runtime PROPERTIES CXX_EXTENSIONS OFF)
add_library(black_mesh_gpu_page_cache STATIC engine/black_mesh_gpu_page_cache.cpp)
target_compile_features(black_mesh_gpu_page_cache PUBLIC cxx_std_23)
target_include_directories(black_mesh_gpu_page_cache PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
target_link_libraries(black_mesh_gpu_page_cache PUBLIC black_mesh_gpu_lod black_mesh_page_residency)
set_target_properties(black_mesh_gpu_page_cache PROPERTIES CXX_EXTENSIONS OFF)
add_library(black_mesh_virtual_geometry_runtime STATIC engine/black_mesh_virtual_geometry_runtime.cpp)
target_compile_features(black_mesh_virtual_geometry_runtime PUBLIC cxx_std_23)
target_include_directories(black_mesh_virtual_geometry_runtime PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
target_link_libraries(black_mesh_virtual_geometry_runtime PUBLIC black_mesh_streaming_runtime black_mesh_gpu_page_cache)
set_target_properties(black_mesh_virtual_geometry_runtime PROPERTIES CXX_EXTENSIONS OFF)
target_compile_features(black_mesh_page_residency PUBLIC cxx_std_23)
target_include_directories(black_mesh_page_residency PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
target_link_libraries(black_mesh_page_residency PUBLIC black_mesh_gpu_lod)
set_target_properties(black_mesh_page_residency PROPERTIES CXX_EXTENSIONS OFF)

add_library(black_mesh_culling STATIC engine/black_mesh_culling.cpp)
target_compile_features(black_mesh_culling PUBLIC cxx_std_23)
target_include_directories(black_mesh_culling PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
target_link_libraries(black_mesh_culling PUBLIC black_mesh_hierarchy)
set_target_properties(black_mesh_culling PROPERTIES CXX_EXTENSIONS OFF)

add_library(black_mesh_hzb STATIC engine/black_mesh_hzb.cpp)
target_compile_features(black_mesh_hzb PUBLIC cxx_std_23)
target_include_directories(black_mesh_hzb PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set_target_properties(black_mesh_hzb PROPERTIES CXX_EXTENSIONS OFF)

add_library(black_frame_graph STATIC engine/frame_graph.cpp)
target_compile_features(black_frame_graph PUBLIC cxx_std_23)
target_include_directories(black_frame_graph PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set_target_properties(black_frame_graph PROPERTIES CXX_EXTENSIONS OFF)

add_library(black_renderer STATIC engine/renderer.cpp)
target_compile_features(black_renderer PUBLIC cxx_std_23)
target_include_directories(black_renderer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set_target_properties(black_renderer PROPERTIES CXX_EXTENSIONS OFF)
target_compile_definitions(black_renderer PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(black_renderer PRIVATE /W4 /permissive- /Zc:__cplusplus /EHsc)
target_link_libraries(black_renderer PUBLIC black_math black_mesh_clusters black_mesh_culling black_mesh_lod_runtime black_mesh_gpu_lod PRIVATE black_rhi black_frame_graph black_mesh_virtual_geometry_runtime black_mesh_hzb_gpu black_horizon)

add_library(black_diagnostics STATIC engine/process_diagnostics.cpp)
target_compile_features(black_diagnostics PUBLIC cxx_std_23)
target_include_directories(black_diagnostics PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set_target_properties(black_diagnostics PROPERTIES CXX_EXTENSIONS OFF)
target_compile_definitions(black_diagnostics PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(black_diagnostics PRIVATE /W4 /permissive- /Zc:__cplusplus /EHsc)
target_link_libraries(black_diagnostics PUBLIC black_math PRIVATE pdh dxgi)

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
set_target_properties(black_rhi PROPERTIES CXX_EXTENSIONS OFF)
target_compile_definitions(black_rhi PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(black_rhi PRIVATE /W4 /permissive- /Zc:__cplusplus /EHsc)
target_link_libraries(black_rhi PRIVATE d3d12 d3d11 d3d9 dxgi dxguid d3dcompiler opengl32)

# Vulkan platform header (the loader ABI definition) is a platform component —
# same category as the Windows SDK headers. Searched from known locations and
# staged into the BUILD directory (never the repo) so the NDK sysroot does not
# pollute MSVC's standard header lookup with Bionic headers.
set(BLACK_VULKAN_INCLUDE "" CACHE INTERNAL "Vulkan platform header directory")
foreach(candidate
    "$ENV{VULKAN_SDK}/Include"
    "C:/Users/kiacoder/AppData/Local/Android/Sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/windows-x86_64/sysroot/usr/include"
    "C:/Users/kiacoder/AppData/Local/Android/Sdk/ndk/23.1.7779620/toolchains/llvm/prebuilt/windows-x86_64/sysroot/usr/include")
    if(EXISTS "${candidate}/vulkan/vulkan_core.h")
        set(BLACK_VULKAN_INCLUDE "${candidate}" CACHE INTERNAL "" FORCE)
        break()
    endif()
endforeach()
if(NOT BLACK_VULKAN_INCLUDE)
    message(FATAL_ERROR "Vulkan platform headers (vulkan/vulkan_core.h) not found — needed by the Vulkan RHI backend")
endif()
message(STATUS "Vulkan platform headers: ${BLACK_VULKAN_INCLUDE}")
file(COPY "${BLACK_VULKAN_INCLUDE}/vulkan/vulkan_core.h"
          "${BLACK_VULKAN_INCLUDE}/vulkan/vk_platform.h"
     DESTINATION "${CMAKE_BINARY_DIR}/vulkan-platform/include/vulkan")
file(COPY "${BLACK_VULKAN_INCLUDE}/vk_video/"
     DESTINATION "${CMAKE_BINARY_DIR}/vulkan-platform/include/vk_video"
     FILES_MATCHING PATTERN "*.h")
target_include_directories(black_rhi PRIVATE "${CMAKE_BINARY_DIR}/vulkan-platform/include")
target_include_directories(black_rhi PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/engine/shaders)

add_library(black_mesh_hzb_gpu STATIC engine/black_mesh_hzb_gpu.cpp)
target_compile_features(black_mesh_hzb_gpu PUBLIC cxx_std_23)
target_include_directories(black_mesh_hzb_gpu PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
target_link_libraries(black_mesh_hzb_gpu PUBLIC black_mesh_hzb black_rhi)
set_target_properties(black_mesh_hzb_gpu PROPERTIES CXX_EXTENSIONS OFF)

include(CTest)
if(BUILD_TESTING)
    add_executable(geometry_validation_tests
        tests/geometry_validation_tests.cpp
    )
    target_link_libraries(geometry_validation_tests PRIVATE black_geometry_validation)
    add_test(NAME geometry_validation COMMAND geometry_validation_tests)

    add_executable(black_math_tests tests/black_math_tests.cpp)
    target_link_libraries(black_math_tests PRIVATE black_math)
    add_test(NAME black_math COMMAND black_math_tests)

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

    add_executable(gltf_import_tests tests/gltf_import_tests.cpp)
    target_link_libraries(gltf_import_tests PRIVATE black_gltf_import)
    add_test(NAME gltf_import COMMAND gltf_import_tests)

    add_executable(png_image_tests tests/png_image_tests.cpp)
    target_link_libraries(png_image_tests PRIVATE black_png_image)
    add_test(NAME png_image COMMAND png_image_tests)

    add_executable(black_horizon_tests tests/black_horizon_tests.cpp)
target_link_libraries(black_horizon_tests PRIVATE black_horizon)
add_test(NAME black_horizon COMMAND black_horizon_tests)

    add_executable(black_horizon_atmosphere_tests
        tests/black_horizon_atmosphere_tests.cpp)
    target_link_libraries(black_horizon_atmosphere_tests PRIVATE black_horizon)
    add_test(NAME black_horizon_atmosphere COMMAND black_horizon_atmosphere_tests)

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
    target_link_libraries(scene_tests PRIVATE black_math black_geometry_validation)
    add_test(NAME scene COMMAND scene_tests)

    add_executable(bsx_asset_tests tests/bsx_asset_tests.cpp)
    target_link_libraries(bsx_asset_tests PRIVATE black_math black_geometry_validation)
    add_test(NAME bsx_asset COMMAND bsx_asset_tests)

    add_executable(black_mesh_asset_tests tests/black_mesh_asset_tests.cpp)
    target_link_libraries(black_mesh_asset_tests PRIVATE black_mesh_gpu_lod black_mesh_page_residency black_mesh_page_reader black_mesh_streaming_runtime black_mesh_gpu_page_cache black_mesh_virtual_geometry_runtime black_rhi)
    add_test(NAME black_mesh_asset COMMAND black_mesh_asset_tests)
    set_tests_properties(black_mesh_asset PROPERTIES ENVIRONMENT "BLACK_ENGINE_ASSET_GPU_BACKEND=d3d12")
    add_test(NAME black_mesh_asset_vulkan COMMAND black_mesh_asset_tests)
    set_tests_properties(black_mesh_asset_vulkan PROPERTIES ENVIRONMENT "BLACK_ENGINE_ASSET_GPU_BACKEND=vulkan")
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

    add_executable(black_mesh_hzb_gpu_tests tests/black_mesh_hzb_gpu_tests.cpp)
    target_link_libraries(black_mesh_hzb_gpu_tests PRIVATE black_mesh_hzb_gpu black_rhi)
    add_test(NAME black_mesh_hzb_gpu_d3d12 COMMAND black_mesh_hzb_gpu_tests d3d12)
    add_test(NAME black_mesh_hzb_gpu_d3d12_1080p_production COMMAND black_mesh_hzb_gpu_tests d3d12)
    set_tests_properties(black_mesh_hzb_gpu_d3d12_1080p_production PROPERTIES ENVIRONMENT
        "BLACK_MESH_HZB_TEST_WIDTH=1920;BLACK_MESH_HZB_TEST_HEIGHT=1080;BLACK_MESH_HZB_TEST_NO_CAPTURE=1;BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1")
    add_test(NAME black_mesh_hzb_gpu_vulkan COMMAND black_mesh_hzb_gpu_tests vulkan)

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
        set_tests_properties(renderer_scene PROPERTIES ENVIRONMENT "BLACK_ENGINE_GPU_CULLING=0")
        add_test(NAME renderer_scene_d3d11 COMMAND renderer_scene_tests)
        set_tests_properties(renderer_scene_d3d11 PROPERTIES ENVIRONMENT "BLACK_ENGINE_BACKEND=d3d11")
        add_test(NAME renderer_scene_vulkan COMMAND renderer_scene_tests)
        set_tests_properties(renderer_scene_vulkan PROPERTIES ENVIRONMENT "BLACK_ENGINE_BACKEND=vulkan;BLACK_ENGINE_GPU_CULLING=0")
        add_test(NAME renderer_scene_opengl COMMAND renderer_scene_tests)
        set_tests_properties(renderer_scene_opengl PROPERTIES ENVIRONMENT "BLACK_ENGINE_BACKEND=opengl")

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

        add_executable(renderer_gpu_culling_tests tests/renderer_gpu_culling_tests.cpp)
        target_include_directories(renderer_gpu_culling_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
        target_compile_features(renderer_gpu_culling_tests PRIVATE cxx_std_23)
        target_compile_definitions(renderer_gpu_culling_tests PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        target_compile_options(renderer_gpu_culling_tests PRIVATE /W4 /permissive- /Zc:__cplusplus /EHsc)
        target_link_libraries(renderer_gpu_culling_tests PRIVATE black_renderer black_rhi black_mesh_recursive_spatial_lod user32 gdi32)
        add_test(NAME renderer_gpu_culling_d3d12 COMMAND renderer_gpu_culling_tests)
        add_test(NAME renderer_gpu_culling_vulkan COMMAND renderer_gpu_culling_tests)
        set_tests_properties(renderer_gpu_culling_vulkan PROPERTIES ENVIRONMENT "BLACK_ENGINE_BACKEND=vulkan")

        add_executable(renderer_gpu_lod_atlas_tests tests/renderer_gpu_lod_atlas_tests.cpp)
        target_include_directories(renderer_gpu_lod_atlas_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
        target_compile_features(renderer_gpu_lod_atlas_tests PRIVATE cxx_std_23)
        target_compile_definitions(renderer_gpu_lod_atlas_tests PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        target_compile_options(renderer_gpu_lod_atlas_tests PRIVATE /W4 /permissive- /Zc:__cplusplus /EHsc)
        target_link_libraries(renderer_gpu_lod_atlas_tests PRIVATE black_renderer black_rhi black_mesh_recursive_spatial_lod user32 gdi32)
        add_test(NAME renderer_gpu_lod_atlas_d3d12 COMMAND renderer_gpu_lod_atlas_tests)
        add_test(NAME renderer_gpu_lod_atlas_vulkan COMMAND renderer_gpu_lod_atlas_tests)
        set_tests_properties(renderer_gpu_lod_atlas_vulkan PROPERTIES ENVIRONMENT "BLACK_ENGINE_BACKEND=vulkan")
        add_test(NAME renderer_gpu_lod_atlas_no_validation_d3d12 COMMAND renderer_gpu_lod_atlas_tests)
        set_tests_properties(renderer_gpu_lod_atlas_no_validation_d3d12 PROPERTIES
            ENVIRONMENT "BLACK_ENGINE_ATLAS_TEST_NO_VALIDATION=1")
        add_test(NAME renderer_gpu_lod_atlas_no_validation_vulkan COMMAND renderer_gpu_lod_atlas_tests)
        set_tests_properties(renderer_gpu_lod_atlas_no_validation_vulkan PROPERTIES
            ENVIRONMENT "BLACK_ENGINE_BACKEND=vulkan;BLACK_ENGINE_ATLAS_TEST_NO_VALIDATION=1")
    endif()

    add_executable(retirement_tests tests/retirement_tests.cpp)
    target_link_libraries(retirement_tests PRIVATE black_math)
    add_test(NAME retirement COMMAND retirement_tests)

    add_executable(process_diagnostics_tests tests/process_diagnostics_tests.cpp)
    target_link_libraries(process_diagnostics_tests PRIVATE black_diagnostics)
    add_test(NAME process_diagnostics COMMAND process_diagnostics_tests)

    add_executable(rhi_capabilities_tests tests/rhi_capabilities_tests.cpp)
    target_link_libraries(rhi_capabilities_tests PRIVATE black_rhi)
    add_test(NAME rhi_capabilities COMMAND rhi_capabilities_tests)

    add_executable(rhi_d3d12_tests tests/rhi_d3d12_tests.cpp)
    target_link_libraries(rhi_d3d12_tests PRIVATE black_rhi black_frame_graph black_horizon black_math)
    # CTest's direct Windows process wrapper intermittently reports a late
    # access violation after this D3D12 suite has completed all GPU assertions,
    # while the same executable exits 0 directly on both dGPU and iGPU.
    # Keep CTest attached to a CMake script and let that script launch/wait for
    # the GPU binary, preserving the child's real exit code while avoiding the
    # CTest/D3D12 teardown path.
    set(BLACK_ENGINE_D3D12_CTEST_WRAPPER
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_d3d12_ctest.cmake")
    add_test(NAME rhi_d3d12
        COMMAND ${CMAKE_COMMAND}
                "-DTEST_EXE=$<TARGET_FILE:rhi_d3d12_tests>"
                -P "${BLACK_ENGINE_D3D12_CTEST_WRAPPER}")

    add_executable(rhi_vulkan_tests tests/rhi_vulkan_tests.cpp)
    target_link_libraries(rhi_vulkan_tests PRIVATE black_rhi black_frame_graph black_horizon black_math)
    add_test(NAME rhi_vulkan COMMAND rhi_vulkan_tests)

    add_executable(rhi_opengl_tests tests/rhi_opengl_tests.cpp)
    target_link_libraries(rhi_opengl_tests PRIVATE black_rhi)
    add_test(NAME rhi_opengl COMMAND rhi_opengl_tests)

    # Potato-tier variants (verification hardening §2.2/2.3): the same suites
    # run with BLACK_ENGINE_GPU=igpu so the integrated GPU is exercised on
    # purpose. Suites exit SUCCESS with a note when no iGPU matches.
    add_executable(rhi_d3d9_tests tests/rhi_d3d9_tests.cpp)
    target_link_libraries(rhi_d3d9_tests PRIVATE black_rhi)
    add_test(NAME rhi_d3d9 COMMAND rhi_d3d9_tests)

    add_executable(rhi_d3d11_tests tests/rhi_d3d11_tests.cpp)
    target_link_libraries(rhi_d3d11_tests PRIVATE black_rhi)
    add_test(NAME rhi_d3d11 COMMAND rhi_d3d11_tests)
    add_test(NAME rhi_d3d11_igpu COMMAND rhi_d3d11_tests)
    set_tests_properties(rhi_d3d11_igpu PROPERTIES ENVIRONMENT "BLACK_ENGINE_GPU=igpu")

    add_test(NAME rhi_d3d12_igpu
        COMMAND ${CMAKE_COMMAND}
                "-DTEST_EXE=$<TARGET_FILE:rhi_d3d12_tests>"
                -DTEST_GPU=igpu
                -P "${BLACK_ENGINE_D3D12_CTEST_WRAPPER}")
    # DISABLED with evidence: the Intel UHD (RaptorLake-S) Vulkan driver
    # segfaults at first acquire/render on this host (device creation, swap
    # chain and pipeline all succeed; the crash is driver-internal, exit 139,
    # frame 0, before any draw). Re-enable when Intel drivers are updated.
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
    )
    target_compile_features(black_engine PRIVATE cxx_std_23)
    target_compile_definitions(black_engine PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_compile_options(black_engine PRIVATE /W4 /permissive- /Zc:__cplusplus /EHsc
        $<$<CONFIG:Release>:/GL>)
    target_link_libraries(black_engine PRIVATE black_renderer black_math black_diagnostics imm32 user32 gdi32 delayimp)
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
endif()
