# Offline, exact pinned libjpeg-turbo source archive. Upstream explicitly
# requires an independent CMake project rather than add_subdirectory().
include(ExternalProject)
# Resolve source paths relative to this module so standalone consumers can
# reuse the same pinned decoder with their own build and runtime library.
get_filename_component(_jpeg_source_root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(_jpeg_archive "${_jpeg_source_root}/engine/third_party/libjpeg-turbo/libjpeg-turbo-3.2.2.tar.gz")
set(_jpeg_root "${CMAKE_BINARY_DIR}/black-jpeg-vendor-3.2.2")
set(_jpeg_install "${_jpeg_root}/install")
if(MSVC)
    set(_jpeg_lib "turbojpeg-static.lib")
else()
    set(_jpeg_lib "libturbojpeg.a")
endif()
# Upstream probes SIMD for the selected target/compiler and falls back when
# an assembler or optimized implementation is unavailable. Opt out explicitly
# for portable scalar builds; do not make an assembler a hard dependency.
option(BLACK_JPEG_WITH_SIMD "Enable libjpeg-turbo SIMD when supported" ON)
set(BLACK_JPEG_BUILD_PARALLEL_LEVEL "" CACHE STRING
    "Optional nested JPEG build parallelism; empty uses the build tool/environment")
set(_jpeg_parallel_args)
if(NOT BLACK_JPEG_BUILD_PARALLEL_LEVEL STREQUAL "")
    if(NOT BLACK_JPEG_BUILD_PARALLEL_LEVEL MATCHES "^[1-9][0-9]*$")
        message(FATAL_ERROR "BLACK_JPEG_BUILD_PARALLEL_LEVEL must be a positive integer or empty")
    endif()
    list(APPEND _jpeg_parallel_args --parallel "${BLACK_JPEG_BUILD_PARALLEL_LEVEL}")
endif()
# Avoid empty $<CONFIG> path components on single-config generators. The vendor
# defaults to Release when no build type is supplied; use that label consistently.
if(CMAKE_CONFIGURATION_TYPES)
    set(_jpeg_config "$<CONFIG>")
    set(_jpeg_config_args --config "$<CONFIG>")
else()
    if(CMAKE_BUILD_TYPE)
        set(_jpeg_config "${CMAKE_BUILD_TYPE}")
    else()
        set(_jpeg_config Release)
    endif()
    set(_jpeg_config_args --config "${_jpeg_config}")
endif()
set(_jpeg_config_install "${_jpeg_install}/${_jpeg_config}")
set(_jpeg_args -DENABLE_SHARED=OFF -DENABLE_STATIC=ON
    "-DWITH_SIMD=${BLACK_JPEG_WITH_SIMD}" -DREQUIRE_SIMD=OFF
    -DWITH_TOOLS=OFF -DWITH_TESTS=OFF -DWITH_TURBOJPEG=ON
    -DWITH_SYSTEM_SPNG=OFF -DWITH_SYSTEM_ZLIB=OFF -DCMAKE_INSTALL_LIBDIR=lib
    -DCMAKE_INSTALL_INCLUDEDIR=include "-DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}")
if(NOT CMAKE_CONFIGURATION_TYPES)
    list(APPEND _jpeg_args "-DCMAKE_BUILD_TYPE=${_jpeg_config}")
endif()
# WITH_CRT_DLL=ON prevents upstream from replacing CMAKE_MSVC_RUNTIME_LIBRARY
# with its own static CRT policy. Pass the parent's exact setting, including
# generator expressions (escaped here so only the vendor evaluates them).
# This supports fixed /MT, /MTd, /MD and /MDd as well as per-config policies.
if(MSVC)
    if(DEFINED CMAKE_MSVC_RUNTIME_LIBRARY)
        set(_jpeg_crt "${CMAKE_MSVC_RUNTIME_LIBRARY}")
    else()
        set(_jpeg_crt "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
    endif()
    string(REPLACE "$" "$<1:$>" _jpeg_crt "${_jpeg_crt}")
    list(APPEND _jpeg_args -DWITH_CRT_DLL=ON
        "-DCMAKE_MSVC_RUNTIME_LIBRARY=${_jpeg_crt}")
endif()
# Keep the C compiler's target/toolchain in sync with standalone consumers.
foreach(_var CMAKE_TOOLCHAIN_FILE CMAKE_C_COMPILER_TARGET CMAKE_SYSROOT)
    if(DEFINED ${_var} AND NOT "${${_var}}" STREQUAL "")
        list(APPEND _jpeg_args "-D${_var}=${${_var}}")
    endif()
endforeach()
ExternalProject_Add(black_jpeg_vendor
    URL "${_jpeg_archive}"
    URL_HASH SHA256=6d47c2b56790451c118a7a5d6a905c7a0f0ca51ba7adeaf5321f576d95ed385a
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    PREFIX "${_jpeg_root}"
    INSTALL_DIR "${_jpeg_install}"
    CMAKE_ARGS ${_jpeg_args} "-DCMAKE_INSTALL_PREFIX=<INSTALL_DIR>"
    BUILD_COMMAND "${CMAKE_COMMAND}" --build <BINARY_DIR> ${_jpeg_config_args} ${_jpeg_parallel_args}
        COMMAND "${CMAKE_COMMAND}" --install <BINARY_DIR> ${_jpeg_config_args} --prefix "${_jpeg_config_install}"
    BUILD_BYPRODUCTS "${_jpeg_config_install}/lib/${_jpeg_lib}"
    INSTALL_COMMAND "")
add_library(black_jpeg_codec STATIC IMPORTED)
if(CMAKE_CONFIGURATION_TYPES)
    foreach(_cfg IN LISTS CMAKE_CONFIGURATION_TYPES)
        string(TOUPPER "${_cfg}" _uc)
        file(MAKE_DIRECTORY "${_jpeg_install}/${_cfg}/include")
        set_property(TARGET black_jpeg_codec PROPERTY IMPORTED_LOCATION_${_uc} "${_jpeg_install}/${_cfg}/lib/${_jpeg_lib}")
    endforeach()
else()
    file(MAKE_DIRECTORY "${_jpeg_config_install}/include")
    set_property(TARGET black_jpeg_codec PROPERTY IMPORTED_LOCATION "${_jpeg_config_install}/lib/${_jpeg_lib}")
endif()
add_dependencies(black_jpeg_codec black_jpeg_vendor)
add_library(black_jpeg_image STATIC "${_jpeg_source_root}/engine/jpeg_image.cpp")
target_compile_features(black_jpeg_image PUBLIC cxx_std_23)
target_include_directories(black_jpeg_image PUBLIC "${_jpeg_source_root}/engine"
    PRIVATE "${_jpeg_config_install}/include")
target_link_libraries(black_jpeg_image PRIVATE black_jpeg_codec)
if(UNIX)
    target_link_libraries(black_jpeg_image PRIVATE m)
endif()
add_dependencies(black_jpeg_image black_jpeg_vendor)
set_target_properties(black_jpeg_image PROPERTIES CXX_EXTENSIONS OFF)
