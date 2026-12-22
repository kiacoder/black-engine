# Portable CPU asset ingress. No platform graphics API dependency.
enable_language(C)
add_library(black_ufbx STATIC engine/third_party/ufbx/ufbx.c)
target_include_directories(black_ufbx PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine/third_party/ufbx)
set_target_properties(black_ufbx PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON)
# Keep compiler-specific third-party warning policy independent of engine code.
set_target_properties(black_ufbx PROPERTIES COMPILE_WARNING_AS_ERROR OFF)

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

target_link_libraries(black_mesh_obj_import PUBLIC black_png_image)

add_library(black_fbx_import STATIC engine/fbx_import.cpp)
target_compile_features(black_fbx_import PUBLIC cxx_std_23)
target_include_directories(black_fbx_import PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
target_link_libraries(black_fbx_import PRIVATE black_ufbx black_png_image)
set_target_properties(black_fbx_import PROPERTIES CXX_EXTENSIONS OFF)

add_library(black_asset_import STATIC engine/asset_import.cpp)
target_compile_features(black_asset_import PUBLIC cxx_std_23)
target_include_directories(black_asset_import PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
target_link_libraries(black_asset_import PUBLIC black_mesh_obj_import black_gltf_import black_fbx_import)
set_target_properties(black_asset_import PROPERTIES CXX_EXTENSIONS OFF)

add_executable(black_asset_inspect apps/engine/asset_inspect.cpp)
target_link_libraries(black_asset_inspect PRIVATE black_asset_import)

if(BUILD_TESTING)
    add_executable(gltf_import_tests tests/gltf_import_tests.cpp)
    target_link_libraries(gltf_import_tests PRIVATE black_gltf_import)
    add_test(NAME gltf_import COMMAND gltf_import_tests)

    add_executable(png_image_tests tests/png_image_tests.cpp)
    target_link_libraries(png_image_tests PRIVATE black_png_image)
    add_test(NAME png_image COMMAND png_image_tests)

    add_executable(fbx_import_tests tests/fbx_import_tests.cpp)
    target_compile_definitions(fbx_import_tests PRIVATE BLACK_ENGINE_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(fbx_import_tests PRIVATE black_fbx_import)
    add_test(NAME fbx_import COMMAND fbx_import_tests)

    add_executable(obj_mtl_import_tests tests/obj_mtl_import_tests.cpp)
    target_link_libraries(obj_mtl_import_tests PRIVATE black_mesh_obj_import)
    add_test(NAME obj_mtl_import COMMAND obj_mtl_import_tests)
    add_executable(asset_import_tests tests/asset_import_tests.cpp)
    target_compile_definitions(asset_import_tests PRIVATE BLACK_ENGINE_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(asset_import_tests PRIVATE black_asset_import)
    add_test(NAME asset_import_interchange COMMAND asset_import_tests)
    add_test(NAME asset_inspect_obj COMMAND black_asset_inspect "${CMAKE_CURRENT_SOURCE_DIR}/tests/assets/black_mesh_representative.obj")
    add_test(NAME asset_inspect_parts COMMAND black_asset_inspect --parts "${CMAKE_CURRENT_SOURCE_DIR}/tests/assets/interchange_parts/panels.glb")
    add_test(NAME asset_inspect_materials COMMAND black_asset_inspect --materials "${CMAKE_CURRENT_SOURCE_DIR}/tests/assets/interchange_parts/panels.mtl")
    add_test(NAME asset_inspect_unsupported COMMAND black_asset_inspect "${CMAKE_CURRENT_SOURCE_DIR}/tests/assets/unknown.unsupported")
    set_tests_properties(asset_inspect_unsupported PROPERTIES WILL_FAIL TRUE)
endif()
