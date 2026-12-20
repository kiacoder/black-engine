
include_guard(GLOBAL)
add_library(black_physics2d INTERFACE)
add_library(Black::Physics2D ALIAS black_physics2d)
target_include_directories(black_physics2d INTERFACE
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/../engine/2d>")
target_compile_features(black_physics2d INTERFACE cxx_std_23)
if(MSVC)
    target_compile_options(black_physics2d INTERFACE /fp:strict)
else()
    target_compile_options(black_physics2d INTERFACE -fno-fast-math -ffp-contract=off)
endif()
