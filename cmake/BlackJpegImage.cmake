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
set(_jpeg_crt ON)
if(MSVC AND CMAKE_MSVC_RUNTIME_LIBRARY AND NOT CMAKE_MSVC_RUNTIME_LIBRARY MATCHES "DLL")
    set(_jpeg_crt OFF)
endif()
set(_jpeg_args -DENABLE_SHARED=OFF -DENABLE_STATIC=ON -DWITH_SIMD=OFF
    -DWITH_TOOLS=OFF -DWITH_TESTS=OFF -DWITH_TURBOJPEG=ON -DWITH_CRT_DLL=${_jpeg_crt}
    -DWITH_SYSTEM_SPNG=OFF -DWITH_SYSTEM_ZLIB=OFF -DCMAKE_INSTALL_LIBDIR=lib
    -DCMAKE_INSTALL_INCLUDEDIR=include "-DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}"
    "-DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}")
if(MSVC AND CMAKE_MSVC_RUNTIME_LIBRARY)
    list(APPEND _jpeg_args "-DCMAKE_MSVC_RUNTIME_LIBRARY=${CMAKE_MSVC_RUNTIME_LIBRARY}")
endif()
ExternalProject_Add(black_jpeg_vendor
    URL "${_jpeg_archive}"
    URL_HASH SHA256=6d47c2b56790451c118a7a5d6a905c7a0f0ca51ba7adeaf5321f576d95ed385a
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    PREFIX "${_jpeg_root}"
    INSTALL_DIR "${_jpeg_install}"
    CMAKE_ARGS ${_jpeg_args} "-DCMAKE_INSTALL_PREFIX=<INSTALL_DIR>"
    BUILD_COMMAND "${CMAKE_COMMAND}" --build <BINARY_DIR> --config $<CONFIG> --parallel 2
        COMMAND "${CMAKE_COMMAND}" --install <BINARY_DIR> --config $<CONFIG> --prefix "<INSTALL_DIR>/$<CONFIG>"
    BUILD_BYPRODUCTS "${_jpeg_install}/$<CONFIG>/lib/${_jpeg_lib}"
    INSTALL_COMMAND "")
add_library(black_jpeg_codec STATIC IMPORTED)
if(CMAKE_CONFIGURATION_TYPES)
    foreach(_cfg IN LISTS CMAKE_CONFIGURATION_TYPES)
        string(TOUPPER "${_cfg}" _uc)
        file(MAKE_DIRECTORY "${_jpeg_install}/${_cfg}/include")
        set_property(TARGET black_jpeg_codec PROPERTY IMPORTED_LOCATION_${_uc} "${_jpeg_install}/${_cfg}/lib/${_jpeg_lib}")
    endforeach()
else()
    file(MAKE_DIRECTORY "${_jpeg_install}/${CMAKE_BUILD_TYPE}/include")
    set_property(TARGET black_jpeg_codec PROPERTY IMPORTED_LOCATION "${_jpeg_install}/${CMAKE_BUILD_TYPE}/lib/${_jpeg_lib}")
endif()
add_dependencies(black_jpeg_codec black_jpeg_vendor)
add_library(black_jpeg_image STATIC "${_jpeg_source_root}/engine/jpeg_image.cpp")
target_compile_features(black_jpeg_image PUBLIC cxx_std_23)
target_include_directories(black_jpeg_image PUBLIC "${_jpeg_source_root}/engine"
    PRIVATE "${_jpeg_install}/$<CONFIG>/include")
target_link_libraries(black_jpeg_image PRIVATE black_jpeg_codec)
if(UNIX)
    target_link_libraries(black_jpeg_image PRIVATE m)
endif()
add_dependencies(black_jpeg_image black_jpeg_vendor)
set_target_properties(black_jpeg_image PROPERTIES CXX_EXTENSIONS OFF)
