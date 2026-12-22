# Pinned, offline optional SDK dependency for the Ogawa import lane only.
include_guard(GLOBAL)
set(BLACK_ENGINE_ALEMBIC_PREFIX "" CACHE PATH "Prebuilt Alembic 1.8.13 + Imath 3.1.12 install prefix (matching engine configuration/CRT)")
add_library(black_alembic_sdk INTERFACE)
if(BLACK_ENGINE_ALEMBIC_PREFIX)
  find_package(Imath 3.1.12 EXACT REQUIRED CONFIG PATHS "${BLACK_ENGINE_ALEMBIC_PREFIX}/lib/cmake/Imath" NO_DEFAULT_PATH)
  find_package(Alembic 1.8.13 EXACT REQUIRED CONFIG PATHS "${BLACK_ENGINE_ALEMBIC_PREFIX}/lib/cmake/Alembic" NO_DEFAULT_PATH)
  target_link_libraries(black_alembic_sdk INTERFACE Alembic::Alembic Imath::Imath)
  return()
endif()
include(ExternalProject)
find_package(Threads REQUIRED)
# Version-specific staging prevents in-place reuse/mixing of prior SDK builds.
set(_vendor_root "${CMAKE_BINARY_DIR}/black-alembic-sdk-1.8.13")
set(_prefix "${_vendor_root}/install")
file(MAKE_DIRECTORY "${_prefix}/include" "${_prefix}/include/Imath" "${_prefix}/lib")
set(_args -DCMAKE_INSTALL_PREFIX=${_prefix} -DCMAKE_INSTALL_LIBDIR=lib
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_POSITION_INDEPENDENT_CODE=ON
    -DCMAKE_POLICY_DEFAULT_CMP0091=NEW -DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER})
if(CMAKE_TOOLCHAIN_FILE)
    list(APPEND _args "-DCMAKE_TOOLCHAIN_FILE=${CMAKE_TOOLCHAIN_FILE}")
endif()
if(MSVC)
    # This pinned external build produces Release libraries, never Debug CRT.
    if(CMAKE_BUILD_TYPE STREQUAL "Debug")
        message(FATAL_ERROR "Use a matching explicitly prebuilt SDK for Debug, or configure a Release build")
    endif()
    if(CMAKE_MSVC_RUNTIME_LIBRARY STREQUAL "MultiThreaded")
        list(APPEND _args "-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded")
    else()
        list(APPEND _args "-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreadedDLL")
    endif()
endif()
set(_imath_file "${_prefix}/lib/${CMAKE_STATIC_LIBRARY_PREFIX}Imath-3_1${CMAKE_STATIC_LIBRARY_SUFFIX}")
set(_abc_file "${_prefix}/lib/${CMAKE_STATIC_LIBRARY_PREFIX}Alembic${CMAKE_STATIC_LIBRARY_SUFFIX}")
ExternalProject_Add(black_imath_vendor
    PREFIX "${_vendor_root}/imath"
    URL "${CMAKE_CURRENT_LIST_DIR}/imath-3.1.12.tar.gz"
    URL_HASH SHA256=8a1bc258f3149b5729c2f4f8ffd337c0e57f09096e4ba9784329f40c4a9035da
    CMAKE_ARGS ${_args} -DBUILD_TESTING=OFF -DPYTHON=OFF -DBUILD_SHARED_LIBS=OFF
    BUILD_COMMAND "${CMAKE_COMMAND}" --build <BINARY_DIR> --config Release --target install --parallel 2
    INSTALL_COMMAND "" BUILD_BYPRODUCTS "${_imath_file}")
ExternalProject_Add(black_alembic_vendor
    PREFIX "${_vendor_root}/alembic"
    DEPENDS black_imath_vendor
    URL "${CMAKE_CURRENT_LIST_DIR}/alembic-1.8.13.tar.gz"
    URL_HASH SHA256=cbef011ec3db5f5a003bde073660a34f245178a235d2c459d1bc302c1553eea7
    CMAKE_ARGS ${_args} -DCMAKE_PREFIX_PATH=${_prefix} -DALEMBIC_SHARED_LIBS=OFF
       -DUSE_TESTS=OFF -DUSE_BINARIES=OFF -DUSE_HDF5=OFF
    BUILD_COMMAND "${CMAKE_COMMAND}" --build <BINARY_DIR> --config Release --target install --parallel 2
    INSTALL_COMMAND "" BUILD_BYPRODUCTS "${_abc_file}")
add_dependencies(black_alembic_sdk black_alembic_vendor)
target_include_directories(black_alembic_sdk SYSTEM INTERFACE "${_prefix}/include" "${_prefix}/include/Imath")
target_link_libraries(black_alembic_sdk INTERFACE "${_abc_file}" "${_imath_file}" Threads::Threads)
