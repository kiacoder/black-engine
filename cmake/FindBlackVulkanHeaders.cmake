# Standard SDK discovery first; explicit header-only paths remain supported.
set(BLACK_ENGINE_VULKAN_HEADERS "" CACHE PATH "Directory containing vulkan/ and optionally vk_video/ headers")

function(black_find_vulkan_headers)
    if(BLACK_ENGINE_VULKAN_HEADERS)
        set(_headers "${BLACK_ENGINE_VULKAN_HEADERS}")
    else()
        find_package(Vulkan QUIET)
        # FindVulkan may not report FOUND if only headers (not loader) exist.
        # find_path also searches normal system prefixes, including /usr/include.
        find_path(_black_vulkan_headers NAMES vulkan/vulkan_core.h
            HINTS ${Vulkan_INCLUDE_DIRS} "${Vulkan_INCLUDE_DIR}"
                  "$ENV{VULKAN_SDK}/include" "$ENV{VULKAN_SDK}/Include"
            NO_CACHE)
        set(_headers "${_black_vulkan_headers}")
    endif()
    if(NOT EXISTS "${_headers}/vulkan/vulkan_core.h" OR
       NOT EXISTS "${_headers}/vulkan/vk_platform.h")
        message(FATAL_ERROR
            "Vulkan headers not found. Install your OS Vulkan development package/SDK "
            "or set -DBLACK_ENGINE_VULKAN_HEADERS=/path/to/include "
            "(must contain vulkan/vulkan_core.h and vulkan/vk_platform.h).")
    endif()
    set(BLACK_VULKAN_INCLUDE "${_headers}" PARENT_SCOPE)
    message(STATUS "Vulkan platform headers: ${_headers}")
endfunction()
