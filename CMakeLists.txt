cmake_minimum_required(VERSION 3.25)
project(BlackEngine VERSION 0.1.0 LANGUAGES CXX RC)

add_library(black_geometry_validation STATIC
    engine/geometry_validation.cpp
)
target_compile_features(black_geometry_validation PUBLIC cxx_std_23)
target_include_directories(black_geometry_validation PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set_target_properties(black_geometry_validation PROPERTIES CXX_EXTENSIONS OFF)

add_library(black_math STATIC engine/black_math.cpp engine/camera.cpp engine/scene.cpp)
target_compile_features(black_math PUBLIC cxx_std_23)
target_include_directories(black_math PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set_target_properties(black_math PROPERTIES CXX_EXTENSIONS OFF)
# scene.cpp validates meshes via black_geometry_validation; the dependency
# belongs to the library, not to its consumers.
target_link_libraries(black_math PUBLIC black_geometry_validation)

add_library(black_renderer STATIC engine/renderer.cpp)
target_compile_features(black_renderer PUBLIC cxx_std_23)
target_include_directories(black_renderer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set_target_properties(black_renderer PROPERTIES CXX_EXTENSIONS OFF)
target_compile_definitions(black_renderer PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(black_renderer PRIVATE /W4 /permissive- /Zc:__cplusplus /EHsc)
target_link_libraries(black_renderer PUBLIC black_math PRIVATE black_rhi)

add_library(black_diagnostics STATIC engine/process_diagnostics.cpp)
target_compile_features(black_diagnostics PUBLIC cxx_std_23)
target_include_directories(black_diagnostics PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set_target_properties(black_diagnostics PROPERTIES CXX_EXTENSIONS OFF)
target_compile_definitions(black_diagnostics PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(black_diagnostics PRIVATE /W4 /permissive- /Zc:__cplusplus /EHsc)
target_link_libraries(black_diagnostics PUBLIC black_math PRIVATE pdh)

add_library(black_rhi STATIC
    engine/rhi/rhi_capabilities.cpp
    engine/rhi/rhi_device.cpp
    engine/rhi/rhi_d3d12.cpp
)
target_compile_features(black_rhi PUBLIC cxx_std_23)
target_include_directories(black_rhi PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set_target_properties(black_rhi PROPERTIES CXX_EXTENSIONS OFF)
target_compile_definitions(black_rhi PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(black_rhi PRIVATE /W4 /permissive- /Zc:__cplusplus /EHsc)
target_link_libraries(black_rhi PRIVATE d3d12 dxgi dxguid d3dcompiler)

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

    add_executable(scene_tests tests/scene_tests.cpp)
    target_link_libraries(scene_tests PRIVATE black_math black_geometry_validation)
    add_test(NAME scene COMMAND scene_tests)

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
    target_link_libraries(rhi_d3d12_tests PRIVATE black_rhi)
    add_test(NAME rhi_d3d12 COMMAND rhi_d3d12_tests)
endif()

if(WIN32)
    add_executable(black_engine WIN32
        apps/engine/main.cpp
        apps/engine/app.rc
    )
    target_compile_features(black_engine PRIVATE cxx_std_23)
    target_compile_definitions(black_engine PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_compile_options(black_engine PRIVATE /W4 /permissive- /Zc:__cplusplus /EHsc)
    target_link_libraries(black_engine PRIVATE black_renderer black_math black_diagnostics imm32 user32 gdi32)
    set_target_properties(black_engine PROPERTIES CXX_EXTENSIONS OFF)
endif()
